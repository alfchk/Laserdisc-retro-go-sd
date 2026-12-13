#pragma GCC optimize ("O2")
/* m68k.c : interpreteur Motorola 68000 (jeu d'instructions complet du 68000, cycles approches :
   4 par acces mot au bus + supplements des instructions longues). Ecrit pour ce core. */
#include <string.h>
#include "m68k.h"

#define AM 0x00FFFFFFu
typedef m68k C;

static inline uint16_t r16(C *c, uint32_t a)
{
    c->cyc += 4;
    a &= AM & ~1u;
    if (a < c->rom_size) return (uint16_t)((c->rom[a] << 8) | c->rom[a + 1]);
    return c->rd16(c->user, a);
}
static inline uint8_t  r8(C *c, uint32_t a)  { c->cyc += 4; return c->rd8(c->user, a & AM); }
static inline uint32_t r32(C *c, uint32_t a) { uint32_t h = r16(c, a); return (h << 16) | r16(c, a + 2); }
static inline void w16(C *c, uint32_t a, uint16_t v) { c->cyc += 4; c->wr16(c->user, a & AM & ~1u, v); }
static inline void w8(C *c, uint32_t a, uint8_t v)   { c->cyc += 4; c->wr8(c->user, a & AM, v); }
static inline void w32(C *c, uint32_t a, uint32_t v) { w16(c, a, (uint16_t)(v >> 16)); w16(c, a + 2, (uint16_t)v); }
static inline uint16_t fetch(C *c) { uint16_t v = r16(c, c->pc); c->pc += 2; return v; }
static inline uint32_t fetch32(C *c) { uint32_t h = fetch(c); return (h << 16) | fetch(c); }

static const uint32_t MSK[3] = { 0xFF, 0xFFFF, 0xFFFFFFFFu };
static const uint32_t SGN[3] = { 0x80, 0x8000, 0x80000000u };
static inline int32_t sx(uint32_t v, int sz) { return sz == 0 ? (int8_t)v : sz == 1 ? (int16_t)v : (int32_t)v; }

uint16_t m68k_get_sr(const C *c)
{
    return (uint16_t)((c->sys << 8) | (c->x << 4) | (c->n << 3) | (c->z << 2) | (c->v << 1) | c->c);
}
static void set_sr(C *c, uint16_t sr)
{
    uint8_t ns = (uint8_t)((sr >> 8) & 0xA7);
    if ((ns ^ c->sys) & 0x20) { uint32_t t = c->a[7]; c->a[7] = c->osp; c->osp = t; }   /* changement de pile */
    c->sys = ns;
    c->x = (sr >> 4) & 1; c->n = (sr >> 3) & 1; c->z = (sr >> 2) & 1; c->v = (sr >> 1) & 1; c->c = sr & 1;
}
static void set_ccr(C *c, uint8_t v) { c->x = (v >> 4) & 1; c->n = (v >> 3) & 1; c->z = (v >> 2) & 1; c->v = (v >> 1) & 1; c->c = v & 1; }

static void exception(C *c, int vec)
{
    uint16_t sr = m68k_get_sr(c);
    if (!(c->sys & 0x20)) { uint32_t t = c->a[7]; c->a[7] = c->osp; c->osp = t; }
    c->sys = (uint8_t)((c->sys | 0x20) & ~0x80);
    c->a[7] -= 4; w32(c, c->a[7], c->pc);
    c->a[7] -= 2; w16(c, c->a[7], sr);
    c->pc = r32(c, (uint32_t)vec * 4);
    c->cyc += 26;
}

void m68k_reset(C *c)
{
    c->sys = 0x27; c->x = c->n = c->z = c->v = c->c = 0;
    c->stopped = 0; c->irq = 0;
    c->a[7] = r32(c, 0); c->osp = 0;
    c->pc = r32(c, 4);
}
void m68k_set_irq(C *c, int level) { c->irq = (uint8_t)level; }

/* ---- adressage ---- */
typedef struct { uint8_t k; uint8_t r; uint32_t a; } ea_t;   /* k : 0 Dn, 1 An, 2 memoire, 3 immediat (a = valeur) */

static uint32_t ext_index(C *c, uint32_t base)
{
    uint16_t e = fetch(c);
    uint32_t ix = (e & 0x8000) ? c->a[(e >> 12) & 7] : c->d[(e >> 12) & 7];
    if (!(e & 0x0800)) ix = (uint32_t)(int16_t)ix;
    c->cyc += 2;
    return base + ix + (uint32_t)(int8_t)e;
}
static ea_t ea_get(C *c, int mode, int reg, int sz)
{
    ea_t e = { 2, (uint8_t)reg, 0 };
    switch (mode) {
    case 0: e.k = 0; break;
    case 1: e.k = 1; break;
    case 2: e.a = c->a[reg]; break;
    case 3: e.a = c->a[reg]; c->a[reg] += (sz == 0 && reg != 7) ? 1 : sz == 2 ? 4 : 2; break;
    case 4: c->a[reg] -= (sz == 0 && reg != 7) ? 1 : sz == 2 ? 4 : 2; e.a = c->a[reg]; c->cyc += 2; break;
    case 5: e.a = c->a[reg] + (uint32_t)(int16_t)fetch(c); break;
    case 6: e.a = ext_index(c, c->a[reg]); break;
    default:
        switch (reg) {
        case 0: e.a = (uint32_t)(int16_t)fetch(c); break;
        case 1: e.a = fetch32(c); break;
        case 2: { uint32_t b = c->pc; e.a = b + (uint32_t)(int16_t)fetch(c); break; }
        case 3: { uint32_t b = c->pc; e.a = ext_index(c, b); break; }
        default:
            e.k = 3;
            if (sz == 2) e.a = fetch32(c);
            else { e.a = fetch(c); if (sz == 0) e.a &= 0xFF; }
            break;
        }
    }
    return e;
}
static uint32_t ea_rd(C *c, const ea_t *e, int sz)
{
    switch (e->k) {
    case 0: return c->d[e->r] & MSK[sz];
    case 1: return c->a[e->r] & MSK[sz];
    case 3: return e->a & MSK[sz];
    default: return sz == 0 ? r8(c, e->a) : sz == 1 ? r16(c, e->a) : r32(c, e->a);
    }
}
static void ea_wr(C *c, const ea_t *e, int sz, uint32_t v)
{
    switch (e->k) {
    case 0: c->d[e->r] = (c->d[e->r] & ~MSK[sz]) | (v & MSK[sz]); break;
    case 1: c->a[e->r] = v; break;
    case 2: if (sz == 0) w8(c, e->a, (uint8_t)v); else if (sz == 1) w16(c, e->a, (uint16_t)v); else w32(c, e->a, v); break;
    default: break;
    }
}

/* ---- indicateurs ---- */
static inline void flags_logic(C *c, uint32_t r, int sz) { r &= MSK[sz]; c->n = (r & SGN[sz]) != 0; c->z = r == 0; c->v = c->c = 0; }
static uint32_t do_add(C *c, uint32_t s, uint32_t d, int sz, int xin, int keepz)
{
    uint32_t m = MSK[sz], sg = SGN[sz];
    uint64_t r64 = (uint64_t)(s & m) + (d & m) + (uint32_t)xin;
    uint32_t r = (uint32_t)r64 & m;
    c->c = c->x = (uint8_t)((r64 >> (sz == 0 ? 8 : sz == 1 ? 16 : 32)) & 1);
    c->v = (((s ^ r) & (d ^ r)) & sg) != 0;
    c->n = (r & sg) != 0;
    if (keepz) { if (r) c->z = 0; } else c->z = r == 0;
    return r;
}
static uint32_t do_sub(C *c, uint32_t s, uint32_t d, int sz, int xin, int keepz, int setx)   /* d - s - x */
{
    uint32_t m = MSK[sz], sg = SGN[sz];
    s &= m; d &= m;
    uint32_t r = (d - s - (uint32_t)xin) & m;
    uint8_t cy = (uint64_t)s + (uint32_t)xin > d;
    c->c = cy; if (setx) c->x = cy;
    c->v = (((s ^ d) & (r ^ d)) & sg) != 0;
    c->n = (r & sg) != 0;
    if (keepz) { if (r) c->z = 0; } else c->z = r == 0;
    return r;
}
static int cond(C *c, int cc)
{
    switch (cc) {
    case 0: return 1;
    case 1: return 0;
    case 2: return !c->c && !c->z;
    case 3: return c->c || c->z;
    case 4: return !c->c;
    case 5: return c->c;
    case 6: return !c->z;
    case 7: return c->z;
    case 8: return !c->v;
    case 9: return c->v;
    case 10: return !c->n;
    case 11: return c->n;
    case 12: return c->n == c->v;
    case 13: return c->n != c->v;
    case 14: return !c->z && c->n == c->v;
    default: return c->z || c->n != c->v;
    }
}

/* ---- BCD ---- */
static uint8_t bcd_add(C *c, uint8_t s, uint8_t d)
{
    int lo = (s & 15) + (d & 15) + c->x, hi = (s & 0xF0) + (d & 0xF0);
    if (lo > 9) { lo -= 10; hi += 0x10; }
    c->c = c->x = 0;
    if (hi > 0x90) { hi -= 0xA0; c->c = c->x = 1; }
    uint8_t r = (uint8_t)((hi & 0xF0) | (lo & 15));
    if (r) c->z = 0;
    c->n = (r & 0x80) != 0; c->v = 0;
    return r;
}
static uint8_t bcd_sub(C *c, uint8_t s, uint8_t d)   /* d - s - x */
{
    int lo = (d & 15) - (s & 15) - c->x, hi = (d & 0xF0) - (s & 0xF0);
    if (lo < 0) { lo += 10; hi -= 0x10; }
    c->c = c->x = 0;
    if (hi < 0) { hi += 0xA0; c->c = c->x = 1; }
    uint8_t r = (uint8_t)((hi & 0xF0) | (lo & 15));
    if (r) c->z = 0;
    c->n = (r & 0x80) != 0; c->v = 0;
    return r;
}

/* ---- decalages ---- */
static uint32_t do_shift(C *c, int type, int left, uint32_t v, int cnt, int sz)
{
    uint32_t m = MSK[sz], sg = SGN[sz];
    v &= m;
    c->v = 0;
    c->cyc += (unsigned long)(2 * cnt);
    if (!cnt) {
        c->c = type == 2 ? c->x : 0;           /* ROX : C = X */
        c->n = (v & sg) != 0; c->z = v == 0;
        return v;
    }
    switch (type) {
    case 0:   /* AS */
        if (left) {
            int ov = 0;
            for (int i = 0; i < cnt; i++) {
                uint32_t nv = (v << 1) & m;
                c->c = (v & sg) != 0;
                if ((nv ^ v) & sg) ov = 1;       /* le signe change en cours de decalage */
                v = nv;
            }
            c->v = (uint8_t)ov;
        } else {
            int32_t s = sx(v, sz);
            for (int i = 0; i < cnt; i++) { c->c = (uint8_t)(s & 1); s >>= 1; }
            v = (uint32_t)s & m;
        }
        c->x = c->c;
        break;
    case 1:   /* LS */
        for (int i = 0; i < cnt; i++) {
            if (left) { c->c = (v & sg) != 0; v = (v << 1) & m; } else { c->c = v & 1; v >>= 1; }
        }
        c->x = c->c;
        break;
    case 2:   /* ROX */
        for (int i = 0; i < cnt; i++) {
            uint8_t xo = c->x;
            if (left) { c->x = (v & sg) != 0; v = ((v << 1) | xo) & m; }
            else { c->x = v & 1; v = (v >> 1) | (xo ? sg : 0); }
        }
        c->c = c->x;
        break;
    default:  /* RO */
        for (int i = 0; i < cnt; i++) {
            if (left) { c->c = (v & sg) != 0; v = ((v << 1) | c->c) & m; }
            else { c->c = v & 1; v = (v >> 1) | (c->c ? sg : 0); }
        }
        break;
    }
    c->n = (v & sg) != 0; c->z = v == 0;
    return v;
}

static void privilege(C *c) { c->pc = c->ir_pc; exception(c, 8); }
static void illegal(C *c, int vec) { c->pc = c->ir_pc; exception(c, vec); }

static void movem(C *c, uint16_t op)
{
    uint16_t mask = fetch(c);
    int sz = (op & 0x40) ? 2 : 1, mode = (op >> 3) & 7, reg = op & 7;
    int step = sz == 2 ? 4 : 2;
    if (op & 0x0400) {                          /* memoire -> registres */
        uint32_t a;
        if (mode == 3) a = c->a[reg];
        else { ea_t e = ea_get(c, mode, reg, sz); a = e.a; }
        for (int i = 0; i < 16; i++) if (mask & (1 << i)) {
            uint32_t v = sz == 2 ? r32(c, a) : (uint32_t)(int16_t)r16(c, a);
            if (i < 8) c->d[i] = v; else c->a[i - 8] = v;
            a += (uint32_t)step;
        }
        if (mode == 3) c->a[reg] = a;
    } else if (mode == 4) {                     /* -(An) : masque inverse */
        uint32_t a = c->a[reg];
        for (int i = 0; i < 16; i++) if (mask & (1 << i)) {
            int r = 15 - i;
            uint32_t v = r < 8 ? c->d[r] : c->a[r - 8];
            a -= (uint32_t)step;
            if (sz == 2) w32(c, a, v); else w16(c, a, (uint16_t)v);
        }
        c->a[reg] = a;
    } else {
        ea_t e = ea_get(c, mode, reg, sz);
        uint32_t a = e.a;
        for (int i = 0; i < 16; i++) if (mask & (1 << i)) {
            uint32_t v = i < 8 ? c->d[i] : c->a[i - 8];
            if (sz == 2) w32(c, a, v); else w16(c, a, (uint16_t)v);
            a += (uint32_t)step;
        }
    }
}

static int size2(int s) { return s == 0 ? 0 : s == 1 ? 1 : 2; }   /* champ taille 00/01/10 */

static void bit_op(C *c, int t, uint32_t bit, int mode, int reg)
{
    if (mode == 0) {
        bit &= 31;
        uint32_t v = c->d[reg];
        c->z = !((v >> bit) & 1);
        if (t == 1) v ^= 1u << bit; else if (t == 2) v &= ~(1u << bit); else if (t == 3) v |= 1u << bit;
        c->d[reg] = v; c->cyc += 2;
        return;
    }
    bit &= 7;
    ea_t e = ea_get(c, mode, reg, 0);
    uint32_t v = ea_rd(c, &e, 0);
    c->z = !((v >> bit) & 1);
    if (!t) return;
    if (t == 1) v ^= 1u << bit; else if (t == 2) v &= ~(1u << bit); else v |= 1u << bit;
    ea_wr(c, &e, 0, v);
}

static void op_group0(C *c, uint16_t op)
{
    int mode = (op >> 3) & 7, reg = op & 7;
    if (op & 0x0100) {
        if (mode == 1) {                        /* MOVEP */
            int16_t d16 = (int16_t)fetch(c); uint32_t a = c->a[reg] + (uint32_t)d16; int dr = (op >> 9) & 7;
            switch ((op >> 6) & 3) {
            case 0: c->d[dr] = (c->d[dr] & 0xFFFF0000u) | ((uint32_t)r8(c, a) << 8) | r8(c, a + 2); break;
            case 1: c->d[dr] = ((uint32_t)r8(c, a) << 24) | ((uint32_t)r8(c, a + 2) << 16) | ((uint32_t)r8(c, a + 4) << 8) | r8(c, a + 6); break;
            case 2: w8(c, a, (uint8_t)(c->d[dr] >> 8)); w8(c, a + 2, (uint8_t)c->d[dr]); break;
            default: w8(c, a, (uint8_t)(c->d[dr] >> 24)); w8(c, a + 2, (uint8_t)(c->d[dr] >> 16)); w8(c, a + 4, (uint8_t)(c->d[dr] >> 8)); w8(c, a + 6, (uint8_t)c->d[dr]); break;
            }
            return;
        }
        bit_op(c, (op >> 6) & 3, c->d[(op >> 9) & 7], mode, reg);   /* BTST/BCHG/BCLR/BSET Dn */
        return;
    }
    int kind = (op >> 9) & 7;
    if (kind == 4) { uint32_t bit = fetch(c) & 0xFF; bit_op(c, (op >> 6) & 3, bit, mode, reg); return; }   /* #n */
    if (((op >> 6) & 3) == 3) { illegal(c, 4); return; }
    int sz = size2((op >> 6) & 3);
    if (mode == 7 && reg == 4 && (kind == 0 || kind == 1 || kind == 5)) {   /* ORI/ANDI/EORI vers CCR / SR */
        uint16_t im = fetch(c);
        if (sz == 1 && !(c->sys & 0x20)) { privilege(c); return; }
        uint16_t sr = m68k_get_sr(c);
        uint16_t nv = kind == 0 ? (sr | im) : kind == 1 ? (sr & im) : (sr ^ im);
        if (sz == 0) set_ccr(c, (uint8_t)nv); else set_sr(c, nv);
        return;
    }
    uint32_t im = sz == 2 ? fetch32(c) : sz == 1 ? fetch(c) : (fetch(c) & 0xFFu);
    ea_t e = ea_get(c, mode, reg, sz);
    uint32_t d = ea_rd(c, &e, sz), r;
    switch (kind) {
    case 0: r = d | im; flags_logic(c, r, sz); ea_wr(c, &e, sz, r); break;
    case 1: r = d & im; flags_logic(c, r, sz); ea_wr(c, &e, sz, r); break;
    case 2: r = do_sub(c, im, d, sz, 0, 0, 1); ea_wr(c, &e, sz, r); break;
    case 3: r = do_add(c, im, d, sz, 0, 0); ea_wr(c, &e, sz, r); break;
    case 5: r = d ^ im; flags_logic(c, r, sz); ea_wr(c, &e, sz, r); break;
    case 6: do_sub(c, im, d, sz, 0, 0, 0); break;
    default: illegal(c, 4); break;
    }
}

static void op_move(C *c, uint16_t op)
{
    int s = (op >> 12) & 3, sz = s == 1 ? 0 : s == 3 ? 1 : 2;
    ea_t src = ea_get(c, (op >> 3) & 7, op & 7, sz);
    uint32_t v = ea_rd(c, &src, sz);
    int dm = (op >> 6) & 7, dr = (op >> 9) & 7;
    if (dm == 1) { c->a[dr] = sz == 1 ? (uint32_t)(int16_t)v : v; return; }   /* MOVEA */
    ea_t dst = ea_get(c, dm, dr, sz);
    flags_logic(c, v, sz);
    ea_wr(c, &dst, sz, v);
}

static void op_group4(C *c, uint16_t op)
{
    int mode = (op >> 3) & 7, reg = op & 7;
    if (op & 0x0100) {
        if ((op & 0x01C0) == 0x01C0) {          /* LEA */
            ea_t e = ea_get(c, mode, reg, 2); c->a[(op >> 9) & 7] = e.a; return;
        }
        if ((op & 0x01C0) == 0x0180) {          /* CHK */
            ea_t e = ea_get(c, mode, reg, 1);
            int16_t bound = (int16_t)ea_rd(c, &e, 1), v = (int16_t)c->d[(op >> 9) & 7];
            c->cyc += 6;
            if (v < 0) { c->n = 1; exception(c, 6); } else if (v > bound) { c->n = 0; exception(c, 6); }
            return;
        }
        illegal(c, 4); return;
    }
    switch ((op >> 8) & 0xF) {
    case 0x0: case 0x2: case 0x4: case 0x6: {
        int t = (op >> 8) & 0xF, s = (op >> 6) & 3;
        if (s == 3) {
            if (t == 0) { ea_t e = ea_get(c, mode, reg, 1); ea_wr(c, &e, 1, m68k_get_sr(c)); return; }   /* MOVE from SR */
            if (t == 2) { illegal(c, 4); return; }
            ea_t e = ea_get(c, mode, reg, 1); uint16_t v = (uint16_t)ea_rd(c, &e, 1);
            if (t == 4) set_ccr(c, (uint8_t)v);                                   /* MOVE to CCR */
            else { if (!(c->sys & 0x20)) { privilege(c); return; } set_sr(c, v); }  /* MOVE to SR */
            return;
        }
        int sz = size2(s);
        ea_t e = ea_get(c, mode, reg, sz);
        uint32_t d = t == 2 ? 0 : ea_rd(c, &e, sz), r;
        switch (t) {
        case 0: r = do_sub(c, d, 0, sz, c->x, 1, 1); break;             /* NEGX */
        case 2: r = 0; flags_logic(c, 0, sz); break;                       /* CLR */
        case 4: r = do_sub(c, d, 0, sz, 0, 0, 1); break;                   /* NEG */
        default: r = ~d; flags_logic(c, r, sz); break;                     /* NOT */
        }
        ea_wr(c, &e, sz, r);
        return;
    }
    case 0x8: {
        int s = (op >> 6) & 3;
        if (s == 0) { ea_t e = ea_get(c, mode, reg, 0); uint8_t d = (uint8_t)ea_rd(c, &e, 0); ea_wr(c, &e, 0, bcd_sub(c, d, 0)); return; }   /* NBCD */
        if (s == 1) {
            if (mode == 0) { uint32_t v = c->d[reg]; v = (v >> 16) | (v << 16); c->d[reg] = v; flags_logic(c, v, 2); return; }  /* SWAP */
            ea_t e = ea_get(c, mode, reg, 2); c->a[7] -= 4; w32(c, c->a[7], e.a); return;   /* PEA */
        }
        if (mode == 0) {                        /* EXT */
            if (s == 2) { c->d[reg] = (c->d[reg] & 0xFFFF0000u) | (uint16_t)(int16_t)(int8_t)c->d[reg]; flags_logic(c, c->d[reg], 1); }
            else { c->d[reg] = (uint32_t)(int32_t)(int16_t)c->d[reg]; flags_logic(c, c->d[reg], 2); }
            return;
        }
        movem(c, op); return;
    }
    case 0xA: {
        int s = (op >> 6) & 3;
        if (s == 3) {
            if (op == 0x4AFC) { illegal(c, 4); return; }
            ea_t e = ea_get(c, mode, reg, 0); uint32_t v = ea_rd(c, &e, 0);   /* TAS */
            flags_logic(c, v, 0); ea_wr(c, &e, 0, v | 0x80); return;
        }
        int sz = size2(s); ea_t e = ea_get(c, mode, reg, sz); flags_logic(c, ea_rd(c, &e, sz), sz); return;   /* TST */
    }
    case 0xC: movem(c, op); return;
    case 0xE: {
        if ((op & 0xFFF0) == 0x4E40) { exception(c, 32 + (op & 15)); return; }    /* TRAP */
        if ((op & 0xFFF8) == 0x4E50) {                                            /* LINK */
            int16_t d = (int16_t)fetch(c);
            c->a[7] -= 4; w32(c, c->a[7], c->a[reg]); c->a[reg] = c->a[7]; c->a[7] += (uint32_t)d; return;
        }
        if ((op & 0xFFF8) == 0x4E58) { c->a[7] = c->a[reg]; c->a[reg] = r32(c, c->a[7]); c->a[7] += 4; return; }   /* UNLK */
        if ((op & 0xFFF0) == 0x4E60) {                                            /* MOVE USP */
            if (!(c->sys & 0x20)) { privilege(c); return; }
            if (op & 8) c->a[reg] = c->osp; else c->osp = c->a[reg];
            return;
        }
        switch (op) {
        case 0x4E70: if (!(c->sys & 0x20)) privilege(c); else c->cyc += 128; return;     /* RESET */
        case 0x4E71: return;                                                               /* NOP */
        case 0x4E72: { uint16_t v = fetch(c); if (!(c->sys & 0x20)) { privilege(c); return; } set_sr(c, v); c->stopped = 1; return; }
        case 0x4E73: {                                                                     /* RTE */
            if (!(c->sys & 0x20)) { privilege(c); return; }
            uint16_t sr = r16(c, c->a[7]); c->a[7] += 2;
            c->pc = r32(c, c->a[7]); c->a[7] += 4;
            set_sr(c, sr); return;
        }
        case 0x4E75: c->pc = r32(c, c->a[7]); c->a[7] += 4; return;                       /* RTS */
        case 0x4E76: if (c->v) exception(c, 7); return;                                     /* TRAPV */
        case 0x4E77: set_ccr(c, (uint8_t)r16(c, c->a[7])); c->a[7] += 2; c->pc = r32(c, c->a[7]); c->a[7] += 4; return;   /* RTR */
        default: break;
        }
        if ((op & 0xFFC0) == 0x4E80) { ea_t e = ea_get(c, mode, reg, 2); c->a[7] -= 4; w32(c, c->a[7], c->pc); c->pc = e.a; return; }   /* JSR */
        if ((op & 0xFFC0) == 0x4EC0) { ea_t e = ea_get(c, mode, reg, 2); c->pc = e.a; return; }    /* JMP */
        illegal(c, 4); return;
    }
    default: illegal(c, 4); return;
    }
}

static void op_group5(C *c, uint16_t op)
{
    int mode = (op >> 3) & 7, reg = op & 7, s = (op >> 6) & 3;
    if (s == 3) {
        int cc = (op >> 8) & 15;
        if (mode == 1) {                        /* DBcc */
            int16_t d = (int16_t)fetch(c);
            if (!cond(c, cc)) {
                uint16_t v = (uint16_t)(c->d[reg] - 1);
                c->d[reg] = (c->d[reg] & 0xFFFF0000u) | v;
                if (v != 0xFFFF) c->pc = c->pc - 2 + (uint32_t)d;
            }
            return;
        }
        ea_t e = ea_get(c, mode, reg, 0); ea_wr(c, &e, 0, cond(c, cc) ? 0xFF : 0); return;   /* Scc */
    }
    int sz = size2(s);
    uint32_t q = (op >> 9) & 7; if (!q) q = 8;
    if (mode == 1) { c->a[reg] = (op & 0x100) ? c->a[reg] - q : c->a[reg] + q; return; }   /* ADDQ/SUBQ An */
    ea_t e = ea_get(c, mode, reg, sz);
    uint32_t d = ea_rd(c, &e, sz);
    ea_wr(c, &e, sz, (op & 0x100) ? do_sub(c, q, d, sz, 0, 0, 1) : do_add(c, q, d, sz, 0, 0));
}

static void op_group6(C *c, uint16_t op)
{
    int cc = (op >> 8) & 15;
    uint32_t base = c->pc;
    int32_t d = (int8_t)(op & 0xFF);
    if (!d) d = (int16_t)fetch(c);
    if (cc == 1) { c->a[7] -= 4; w32(c, c->a[7], c->pc); c->pc = base + (uint32_t)d; return; }   /* BSR */
    if (cond(c, cc)) c->pc = base + (uint32_t)d;
}

static void op_arith(C *c, uint16_t op, int isadd)   /* groupes 9 (SUB) et D (ADD) */
{
    int mode = (op >> 3) & 7, reg = op & 7, s = (op >> 6) & 3, dr = (op >> 9) & 7;
    if (s == 3) {                               /* ADDA/SUBA */
        int sz = (op & 0x100) ? 2 : 1;
        ea_t e = ea_get(c, mode, reg, sz);
        uint32_t v = ea_rd(c, &e, sz); if (sz == 1) v = (uint32_t)(int16_t)v;
        c->a[dr] = isadd ? c->a[dr] + v : c->a[dr] - v; c->cyc += 4; return;
    }
    int sz = size2(s);
    if ((op & 0x130) == 0x100) {                /* ADDX/SUBX */
        uint32_t sv, dv;
        if (op & 8) {
            ea_t es = ea_get(c, 4, reg, sz); sv = ea_rd(c, &es, sz);
            ea_t ed = ea_get(c, 4, dr, sz); dv = ea_rd(c, &ed, sz);
            ea_wr(c, &ed, sz, isadd ? do_add(c, sv, dv, sz, c->x, 1) : do_sub(c, sv, dv, sz, c->x, 1, 1));
        } else {
            sv = c->d[reg]; dv = c->d[dr];
            uint32_t r = isadd ? do_add(c, sv, dv, sz, c->x, 1) : do_sub(c, sv, dv, sz, c->x, 1, 1);
            c->d[dr] = (c->d[dr] & ~MSK[sz]) | r;
        }
        return;
    }
    ea_t e = ea_get(c, mode, reg, sz);
    uint32_t v = ea_rd(c, &e, sz);
    if (op & 0x100) {                           /* Dn op <ea> -> <ea> */
        ea_wr(c, &e, sz, isadd ? do_add(c, c->d[dr], v, sz, 0, 0) : do_sub(c, c->d[dr], v, sz, 0, 0, 1));
    } else {
        uint32_t r = isadd ? do_add(c, v, c->d[dr], sz, 0, 0) : do_sub(c, v, c->d[dr], sz, 0, 0, 1);
        c->d[dr] = (c->d[dr] & ~MSK[sz]) | r;
    }
}

static void op_group8(C *c, uint16_t op)   /* OR, DIVU, DIVS, SBCD */
{
    int mode = (op >> 3) & 7, reg = op & 7, s = (op >> 6) & 3, dr = (op >> 9) & 7;
    if (s == 3) {
        ea_t e = ea_get(c, mode, reg, 1);
        uint32_t dv = ea_rd(c, &e, 1);
        c->cyc += 140;
        if (!dv) { exception(c, 5); return; }
        if (op & 0x100) {                       /* DIVS */
            int32_t n = (int32_t)c->d[dr], dd = (int16_t)dv;
            if (n == (int32_t)0x80000000 && dd == -1) { c->v = 1; c->n = 1; c->z = 0; c->c = 0; return; }
            int32_t q = n / dd, r = n % dd;
            if (q > 32767 || q < -32768) { c->v = 1; c->c = 0; return; }
            c->d[dr] = ((uint32_t)(uint16_t)r << 16) | (uint16_t)q;
            c->n = q < 0; c->z = q == 0; c->v = c->c = 0;
        } else {
            uint32_t n = c->d[dr], q = n / dv, r = n % dv;
            if (q > 0xFFFF) { c->v = 1; c->c = 0; return; }
            c->d[dr] = (r << 16) | q;
            c->n = (q & 0x8000) != 0; c->z = q == 0; c->v = c->c = 0;
        }
        return;
    }
    if ((op & 0x1F0) == 0x100) {                /* SBCD */
        if (op & 8) {
            ea_t es = ea_get(c, 4, reg, 0); uint8_t sv = (uint8_t)ea_rd(c, &es, 0);
            ea_t ed = ea_get(c, 4, dr, 0); uint8_t dv = (uint8_t)ea_rd(c, &ed, 0);
            ea_wr(c, &ed, 0, bcd_sub(c, sv, dv));
        } else c->d[dr] = (c->d[dr] & ~0xFFu) | bcd_sub(c, (uint8_t)c->d[reg], (uint8_t)c->d[dr]);
        return;
    }
    int sz = size2(s);
    ea_t e = ea_get(c, mode, reg, sz);
    uint32_t v = ea_rd(c, &e, sz);
    if (op & 0x100) { uint32_t r = v | c->d[dr]; flags_logic(c, r, sz); ea_wr(c, &e, sz, r); }
    else { uint32_t r = (c->d[dr] | v) & MSK[sz]; flags_logic(c, r, sz); c->d[dr] = (c->d[dr] & ~MSK[sz]) | r; }
}

static void op_groupB(C *c, uint16_t op)   /* CMP, CMPA, CMPM, EOR */
{
    int mode = (op >> 3) & 7, reg = op & 7, s = (op >> 6) & 3, dr = (op >> 9) & 7;
    if (s == 3) {
        int sz = (op & 0x100) ? 2 : 1;
        ea_t e = ea_get(c, mode, reg, sz);
        uint32_t v = ea_rd(c, &e, sz); if (sz == 1) v = (uint32_t)(int16_t)v;
        do_sub(c, v, c->a[dr], 2, 0, 0, 0); return;
    }
    int sz = size2(s);
    if (op & 0x100) {
        if (mode == 1) {                        /* CMPM */
            ea_t es = ea_get(c, 3, reg, sz); uint32_t sv = ea_rd(c, &es, sz);
            ea_t ed = ea_get(c, 3, dr, sz); uint32_t dv = ea_rd(c, &ed, sz);
            do_sub(c, sv, dv, sz, 0, 0, 0); return;
        }
        ea_t e = ea_get(c, mode, reg, sz);      /* EOR */
        uint32_t r = ea_rd(c, &e, sz) ^ c->d[dr]; flags_logic(c, r, sz); ea_wr(c, &e, sz, r); return;
    }
    ea_t e = ea_get(c, mode, reg, sz);
    do_sub(c, ea_rd(c, &e, sz), c->d[dr], sz, 0, 0, 0);
}

static void op_groupC(C *c, uint16_t op)   /* AND, MULU, MULS, ABCD, EXG */
{
    int mode = (op >> 3) & 7, reg = op & 7, s = (op >> 6) & 3, dr = (op >> 9) & 7;
    if (s == 3) {
        ea_t e = ea_get(c, mode, reg, 1);
        uint32_t v = ea_rd(c, &e, 1), r;
        c->cyc += 66;
        if (op & 0x100) r = (uint32_t)((int32_t)(int16_t)v * (int32_t)(int16_t)c->d[dr]);
        else r = (v & 0xFFFF) * (c->d[dr] & 0xFFFF);
        c->d[dr] = r; flags_logic(c, r, 2); return;
    }
    if ((op & 0x1F0) == 0x100) {                /* ABCD */
        if (op & 8) {
            ea_t es = ea_get(c, 4, reg, 0); uint8_t sv = (uint8_t)ea_rd(c, &es, 0);
            ea_t ed = ea_get(c, 4, dr, 0); uint8_t dv = (uint8_t)ea_rd(c, &ed, 0);
            ea_wr(c, &ed, 0, bcd_add(c, sv, dv));
        } else c->d[dr] = (c->d[dr] & ~0xFFu) | bcd_add(c, (uint8_t)c->d[reg], (uint8_t)c->d[dr]);
        return;
    }
    if ((op & 0x130) == 0x100) {                /* EXG */
        uint32_t t;
        switch (op & 0xF8) {
        case 0x40: t = c->d[dr]; c->d[dr] = c->d[reg]; c->d[reg] = t; return;
        case 0x48: t = c->a[dr]; c->a[dr] = c->a[reg]; c->a[reg] = t; return;
        case 0x88: t = c->d[dr]; c->d[dr] = c->a[reg]; c->a[reg] = t; return;
        default: illegal(c, 4); return;
        }
    }
    int sz = size2(s);
    ea_t e = ea_get(c, mode, reg, sz);
    uint32_t v = ea_rd(c, &e, sz);
    if (op & 0x100) { uint32_t r = v & c->d[dr]; flags_logic(c, r, sz); ea_wr(c, &e, sz, r); }
    else { uint32_t r = c->d[dr] & v & MSK[sz]; flags_logic(c, r, sz); c->d[dr] = (c->d[dr] & ~MSK[sz]) | r; }
}

static void op_groupE(C *c, uint16_t op)   /* decalages et rotations */
{
    int s = (op >> 6) & 3;
    if (s == 3) {                               /* memoire, 1 bit, mot */
        int type = (op >> 9) & 3, left = (op >> 8) & 1;
        ea_t e = ea_get(c, (op >> 3) & 7, op & 7, 1);
        uint32_t v = ea_rd(c, &e, 1);
        ea_wr(c, &e, 1, do_shift(c, type, left, v, 1, 1));
        return;
    }
    int sz = size2(s), reg = op & 7, left = (op >> 8) & 1, type = (op >> 3) & 3;
    int cnt = (op >> 9) & 7;
    if (op & 0x20) cnt = (int)(c->d[cnt] & 63); else if (!cnt) cnt = 8;
    uint32_t r = do_shift(c, type, left, c->d[reg], cnt, sz);
    c->d[reg] = (c->d[reg] & ~MSK[sz]) | r;
    c->cyc += 2;
}

void m68k_step(C *c)
{
    /* interruptions (niveau 7 non masquable) */
    int mask = c->sys & 7;
    if (c->irq && (c->irq > mask || c->irq == 7)) {
        c->stopped = 0;
        int lv = c->irq;
        exception(c, 24 + lv);                  /* vecteur automatique */
        c->sys = (uint8_t)((c->sys & ~7) | lv);
        c->irq = 0;                             /* acquittement (ligne tenue jusqu'a la prise en compte) */
        c->cyc += 18;
        return;
    }
    if (c->stopped) { c->cyc += 4; return; }
    c->ir_pc = c->pc;
    uint16_t op = fetch(c);
    switch (op >> 12) {
    case 0x0: op_group0(c, op); break;
    case 0x1: case 0x2: case 0x3: op_move(c, op); break;
    case 0x4: op_group4(c, op); break;
    case 0x5: op_group5(c, op); break;
    case 0x6: op_group6(c, op); break;
    case 0x7:
        if (op & 0x100) { illegal(c, 4); break; }
        c->d[(op >> 9) & 7] = (uint32_t)(int8_t)(op & 0xFF); flags_logic(c, c->d[(op >> 9) & 7], 2); break;
    case 0x8: op_group8(c, op); break;
    case 0x9: op_arith(c, op, 0); break;
    case 0xA: illegal(c, 10); break;
    case 0xB: op_groupB(c, op); break;
    case 0xC: op_groupC(c, op); break;
    case 0xD: op_arith(c, op, 1); break;
    case 0xE: op_groupE(c, op); break;
    default: illegal(c, 11); break;
    }
}
