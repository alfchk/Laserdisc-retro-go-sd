#pragma GCC optimize ("O2")
/* m6502.c : processeur 6502 NMOS ecrit pour ce core (opcodes officiels,
 * mode decimal ; les opcodes illegaux sont traites comme des NOP). */
#include "m6502.h"

enum { FC = 0x01, FZ = 0x02, FI = 0x04, FD = 0x08, FB = 0x10, FU = 0x20, FV = 0x40, FN = 0x80 };

static const uint8_t cyc_tab[256] = {
/*      0 1 2 3 4 5 6 7 8 9 A B C D E F */
/*0*/   7,6,2,8,3,3,5,5,3,2,2,2,4,4,6,6,
/*1*/   2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
/*2*/   6,6,2,8,3,3,5,5,4,2,2,2,4,4,6,6,
/*3*/   2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
/*4*/   6,6,2,8,3,3,5,5,3,2,2,2,3,4,6,6,
/*5*/   2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
/*6*/   6,6,2,8,3,3,5,5,4,2,2,2,5,4,6,6,
/*7*/   2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
/*8*/   2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4,
/*9*/   2,6,2,6,4,4,4,4,2,5,2,5,5,5,5,5,
/*A*/   2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4,
/*B*/   2,5,2,5,4,4,4,4,2,4,2,4,4,4,4,4,
/*C*/   2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6,
/*D*/   2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
/*E*/   2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6,
/*F*/   2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
};

#define RD(a)    c->read(c->userdata, (uint16_t)(a))
#define WR(a, v) c->write(c->userdata, (uint16_t)(a), (uint8_t)(v))

static inline uint16_t rd16(m6502 *c, uint16_t a) { return (uint16_t)(RD(a) | (RD((uint16_t)(a + 1)) << 8)); }
static inline uint16_t rd16zp(m6502 *c, uint8_t a) { return (uint16_t)(RD(a) | (RD((uint8_t)(a + 1)) << 8)); }
static inline void push(m6502 *c, uint8_t v) { WR(0x100 | c->sp, v); c->sp--; }
static inline uint8_t pop(m6502 *c) { c->sp++; return RD(0x100 | c->sp); }
static inline void nz(m6502 *c, uint8_t v) { c->p = (uint8_t)((c->p & ~(FN | FZ)) | (v & FN) | (v ? 0 : FZ)); }

void m6502_reset(m6502 *c)
{
    c->a = c->x = c->y = 0;
    c->sp = 0xFD;
    c->p = FI | FU;
    c->nmi_pending = 0;
    c->irq_line = 0;
    c->irq_hold = 0;
    c->pc = rd16(c, 0xFFFC);
    c->cyc += 7;
}

void m6502_nmi(m6502 *c) { c->nmi_pending = 1; }
void m6502_set_irq(m6502 *c, int on) { c->irq_line = (uint8_t)(on ? 1 : 0); }
void m6502_irq_hold(m6502 *c) { c->irq_hold = 1; }

static void interrupt(m6502 *c, uint16_t vec, int brk)
{
    push(c, (uint8_t)(c->pc >> 8));
    push(c, (uint8_t)c->pc);
    push(c, (uint8_t)((c->p | FU) & ~FB) | (brk ? FB : 0));
    c->p |= FI;
    c->pc = rd16(c, vec);
    c->cyc += 7;
}

static void adc(m6502 *c, uint8_t v)
{
    unsigned cin = c->p & FC;
    if (c->p & FD) {
        unsigned lo = (c->a & 0x0F) + (v & 0x0F) + cin;
        unsigned hi = (c->a >> 4) + (v >> 4);
        if (lo > 9) { lo += 6; hi++; }
        uint8_t bin = (uint8_t)(c->a + v + cin);
        c->p &= ~(FN | FZ | FV | FC);
        if (!bin) c->p |= FZ;
        if (hi & 8) c->p |= FN;
        if (~(c->a ^ v) & (c->a ^ (hi << 4)) & 0x80) c->p |= FV;
        if (hi > 9) { hi += 6; c->p |= FC; }
        c->a = (uint8_t)((hi << 4) | (lo & 0x0F));
    } else {
        unsigned r = c->a + v + cin;
        c->p &= ~(FV | FC);
        if (~(c->a ^ v) & (c->a ^ r) & 0x80) c->p |= FV;
        if (r > 0xFF) c->p |= FC;
        c->a = (uint8_t)r;
        nz(c, c->a);
    }
}

static void sbc(m6502 *c, uint8_t v)
{
    unsigned bor = (c->p & FC) ? 0 : 1;
    unsigned r = c->a - v - bor;
    uint8_t flags = c->p & ~(FN | FZ | FV | FC);
    if ((c->a ^ v) & (c->a ^ r) & 0x80) flags |= FV;
    if (r < 0x100) flags |= FC;
    if (!(r & 0xFF)) flags |= FZ;
    if (r & 0x80) flags |= FN;
    if (c->p & FD) {
        int lo = (c->a & 0x0F) - (v & 0x0F) - (int)bor;
        int hi = (c->a >> 4) - (v >> 4);
        if (lo < 0) { lo -= 6; hi--; }
        if (hi < 0) hi -= 6;
        c->a = (uint8_t)((hi << 4) | (lo & 0x0F));
    } else c->a = (uint8_t)r;
    c->p = flags;
}

static inline void cmp(m6502 *c, uint8_t r, uint8_t v)
{
    unsigned t = r - v;
    c->p = (uint8_t)((c->p & ~(FN | FZ | FC)) | (r >= v ? FC : 0) | ((t & 0xFF) ? 0 : FZ) | (t & FN));
}

static inline uint8_t asl(m6502 *c, uint8_t v) { c->p = (uint8_t)((c->p & ~FC) | (v >> 7)); v <<= 1; nz(c, v); return v; }
static inline uint8_t lsr(m6502 *c, uint8_t v) { c->p = (uint8_t)((c->p & ~FC) | (v & 1)); v >>= 1; nz(c, v); return v; }
static inline uint8_t rol(m6502 *c, uint8_t v) { uint8_t o = c->p & FC; c->p = (uint8_t)((c->p & ~FC) | (v >> 7)); v = (uint8_t)((v << 1) | o); nz(c, v); return v; }
static inline uint8_t ror(m6502 *c, uint8_t v) { uint8_t o = (uint8_t)((c->p & FC) << 7); c->p = (uint8_t)((c->p & ~FC) | (v & 1)); v = (uint8_t)((v >> 1) | o); nz(c, v); return v; }

void m6502_step(m6502 *c)
{
    if (c->nmi_pending) { c->nmi_pending = 0; interrupt(c, 0xFFFA, 0); return; }
    if ((c->irq_line || c->irq_hold) && !(c->p & FI)) { c->irq_hold = 0; interrupt(c, 0xFFFE, 0); return; }

    uint8_t op = RD(c->pc++);
    c->cyc += cyc_tab[op];
    uint16_t ea = 0;
    uint8_t v;

    /* mode d'adressage (groupes reguliers du 6502) */
#define IMM()  (ea = c->pc++)
#define ZP()   (ea = RD(c->pc++))
#define ZPX()  (ea = (uint8_t)(RD(c->pc++) + c->x))
#define ZPY()  (ea = (uint8_t)(RD(c->pc++) + c->y))
#define ABS()  (ea = rd16(c, c->pc), c->pc += 2)
#define ABX()  (ea = (uint16_t)(rd16(c, c->pc) + c->x), c->pc += 2)
#define ABY()  (ea = (uint16_t)(rd16(c, c->pc) + c->y), c->pc += 2)
#define IZX()  (ea = rd16zp(c, (uint8_t)(RD(c->pc++) + c->x)))
#define IZY()  (ea = (uint16_t)(rd16zp(c, RD(c->pc++)) + c->y))
#define BR(cond) do { int8_t d = (int8_t)RD(c->pc++); if (cond) { c->cyc++; c->pc = (uint16_t)(c->pc + d); } } while (0)

    switch (op) {
    /* --- chargements / rangements --- */
    case 0xA9: IMM(); c->a = RD(ea); nz(c, c->a); break;
    case 0xA5: ZP();  c->a = RD(ea); nz(c, c->a); break;
    case 0xB5: ZPX(); c->a = RD(ea); nz(c, c->a); break;
    case 0xAD: ABS(); c->a = RD(ea); nz(c, c->a); break;
    case 0xBD: ABX(); c->a = RD(ea); nz(c, c->a); break;
    case 0xB9: ABY(); c->a = RD(ea); nz(c, c->a); break;
    case 0xA1: IZX(); c->a = RD(ea); nz(c, c->a); break;
    case 0xB1: IZY(); c->a = RD(ea); nz(c, c->a); break;
    case 0xA2: IMM(); c->x = RD(ea); nz(c, c->x); break;
    case 0xA6: ZP();  c->x = RD(ea); nz(c, c->x); break;
    case 0xB6: ZPY(); c->x = RD(ea); nz(c, c->x); break;
    case 0xAE: ABS(); c->x = RD(ea); nz(c, c->x); break;
    case 0xBE: ABY(); c->x = RD(ea); nz(c, c->x); break;
    case 0xA0: IMM(); c->y = RD(ea); nz(c, c->y); break;
    case 0xA4: ZP();  c->y = RD(ea); nz(c, c->y); break;
    case 0xB4: ZPX(); c->y = RD(ea); nz(c, c->y); break;
    case 0xAC: ABS(); c->y = RD(ea); nz(c, c->y); break;
    case 0xBC: ABX(); c->y = RD(ea); nz(c, c->y); break;
    case 0x85: ZP();  WR(ea, c->a); break;
    case 0x95: ZPX(); WR(ea, c->a); break;
    case 0x8D: ABS(); WR(ea, c->a); break;
    case 0x9D: ABX(); WR(ea, c->a); break;
    case 0x99: ABY(); WR(ea, c->a); break;
    case 0x81: IZX(); WR(ea, c->a); break;
    case 0x91: IZY(); WR(ea, c->a); break;
    case 0x86: ZP();  WR(ea, c->x); break;
    case 0x96: ZPY(); WR(ea, c->x); break;
    case 0x8E: ABS(); WR(ea, c->x); break;
    case 0x84: ZP();  WR(ea, c->y); break;
    case 0x94: ZPX(); WR(ea, c->y); break;
    case 0x8C: ABS(); WR(ea, c->y); break;
    /* --- transferts --- */
    case 0xAA: c->x = c->a; nz(c, c->x); break;
    case 0xA8: c->y = c->a; nz(c, c->y); break;
    case 0x8A: c->a = c->x; nz(c, c->a); break;
    case 0x98: c->a = c->y; nz(c, c->a); break;
    case 0xBA: c->x = c->sp; nz(c, c->x); break;
    case 0x9A: c->sp = c->x; break;
    /* --- pile --- */
    case 0x48: push(c, c->a); break;
    case 0x08: push(c, c->p | FB | FU); break;
    case 0x68: c->a = pop(c); nz(c, c->a); break;
    case 0x28: c->p = (uint8_t)((pop(c) & ~FB) | FU); break;
    /* --- logique / arithmetique --- */
#define ALU(base, OPX) \
    case base + 0x09: IMM(); OPX; break; case base + 0x05: ZP();  OPX; break; \
    case base + 0x15: ZPX(); OPX; break; case base + 0x0D: ABS(); OPX; break; \
    case base + 0x1D: ABX(); OPX; break; case base + 0x19: ABY(); OPX; break; \
    case base + 0x01: IZX(); OPX; break; case base + 0x11: IZY(); OPX; break;
    ALU(0x00, (c->a |= RD(ea), nz(c, c->a)))
    ALU(0x20, (c->a &= RD(ea), nz(c, c->a)))
    ALU(0x40, (c->a ^= RD(ea), nz(c, c->a)))
    ALU(0x60, adc(c, RD(ea)))
    ALU(0xE0, sbc(c, RD(ea)))
    ALU(0xC0, cmp(c, c->a, RD(ea)))
#undef ALU
    case 0xE0: IMM(); cmp(c, c->x, RD(ea)); break;
    case 0xE4: ZP();  cmp(c, c->x, RD(ea)); break;
    case 0xEC: ABS(); cmp(c, c->x, RD(ea)); break;
    case 0xC0: IMM(); cmp(c, c->y, RD(ea)); break;
    case 0xC4: ZP();  cmp(c, c->y, RD(ea)); break;
    case 0xCC: ABS(); cmp(c, c->y, RD(ea)); break;
    case 0x24: case 0x2C:
        if (op == 0x24) ZP(); else ABS();
        v = RD(ea);
        c->p = (uint8_t)((c->p & ~(FN | FV | FZ)) | (v & (FN | FV)) | ((c->a & v) ? 0 : FZ));
        break;
    /* --- increments --- */
    case 0xE6: ZP();  v = (uint8_t)(RD(ea) + 1); WR(ea, v); nz(c, v); break;
    case 0xF6: ZPX(); v = (uint8_t)(RD(ea) + 1); WR(ea, v); nz(c, v); break;
    case 0xEE: ABS(); v = (uint8_t)(RD(ea) + 1); WR(ea, v); nz(c, v); break;
    case 0xFE: ABX(); v = (uint8_t)(RD(ea) + 1); WR(ea, v); nz(c, v); break;
    case 0xC6: ZP();  v = (uint8_t)(RD(ea) - 1); WR(ea, v); nz(c, v); break;
    case 0xD6: ZPX(); v = (uint8_t)(RD(ea) - 1); WR(ea, v); nz(c, v); break;
    case 0xCE: ABS(); v = (uint8_t)(RD(ea) - 1); WR(ea, v); nz(c, v); break;
    case 0xDE: ABX(); v = (uint8_t)(RD(ea) - 1); WR(ea, v); nz(c, v); break;
    case 0xE8: c->x++; nz(c, c->x); break;
    case 0xCA: c->x--; nz(c, c->x); break;
    case 0xC8: c->y++; nz(c, c->y); break;
    case 0x88: c->y--; nz(c, c->y); break;
    /* --- decalages --- */
#define SHF(base, F) \
    case base + 0x0A: c->a = F(c, c->a); break; \
    case base + 0x06: ZP();  WR(ea, F(c, RD(ea))); break; \
    case base + 0x16: ZPX(); WR(ea, F(c, RD(ea))); break; \
    case base + 0x0E: ABS(); WR(ea, F(c, RD(ea))); break; \
    case base + 0x1E: ABX(); WR(ea, F(c, RD(ea))); break;
    SHF(0x00, asl)
    SHF(0x20, rol)
    SHF(0x40, lsr)
    SHF(0x60, ror)
#undef SHF
    /* --- sauts --- */
    case 0x4C: c->pc = rd16(c, c->pc); break;
    case 0x6C: {   /* bug de page du 6502 */
        uint16_t p = rd16(c, c->pc);
        c->pc = (uint16_t)(RD(p) | (RD((p & 0xFF00) | ((p + 1) & 0xFF)) << 8));
        break;
    }
    case 0x20: {
        uint16_t t = rd16(c, c->pc);
        uint16_t ret = (uint16_t)(c->pc + 1);
        push(c, (uint8_t)(ret >> 8)); push(c, (uint8_t)ret);
        c->pc = t;
        break;
    }
    case 0x60: { uint16_t lo = pop(c); uint16_t hi = pop(c); c->pc = (uint16_t)(((hi << 8) | lo) + 1); break; }
    case 0x40: { c->p = (uint8_t)((pop(c) & ~FB) | FU); uint16_t lo = pop(c); uint16_t hi = pop(c); c->pc = (uint16_t)((hi << 8) | lo); break; }
    case 0x00: c->pc++; c->cyc -= 7; interrupt(c, 0xFFFE, 1); break;
    case 0x10: BR(!(c->p & FN)); break;
    case 0x30: BR(c->p & FN); break;
    case 0x50: BR(!(c->p & FV)); break;
    case 0x70: BR(c->p & FV); break;
    case 0x90: BR(!(c->p & FC)); break;
    case 0xB0: BR(c->p & FC); break;
    case 0xD0: BR(!(c->p & FZ)); break;
    case 0xF0: BR(c->p & FZ); break;
    /* --- drapeaux --- */
    case 0x18: c->p &= ~FC; break;
    case 0x38: c->p |= FC; break;
    case 0x58: c->p &= ~FI; break;
    case 0x78: c->p |= FI; break;
    case 0xB8: c->p &= ~FV; break;
    case 0xD8: c->p &= ~FD; break;
    case 0xF8: c->p |= FD; break;
    case 0xEA: break;
    default:
        /* opcodes illegaux : on saute les octets d'operande pour rester aligne */
        switch (op & 0x1F) {
        case 0x02: case 0x09: case 0x0B: case 0x04: case 0x14: case 0x01: case 0x03:
        case 0x05: case 0x06: case 0x07: case 0x11: case 0x13: case 0x15: case 0x16: case 0x17:
            if (op != 0x02 && op != 0x12 && op != 0x22 && op != 0x32 && op != 0x42 && op != 0x52 &&
                op != 0x62 && op != 0x72 && op != 0x92 && op != 0xB2 && op != 0xD2 && op != 0xF2) c->pc++;
            break;
        case 0x0C: case 0x0D: case 0x0E: case 0x0F: case 0x19: case 0x1B: case 0x1C: case 0x1D:
        case 0x1E: case 0x1F:
            c->pc += 2;
            break;
        default: break;
        }
        break;
    }
}
