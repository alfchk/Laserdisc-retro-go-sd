#pragma GCC optimize ("O2")
/* psg.c : AY-3-8910 et SN76496 (ecrits pour ce core) */
#include <string.h>
#include "psg.h"

static inline int16_t clip(int32_t v) { return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

static const uint16_t ay_vol[16] = { 0, 20, 28, 40, 57, 81, 115, 162, 230, 325, 459, 650, 919, 1300, 1838, 2600 };

void ay_init(ay_t *a, uint32_t clock) { memset(a, 0, sizeof(*a)); a->clock = clock; a->lfsr = 1; a->reg[7] = 0xFF; }

void ay_write(ay_t *a, uint8_t r, uint8_t v)
{
    r &= 15;
    a->reg[r] = v;
    if (r == 13) { a->estep = 0; a->eatt = (v & 4) ? 1 : 0; a->ehold = 0; a->ecnt = 0; }
}

void ay_mix(ay_t *a, int16_t *buf, int n, int rate, int gain)
{
    const uint32_t step = (uint32_t)(((uint64_t)a->clock << 8) / (uint32_t)rate);
    const uint8_t *r = a->reg;
    for (int i = 0; i < n; i++) {
        for (int c = 0; c < 3; c++) {
            uint32_t p = ((uint32_t)(r[c * 2 + 1] & 15) << 8) | r[c * 2];
            if (!p) p = 1;
            uint32_t half = (p * 8) << 8;
            a->tcnt[c] += step;
            while (a->tcnt[c] >= half) { a->tcnt[c] -= half; a->tout[c] ^= 1; }
        }
        {
            uint32_t p = r[6] & 31; if (!p) p = 1;
            uint32_t per = (p * 16) << 8;
            a->ncnt += step;
            while (a->ncnt >= per) {
                a->ncnt -= per;
                uint32_t bt = (a->lfsr ^ (a->lfsr >> 3)) & 1;
                a->lfsr = (a->lfsr >> 1) | (bt << 16);
                a->nout = a->lfsr & 1;
            }
        }
        {
            uint32_t p = ((uint32_t)r[12] << 8) | r[11]; if (!p) p = 1;
            uint32_t per = (p * 16) << 8;
            a->ecnt += step;
            while (a->ecnt >= per && !a->ehold) {
                a->ecnt -= per;
                if (++a->estep >= 16) {
                    uint8_t sh = r[13];
                    if (!(sh & 8)) { a->ehold = 1; a->eatt = 0; a->estep = 15; }
                    else if (sh & 1) { a->ehold = 1; a->eatt = ((sh >> 2) ^ (sh >> 1)) & 1; a->estep = 15; }
                    else { if (sh & 2) a->eatt ^= 1; a->estep = 0; }
                }
            }
            if (a->ehold) a->ecnt = 0;
        }
        uint8_t elev = a->eatt ? a->estep : (uint8_t)(15 - a->estep);
        int32_t acc = 0;
        for (int c = 0; c < 3; c++) {
            bool tone_on = !(r[7] & (1 << c)), noise_on = !(r[7] & (8 << c));
            bool o = (a->tout[c] || !tone_on) && (a->nout || !noise_on);
            uint8_t lv = (r[8 + c] & 16) ? elev : (r[8 + c] & 15);
            if (o) acc += ay_vol[lv];
        }
        int32_t y = acc - a->dc_x + ((a->dc_y * 252) >> 8);
        a->dc_x = acc; a->dc_y = y;
        buf[i] = clip(buf[i] + ((y * gain) >> 8));
    }
}

void sn_init(sn_t *s, uint32_t clock)
{
    memset(s, 0, sizeof(*s));
    s->clock = clock; s->lfsr = 0x4000;
    for (int c = 0; c < 4; c++) s->vol[c] = 15;
}

void sn_write(sn_t *s, uint8_t v)
{
    if (v & 0x80) {
        s->last = (uint8_t)((v >> 4) & 7);
        uint8_t ch = s->last >> 1;
        if (s->last & 1) s->vol[ch] = v & 15;
        else if (ch < 3) s->per[ch] = (uint16_t)((s->per[ch] & 0x3F0) | (v & 15));
        else { s->per[3] = v & 7; s->lfsr = 0x4000; }
    } else {
        uint8_t ch = s->last >> 1;
        if (s->last & 1) s->vol[ch] = v & 15;
        else if (ch < 3) s->per[ch] = (uint16_t)((s->per[ch] & 15) | ((v & 0x3F) << 4));
    }
}

void sn_mix(sn_t *s, int16_t *buf, int n, int rate, int gain)
{
    static const int16_t vt[16] = { 2800, 2224, 1767, 1403, 1115, 885, 703, 559, 444, 352, 280, 222, 177, 140, 111, 0 };
    const uint32_t step = (uint32_t)(((uint64_t)(s->clock / 16u) << 8) / (uint32_t)rate);
    for (int i = 0; i < n; i++) {
        int32_t acc = 0;
        for (int c = 0; c < 3; c++) {
            uint32_t per = s->per[c] ? s->per[c] : 1;
            s->cnt[c] += step;
            while (s->cnt[c] >= (per << 8)) { s->cnt[c] -= per << 8; s->out[c] ^= 1; }
            /* frequence au-dela de la moitie de l'echantillonnage : inaudible sur la puce, mais repliee ici
               en sifflement aigu -> silence */
            if (per > 1 && (per << 9) >= step) acc += s->out[c] ? vt[s->vol[c]] : -vt[s->vol[c]];
        }
        uint32_t np = (s->per[3] & 3) == 3 ? (s->per[2] ? s->per[2] : 1) : (16u << (s->per[3] & 3));
        s->cnt[3] += step;
        while (s->cnt[3] >= (np << 8)) {
            s->cnt[3] -= np << 8;
            uint16_t fb = (s->per[3] & 4) ? (uint16_t)((s->lfsr ^ (s->lfsr >> 1)) & 1) : (uint16_t)(s->lfsr & 1);
            s->lfsr = (uint16_t)((s->lfsr >> 1) | (fb << 14));
        }
        acc += (s->lfsr & 1) ? vt[s->vol[3]] : -vt[s->vol[3]];
        buf[i] = clip(buf[i] + ((acc * gain) >> 8));
    }
}

/* ------------------------------------------------------------------ */
/* POKEY                                                               */
/* ------------------------------------------------------------------ */
void pokey_init(pokey_t *p, uint32_t clock)
{
    memset(p, 0, sizeof(*p));
    p->clock = clock;
    p->p4 = p->p5 = p->p9 = p->p17 = 1;
}
void pokey_write(pokey_t *p, uint8_t r, uint8_t v)
{
    r &= 15;
    if (r < 8) { if (r & 1) p->audc[r >> 1] = v; else p->audf[r >> 1] = v; }
    else if (r == 8) p->audctl = v;
}
uint8_t pokey_read(pokey_t *p, uint8_t r)
{
    r &= 15;
    if (r == 10) { p->p17 = (p->p17 >> 1) | ((((p->p17 >> 0) ^ (p->p17 >> 5)) & 1u) << 16); return (uint8_t)p->p17; }   /* RANDOM */
    if (r == 8) return 0xFF;               /* ALLPOT */
    if (r == 15) return 0xFF;              /* SKSTAT */
    return 0;
}
static uint32_t pk_period(const pokey_t *p, int c)
{
    const uint32_t base = (p->audctl & 1) ? 114 : 28;
    const bool fast = (c == 0 && (p->audctl & 0x40)) || (c == 2 && (p->audctl & 0x20));
    if ((c == 1 && (p->audctl & 0x10)) || (c == 3 && (p->audctl & 0x08))) {        /* voies jointes 16 bits */
        uint32_t f = ((uint32_t)p->audf[c] << 8) | p->audf[c - 1];
        bool lf = (c == 1 && (p->audctl & 0x40)) || (c == 3 && (p->audctl & 0x20));
        return lf ? f + 7 : (f + 1) * base;
    }
    return fast ? p->audf[c] + 4u : (p->audf[c] + 1u) * base;
}
void pokey_mix(pokey_t *p, int16_t *buf, int n, int rate, int gain)
{
    if (!((p->audc[0] | p->audc[1] | p->audc[2] | p->audc[3]) & 15) && !p->dc_x && p->dc_y > -64 && p->dc_y < 64) return;   /* muette */
    const uint32_t step = (uint32_t)(((uint64_t)p->clock << 8) / (uint32_t)rate);
    uint32_t per[4];
    for (int c = 0; c < 4; c++) per[c] = pk_period(p, c) << 8;
    const bool j12 = (p->audctl & 0x10) != 0, j34 = (p->audctl & 0x08) != 0;
    for (int i = 0; i < n; i++) {
        int32_t acc = 0;
        for (int c = 0; c < 4; c++) {
            const uint8_t ac = p->audc[c], vol = ac & 15;
            if (!vol || (c == 0 && j12) || (c == 2 && j34)) continue;
            if (ac & 0x10) { acc += vol * 160; continue; }           /* volume seul */
            p->cnt[c] += step;
            uint32_t pc = per[c];
            if (pc < (40u << 8)) pc = 40u << 8;                       /* au-dela de l'audible : bourdonnement evite */
            while (p->cnt[c] >= pc) {
                p->cnt[c] -= pc;
                p->p4 = ((p->p4 << 1) | (((p->p4 >> 3) ^ (p->p4 >> 2)) & 1u)) & 15u;
                p->p5 = ((p->p5 << 1) | (((p->p5 >> 4) ^ (p->p5 >> 2)) & 1u)) & 31u;
                if (p->audctl & 0x80) p->p9 = ((p->p9 >> 1) | ((((p->p9) ^ (p->p9 >> 4)) & 1u) << 8)) & 511u;
                else p->p17 = (p->p17 >> 1) | ((((p->p17) ^ (p->p17 >> 5)) & 1u) << 16);
                if (!(ac & 0x80) && !(p->p5 & 1)) continue;          /* filtre polynome 5 bits */
                if (ac & 0x20) p->out[c] ^= 1;
                else if (ac & 0x40) p->out[c] = (uint8_t)(p->p4 & 1);
                else p->out[c] = (uint8_t)((p->audctl & 0x80) ? (p->p9 & 1) : (p->p17 & 1));
            }
            acc += p->out[c] ? vol * 160 : 0;
        }
        /* passe-haut (supprime la composante continue) */
        int32_t y = acc - p->dc_x + ((p->dc_y * 252) >> 8);
        p->dc_x = acc; p->dc_y = y;
        buf[i] = clip(buf[i] + ((y * gain) >> 8));
    }
}
