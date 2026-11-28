/* m6502.h : 6502 NMOS (opcodes officiels, mode decimal) ecrit pour ce core */
#ifndef M6502_H
#define M6502_H
#include <stdint.h>

typedef struct m6502 {
    uint16_t pc;
    uint8_t  a, x, y, sp, p;
    uint8_t  nmi_pending, irq_line, irq_hold;
    unsigned long cyc;
    uint8_t (*read)(void *u, uint16_t a);
    void    (*write)(void *u, uint16_t a, uint8_t v);
    void    *userdata;
} m6502;

void m6502_reset(m6502 *c);
void m6502_step(m6502 *c);           /* une instruction (ou une interruption) */
void m6502_nmi(m6502 *c);            /* front NMI */
void m6502_set_irq(m6502 *c, int on);
void m6502_irq_hold(m6502 *c);       /* IRQ tenue jusqu'a sa prise en compte */
#endif
