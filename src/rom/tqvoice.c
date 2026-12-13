/* Thayer's Quest : voix enregistree (tqvoice.bin, fait sur PC par tq_voice.py avec la voix de Windows).
   Ecrit pour ce core. Le jeu ecrit le texte phonetique de chaque phrase en RAM (A500) avant de parler :
   ce texte est decoupe en mots, les plus longues suites connues du fichier (phrases entieres, nombres,
   mots) sont jouees et leur anglais forme le sous-titre. Mot inconnu (nom du joueur) : epele. */
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "tqvoice.h"
#include "gw_singe.h"       /* gw_malloc */

FILE *rom_open_ci(const char *dir, const char *name);   /* rom_lair.c */

#define TQV_Q   96
#define TQV_SIL 0xFFFF
static struct {
    FILE *f;
    char dir[200];
    uint32_t n, rate, dbase;
    uint8_t *hdr;                 /* fiches : u8 lk, cle, u8 le, anglais, u32 pos, u32 nombre */
    uint16_t *ent;                /* position de chaque fiche dans hdr */
    uint16_t q[TQV_Q]; uint8_t qr, qw;
    int32_t cur;                  /* fiche en cours (-1 = rien, TQV_SIL = silence) */
    uint32_t pos, len, acc;       /* echantillon source, longueur, pas fractionnaire */
    int8_t buf[2048]; uint32_t boff, blen, fpos;   /* fpos : position courante du fichier */
} V = { .cur = -1 };

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

bool tqv_open(const char *dir)
{
    if (V.hdr) {                  /* deja charge (relance du meme jeu) : rouvrir seulement */
        if (!V.f) V.f = rom_open_ci(V.dir, "tqvoice.bin");
        V.qr = V.qw = 0; V.cur = -1; V.blen = 0; V.fpos = 0xFFFFFFFFu;
        return V.f != NULL;
    }
    snprintf(V.dir, sizeof(V.dir), "%s", dir);
    V.f = rom_open_ci(dir, "tqvoice.bin");
    if (!V.f) return false;
    uint8_t h[16];
    if (fread(h, 1, 16, V.f) != 16 || memcmp(h, "TQV1", 4)) goto fail;
    V.n = rd32(h + 4); V.rate = rd32(h + 8); V.dbase = rd32(h + 12);
    if (!V.n || V.n > 4000 || V.dbase < 16 || V.dbase - 16 > 65535) goto fail;
    V.hdr = (uint8_t *)gw_malloc(V.dbase - 16);
    V.ent = (uint16_t *)gw_malloc(V.n * 2);
    if (!V.hdr || !V.ent || fread(V.hdr, 1, V.dbase - 16, V.f) != V.dbase - 16) goto fail;
    uint32_t p = 0;
    for (uint32_t i = 0; i < V.n; i++) {
        if (p + 2 > V.dbase - 16) goto fail;
        V.ent[i] = (uint16_t)p;
        p += 1 + V.hdr[p];
        p += 1 + V.hdr[p] + 8;
    }
    V.cur = -1; V.fpos = 0xFFFFFFFFu;
    return true;
fail:
    fclose(V.f); V.f = NULL; V.n = 0;
    return false;
}
bool tqv_ready(void) { return V.f && V.n; }
void tqv_suspend(void) { if (V.f) { fclose(V.f); V.f = NULL; } V.blen = 0; V.fpos = 0xFFFFFFFFu; }
void tqv_resume(void) { if (!V.f && V.hdr && V.n) V.f = rom_open_ci(V.dir, "tqvoice.bin"); }

static int find(const char *k, int kl)
{
    for (uint32_t i = 0; i < V.n; i++) {
        const uint8_t *e = V.hdr + V.ent[i];
        if (e[0] == kl && !memcmp(e + 1, k, (size_t)kl)) return (int)i;
    }
    return -1;
}
static void push(uint16_t v) { uint8_t w = (uint8_t)((V.qw + 1) % TQV_Q); if (w != V.qr) { V.q[V.qw] = v; V.qw = w; } }
static void add_text(char *sub, int cap, int *j, const char *s, int l)
{
    if (*j && *j < cap - 1) sub[(*j)++] = ' ';
    for (int i = 0; i < l && *j < cap - 1; i++) sub[(*j)++] = s[i];
    sub[*j] = 0;
}

void tqv_phrase(const uint8_t *txt, int n, char *sub, int cap)
{
    char tk[48][24]; uint8_t tl[48], pause[48];
    int nt = 0, l = 0;
    bool brk = false;
    for (int i = 0; i <= n && nt < 48; i++) {
        char c = i < n ? (char)(txt[i] & 0x7F) : ' ';
        if (c == '/') continue;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        bool sep = c == ' ' || c == ',' || c == '-' || c == '?' || c == '.' || c == '!' || c == '(' || c == ')' ||
                   c == '%' || c == '#' || c == '*' || c < ' ';
        if (!sep) { if (l < 23) tk[nt][l++] = c; continue; }
        if (c == ',' && nt) brk = true;
        if (l) { tl[nt] = (uint8_t)l; pause[nt] = 0; if (brk && nt) pause[nt - 1] = 1; brk = false; nt++; l = 0; }
    }
    int j = 0;
    sub[0] = 0;
    char k[200];
    for (int i = 0; i < nt;) {
        int hit = -1, kn = 0;
        for (int m = (nt - i < 16 ? nt - i : 16); m >= 1 && hit < 0; m--) {
            int kl = 0;
            for (int t = 0; t < m; t++) {
                if (t) k[kl++] = ' ';
                memcpy(k + kl, tk[i + t], tl[i + t]); kl += tl[i + t];
            }
            if (kl > 255) continue;
            hit = find(k, kl); kn = m;
        }
        if (hit >= 0) {
            const uint8_t *e = V.hdr + V.ent[hit];
            const uint8_t *en = e + 1 + e[0];
            if (en[0]) { push((uint16_t)hit); add_text(sub, cap, &j, (const char *)en + 1, en[0]); }
            i += kn;
        } else {                  /* inconnu (nom) : epele lettre par lettre, ecrit tel quel */
            for (int c = 0; c < tl[i]; c++) {
                char lk[3] = { '#', tk[i][c], 0 };
                int h = find(lk, 2);
                if (h < 0) { lk[0] = tk[i][c]; h = find(lk, 1); }
                if (h >= 0) push((uint16_t)h);
            }
            char nm[24]; memcpy(nm, tk[i], tl[i]);
            for (int c = 1; c < tl[i]; c++) if (nm[c] >= 'A' && nm[c] <= 'Z') nm[c] = (char)(nm[c] + 32);
            add_text(sub, cap, &j, nm, tl[i]);
            if (j < cap - 1) { sub[j++] = ','; sub[j] = 0; }
            i++;
        }
        if (pause[i - 1]) push(TQV_SIL);
    }
    if (sub[0] >= 'a' && sub[0] <= 'z') sub[0] = (char)(sub[0] - 32);
    if (j && sub[j - 1] == ',') sub[--j] = 0;
    push(TQV_SIL);
}

static int8_t smp(uint32_t a)
{
    if (a < V.boff || a >= V.boff + V.blen) {
        V.blen = 0;
        /* lecture par secteurs entiers ; suite du bloc precedent = pas de fseek (moins de saccades video) */
        uint32_t at = a & ~511u;
        if (!V.f || (at != V.fpos && fseek(V.f, (long)at, SEEK_SET))) { V.fpos = 0xFFFFFFFFu; return 0; }
        V.boff = at;
        V.blen = (uint32_t)fread(V.buf, 1, sizeof(V.buf), V.f);
        V.fpos = at + V.blen;
        if (a >= V.boff + V.blen) return 0;
    }
    return V.buf[a - V.boff];
}

void tqv_mix(int16_t *buf, int n, int rate)
{
    for (int i = 0; i < n; i++) {
        if (V.cur < 0) {
            if (V.qr == V.qw) return;
            uint16_t e = V.q[V.qr]; V.qr = (uint8_t)((V.qr + 1) % TQV_Q);
            V.cur = e; V.pos = 0; V.acc = 0;
            if (e == TQV_SIL) V.len = V.rate / 8;
            else { const uint8_t *p = V.hdr + V.ent[e]; p += 1 + p[0]; p += 1 + p[0]; V.len = rd32(p + 4); V.pos = 0; }
        }
        if (V.pos >= V.len) { V.cur = -1; i--; continue; }
        if (V.cur != TQV_SIL) {
            const uint8_t *p = V.hdr + V.ent[V.cur]; p += 1 + p[0]; p += 1 + p[0];
            int v = buf[i] + smp(V.dbase + rd32(p) + V.pos) * 200;
            buf[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        V.acc += V.rate;
        while (V.acc >= (uint32_t)rate) { V.acc -= (uint32_t)rate; V.pos++; }
    }
}
bool tqv_busy(void) { return V.cur >= 0 || V.qr != V.qw; }
