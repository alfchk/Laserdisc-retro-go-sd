#pragma GCC optimize ("O2")
/* m6809.c : Motorola 6809 (jeu d'instructions documente) ecrit pour ce core.
   Temps : nombre de cycles par instruction d'apres la fiche Motorola (approche par mode). */
#include "m6809.h"

static inline __attribute__((always_inline)) uint8_t mrd(m6809 *c, uint16_t a)
{
    if (c->mem && (a >= c->rd_hi || a < c->rd_lo)) return c->mem[a];
    return c->read(c->userdata, a);
}
static inline void mwr(m6809 *c, uint16_t a, uint8_t v)
{
    if (c->mem && a < c->wr_lo) { c->mem[a] = v; return; }
    c->write(c->userdata, a, v);
}
#define RD(a)     mrd(c, (uint16_t)(a))
#define WR(a, v)  mwr(c, (uint16_t)(a), (uint8_t)(v))
#define D         ((uint16_t)((c->a << 8) | c->b))
#define SETD(v)   do { uint16_t _v = (uint16_t)(v); c->a = (uint8_t)(_v >> 8); c->b = (uint8_t)_v; } while (0)

static inline uint16_t rd16(m6809 *c, uint16_t a) { return (uint16_t)((RD(a) << 8) | RD((uint16_t)(a + 1))); }
static inline void wr16(m6809 *c, uint16_t a, uint16_t v) { WR(a, v >> 8); WR((uint16_t)(a + 1), v); }
static inline __attribute__((always_inline)) uint8_t fetch(m6809 *c) { return RD(c->pc++); }
static inline uint16_t fetch16(m6809 *c) { uint16_t v = rd16(c, c->pc); c->pc += 2; return v; }

static inline void push8s(m6809 *c, uint8_t v) { c->s--; WR(c->s, v); }
static inline void push16s(m6809 *c, uint16_t v) { push8s(c, (uint8_t)v); push8s(c, (uint8_t)(v >> 8)); }
static inline uint8_t pull8s(m6809 *c) { return RD(c->s++); }
static inline uint16_t pull16s(m6809 *c) { uint16_t h = pull8s(c); return (uint16_t)((h << 8) | pull8s(c)); }

/* drapeaux */
static inline __attribute__((always_inline)) void nz8(m6809 *c, uint8_t r) { c->cc = (uint8_t)((c->cc & ~(M09_N | M09_Z)) | (r & 0x80 ? M09_N : 0) | (r ? 0 : M09_Z)); }
static inline __attribute__((always_inline)) void nz16(m6809 *c, uint16_t r) { c->cc = (uint8_t)((c->cc & ~(M09_N | M09_Z)) | (r & 0x8000 ? M09_N : 0) | (r ? 0 : M09_Z)); }
static inline __attribute__((always_inline)) void ld8(m6809 *c, uint8_t r) { nz8(c, r); c->cc &= (uint8_t)~M09_V; }
static inline __attribute__((always_inline)) void ld16(m6809 *c, uint16_t r) { nz16(c, r); c->cc &= (uint8_t)~M09_V; }

static uint8_t add8(m6809 *c, uint8_t a, uint8_t b, int cin)
{
    unsigned r = (unsigned)a + b + cin;
    uint8_t cc = c->cc & (uint8_t)~(M09_H | M09_N | M09_Z | M09_V | M09_C);
    if (((a & 0x0F) + (b & 0x0F) + cin) & 0x10) cc |= M09_H;
    if (r & 0x100) cc |= M09_C;
    if (~(a ^ b) & (a ^ r) & 0x80) cc |= M09_V;
    if (r & 0x80) cc |= M09_N;
    if (!(r & 0xFF)) cc |= M09_Z;
    c->cc = cc;
    return (uint8_t)r;
}
static uint8_t sub8(m6809 *c, uint8_t a, uint8_t b, int bin)
{
    unsigned r = (unsigned)a - b - bin;
    uint8_t cc = c->cc & (uint8_t)~(M09_N | M09_Z | M09_V | M09_C);
    if (r & 0x100) cc |= M09_C;
    if ((a ^ b) & (a ^ r) & 0x80) cc |= M09_V;
    if (r & 0x80) cc |= M09_N;
    if (!(r & 0xFF)) cc |= M09_Z;
    c->cc = cc;
    return (uint8_t)r;
}
static uint16_t add16(m6809 *c, uint16_t a, uint16_t b)
{
    uint32_t r = (uint32_t)a + b;
    uint8_t cc = c->cc & (uint8_t)~(M09_N | M09_Z | M09_V | M09_C);
    if (r & 0x10000) cc |= M09_C;
    if (~(a ^ b) & (a ^ r) & 0x8000) cc |= M09_V;
    if (r & 0x8000) cc |= M09_N;
    if (!(r & 0xFFFF)) cc |= M09_Z;
    c->cc = cc;
    return (uint16_t)r;
}
static uint16_t sub16(m6809 *c, uint16_t a, uint16_t b)
{
    uint32_t r = (uint32_t)a - b;
    uint8_t cc = c->cc & (uint8_t)~(M09_N | M09_Z | M09_V | M09_C);
    if (r & 0x10000) cc |= M09_C;
    if ((a ^ b) & (a ^ r) & 0x8000) cc |= M09_V;
    if (r & 0x8000) cc |= M09_N;
    if (!(r & 0xFFFF)) cc |= M09_Z;
    c->cc = cc;
    return (uint16_t)r;
}

/* operations lecture-modification-ecriture (NEG COM LSR ROR ASR ASL ROL DEC INC TST CLR) */
static uint8_t rmw(m6809 *c, int op, uint8_t v)
{
    uint8_t r, cc = c->cc;
    switch (op) {
    case 0x0: r = (uint8_t)(0 - v);                                   /* NEG */
        cc &= (uint8_t)~(M09_V | M09_C);
        if (v == 0x80) cc |= M09_V;
        if (v) cc |= M09_C;
        c->cc = cc; nz8(c, r); return r;
    case 0x3: r = (uint8_t)~v; c->cc = (uint8_t)((cc & ~M09_V) | M09_C); nz8(c, r); return r;   /* COM */
    case 0x4: r = v >> 1; c->cc = (uint8_t)((cc & ~M09_C) | (v & 1)); nz8(c, r); return r;      /* LSR */
    case 0x6: r = (uint8_t)((v >> 1) | (cc & M09_C ? 0x80 : 0));                                 /* ROR */
        c->cc = (uint8_t)((cc & ~M09_C) | (v & 1)); nz8(c, r); return r;
    case 0x7: r = (uint8_t)((v >> 1) | (v & 0x80)); c->cc = (uint8_t)((cc & ~M09_C) | (v & 1)); nz8(c, r); return r; /* ASR */
    case 0x8: r = (uint8_t)(v << 1);                                                             /* ASL */
        c->cc = (uint8_t)((cc & ~(M09_C | M09_V)) | (v & 0x80 ? M09_C : 0) | (((v ^ (v << 1)) & 0x80) ? M09_V : 0));
        nz8(c, r); return r;
    case 0x9: r = (uint8_t)((v << 1) | (cc & M09_C));                                            /* ROL */
        c->cc = (uint8_t)((cc & ~(M09_C | M09_V)) | (v & 0x80 ? M09_C : 0) | (((v ^ (v << 1)) & 0x80) ? M09_V : 0));
        nz8(c, r); return r;
    case 0xA: r = (uint8_t)(v - 1); c->cc = (uint8_t)((cc & ~M09_V) | (v == 0x80 ? M09_V : 0)); nz8(c, r); return r; /* DEC */
    case 0xC: r = (uint8_t)(v + 1); c->cc = (uint8_t)((cc & ~M09_V) | (v == 0x7F ? M09_V : 0)); nz8(c, r); return r; /* INC */
    case 0xD: ld8(c, v); return v;                                                               /* TST */
    case 0xF: c->cc = (uint8_t)((cc & ~(M09_N | M09_V | M09_C)) | M09_Z); return 0;               /* CLR */
    }
    return v;
}

/* registres de TFR/EXG */
static uint16_t reg_get(m6809 *c, int r)
{
    switch (r) {
    case 0: return D; case 1: return c->x; case 2: return c->y; case 3: return c->u;
    case 4: return c->s; case 5: return c->pc;
    case 8: return 0xFF00 | c->a; case 9: return 0xFF00 | c->b;
    case 10: return 0xFF00 | c->cc; case 11: return 0xFF00 | c->dp;
    }
    return 0xFFFF;
}
static void reg_set(m6809 *c, int r, uint16_t v)
{
    switch (r) {
    case 0: SETD(v); break; case 1: c->x = v; break; case 2: c->y = v; break; case 3: c->u = v; break;
    case 4: c->s = v; c->nmi_armed = 1; break; case 5: c->pc = v; break;
    case 8: c->a = (uint8_t)v; break; case 9: c->b = (uint8_t)v; break;
    case 10: c->cc = (uint8_t)v; break; case 11: c->dp = (uint8_t)v; break;
    }
}

/* adresse effective en mode indexe (cycles supplementaires ajoutes a c->cyc) */
static uint16_t indexed(m6809 *c)
{
    uint8_t pb = fetch(c);
    uint16_t *rp;
    switch ((pb >> 5) & 3) { case 0: rp = &c->x; break; case 1: rp = &c->y; break; case 2: rp = &c->u; break; default: rp = &c->s; break; }
    uint16_t ea;
    if (!(pb & 0x80)) {                               /* deplacement 5 bits */
        int off = pb & 0x1F; if (off & 0x10) off -= 0x20;
        c->cyc += 1;
        return (uint16_t)(*rp + off);
    }
    switch (pb & 0x0F) {
    case 0x0: ea = *rp; *rp += 1; c->cyc += 2; break;
    case 0x1: ea = *rp; *rp += 2; c->cyc += 3; break;
    case 0x2: *rp -= 1; ea = *rp; c->cyc += 2; break;
    case 0x3: *rp -= 2; ea = *rp; c->cyc += 3; break;
    case 0x4: ea = *rp; break;
    case 0x5: ea = (uint16_t)(*rp + (int8_t)c->b); c->cyc += 1; break;
    case 0x6: ea = (uint16_t)(*rp + (int8_t)c->a); c->cyc += 1; break;
    case 0x8: ea = (uint16_t)(*rp + (int8_t)fetch(c)); c->cyc += 1; break;
    case 0x9: ea = (uint16_t)(*rp + fetch16(c)); c->cyc += 4; break;
    case 0xB: ea = (uint16_t)(*rp + D); c->cyc += 4; break;
    case 0xC: { int8_t o = (int8_t)fetch(c); ea = (uint16_t)(c->pc + o); c->cyc += 1; break; }
    case 0xD: { uint16_t o = fetch16(c); ea = (uint16_t)(c->pc + o); c->cyc += 5; break; }
    case 0xF: ea = fetch16(c); c->cyc += 5; break;
    default: ea = *rp; break;                         /* 7, A, E : non documentes */
    }
    if (pb & 0x10) { ea = rd16(c, ea); c->cyc += 3; }
    if (rp == &c->s && (pb & 0x0F) <= 3) c->nmi_armed = 1;
    return ea;
}

/* adresse selon le mode (bits 4-5 de l'opcode : 0 immediat, 1 direct, 2 indexe, 3 etendu) */
static uint16_t ea_mode(m6809 *c, int mode, int wide)
{
    switch (mode) {
    case 0: { uint16_t a = c->pc; c->pc += wide ? 2 : 1; return a; }
    case 1: return (uint16_t)((c->dp << 8) | fetch(c));
    case 2: return indexed(c);
    default: return fetch16(c);
    }
}

static void push_all(m6809 *c)
{
    push16s(c, c->pc); push16s(c, c->u); push16s(c, c->y); push16s(c, c->x);
    push8s(c, c->dp); push8s(c, c->b); push8s(c, c->a); push8s(c, c->cc);
}

static void psh(m6809 *c, uint16_t *sp, uint16_t other, uint8_t pb)
{
#define P8(v)  do { (*sp)--; WR(*sp, (v)); c->cyc++; } while (0)
#define P16(v) do { P8((uint8_t)(v)); P8((uint8_t)((v) >> 8)); } while (0)
    if (pb & 0x80) P16(c->pc);
    if (pb & 0x40) P16(other);
    if (pb & 0x20) P16(c->y);
    if (pb & 0x10) P16(c->x);
    if (pb & 0x08) P8(c->dp);
    if (pb & 0x04) P8(c->b);
    if (pb & 0x02) P8(c->a);
    if (pb & 0x01) P8(c->cc);
#undef P8
#undef P16
}
static void pul(m6809 *c, uint16_t *sp, uint16_t *other, uint8_t pb)
{
#define G8()  (c->cyc++, RD((*sp)++))
    if (pb & 0x01) c->cc = G8();
    if (pb & 0x02) c->a = G8();
    if (pb & 0x04) c->b = G8();
    if (pb & 0x08) c->dp = G8();
    if (pb & 0x10) { uint16_t h = G8(); c->x = (uint16_t)((h << 8) | G8()); }
    if (pb & 0x20) { uint16_t h = G8(); c->y = (uint16_t)((h << 8) | G8()); }
    if (pb & 0x40) { uint16_t h = G8(); *other = (uint16_t)((h << 8) | G8()); }
    if (pb & 0x80) { uint16_t h = G8(); c->pc = (uint16_t)((h << 8) | G8()); }
#undef G8
}

static int cond(m6809 *c, int k)
{
    uint8_t f = c->cc;
    int n = !!(f & M09_N), z = !!(f & M09_Z), v = !!(f & M09_V), cy = !!(f & M09_C);
    switch (k & 0xF) {
    case 0x0: return 1;            case 0x1: return 0;
    case 0x2: return !(cy | z);    case 0x3: return cy | z;
    case 0x4: return !cy;          case 0x5: return cy;
    case 0x6: return !z;           case 0x7: return z;
    case 0x8: return !v;           case 0x9: return v;
    case 0xA: return !n;           case 0xB: return n;
    case 0xC: return n == v;       case 0xD: return n != v;
    case 0xE: return !z && n == v; default: return z || n != v;
    }
}

void m6809_reset(m6809 *c)
{
    c->dp = 0; c->cc = M09_I | M09_F;
    c->nmi_pending = 0; c->nmi_armed = 0; c->wait = 0;
    c->pc = rd16(c, 0xFFFE);
}
void m6809_nmi(m6809 *c) { if (c->nmi_armed) c->nmi_pending = 1; }
void m6809_set_irq(m6809 *c, int on) { c->irq_line = (uint8_t)(on != 0); }
void m6809_set_firq(m6809 *c, int on) { c->firq_line = (uint8_t)(on != 0); }

static int interrupts(m6809 *c)
{
    if (c->nmi_pending) {
        c->nmi_pending = 0;
        if (c->wait != 1) { c->cc |= M09_E; push_all(c); }
        c->wait = 0;
        c->cc |= M09_I | M09_F; c->pc = rd16(c, 0xFFFC); c->cyc += 19;
        return 1;
    }
    if (c->firq_line && !(c->cc & M09_F)) {
        if (c->wait != 1) { c->cc &= (uint8_t)~M09_E; push16s(c, c->pc); push8s(c, c->cc); c->cyc += 10; }
        c->wait = 0;
        c->cc |= M09_I | M09_F; c->pc = rd16(c, 0xFFF6);
        return 1;
    }
    if (c->irq_line && !(c->cc & M09_I)) {
        if (c->wait != 1) { c->cc |= M09_E; push_all(c); c->cyc += 19; }
        c->wait = 0;
        c->cc |= M09_I; c->pc = rd16(c, 0xFFF8);
        return 1;
    }
    return 0;
}

static void page2(m6809 *c);
static void page3(m6809 *c);

void m6809_step(m6809 *c)
{
    if (c->wait == 2) {                               /* SYNC : toute ligne active reveille */
        if (!(c->nmi_pending || c->irq_line || c->firq_line)) { c->cyc += 4; return; }
        c->wait = 0;
    }
    if (interrupts(c)) return;
    if (c->wait == 1) { c->cyc += 4; return; }        /* CWAI : attente */

    uint8_t op = fetch(c);
    uint8_t hi = op >> 4, lo = op & 0x0F;

    /* 0x00-0x0F (direct), 0x40/0x50 (A/B), 0x60 (indexe), 0x70 (etendu) : lecture-modification-ecriture */
    if (hi == 0x0 || hi == 0x6 || hi == 0x7) {
        uint16_t ea = hi == 0x0 ? (uint16_t)((c->dp << 8) | fetch(c)) : hi == 0x6 ? indexed(c) : fetch16(c);
        if (lo == 0xE) { c->pc = ea; c->cyc += hi == 0x7 ? 4 : 3; return; }   /* JMP */
        if (lo == 0x1 || lo == 0x2 || lo == 0x5 || lo == 0xB) { c->cyc += 2; return; }
        if (lo == 0xF) { RD(ea); WR(ea, rmw(c, 0xF, 0)); }
        else if (lo == 0xD) rmw(c, 0xD, RD(ea));
        else WR(ea, rmw(c, lo, RD(ea)));
        c->cyc += hi == 0x7 ? 7 : 6;
        return;
    }
    if (hi == 0x4 || hi == 0x5) {
        uint8_t *r = hi == 0x4 ? &c->a : &c->b;
        if (lo != 0x1 && lo != 0x2 && lo != 0x5 && lo != 0xB && lo != 0xE) *r = rmw(c, lo, *r);
        c->cyc += 2;
        return;
    }
    if (hi == 0x2) {                                  /* branches courtes */
        int8_t o = (int8_t)fetch(c);
        if (cond(c, lo)) c->pc = (uint16_t)(c->pc + o);
        c->cyc += 3;
        return;
    }
    if (hi >= 0x8) {                                  /* operations A/B/D/X/U a 4 modes */
        int mode = (op >> 4) & 3, isb = op >= 0xC0;
        uint8_t *r = isb ? &c->b : &c->a;
        int base8 = mode == 0 ? 2 : mode == 3 ? 5 : 4;
        switch (lo) {
        case 0x0: { uint16_t a = ea_mode(c, mode, 0); *r = sub8(c, *r, RD(a), 0); c->cyc += base8; return; }  /* SUB */
        case 0x1: { uint16_t a = ea_mode(c, mode, 0); sub8(c, *r, RD(a), 0); c->cyc += base8; return; }       /* CMP */
        case 0x2: { uint16_t a = ea_mode(c, mode, 0); *r = sub8(c, *r, RD(a), c->cc & M09_C); c->cyc += base8; return; } /* SBC */
        case 0x3: { uint16_t a = ea_mode(c, mode, 1), v = rd16(c, a);                                         /* SUBD / ADDD */
            SETD(isb ? add16(c, D, v) : sub16(c, D, v)); c->cyc += base8 + 2; return; }
        case 0x4: { uint16_t a = ea_mode(c, mode, 0); *r &= RD(a); ld8(c, *r); c->cyc += base8; return; }     /* AND */
        case 0x5: { uint16_t a = ea_mode(c, mode, 0); ld8(c, (uint8_t)(*r & RD(a))); c->cyc += base8; return; } /* BIT */
        case 0x6: { uint16_t a = ea_mode(c, mode, 0); *r = RD(a); ld8(c, *r); c->cyc += base8; return; }      /* LD */
        case 0x7: { if (!mode) { c->cyc += 2; return; } uint16_t a = ea_mode(c, mode, 0); WR(a, *r); ld8(c, *r); c->cyc += base8; return; } /* ST */
        case 0x8: { uint16_t a = ea_mode(c, mode, 0); *r ^= RD(a); ld8(c, *r); c->cyc += base8; return; }     /* EOR */
        case 0x9: { uint16_t a = ea_mode(c, mode, 0); *r = add8(c, *r, RD(a), c->cc & M09_C); c->cyc += base8; return; } /* ADC */
        case 0xA: { uint16_t a = ea_mode(c, mode, 0); *r |= RD(a); ld8(c, *r); c->cyc += base8; return; }     /* OR */
        case 0xB: { uint16_t a = ea_mode(c, mode, 0); *r = add8(c, *r, RD(a), 0); c->cyc += base8; return; }  /* ADD */
        case 0xC: { uint16_t a = ea_mode(c, mode, 1), v = rd16(c, a);
            if (isb) { SETD(v); ld16(c, v); c->cyc += base8 + 1; }                                            /* LDD */
            else { sub16(c, c->x, v); c->cyc += base8 + 2; }                                                  /* CMPX */
            return; }
        case 0xD:
            if (isb) { if (!mode) { c->cyc += 2; return; } uint16_t a = ea_mode(c, mode, 1); wr16(c, a, D); ld16(c, D); c->cyc += base8 + 1; return; } /* STD */
            if (!mode) { int8_t o = (int8_t)fetch(c); push16s(c, c->pc); c->pc = (uint16_t)(c->pc + o); c->cyc += 7; return; } /* BSR */
            { uint16_t a = ea_mode(c, mode, 1); push16s(c, c->pc); c->pc = a; c->cyc += mode == 3 ? 8 : 7; return; }      /* JSR */
        case 0xE: { uint16_t a = ea_mode(c, mode, 1), v = rd16(c, a);                                         /* LDX / LDU */
            if (isb) c->u = v; else c->x = v; ld16(c, v); c->cyc += base8 + 1; return; }
        case 0xF: { if (!mode) { c->cyc += 2; return; } uint16_t a = ea_mode(c, mode, 1), v = isb ? c->u : c->x; /* STX / STU */
            wr16(c, a, v); ld16(c, v); c->cyc += base8 + 1; return; }
        }
        return;
    }
    /* 0x10-0x1F, 0x30-0x3F */
    switch (op) {
    case 0x10: page2(c); return;
    case 0x11: page3(c); return;
    case 0x12: c->cyc += 2; return;                                         /* NOP */
    case 0x13: c->wait = 2; c->cyc += 4; return;                            /* SYNC */
    case 0x16: { uint16_t o = fetch16(c); c->pc = (uint16_t)(c->pc + o); c->cyc += 5; return; }               /* LBRA */
    case 0x17: { uint16_t o = fetch16(c); push16s(c, c->pc); c->pc = (uint16_t)(c->pc + o); c->cyc += 9; return; } /* LBSR */
    case 0x19: {                                                            /* DAA */
        uint8_t a = c->a, cf = 0, lsn = a & 0x0F, msn = a >> 4;
        if ((c->cc & M09_H) || lsn > 9) cf |= 0x06;
        if ((c->cc & M09_C) || msn > 9 || (msn > 8 && lsn > 9)) cf |= 0x60;
        unsigned r = (unsigned)a + cf;
        c->a = (uint8_t)r;
        c->cc = (uint8_t)((c->cc & ~(M09_V)) | ((r & 0x100) ? M09_C : 0));
        nz8(c, c->a); c->cyc += 2; return; }
    case 0x1A: c->cc |= fetch(c); c->cyc += 3; return;                      /* ORCC */
    case 0x1C: c->cc &= fetch(c); c->cyc += 3; return;                      /* ANDCC */
    case 0x1D: c->a = c->b & 0x80 ? 0xFF : 0x00; nz16(c, D); c->cyc += 2; return; /* SEX */
    case 0x1E: { uint8_t pb = fetch(c); uint16_t v1 = reg_get(c, pb >> 4), v2 = reg_get(c, pb & 0xF);  /* EXG */
        reg_set(c, pb >> 4, v2); reg_set(c, pb & 0xF, v1); c->cyc += 8; return; }
    case 0x1F: { uint8_t pb = fetch(c); reg_set(c, pb & 0xF, reg_get(c, pb >> 4)); c->cyc += 6; return; }  /* TFR */
    case 0x30: c->x = indexed(c); c->cc = (uint8_t)((c->cc & ~M09_Z) | (c->x ? 0 : M09_Z)); c->cyc += 4; return; /* LEAX */
    case 0x31: c->y = indexed(c); c->cc = (uint8_t)((c->cc & ~M09_Z) | (c->y ? 0 : M09_Z)); c->cyc += 4; return; /* LEAY */
    case 0x32: c->s = indexed(c); c->nmi_armed = 1; c->cyc += 4; return;    /* LEAS */
    case 0x33: c->u = indexed(c); c->cyc += 4; return;                      /* LEAU */
    case 0x34: { uint8_t pb = fetch(c); psh(c, &c->s, c->u, pb); c->cyc += 5; return; }   /* PSHS */
    case 0x35: { uint8_t pb = fetch(c); pul(c, &c->s, &c->u, pb); c->cyc += 5; return; }  /* PULS */
    case 0x36: { uint8_t pb = fetch(c); psh(c, &c->u, c->s, pb); c->cyc += 5; return; }   /* PSHU */
    case 0x37: { uint8_t pb = fetch(c); pul(c, &c->u, &c->s, pb); c->cyc += 5; return; }  /* PULU */
    case 0x39: c->pc = pull16s(c); c->cyc += 5; return;                     /* RTS */
    case 0x3A: c->x = (uint16_t)(c->x + c->b); c->cyc += 3; return;         /* ABX */
    case 0x3B:                                                              /* RTI */
        c->cc = pull8s(c);
        if (c->cc & M09_E) {
            c->a = pull8s(c); c->b = pull8s(c); c->dp = pull8s(c);
            c->x = pull16s(c); c->y = pull16s(c); c->u = pull16s(c); c->cyc += 9;
        }
        c->pc = pull16s(c); c->cyc += 6; return;
    case 0x3C: c->cc &= fetch(c); c->cc |= M09_E; push_all(c); c->wait = 1; c->cyc += 20; return; /* CWAI */
    case 0x3D: { uint16_t r = (uint16_t)(c->a * c->b); SETD(r);             /* MUL */
        c->cc = (uint8_t)((c->cc & ~(M09_Z | M09_C)) | (r ? 0 : M09_Z) | (r & 0x80 ? M09_C : 0)); c->cyc += 11; return; }
    case 0x3F: c->cc |= M09_E; push_all(c); c->cc |= M09_I | M09_F; c->pc = rd16(c, 0xFFFA); c->cyc += 19; return; /* SWI */
    default: c->cyc += 2; return;                                           /* non documente : ignore */
    }
}

static void page2(m6809 *c)
{
    uint8_t op = fetch(c);
    uint8_t hi = op >> 4, lo = op & 0x0F;
    if (hi == 0x2) {                                  /* branches longues */
        uint16_t o = fetch16(c);
        if (cond(c, lo)) { c->pc = (uint16_t)(c->pc + o); c->cyc += 6; } else c->cyc += 5;
        return;
    }
    if (op == 0x3F) { c->cc |= M09_E; push_all(c); c->pc = rd16(c, 0xFFF4); c->cyc += 20; return; }  /* SWI2 */
    if (hi >= 0x8) {
        int mode = (op >> 4) & 3, isb = op >= 0xC0;
        int base = mode == 0 ? 4 : mode == 3 ? 7 : 6;
        switch (lo) {
        case 0x3: if (!isb) { uint16_t a = ea_mode(c, mode, 1); sub16(c, D, rd16(c, a)); c->cyc += base + 1; } return;   /* CMPD */
        case 0xC: if (!isb) { uint16_t a = ea_mode(c, mode, 1); sub16(c, c->y, rd16(c, a)); c->cyc += base + 1; } return; /* CMPY */
        case 0xE: { uint16_t a = ea_mode(c, mode, 1), v = rd16(c, a);                                 /* LDY / LDS */
            if (isb) { c->s = v; c->nmi_armed = 1; } else c->y = v; ld16(c, v); c->cyc += base; return; }
        case 0xF: { if (!mode) return; uint16_t a = ea_mode(c, mode, 1), v = isb ? c->s : c->y;      /* STY / STS */
            wr16(c, a, v); ld16(c, v); c->cyc += base; return; }
        }
    }
    c->cyc += 2;
}

static void page3(m6809 *c)
{
    uint8_t op = fetch(c);
    if (op == 0x3F) { c->cc |= M09_E; push_all(c); c->pc = rd16(c, 0xFFF2); c->cyc += 20; return; }  /* SWI3 */
    if (op >= 0x80 && op < 0xC0) {
        int mode = (op >> 4) & 3;
        int base = mode == 0 ? 5 : mode == 3 ? 8 : 7;
        if ((op & 0x0F) == 0x3) { uint16_t a = ea_mode(c, mode, 1); sub16(c, c->u, rd16(c, a)); c->cyc += base; return; } /* CMPU */
        if ((op & 0x0F) == 0xC) { uint16_t a = ea_mode(c, mode, 1); sub16(c, c->s, rd16(c, a)); c->cyc += base; return; } /* CMPS */
    }
    c->cyc += 2;
}
