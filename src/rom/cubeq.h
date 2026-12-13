/* cubeq.h : les trois processeurs en tranches de bits (Am2901) de Cube Quest, ecrits pour ce core */
#ifndef CUBEQ_H
#define CUBEQ_H
#include <stdint.h>

/* micro-instructions decodees d'avance (une par mot de 64 bits) */
typedef struct { uint16_t t; uint8_t jmp, spf, rsrc, yout, sel, dsrc, bb, aa, dst, ci, fn, sexn, src, op, sp, mem, loop, k; } cq_ruc;   /* op = src<<3|fn ; sp, mem : cas particuliers */
typedef struct { uint8_t t, jmp, latch, op, spf, bb, dst, ci, fn, pbcs, aa, src; } cq_luc;
void cq_rot_decode(cq_ruc *u, uint64_t w);
void cq_rot_loops(cq_ruc *u, int pc);
void cq_line_decode(cq_luc *u, uint64_t w);

/* processeur de rotation : 512 micro-instructions, DRAM 16K mots partagee avec le 68000 */
typedef struct {
    const cq_ruc *uc;
    uint16_t ram[16], q, pc, seqcnt;
    uint16_t dinlatch, ydlatch, dynaddr, dyndata, yrlatch, rsrclatch;
    uint8_t  prev_dsrc, prev_rsrc, prev_dred, prev_dwrt, prev_swrt, pend_r, pend_w, divreg;
    uint32_t clkcnt;
    uint16_t *dram;           /* 16384 mots */
    uint16_t sram[2048];
    uint16_t lineaddr, linedata;
    uint32_t idle_clk;        /* horloge du dernier passage a vide (attente d'une commande) */
    uint16_t *line_sram;      /* 4096 mots (traceur) */
} cq_rot;

/* traceur de lignes : 256 micro-instructions (avant-plan 00-7F, arriere-plan 80-FF) */
typedef struct {
    const cq_luc *uc;
    uint16_t ram[16], q, fgpc, bgpc, seqcnt, xcnt, ycnt, badlatch, fadlatch, clatch, zlatch, sramdlatch;
    uint8_t  sreg, gt0reg, fdxreg, fglatch, bglatch;
    uint32_t clkcnt;
    uint16_t sram[4096];
    uint8_t  ptr[512];        /* 2 banques de 256 compteurs par ligne */
    /* entrees chainees par ligne dans l'ordre (bits 0-7 couleur/profondeur, 8-16 X, 17 = debut, 18-31 = suivante ; la machine a 2 x 256 x 128 cases) */
    uint32_t *pool[2]; uint16_t *head, *tail, *npool; uint16_t pool_max;
    uint8_t  field;
    uint8_t  bg_idle, idle;   /* arriere-plan / les deux en attente (boucles de 16 horloges) */
    uint32_t bg_clk, fg_clk; uint16_t fg_r7, fg_fad, fg_pc;   /* detection des boucles d'attente */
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

/* fait avancer rotation + traceur jusqu'a l'horloge upto (attentes sautees, resultat identique) */
void cq_video_run(cq_rot *r, cq_line *l, uint32_t upto);
void cq_rot_reset(cq_rot *r);
void cq_line_reset(cq_line *l);
void cq_line_step(cq_line *l);
void cq_line_swap(cq_line *l);   /* changement de banque (front montant de /Display) */
void cq_snd_reset(cq_snd *s);
void cq_snd_step(cq_snd *s);
#endif
