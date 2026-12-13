/* m6809.h : Motorola 6809 ecrit pour ce core (Badlands, Firefox) */
#ifndef M6809_H
#define M6809_H
#include <stdint.h>

typedef struct m6809 {
    uint16_t pc, x, y, u, s;
    uint8_t  a, b, dp, cc;
    uint8_t  nmi_pending, nmi_armed;   /* NMI accepte seulement apres le 1er chargement de S */
    uint8_t  irq_line, firq_line;      /* lignes tenues par le materiel (niveau) */
    uint8_t  wait;                     /* 1 = CWAI (etat deja empile), 2 = SYNC */
    unsigned long cyc;
    uint8_t (*read)(void *u, uint16_t a);
    void    (*write)(void *u, uint16_t a, uint8_t v);
    void    *userdata;
    uint8_t *mem;                      /* acces directs (0 = aucun) : lecture a < rd_lo ou a >= rd_hi, ecriture a < wr_lo */
    uint16_t rd_lo, rd_hi, wr_lo;
} m6809;

enum { M09_E = 0x80, M09_F = 0x40, M09_H = 0x20, M09_I = 0x10, M09_N = 0x08, M09_Z = 0x04, M09_V = 0x02, M09_C = 0x01 };

void m6809_reset(m6809 *c);
void m6809_step(m6809 *c);           /* une instruction (ou une interruption) */
void m6809_nmi(m6809 *c);            /* front NMI */
void m6809_set_irq(m6809 *c, int on);
void m6809_set_firq(m6809 *c, int on);
#endif
