#pragma GCC optimize ("O2")
/* cubeq.c : processeurs en tranches de bits de Cube Quest (rotation, traceur de lignes, son).
   Chaque micro-instruction (64 bits) commande des Am2901 (16 registres + Q). Ecrit pour ce core. */
#include <string.h>
#include <stdbool.h>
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
static inline uint16_t rot_saddr(const cq_rot *r, unsigned prsrc) { return prsrc ? (uint16_t)(0x700 | r->rsrclatch) : (uint16_t)(r->yrlatch & 0x7FF); }
static void line_run(cq_line *l, uint32_t upto);
/* L'essentiel des micro-instructions n'a ni saut, ni acces memoire, ni cas particulier : chemin court. */
enum { K_A1 = 1, K_A2, K_A3, K_I2, K_I3, K_ADD, K_Z2, K_Z3, K_Q2, K_N3, K_L6, K_D, K_D0 = K_D, K_D1, K_D2, K_D3, K_D5, K_DA3 };
/* ecriture dans la file du traceur */
static __attribute__((noinline)) void rot_lw(cq_rot *r, cq_line *l, uint32_t t, uint32_t y, uint32_t clk)
{
    const uint16_t nd = (uint16_t)(((t & 15) << 12) | (y & 0xFFF)), la = r->lineaddr & 0xFFF;
    uint16_t *ps = &r->line_sram[la];
    /* le traceur doit etre a l'heure, sauf s'il attend sur une autre case de sa file */
    if ((nd != *ps || nd != r->linedata) && !(l->idle && la != (l->badlatch & 0xFFF) && la != (l->fadlatch & 0xFFF))) {
        line_run(l, clk);
        if (la == (l->badlatch & 0xFFF) || !(l->bglatch & 4)) { l->bg_idle = 0; l->bg_clk = l->clkcnt - 17; }
        l->idle = 0;
    }
    r->linedata = nd; *ps = nd;
}
static __attribute__((noinline)) void rot_run(cq_rot *r, cq_line *l, const uint32_t upto)
{
    const cq_ruc *const uc = r->uc;
    uint16_t *const ram = r->ram, *const dram = r->dram;
    uint32_t clk = r->clkcnt;
    unsigned pc = r->pc & 0x1FF, q = r->q;
    unsigned pdsrc = r->prev_dsrc, prsrc = r->prev_rsrc, divreg = r->divreg;
    unsigned pmem = (r->prev_swrt ? 1u : 0) | (r->prev_dwrt ? 2u : 0) | (r->prev_dred ? 4u : 0);
    while (clk != upto) {
        if (pc == 3 && !dram[ram[0] & 0x3FFF]) {      /* attente d'une commande : boucle 3-4-4-5 de 4 horloges */
            if (clk - r->idle_clk == 4) {
                clk += (upto - clk) & ~3u;
                r->idle_clk = clk - 4;
                if (clk == upto) break;
            }
            r->idle_clk = clk;
        }
        const cq_ruc *const u = &uc[pc];
        if (u->loop && !pmem) {              /* boucles d'une seule micro-instruction (la moitie du temps de calcul) */
            unsigned n;
            if (u->loop == 1) {              /* attente de synchronisation : jusqu'a l'horloge multiple de 4 */
                n = (4 - (clk & 3)) & 3;
                if (n > upto - clk) n = upto - clk;
            } else {
                n = 16 - r->seqcnt;
                if (n > upto - clk) n = upto - clk;
                const unsigned k = n;
                if (u->loop == 2) {          /* multiplication signee, 1 bit par tour */
                    const int a = (int16_t)ram[u->aa]; int b = (int16_t)ram[u->bb];
                    for (unsigned i = 0; i < k; i++) {
                        const int sum = (a & -(int)(q & 1)) + b;
                        q = (q >> 1) | ((unsigned)(sum & 1) << 15);
                        b = sum >> 1;
                    }
                    ram[u->bb] = (uint16_t)b; divreg = 0;
                } else {                     /* division, 1 bit par tour */
                    const unsigned a = ram[u->aa]; unsigned b = ram[u->bb];
                    for (unsigned i = 0; i < k; i++) {
                        const unsigned f = (divreg ? b - a : b + a) & 0xFFFF;
                        b = ((f << 1) | (q >> 15)) & 0xFFFF;
                        divreg = !(f >> 15);
                        q = ((q << 1) | divreg) & 0xFFFF;
                    }
                    ram[u->bb] = (uint16_t)b;
                }
                const unsigned sc = r->seqcnt + k;
                if (sc == 16) pc = (pc + 1) & 0x1FF;
                r->seqcnt = sc & 15;
            }
            if (n) {
                if ((r->pend_w | r->pend_r) && (((clk + n - 1) ^ (clk - 1)) & ~3u)) {    /* DRAM servie pendant la boucle */
                    if (r->pend_w) dram[r->dynaddr & 0x3FFF] = r->dyndata;
                    else r->dinlatch = dram[r->dynaddr & 0x3FFF];
                    r->pend_w = r->pend_r = 0;
                }
                if (u->loop == 1) divreg = 0;
                prsrc = 0; pdsrc = u->dsrc;
                clk += n;
                continue;
            }
        }
        /* micro-instructions les plus courantes (sans ecriture memoire en attente) : un seul aiguillage */
        if (u->k && !pmem && !((r->pend_w | r->pend_r) && (clk & 3) == 0)) {
            const uint32_t ra = ram[u->aa];
            uint32_t f, y;
            if (u->k >= K_D) {
                f = pdsrc == 0 ? r->dinlatch : pdsrc == 3 ? u->t : pdsrc == 2 ? r->ydlatch : r->sram[rot_saddr(r, prsrc)];
                if (!u->sexn) f = (f & 0x0FFF) | ((f & 0x800) ? 0xF000 : 0);
            } else f = ra;
            y = ra;
            switch (u->k) {
            case K_A1: case K_D1: y = f; break;
            case K_A2: case K_D2: ram[u->bb] = (uint16_t)f; break;
            case K_A3: case K_D3: ram[u->bb] = (uint16_t)f; y = f; break;
            case K_I2: f = (ra + 1) & 0xFFFF; ram[u->bb] = (uint16_t)f; break;
            case K_I3: f = (ra + 1) & 0xFFFF; ram[u->bb] = (uint16_t)f; y = f; break;
            case K_ADD: f = (ra + ram[u->bb]) & 0xFFFF; ram[u->bb] = (uint16_t)f; y = f; break;
            case K_Z2: f = 0; ram[u->bb] = 0; break;
            case K_Z3: f = 0; ram[u->bb] = 0; y = 0; break;
            case K_Q2: f = q; ram[u->bb] = (uint16_t)q; break;
            case K_N3: f = ra ^ 0xFFFF; ram[u->bb] = (uint16_t)f; y = f; break;
            case K_L6: y = f; ram[u->bb] = (uint16_t)((f << 1) | (q >> 15)); q = (q << 1) & 0xFFFF; break;
            case K_D0: q = f; y = f; break;
            case K_D5: ram[u->bb] = (uint16_t)(f >> 1); y = f; break;
            default: f = (f + ra) & 0xFFFF; ram[u->bb] = (uint16_t)f; y = f; break;       /* K_DA3 */
            }
            pc = (pc + 1) & 0x1FF;
            if (u->jmp) {
                unsigned cnd;
                switch (u->jmp & 7) {
                case 1: cnd = r->seqcnt == 0xF; break;
                case 3: cnd = (clk & 3) == 0; break;
                case 5: cnd = f >> 15; break;
                case 6: cnd = !(f >> 15) && f != 0; break;
                case 7: cnd = f == 0; break;
                default: cnd = 0; break;
                }
                if (cnd ^ (u->jmp >> 3)) pc = u->t & 0x1FF;
            }
            divreg = 0; prsrc = 0; pdsrc = u->dsrc; pmem = u->mem;
            if (u->yout) {
                switch (u->yout) {
                case 2: r->lineaddr = (uint16_t)(y & 0xFFF); break;
                case 3: rot_lw(r, l, u->t, y, clk); break;
                case 4: r->dynaddr = (uint16_t)(y & 0x3FFF); break;
                case 5: r->dyndata = (uint16_t)y; break;
                case 6: r->yrlatch = (uint16_t)(y & 0x7FF); break;
                case 7: r->ydlatch = (uint16_t)y; break;
                default: break;
                }
            }
            clk++;
            continue;
        }
        uint32_t t = u->t;
        /* DRAM : servie au debut d'un cycle de synchronisation */
        if ((r->pend_w | r->pend_r) && (clk & 3) == 0) {
            if (r->pend_w) dram[r->dynaddr & 0x3FFF] = r->dyndata;
            else r->dinlatch = dram[r->dynaddr & 0x3FFF];
            r->pend_w = r->pend_r = 0;
        }
        /* bus D (source choisie par la micro-instruction precedente) */
        uint32_t d = pdsrc == 0 ? r->dinlatch : pdsrc == 3 ? t : pdsrc == 2 ? r->ydlatch : r->sram[rot_saddr(r, prsrc)];
        if (pmem) {
            if (pmem & 1) r->sram[rot_saddr(r, prsrc)] = (uint16_t)d;
            if (pmem & 2) r->pend_w = 1;
            if (pmem & 4) r->pend_r = 1;
        }
        unsigned op = u->op, ci = u->ci;
        if (u->sp) {
            const unsigned spf = u->spf;
            if (spf == R_RET) { if (pdsrc != 3) t = d; }
            else if (spf == R_OP) t = (t & ~0xFu) | ((d >> 12) & 15);
            else if (spf == R_MULT) { if (!(q & 1)) op |= 2 << 3; }
            else if (spf == R_DIV && divreg) { op |= 1; ci = 1; }
            if (!u->sexn) d = (d & 0x0FFF) | ((d & 0x800) ? 0xF000 : 0);
        }
        const uint32_t ra = ram[u->aa], rb = ram[u->bb];
        uint32_t res, rr = 0, ss = 0;            /* res : 17 bits (retenue) */
#define ALU8(s, A, B) \
        case (s) * 8 + 0: rr = (A); ss = (B); res = rr + ss + ci; break; \
        case (s) * 8 + 1: rr = (A) ^ 0xFFFF; ss = (B); res = rr + ss + ci; break; \
        case (s) * 8 + 2: rr = (A); ss = (B) ^ 0xFFFF; res = rr + ss + ci; break; \
        case (s) * 8 + 3: res = (A) | (B); break; \
        case (s) * 8 + 4: res = (A) & (B); break; \
        case (s) * 8 + 5: res = ((A) ^ 0xFFFF) & (B); break; \
        case (s) * 8 + 6: res = (A) ^ (B); break; \
        case (s) * 8 + 7: res = (A) ^ (B) ^ 0xFFFF; break;
        switch (op & 63) {
        ALU8(0, ra, q)
        ALU8(1, ra, rb)
        ALU8(2, 0u, q)
        ALU8(3, 0u, rb)
        ALU8(4, 0u, ra)
        ALU8(5, d, ra)
        ALU8(6, d, q)
        default:
        ALU8(7, d, 0u)
        }
        const uint32_t f = res & 0xFFFF;
        const unsigned f15 = f >> 15;
        uint32_t y = f;
        switch (u->dst) {
        case 0: q = f; break;
        case 1: break;
        case 2: y = ra; ram[u->bb] = (uint16_t)f; break;
        case 3: ram[u->bb] = (uint16_t)f; break;
        case 4: case 5: {
            const unsigned sel = u->sel; unsigned rin;
            if (sel == 3) {                      /* debordement (inverse pour les soustractions, comme alu16) */
                unsigned v = 0;
                if ((op & 7) < 3) { v = (((rr ^ ss ^ res) >> 15) & 1) ^ ((res >> 16) & 1); if (op & 7) v = !v; }
                rin = v ^ f15;
            } else rin = sel == 0 ? 0 : sel == 1 ? 1 : (f & 1);
            if (u->dst == 4) q = (q >> 1) | ((sel == 0 ? 0 : sel == 1 ? 1 : sel == 2 ? (q & 1) : (f & 1)) << 15);
            ram[u->bb] = (uint16_t)((f >> 1) | (rin << 15));
            break;
        }
        default: {
            const unsigned sel = u->sel, rin = sel == 0 ? 0 : sel == 1 ? 1 : sel == 2 ? f15 : (q >> 15);
            if (u->dst == 6) q = ((q << 1) | (sel == 0 ? 0 : sel == 1 ? 1 : sel == 2 ? (q >> 15) : (u->spf == R_DIV && !f15))) & 0xFFFF;
            ram[u->bb] = (uint16_t)((f << 1) | rin);
            break;
        }
        }
        /* saut */
        if (!u->jmp) pc = (pc + 1) & 0x1FF;
        else {
            unsigned cnd;
            switch (u->jmp & 7) {
            case 1: cnd = r->seqcnt == 0xF; break;
            case 2: cnd = (op & 7) < 3 ? (((res >> 16) & 1) ^ ((op & 7) != 0)) : 0; break;
            case 3: cnd = (clk & 3) == 0; break;
            case 5: cnd = f15; break;
            case 6: cnd = !f15 && f != 0; break;
            case 7: cnd = f == 0; break;
            default: cnd = 0; break;
            }
            pc = (cnd ^ (u->jmp >> 3)) ? (t & 0x1FF) : ((pc + 1) & 0x1FF);
        }
        divreg = 0;
        if (u->sp) {
            const unsigned spf = u->spf;
            if (spf == R_SQLTCH) r->seqcnt = t & 15;
            else if (spf == R_MULT || spf == R_DIV) { r->seqcnt = (r->seqcnt + 1) & 15; divreg = spf == R_DIV && !f15; }
            if (u->rsrc && !prsrc) r->rsrclatch = (uint16_t)(t & 0xFF);
        }
        prsrc = u->rsrc; pdsrc = u->dsrc; pmem = u->mem;
        switch (u->yout) {
        case 2: r->lineaddr = (uint16_t)(y & 0xFFF); break;
        case 3: rot_lw(r, l, t, y, clk); break;
        case 4: r->dynaddr = (uint16_t)(y & 0x3FFF); break;
        case 5: r->dyndata = (uint16_t)y; break;
        case 6: r->yrlatch = (uint16_t)(y & 0x7FF); break;
        case 7: r->ydlatch = (uint16_t)y; break;
        default: break;
        }
        clk++;
    }
    r->clkcnt = clk; r->pc = (uint16_t)pc; r->q = (uint16_t)q;
    r->prev_dsrc = (uint8_t)pdsrc; r->prev_rsrc = (uint8_t)prsrc; r->divreg = (uint8_t)divreg;
    r->prev_swrt = pmem & 1; r->prev_dwrt = (pmem >> 1) & 1; r->prev_dred = (pmem >> 2) & 1;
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
    l->idle = l->bg_idle = 0; l->bg_clk = l->clkcnt - 17;
    l->ycnt = 0xFFF;      /* sinon fglatch (ecriture active) ajoute un point parasite, reste de l'image precedente : traits */
}
void cq_line_swap(cq_line *l)
{
    l->field ^= 1;
    memset(l->ptr + l->field * 256, 0, 256);
    l->npool[l->field] = 0;
}

static inline void line_wr(cq_line *l)
{
    /* ecriture de pile demandee par le cycle d'avant-plan precedent */
    if ((l->fglatch & 0x10) && l->ycnt < 256) {
        uint32_t h = l->xcnt;
        if (h >= 320) h = (h & 0x800) ? 0 : 319;
        unsigned v = l->ycnt & 0xFF;
        uint8_t *p = &l->ptr[l->field * 256 + v];
        uint32_t word = (l->fglatch & 0x08) ? ((h << 8) | l->zlatch)
                                             : (0x80000u | ((uint32_t)(l->clatch & 0x100) << 9) | (h << 8) | (l->clatch & 0xFF));
        const unsigned i = l->field * 256u + v, n = l->npool[l->field];
        if (n < l->pool_max && *p < 0x7F) {
            uint32_t *pool = l->pool[l->field];
            pool[n] = (word & 0x1FFFFu) | ((word & 0x80000u) >> 2) | 0xFFFC0000u;
            if (*p) pool[l->tail[i]] = (pool[l->tail[i]] & 0x3FFFFu) | ((uint32_t)n << 18); else l->head[i] = (uint16_t)n;
            l->tail[i] = (uint16_t)n; l->npool[l->field] = (uint16_t)(n + 1);
            (*p)++;
        }
    }
}
static inline __attribute__((always_inline)) void line_exec(cq_line *l, const int fg);
void cq_line_step(cq_line *l)
{
    const int fg = (l->clkcnt & 3) == 0;

    if ((l->clkcnt & 3) == 1) line_wr(l);
    line_exec(l, fg);
    l->clkcnt++;
}
static inline __attribute__((always_inline)) void line_exec(cq_line *l, const int fg)
{
    const uint16_t pc = fg ? l->fgpc : l->bgpc;
    const cq_luc *u = &l->uc[(pc & 0x7F) | (fg ? 0 : 0x80)];
    const unsigned jmp = u->jmp, latch = u->latch, op = u->op, spf = u->spf, bb = u->bb, dst = u->dst, ci = u->ci, fn = u->fn, pbcs = u->pbcs;
    unsigned aa = u->aa, src = u->src;
    uint32_t t = u->t;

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
}

static __attribute__((noinline)) void line_fg(cq_line *l) { line_exec(l, 1); }
static __attribute__((noinline)) void line_bg(cq_line *l) { line_exec(l, 0); }

/* Traceur seul jusqu'a l'horloge upto (registre LINEDATA constant pendant ce temps).
   - arriere-plan : boucle 90-87-91-92 (16 horloges) tant que LINEDATA = 7000 (rien a faire) ;
   - avant-plan : boucle 10-07-11-12 (16 horloges) tant que la file est vide. */
static void line_run(cq_line *l, uint32_t upto)
{
    if (l->idle) l->clkcnt += (upto - l->clkcnt) & ~15u;
    while (l->clkcnt != upto) {
        const unsigned ph = l->clkcnt & 3;
        if (!l->bg_idle && ph && l->bgpc == 0x90 && (l->bglatch & 0x14) == 0x14 && l->sram[l->badlatch & 0xFFF] == 0x7000 && l->clkcnt - l->bg_clk >= 16) {
            if (l->clkcnt - l->bg_clk == 16) l->bg_idle = 1;              /* une boucle complete faite : etat stable */
            l->bg_clk = l->clkcnt;
        }
        if (l->bg_idle) {
            l->fg_clk = l->clkcnt - 17;
            while (upto - l->clkcnt >= 16) {
                /* avant-plan a vide aussi ? (meme etat a 16 horloges d'ecart) */
                if ((l->fgpc == 7 || (l->fgpc >= 0x10 && l->fgpc <= 0x12)) && l->sram[l->fadlatch & 0xFFF] == 0x7000) {
                    if (l->fg_clk + 16 == l->clkcnt && l->fg_pc == l->fgpc && l->fg_r7 == l->ram[7] && l->fg_fad == l->fadlatch) {
                        l->clkcnt += (upto - l->clkcnt) & ~15u;
                        l->idle = 1;
                        break;
                    }
                    l->fg_clk = l->clkcnt; l->fg_pc = l->fgpc; l->fg_r7 = l->ram[7]; l->fg_fad = l->fadlatch;
                }
                if (ph == 1) for (int i = 0; i < 4; i++) { line_wr(l); line_fg(l); }
                else for (int i = 0; i < 4; i++) { line_fg(l); line_wr(l); }
                l->clkcnt += 16;
            }
            if (l->clkcnt == upto) return;
            for (; l->clkcnt != upto; l->clkcnt++) {
                const unsigned p = l->clkcnt & 3;
                if (p == 1) line_wr(l);
                if (p) line_bg(l); else line_fg(l);
            }
            return;
        }
        if (ph == 1) line_wr(l);
        if (ph) line_bg(l); else line_fg(l);
        l->clkcnt++;
    }
}
void cq_video_run(cq_rot *r, cq_line *l, uint32_t upto)
{
    rot_run(r, l, upto);
    line_run(l, upto);
}

void cq_rot_decode(cq_ruc *u, uint64_t w)
{
    u->t = (uint16_t)F(w, 63, 52); u->jmp = F(w, 51, 48); u->spf = F(w, 47, 44); u->rsrc = F(w, 43, 43); u->yout = F(w, 42, 40); u->sel = F(w, 39, 38);
    u->dsrc = F(w, 37, 36); u->bb = F(w, 35, 32); u->aa = F(w, 31, 28); u->dst = F(w, 27, 24); u->ci = F(w, 23, 23);
    u->fn = F(w, 22, 20); u->sexn = F(w, 19, 19); u->src = F(w, 18, 16);
    u->op = (uint8_t)(u->src * 8 + u->fn);
    u->sp = u->spf == R_RET || u->spf == R_OP || u->spf == R_MULT || u->spf == R_DIV || u->spf == R_SQLTCH || !u->sexn || u->rsrc;
    u->mem = (uint8_t)((u->spf == R_SWRT ? 1 : 0) | (u->spf == R_DWRT ? 2 : 0) | (u->spf == R_DRED ? 4 : 0));
    u->loop = u->k = 0;                   /* reconnu par cq_rot_loops (il faut l'adresse) */
}
/* micro-instruction qui saute sur elle-meme : 1 = attente de synchronisation, 2 = multiplication, 3 = division */
void cq_rot_loops(cq_ruc *u, int pc)
{
    static const struct { uint8_t op, ci, dst, k; } kt[] = {
        {35,2,1,K_A1}, {35,2,2,K_A2}, {35,2,3,K_A3}, {32,1,2,K_I2}, {32,1,3,K_I3}, {8,0,3,K_ADD}, {28,2,2,K_Z2}, {28,2,3,K_Z3},
        {19,2,2,K_Q2}, {39,2,3,K_N3}, {35,2,6,K_L6}, {59,2,0,K_D0}, {59,2,1,K_D1}, {59,2,2,K_D2}, {59,2,3,K_D3}, {59,2,5,K_D5}, {40,0,3,K_DA3},
    };
    u->k = 0;
    const bool spx = u->spf == R_RET || u->spf == R_OP || u->spf == R_MULT || u->spf == R_DIV || u->spf == R_SQLTCH || u->rsrc;
    if (!spx && (u->jmp & 7) != 2)
        for (unsigned i = 0; i < sizeof(kt) / sizeof(kt[0]); i++)
            if (kt[i].op == u->op && kt[i].dst == u->dst && (kt[i].ci == 2 || kt[i].ci == u->ci) &&
                !(u->dst == 6 && u->sel != 3) && !(u->dst == 5 && u->sel != 0)) u->k = kt[i].k;
    if ((u->t & 0x1FF) != (unsigned)pc || u->rsrc || u->yout || u->mem) return;
    if (u->jmp == 11 && u->op == 4 * 8 + 3 && u->dst == 1 && u->spf == 0) u->loop = 1;
    if (u->jmp == 9 && u->op == 1 * 8 + 0 && !u->ci && u->sel == 3 && u->aa != u->bb) {
        if (u->spf == R_MULT && u->dst == 4) u->loop = 2;
        if (u->spf == R_DIV && u->dst == 6) u->loop = 3;
    }
}
void cq_line_decode(cq_luc *u, uint64_t w)
{
    u->t = F(w, 63, 56); u->jmp = F(w, 55, 52); u->latch = F(w, 50, 48); u->op = F(w, 47, 47); u->spf = F(w, 46, 44); u->bb = F(w, 43, 40);
    u->aa = F(w, 39, 36); u->dst = F(w, 34, 32); u->ci = F(w, 31, 31); u->fn = F(w, 30, 28); u->pbcs = F(w, 27, 27); u->src = F(w, 26, 24);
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
