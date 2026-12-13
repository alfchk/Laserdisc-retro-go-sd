#pragma GCC optimize ("O2")
/* Dragon's Lair / Space Ace (Cinematronics 1983) : emulation du materiel
 *
 *   0000-9FFF  ROM (4 ou 5 x 8 Ko)          A000-AFFF  RAM 4 Ko
 *   C000       lecture : DIP choisi par E010     C008  joystick / boutons / niveaux
 *   C010       lecture : start, monnaie, strobes du LD-V1000
 *   C020       lecture : etat du LD-V1000    E020  ecriture : commande LD-V1000
 *   E000       donnee AY-3-8910              E010  registre AY (0E/0F = DIP A/B)
 *   E030-E03F  tableau de scores a LED (chiffres BCD)
 *   IRQ toutes les 32,768 ms (4 MHz / 2^17), pas de NMI.
 *
 * Ecrit pour ce core ; le comportement suit la doc du LD-V1000 et les notes
 * publiques de Daphne/Hypseus (aucun code repris). Z80 : superzazu/z80 (MIT). */
#include <stdio.h>
#include <string.h>
#include "z80.h"
#include "gw_rom.h"
#include "gw_singe.h"       /* gw_malloc */

#define CPU_HZ        4000000
#define FIELD_CYC     66733          /* 4 MHz / 59,94 Hz                     */
#define IRQ_CYC       131072
#define ST_ON_CYC     2000           /* strobe d'etat 500 us apres la synchro */
#define ST_LEN_CYC    104            /* 26 us                                 */
#define CMD_GAP_CYC   216            /* 54 us                                 */
#define CMD_LEN_CYC   100            /* 25 us                                 */

typedef struct { const char *file; uint16_t addr; } romf_t;
typedef struct {
    const char *id, *dir;
    uint8_t dipA, dipB, ace;
    romf_t f[5];
} game_t;

static const game_t games[] = {
    { "lair",   "lair",  0x22, 0xD8, 0, {{"dl_f2_u1.bin",0},{"dl_f2_u2.bin",0x2000},{"dl_f2_u3.bin",0x4000},{"dl_f2_u4.bin",0x6000}} },
    { "lair_f", "lair",  0x22, 0xD8, 0, {{"dl_f_u1.bin",0},{"dl_f2_u2.bin",0x2000},{"dl_f2_u3.bin",0x4000},{"dl_f_u4.bin",0x6000}} },
    { "lair_e", "lair",  0x22, 0xD8, 0, {{"dl_e_u1.bin",0},{"dl_e_u2.bin",0x2000},{"dl_e_u3.bin",0x4000},{"dl_e_u4.bin",0x6000}} },
    { "dle11",  "dle11", 0x22, 0xD8, 0, {{"dle11u1l.bin",0},{"dle11u2l.bin",0x2000},{"dle11u3l.bin",0x4000},{"dle11u4l.bin",0x6000}} },
    { "dle20",  "dle20", 0x22, 0xD8, 0, {{"dle20_u1.bin",0},{"dle20_u2.bin",0x2000},{"dle20_u3.bin",0x4000},{"dle20_u4.bin",0x6000}} },
    { "dle21",  "dle21", 0x22, 0xD8, 0, {{"dle21_u1.bin",0},{"dle21_u2.bin",0x2000},{"dle21_u3.bin",0x4000}} },
    { "ace",    "ace",   0x3D, 0xFE, 1, {{"sa_a3_u1.bin",0},{"sa_a3_u2.bin",0x2000},{"sa_a3_u3.bin",0x4000},{"sa_a3_u4.bin",0x6000},{"sa_a3_u5.bin",0x8000}} },
    { "ace_a2", "ace",   0x3D, 0xFE, 1, {{"sa_a2_u1.bin",0},{"sa_a3_u2.bin",0x2000},{"sa_a3_u3.bin",0x4000},{"sa_a3_u4.bin",0x6000},{"sa_a3_u5.bin",0x8000}} },
    { "ace_a",  "ace",   0x3D, 0xFE, 1, {{"sa_a_u1.bin",0},{"sa_a3_u2.bin",0x2000},{"sa_a3_u3.bin",0x4000},{"sa_a3_u4.bin",0x6000},{"sa_a3_u5.bin",0x8000}} },
    { "sae",    "sae",   0x66, 0x98, 1, {{"sae10_u1.bin",0},{"sae10_u2.bin",0x2000},{"sae10_u3.bin",0x4000},{"sae10_u4.bin",0x6000},{"sae10_u5.bin",0x8000}} },
};
#define NGAMES (int)(sizeof(games) / sizeof(games[0]))

/* ------------------------------------------------------------------ */
/* Etat complet (sauvegardable d'un bloc, avec la RAM)                 */
/* ------------------------------------------------------------------ */
typedef struct {
    /* LD-V1000 */
    uint8_t  out, stk[10], nstk;
    uint8_t  dig[5], ndig;
    int32_t  frame;
    uint8_t  playing, audio1, audio2, temp_mute, autostop_on;
    int32_t  autostop;
    uint8_t  spd_num, spd_den;
    uint32_t spd_acc;
    /* AY-3-8910 */
    uint8_t  ayreg[16], aylatch;
    uint32_t tcnt[3], ncnt, ecnt;
    uint8_t  tout[3], nout;
    uint32_t lfsr;
    uint8_t  estep, eatt, ehold, ealt_flip;
    int32_t  dc_x, dc_y;
    /* entrees / divers */
    uint8_t  joyskill, misc, dipA, dipB;
    uint8_t  score[2][6], credits[2], lives[2];
    int32_t  irq_rem;
    uint8_t  coin_q, coin_t;
    uint32_t field_acc;
} rstate_t;

static rstate_t s;
static uint8_t *mem;          /* 64 Ko */
static z80      cpu;
static const game_t *g;
static bool use_brd;            /* jeu d'une autre carte (rom_boards.c) */
static bool     show_scores = true;
static uint32_t dbg_fields;
/* mise sous tension : le LD-V1000 met de longues secondes a lancer le disque ; le programme envoie PLAY puis
   cherche l'image 323 ~15 s plus tard. Sans ce delai on voyait le logo du debut du disque, puis encore
   le logo + l'intro (titre en double). Ecran noir et muet jusqu'a la premiere recherche. */
static bool spun_up;
static uint16_t spin_fields;   /* 1er PLAY : le LD-V1000 met le disque en rotation (~10 s) avant de lire */

/* ------------------------------------------------------------------ */
/* LD-V1000                                                            */
/* ------------------------------------------------------------------ */
static void ldv_clear(void) { s.ndig = 0; memset(s.dig, 0, sizeof(s.dig)); }
static void ldv_push(uint8_t v) { if (s.nstk < sizeof(s.stk)) s.stk[s.nstk++] = v; }
static int32_t ldv_number(void)
{
    int32_t n = 0;
    for (int i = 0; i < 5; i++) n = n * 10 + s.dig[i];
    return n;
}
static void ldv_digit(uint8_t d)
{
    memmove(s.dig, s.dig + 1, 4);
    s.dig[4] = d;
    if (s.ndig < 5) s.ndig++;
}
static void ldv_audio(uint8_t *ch)
{
    if (s.ndig == 0) *ch = !*ch;
    else { *ch = s.dig[4] & 1; ldv_clear(); }
}

static uint8_t ldv_read(void)
{
    if (s.nstk) return s.stk[--s.nstk];
    if (s.autostop_on && (s.out & 0x7F) == 0x54 && s.frame >= s.autostop) {
        s.playing = 0;
        s.autostop_on = 0;
        s.out = (s.out & 0x80) | 0x65;
    }
    return s.out;
}

volatile uint32_t lair_cmd_log[128] __attribute__((used)); volatile uint32_t lair_cmd_pos __attribute__((used)); volatile uint16_t lair_cmd_t[128] __attribute__((used)); static uint16_t lair_fields;
static void ldv_write(uint8_t v)
{
    lair_cmd_t[lair_cmd_pos & 127] = lair_fields; lair_cmd_log[lair_cmd_pos++ & 127] = ((uint32_t)v << 24) | ((uint32_t)s.out << 16) | ((uint32_t)s.frame & 0xFFFF);
#ifdef ROM_TRACE
    { extern void rom_trace(uint8_t, uint8_t, int32_t); rom_trace(v, s.out, s.frame); }
#endif
    if (!(s.out & 0x80)) {            /* pas pret : seul "no entry" le rearme */
        if (v == 0xFF) s.out |= 0x80;
        return;
    }
    s.out &= 0x7F;
    static const uint8_t digcode[10] = { 0x3F, 0x0F, 0x8F, 0x4F, 0x2F, 0xAF, 0x6F, 0x1F, 0x9F, 0x5F };
    for (int d = 0; d < 10; d++)
        if (v == digcode[d]) { ldv_digit((uint8_t)d); return; }

    switch (v) {
    case 0xBF: ldv_clear(); break;                               /* clear      */
    case 0xF4: ldv_audio(&s.audio1); break;                      /* audio 1    */
    case 0xFC: ldv_audio(&s.audio2); break;                      /* audio 2    */
    case 0xA0: s.playing = 0; break;                             /* 0x (pause) */
    case 0xA1: case 0xA2: case 0xA3: case 0xA4: case 0xA5: case 0xA6: case 0xA7: {
        static const uint8_t num[7] = { 1, 1, 1, 2, 3, 4, 5 }, den[7] = { 4, 2, 1, 1, 1, 1, 1 };
        s.spd_num = num[v - 0xA1];
        s.spd_den = den[v - 0xA1];
        if (v == 0xA3 && !s.playing) {           /* avance 1x : sans le son */
            s.playing = 1;
            s.temp_mute = 1;
            s.out = 0x2E;
        }
        break;
    }
    case 0xF9: s.out = 0x7C; break;                              /* reject     */
    case 0xF3:                                                   /* auto-stop  */
        s.autostop = ldv_number();
        s.autostop_on = 1;
        ldv_clear();
        s.playing = 1;
        s.spd_num = s.spd_den = 1;
        s.out = 0x54;
        break;
    case 0xFD:                                                   /* play       */
        /* mise en rotation puis lecture du debut du disque jusqu au SEARCH du programme (~945 trames apres PLAY) :
           Space Ace (titre 148) 10 s -> arret a 138 ; Dragons Lair (tests 151-300, titre 323) 3,3 s -> ~298 */
        if (!spun_up && !spin_fields) spin_fields = (g && g->ace) ? 600 : 200;
        s.playing = 1;
        s.spd_num = s.spd_den = 1;
        s.temp_mute = 0;
        s.out = 0x64;
        break;
    case 0xFB: case 0xFE:                                        /* stop/step- */
        s.playing = 0;
        s.out = 0x65;
        break;
    case 0xF7:                                                   /* search     */
        spun_up = true; spin_fields = 0;
        s.frame = ldv_number();
        s.playing = 0;
        s.spd_acc = 0;
        s.autostop_on = 0;
        s.out = 0xD0;                            /* recherche instantanee      */
        ldv_clear();
        break;
    case 0xC2: {                                                 /* n de frame */
        int32_t f = s.frame;
        uint8_t d[5];
        for (int i = 4; i >= 0; i--) { d[i] = (uint8_t)('0' + f % 10); f /= 10; }
        for (int i = 4; i >= 0; i--) ldv_push(d[i]);     /* le chiffre fort sort en 1er */
        break;
    }
    case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5:
    case 0xB6: case 0xB7: case 0xB8: case 0xB9: case 0xBA:
        s.frame += 10 * (v & 0x0F) + 1;
        break;
    case 0xFF: s.out |= 0x80; break;                             /* no entry   */
    default: break;                                              /* CD/CE...   */
    }
}

/* Le disque de Dragon's Lair / Space Ace est numerote en images de film
   (23,976 i/s, comme dans Hypseus) : 2 images toutes les 5 trames. */
#define DISC_MILLI 23976
static void ldv_field(void)
{
    lair_fields++;
    if (!s.playing) return;
    if (spin_fields) { if (--spin_fields == 0) spun_up = true; return; }
    s.spd_acc += (uint32_t)DISC_MILLI * s.spd_num;
    while (s.spd_acc >= 59940u * s.spd_den) { s.frame++; s.spd_acc -= 59940u * s.spd_den; }
}

uint32_t rom_disc_fps(void) { return use_brd ? brd_disc_fps() : DISC_MILLI; }

/* ------------------------------------------------------------------ */
/* AY-3-8910 (horloge 2 MHz)                                           */
/* ------------------------------------------------------------------ */
static void ay_write(uint8_t r, uint8_t v)
{
    r &= 15;
    s.ayreg[r] = v;
    if (r == 13) { s.estep = 0; s.eatt = (v & 4) ? 1 : 0; s.ehold = 0; s.ecnt = 0; }
}

static const uint16_t ay_vol[16] = {
    0, 20, 28, 40, 57, 81, 115, 162, 230, 325, 459, 650, 919, 1300, 1838, 2600
};

void rom_mix(int16_t *buf, int n, int rate)
{
    if (use_brd) { brd_mix(buf, n, rate); return; }
    if (!mem) return;
    const uint32_t step = (uint32_t)(((uint64_t)(CPU_HZ / 2) << 8) / (uint32_t)rate);   /* horloge AY << 8 */
    const uint8_t *r = s.ayreg;
    for (int i = 0; i < n; i++) {
        /* tonalites : bascule tous les 8 * periode cycles */
        for (int c = 0; c < 3; c++) {
            uint32_t p = ((uint32_t)(r[c * 2 + 1] & 15) << 8) | r[c * 2];
            if (!p) p = 1;
            uint32_t half = (p * 8) << 8;
            s.tcnt[c] += step;
            while (s.tcnt[c] >= half) { s.tcnt[c] -= half; s.tout[c] ^= 1; }
        }
        /* bruit : LFSR 17 bits decale tous les 16 * periode cycles */
        {
            uint32_t p = r[6] & 31;
            if (!p) p = 1;
            uint32_t per = (p * 16) << 8;
            s.ncnt += step;
            while (s.ncnt >= per) {
                s.ncnt -= per;
                uint32_t b = (s.lfsr ^ (s.lfsr >> 3)) & 1;
                s.lfsr = (s.lfsr >> 1) | (b << 16);
                s.nout = s.lfsr & 1;
            }
        }
        /* enveloppe : 16 pas, un pas tous les 16 * periode cycles */
        {
            uint32_t p = ((uint32_t)r[12] << 8) | r[11];
            if (!p) p = 1;
            uint32_t per = (p * 16) << 8;
            s.ecnt += step;
            while (s.ecnt >= per && !s.ehold) {
                s.ecnt -= per;
                if (++s.estep >= 16) {
                    uint8_t sh = r[13];
                    if (!(sh & 8)) { s.ehold = 1; s.eatt = 0; s.estep = 15; s.ealt_flip = 0; }
                    else if (sh & 1) {
                        s.ehold = 1;
                        uint8_t hi = ((sh >> 2) ^ (sh >> 1)) & 1;   /* att ^ alt */
                        s.eatt = hi; s.estep = 15;
                    } else {
                        if (sh & 2) s.eatt ^= 1;
                        s.estep = 0;
                    }
                }
            }
            if (s.ehold) s.ecnt = 0;
        }
        uint8_t elev = s.eatt ? s.estep : (uint8_t)(15 - s.estep);
        int32_t acc = 0;
        for (int c = 0; c < 3; c++) {
            bool tone_on = !(r[7] & (1 << c)), noise_on = !(r[7] & (8 << c));
            bool o = (s.tout[c] || !tone_on) && (s.nout || !noise_on);
            if (!tone_on && !noise_on) o = 1;
            uint8_t a = r[8 + c];
            uint8_t lv = (a & 16) ? elev : (a & 15);
            if (o) acc += ay_vol[lv];
        }
        /* filtre anti-continu */
        int32_t y = acc - s.dc_x + ((s.dc_y * 252) >> 8);
        s.dc_x = acc;
        s.dc_y = y;
        int32_t v = buf[i] + y;
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        buf[i] = (int16_t)v;
    }
}

/* ------------------------------------------------------------------ */
/* Bus du Z80                                                          */
/* ------------------------------------------------------------------ */
static uint8_t bus_read(void *u, uint16_t a)
{
    (void)u;
    if (a < 0xC000) return mem[a];
    switch (a) {
    case 0xC008: return s.joyskill;
    case 0xC010: return s.misc;
    case 0xC020: return ldv_read();
    default:     return mem[a];
    }
}

static void bus_write(void *u, uint16_t a, uint8_t v)
{
    (void)u;
    if (a < 0xA000) return;                       /* ROM */
    if (a < 0xB000) { mem[a] = v; return; }       /* RAM */
    switch (a) {
    case 0xE000: ay_write(s.aylatch, v); return;
    case 0xE010:
        s.aylatch = v;
        if (v == 0x0E) mem[0xC000] = s.dipA;
        else if (v == 0x0F) mem[0xC000] = s.dipB;
        return;
    case 0xE020: ldv_write(v); return;
    default: break;
    }
    if (a >= 0xE030 && a <= 0xE03F) {
        uint8_t d = v & 0x0F;
        if (v == 0xCC) return;                    /* voyants de niveau (Space Ace) */
        if (a <= 0xE035) s.score[1][a & 7] = d;
        else if (a <= 0xE037) s.credits[a & 1] = d;
        else if (a <= 0xE03D) s.score[0][a & 7] = d;
        else s.lives[a & 1] = d;
    }
}

static uint8_t port_in(z80 *z, uint8_t p) { (void)z; (void)p; return 0xFF; }
static void port_out(z80 *z, uint8_t p, uint8_t v) { (void)z; (void)p; (void)v; }

static void cpu_bind(void)
{
    cpu.read_byte = bus_read;
    cpu.write_byte = bus_write;
    cpu.port_in = port_in;
    cpu.port_out = port_out;
    cpu.userdata = NULL;
}

/* ------------------------------------------------------------------ */
/* API                                                                 */
/* ------------------------------------------------------------------ */
static const game_t *find_game(const char *id)
{
    for (int i = 0; i < NGAMES; i++) {
        const char *a = games[i].id, *b = id;
        while (*a && (*a == ((*b >= 'A' && *b <= 'Z') ? *b + 32 : *b))) { a++; b++; }
        if (!*a && !*b) return &games[i];
    }
    return NULL;
}

bool rom_supported(const char *id) { return find_game(id) != NULL || brd_supported(id); }
bool rom_is_ace(void) { return !use_brd && g && g->ace; }
bool rom_has_led_scores(void) { return !use_brd; }

FILE *rom_open_ci(const char *dir, const char *name)
{
    char p[256], up[32];
    snprintf(p, sizeof(p), "%s/%s", dir, name);
    FILE *f = fopen(p, "rb");
    if (f) return f;
    size_t n = strlen(name);
    if (n >= sizeof(up)) return NULL;
    for (size_t i = 0; i <= n; i++) up[i] = (name[i] >= 'a' && name[i] <= 'z') ? name[i] - 32 : name[i];
    snprintf(p, sizeof(p), "%s/%s", dir, up);           /* DLE21_U1.BIN */
    if ((f = fopen(p, "rb"))) return f;
    char *dot = strrchr(up, '.');
    if (dot) for (char *q = dot; *q; q++) *q = (*q >= 'A' && *q <= 'Z') ? *q + 32 : *q;
    snprintf(p, sizeof(p), "%s/%s", dir, up);           /* DLE21_U1.bin */
    return fopen(p, "rb");
}

bool rom_start(const char *id, const char *bios_dir, char *err, int errlen)
{
    g = find_game(id);
    use_brd = false;
    if (!g) {
        if (brd_supported(id)) { use_brd = true; return brd_start(id, bios_dir, err, errlen); }
        snprintf(err, errlen, "unknown game %s", id);
        return false;
    }
    if (!mem) mem = (uint8_t *)gw_malloc(0x10000);
    if (!mem) { snprintf(err, errlen, "not enough memory"); return false; }
    memset(mem, 0, 0x10000);

    char dir[200];
    snprintf(dir, sizeof(dir), "%s/%s", bios_dir, g->dir);
    for (int i = 0; i < 5 && g->f[i].file; i++) {
        /* une ROM partagee peut se trouver dans le dossier du jeu parent */
        FILE *f = rom_open_ci(dir, g->f[i].file);
        if (!f && g->ace) { char d2[200]; snprintf(d2, sizeof(d2), "%s/ace", bios_dir); f = rom_open_ci(d2, g->f[i].file); }
        if (!f && !g->ace) { char d2[200]; snprintf(d2, sizeof(d2), "%s/lair", bios_dir); f = rom_open_ci(d2, g->f[i].file); }
        if (!f) { snprintf(err, errlen, "missing ROM: %s/%s", dir, g->f[i].file); return false; }
        size_t r = fread(mem + g->f[i].addr, 1, 0x2000, f);
        fclose(f);
        if (r != 0x2000) { snprintf(err, errlen, "ROM too short: %s", g->f[i].file); return false; }
    }

    memset(&s, 0, sizeof(s)); spun_up = false; spin_fields = 0;
    s.out = 0xFC;                 /* parque et pret */
    s.audio1 = s.audio2 = 1;
    s.spd_num = s.spd_den = 1;
    s.lfsr = 1;
    s.ayreg[7] = 0xFF;
    s.joyskill = 0xFF;
    s.misc = 0x3F;
    s.dipA = g->dipA;
    s.dipB = g->dipB;
    s.irq_rem = IRQ_CYC;
    memset(s.score, 0x0F, sizeof(s.score));
    memset(s.credits, 0x0F, sizeof(s.credits));
    memset(s.lives, 0x0F, sizeof(s.lives));

    z80_init(&cpu);
    cpu_bind();
    return true;
}

void rom_input(int ri, bool down)
{
    static const struct { uint8_t reg, bit; } m[RI_COUNT] = {
        [RI_UP] = { 0, 0x01 }, [RI_DOWN] = { 0, 0x02 }, [RI_LEFT] = { 0, 0x04 }, [RI_RIGHT] = { 0, 0x08 },
        [RI_BUTTON1] = { 0, 0x10 }, [RI_SKILL1] = { 0, 0x20 }, [RI_SKILL2] = { 0, 0x40 }, [RI_SKILL3] = { 0, 0x80 },
        [RI_START1] = { 1, 0x01 }, [RI_START2] = { 1, 0x02 }, [RI_COIN1] = { 1, 0x04 },
    };
    if (use_brd) { brd_input(ri, down); return; }
    if (ri < 0 || ri >= RI_COUNT) return;
    /* une piece = 2 impulsions (le reglage d'usine demande 2 pieces par credit) */
    if (ri == RI_COIN1) { if (down && s.coin_q < 8) s.coin_q += 2; return; }
    uint8_t *r = m[ri].reg ? &s.misc : &s.joyskill;
    if (down) *r &= (uint8_t)~m[ri].bit;     /* actif a l'etat bas */
    else *r |= m[ri].bit;
}

static void run_to(uint32_t t)
{
    while (cpu.cyc < t) {
        unsigned long c0 = cpu.cyc;
        z80_step(&cpu);
        if (cpu.cyc == c0) cpu.cyc += 4;          /* securite : toujours avancer */
        s.irq_rem -= (int32_t)(cpu.cyc - c0);
        if (s.irq_rem <= 0) { s.irq_rem += IRQ_CYC; z80_gen_int(&cpu, 0xFF); }
    }
}

static void run_field(void)
{
    dbg_fields++;
    cpu.cyc = 0;
    ldv_field();
    if (s.coin_t) s.coin_t--;
    else if (s.coin_q) { s.coin_q--; s.coin_t = 12; }
    if (s.coin_t > 6) s.misc &= (uint8_t)~0x04; else s.misc |= 0x04;
    s.misc &= 0x3F;
    run_to(ST_ON_CYC);
    s.misc |= 0x40;                                    /* strobe d'etat    */
    run_to(ST_ON_CYC + ST_LEN_CYC);
    s.misc &= 0x3F;
    run_to(ST_ON_CYC + ST_LEN_CYC + CMD_GAP_CYC);
    s.misc |= 0x80;                                    /* strobe commande  */
    run_to(ST_ON_CYC + ST_LEN_CYC + CMD_GAP_CYC + CMD_LEN_CYC);
    s.misc &= 0x3F;
    run_to(FIELD_CYC);
}

void rom_run_tick(uint32_t out_fps_milli)
{
    if (use_brd) { brd_run_tick(out_fps_milli); return; }
    if (!mem) return;
    if (!out_fps_milli) out_fps_milli = 24000;
    s.field_acc += 59940;
    while (s.field_acc >= out_fps_milli) { s.field_acc -= out_fps_milli; run_field(); }
}

int32_t rom_disc_frame(void) { return use_brd ? brd_disc_frame() : s.frame; }
/* lecture accelere (LD-V1000 A4-A7, GP World en course) : afficher l'image exacte, sans lissage */
bool rom_disc_fast(void) { return use_brd && brd_disc_fast(); }
bool brd_music(void);
int brd_disc_lane(void);
int rom_disc_lane(void) { return use_brd ? brd_disc_lane() : 0; }
bool rom_music(void) { return use_brd && brd_music(); }
uint8_t rom_overlay_slow(void) { return use_brd ? brd_overlay_slow() : 0; }
/* Mise sous tension : le programme fait son test de RAM (~19 s, sur les afficheurs de score) avant d'envoyer PLAY.
   L'ecran montre l'image 0 du disque ("BEGIN DIAGNOSTICS - RAM TEST IN PROGRESS"), fixe et muette, jusqu'a ce
   que le lecteur lise (PLAY + mise en rotation) : puis tests, pieces, titre une seule fois. */
bool rom_disc_blank(void) { return false; }
bool rom_disc_audio_on(void) { if (use_brd) return brd_disc_audio_on(); return spun_up && s.playing && !s.temp_mute && (s.audio1 || s.audio2); }
void rom_toggle_scores(void) { show_scores = !show_scores; }
uint16_t rom_debug_pc(void) { return use_brd ? brd_debug_pc() : cpu.pc; }
void rom_draw_overlay(uint16_t *fb) { if (use_brd) brd_draw_overlay(fb); }
uint32_t rom_debug_fields(void) { return dbg_fields; }

void rom_draw_scores(void (*text)(int x, int y, const char *str, uint16_t c))
{
    if (use_brd) { brd_draw_text(text); return; }
    if (!show_scores || !mem) return;
    char line[48];
    char p1[7], p2[7];
    for (int i = 0; i < 6; i++) {
        p1[i] = s.score[0][i] <= 9 ? (char)('0' + s.score[0][i]) : ' ';
        p2[i] = s.score[1][i] <= 9 ? (char)('0' + s.score[1][i]) : ' ';
    }
    p1[6] = p2[6] = 0;
    char l1 = s.lives[0] <= 9 ? (char)('0' + s.lives[0]) : ' ';
    char l2 = s.lives[1] <= 9 ? (char)('0' + s.lives[1]) : ' ';
    char c1 = s.credits[0] <= 9 ? (char)('0' + s.credits[0]) : ' ';
    char c0 = s.credits[1] <= 9 ? (char)('0' + s.credits[1]) : ' ';
    snprintf(line, sizeof(line), "1:%s x%c  CREDIT %c%c  2:%s x%c", p1, l1, c1, c0, p2, l2);
    text(4, 230, line, 0xFFE0);
}

uint32_t rom_state_size(void) { return use_brd ? 0 : sizeof(s) + sizeof(cpu) + 0x1001; }
void rom_state_save(uint8_t *d)
{
    if (use_brd) return;
    memcpy(d, &s, sizeof(s)); d += sizeof(s);
    memcpy(d, &cpu, sizeof(cpu)); d += sizeof(cpu);
    memcpy(d, mem + 0xA000, 0x1000); d += 0x1000;
    *d = mem[0xC000];
}
bool rom_state_load(const uint8_t *d, uint32_t n)
{
    if (use_brd || !mem || n != rom_state_size()) return false;
    memcpy(&s, d, sizeof(s)); d += sizeof(s); spun_up = true;
    memcpy(&cpu, d, sizeof(cpu)); d += sizeof(cpu);
    cpu_bind();
    memcpy(mem + 0xA000, d, 0x1000); d += 0x1000;
    mem[0xC000] = *d;
    return true;
}

void rom_set_dip(int a, int b)
{
    if (a >= 0) s.dipA = (uint8_t)a;
    if (b >= 0) s.dipB = (uint8_t)b;
}
