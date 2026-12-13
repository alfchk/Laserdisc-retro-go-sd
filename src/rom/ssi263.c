/*
 * ssi263.c : voix du SSI-263 (Silicon Systems) pour Thayer's Quest.
 * Ecrit pour ce core (aucun code de MAME / Hypseus / AppleWin repris). Le jeu envoie des phonemes
 * (registre 0 : code 6 bits + duree 2 bits), l'intonation (registre 1), le debit (registre 2)
 * et l'amplitude (registre 3, quartet bas). Synthese a formants facon Klatt :
 *  - source voisee = onde glottique (impulsion de Rosenberg) derivee (rayonnement aux levres),
 *  - conduit vocal = 5 resonateurs en cascade (F1-F3 du phoneme, F4/F5 fixes),
 *  - friction = bruit dans 2 resonateurs en parallele (lieu d'articulation), souffle dans la cascade,
 *  - occlusives = tenue (silence ou barre de voisement), explosion, aspiration.
 * Formants des phonemes d'apres les tables classiques de l'anglais americain (voix d'homme).
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "ssi263.h"

enum { CV, CN, CL, CF, CP, CH };      /* voyelle, nasale, liquide/glissante, fricative, occlusive, souffle */
typedef struct {
    uint16_t f1, f2, f3;   /* formants (Hz) */
    uint8_t  av;           /* voisement (0-100) */
    uint8_t  af;           /* friction (0-100) */
    uint8_t  ah;           /* souffle / aspiration (0-100) */
    uint8_t  fr1, fr2;     /* friction : centres des 2 resonateurs paralleles (x100 Hz) */
    uint8_t  cls;
} ph_t;

static const ph_t ph_tab[64] = {
    {   0,    0,    0,   0,  0,  0,  0,  0, CV },  /* 00 PA   pause */
    { 280, 2250, 2900, 100,  0,  0,  0,  0, CV },  /* 01 E    meet */
    { 400, 2000, 2550, 100,  0,  0,  0,  0, CV },  /* 02 E1   bent */
    { 260, 2100, 3000,  80,  0,  0,  0,  0, CL },  /* 03 Y    yes */
    { 300, 2200, 2950,  90,  0,  0,  0,  0, CV },  /* 04 YI   year */
    { 320, 2250, 2900, 100,  0,  0,  0,  0, CV },  /* 05 AY   please */
    { 420, 1950, 2600, 100,  0,  0,  0,  0, CV },  /* 06 IE   any */
    { 400, 1950, 2550, 100,  0,  0,  0,  0, CV },  /* 07 I    six */
    { 480, 2050, 2650, 100,  0,  0,  0,  0, CV },  /* 08 A    made */
    { 580, 1800, 2500, 100,  0,  0,  0,  0, CV },  /* 09 AI   care */
    { 550, 1800, 2500, 100,  0,  0,  0,  0, CV },  /* 0A EH   nest */
    { 580, 1700, 2450, 100,  0,  0,  0,  0, CV },  /* 0B EH1  belt */
    { 680, 1700, 2400, 100,  0,  0,  0,  0, CV },  /* 0C AE   dad */
    { 700, 1600, 2400, 100,  0,  0,  0,  0, CV },  /* 0D AE1  after */
    { 720, 1100, 2450, 100,  0,  0,  0,  0, CV },  /* 0E AH   got */
    { 740, 1150, 2500, 100,  0,  0,  0,  0, CV },  /* 0F AH1  father */
    { 580,  880, 2400, 100,  0,  0,  0,  0, CV },  /* 10 AW   office */
    { 500,  850, 2400, 100,  0,  0,  0,  0, CV },  /* 11 O    store */
    { 450,  800, 2350, 100,  0,  0,  0,  0, CV },  /* 12 OU   boat */
    { 450, 1050, 2250, 100,  0,  0,  0,  0, CV },  /* 13 OO   look */
    { 300, 1400, 2300, 100,  0,  0,  0,  0, CV },  /* 14 IU   you */
    { 400, 1100, 2300, 100,  0,  0,  0,  0, CV },  /* 15 IU1  could */
    { 310,  900, 2250, 100,  0,  0,  0,  0, CV },  /* 16 U    tune */
    { 330,  950, 2250, 100,  0,  0,  0,  0, CV },  /* 17 U1   cartoon */
    { 620, 1200, 2500, 100,  0,  0,  0,  0, CV },  /* 18 UH   wonder */
    { 640, 1190, 2400, 100,  0,  0,  0,  0, CV },  /* 19 UH1  love */
    { 650, 1100, 2450, 100,  0,  0,  0,  0, CV },  /* 1A UH2  what */
    { 600, 1250, 2550, 100,  0,  0,  0,  0, CV },  /* 1B UH3  nut */
    { 480, 1350, 1650, 100,  0,  0,  0,  0, CV },  /* 1C ER   bird */
    { 350, 1100, 1450,  85,  0,  0,  0,  0, CL },  /* 1D R    roof */
    { 380, 1150, 1500,  85,  0,  0,  0,  0, CL },  /* 1E R1   rug */
    { 450, 1300, 1600,  90,  0,  0,  0,  0, CL },  /* 1F R2   mutter */
    { 360, 1050, 2800,  80,  0,  0,  0,  0, CL },  /* 20 L    lift */
    { 380, 1100, 2750,  80,  0,  0,  0,  0, CL },  /* 21 L1   play */
    { 450,  900, 2600,  85,  0,  0,  0,  0, CL },  /* 22 LF   fall */
    { 300,  650, 2200,  80,  0,  0,  0,  0, CL },  /* 23 W    water */
    { 200,  900, 2150,  60, 25,  0,  6, 20, CP },  /* 24 B    bag */
    { 220, 1700, 2600,  60, 40,  0, 35, 45, CP },  /* 25 D    paid */
    { 250, 1900, 2700,  60, 40,  0, 20, 30, CP },  /* 26 KV   tag */
    { 400,  900, 2150,   0, 30, 50,  6, 20, CP },  /* 27 P    pen */
    { 400, 1700, 2600,   0, 55, 50, 35, 45, CP },  /* 28 T    tart */
    { 400, 1900, 2700,   0, 50, 50, 20, 30, CP },  /* 29 K    kit */
    { 500, 1500, 2500,  40,  0, 55,  0,  0, CH },  /* 2A HV */
    { 500, 1500, 2500,  30,  0, 50,  0,  0, CH },  /* 2B HVC */
    { 500, 1500, 2500,   0,  0, 65,  0,  0, CH },  /* 2C HF   heart */
    { 500, 1500, 2500,   0,  0, 55,  0,  0, CH },  /* 2D HFC */
    { 350, 1500, 2500,  30,  0, 40,  0,  0, CH },  /* 2E HN */
    { 300, 1700, 2600,  55, 60,  0, 45, 60, CF },  /* 2F Z    zero */
    { 300, 1700, 2600,   0, 90,  0, 50, 65, CF },  /* 30 S    same */
    { 300, 1800, 2500,  55, 55,  0, 25, 40, CF },  /* 31 J    measure */
    { 300, 1800, 2500,   0, 85,  0, 25, 40, CF },  /* 32 SCH  ship */
    { 300, 1100, 2300,  60, 25,  0, 40, 80, CF },  /* 33 V    very */
    { 300, 1100, 2300,   0, 35,  0, 40, 80, CF },  /* 34 F    four */
    { 300, 1500, 2500,  60, 25,  0, 40, 70, CF },  /* 35 THV  there */
    { 300, 1500, 2500,   0, 35,  0, 40, 70, CF },  /* 36 TH   with */
    { 280,  950, 2200,  70,  0,  0,  0,  0, CN },  /* 37 M    more */
    { 280, 1650, 2550,  70,  0,  0,  0,  0, CN },  /* 38 N    nine */
    { 280, 2000, 2650,  70,  0,  0,  0,  0, CN },  /* 39 NG   rang */
    { 600, 1600, 2400, 100,  0,  0,  0,  0, CV },  /* 3A :A */
    { 450, 1500, 2300, 100,  0,  0,  0,  0, CV },  /* 3B :OH */
    { 300, 1650, 2200, 100,  0,  0,  0,  0, CV },  /* 3C :U */
    { 400, 1400, 2300, 100,  0,  0,  0,  0, CV },  /* 3D :UH */
    { 480, 1500, 2500, 100,  0,  0,  0,  0, CV },  /* 3E E2 */
    { 380,  900, 2450,  85,  0,  0,  0,  0, CL },  /* 3F LB */
};

/* --- file des phonemes (le processeur du jeu les envoie au rythme reel) --- */
typedef struct { uint8_t ph, amp, infl; uint32_t us; } ev_t;
#define NEV 64
static ev_t ev[NEV];
static uint8_t ev_r, ev_w;

typedef struct { float b, c, a, z1, z2; } rs_t;    /* resonateur : y = a x + b y1 + c y2 */

static struct {
    int rate;
    float f[3], bw[3], av, af, ah, fr1, fr2, f0, amp;   /* valeurs courantes (lissees) */
    const ph_t *cur; uint32_t left, len;
    uint8_t cur_amp, cur_infl;
    float ph, flow1;                    /* phase glottique, debit precedent */
    rs_t r[5], fz1, fz2;                /* cascade F1-F5, friction (2 en parallele) */
    float lpn;                          /* bruit legerement filtre */
    uint32_t rng;
    int upd;
} S;

static float s_exp(float x)            /* exp(x), x <= 0 petit : (1 + x/256)^256 */
{
    float y = 1.0f + x / 256.0f;
    if (y < 0) y = 0;
    for (int i = 0; i < 8; i++) y *= y;
    return y;
}
static float s_cos(float x)            /* cos(x), x dans [0, pi] (pas de libm dans le core) */
{
    const float PI = 3.14159265f;
    bool neg = false;
    if (x > PI / 2) { x = PI - x; neg = true; }
    float x2 = x * x;
    float c = 1 - x2 / 2 * (1 - x2 / 12 * (1 - x2 / 30 * (1 - x2 / 56)));
    return neg ? -c : c;
}
static void rs_set(rs_t *r, float f, float bw, bool unity)
{
    const float PI = 3.14159265f;
    float T = 1.0f / S.rate, w = 2 * PI * f * T;
    if (w > PI * 0.92f) w = PI * 0.92f;
    float e = s_exp(-PI * bw * T);
    r->b = 2 * e * s_cos(w);
    r->c = -e * e;
    r->a = unity ? 1 - r->b - r->c : (1 - e) * 0.5f;   /* cascade : gain 1 en continu ; parallele : gain au pic ~1 */
}
static inline float rs_run(rs_t *r, float x)
{
    float y = r->a * x + r->b * r->z1 + r->c * r->z2;
    r->z2 = r->z1; r->z1 = y;
    return y;
}

void ssi_reset(void)
{
    memset(&S, 0, sizeof(S));
    ev_r = ev_w = 0;
    S.rng = 0x12345u;
    S.f[0] = 500; S.f[1] = 1500; S.f[2] = 2500; S.bw[0] = 80; S.bw[1] = 100; S.bw[2] = 150;
    S.fr1 = 2500; S.fr2 = 5000; S.f0 = 110;
}

void ssi_phoneme(uint8_t code, uint32_t us, uint8_t infl, uint8_t amp)
{
    uint8_t n = (uint8_t)((ev_w + 1) % NEV);
    if (n == ev_r) {
        if ((code & 0x3F) == 0) return;
        ev_r = (uint8_t)((ev_r + 1) % NEV);
    }
    ev[ev_w].ph = code & 0x3F; ev[ev_w].us = us; ev[ev_w].infl = infl; ev[ev_w].amp = amp & 15;
    ev_w = n;
}

bool ssi_busy(void) { return ev_r != ev_w || (S.cur && S.left); }

void ssi_mix(int16_t *buf, int n, int rate)
{
    static const ph_t pa = { 0 };
    if (rate != S.rate) { S.rate = rate; S.upd = 0; rs_set(&S.r[3], 3400, 250, true); rs_set(&S.r[4], 4300, 300, true); }
    if (!S.cur && ev_r == ev_w) return;                     /* rien a dire : aucun calcul */
    const float kf = 1.0f / (rate * 0.010f);                /* transitions des formants ~10 ms */
    const float ka = 1.0f / (rate * 0.003f);                /* amplitudes ~3 ms */
    for (int i = 0; i < n; i++) {
        if (!S.left) {                                      /* phoneme suivant */
            if (ev_r != ev_w) {
                ev_t *e = &ev[ev_r]; ev_r = (uint8_t)((ev_r + 1) % NEV);
                S.cur = &ph_tab[e->ph]; S.cur_amp = e->amp; S.cur_infl = e->infl;
                S.len = S.left = (uint32_t)((uint64_t)e->us * (uint32_t)rate / 1000000u) + 1;
            } else if (S.amp < 0.01f) { S.cur = NULL; break; }
            else { S.cur = &pa; S.len = S.left = (uint32_t)rate / 50; }
        }
        const ph_t *p = S.cur;
        float av = p->av * 0.01f, af = p->af * 0.01f, ah = p->ah * 0.01f;
        if (p->cls == CP) {                                 /* occlusive : tenue, explosion, aspiration */
            uint32_t done = S.len - S.left, hold = S.len / 2, burst = (uint32_t)rate / 120;
            if (done < hold) { av *= 0.25f; af = 0; ah = 0; }
            else if (done < hold + burst) { af = af * 1.6f; ah *= 0.5f; }
            else { af *= 0.2f; if (av > 0) { av = 1.0f; ah = 0; } }
        }
        float amp = p->f1 ? S.cur_amp * (1.0f / 15) : 0;
        if (p->f1) {
            S.f[0] += (p->f1 - S.f[0]) * kf; S.f[1] += (p->f2 - S.f[1]) * kf; S.f[2] += (p->f3 - S.f[2]) * kf;
            float b1 = p->cls == CN ? 100 : 70, b2 = p->cls == CN ? 300 : 100, b3 = p->cls == CN ? 400 : 160;
            S.bw[0] += (b1 - S.bw[0]) * kf; S.bw[1] += (b2 - S.bw[1]) * kf; S.bw[2] += (b3 - S.bw[2]) * kf;
        }
        if (p->fr1) { S.fr1 += (p->fr1 * 100.0f - S.fr1) * ka; S.fr2 += (p->fr2 * 100.0f - S.fr2) * ka; }
        S.av += (av - S.av) * ka; S.af += (af - S.af) * ka; S.ah += (ah - S.ah) * ka;
        S.amp += (amp - S.amp) * ka;
        S.f0 += ((70.0f + S.cur_infl * 0.6f) - S.f0) * kf;
        if (--S.upd <= 0) {                                 /* coefficients toutes les 16 echantillons */
            S.upd = 16;
            for (int k = 0; k < 3; k++) rs_set(&S.r[k], S.f[k], S.bw[k], true);
            rs_set(&S.fz1, S.fr1, S.fr1 * 0.25f + 200, false);
            rs_set(&S.fz2, S.fr2, S.fr2 * 0.25f + 300, false);
        }
        /* source voisee : impulsion de Rosenberg (ouverture 40 %, fermeture 16 %), derivee = rayonnement */
        S.ph += S.f0 / rate;
        if (S.ph >= 1) S.ph -= 1;
        float flow;
        if (S.ph < 0.40f) { float x = S.ph / 0.40f; flow = x * x * (3 - 2 * x); }
        else if (S.ph < 0.56f) { float x = (S.ph - 0.40f) / 0.16f; flow = 1 - x * x; }
        else flow = 0;
        float dv = (flow - S.flow1) * (rate / 1000.0f) * 0.05f; S.flow1 = flow;
        S.rng = S.rng * 1664525u + 1013904223u;
        float nz = (float)(int32_t)S.rng * (1.0f / 2147483648.0f);
        S.lpn += (nz - S.lpn) * 0.6f;
        float asp = S.lpn * S.ah * 0.5f;
        float y = dv * S.av + asp;
        for (int k = 0; k < 5; k++) y = rs_run(&S.r[k], y);
        float fr = (rs_run(&S.fz1, nz) * 0.6f + rs_run(&S.fz2, nz)) * S.af * 0.1f;   /* friction faible : mesure (reconnaissance vocale) meilleure */
        float o = (y * 0.9f + fr) * S.amp * 60000.0f;
        int32_t v = buf[i] + (int32_t)o;
        buf[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        S.left--;
    }
}
