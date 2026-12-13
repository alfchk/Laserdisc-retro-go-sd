#ifndef TQVOICE_H
#define TQVOICE_H
#include <stdint.h>
#include <stdbool.h>
/* Thayer's Quest : voix enregistree (tqvoice.bin, tq_voice.py) */
bool tqv_open(const char *dir);                                        /* dossier des ROMs du jeu */
bool tqv_ready(void);
void tqv_phrase(const uint8_t *txt, int n, char *sub, int cap);        /* texte phonetique -> voix + anglais */
void tqv_mix(int16_t *buf, int n, int rate);
bool tqv_busy(void);
void tqv_suspend(void);
void tqv_resume(void);
#endif
