/* m68k.h : Motorola 68000 ecrit pour ce core (Cube Quest) */
#ifndef M68K_H
#define M68K_H
#include <stdint.h>

typedef struct m68k {
    uint32_t d[8], a[8];        /* a[7] = pile active */
    uint32_t osp;               /* l'autre pile (USP en superviseur, SSP en utilisateur) */
    uint32_t pc;
    uint8_t  sys;               /* octet haut de SR : T(0x80) S(0x20) I2-I0 */
    uint8_t  x, n, z, v, c;     /* indicateurs (0/1) */
    uint8_t  stopped;
    uint8_t  irq;               /* niveau d'interruption demande (0 = aucun) */
    uint32_t ir_pc;             /* adresse de l'instruction en cours */
    unsigned long cyc;
    uint8_t  (*rd8)(void *u, uint32_t a);
    uint16_t (*rd16)(void *u, uint32_t a);
    void     (*wr8)(void *u, uint32_t a, uint8_t v);
    void     (*wr16)(void *u, uint32_t a, uint16_t v);
    void     *user;
    const uint8_t *rom; uint32_t rom_size;     /* lecture directe du programme (0 = aucune) */
} m68k;

void     m68k_reset(m68k *c);
void     m68k_step(m68k *c);          /* une instruction (ou la prise d'une interruption) */
void     m68k_set_irq(m68k *c, int level);
uint16_t m68k_get_sr(const m68k *c);
#endif
