#ifndef SSI263_H
#define SSI263_H
#include <stdint.h>
#include <stdbool.h>
/* Voix SSI-263 (Thayer's Quest) : synthese de phonemes, ecrite pour ce core. */
void ssi_reset(void);
void ssi_phoneme(uint8_t code, uint32_t us, uint8_t infl, uint8_t amp);   /* code 6 bits, duree (us) */
void ssi_mix(int16_t *buf, int n, int rate);                                /* ajoute la voix a buf */
bool ssi_busy(void);
#endif
