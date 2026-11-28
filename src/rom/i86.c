/*
 * i86 : interpreteur Intel 8086/8088 (mode reel). Voir i86.h.
 * Toutes les instructions du 8086 (y compris les doublons non documentes
 * 60-6F = 70-7F, C0/C1 = C2/C3, C8/C9 = CA/CB, D6 = SALC). Les instructions
 * de coprocesseur (D8-DF) sont ignorees (pas de 8087 sur ces cartes).
 */
#include "i86.h"

#define AX c->r[I86_AX]
#define CX c->r[I86_CX]
#define DX c->r[I86_DX]
#define BX c->r[I86_BX]
#define SP c->r[I86_SP]
#define BP c->r[I86_BP]
#define SI c->r[I86_SI]
#define DI c->r[I86_DI]
#define CF I86_CF
#define PF I86_PF
#define AF I86_AF
#define ZF I86_ZF
#define SF I86_SF
#define TF I86_TF
#define IFL I86_IF
#define DF I86_DF
#define OF I86_OF

static uint8_t parity[256];
static bool parity_ok;

static inline uint8_t *r8p(i86 *c, int i) { return (uint8_t *)&c->r[i & 3] + (i >> 2); }   /* AL CL DL BL AH CH DH BH */
#define AL (*r8p(c, 0))
#define AH (*r8p(c, 4))

static inline uint32_t lin(uint16_t seg, uint16_t off) { return (((uint32_t)seg << 4) + off) & 0xFFFFF; }
static inline uint8_t rb(i86 *c, int seg, uint16_t off) { c->cyc += 4; return c->rd(c->user, lin(c->s[seg], off)); }
static inline uint16_t rw(i86 *c, int seg, uint16_t off) { return (uint16_t)(rb(c, seg, off) | (rb(c, seg, (uint16_t)(off + 1)) << 8)); }
static inline void wb(i86 *c, int seg, uint16_t off, uint8_t v) { c->cyc += 4; c->wr(c->user, lin(c->s[seg], off), v); }
static inline void ww(i86 *c, int seg, uint16_t off, uint16_t v) { wb(c, seg, off, (uint8_t)v); wb(c, seg, (uint16_t)(off + 1), (uint8_t)(v >> 8)); }
static inline uint8_t f8(i86 *c) { return rb(c, I86_CS, c->ip++); }
static inline uint16_t f16(i86 *c) { uint16_t v = rw(c, I86_CS, c->ip); c->ip += 2; return v; }
static inline void push(i86 *c, uint16_t v) { SP -= 2; ww(c, I86_SS, SP, v); }
static inline uint16_t pop(i86 *c) { uint16_t v = rw(c, I86_SS, SP); SP += 2; return v; }
static inline int dseg(i86 *c) { return c->seg_ovr >= 0 ? c->seg_ovr : I86_DS; }
static inline void set_flags(i86 *c, uint16_t v) { c->flags = (uint16_t)((v & 0x0FD5) | 0xF002); }

/* ---------------------------------------------------------------- */
/* ModRM                                                              */
/* ---------------------------------------------------------------- */
static void modrm(i86 *c)
{
    uint8_t m = f8(c);
    c->mod = m >> 6; c->reg = (m >> 3) & 7; c->rm = m & 7;
    if (c->mod == 3) return;
    uint16_t ea = 0; int seg = I86_DS;
    switch (c->rm) {
    case 0: ea = (uint16_t)(BX + SI); break;
    case 1: ea = (uint16_t)(BX + DI); break;
    case 2: ea = (uint16_t)(BP + SI); seg = I86_SS; break;
    case 3: ea = (uint16_t)(BP + DI); seg = I86_SS; break;
    case 4: ea = SI; break;
    case 5: ea = DI; break;
    case 6: if (c->mod == 0) ea = f16(c); else { ea = BP; seg = I86_SS; } break;
    case 7: ea = BX; break;
    }
    if (c->mod == 1) ea = (uint16_t)(ea + (int8_t)f8(c));
    else if (c->mod == 2) ea = (uint16_t)(ea + f16(c));
    c->ea = ea;
    c->ea_seg = (uint8_t)(c->seg_ovr >= 0 ? c->seg_ovr : seg);
    c->cyc += 7;                                   /* calcul d'adresse (moyenne 8088) */
}
static inline uint8_t get_e8(i86 *c) { return c->mod == 3 ? *r8p(c, c->rm) : rb(c, c->ea_seg, c->ea); }
static inline uint16_t get_e16(i86 *c) { return c->mod == 3 ? c->r[c->rm] : rw(c, c->ea_seg, c->ea); }
static inline void set_e8(i86 *c, uint8_t v) { if (c->mod == 3) *r8p(c, c->rm) = v; else wb(c, c->ea_seg, c->ea, v); }
static inline void set_e16(i86 *c, uint16_t v) { if (c->mod == 3) c->r[c->rm] = v; else ww(c, c->ea_seg, c->ea, v); }

/* ---------------------------------------------------------------- */
/* ALU                                                                */
/* ---------------------------------------------------------------- */
static inline uint16_t szp(uint32_t r, int w)
{
    uint16_t f = 0;
    if (!(r & (w ? 0xFFFF : 0xFF))) f |= ZF;
    if (r & (w ? 0x8000 : 0x80)) f |= SF;
    if (parity[r & 0xFF]) f |= PF;
    return f;
}

/* 0 ADD 1 OR 2 ADC 3 SBB 4 AND 5 SUB 6 XOR 7 CMP */
static uint16_t alu(i86 *c, int op, uint32_t a, uint32_t b, int w)
{
    uint32_t mask = w ? 0xFFFF : 0xFF, sign = w ? 0x8000 : 0x80, r = 0;
    uint16_t f = (uint16_t)(c->flags & ~(CF | PF | AF | ZF | SF | OF));
    switch (op) {
    case 0: case 2: {
        uint32_t ci = op == 2 ? (c->flags & CF) : 0;
        r = a + b + ci;
        if (r > mask) f |= CF;
        if ((a ^ b ^ r) & 0x10) f |= AF;
        if (~(a ^ b) & (a ^ r) & sign) f |= OF;
        break;
    }
    case 3: case 5: case 7: {
        uint32_t ci = op == 3 ? (c->flags & CF) : 0;
        r = a - b - ci;
        if (b + ci > a) f |= CF;
        if ((a ^ b ^ r) & 0x10) f |= AF;
        if ((a ^ b) & (a ^ r) & sign) f |= OF;
        break;
    }
    case 1: r = a | b; break;
    case 4: r = a & b; break;
    case 6: r = a ^ b; break;
    }
    r &= mask;
    c->flags = (uint16_t)(f | szp(r, w));
    return (uint16_t)r;
}

static uint16_t incdec(i86 *c, uint32_t a, int dec, int w)
{
    uint32_t mask = w ? 0xFFFF : 0xFF, sign = w ? 0x8000 : 0x80;
    uint32_t r = (dec ? a - 1 : a + 1) & mask;
    uint16_t f = (uint16_t)(c->flags & ~(PF | AF | ZF | SF | OF));
    if ((a ^ r) & 0x10) f |= AF;
    if (dec ? (a == sign) : (r == sign)) f |= OF;
    c->flags = (uint16_t)(f | szp(r, w));
    return (uint16_t)r;
}

/* 0 ROL 1 ROR 2 RCL 3 RCR 4 SHL 5 SHR 6 SHL (doublon) 7 SAR */
static uint16_t shift(i86 *c, int op, uint32_t v, unsigned n, int w)
{
    if (!n) return (uint16_t)v;
    uint32_t mask = w ? 0xFFFF : 0xFF, msb = w ? 0x8000 : 0x80;
    unsigned cf = c->flags & CF;
    uint16_t f = c->flags;
    c->cyc += 4 * n;
    switch (op) {
    case 0: for (unsigned i = 0; i < n; i++) { cf = (v & msb) != 0; v = ((v << 1) | cf) & mask; }
            f = (uint16_t)((f & ~(CF | OF)) | cf | ((((v & msb) != 0) ^ cf) ? OF : 0)); break;
    case 1: for (unsigned i = 0; i < n; i++) { cf = v & 1; v = (v >> 1) | (cf ? msb : 0); }
            f = (uint16_t)((f & ~(CF | OF)) | cf | ((((v & msb) != 0) ^ ((v & (msb >> 1)) != 0)) ? OF : 0)); break;
    case 2: for (unsigned i = 0; i < n; i++) { unsigned o = (v & msb) != 0; v = ((v << 1) | cf) & mask; cf = o; }
            f = (uint16_t)((f & ~(CF | OF)) | cf | ((((v & msb) != 0) ^ cf) ? OF : 0)); break;
    case 3: for (unsigned i = 0; i < n; i++) { unsigned o = v & 1; v = (v >> 1) | (cf ? msb : 0); cf = o; }
            f = (uint16_t)((f & ~(CF | OF)) | cf | ((((v & msb) != 0) ^ ((v & (msb >> 1)) != 0)) ? OF : 0)); break;
    case 4: case 6:
        for (unsigned i = 0; i < n; i++) { cf = (v & msb) != 0; v = (v << 1) & mask; }
        f = (uint16_t)((f & ~(CF | OF | SF | ZF | PF | AF)) | cf | szp(v, w) | ((((v & msb) != 0) ^ cf) ? OF : 0));
        break;
    case 5: {
        unsigned of = (v & msb) != 0;
        for (unsigned i = 0; i < n; i++) { cf = v & 1; v >>= 1; }
        f = (uint16_t)((f & ~(CF | OF | SF | ZF | PF | AF)) | cf | szp(v, w) | (of && n == 1 ? OF : 0));
        break;
    }
    case 7:
        for (unsigned i = 0; i < n; i++) { cf = v & 1; v = (v >> 1) | (v & msb); }
        f = (uint16_t)((f & ~(CF | OF | SF | ZF | PF | AF)) | cf | szp(v, w));
        break;
    }
    c->flags = f;
    return (uint16_t)v;
}

/* ---------------------------------------------------------------- */
/* Interruptions                                                      */
/* ---------------------------------------------------------------- */
void i86_interrupt(i86 *c, uint8_t vec)
{
    push(c, c->flags);
    c->flags &= (uint16_t)~(IFL | TF);
    push(c, c->s[I86_CS]);
    push(c, c->ip);
    uint32_t a = (uint32_t)vec * 4;
    c->cyc += 16;
    c->ip = (uint16_t)(c->rd(c->user, a) | (c->rd(c->user, a + 1) << 8));
    c->s[I86_CS] = (uint16_t)(c->rd(c->user, a + 2) | (c->rd(c->user, a + 3) << 8));
}

void i86_reset(i86 *c)
{
    if (!parity_ok) {
        for (int i = 0; i < 256; i++) { int n = 0; for (int b = 0; b < 8; b++) n += (i >> b) & 1; parity[i] = !(n & 1); }
        parity_ok = true;
    }
    for (int i = 0; i < 8; i++) c->r[i] = 0;
    c->s[I86_ES] = c->s[I86_SS] = c->s[I86_DS] = 0;
    c->s[I86_CS] = 0xFFFF;
    c->ip = 0;
    c->flags = 0xF002;
    c->irq_line = c->nmi_pending = c->halted = c->inhibit = 0;
    c->seg_ovr = -1;
}
void i86_set_irq(i86 *c, bool on) { c->irq_line = on; }
void i86_nmi(i86 *c) { c->nmi_pending = 1; }

static bool cond(i86 *c, int cc)
{
    uint16_t f = c->flags;
    bool r;
    switch (cc >> 1) {
    case 0: r = f & OF; break;
    case 1: r = f & CF; break;
    case 2: r = f & ZF; break;
    case 3: r = f & (CF | ZF); break;
    case 4: r = f & SF; break;
    case 5: r = f & PF; break;
    case 6: r = ((f & SF) != 0) != ((f & OF) != 0); break;
    default: r = (f & ZF) || (((f & SF) != 0) != ((f & OF) != 0)); break;
    }
    return (cc & 1) ? !r : r;
}

/* ---------------------------------------------------------------- */
/* Chaines                                                            */
/* ---------------------------------------------------------------- */
static void string_op(i86 *c, uint8_t op, uint8_t rep)
{
    int w = op & 1, sz = w ? 2 : 1;
    int16_t d = (int16_t)((c->flags & DF) ? -sz : sz);
    int src = dseg(c);
    if (rep && !CX) return;
    for (;;) {
        switch (op) {
        case 0xA4: wb(c, I86_ES, DI, rb(c, src, SI)); SI += d; DI += d; break;
        case 0xA5: ww(c, I86_ES, DI, rw(c, src, SI)); SI += d; DI += d; break;
        case 0xA6: { uint8_t a = rb(c, src, SI), b = rb(c, I86_ES, DI); alu(c, 7, a, b, 0); SI += d; DI += d; break; }
        case 0xA7: { uint16_t a = rw(c, src, SI), b = rw(c, I86_ES, DI); alu(c, 7, a, b, 1); SI += d; DI += d; break; }
        case 0xAA: wb(c, I86_ES, DI, AL); DI += d; break;
        case 0xAB: ww(c, I86_ES, DI, AX); DI += d; break;
        case 0xAC: AL = rb(c, src, SI); SI += d; break;
        case 0xAD: AX = rw(c, src, SI); SI += d; break;
        case 0xAE: alu(c, 7, AL, rb(c, I86_ES, DI), 0); DI += d; break;
        case 0xAF: alu(c, 7, AX, rw(c, I86_ES, DI), 1); DI += d; break;
        }
        c->cyc += 4;
        if (!rep) return;
        if (--CX == 0) return;
        if (op == 0xA6 || op == 0xA7 || op == 0xAE || op == 0xAF) {
            if (rep == 0xF3 && !(c->flags & ZF)) return;      /* REPE */
            if (rep == 0xF2 && (c->flags & ZF)) return;       /* REPNE */
        }
    }
}

/* ---------------------------------------------------------------- */
/* Multiplications / divisions                                        */
/* ---------------------------------------------------------------- */
static void grp3(i86 *c, int w)
{
    modrm(c);
    uint16_t v = w ? get_e16(c) : get_e8(c);
    switch (c->reg) {
    case 0: case 1: alu(c, 4, v, w ? f16(c) : f8(c), w); break;            /* TEST */
    case 2: if (w) set_e16(c, (uint16_t)~v); else set_e8(c, (uint8_t)~v); break;
    case 3: { uint16_t r = alu(c, 5, 0, v, w); if (w) set_e16(c, r); else set_e8(c, (uint8_t)r); break; }   /* NEG */
    case 4:                                                                  /* MUL */
        c->flags &= (uint16_t)~(CF | OF);
        if (w) { uint32_t r = (uint32_t)AX * v; AX = (uint16_t)r; DX = (uint16_t)(r >> 16); if (DX) c->flags |= CF | OF; c->cyc += 118; }
        else { AX = (uint16_t)(AL * (uint8_t)v); if (AH) c->flags |= CF | OF; c->cyc += 70; }
        break;
    case 5:                                                                  /* IMUL */
        c->flags &= (uint16_t)~(CF | OF);
        if (w) { int32_t r = (int32_t)(int16_t)AX * (int16_t)v; AX = (uint16_t)r; DX = (uint16_t)((uint32_t)r >> 16); if (r != (int16_t)r) c->flags |= CF | OF; c->cyc += 128; }
        else { int16_t r = (int16_t)((int8_t)AL * (int8_t)v); AX = (uint16_t)r; if (r != (int8_t)r) c->flags |= CF | OF; c->cyc += 80; }
        break;
    case 6:                                                                  /* DIV */
        if (w) {
            uint32_t n = ((uint32_t)DX << 16) | AX;
            if (!v || n / v > 0xFFFF) { i86_interrupt(c, 0); return; }
            AX = (uint16_t)(n / v); DX = (uint16_t)(n % v); c->cyc += 144;
        } else {
            uint16_t n = AX;
            if (!(uint8_t)v || n / (uint8_t)v > 0xFF) { i86_interrupt(c, 0); return; }
            AL = (uint8_t)(n / (uint8_t)v); AH = (uint8_t)(n % (uint8_t)v); c->cyc += 80;
        }
        break;
    case 7:                                                                  /* IDIV */
        if (w) {
            int32_t n = (int32_t)(((uint32_t)DX << 16) | AX), dv = (int16_t)v;
            if (!dv) { i86_interrupt(c, 0); return; }
            int64_t q = (int64_t)n / dv;
            if (q > 32767 || q < -32767) { i86_interrupt(c, 0); return; }
            AX = (uint16_t)q; DX = (uint16_t)(n - q * dv); c->cyc += 165;
        } else {
            int16_t n = (int16_t)AX; int8_t dv = (int8_t)v;
            if (!dv) { i86_interrupt(c, 0); return; }
            int q = n / dv;
            if (q > 127 || q < -127) { i86_interrupt(c, 0); return; }
            AL = (uint8_t)q; AH = (uint8_t)(n - q * dv); c->cyc += 101;
        }
        break;
    }
}

/* ---------------------------------------------------------------- */
/* Execution                                                          */
/* ---------------------------------------------------------------- */
void i86_step(i86 *c)
{
    if (c->nmi_pending) { c->nmi_pending = 0; c->halted = 0; i86_interrupt(c, 2); }
    else if (c->irq_line && (c->flags & IFL) && !c->inhibit) {
        c->halted = 0;
        i86_interrupt(c, c->irq_ack ? c->irq_ack(c->user) : 8);
    }
    c->inhibit = 0;
    if (c->halted) { c->cyc += 8; return; }

    c->seg_ovr = -1;
    uint8_t rep = 0, op;
    for (;;) {
        op = f8(c);
        switch (op) {
        case 0x26: c->seg_ovr = I86_ES; continue;
        case 0x2E: c->seg_ovr = I86_CS; continue;
        case 0x36: c->seg_ovr = I86_SS; continue;
        case 0x3E: c->seg_ovr = I86_DS; continue;
        case 0xF0: continue;
        case 0xF2: case 0xF3: rep = op; continue;
        default: break;
        }
        break;
    }

    if (op < 0x40 && (op & 7) < 6) {                     /* ADD OR ADC SBB AND SUB XOR CMP */
        int a = op >> 3;
        switch (op & 7) {
        case 0: { modrm(c); uint8_t r = (uint8_t)alu(c, a, get_e8(c), *r8p(c, c->reg), 0); if (a != 7) set_e8(c, r); break; }
        case 1: { modrm(c); uint16_t r = alu(c, a, get_e16(c), c->r[c->reg], 1); if (a != 7) set_e16(c, r); break; }
        case 2: { modrm(c); uint8_t r = (uint8_t)alu(c, a, *r8p(c, c->reg), get_e8(c), 0); if (a != 7) *r8p(c, c->reg) = r; break; }
        case 3: { modrm(c); uint16_t r = alu(c, a, c->r[c->reg], get_e16(c), 1); if (a != 7) c->r[c->reg] = r; break; }
        case 4: { uint8_t r = (uint8_t)alu(c, a, AL, f8(c), 0); if (a != 7) AL = r; break; }
        case 5: { uint16_t r = alu(c, a, AX, f16(c), 1); if (a != 7) AX = r; break; }
        }
        c->cyc += 2;
        return;
    }

    switch (op) {
    case 0x06: case 0x0E: case 0x16: case 0x1E: push(c, c->s[op >> 3]); break;
    case 0x07: case 0x0F: case 0x17: case 0x1F:
        c->s[op >> 3] = pop(c);
        if (op == 0x17) c->inhibit = 1;
        break;
    case 0x27: {                                                    /* DAA */
        uint8_t al = AL, old = al; uint16_t f = c->flags & (uint16_t)~(CF | AF);
        if ((al & 0x0F) > 9 || (c->flags & AF)) { al = (uint8_t)(al + 6); f |= AF; }
        if (old > 0x99 || (c->flags & CF)) { al = (uint8_t)(al + 0x60); f |= CF; }
        AL = al; c->flags = (uint16_t)((f & ~(SF | ZF | PF)) | szp(al, 0));
        break;
    }
    case 0x2F: {                                                    /* DAS */
        uint8_t al = AL, old = al; uint16_t f = c->flags & (uint16_t)~(CF | AF);
        if ((al & 0x0F) > 9 || (c->flags & AF)) { if (al < 6) f |= CF; al = (uint8_t)(al - 6); f |= AF; }
        if (old > 0x99 || (c->flags & CF)) { al = (uint8_t)(al - 0x60); f |= CF; }
        AL = al; c->flags = (uint16_t)((f & ~(SF | ZF | PF)) | szp(al, 0));
        break;
    }
    case 0x37: case 0x3F: {                                         /* AAA / AAS */
        uint16_t f = c->flags & (uint16_t)~(CF | AF);
        if ((AL & 0x0F) > 9 || (c->flags & AF)) {
            if (op == 0x37) { AL = (uint8_t)(AL + 6); AH++; } else { AL = (uint8_t)(AL - 6); AH--; }
            f |= CF | AF;
        }
        AL &= 0x0F; c->flags = f;
        break;
    }
    case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
        c->r[op & 7] = incdec(c, c->r[op & 7], 0, 1); break;
    case 0x48: case 0x49: case 0x4A: case 0x4B: case 0x4C: case 0x4D: case 0x4E: case 0x4F:
        c->r[op & 7] = incdec(c, c->r[op & 7], 1, 1); break;
    case 0x50: case 0x51: case 0x52: case 0x53: case 0x55: case 0x56: case 0x57:
        push(c, c->r[op & 7]); break;
    case 0x54: push(c, (uint16_t)(SP - 2)); break;                    /* 8086 : SP deja decremente */
    case 0x58: case 0x59: case 0x5A: case 0x5B: case 0x5C: case 0x5D: case 0x5E: case 0x5F:
        { uint16_t v = pop(c); c->r[op & 7] = v; } break;
    case 0x60: case 0x61: case 0x62: case 0x63: case 0x64: case 0x65: case 0x66: case 0x67:
    case 0x68: case 0x69: case 0x6A: case 0x6B: case 0x6C: case 0x6D: case 0x6E: case 0x6F:
    case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
    case 0x78: case 0x79: case 0x7A: case 0x7B: case 0x7C: case 0x7D: case 0x7E: case 0x7F: {
        int8_t d = (int8_t)f8(c);
        if (cond(c, op & 15)) { c->ip = (uint16_t)(c->ip + d); c->cyc += 12; }
        break;
    }
    case 0x80: case 0x82: { modrm(c); uint8_t a = get_e8(c), b = f8(c); uint8_t r = (uint8_t)alu(c, c->reg, a, b, 0); if (c->reg != 7) set_e8(c, r); break; }
    case 0x81: { modrm(c); uint16_t a = get_e16(c), b = f16(c); uint16_t r = alu(c, c->reg, a, b, 1); if (c->reg != 7) set_e16(c, r); break; }
    case 0x83: { modrm(c); uint16_t a = get_e16(c), b = (uint16_t)(int8_t)f8(c); uint16_t r = alu(c, c->reg, a, b, 1); if (c->reg != 7) set_e16(c, r); break; }
    case 0x84: modrm(c); alu(c, 4, get_e8(c), *r8p(c, c->reg), 0); break;
    case 0x85: modrm(c); alu(c, 4, get_e16(c), c->r[c->reg], 1); break;
    case 0x86: { modrm(c); uint8_t a = get_e8(c); set_e8(c, *r8p(c, c->reg)); *r8p(c, c->reg) = a; break; }
    case 0x87: { modrm(c); uint16_t a = get_e16(c); set_e16(c, c->r[c->reg]); c->r[c->reg] = a; break; }
    case 0x88: modrm(c); set_e8(c, *r8p(c, c->reg)); break;
    case 0x89: modrm(c); set_e16(c, c->r[c->reg]); break;
    case 0x8A: modrm(c); *r8p(c, c->reg) = get_e8(c); break;
    case 0x8B: modrm(c); c->r[c->reg] = get_e16(c); break;
    case 0x8C: modrm(c); set_e16(c, c->s[c->reg & 3]); break;
    case 0x8D: modrm(c); if (c->mod != 3) c->r[c->reg] = c->ea; break;
    case 0x8E: modrm(c); c->s[c->reg & 3] = get_e16(c); if ((c->reg & 3) == I86_SS) c->inhibit = 1; break;
    case 0x8F: { uint16_t v = pop(c); modrm(c); set_e16(c, v); break; }
    case 0x90: break;
    case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97:
        { uint16_t t = AX; AX = c->r[op & 7]; c->r[op & 7] = t; } break;
    case 0x98: AH = (AL & 0x80) ? 0xFF : 0; break;
    case 0x99: DX = (AX & 0x8000) ? 0xFFFF : 0; break;
    case 0x9A: { uint16_t o = f16(c), s = f16(c); push(c, c->s[I86_CS]); push(c, c->ip); c->s[I86_CS] = s; c->ip = o; break; }
    case 0x9B: break;                                                 /* WAIT */
    case 0x9C: push(c, (uint16_t)(c->flags | 0xF002)); break;
    case 0x9D: set_flags(c, pop(c)); break;
    case 0x9E: c->flags = (uint16_t)((c->flags & 0xFF00) | (AH & 0xD5) | 0x02); break;
    case 0x9F: AH = (uint8_t)c->flags; break;
    case 0xA0: AL = rb(c, dseg(c), f16(c)); break;
    case 0xA1: AX = rw(c, dseg(c), f16(c)); break;
    case 0xA2: wb(c, dseg(c), f16(c), AL); break;
    case 0xA3: ww(c, dseg(c), f16(c), AX); break;
    case 0xA4: case 0xA5: case 0xA6: case 0xA7: case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF:
        string_op(c, op, rep); break;
    case 0xA8: alu(c, 4, AL, f8(c), 0); break;
    case 0xA9: alu(c, 4, AX, f16(c), 1); break;
    case 0xB0: case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7:
        *r8p(c, op & 7) = f8(c); break;
    case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0xBD: case 0xBE: case 0xBF:
        c->r[op & 7] = f16(c); break;
    case 0xC0: case 0xC2: { uint16_t n = f16(c); c->ip = pop(c); SP += n; break; }
    case 0xC1: case 0xC3: c->ip = pop(c); break;
    case 0xC4: case 0xC5: {
        modrm(c);
        if (c->mod != 3) {
            c->r[c->reg] = rw(c, c->ea_seg, c->ea);
            c->s[op == 0xC4 ? I86_ES : I86_DS] = rw(c, c->ea_seg, (uint16_t)(c->ea + 2));
        }
        break;
    }
    case 0xC6: modrm(c); set_e8(c, f8(c)); break;
    case 0xC7: modrm(c); set_e16(c, f16(c)); break;
    case 0xC8: case 0xCA: { uint16_t n = f16(c); c->ip = pop(c); c->s[I86_CS] = pop(c); SP += n; break; }
    case 0xC9: case 0xCB: c->ip = pop(c); c->s[I86_CS] = pop(c); break;
    case 0xCC: i86_interrupt(c, 3); break;
    case 0xCD: { uint8_t v = f8(c); i86_interrupt(c, v); break; }
    case 0xCE: if (c->flags & OF) i86_interrupt(c, 4); break;
    case 0xCF: c->ip = pop(c); c->s[I86_CS] = pop(c); set_flags(c, pop(c)); break;
    case 0xD0: case 0xD1: case 0xD2: case 0xD3: {
        int w = op & 1;
        modrm(c);
        unsigned n = (op & 2) ? (CX & 0xFF) : 1;
        if (w) set_e16(c, shift(c, c->reg, get_e16(c), n, 1));
        else set_e8(c, (uint8_t)shift(c, c->reg, get_e8(c), n, 0));
        break;
    }
    case 0xD4: {                                                    /* AAM */
        uint8_t base = f8(c);
        if (!base) { i86_interrupt(c, 0); break; }
        AH = (uint8_t)(AL / base); AL = (uint8_t)(AL % base);
        c->flags = (uint16_t)((c->flags & ~(SF | ZF | PF)) | szp(AL, 0)); c->cyc += 80;
        break;
    }
    case 0xD5: {                                                    /* AAD */
        uint8_t base = f8(c);
        AL = (uint8_t)(AL + AH * base); AH = 0;
        c->flags = (uint16_t)((c->flags & ~(SF | ZF | PF)) | szp(AL, 0)); c->cyc += 56;
        break;
    }
    case 0xD6: AL = (c->flags & CF) ? 0xFF : 0; break;                 /* SALC */
    case 0xD7: AL = rb(c, dseg(c), (uint16_t)(BX + AL)); break;        /* XLAT */
    case 0xD8: case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xDD: case 0xDE: case 0xDF:
        modrm(c); break;                                              /* ESC : pas de 8087 */
    case 0xE0: case 0xE1: case 0xE2: {
        int8_t d = (int8_t)f8(c);
        CX--;
        bool j = CX != 0;
        if (op == 0xE0) j = j && !(c->flags & ZF);
        else if (op == 0xE1) j = j && (c->flags & ZF);
        if (j) { c->ip = (uint16_t)(c->ip + d); c->cyc += 12; }
        break;
    }
    case 0xE3: { int8_t d = (int8_t)f8(c); if (!CX) { c->ip = (uint16_t)(c->ip + d); c->cyc += 12; } break; }
    case 0xE4: { uint8_t p = f8(c); AL = c->in(c->user, p); c->cyc += 4; break; }
    case 0xE5: { uint8_t p = f8(c); AL = c->in(c->user, p); AH = c->in(c->user, (uint16_t)(p + 1)); c->cyc += 8; break; }
    case 0xE6: { uint8_t p = f8(c); c->out(c->user, p, AL); c->cyc += 4; break; }
    case 0xE7: { uint8_t p = f8(c); c->out(c->user, p, AL); c->out(c->user, (uint16_t)(p + 1), AH); c->cyc += 8; break; }
    case 0xE8: { uint16_t d = f16(c); push(c, c->ip); c->ip = (uint16_t)(c->ip + d); break; }
    case 0xE9: { uint16_t d = f16(c); c->ip = (uint16_t)(c->ip + d); c->cyc += 8; break; }
    case 0xEA: { uint16_t o = f16(c), s = f16(c); c->ip = o; c->s[I86_CS] = s; c->cyc += 8; break; }
    case 0xEB: { int8_t d = (int8_t)f8(c); c->ip = (uint16_t)(c->ip + d); c->cyc += 8; break; }
    case 0xEC: AL = c->in(c->user, DX); c->cyc += 4; break;
    case 0xED: AL = c->in(c->user, DX); AH = c->in(c->user, (uint16_t)(DX + 1)); c->cyc += 8; break;
    case 0xEE: c->out(c->user, DX, AL); c->cyc += 4; break;
    case 0xEF: c->out(c->user, DX, AL); c->out(c->user, (uint16_t)(DX + 1), AH); c->cyc += 8; break;
    case 0xF1: break;
    case 0xF4: c->halted = 1; break;
    case 0xF5: c->flags ^= CF; break;
    case 0xF6: grp3(c, 0); break;
    case 0xF7: grp3(c, 1); break;
    case 0xF8: c->flags &= (uint16_t)~CF; break;
    case 0xF9: c->flags |= CF; break;
    case 0xFA: c->flags &= (uint16_t)~IFL; break;
    case 0xFB: c->flags |= IFL; c->inhibit = 1; break;
    case 0xFC: c->flags &= (uint16_t)~DF; break;
    case 0xFD: c->flags |= DF; break;
    case 0xFE: {
        modrm(c);
        if (c->reg < 2) set_e8(c, (uint8_t)incdec(c, get_e8(c), c->reg, 0));
        break;
    }
    case 0xFF: {
        modrm(c);
        switch (c->reg) {
        case 0: case 1: set_e16(c, incdec(c, get_e16(c), c->reg, 1)); break;
        case 2: { uint16_t t = get_e16(c); push(c, c->ip); c->ip = t; break; }
        case 3: if (c->mod != 3) {
                    uint16_t o = rw(c, c->ea_seg, c->ea), s = rw(c, c->ea_seg, (uint16_t)(c->ea + 2));
                    push(c, c->s[I86_CS]); push(c, c->ip); c->s[I86_CS] = s; c->ip = o;
                } break;
        case 4: c->ip = get_e16(c); break;
        case 5: if (c->mod != 3) {
                    uint16_t o = rw(c, c->ea_seg, c->ea), s = rw(c, c->ea_seg, (uint16_t)(c->ea + 2));
                    c->s[I86_CS] = s; c->ip = o;
                } break;
        default: { uint16_t v = get_e16(c); if (c->mod == 3 && c->rm == I86_SP) v = (uint16_t)(SP - 2); push(c, v); break; }
        }
        break;
    }
    default: break;
    }
    c->cyc += 2;
}

void i86_run(i86 *c, uint32_t until)
{
    while (c->cyc < until) i86_step(c);
}
