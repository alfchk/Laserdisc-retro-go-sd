/*
 * i86 : interpreteur Intel 8086/8088 (mode reel) pour le core laserdisc.
 * Ecrit pour ce projet (licence du core). Jeux vises : Dragon's Lair II,
 * Space Ace '91 (8088 + Sony LDP-1450), M.A.C.H. 3 / Us vs Them (8088).
 *
 * Duree : comptee comme sur un 8088 (bus 8 bits) : 4 cycles par octet lu ou
 * ecrit (code compris), + le temps de calcul des multiplications/divisions.
 */
#ifndef I86_H
#define I86_H
#include <stdint.h>
#include <stdbool.h>

enum { I86_AX, I86_CX, I86_DX, I86_BX, I86_SP, I86_BP, I86_SI, I86_DI };
enum { I86_ES, I86_CS, I86_SS, I86_DS };
enum {
    I86_CF = 0x0001, I86_PF = 0x0004, I86_AF = 0x0010, I86_ZF = 0x0040, I86_SF = 0x0080,
    I86_TF = 0x0100, I86_IF = 0x0200, I86_DF = 0x0400, I86_OF = 0x0800
};

typedef struct i86 {
    uint16_t r[8];          /* AX CX DX BX SP BP SI DI */
    uint16_t s[4];          /* ES CS SS DS */
    uint16_t ip, flags;
    uint32_t cyc;           /* cycles ecoules (remis a zero par l'appelant) */

    void    *user;
    uint8_t (*rd)(void *u, uint32_t addr);              /* adresse 20 bits */
    void    (*wr)(void *u, uint32_t addr, uint8_t v);
    uint8_t (*in)(void *u, uint16_t port);
    void    (*out)(void *u, uint16_t port, uint8_t v);
    uint8_t (*irq_ack)(void *u);                         /* numero de vecteur de l'IRQ */

    uint8_t  irq_line;      /* ligne INTR (masquable par IF) */
    uint8_t  nmi_pending;
    uint8_t  halted;
    /* decodage */
    int8_t   seg_ovr;       /* -1 = aucun */
    uint8_t  inhibit;       /* pas d'IRQ apres STI / MOV SS / POP SS */
    uint8_t  mod, reg, rm;
    uint16_t ea;
    uint8_t  ea_seg;
} i86;

void i86_reset(i86 *c);                 /* CS:IP = FFFF:0000 */
void i86_step(i86 *c);                  /* une instruction (et l'IRQ eventuelle) */
void i86_run(i86 *c, uint32_t until);   /* jusqu'a c->cyc >= until */
void i86_set_irq(i86 *c, bool on);
void i86_nmi(i86 *c);
void i86_interrupt(i86 *c, uint8_t vec);

#endif
