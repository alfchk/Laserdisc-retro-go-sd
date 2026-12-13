/* TMS5220 : voix LPC a 10 coefficients (d'apres la documentation Texas Instruments), ecrit pour ce core.
 * Trame de 25 ms : energie 4 bits, repetition 1, hauteur 6, K1-K2 5, K3-K7 4, K8-K10 3 (bits de poids faible d'abord). */
#include "tms5220.h"
#include <string.h>

#define TMS_RATE 8136u      /* horloge 14,318 MHz / 22 / 80 */

static const uint8_t t_e[16] = { 0, 1, 2, 3, 4, 6, 8, 11, 16, 23, 33, 47, 63, 85, 114, 0 };
static const uint8_t t_p[64] = {
    0, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 44, 46, 48,
    50, 52, 53, 56, 58, 60, 62, 65, 68, 70, 72, 76, 78, 80, 84, 86, 91, 94, 98, 101, 105, 109, 114, 118, 122, 127, 132, 137, 142, 148, 153, 159 };
static const int16_t t_k[] = {
    -501, -498, -497, -495, -493, -491, -488, -482, -478, -474, -469, -464, -459, -452, -445, -437,
    -412, -380, -339, -288, -227, -158, -81, -1, 80, 157, 226, 287, 337, 379, 411, 436,
    -328, -303, -274, -244, -211, -175, -138, -99, -59, -18, 24, 64, 105, 143, 180, 215,
    248, 278, 306, 331, 354, 374, 392, 408, 422, 435, 445, 455, 463, 470, 476, 506,
    -441, -387, -333, -279, -225, -171, -117, -63, -9, 45, 98, 152, 206, 260, 314, 368,
    -328, -273, -217, -161, -106, -50, 5, 61, 116, 172, 228, 283, 339, 394, 450, 506,
    -328, -282, -235, -189, -142, -96, -50, -3, 43, 90, 136, 182, 229, 275, 322, 368,
    -256, -212, -168, -123, -79, -35, 10, 54, 98, 143, 187, 232, 276, 320, 365, 409,
    -308, -260, -212, -164, -117, -69, -21, 27, 75, 122, 170, 218, 266, 314, 361, 409,
    -256, -161, -66, 29, 124, 219, 314, 409,
    -256, -176, -96, -15, 65, 146, 226, 307,
    -205, -132, -59, 14, 87, 160, 234, 307 };
static const uint8_t k_bits[10] = { 5, 5, 4, 4, 4, 4, 4, 3, 3, 3 };
static const uint8_t t_chirp[21] = { 0x00, 0x03, 0x0F, 0x28, 0x4C, 0x6C, 0x71, 0x50, 0x25, 0x26, 0x4C, 0x44, 0x1A, 0x32, 0x3B, 0x13, 0x37, 0x1A, 0x25, 0x1F, 0x1D };
static const uint8_t t_shift[8] = { 0, 3, 3, 3, 2, 2, 1, 1 };

void tms5220_init(tms5220 *t) { memset(t, 0, sizeof(*t)); t->lfsr = 0x1FFF; }
bool tms5220_ready(const tms5220 *t) { return t->n < 16; }

void tms5220_write(tms5220 *t, uint8_t v)
{
    if (t->ext) {
        if (t->n < 16) { t->fifo[(t->rd + t->n) & 15] = v; t->n++; }
        if (!t->talk && t->n > 8) {                   /* la parole commence des que la file est a moitie pleine */
            t->talk = true; t->stop = false; t->ip = t->sub = 0; t->pc = 0; t->olde = true; t->oldv = false;
            memset(t->cur, 0, sizeof(t->cur)); memset(t->tgt, 0, sizeof(t->tgt)); memset(t->x, 0, sizeof(t->x));
        }
        return;
    }
    switch (v & 0x70) {
    case 0x60: t->ext = true; t->rd = t->n = t->bit = 0; break;
    case 0x70: t->ext = t->talk = false; t->rd = t->n = t->bit = 0; break;
    default: break;
    }
}

static unsigned bits(tms5220 *t, int n)
{
    unsigned v = 0;
    while (n--) {
        unsigned b = 0;
        if (t->n) {
            b = (t->fifo[t->rd] >> t->bit) & 1;
            if (++t->bit == 8) { t->bit = 0; t->rd = (t->rd + 1) & 15; t->n--; }
        } else t->stop = true;                        /* file vide : la parole s'arrete */
        v = v << 1 | b;
    }
    return v;
}
static void frame(tms5220 *t)
{
    const unsigned e = bits(t, 4);
    t->inh = 0;
    if (e == 15 || t->stop) { t->stop = true; t->tgt[0] = 0; return; }
    t->tgt[0] = t_e[e];
    bool voiced = false;
    if (e) {
        const unsigned rep = bits(t, 1), p = bits(t, 6);
        t->tgt[1] = t_p[p];
        voiced = p != 0;
        if (!rep) {
            const int16_t *k = t_k;
            for (int i = 0; i < 10; i++) {
                t->tgt[2 + i] = i < 4 || voiced ? k[bits(t, k_bits[i])] : 0;
                k += 1 << k_bits[i];
            }
        }
        /* pas d'interpolation entre voise et non voise, ni en sortant d'un silence */
        t->inh = voiced != t->oldv || t->olde;
        t->oldv = voiced;
    }
    if (t->stop) t->tgt[0] = 0;
    t->olde = e == 0;
}
static int sample(tms5220 *t)
{
    if (!t->talk) return 0;
    if (t->sub == 0) {
        if (t->ip == 0) {
            if (t->stop) { t->talk = t->ext = false; t->n = t->rd = t->bit = 0; return 0; }
            memcpy(t->cur, t->tgt, sizeof(t->cur));
            frame(t);
            if (t->inh) memcpy(t->cur, t->tgt, sizeof(t->cur));
        } else if (!t->inh)
            for (int i = 0; i < 12; i++) t->cur[i] = (int16_t)(t->cur[i] + ((t->tgt[i] - t->cur[i]) >> t_shift[t->ip]));
    }
    if (++t->sub == 25) { t->sub = 0; t->ip = (t->ip + 1) & 7; }
    int ex;
    for (int i = 0; i < 20; i++) t->lfsr = (uint16_t)(t->lfsr << 1 | (((t->lfsr >> 12) ^ (t->lfsr >> 3) ^ (t->lfsr >> 2) ^ t->lfsr) & 1));
    if (t->oldv) ex = t->pc < sizeof(t_chirp) ? t_chirp[t->pc] : 0;
    else ex = t->lfsr & 1 ? -64 : 64;
    if (++t->pc >= t->cur[1] || t->pc > 511) t->pc = 0;
    int u = (ex * t->cur[0] * 8) >> 5;
    for (int i = 9; i >= 0; i--) {
        const int k = t->cur[2 + i];
        u -= (k * t->x[i]) >> 9;
        if (u > 16383) u = 16383; else if (u < -16384) u = -16384;
        if (i < 9) t->x[i + 1] = (int16_t)(t->x[i] + ((k * u) >> 9));
    }
    t->x[0] = (int16_t)u;
    return u > 8191 ? 8191 : u < -8192 ? -8192 : u;
}
void tms5220_mix(tms5220 *t, int16_t *buf, int n, int rate, int gain)
{
    if (!t->talk && !t->s0 && !t->s1) return;
    const uint32_t st = TMS_RATE * 65536u / (uint32_t)rate;
    for (int i = 0; i < n; i++) {
        t->acc += st;
        if (t->acc >= 65536u) { t->acc -= 65536u; t->s0 = t->s1; t->s1 = (int16_t)sample(t); }
        const int s = t->s0 + (((t->s1 - t->s0) * (int)(t->acc >> 1)) >> 15);
        const int o = buf[i] + ((s * gain) >> 8);
        buf[i] = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
    }
}
