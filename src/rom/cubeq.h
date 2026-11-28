/* cubeq.h : les trois processeurs en tranches de bits (Am2901) de Cube Quest, ecrits pour ce core */
#ifndef CUBEQ_H
#define CUBEQ_H
#include <stdint.h>

/* processeur de rotation : 512 micro-instructions, DRAM 16K mots partagee avec le 68000 */
typedef struct {
    const uint64_t *uc;
    uint16_t ram[16], q, pc, seqcnt;
    uint16_t dinlatch, ydlatch, dynaddr, dyndata, yrlatch, rsrclatch;
    uint8_t  prev_dsrc, prev_rsrc, prev_dred, prev_dwrt, prev_swrt, pend_r, pend_w, divreg;
    uint32_t clkcnt;
    uint16_t *dram;           /* 16384 mots */
    uint16_t sram[2048];
    uint16_t lineaddr, linedata;
    uint16_t *line_sram;      /* 4096 mots (traceur) */
} cq_rot;

/* traceur de lignes : 256 micro-instructions (avant-plan 00-7F, arriere-plan 80-FF) */
typedef struct {
    const uint64_t *uc;
    uint16_t ram[16], q, fgpc, bgpc, seqcnt, xcnt, ycnt, badlatch, fadlatch, clatch, zlatch, sramdlatch;
    uint8_t  sreg, gt0reg, fdxreg, fglatch, bglatch;
    uint32_t clkcnt;
    uint16_t sram[4096];
    uint8_t  ptr[512];        /* 2 banques de 256 compteurs par ligne */
    uint32_t *stack[2];       /* 2 x 256 lignes x 128 mots de 20 bits */
    uint8_t  field;
    const uint16_t *linedata; /* registre LINEDATA du processeur de rotation */
} cq_line;

/* son : 256 micro-instructions, SRAM 2K mots partagee avec le 68000, PROM 2K mots, 16 CNA */
typedef struct {
    const uint64_t *uc;
    const uint16_t *prom;
    uint16_t ram[16], q, dinlatch, ramwlatch, platch;
    uint8_t  pc, rtnlatch, adrcntr, prev_ipram, prev_ipwrt;
    uint16_t adrlatch;
    uint16_t *sram;           /* 2048 mots */
    int16_t  dac[16];         /* 0-7 droite, 8-15 gauche */
} cq_snd;

void cq_rot_reset(cq_rot *r);
void cq_rot_step(cq_rot *r);
void cq_line_reset(cq_line *l);
void cq_line_step(cq_line *l);
void cq_line_swap(cq_line *l);   /* changement de banque (front montant de /Display) */
void cq_snd_reset(cq_snd *s);
void cq_snd_step(cq_snd *s);
#endif
