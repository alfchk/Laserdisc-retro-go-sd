/* psg.h : AY-3-8910 et SN76496 generiques (plusieurs puces possibles) */
#ifndef PSG_H
#define PSG_H
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint32_t clock;
    uint8_t  reg[16], latch;
    uint32_t tcnt[3], ncnt, ecnt, lfsr;
    uint8_t  tout[3], nout, estep, eatt, ehold;
    int32_t  dc_x, dc_y;
} ay_t;
void ay_init(ay_t *a, uint32_t clock);
void ay_write(ay_t *a, uint8_t r, uint8_t v);
void ay_mix(ay_t *a, int16_t *buf, int n, int rate, int gain);   /* gain /256 */

typedef struct {
    uint32_t clock;
    uint16_t per[4];
    uint8_t  vol[4], last, out[4];
    uint32_t cnt[4];
    uint16_t lfsr;
} sn_t;
void sn_init(sn_t *s, uint32_t clock);
void sn_write(sn_t *s, uint8_t v);
void sn_mix(sn_t *s, int16_t *buf, int n, int rate, int gain);

/* POKEY (Atari) : 4 voies, diviseurs 8/16 bits, bruits polynomiaux */
typedef struct {
    uint32_t clock;
    uint8_t  audf[4], audc[4], audctl;
    uint32_t cnt[4];                    /* horloges restantes (<< 8) */
    uint8_t  out[4];
    uint32_t p4, p5, p9, p17;           /* registres a decalage */
    int32_t  dc_x, dc_y;
} pokey_t;
void pokey_init(pokey_t *p, uint32_t clock);
void pokey_write(pokey_t *p, uint8_t r, uint8_t v);
uint8_t pokey_read(pokey_t *p, uint8_t r);
void pokey_mix(pokey_t *p, int16_t *buf, int n, int rate, int gain);
#endif
