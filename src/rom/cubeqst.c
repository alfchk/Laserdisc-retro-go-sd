#pragma GCC optimize ("O2")
/* cubeqst.c : Cube Quest (Simutrek 1983), ecrit pour ce core.
   68000 8 MHz + trois processeurs en tranches de bits (cubeq.c) + lecteur PR-8210 modifie par Simutrek.
   Notes materiel dans CLAUDE.md (session 2026-11-28 (3)). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "gw_rom.h"
#include "gw_singe.h"       /* gw_malloc */
#include "m68k.h"
#include "cubeq.h"

FILE *rom_open_ci(const char *dir, const char *name);   /* rom_lair.c */

enum { CQ_POOL = 6144 };     /* traits par trame (4214 au plus vus au banc) */
typedef struct {
    uint8_t  nv[0x1000], wram[0x1000];
    uint16_t dram[16384], ssram[2048], pal[256], pal565[256];
    uint32_t pool[2][CQ_POOL];
    uint16_t head[512], tail[512], npool[2];
    m68k     cpu;
    unsigned long cst;       /* 68000 : debut de l'instruction */
    uint16_t resetctl, in0;
    uint8_t  fld, pal_dirty, half;
    uint8_t  srch_n, jumped, coin_q, coin_t; int8_t dx, dy; uint8_t hold;
    int32_t  srch, frame, delta;
    uint8_t  tx, ty;         /* boule (compteurs) */
} cqst_t;
/* donnees des processeurs video, en memoire rapide (ITCM) sur la console */
typedef struct { cq_rot rot; cq_line ln; cq_ruc ruc[512]; cq_luc luc[256]; } cqhot_t;
static cqst_t *q;
static cqhot_t *hot;
static void (*video_run)(cq_rot *r, cq_line *l, uint32_t upto) = cq_video_run;
static uint8_t *rom;         /* 128 Ko */
/* Le programme ne relit jamais le travail des processeurs video (banc : memoire du 68000 identique sur 2300 trames avec la
   video eteinte), et une image 3D prend 2 trames (remise a zero des processeurs au debut). Les ecritures du 68000 dans la
   DRAM sont donc notees avec leur heure, et les processeurs video les rejouent dans le temps libre du tour : la partie, la
   video du disque et le son passent avant ; si le temps manque, les images 3D suivantes sont sautees. */
enum { LOG_N = 1024 };
typedef struct { uint32_t t; uint16_t a, v; } wlog_t;
typedef struct {
    uint16_t dram[16384];    /* vue du 68000 */
    uint32_t dirty[512];     /* mots ecrits pas encore passes aux processeurs video */
    wlog_t   log0[LOG_N];
} vq_t;
static wlog_t *vlog;        /* plus grand si la memoire le permet : journal plein = calcul 3D force, en retard */
static uint16_t vlog_n;
static vq_t *vq;
static uint32_t vbase, vpos, vbeg, vend, deadline, read_cyc;
static uint16_t nlog, ilog;
static uint8_t busy, logging, disp, ingame, nplay;   /* nplay : trames de lecture normale de suite (les demi-tours de la video en font 2) */
uint32_t cq_dbg[8] __attribute__((used));   /* mesures : images demandees, sautees, finies, cycles, cycles de la derniere, demandes de calcul */
static inline uint32_t vnow(void) { return vbase + (uint32_t)((q->cst * 5 + 7) / 8); }
static inline uint32_t cycles(void)
{
#if defined(__arm__)
    return *(volatile uint32_t *)0xE0001004;   /* DWT_CYCCNT */
#else
    return 0;
#endif
}
/* avance les processeurs video jusqu'a l'heure du 68000, sans depasser le temps alloue (force : sans limite) */
static void catchup(bool force)
{
    const uint32_t c0 = cycles();
    if (busy) cq_dbg[5]++;
    while (busy) {
        const uint32_t tgt = ilog < nlog ? vlog[ilog].t : logging ? vnow() : vend;
        if ((int32_t)(tgt - vpos) > 0) {
            if (!force && (int32_t)(cycles() - deadline) >= 0) { cq_dbg[3] += cycles() - c0; return; }
            const uint32_t n = tgt - vpos < 2000 ? tgt - vpos : 2000;
            video_run(&hot->rot, &hot->ln, hot->rot.clkcnt + n);
            vpos += n;
        } else if (ilog < nlog) { q->dram[vlog[ilog].a] = vlog[ilog].v; ilog++; }
        else if (logging) { cq_dbg[3] += cycles() - c0; return; }
        else { busy = 0; cq_dbg[2]++; cq_dbg[3] += cycles() - c0; cq_dbg[4] = cq_dbg[3]; cq_dbg[3] = 0; cq_dbg[6] += cq_dbg[4] >> 8; disp = hot->ln.field; }
    }
}
/* ---- Son : 16 voix FM (modulante + porteuse) et 64 enveloppes, d'apres le microprogramme de la carte son.
   Voix k, mots 8k : 0 frequence modulante, 1 phase, 2 niveau, 3 frequence porteuse, 4 phase, 5 niveau.
   Enveloppe n, mots 128+4n : 0 pas, 1 masque de bruit, 2 accumulateur. Un echantillon = 16 voix + 1 enveloppe (234 horloges
   a 5 MHz = 21368 Hz ; 65 echantillons pour un tour d'enveloppes). */
enum { SND_HZ = 21368, SND_FIFO = 2048 };
typedef struct { uint16_t wave[512], expo[512], q; uint8_t stage, run; int fn; uint32_t acc; int32_t last; int16_t fifo[SND_FIFO]; } csnd_t;
static csnd_t *sd;
static uint16_t *snd_dac;                    /* banc : les 16 voix du dernier echantillon */
static int snd_sample(void)
{
    uint16_t *S = q->ssram;
    const uint16_t *const W = sd->wave, *const X = sd->expo;
    unsigned lfsr = sd->q;
    int out = 0;
    for (int k = 0; k < 16; k++, S += 8) {
        unsigned ph = (S[1] + S[0]) & 0xFFFF;
        S[1] = (uint16_t)ph;
        unsigned y = (S[2] + W[(ph >> 6) & 0x1FF]) & 0xFFFF;
        unsigned c = (S[4] + S[3]) & 0xFFFF;
        S[4] = (uint16_t)c;
        if (y & 0x8000) c += (ph & 0x8000) ? 0u - X[(y >> 6) & 0x1FF] : X[(y >> 6) & 0x1FF];
        unsigned z = (S[5] + W[(c >> 6) & 0x1FF]) & 0xFFFF;
        int v = 0;
        if (z & 0x8000) { v = X[(z >> 6) & 0x1FF]; v = (int16_t)((c & 0x8000) ? -v : v) >> 4; }
        if (snd_dac) snd_dac[k] = (uint16_t)v;
        out += v;
        lfsr = (lfsr >> 1) | (((lfsr >> 15 ^ lfsr >> 1 ^ 1) & 1u) << 15);
    }
    sd->q = (uint16_t)lfsr;
    if (sd->stage == 64) sd->stage = 0;
    else {
        const int n = sd->stage++;
        uint16_t *const P = q->ssram + 128 + 4 * n, *const D = q->ssram + 8 * (n >> 2);
        const unsigned acc = (P[2] + P[0]) & 0xFFFF, msk = P[1] & lfsr;
        P[2] = (uint16_t)acc;
        if (!(n & 1)) D[n & 2 ? 3 : 0] = (uint16_t)(acc ^ msk);
        else {
            const unsigned r8 = acc >> 1;
            /* masque de bruit limite a la puissance de 2 voisine du niveau */
            unsigned r4 = r8 < 0xFF ? 3 : 511;
            for (int i = 0; i < 3 && r8 >= r4; i++) r4 = r4 * 4 + 3;
            r4 >>= 1;
            if (r8 >= r4) r4 = r4 * 2 + 1;
            D[n & 2 ? 5 : 2] = (uint16_t)((0x8000 | r8) ^ (r4 & (msk >> 1)));
        }
    }
    return out;
}
/* une trame de son dans la file (22050 Hz) */
static void snd_field(void)
{
    if (!sd) return;
    static uint32_t nacc;
    nacc += 22050u * 1000u;
    int n = (int)(nacc / 59940u); nacc -= (uint32_t)n * 59940u;
    while (n-- > 0 && sd->fn < SND_FIFO) {
        for (sd->acc += SND_HZ; sd->acc >= 22050; sd->acc -= 22050) sd->last = sd->run ? snd_sample() : 0;
        /* bruitages presque entierement sous 250 Hz, que le petit haut-parleur ne rend pas (et que le coupe-bas final
           retire) : on les fait entendre par leurs harmoniques (ecretage au-dela du ronflement de fond) */
        static int32_t lp;
        const int32_t s = sd->last, a = s < 0 ? -s : s;
        lp += ((s * 256 - lp) * 18) >> 8;
        int32_t e = a > 1200 ? (a - 1200) * 3 : 0;
        if (e > 9000) e = 9000 + (e - 9000) / 8;
        if (s < 0) e = -e;
        e += (s - (lp >> 8)) * 2;
        sd->fifo[sd->fn++] = (int16_t)(e > 14000 ? 14000 : e < -14000 ? -14000 : e);
    }
}
bool cqst_music(void);
void cqst_mix(int16_t *buf, int n)
{
    if (!sd) return;
    const int m = sd->fn < n ? sd->fn : n;
    for (int i = 0; i < n; i++) {
        int32_t o = buf[i] * 5 / 8 + (m ? sd->fifo[i < m ? i : m - 1] : 0);
        if (o > 26000) o = 26000 + (o - 26000) / 2; else if (o < -26000) o = -26000 + (o + 26000) / 2;
        buf[i] = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
    }
    sd->fn -= m;
    if (sd->fn > 1100) sd->fn = 1100;
    if (sd->fn > 0) memmove(sd->fifo, sd->fifo + m, (size_t)sd->fn * 2);
}
static uint16_t rd16(void *u, uint32_t a)
{
    (void)u; a &= 0x3FFFF;
    if (a < 0x20000) return (uint16_t)((rom[a] << 8) | rom[a + 1]);
    if (a < 0x28000) return vq->dram[(a - 0x20000) >> 1];
    if (a < 0x29000) return q->ssram[(a - 0x28000) >> 1];
    if (a >= 0x3F000) return (uint16_t)((q->wram[a & 0xFFF] << 8) | q->wram[(a & 0xFFF) + 1]);
    if (a >= 0x3E000) return (uint16_t)((q->nv[a & 0xFFF] << 8) | q->nv[(a & 0xFFF) + 1]);
    if (a >= 0x3C800 && a < 0x3CA00) return q->pal[(a - 0x3C800) >> 1];
    switch (a) {
    case 0x38000: return (uint16_t)~q->in0;
    case 0x38002: return (uint16_t)((q->tx << 8) | q->ty);
    case 0x38008: return 0;
    case 0x3800E: return 2;                 /* lecteur : octet pris (bit 0 a 0), etat OK (bit 1) */
    }
    return 0xFFFF;
}
static uint8_t rd8(void *u, uint32_t a) { uint16_t w = rd16(u, a & ~1u); return (a & 1) ? (uint8_t)w : (uint8_t)(w >> 8); }
static void wr16(void *u, uint32_t a, uint16_t v)
{
    (void)u; a &= 0x3FFFF;
    if (a >= 0x3F000) { q->wram[a & 0xFFF] = (uint8_t)(v >> 8); q->wram[(a & 0xFFF) + 1] = (uint8_t)v; return; }
    if (a >= 0x20000 && a < 0x28000) {
        const uint32_t i = (a - 0x20000) >> 1;
        vq->dram[i] = v;
        if (logging) {
            if (nlog == vlog_n) { catchup(true); nlog = ilog = 0; }
            vlog[nlog].t = vnow(); vlog[nlog].a = (uint16_t)i; vlog[nlog].v = v; nlog++;
        } else vq->dirty[i >> 5] |= 1u << (i & 31);
        return;
    }
    if (a >= 0x28000 && a < 0x29000) { q->ssram[(a - 0x28000) >> 1] = v; return; }
    if (a >= 0x3E000) { q->nv[a & 0xFFF] = (uint8_t)(v >> 8); q->nv[(a & 0xFFF) + 1] = (uint8_t)v; return; }
    if (a >= 0x3C800 && a < 0x3CA00) { q->pal[(a - 0x3C800) >> 1] = v; q->pal_dirty = 1; return; }
    if (a == 0x3800E) {                      /* lecteur : Fd dd dd = recherche, sinon deplacement BCD signe par image */
        const int n = v & 0xFF, bcd = (n >> 4) * 10 + (n & 15);
        if (q->srch_n) {
            q->srch = q->srch * 100 + bcd;
            if (--q->srch_n == 0) { q->frame = q->srch; ingame = q->srch != 10000; q->jumped = 1; q->delta = 0; }
        } else if ((n & 0xF0) == 0xF0) { q->srch = n & 15; q->srch_n = 2; }
        else q->delta = bcd >= 50 ? bcd - 100 : bcd;
        return;
    }
    if (a == 0x38008) {
        const uint16_t old = q->resetctl; q->resetctl = v;
        if (sd) sd->run = (v & 2) != 0;
        if (sd && (v & 2) && !(old & 2)) { sd->q = 0xAAAA; sd->stage = 0; }
        if (!(v & 1) && (old & 1) && logging) { logging = 0; vend = vnow(); catchup(false); }    /* fin de l'image 3D */
        if ((v & 1) && !(old & 1)) { cq_dbg[0]++; if (busy) cq_dbg[1]++; }
        if ((v & 1) && !(old & 1)) catchup(false);
        if ((v & 1) && !(old & 1) && !busy) {                                                     /* debut d'une image 3D */
            for (int w = 0; w < 512; w++) if (vq->dirty[w]) {
                for (uint32_t m = vq->dirty[w]; m; m &= m - 1) { const int i = w * 32 + __builtin_ctz(m); q->dram[i] = vq->dram[i]; }
                vq->dirty[w] = 0;
            }
            cq_rot_reset(&hot->rot); cq_line_reset(&hot->ln); cq_line_swap(&hot->ln);
            vpos = vnow(); nlog = ilog = 0; busy = logging = 1;
        }
    }
}
static void wr8(void *u, uint32_t a, uint8_t v)
{
    const uint32_t aa = a & 0x3FFFF;
    uint16_t w = (aa >= 0x38000 && aa < 0x3C000) ? 0 : rd16(u, a & ~1u);
    w = (a & 1) ? (uint16_t)((w & 0xFF00) | v) : (uint16_t)((w & 0xFF) | (v << 8));
    wr16(u, a & ~1u, w);
}

static bool ld(const char *dir, const char *f, uint8_t *dst, size_t n, char *err, int errlen)
{
    FILE *fp = rom_open_ci(dir, f);
    if (!fp) { snprintf(err, errlen, "missing ROM: %s/%s", dir, f); return false; }
    const size_t r = fread(dst, 1, n, fp);
    fclose(fp);
    if (r != n) { snprintf(err, errlen, "ROM too short: %s", f); return false; }
    return true;
}

bool cqst_start(const char *bios_dir, char *err, int errlen)
{
    char dir[200], f[48];
    snprintf(dir, sizeof(dir), "%s/cubeqst", bios_dir);
    {   /* donnees des processeurs video : de preference en DTCM (0x2000xxxx, sans attente) */
        void *tr[6]; int nt = 0;
        hot = NULL;
        while (nt < 6 && (tr[nt] = gw_malloc(sizeof(cqhot_t))) != NULL) {
            if ((uintptr_t)tr[nt] - 0x20000000u < 0x20000u) { hot = (cqhot_t *)tr[nt]; break; }
            nt++;
        }
        if (!hot && nt) hot = (cqhot_t *)tr[0];
        for (int i = 0; i < nt; i++) if (tr[i] != (void *)hot) gw_free(tr[i]);
    }
    rom = (uint8_t *)gw_malloc(0x20000);
    q = (cqst_t *)gw_malloc(sizeof(cqst_t));
    vq = NULL;
#if defined(__arm__)
    {   /* le code des autres processeurs (Z80, 6502, 6809...) occupe l'ITCM pour rien : sa place recoit le code et les
           donnees des processeurs video (3 fois plus rapide). Le core est recharge a chaque lancement de jeu. */
        extern uint8_t __RECLAIM_ITCM_START__[], __RECLAIM_ITCM_END__[], __CUBEQ_CODE_START__[], __CUBEQ_CODE_END__[];
        const size_t cs = (size_t)(__CUBEQ_CODE_END__ - __CUBEQ_CODE_START__ + 31) & ~(size_t)31;
        if (cs <= (size_t)(__RECLAIM_ITCM_END__ - __RECLAIM_ITCM_START__)) {
            memcpy(__RECLAIM_ITCM_START__, __CUBEQ_CODE_START__, cs);
            __asm volatile("dsb"); __asm volatile("isb");
            video_run = (void (*)(cq_rot *, cq_line *, uint32_t))((uintptr_t)cq_video_run - (uintptr_t)__CUBEQ_CODE_START__ + (uintptr_t)__RECLAIM_ITCM_START__);
            if (cs + sizeof(vq_t) <= (size_t)(__RECLAIM_ITCM_END__ - __RECLAIM_ITCM_START__)) vq = (vq_t *)(__RECLAIM_ITCM_START__ + cs);
        }
    }
#endif
    if (!vq) vq = (vq_t *)gw_malloc(sizeof(vq_t));
    uint64_t *uc = (uint64_t *)gw_malloc(512 * 8);
    uint8_t *t = (uint8_t *)gw_malloc(0x2000);
    if (!rom || !q || !vq || !hot || !uc || !t) { snprintf(err, errlen, "not enough memory (Cube Quest)"); return false; }
    memset(vq, 0, sizeof(*vq)); memset(q, 0, sizeof(*q)); memset(hot, 0, sizeof(*hot));
    for (int i = 0; i < 16; i++) {
        snprintf(f, sizeof(f), "eprom_bd_2764.%d%c", i / 2 + 1, i & 1 ? 'b' : 'a');
        if (!ld(dir, f, t, 0x2000, err, errlen)) return false;
        for (int k = 0; k < 0x2000; k++) rom[(i / 2) * 0x4000 + 2 * k + (i & 1)] = t[k];
    }
    /* microprogrammes : 4 bits par PROM, poids fort d'abord */
    static const char rf[12][4] = { "8h", "9h", "10f", "10h", "7h", "12k", "12j", "12d", "12e", "12c", "12h", "12f" };
    static const char lf[10][8] = { "u27.6b", "u28.3b", "u29.3c", "u30.3f", "u31.2j", "u5.3g", "u6.2g", "u7.3h", "u8.3j", "u9.3k" };
    memset(uc, 0, 512 * 8);
    for (int k = 0; k < 12; k++) {
        snprintf(f, sizeof(f), "rotate_video_board_82s131.%s", rf[k]);
        if (!ld(dir, f, t, 512, err, errlen)) return false;
        for (int i = 0; i < 512; i++) uc[i] |= (uint64_t)(t[i] & 15) << (60 - 4 * k);
    }
    for (int i = 0; i < 512; i++) { cq_rot_decode(&hot->ruc[i], uc[i]); cq_rot_loops(&hot->ruc[i], i); }
    memset(uc, 0, 512 * 8);
    for (int k = 0; k < 10; k++) {
        snprintf(f, sizeof(f), "line_drawer_82s129_%s", lf[k]);
        if (!ld(dir, f, t, 256, err, errlen)) return false;
        for (int i = 0; i < 256; i++) uc[i] |= (uint64_t)(t[i] & 15) << (60 - 4 * k);
    }
    for (int i = 0; i < 256; i++) cq_line_decode(&hot->luc[i], uc[i]);
    sd = (csnd_t *)gw_malloc(sizeof(csnd_t));        /* son : sans lui le jeu marche quand meme */
    if (sd) {
        memset(sd, 0, sizeof(*sd));
        for (int k = 0; k < 4; k++) {                /* 4 PROM de 2048 x 4 bits (poids faible d'abord : 16f, 18f, 17f, 19f) */
            static const char sf[4][4] = { "16f", "18f", "17f", "19f" };
            snprintf(f, sizeof(f), "mother_sounds_82s185.%s", sf[k]);
            if (!ld(dir, f, t, 2048, err, errlen)) { gw_free(sd); sd = NULL; break; }
            for (int i = 0; i < 512; i++) { sd->wave[i] |= (uint16_t)((t[i] & 15) << (4 * k)); sd->expo[i] |= (uint16_t)((t[0x400 + i] & 15) << (4 * k)); }
        }
    }
    gw_free(t); gw_free(uc);
    vlog = NULL;
    for (vlog_n = 4096; vlog_n > LOG_N && !(vlog = (wlog_t *)gw_malloc(vlog_n * sizeof(wlog_t))); vlog_n -= 512) ;
    if (!vlog) { vlog = vq->log0; vlog_n = LOG_N; }
    cq_dbg[7] = vlog_n;
    hot->rot.uc = hot->ruc; hot->rot.dram = q->dram; hot->rot.line_sram = hot->ln.sram;
    hot->ln.uc = hot->luc; hot->ln.linedata = &hot->rot.linedata;
    hot->ln.pool[0] = q->pool[0]; hot->ln.pool[1] = q->pool[1]; hot->ln.head = q->head; hot->ln.tail = q->tail; hot->ln.npool = q->npool; hot->ln.pool_max = CQ_POOL;
    cq_rot_reset(&hot->rot); cq_line_reset(&hot->ln);
    q->cpu.rd8 = rd8; q->cpu.rd16 = rd16; q->cpu.wr8 = wr8; q->cpu.wr16 = wr16; q->cpu.rom = rom; q->cpu.rom_size = 0x20000;
    m68k_reset(&q->cpu);
    q->pal_dirty = 1;
    return true;
}

void cqst_input(int ri, bool down)
{
    if (!q) return;
    uint16_t bit = 0;
    switch (ri) {
    case RI_UP:    q->dy = down ? -1 : (q->dy < 0 ? 0 : q->dy); return;
    case RI_DOWN:  q->dy = down ? 1 : (q->dy > 0 ? 0 : q->dy); return;
    case RI_LEFT:  q->dx = down ? -1 : (q->dx < 0 ? 0 : q->dx); return;
    case RI_RIGHT: q->dx = down ? 1 : (q->dx > 0 ? 0 : q->dx); return;
    case RI_COIN1: if (down && q->coin_q < 4) q->coin_q += 2; return;       /* 2 pieces = 1 credit */
    case RI_BUTTON1: bit = 0xC0; break;      /* tir (les deux gachettes) */
    case RI_BUTTON2: case RI_START1: bit = 0x20; break;                     /* bouton CUBE (depart) */
    default: return;
    }
    if (down) q->in0 |= bit; else q->in0 &= (uint16_t)~bit;
}

/* une trame (1/59,94 s). Le lecteur avance d'un deplacement par image (2 trames). */
void cqst_field(int32_t *frame, uint8_t *playing)
{
    const unsigned long c68 = 133467;        /* 8 MHz / 59,94 (le calcul debordait en 32 bits : machine a 46 % de sa vitesse) */
    m68k_set_irq(&q->cpu, q->fld ? 6 : 5); q->fld ^= 1;
    /* pieces : impulsion courte (le jeu crie au bourrage au-dela de 10 lectures) */
    if (q->coin_t) q->coin_t--;
    else if (q->coin_q) { q->coin_q--; q->coin_t = 20; }
    if (q->coin_t > 14) q->in0 |= 0x10; else q->in0 &= (uint16_t)~0x10;
    if (q->dx || q->dy) { if (q->hold < 30) q->hold++; } else q->hold = 0;
    const int sp = 6 + q->hold * 2 / 5;      /* pas de la boule par trame : 6 a 18 */
    q->tx = (uint8_t)(q->tx + q->dx * sp); q->ty = (uint8_t)(q->ty + q->dy * sp);
    if (!q->half) { if (q->jumped) q->jumped = 0; else q->frame += q->delta; if (q->frame < 0) q->frame = 0; }
    q->half ^= 1;
    q->cpu.cyc = 0; q->cst = 0;
    while (q->cpu.cyc < c68) {
        q->cst = q->cpu.cyc;
        m68k_step(&q->cpu);
        if (q->cpu.pc == 0xF11C && q->cpu.cyc < c68) {       /* bra sur place : attend la trame */
            q->cst = q->cpu.cyc; m68k_step(&q->cpu);          /* (prend l'interruption si elle est la) */
            if (q->cpu.pc == 0xF11C) { q->cpu.cyc = c68; }
        }
    }
    q->cst = q->cpu.cyc;
    catchup(false);
    vbase = vnow(); q->cst = 0;
    snd_field();
    if (q->delta != 1) nplay = 0; else if (nplay < 255) nplay++;
    *frame = q->frame; *playing = q->delta == 1;
}

/* debut du tour : heure limite du calcul 3D = 38 ms moins la lecture video (la plus longue des derniers tours) */
void cqst_tick(void)
{
    const uint32_t rd = read_cyc, lim = 340000u * 29u;   /* marge : le reste apres la lecture (cqst_slow) */
    deadline = cycles() + (rd < lim - 340000u * 6u ? lim - rd : 340000u * 6u);
}
/* image exacte demandee, sauf en lecture normale etablie */
bool cqst_fast(void) { return q && nplay < 20; }
int cqst_lane(void) { return q && (q->delta == 2 || q->delta == -2) ? q->delta : 0; }
/* apres la lecture de la video : le calcul 3D prend ce qui reste du tour commence a t0 (le dessin, 2 ms, vient apres) */
void cqst_slow(uint32_t cyc, uint32_t t0)
{
    if (cyc > read_cyc) read_cyc = cyc; else read_cyc -= (read_cyc - cyc) / 8;
    deadline = t0 + 340000u * 36u;
    catchup(false);
}
/* en partie : une recherche ailleurs qu'au debut du disque (10000 = demonstration) */
bool cqst_music(void) { return q && ingame && nplay < 20; }

/* superposition 320 x 256 ramenee a 240 lignes */
void cqst_draw(uint16_t *fb)
{
    if (!q) return;
    if (q->pal_dirty) {
        q->pal_dirty = 0;
        for (int i = 0; i < 256; i++) {      /* intensite 4 bits x RVB 3 bits ; bit 3 = video */
            const uint16_t p = q->pal[i]; const unsigned Y = p >> 12;
            const unsigned r = Y * ((p >> 8) & 7) * 255 / 105, g = Y * ((p >> 4) & 7) * 255 / 105, bl = Y * (p & 7) * 255 / 105;
            q->pal565[i] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (bl >> 3));
        }
    }
    const int bank = disp;                   /* derniere image terminee */
    const uint32_t *pool = q->pool[bank];
    uint8_t depth[320], col[320];
    /* 256 lignes -> 240 : toutes sont dessinees, une sur 16 par-dessus sa voisine (sinon les traits fins des lettres
       disparaissent) */
    for (int y = 0; y < 256; y++) {
        const int yo = y * 15 / 16;
        const int n = hot->ln.ptr[bank * 256 + y] & 0x7F;
        if (n < 2) continue;
        int lo = 320, hi = 0;
        uint32_t e = q->head[bank * 256 + y];
        for (int k = 0; k + 1 < n && e < CQ_POOL; k += 2) {
            const uint32_t s0 = pool[e]; e = s0 >> 18; if (e >= CQ_POOL) break;
            const uint32_t s1 = pool[e]; e = s1 >> 18;
            if (!((s0 ^ s1) & 0x20000)) continue;
            const uint32_t st = (s0 & 0x20000) ? s0 : s1, sp = (s0 & 0x20000) ? s1 : s0;
            int x1 = (int)((st >> 8) & 0x1FF), x0 = (int)((sp >> 8) & 0x1FF);
            if (x1 > 319) x1 = 319;
            if (x0 > x1) continue;
            const uint8_t c = (uint8_t)st, z = (uint8_t)sp;
            if (hi == 0) { memset(depth, 0xFF, sizeof(depth)); lo = x0; hi = x1 + 1; memset(col + x0, c, (size_t)(x1 - x0 + 1)); memset(depth + x0, z, (size_t)(x1 - x0 + 1)); continue; }
            if (x0 < lo) lo = x0;
            if (x1 >= hi) hi = x1 + 1;
            for (int x = x0; x <= x1; x++) if (depth[x] >= z) { depth[x] = z; col[x] = c; }
        }
        uint16_t *d = fb + yo * 320;
        for (int x = lo; x < hi; x++) {
            if (depth[x] == 0xFF) continue;
            const uint8_t c = col[x];
            if (!(q->pal[c] & 8)) d[x] = q->pal565[c];
        }
    }
}
