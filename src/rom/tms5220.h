#ifndef TMS5220_H
#define TMS5220_H
#include <stdint.h>
#include <stdbool.h>
/* Synthese vocale TMS5220 (mode "speak external" seulement), ecrite pour ce core. */
typedef struct {
    uint8_t fifo[16], rd, n, bit;       /* file d'octets (bit = bits deja lus du 1er) */
    bool ext, talk, stop;               /* mode parole ; trames en cours ; derniere trame */
    uint8_t ip, sub, inh;               /* periode d'interpolation 0-7, echantillon 0-24 */
    uint16_t lfsr, pc;                  /* bruit ; position dans la periode */
    int16_t cur[12], tgt[12];           /* energie, hauteur, K1-K10 */
    int16_t x[10];                      /* retards du filtre */
    bool oldv, olde;                    /* trame precedente : voisee, silence */
    uint32_t acc; int16_t s0, s1;       /* reechantillonnage */
} tms5220;
void tms5220_init(tms5220 *t);
bool tms5220_ready(const tms5220 *t);
void tms5220_write(tms5220 *t, uint8_t v);
void tms5220_mix(tms5220 *t, int16_t *buf, int n, int rate, int gain);   /* gain 256 = 1 (sortie +-8191) */
#endif
