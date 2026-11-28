/* cubeq.c : processeurs en tranches de bits de Cube Quest (rotation, traceur de lignes, son).
   Chaque micro-instruction (64 bits) commande des Am2901 (16 registres + Q). Ecrit pour ce core. */
#include <string.h>
#include "cubeq.h"

#define F(w, hi, lo) ((unsigned)(((w) >> (lo)) & ((1ull << ((hi) - (lo) + 1)) - 1)))

/* ---- Am2901 ---- */
typedef struct { uint32_t f; uint8_t c, v; } alu_t;

/* sous 16 bits (son, rotation) : retenue et debordement des soustractions inverses (comme la reference) */
static alu_t alu16(int fn, uint32_t r, uint32_t s, int ci)
{
    alu_t o = { 0, 0, 0 };
    uint32_t res;
    switch (fn) {
    case 0: res = r + s + (uint32_t)ci; o.c = (res >> 16) & 1; o.v = (uint8_t)((((r ^ s ^ res) >> 15) & 1) ^ o.c); o.f = res & 0xFFFF; break;
    case 1: res = (~r & 0xFFFF) + s + (uint32_t)ci; { uint8_t tc = (res >> 16) & 1, tv = (uint8_t)(((((~r & 0xFFFF) ^ s ^ res) >> 15) & 1) ^ tc); o.c = !tc; o.v = !tv; } o.f = res & 0xFFFF; break;
    case 2: res = r + (~s & 0xFFFF) + (uint32_t)ci; { uint8_t tc = (res >> 16) & 1, tv = (uint8_t)((((r ^ (~s & 0xFFFF) ^ res) >> 15) & 1) ^ tc); o.c = !tc; o.v = !tv; } o.f = res & 0xFFFF; break;
    case 3: o.f = (r | s) & 0xFFFF; break;
    case 4: o.f = r & s & 0xFFFF; break;
    case 5: o.f = ~r & s & 0xFFFF; break;
    case 6: o.f = (r ^ s) & 0xFFFF; break;
    default: o.f = ~(r ^ s) & 0xFFFF; break;
    }
    return o;
}
static alu_t alu12(int fn, uint32_t r, uint32_t s, int ci)
{
    alu_t o = { 0, 0, 0 };
    uint32_t res;
    r &= 0xFFF; s &= 0xFFF;
    switch (fn) {
    case 0: res = r + s + (uint32_t)ci; break;
    case 1: res = (r ^ 0xFFF) + s + (uint32_t)ci; r ^= 0xFFF; break;
    case 2: res = r + (s ^ 0xFFF) + (uint32_t)ci; s ^= 0xFFF; break;
    case 3: o.f = r | s; return o;
    case 4: o.f = r & s; return o;
    case 5: o.f = ~r & s & 0xFFF; return o;
    case 6: o.f = r ^ s; return o;
    default: o.f = ~(r ^ s) & 0xFFF; return o;
    }
    o.c = (res >> 12) & 1; o.v = (uint8_t)((((r ^ s ^ res) >> 11) & 1) ^ o.c); o.f = res & 0xFFF;
    return o;
}
static void operands(int src, uint32_t a, uint32_t b, uint32_t q, uint32_t d, uint32_t *r, uint32_t *s)
{
    switch (src) {
    case 0: *r = a; *s = q; break;
    case 1: *r = a; *s = b; break;
    case 2: *r = 0; *s = q; break;
    case 3: *r = 0; *s = b; break;
    case 4: *r = 0; *s = a; break;
    case 5: *r = d; *s = a; break;
    case 6: *r = d; *s = q; break;
    default: *r = d; *s = 0; break;
    }
}

/* =================================================================== */
/* Rotation                                                            */
/* =================================================================== */
enum { R_OP = 2, R_RET = 3, R_SQLTCH = 4, R_SWRT = 5, R_DIV = 6, R_MULT = 7, R_DRED = 8, R_DWRT = 9 };

void cq_rot_reset(cq_rot *r)
{
    r->pc = 0; r->prev_dred = r->prev_dwrt = r->pend_r = r->pend_w = 0; r->prev_swrt = 0;
}
static inline uint16_t rot_saddr(const cq_rot *r) { return r->prev_rsrc ? (uint16_t)(0x700 | r->rsrclatch) : (uint16_t)(r->yrlatch & 0x7FF); }

void cq_rot_step(cq_rot *r)
{
    const uint64_t w = r->uc[r->pc & 0x1FF];
    const unsigned spf = F(w, 47, 44), jmp = F(w, 51, 48), rsrc = F(w, 43, 43), yout = F(w, 42, 40), sel = F(w, 39, 38),
                   dsrc = F(w, 37, 36), bb = F(w, 35, 32), aa = F(w, 31, 28), dst = F(w, 27, 24), ci0 = F(w, 23, 23),
                   fn0 = F(w, 22, 20), sexn = F(w, 19, 19), src0 = F(w, 18, 16);
    uint32_t t = F(w, 63, 52);

    /* DRAM : servie au debut d'un cycle de synchronisation */
    if ((r->clkcnt & 3) == 0 && (r->pend_w || r->pend_r)) {
        if (r->pend_w) r->dram[r->dynaddr & 0x3FFF] = r->dyndata;
        else r->dinlatch = r->dram[r->dynaddr & 0x3FFF];
        r->pend_w = r->pend_r = 0;
    }
    if (r->prev_dwrt) r->pend_w = 1;
    if (r->prev_dred) r->pend_r = 1;

    /* bus D (source choisie par la micro-instruction precedente) */
    const uint16_t sa = rot_saddr(r);
    uint32_t d;
    switch (r->prev_dsrc) {
    case 0: d = r->dinlatch; break;
    case 1: d = r->sram[sa]; break;
    case 2: d = r->ydlatch; break;
    default: d = t & 0xFFF; break;
    }
    if (spf == R_RET && r->prev_dsrc != 3) t = d;
    if (spf == R_OP) t = (t & ~0xFu) | ((d >> 12) & 15);
    if (r->prev_swrt) r->sram[sa] = (uint16_t)d;
    if (!sexn) d = (d & 0x0FFF) | ((d & 0x800) ? 0xF000 : 0);

    int src = (int)src0, fn = (int)fn0, ci = (int)ci0;
    if (spf == R_MULT && !(r->q & 1)) src |= 2;
    if (spf == R_DIV && r->divreg) { fn |= 1; ci = 1; }
    uint32_t ra = r->ram[aa], rb = r->ram[bb], rs, ss;
    operands(src, ra, rb, r->q, d, &rs, &ss);
    alu_t o = alu16(fn, rs, ss, ci);
    const uint32_t f = o.f;
    const unsigned f15 = (f >> 15) & 1;
    uint32_t y = f;
    switch (dst) {
    case 0: r->q = (uint16_t)f; break;
    case 1: break;
    case 2: y = ra; r->ram[bb] = (uint16_t)f; break;
    case 3: r->ram[bb] = (uint16_t)f; break;
    case 4: case 5: {
        unsigned rin = sel == 0 ? 0 : sel == 1 ? 1 : sel == 2 ? (f & 1) : (o.v ^ f15);
        if (dst == 4) {
            unsigned qin = sel == 0 ? 0 : sel == 1 ? 1 : sel == 2 ? (r->q & 1) : (f & 1);
            r->q = (uint16_t)((r->q >> 1) | (qin << 15));
        }
        r->ram[bb] = (uint16_t)((f >> 1) | (rin << 15));
        break;
    }
    default: {
        unsigned rin = sel == 0 ? 0 : sel == 1 ? 1 : sel == 2 ? f15 : ((r->q >> 15) & 1);
        if (dst == 6) {
            unsigned qin = sel == 0 ? 0 : sel == 1 ? 1 : sel == 2 ? ((r->q >> 15) & 1) : (spf == R_DIV && !f15);
            r->q = (uint16_t)((r->q << 1) | qin);
        }
        r->ram[bb] = (uint16_t)((f << 1) | rin);
        break;
    }
    }

    /* saut */
    int cnd;
    switch (jmp & 7) {
    case 1: cnd = r->seqcnt == 0xF; break;
    case 2: cnd = o.c; break;
    case 3: cnd = (r->clkcnt & 3) == 0; break;
    case 5: cnd = f15; break;
    case 6: cnd = !f15 && f != 0; break;
    case 7: cnd = f == 0; break;
    default: cnd = 0; break;
    }
    if (jmp & 8) cnd = !cnd;
    r->pc = cnd ? (uint16_t)(t & 0x1FF) : (uint16_t)((r->pc + 1) & 0x1FF);

    if (spf == R_SQLTCH) r->seqcnt = t & 15;
    else if (spf == R_MULT || spf == R_DIV) r->seqcnt = (r->seqcnt + 1) & 15;

    if (rsrc && !r->prev_rsrc) r->rsrclatch = (uint16_t)(t & 0xFF);
    r->prev_rsrc = (uint8_t)rsrc;
    r->prev_dsrc = (uint8_t)dsrc;

    switch (yout) {
    case 2: r->lineaddr = (uint16_t)(y & 0xFFF); break;
    case 3: r->linedata = (uint16_t)(((t & 15) << 12) | (y & 0xFFF)); r->line_sram[r->lineaddr & 0xFFF] = r->linedata; break;
    case 4: r->dynaddr = (uint16_t)(y & 0x3FFF); break;
    case 5: r->dyndata = (uint16_t)y; break;
    case 6: r->yrlatch = (uint16_t)(y & 0x7FF); break;
    case 7: r->ydlatch = (uint16_t)y; break;
    default: break;
    }
    r->divreg = (uint8_t)(spf == R_DIV && !f15);
    r->prev_dred = spf == R_DRED; r->prev_dwrt = spf == R_DWRT; r->prev_swrt = spf == R_SWRT;
    r->clkcnt++;
}

/* =================================================================== */
/* Traceur de lignes                                                   */
/* =================================================================== */
enum { L_FSTOP = 1, L_SREG = 2, L_FSTRT = 3, L_PWRT = 4, L_MULT = 5, L_LSTOP = 6, L_BRES = 7 };
enum { LA_SEQ = 1, LA_X = 2, LA_Y = 3, LA_BAD = 4, LA_FAD = 5, LA_C = 6, LA_Z = 7 };

void cq_line_reset(cq_line *l)
{
    l->fgpc = 0; l->bgpc = 0x80;
    l->fglatch = 0x3F; l->bglatch = 0x3F;
}
void cq_line_swap(cq_line *l)
{
    l->field ^= 1;
    memset(l->ptr + l->field * 256, 0, 256);
}

void cq_line_step(cq_line *l)
{
    const int fg = (l->clkcnt & 3) == 0;

    /* ecriture de pile demandee par le cycle d'avant-plan precedent */
    if ((l->clkcnt & 3) == 1 && (l->fglatch & 0x10) && l->ycnt < 256) {
        uint32_t h = l->xcnt;
        if (h >= 320) h = (h & 0x800) ? 0 : 319;
        unsigned v = l->ycnt & 0xFF;
        uint8_t *p = &l->ptr[l->field * 256 + v];
        uint32_t word = (l->fglatch & 0x08) ? ((h << 8) | l->zlatch)
                                             : (0x80000u | ((uint32_t)(l->clatch & 0x100) << 9) | (h << 8) | (l->clatch & 0xFF));
        l->stack[l->field][(v << 7) | (*p & 0x7F)] = word;
        *p = (uint8_t)((*p + 1) & 0x7F);
    }

    const uint16_t pc = fg ? l->fgpc : l->bgpc;
    const uint64_t w = l->uc[(pc & 0x7F) | (fg ? 0 : 0x80)];
    const unsigned jmp = F(w, 55, 52), latch = F(w, 50, 48), op = F(w, 47, 47), spf = F(w, 46, 44), bb = F(w, 43, 40),
                   dst = F(w, 34, 32), ci = F(w, 31, 31), fn = F(w, 30, 28), pbcs = F(w, 27, 27);
    unsigned aa = F(w, 39, 36), src = F(w, 26, 24);
    uint32_t t = F(w, 63, 56);

    uint32_t d;
    int bgwrite = 0;
    if (fg) d = (l->fglatch & 0x20) ? *l->linedata : l->sram[l->fadlatch & 0xFFF];
    else if (!(l->bglatch & 0x10)) { l->sram[l->badlatch & 0xFFF] = l->sramdlatch; d = 0; bgwrite = 1; }
    else if (l->bglatch & 0x04) d = l->sram[l->badlatch & 0xFFF];
    else d = *l->linedata;
    (void)bgwrite;
    if (op) t = (t & ~0xFu) | ((d >> 12) & 15);
    if (fg && !(l->fglatch & 0x04)) aa |= l->gt0reg;
    if (spf == L_MULT && !(l->q & 1)) src |= 2;

    uint32_t ra = l->ram[aa] & 0xFFF, rb = l->ram[bb] & 0xFFF, rs, ss;
    operands((int)src, ra, rb, l->q & 0xFFF, d & 0xFFF, &rs, &ss);
    alu_t o = alu12((int)fn, rs, ss, (int)ci);
    const uint32_t f = o.f;
    const unsigned f11 = (f >> 11) & 1;
    uint32_t y = f;
    switch (dst) {
    case 0: l->q = (uint16_t)f; break;
    case 1: break;
    case 2: y = ra; l->ram[bb] = (uint16_t)f; break;
    case 3: l->ram[bb] = (uint16_t)f; break;
    case 4: case 5:
        if (dst == 4) l->q = (uint16_t)(((l->q & 0xFFF) >> 1) | (fg ? 0 : 0x800));
        l->ram[bb] = (uint16_t)((f >> 1) | ((f11 ^ o.v) << 11));
        break;
    default:
        if (dst == 6) l->q = (uint16_t)((l->q << 1) & 0xFFF);
        l->ram[bb] = (uint16_t)(((f << 1) | (fg ? 0 : 1)) & 0xFFF);
        break;
    }

    int cnd;
    switch (jmp & 7) {
    case 1: cnd = f11; break;
    case 2: cnd = l->seqcnt == 0xFFF; break;
    case 3: cnd = f != 0 && !f11; break;
    case 4: cnd = o.c; break;
    case 5: cnd = f == 0; break;
    default: cnd = 0; break;
    }
    if (jmp & 8) cnd = !cnd;

    const unsigned dx = (l->sreg >> 3) & 1, dy = (l->sreg >> 2) & 1, bres = spf == L_BRES;
    if (fg) {
        l->fgpc = cnd ? (uint16_t)(t & 0x7F) : (uint16_t)((pc + 1) & 0x7F);
        /* compteurs X/Y (pas de Bresenham) */
        const unsigned mux = (((l->sreg >> 1) & 1) << 1) | (dx ^ dy);
        unsigned xinh, yinh;
        switch (mux) {
        case 0: xinh = !bres; yinh = !(l->gt0reg && bres); break;
        case 1: xinh = (l->fglatch >> 1) & 1; yinh = l->fglatch & 1; break;
        case 2: xinh = !(l->gt0reg && bres); yinh = !bres; break;
        default: xinh = l->fglatch & 1; yinh = (l->fglatch >> 1) & 1; break;
        }
        if (latch != LA_X && !xinh) l->xcnt = (uint16_t)((l->xcnt + (dx ? 1 : 0xFFF)) & 0xFFF);
        if (latch != LA_Y && !yinh) l->ycnt = (uint16_t)((l->ycnt + (dy ? 1 : 0xFFF)) & 0xFFF);
    } else {
        l->bgpc = cnd ? (uint16_t)((t & 0x7F) | 0x80) : (uint16_t)(((pc + 1) & 0x7F) | 0x80);
    }

    switch (latch) {
    case LA_SEQ: l->seqcnt = (uint16_t)(y & 0xFFF); break;
    case LA_X: if (fg) l->xcnt = (uint16_t)(y & 0xFFF); break;
    case LA_Y: if (fg) l->ycnt = (uint16_t)(y & 0xFFF); break;
    case LA_BAD: l->badlatch = (uint16_t)(y & 0xFFF); break;
    case LA_FAD: l->fadlatch = (uint16_t)(y & 0xFFF); break;
    case LA_C: l->clatch = (uint16_t)(y & 0x1FF); break;
    case LA_Z: l->zlatch = (uint16_t)(y & 0xFF); break;
    default: break;
    }

    if (fg) {
        unsigned dowrt, ss2;
        if (spf == L_FSTOP) { dowrt = l->fdxreg ^ dx; ss2 = l->fdxreg; }
        else if (spf == L_LSTOP) { dowrt = ((l->sreg >> 7) & 1) ^ dx; ss2 = dx; }
        else { dowrt = bres && (((l->sreg >> 1) & 1) || l->gt0reg); ss2 = dy; }
        l->fglatch = (uint8_t)(((latch != LA_FAD) << 5) | (dowrt << 4) | (ss2 << 3) | (pbcs << 2) | ((!bres) << 1) | (!(l->gt0reg && bres)));
    } else {
        unsigned was_pwrt = !(l->bglatch & 0x20);
        if (was_pwrt) l->sramdlatch = (uint16_t)(((t & 15) << 12) | (y & 0xFFF));
        unsigned b5 = spf != L_PWRT, b4 = (l->bglatch >> 5) & 1;
        unsigned b2 = was_pwrt || (spf != L_PWRT && latch == LA_BAD);
        l->bglatch = (uint8_t)((b5 << 5) | (b4 << 4) | (b2 << 2));
    }

    if (spf == L_SREG) { l->sreg = (uint8_t)((l->sreg << 1) | !f11); l->gt0reg = f != 0 && !f11; }
    else if (spf == L_FSTRT) l->fdxreg = (l->sreg >> 3) & 1;
    else if (bres && latch != LA_SEQ) { l->seqcnt = (l->seqcnt + 1) & 0xFFF; l->gt0reg = f != 0 && !f11; }
    l->clkcnt++;
}

/* =================================================================== */
/* Son                                                                 */
/* =================================================================== */
void cq_snd_reset(cq_snd *s) { s->pc = 0; s->prev_ipram = s->prev_ipwrt = 1; }

void cq_snd_step(cq_snd *s)
{
    const uint64_t w = s->uc[s->pc];
    const unsigned bb = F(w, 55, 52), aa = F(w, 51, 48), ci = F(w, 47, 47), fn = F(w, 46, 44), ramen = F(w, 43, 43),
                   src = F(w, 42, 40), rtnltch = F(w, 39, 39), jmp = F(w, 38, 36), inca = F(w, 35, 35), dst = F(w, 34, 32),
                   ipram = F(w, 31, 31), ipwrt = F(w, 30, 30), latch = F(w, 29, 28), rtn = F(w, 27, 27), rinn = F(w, 26, 26);
    const uint32_t t = rtn ? s->rtnlatch : F(w, 63, 56);
    const uint32_t d = ramen ? s->prom[s->platch & 0x7FF] : s->dinlatch;

    uint32_t ra = s->ram[aa], rb = s->ram[bb], rs, ss;
    operands((int)src, ra, rb, s->q, d, &rs, &ss);
    alu_t o = alu16((int)fn, rs, ss, (int)ci);
    const uint32_t f = o.f;
    const unsigned f15 = (f >> 15) & 1, rin = !rinn;
    uint32_t y = f;
    switch (dst) {
    case 0: s->q = (uint16_t)f; break;
    case 1: break;
    case 2: y = ra; s->ram[bb] = (uint16_t)f; break;
    case 3: s->ram[bb] = (uint16_t)f; break;
    case 4: s->q = (uint16_t)((s->q >> 1) | ((!(f15 ^ ((f >> 1) & 1))) << 15)); s->ram[bb] = (uint16_t)((f >> 1) | (rin << 15)); break;
    case 5: s->ram[bb] = (uint16_t)((f >> 1) | (rin << 15)); break;
    case 6: s->q = (uint16_t)(s->q << 1); s->ram[bb] = (uint16_t)((f << 1) | rin); break;
    default: s->ram[bb] = (uint16_t)((f << 1) | rin); break;
    }

    /* acces SRAM demande par le cycle precedent */
    if (!s->prev_ipram) {
        uint16_t a = (uint16_t)((s->adrlatch | (s->adrcntr & 0x7F)) & 0x7FF);
        if (!s->prev_ipwrt) s->sram[a] = s->ramwlatch; else s->dinlatch = s->sram[a];
    }

    switch (latch) {
    case 0: s->platch = (uint16_t)(((t & 3) << 9) | ((y >> 6) & 0x1FF)); break;
    case 1: {
        unsigned ch = (s->adrcntr >> 3) & 15;       /* bit 0 = cote (1 = gauche), bits 3-1 = CNA */
        int v = (int)(((y >> 4) & 0xFFF) ^ 0x800) - 0x800;
        s->dac[((ch & 1) ? 8 : 0) + ((ch >> 1) & 7)] = (int16_t)v;
        break;
    }
    case 2: s->adrcntr = (uint8_t)(y & 0x7F); s->adrlatch = (uint16_t)(y & 0x780); break;
    default: break;
    }

    int cnd;
    switch (jmp) {
    case 0: cnd = 1; break;
    case 2: cnd = !f15; break;
    case 3: cnd = f15; break;
    case 5: cnd = f != 0; break;
    case 6: cnd = !o.v; break;
    case 7: cnd = !(s->adrcntr & 0x80); break;
    default: cnd = 0; break;
    }
    s->pc = cnd ? (uint8_t)t : (uint8_t)(s->pc + 1);
    if (rtnltch) s->rtnlatch = (uint8_t)F(w, 63, 56);
    if (inca && latch != 2) s->adrcntr = (uint8_t)(s->adrcntr + 1);
    if (!ipwrt) s->ramwlatch = (uint16_t)y;
    s->prev_ipram = (uint8_t)ipram; s->prev_ipwrt = (uint8_t)ipwrt;
}
