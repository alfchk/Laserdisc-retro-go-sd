#pragma GCC optimize ("O2")
/* rom_boards.c : autres cartes laserdisc a ROM (Dragon's Lair/Space Ace sont dans rom_lair.c)
 *
 *   sdq           Super Don Quix-ote (Universal 1984)  Z80 2,5 MHz, LD-V1000, tuiles 4 bpp, SN76496
 *   astron        Astron Belt (Sega 1983, version Pioneer)     Z80 5 MHz, LD-V1000
 *   blazer        Star Blazer (Sega 1983, version Pioneer)     idem
 *   galaxy        Galaxy Ranger (Sega 1984, Hitachi VIP9500SG) Z80 5 MHz, UART 8251
 *   cobraab       Cobra Command (Data East 1984, carte Sega Hitachi)
 *   esh           Esh's Aurunmilla (Funai 1984)        Z80 3 MHz, LD-V1000, tuiles 3 bpp
 *   interstellar  Interstellar (Funai 1983)            2 Z80 (jeu + lecteur), LD-V1000, tuiles + sprites
 *   bega          Bega's Battle (Data East 1983)       6502, Sony LDP-1000 par ACIA 6850
 *   roadblaster   Road Blaster (Data East 1985)        idem
 *   mach3, uvt    M.A.C.H. 3 / Us vs. Them (Gottlieb)  8088 5 MHz, PR-8210, son 2 x 6502 + AY + DAC
 *   tq            Thayer's Quest (RDI 1984)            Z80 4 MHz, LD-V1000, clavier, voix SSI-263 (sous-titres)
 *
 * Ecrit pour ce core. Le comportement suit la documentation publique des pilotes MAME
 * (BSD-3) et Hypseus (cartes memoire, formats graphiques) ; aucun code n'est repris. */
#include "ssi263.h"
#include "tms5220.h"
#include "tqvoice.h"
#include <stdio.h>
#include <string.h>
#include "z80.h"
#include "m6502.h"
#include "m6809.h"
#include "psg.h"
#include "i86.h"
#include "gw_rom.h"
#include "gw_singe.h"       /* gw_malloc */


enum { BD_SDQ = 1, BD_SEGA, BD_SEGAH, BD_ESH, BD_ISTL, BD_BEGA, BD_GPW, BD_CLIFF, BD_DL2, BD_GTLB, BD_TQ, BD_BADL, BD_FFOX, BD_CUBE };
enum { R_CPU0, R_CPU1, R_CPU2, R_GFX1, R_GFX2, R_PROM, R_BANK, R_SPR, R_COUNT };

typedef struct { const char *file; uint8_t region; uint32_t off, size; const char *dir; } rf_t;
typedef struct {
    const char *id, *dir;
    uint8_t board; int8_t yoff;
    uint32_t disc_milli;
    uint8_t dip0, dip1;
    rf_t f[24];
} bgame_t;

static const bgame_t bgames[] = {
    { "sdq", "sdq", BD_SDQ, 8, 29970, 0xFF, 0xFF, {
        {"sdq-prog.bin", R_CPU0, 0, 0x4000}, {"sdq-char.bin", R_GFX1, 0, 0x2000}, {"sdq-cprm.bin", R_PROM, 0, 0x20} } },
    { "astron", "astronp", BD_SEGA, 16, 29970, 0xFF, 0xFF, {
        {"abp-ic03.bin", R_CPU0, 0, 0x4000}, {"abp-ic10.bin", R_CPU0, 0x4000, 0x4000},
        {"5284", R_BANK, 0, 0x4000, "astron"}, {"5285", R_BANK, 0x4000, 0x4000, "astron"},
        {"5280", R_GFX1, 0, 0x800, "astron"}, {"5281", R_GFX1, 0x800, 0x800, "astron"},
        {"5286", R_GFX2, 0, 0x4000, "astron"}, {"5338", R_GFX2, 0x8000, 0x4000, "astron"},
        {"5279", R_PROM, 0, 0x200, "astron"} } },
    { "blazer", "blazer", BD_SEGA, 16, 29970, 0xFF, 0xFF, {
        {"epr-5590.bin", R_CPU0, 0, 0x4000}, {"epr-5591.bin", R_CPU0, 0x4000, 0x4000},
        {"gr5592.bin", R_BANK, 0, 0x4000, "galaxy"}, {"gr5593.bin", R_BANK, 0x4000, 0x4000, "galaxy"},
        {"5280", R_GFX1, 0, 0x800, "astron"}, {"5281", R_GFX1, 0x800, 0x800, "astron"},
        {"gr5594.bin", R_GFX2, 0, 0x4000, "galaxy"}, {"gr5611.bin", R_GFX2, 0x4000, 0x4000, "galaxy"},
        {"gr5595.bin", R_GFX2, 0x8000, 0x4000, "galaxy"}, {"gr5612.bin", R_GFX2, 0xC000, 0x4000, "galaxy"},
        {"5279", R_PROM, 0, 0x200, "astron"} } },
    { "galaxy", "galaxy", BD_SEGAH, 16, 29970, 0xFF, 0xFF, {
        {"gr5633.bin", R_CPU0, 0, 0x4000}, {"gr5634.bin", R_CPU0, 0x4000, 0x4000},
        {"gr5592.bin", R_BANK, 0, 0x4000}, {"gr5593.bin", R_BANK, 0x4000, 0x4000},
        {"5280", R_GFX1, 0, 0x800, "astron"}, {"5281", R_GFX1, 0x800, 0x800, "astron"},
        {"gr5594.bin", R_GFX2, 0, 0x4000}, {"gr5611.bin", R_GFX2, 0x4000, 0x4000},
        {"gr5595.bin", R_GFX2, 0x8000, 0x4000}, {"gr5612.bin", R_GFX2, 0xC000, 0x4000},
        {"5279", R_PROM, 0, 0x200, "astron"} } },
    { "cobraab", "cobraab", BD_SEGAH, 8, 29970, 0xFF, 0xFF, {
        {"ic-1.bin", R_CPU0, 0, 0x4000}, {"ic-2.bin", R_CPU0, 0x4000, 0x2000},
        {"ic-11.bin", R_GFX1, 0, 0x800}, {"ic-12.bin", R_GFX1, 0x800, 0x800},
        {"ic-7.bin", R_GFX2, 0, 0x2000}, {"ic-8.bin", R_GFX2, 0x8000, 0x2000},
        {"ic-13.bin", R_PROM, 0, 0x200} } },
    { "gpworld", "gpworld", BD_GPW, 0, 29970, 0xFF, 0xFF, {
        {"gpw_6162a.bin", R_CPU0, 0, 0x4000}, {"gpw_6163.bin", R_CPU0, 0x4000, 0x4000}, {"gpw_6164.bin", R_CPU0, 0x8000, 0x4000},
        {"gpw_6148.bin", R_GFX1, 0, 0x1000},
        {"gpw_6149.bin", R_SPR, 0x00000, 0x4000}, {"gpw_6151.bin", R_SPR, 0x04000, 0x4000}, {"gpw_6150.bin", R_SPR, 0x08000, 0x4000},
        {"gpw_6152.bin", R_SPR, 0x0C000, 0x4000}, {"gpw_6153.bin", R_SPR, 0x10000, 0x4000}, {"gpw_6155.bin", R_SPR, 0x14000, 0x4000},
        {"gpw_6154.bin", R_SPR, 0x18000, 0x4000}, {"gpw_6156.bin", R_SPR, 0x1C000, 0x4000}, {"gpw_6157.bin", R_SPR, 0x20000, 0x4000},
        {"gpw_6158.bin", R_SPR, 0x28000, 0x4000} } },
    /* Leland 1991 : 8088 + Sony LDP-1450 (liaison serie COM2), pas de graphismes */
    { "lair2", "lair2", BD_DL2, 0, 29970, 0xFF, 0xFF, { {"dl2_319.bin", R_CPU0, 0, 0x10000} } },
    { "ace91", "ace91", BD_DL2, 0, 29970, 0xFF, 0xFF, { {"ace91.bin", R_CPU0, 0, 0x10000} } },
    /* interrupteurs par defaut de la borne (banque 1 = 0xC7 : 3 vies, aides...) */
    { "cliff", "cliff", BD_CLIFF, -24, 29970, 0xFF, 0xC7, {
        {"cliff_u1.bin", R_CPU0, 0, 0x2000}, {"cliff_u2.bin", R_CPU0, 0x2000, 0x2000}, {"cliff_u3.bin", R_CPU0, 0x4000, 0x2000},
        {"cliff_u4.bin", R_CPU0, 0x6000, 0x2000}, {"cliff_u5.bin", R_CPU0, 0x8000, 0x2000} } },
    { "esh", "esh", BD_ESH, 0, 29970, 0xFF, 0xFF, {
        {"h8_is1.bin", R_CPU0, 0, 0x2000}, {"f8_is2.bin", R_CPU0, 0x2000, 0x2000},
        {"m3_a.bin", R_GFX1, 0, 0x1000}, {"l3_b.bin", R_GFX1, 0x1000, 0x1000}, {"k3_c.bin", R_GFX1, 0x2000, 0x1000},
        {"j1_rgb.bin", R_PROM, 0, 0x200} } },
    { "interstellar", "interstellar", BD_ISTL, 16, 29970, 0x00, 0x00, {
        {"rom2.top", R_CPU0, 0, 0x2000}, {"rom3.top", R_CPU0, 0x2000, 0x2000}, {"rom4.top", R_CPU0, 0x4000, 0x2000},
        {"rom5.top", R_CPU0, 0x6000, 0x2000}, {"rom6.top", R_CPU0, 0x8000, 0x2000},
        {"rom11.bot", R_CPU2, 0, 0x2000}, {"rom1.top", R_CPU1, 0, 0x2000},   /* son : ROM 0-1FFF, RAM 4000 -> 2000 */
        {"rom7.bot", R_GFX1, 0, 0x2000}, {"rom8.bot", R_GFX1, 0x2000, 0x2000}, {"rom9.bot", R_GFX1, 0x4000, 0x2000},
        {"red6b.bot", R_PROM, 0, 0x100}, {"green6c.bot", R_PROM, 0x100, 0x100}, {"blue6d.bot", R_PROM, 0x200, 0x100} } },
    /* DSW2 bit 7 = mode service (actif a 0) : doit rester a 1, sinon le jeu passe en test */
    { "bega", "bega", BD_BEGA, 8, 29970, 0xFF, (uint8_t)~0x38, {
        {"an05-3", R_CPU0, 0x4000, 0x2000}, {"an04-3", R_CPU0, 0x6000, 0x2000}, {"an03-3", R_CPU0, 0x8000, 0x2000},
        {"an02-3", R_CPU0, 0xA000, 0x2000}, {"an01", R_CPU0, 0xC000, 0x2000}, {"an00-3", R_CPU0, 0xE000, 0x2000},
        {"an06", R_CPU1, 0x800, 0x2000},
        {"an0c", R_GFX1, 0, 0x2000}, {"an0b", R_GFX1, 0x2000, 0x2000}, {"an0a", R_GFX1, 0x4000, 0x2000},
        {"an09", R_GFX2, 0, 0x2000}, {"an08", R_GFX2, 0x2000, 0x2000}, {"an07", R_GFX2, 0x4000, 0x2000} } },
    /* Road Blaster : DSW2 bit 0x20 = son de demo (1 = actif, verifie sur la console) */
    { "roadblaster", "roadblaster", BD_BEGA, 8, 29970, 0xFF, (uint8_t)~0x58, {
        {"01.bin", R_CPU0, 0xC000, 0x2000}, {"00.bin", R_CPU0, 0xE000, 0x2000}, {"02.bin", R_CPU1, 0x800, 0x2000},
        {"05-08.bin", R_GFX1, 0, 0x2000}, {"04-07.bin", R_GFX1, 0x2000, 0x2000}, {"03-06.bin", R_GFX1, 0x4000, 0x2000},
        } },   /* les deux jeux de motifs sont identiques : R_GFX2 = R_GFX1 */
    /* Gottlieb : sprites = 4 plans (fg3 = bit fort) ; R_CPU1 = 6502 donnees, R_CPU2 = 6502 voix */
    { "mach3", "mach3", BD_GTLB, 0, 29970, 0x48, 0xFF, {
        {"m3rom4.bin", R_CPU0, 0x6000, 0x2000}, {"m3rom3.bin", R_CPU0, 0x8000, 0x2000}, {"m3rom2.bin", R_CPU0, 0xA000, 0x2000},
        {"m3rom1.bin", R_CPU0, 0xC000, 0x2000}, {"m3rom0.bin", R_CPU0, 0xE000, 0x2000},
        {"m3drom1.bin", R_CPU1, 0, 0x1000}, {"m3yrom1.bin", R_CPU2, 0, 0x1000},
        {"mach3bg0.bin", R_GFX1, 0, 0x1000}, {"mach3bg1.bin", R_GFX1, 0x1000, 0x1000},
        {"mach3fg3.bin", R_SPR, 0, 0x2000}, {"mach3fg2.bin", R_SPR, 0x2000, 0x2000},
        {"mach3fg1.bin", R_SPR, 0x4000, 0x2000}, {"mach3fg0.bin", R_SPR, 0x6000, 0x2000} } },
    { "uvt", "uvt", BD_GTLB, 0, 29970, 0x00, 0xFF, {
        {"usvs.rm4", R_CPU0, 0x6000, 0x2000}, {"usvs.rm3", R_CPU0, 0x8000, 0x2000}, {"usvs.rm2", R_CPU0, 0xA000, 0x2000},
        {"usvs.rm1", R_CPU0, 0xC000, 0x2000}, {"usvs.rm0", R_CPU0, 0xE000, 0x2000},
        {"usvsdrom.1", R_CPU1, 0, 0x2000}, {"usvsyrom.1", R_CPU2, 0, 0x2000},
        {"usvs.bg0", R_GFX1, 0, 0x1000}, {"usvs.bg1", R_GFX1, 0x1000, 0x1000},
        {"usvs.fg3", R_SPR, 0, 0x4000}, {"usvs.fg2", R_SPR, 0x4000, 0x4000},
        {"usvs.fg1", R_SPR, 0x8000, 0x4000}, {"usvs.fg0", R_SPR, 0xC000, 0x4000} } },
    /* DSW A 0x7F : 110 s par piece, 1 piece 1 credit, 3 vies, son de demo */
    /* Konami Badlands (GX455) : 6809 1,536 MHz, LD-V1000, tuiles 64x32 4 bits, SN76496.
       0000 (inverse) : bits 1-0 vies (2/3/5/7) -> 0xFE = 3 vies ; 0800 (inverse) : monnayeurs A (bits 0-3) et B
       (bits 4-7) -> 0xFF = 1 piece 1 credit (lu dans le programme, E158/E16D) */
    { "badlands", "badlands", BD_BADL, 8, 29970, 0x7E, 0xFF,   /* DSW1 bit 7 a 0 = son de la demo */ {
        {"badlands.a13", R_CPU0, 0xC000, 0x2000}, {"badlands.a14", R_CPU0, 0xE000, 0x2000},
        {"badlands.c8", R_GFX1, 0, 0x2000}, {"badlands.c4", R_PROM, 0, 0x20} } },
    /* Atari Firefox (1984) : 6809 + 6502 son (4 POKEY, RIOT), Philips VP-931.
       R_CPU0 : 0000-FFFF = espace du 6809, puis banques 0-3 (10000) et 16-23 (14000) */
    { "firefox", "firefox", BD_FFOX, 0, 29970, 0x00, 0x00, {
        {"136026.209", R_CPU0, 0x4000, 0x4000}, {"136026.210", R_CPU0, 0x8000, 0x4000}, {"136026.211", R_CPU0, 0xC000, 0x4000},
        {"136026.201", R_CPU0, 0x10000, 0x4000}, {"136026.205", R_CPU0, 0x14000, 0x4000},
        {"136026.127", R_CPU0, 0x18000, 0x2000},                 /* banques 20-21 (22-23 = meme ROM) */
        {"136026.128", R_CPU1, 0x1000, 0x2000}, {"136026.214", R_CPU1, 0x3000, 0x4000},   /* 6502 8000-BFFF / C000-FFFF */
        {"136026.125", R_GFX1, 0, 0x2000},
        {"136026.124", R_SPR, 0x00000, 0x4000}, {"136026.123", R_SPR, 0x04000, 0x4000}, {"136026.118", R_SPR, 0x08000, 0x4000},
        {"136026.122", R_SPR, 0x0C000, 0x4000}, {"136026.117", R_SPR, 0x10000, 0x4000}, {"136026.121", R_SPR, 0x14000, 0x4000},
        {"136026.116", R_SPR, 0x18000, 0x4000}, {"136026.120", R_SPR, 0x1C000, 0x4000}, {"136026.115", R_SPR, 0x20000, 0x4000},
        {"136026.119", R_SPR, 0x24000, 0x4000} } },
    /* Simutrek Cube Quest (1983) : cubeqst.c (68000 + 3 processeurs en tranches de bits) */
    { "cubeqst", "cubeqst", BD_CUBE, 0, 29970, 0, 0, { {0} } },
    { "tq", "tq", BD_TQ, 0, 29970, 0x7F, 0xFF, {
        {"tq_u33.bin", R_CPU0, 0x0000, 0x8000}, {"tq_u1.bin", R_CPU0, 0xC000, 0x2000} } },
};
#define NBGAMES (int)(sizeof(bgames) / sizeof(bgames[0]))

static const struct { const char *alias, *id; } aliases[] = {
    { "superdq", "sdq" }, { "astronp", "astron" }, { "sblazer", "blazer" }, { "sblazerp", "blazer" },
    { "galaxyr", "galaxy" }, { "cliffhgr", "cliff" }, { "cobraseg", "cobraab" }, { "istellar", "interstellar" },
    { "begas", "bega" }, { "rblaster", "roadblaster" },
    { "dl2", "lair2" }, { "mach_3", "mach3" }, { "mach 3", "mach3" }, { "usvsthem", "uvt" }, { "usvs", "uvt" }, { "us vs. them", "uvt" }, { "thayer", "tq" }, { "cubequest", "cubeqst" }, { "cube quest", "cubeqst" }, { "kbadlands", "badlands" }, { "firefoxa", "firefox" }, { "thayers", "tq" }, { "lair2_319", "lair2" }, { "spaceace91", "ace91" }, { "sa91", "ace91" },
};

/* ------------------------------------------------------------------ */
/* Etat                                                                */
/* ------------------------------------------------------------------ */
static const bgame_t *bg;
static uint8_t *rg[R_COUNT];
static int      ow = 256;
static uint16_t pal565[512];        /* 256-511 : couleurs directes (texte Sega : RGB 3-3-2 de la PROM) */
static uint8_t  pal_opaque[512];
bool cqst_start(const char *bios_dir, char *err, int errlen);   /* cubeqst.c */
void cqst_input(int ri, bool down);
void cqst_field(int32_t *frame, uint8_t *playing);
void cqst_draw(uint16_t *fb);
void cqst_slow(uint32_t cyc, uint32_t t0);
bool cqst_music(void);
int cqst_lane(void);
void cqst_tick(void);
bool cqst_fast(void);
void cqst_mix(int16_t *buf, int n);
static bool vbi_raw;                  /* video avec les lignes techniques du disque (voir vbi_zoom) */
static uint16_t *fbp;               /* ecran 320x240 : on dessine directement dedans */
static int16_t  xs0[360], xs1[360]; /* colonne de superposition -> colonnes ecran [xs0, xs1) */
static bool     flip;               /* ecran retourne (Road Blaster) */
static int      ov_dy;              /* recentrage vertical (lignes de superposition), en plus de bg->yoff */
static int      ov_dx;              /* recentrage horizontal (pixels ecran) */
static bool     vstretch;          /* Cobra Command : 224 lignes -> 240 */
static bool     vsq256;            /* GP World : superposition 360x256 etiree sur toute l'image (comme Hypseus) */
static int      hud_ox, hud_oy;     /* decalage de la tuile en cours (scores ramenes dans les coins) */
static inline void put(int x, int y, uint16_t c)
{
    if (flip) x = 255 - x;                          /* Road Blaster : image en miroir */
    x += hud_ox;
    int sy = y - bg->yoff - ov_dy + hud_oy;
    if (vstretch) {                                 /* Cobra : lignes 16-239 (224 utiles) etirees sur 240 */
        sy = y - 16;
        if ((unsigned)sy >= 224u || (unsigned)x >= (unsigned)ow || !pal_opaque[c]) return;
        uint16_t col = pal565[c];
        for (int r = sy * 240 / 224, r1 = (sy + 1) * 240 / 224; r < r1; r++) {
            uint16_t *d = fbp + r * 320;
            for (int sx = xs0[x]; sx < xs1[x]; sx++) d[sx] = col;
        }
        return;
    }
    if (vsq256) {                                   /* 256 lignes -> 240 : 1 ligne sur 16 sautee */
        int r0 = y * 15 / 16;
        if (r0 == (y + 1) * 15 / 16) return;
        sy = r0;
    }
    if ((unsigned)sy >= 240u || (unsigned)x >= (unsigned)ow || !pal_opaque[c]) return;
    uint16_t col = pal565[c], *d = fbp + sy * 320;
    int b0 = xs0[x], e = xs1[x];
    if (hud_ox && e - b0 > 2) {                     /* texte ramene au bord : pas d'etirement des colonnes du bord (trait) */
        if (x == 0) b0 = e - 2; else e = b0 + 2;
    }
    for (int sx = b0; sx < e; sx++) d[sx] = col;
}
/* Scores / vies / credits ramenes dans les coins de l'ecran (demande de l'utilisateur) :
 * lignes de tuiles du haut (ecran < 48) et du bas (ecran >= 184) ; dans ces lignes, un groupe de tuiles
 * entierement a gauche du milieu va au bord gauche, entierement a droite au bord droit (un texte a cheval
 * sur le milieu ne bouge pas) ; la ligne la plus haute va en haut de l'ecran, la plus basse en bas.
 * Les decalages ne peuvent que diminuer (pas de saut quand un texte clignote ou change). */
static bool   hud_on;
static int    hud_top_lim = 48;     /* bande du haut : rangees finissant avant cette ligne (SDQ 40 : le gros chiffre du score reste entier) */
static int8_t (*hud_tdx)[36], hud_tdy[32];   /* hud_tdx alloue seulement pour les jeux concernes (memoire Singe) */
static int    hud_sh[6];                 /* haut-gauche, haut-droite, bas-gauche, bas-droite, haut, bas (9999 = pas encore) */
static void hud_plan(int nrows, int ncols, bool (*blank)(int tx, int ty))
{
    memset(hud_tdy, 0, sizeof(hud_tdy));
    if (!hud_on || !hud_tdx) return;
    memset(hud_tdx, 0, 32 * 36);
    int8_t side[32][36];                         /* -1 gauche, 1 droite, 0 fixe */
    int minl[2] = { 999, 999 }, maxr[2] = { -1, -1 }, top = 999, bot = -999;
    for (int ty = 0; ty < nrows; ty++) {
        int sy = ty * 8 - bg->yoff - ov_dy;
        bool band = (sy + 8 <= hud_top_lim && sy > -4) || (sy >= 184 && sy < 236);   /* lignes coupees au bord comprises (ramenees dedans) ;
                                                                              pas celles dont 4 points ou moins depassent (SDQ : rangee 29) */
        memset(side[ty], 0, sizeof(side[ty]));
        if (!band) continue;
        int h = sy >= 120;                              /* 0 = bande du haut, 1 = bande du bas */
        bool any = false;
        for (int c = 0; c < ncols;) {
            if (blank(c, ty)) { c++; continue; }
            int st = c, e = c;                          /* groupe : tuiles pleines separees d'au plus 1 vide */
            while (e + 1 < ncols && (!blank(e + 1, ty) || (e + 2 < ncols && !blank(e + 2, ty)))) e++;
            int sd = (st + e + 1) - ncols;              /* position du centre du groupe (demi-tuiles) */
            sd = sd < -3 ? -1 : sd > 3 ? 1 : 0;         /* centre a moins d'1,5 tuile du milieu : ne bouge pas */
            for (int k = st; k <= e; k++) side[ty][k] = (int8_t)sd;
            if (sd < 0 && st < minl[h]) minl[h] = st;
            if (sd > 0 && e > maxr[h]) maxr[h] = e;
            any = true; c = e + 1;
        }
        if (any) { if (!h) { if (sy < top) top = sy; } else if (sy > bot) bot = sy; }
    }
    /* cibles en points de superposition : 3 points ecran du bord */
    int ox_l = (3 - ov_dx) * ow / 320, ox_r = (317 - ov_dx) * ow / 320;
    if (ox_l < 0) ox_l = 0;
    if (ox_r > ncols * 8) ox_r = ncols * 8;
    for (int h = 0; h < 2; h++) {
        int *L = &hud_sh[h * 2], *R = &hud_sh[h * 2 + 1];
        if (minl[h] < 999) { int d = ox_l - minl[h] * 8; if (d > 0) d = 0; if (*L == 9999 || d > *L) *L = d; }
        if (maxr[h] >= 0) { int d = ox_r - (maxr[h] + 1) * 8; if (d < 0) d = 0; if (*R == 9999 || d < *R) *R = d; }
    }
    /* bandes du haut / du bas collees au bord de l'ecran (2 points), recalculees a chaque image : avant, le
       decalage le plus prudent deja vu restait pour toujours (SDQ : un texte de la demo pres du bas
       bloquait vies et credits a 25 points du bord en partie) */
    if (top < 999) hud_sh[4] = 2 - top;
    if (bot > -999) hud_sh[5] = 238 - (bot + 8);
    for (int ty = 0; ty < nrows; ty++) {
        int sy = ty * 8 - bg->yoff - ov_dy;
        if (!((sy + 8 <= hud_top_lim && sy > -4) || (sy >= 184 && sy < 236))) continue;
        int h = sy >= 120, v = hud_sh[4 + h], l = hud_sh[h * 2], r = hud_sh[h * 2 + 1];
        hud_tdy[ty] = (int8_t)(v == 9999 ? 0 : v);
        for (int c = 0; c < ncols; c++)
            hud_tdx[ty][c] = (int8_t)(side[ty][c] < 0 ? (l == 9999 ? 0 : l) : side[ty][c] > 0 ? (r == 9999 ? 0 : r) : 0);
    }
}
static inline void hud_tile(int tx, int ty) { hud_ox = hud_tdx ? hud_tdx[ty][tx] : 0; hud_oy = hud_tdy[ty]; }

static z80      zc[3];              /* [0] jeu, [1] 2e Z80 (Interstellar : lecteur), [2] son */
static m6502    mc, ms;             /* Data East : jeu, son */
static m6809    bc;                 /* Konami Badlands, Atari Firefox */
static pokey_t  pk[4];              /* Firefox */
static sn_t     sn[2];
static i86      ic;                 /* Dragon's Lair II : 8088 */
static uint16_t ee_mem[256];        /* EEPROM serie (16 bits par mot) */
static ay_t     ay[2];

typedef struct {
    /* lecteur (commun) */
    int32_t  frame;
    uint8_t  playing, audio1, audio2;
    uint32_t spd_acc;
    uint8_t  spd_num, spd_den;
    /* LD-V1000 */
    uint8_t  ldv_out, ldv_stk[10], ldv_nstk, dig[5], ndig;
    uint8_t  autostop_on; int32_t autostop;
    uint8_t  in_latch, out_latch;
    /* file de reponses (VIP9500SG / LDP-1000) */
    uint8_t  q[32], qh, qt;
    uint8_t  cmd_mode, txt_mode, searching, qdelay;
    char     fbuf[8]; uint8_t nfb;
    int32_t  rep_start, rep_end, rep_count; uint8_t repeating;
    /* 8251 / 6850 */
    uint8_t  uart_mode_next, tx_en, rx_en, acia_st, acia_last, acia_ctl;
    /* divers carte */
    uint8_t  in[4], dip[2];
    uint8_t  nmi_en, color_bank, io, bank, ld_visible, pal_hi, bgctl, vblank;
    uint8_t  latch1, latch2, nmi2_armed, coin_armed, snd_latch;
    uint8_t  coin_t, coin_q;
    uint32_t field_acc, fields;
    uint8_t  blink;
    /* Cliff Hanger : TMS9128 + PR-8210 */
    uint8_t  vdp_reg[8], vdp_latch, vdp_flag, vdp_st, vdp_rbuf, cbank, tones;
    uint16_t vdp_addr;
    uint32_t pr_last_cyc; uint16_t pr_bits, pr_old; uint8_t pr_n, pr_seek, pr_nd; char pr_dig[6];
    uint8_t  frame_str[5]; uint8_t frame_valid; uint32_t tone_ph[2];
    uint8_t  transp_req, transp;   /* Cliff : video visible sous le fond (demande a chaque NMI) */
    /* Dragon's Lair II : interruptions, UART COM2, EEPROM, haut-parleur PC */
    uint8_t  irq_vec_pend;          /* bit0 = minuterie (0x1C), bit1 = serie (0x0B) */
    uint8_t  ser_ier;
    uint32_t tmr_acc;
    uint8_t  bank1;
    uint8_t  ee_clk, ee_op, ee_phase, ee_cnt; uint16_t ee_sr, ee_addr;
    uint8_t  pit_ctl, pit_lsb_next, port61; uint16_t pit_div;
    uint8_t  steer, steer_t, gear, pedal_sel, accel, brake; int8_t steer_dir;
    /* son */
    uint8_t  snd_nmi_armed, beep, sfx_kind; uint16_t sfx_len, sfx_pos; uint32_t sfx_phase, sfx_rng; int32_t sfx_lp;
} bstate_t;
static bstate_t b;
volatile uint8_t gt_sw_log[64] __attribute__((used)); volatile uint32_t gt_sw_pos __attribute__((used));
volatile uint32_t brd_cmd_log[128] __attribute__((used)); volatile uint32_t brd_cmd_pos __attribute__((used));   /* journal lu par la sonde */

/* ------------------------------------------------------------------ */
/* Lecteur : avance du disque                                          */
/* ------------------------------------------------------------------ */
static void disc_field(void)
{
    if (!b.playing) return;
    b.spd_acc += bg->disc_milli * (b.spd_num ? b.spd_num : 1);
    uint32_t den = 59940u * (b.spd_den ? b.spd_den : 1);
    while (b.spd_acc >= den) { b.frame++; b.spd_acc -= den; }
    if ((b.ldv_out & 0x7F) == 0x54 && b.autostop_on && b.frame >= b.autostop) {  /* LD-V1000 auto-stop */
        b.playing = 0; b.autostop_on = 0; b.ldv_out = (uint8_t)((b.ldv_out & 0x80) | 0x65);
    }
}

/* ------------------------------------------------------------------ */
/* LD-V1000 (meme logique que rom_lair.c)                              */
/* ------------------------------------------------------------------ */
static int32_t ldv_number(void) { int32_t n = 0; for (int i = 0; i < 5; i++) n = n * 10 + b.dig[i]; return n; }
static void ldv_clear(void) { b.ndig = 0; memset(b.dig, 0, sizeof(b.dig)); }
static uint8_t ldv_read(void)
{
    if (b.ldv_nstk) return b.ldv_stk[--b.ldv_nstk];
    return b.ldv_out;
}
#ifdef BRD_TRACE
#define TR(...) printf(__VA_ARGS__)
#else
#define TR(...) ((void)0)
#endif
static uint8_t ldv_prev = 0xFF;
static void ldv_write(uint8_t v)
{
    /* le LD-V1000 lit l'octet a chaque trame : un code qui reste le meme = touche maintenue */
    /* Badlands (Konami) : un octet par trame = une touche (chiffre repete ecrit 2 fois de suite, ex. 3223 -> 4F 8F 8F 4F) */
    if (v == ldv_prev && !(bg->board == BD_BADL && v != 0xFF)) return;
    ldv_prev = v;
    if (v != 0xFF) brd_cmd_log[brd_cmd_pos++ & 127] = ((uint32_t)v << 24) | ((uint32_t)(b.fields & 0xFF) << 16) | ((uint32_t)b.frame & 0xFFFF);
    TR("[%u] ldv %02X st %02X frame %ld\n", (unsigned)b.fields, v, b.ldv_out, (long)b.frame);
    if (bg->board == BD_BADL) {          /* Konami : codes envoyes a la suite, sans "no entry" entre eux */
        if (v == 0xFF) return;
        b.ldv_out |= 0x80;
    } else {
        if (!(b.ldv_out & 0x80)) { if (v == 0xFF) b.ldv_out |= 0x80; return; }
    }
    if (bg->board != BD_BADL) b.ldv_out &= 0x7F;     /* Badlands : toujours pret, meme pendant les chiffres (sinon il rejoue le passage) */
    static const uint8_t digcode[10] = { 0x3F, 0x0F, 0x8F, 0x4F, 0x2F, 0xAF, 0x6F, 0x1F, 0x9F, 0x5F };
    for (int d = 0; d < 10; d++)
        if (v == digcode[d]) { memmove(b.dig, b.dig + 1, 4); b.dig[4] = (uint8_t)d; if (b.ndig < 5) b.ndig++; return; }
    switch (v) {
    case 0xBF: ldv_clear(); break;
    case 0xF4: if (b.ndig) { b.audio1 = b.dig[4] & 1; ldv_clear(); } else b.audio1 = !b.audio1; break;
    case 0xFC: if (b.ndig) { b.audio2 = b.dig[4] & 1; ldv_clear(); } else b.audio2 = !b.audio2; break;
    case 0xA0: b.playing = 0; break;
    case 0xA1: case 0xA2: case 0xA3: case 0xA4: case 0xA5: case 0xA6: case 0xA7: {
        static const uint8_t num[7] = { 1, 1, 1, 2, 3, 4, 5 }, den[7] = { 4, 2, 1, 1, 1, 1, 1 };
        b.spd_num = num[v - 0xA1]; b.spd_den = den[v - 0xA1];
        if (!b.playing && v != 0xA0) b.playing = 1;
        break;
    }
    case 0xF9: b.ldv_out = 0x7C; break;
    case 0xF3: b.autostop = ldv_number(); b.autostop_on = 1; ldv_clear(); b.playing = 1; b.ldv_out = 0x54; break;
    case 0xFD: b.playing = 1; b.spd_num = b.spd_den = 1; b.ldv_out = 0x64; break;
    case 0xFB: case 0xFE: b.playing = 0; b.ldv_out = 0x65; break;
    case 0xF7: b.frame = ldv_number(); b.playing = 0; b.spd_acc = 0; b.autostop_on = 0; b.ldv_out = 0x50; ldv_clear(); break;  /* recherche (finie au "no entry" suivant) */
    case 0xC2: {
        int32_t f = b.frame; uint8_t d[5];
        for (int i = 4; i >= 0; i--) { d[i] = (uint8_t)('0' + f % 10); f /= 10; }
        for (int i = 4; i >= 0; i--) if (b.ldv_nstk < 10) b.ldv_stk[b.ldv_nstk++] = d[i];
        break;
    }
    case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7: case 0xB8: case 0xB9: case 0xBA:
        b.frame += 10 * (v & 0x0F) + 1; break;
    case 0xFF: b.ldv_out |= 0x80; break;
    default: break;
    }
    if (bg->board == BD_BADL) b.ldv_out |= 0x80;   /* toujours pret (recherche immediate : 0xD0) */
}

/* ------------------------------------------------------------------ */
/* File de reponses (lecteurs serie)                                    */
/* ------------------------------------------------------------------ */
static void qput(uint8_t v) { uint8_t n = (uint8_t)((b.qt + 1) & 31); if (n != b.qh) { b.q[b.qt] = v; b.qt = n; } }
static bool qready(void) { return b.qh != b.qt && !b.qdelay; }
static uint8_t qget(void) { if (b.qh == b.qt) return 0; uint8_t v = b.q[b.qh]; b.qh = (uint8_t)((b.qh + 1) & 31); return v; }
static int32_t fbuf_num(void) { int32_t n = 0; for (int i = 0; i < b.nfb; i++) n = n * 10 + (b.fbuf[i] - '0'); b.nfb = 0; return n; }

/* Hitachi VIP9500SG */
static void vip_write(uint8_t v)
{
    b.qdelay = 3;                              /* reponse ~6 ms plus tard (liaison serie + lecteur) */
    TR("[%u] vip %02X frame %ld\n", (unsigned)b.fields, v, (long)b.frame);
    if (v >= 0x30 && v <= 0x39) { if (b.nfb < 6) b.fbuf[b.nfb++] = (char)v; return; }
    switch (v) {
    case 0x25: case 0x53: b.playing = 1; qput(v == 0x25 ? 0xA5 : 0xD3); break;
    case 0x29: b.playing = 0; qput(0xA9); break;
    case 0x2B: b.cmd_mode = 1; b.nfb = 0; break;             /* search */
    case 0x46: b.cmd_mode = 2; b.nfb = 0; break;             /* skip forward */
    case 0x2F: qput(0xAF); break;
    case 0x41:
        if (b.cmd_mode == 1) { b.frame = fbuf_num(); b.playing = 0; b.spd_acc = 0; b.searching = 1; }
        else if (b.cmd_mode == 2) { b.frame += fbuf_num(); qput(0x41); qput(0xC6); }
        b.cmd_mode = 0;
        break;
    case 0x4C: qput(0xCC); break;
    case 0x4D: qput(0xCD); break;
    case 0x68: qput(0xE8); break;
    case 0x6B: qput(0x6B); qput((uint8_t)(b.frame >> 8)); qput((uint8_t)b.frame); break;
    case 0x6E: qput(0xEE); break;
    default: break;
    }
}
static void vip_think(void)
{
    if (b.qdelay) { b.qdelay--; return; }
    if (b.searching) { b.searching = 0; qput(0x41); qput(0xB0); }
}

/* Sony LDP-1000 */
static char ldp_txt[3][21], ldp_tbuf[24]; static uint8_t ldp_tn, ldp_tline, ldp_tx, ldp_ty, ldp_ton = 1, ldp_hide; static uint16_t ldp_txy;
static void ldp_write(uint8_t v)
{
    if (v != 0x60 && !b.txt_mode) brd_cmd_log[brd_cmd_pos++ & 127] = ((uint32_t)v << 24) | ((uint32_t)(b.fields & 0xFF) << 16) | ((uint32_t)b.frame & 0xFFFF);
    TR("[%u] ldp %02X frame %ld\n", (unsigned)b.fields, v, (long)b.frame);
    /* texte incruste du LDP-1450 (comme Hypseus) : 80 00 x y mode = position ; 80 01 ligne texte... 1A ;
       80 02 n = fenetre ; 81 / 82 = texte affiche / cache. Pas d'acquittement. */
    if (b.txt_mode == 1) {                  /* octet qui suit 0x80 */
        b.txt_mode = v == 0x00 ? 2 : v == 0x01 ? 5 : v == 0x02 ? 6 : 0;
        if (b.txt_mode) { ldp_tn = 0; ldp_tline = 0xFF; return; }
    } else if (b.txt_mode >= 2 && b.txt_mode <= 4) {
        if (b.txt_mode == 2) ldp_tx = v; else if (b.txt_mode == 3) ldp_ty = v;
        b.txt_mode = b.txt_mode == 4 ? 0 : (uint8_t)(b.txt_mode + 1);
        return;
    } else if (b.txt_mode == 6) { b.txt_mode = 0; return; }
    else if (b.txt_mode == 5) {
        if (ldp_tline == 0xFF && (v == 0x00 || v == 0x0A || v == 0x14)) { ldp_tline = (uint8_t)(v / 10); return; }
        if (v != 0x1A) { if ((v >= 0x20 || v == 0x13) && ldp_tn < 20) ldp_tbuf[ldp_tn++] = (char)(v == 0x13 ? ' ' : v); return; }
        ldp_tbuf[ldp_tn] = 0;
        int sp = 0;
        for (int i = 0; i < ldp_tn; i++) sp += ldp_tbuf[i] == ' ';
        if (sp > 15 || ldp_tn == 0) memset(ldp_txt, 0, sizeof(ldp_txt));      /* ligne d'espaces : tout effacer */
        else { int l = ldp_tline == 0xFF ? 0 : ldp_tline; memcpy(ldp_txt[l], ldp_tbuf, (size_t)ldp_tn + 1); ldp_txy = (uint16_t)(ldp_tx | (ldp_ty << 8)); }
        /* en partie le jeu ecrit aussi les actions a faire : cache apres START, reaffiche aux textes de pieces / fin */
        if (strstr(ldp_tbuf, "COIN") || strstr(ldp_tbuf, "CREDIT") || strstr(ldp_tbuf, "OVER")) ldp_hide = 0;
        b.txt_mode = 0;
        return;
    }
    if (v >= 0x30 && v <= 0x39) { if (b.nfb < 6) b.fbuf[b.nfb++] = (char)v; qput(0x0A); return; }
    switch (v) {
    case 0x80: b.txt_mode = 1; break;
    case 0x81: ldp_ton = 1; break;
    case 0x82: ldp_ton = 0; break;
    case 0x24: break;   /* envoye a l'initialisation et jamais annule (meme en partie) : ne coupe pas le son */
    case 0x25: b.audio1 = b.audio2 = 1; break;
    case 0x46: b.audio1 = 1; qput(0x0A); break;
    case 0x47: b.audio1 = 0; qput(0x0A); break;
    case 0x48: b.audio2 = 1; qput(0x0A); break;
    case 0x49: b.audio2 = 0; qput(0x0A); break;
    case 0x27: case 0x28: case 0x29: case 0x55: case 0x62: case 0x6E: break;
    case 0x3A: b.playing = 1; qput(0x0A); break;
    case 0x4F: b.playing = 0; qput(0x0A); break;
    case 0x43: b.cmd_mode = 1; b.nfb = 0; qput(0x0A); break;
    case 0x44: b.cmd_mode = 2; b.nfb = 0; qput(0x0A); break;
    case 0x56: b.nfb = 0; b.cmd_mode = 0; qput(0x0A); break;
    case 0x40:
        qput(0x0A);
        if (b.cmd_mode == 1) {               /* search : termine tout de suite */
            b.frame = fbuf_num(); b.playing = 0; b.spd_acc = 0; b.cmd_mode = 0;
            /* Road Blaster envoie REPEAT juste apres l'ACK de la recherche : la fin de recherche (01) doit
               arriver avant, sinon le jeu la prend pour la fin du REPEAT -> scene coupee apres 4 images,
               ecran blanc "STAGE n" suivant (etapes "au hasard"). */
            if (bg->board == BD_BEGA) qput(0x01); else b.searching = 1;
        } else if (b.cmd_mode == 2) {        /* repeat : fin, puis nombre de passages */
            b.rep_end = fbuf_num(); b.rep_start = b.frame; b.cmd_mode = 3;
        } else if (b.cmd_mode == 3) {
            int32_t n = b.nfb ? fbuf_num() : 1;
            b.rep_count = n == 0 ? -1 : n;
            b.repeating = 1; b.playing = 1; b.cmd_mode = 0;
        }
        break;
    case 0x60: {
        int32_t f = b.frame; char d[5];
        for (int i = 4; i >= 0; i--) { d[i] = (char)('0' + f % 10); f /= 10; }
        for (int i = 0; i < 5; i++) qput((uint8_t)d[i]);
        break;
    }
    case 0x67: qput(0x80); qput(0x00); qput(0x10); qput(0x00); qput(b.playing ? 0x01 : 0x20); break;
    default: qput(0x0A); break;
    }
}
static void ldp_field(void)
{
    if (b.searching) { b.searching = 0; qput(0x01); }
    if (b.repeating && b.frame >= b.rep_end) {
        if (b.rep_count > 0) b.rep_count--;
        if (b.rep_count != 0) { b.frame = b.rep_start; b.spd_acc = 0; b.playing = 1; }
        else { b.playing = 0; b.repeating = 0; }
        qput(0x01);
    }
}

/* ------------------------------------------------------------------ */
/* Palettes                                                            */
/* ------------------------------------------------------------------ */
static inline uint16_t rgb565(int r, int g, int bl)
{
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (bl > 255) bl = 255;
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (bl >> 3));
}
static int w4(int v) { return ((v & 8) ? 0x8F : 0) + ((v & 4) ? 0x43 : 0) + ((v & 2) ? 0x1F : 0) + ((v & 1) ? 0x0E : 0); }
static int w3(int b0, int b1, int b2) { return (b0 ? 0x21 : 0) + (b1 ? 0x47 : 0) + (b2 ? 0x97 : 0); }

static void sdq_palette(void)
{
    const uint8_t *p = rg[R_PROM];
    for (int i = 0; i < 32; i++) {
        uint8_t c = p[i];
        int r = w3((c >> 5) & 1, (c >> 6) & 1, (c >> 7) & 1);
        int g = w3((c >> 2) & 1, (c >> 3) & 1, (c >> 4) & 1);
        int bl = ((c >> 0) & 1 ? 0x51 : 0) + ((c >> 1) & 1 ? 0xAE : 0);
        pal565[i + 1] = rgb565(r, g, bl);
        pal_opaque[i + 1] = 1;
    }
}

/* Sega : couleur 12 bits en RAM (E000) */
static void sega_color(int i)
{
    uint8_t lo = rg[R_CPU0][0xE000 + 2 * i], hi = rg[R_CPU0][0xE001 + 2 * i];
    pal565[i] = rgb565(w4(lo & 15), w4(lo >> 4), w4(hi & 15));
    pal_opaque[i] = (uint8_t)(i != 0);
}

static void esh_palette(void)
{
    for (int i = 0; i < 256; i++) {
        uint8_t c = rg[R_PROM][0x100 + i];
        int r = w3(c & 1, (c >> 1) & 1, (c >> 2) & 1);
        int g = ((c >> 3) & 1 ? 0x47 : 0) + ((c >> 4) & 1 ? 0x97 : 0);
        int bl = ((c >> 5) & 1 ? 0x47 : 0) + ((c >> 6) & 1 ? 0x97 : 0);
        pal565[i] = rgb565(r, g, bl);
        pal_opaque[i] = (uint8_t)(r || g || bl);      /* noir = transparent */
    }
}

static void istl_palette(void)
{
    for (int i = 0; i < 256; i++) {
        pal565[i] = rgb565(w4(rg[R_PROM][i] & 15), w4(rg[R_PROM][0x100 + i] & 15), w4(rg[R_PROM][0x200 + i] & 15));
        pal_opaque[i] = 1;
    }
}
static void istl_bg(uint8_t v)
{
    pal565[0] = rgb565(w3(v & 1, (v >> 1) & 1, (v >> 2) & 1), w3((v >> 3) & 1, (v >> 4) & 1, (v >> 5) & 1),
                       ((v >> 6) & 1 ? 0x47 : 0) + ((v >> 7) & 1 ? 0x97 : 0));
}

static void bega_color(int i, uint8_t v)
{
    v = (uint8_t)~v;
    pal565[i] = rgb565(w3(v & 1, (v >> 1) & 1, (v >> 2) & 1), w3((v >> 3) & 1, (v >> 4) & 1, (v >> 5) & 1),
                       ((v >> 6) & 1 ? 0x47 : 0) + ((v >> 7) & 1 ? 0x97 : 0));
    pal_opaque[i] = 1;
}

/* ------------------------------------------------------------------ */
/* Bus : Super Don Quix-ote                                             */
/* ------------------------------------------------------------------ */
static uint8_t sdq_rd(void *u, uint16_t a) { (void)u; return rg[R_CPU0][a]; }
static void sdq_wr(void *u, uint16_t a, uint8_t v) { (void)u; if (a >= 0x4000) rg[R_CPU0][a] = v; }
static uint8_t sdq_in(z80 *z, uint8_t p)
{
    (void)z;
    switch (p) {
    case 0x00: return b.in[0];
    case 0x01: return b.in[1];
    case 0x02: return b.dip[0];
    case 0x03: return b.dip[1];
    case 0x04: return b.in_latch;
    default:   return 0xFF;
    }
}
static void sdq_out(z80 *z, uint8_t p, uint8_t v)
{
    (void)z;
    switch (p) {
    case 0x00: b.out_latch = v; break;
    case 0x04: sn_write(&sn[0], v); break;
    case 0x08:
        b.io = v;
        b.color_bank = (v & 2) ? 1 : 0;
        if (v & 0x40) zc[0].int_pending = false;   /* acquittement de l'IRQ */
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ */
/* Bus : Sega (Astron Belt, Star Blazer, Galaxy Ranger, Cobra Command)  */
/* ------------------------------------------------------------------ */
static void sega_sfx(uint8_t v);
static void gpw_sfx(uint8_t k);
static uint8_t uart_status(void)
{
    return (uint8_t)((b.tx_en ? 0x01 : 0) | ((b.rx_en && qready()) ? 0x02 : 0) | 0x04);
}
static uint8_t sega_rd(void *u, uint16_t a)
{
    (void)u;
    if (a < 0x8000) return rg[R_CPU0][a];
    if (a < 0xC000) return rg[R_BANK] ? rg[R_BANK][(a - 0x8000) + 0x4000u * b.bank] : 0xFF;
    if (a >= 0xC800 && a < 0xD000) {
        if (bg->board == BD_SEGAH) { if (a & 1) return uart_status(); uint8_t v = qget(); TR("  vip-> %02X pc=%04X\n", v, zc[0].pc); return v; }
        return b.in_latch;
    }
    switch (a) {
    case 0xD000: return b.dip[0];
    case 0xD001: return b.dip[1];
    case 0xD002: return b.in[0];
    case 0xD003: return b.in[1];
    default: break;
    }
    return rg[R_CPU0][a];
}
static void sega_wr(void *u, uint16_t a, uint8_t v)
{
    (void)u;
    if (a < 0xC000) return;
    if (a >= 0xC800 && a < 0xD000) {
        if (bg->board == BD_SEGAH) {
            if (!(a & 1)) vip_write(v);
            else if (b.uart_mode_next) b.uart_mode_next = 0;            /* octet de mode */
            else { b.tx_en = v & 1; b.rx_en = (v >> 2) & 1; if (v & 0x40) b.uart_mode_next = 1; }
        } else { TR("  wr C8xx=%02X pc=%04X\n", v, zc[0].pc); b.out_latch = v; }
        return;
    }
    if (a == 0xD801) { b.nmi_en = (v >> 6) & 1; b.color_bank = (v >> 5) & 1; }
    /* D800 : ordres a la carte son (echantillons non fournis) : pas de bruitage invente */
    if (a == 0xD800) {
        static uint8_t lastv = 0xFF;
        if (v != lastv) {
            lastv = v;
            brd_cmd_log[brd_cmd_pos++ & 127] = ((uint32_t)v << 24) | 0xD800u;
            /* Star Blazer : 0xFB = tir (verifie sur la console) -> bruit court synthetise */
            if (!strcmp(bg->id, "blazer")) { if (v == 0xFB) sega_sfx(v); }
            else if (!strncmp(bg->id, "astron", 6) || !strncmp(bg->id, "galaxy", 6)) {
                /* comme les echantillons d'Hypseus : quartet bas B = tir, A = tir ennemi, 8/9 = ennemis
                   (Galaxy Ranger), C-F = alarmes ; 0 = moteur (non joue) */
                /* declenche seulement quand le quartet bas change (Galaxy Ranger reecrit sans cesse ses ordres en
                   changeant les bits hauts -> bruit continu des la piece) ; 8/9 (ennemis) non synthetises */
                static uint8_t lastk = 0;
                uint8_t k = v & 15;
                if (k != lastk && k >= 0xA) sega_sfx(v);
                lastk = k;
            }
        }
    }
    if (a >= 0xF400 && a < 0xF800) a = (uint16_t)(a - 0x400);           /* RAM texte : miroir */
    rg[R_CPU0][a] = v;
    if (a >= 0xE000 && a < 0xE200) sega_color((a - 0xE000) >> 1);
}
static uint8_t sega_in(z80 *z, uint8_t p) { (void)z; (void)p; return 0xFF; }
static void sega_out(z80 *z, uint8_t p, uint8_t v) { (void)z; if (p <= 1) b.bank = v & 1; }

/* ------------------------------------------------------------------ */
/* Bus : Esh's Aurunmilla                                               */
/* ------------------------------------------------------------------ */
static uint8_t esh_rd(void *u, uint16_t a) { (void)u; return rg[R_CPU0][a]; }
static void esh_wr(void *u, uint16_t a, uint8_t v) { (void)u; if (a >= 0x4000) rg[R_CPU0][a] = v; }
static uint8_t esh_in(z80 *z, uint8_t p)
{
    (void)z;
    switch (p) {
    case 0xF0: return b.in[0];
    case 0xF1: return b.in[1];
    case 0xF4: return ldv_read();
    default:   return 0xFF;
    }
}
static void esh_out(z80 *z, uint8_t p, uint8_t v)
{
    (void)z;
    if (p == 0xF4) ldv_write(v);
    else if (p == 0xF5) {
        b.pal_hi = (v >> 3) & 1;
        uint8_t on = (v >> 1) & 1;
        if (on && !b.beep) b.sfx_len = 1800;           /* front montant : bip court (~80 ms) */
        b.beep = on;
    }
}

/* ------------------------------------------------------------------ */
/* Bus : Interstellar (Z80 0 = jeu, Z80 1 = communication lecteur)     */
/* ------------------------------------------------------------------ */
static uint8_t istl_rd(void *u, uint16_t a) { (void)u; return rg[R_CPU0][a]; }
static void istl_wr(void *u, uint16_t a, uint8_t v) { (void)u; if (a >= 0xA000) rg[R_CPU0][a] = v; }
static uint8_t istl_in(z80 *z, uint8_t p)
{
    (void)z;
    switch (p) {
    case 0x00: return b.in[0];
    case 0x02: return b.dip[0];
    case 0x03: return (uint8_t)((b.in[1] & 0xF8) | (b.dip[1] & 0x07));
    case 0x05: return b.latch1;
    default:   return 0;
    }
}
static void istl_out(z80 *z, uint8_t p, uint8_t v)
{
    (void)z;
    switch (p) {
    case 0x00: b.snd_latch = v; if (b.snd_nmi_armed) { b.snd_nmi_armed = 0; z80_gen_nmi(&zc[2]); } break;
    case 0x03: b.coin_armed = 1; break;
    case 0x04: istl_bg(v); break;
    case 0x05: b.latch2 = v; if (b.nmi2_armed) { b.nmi2_armed = 0; z80_gen_nmi(&zc[1]); } break;
    default: break;
    }
}
static uint8_t istl2_rd(void *u, uint16_t a)
{
    (void)u;
    if (a < 0x2000) return rg[R_CPU2][a];
    return 0;
}
static void istl2_wr(void *u, uint16_t a, uint8_t v) { (void)u; if (a >= 0x1800 && a < 0x2000) rg[R_CPU2][a] = v; }
static uint8_t istl2_in(z80 *z, uint8_t p)
{
    (void)z;
    switch (p) {
    case 0x00: return ldv_read();
    case 0x01: return b.latch2;
    case 0x02: b.nmi2_armed = 1; return 0;
    default:   return 0;
    }
}
static void istl2_out(z80 *z, uint8_t p, uint8_t v)
{
    (void)z;
    switch (p) {
    case 0x00: ldv_write(v); break;
    case 0x01: b.latch1 = v; break;
    case 0x03: b.bgctl = v; pal_opaque[0] = v != 0; break;
    default: break;
    }
}

/* ------------------------------------------------------------------ */
/* Bus : Data East (Bega's Battle, Road Blaster), 6502                  */
/* ------------------------------------------------------------------ */
static uint8_t bega_rd(void *u, uint16_t a)
{
    (void)u;
    switch (a) {
    case 0x1000: return b.in[0];
    case 0x1001: return b.in[1];
    case 0x1002: return b.dip[1];
    case 0x1003: return (uint8_t)(0x7F | (mc.cyc < 2900 ? 0x80 : 0x00));  /* interrupteurs DSWA (eteints) + VBLANK */
    case 0x1006: return b.acia_st;
    case 0x1007:
        if (b.acia_st & 0x01) b.acia_last = qget();
        TR("  acia rd %02X (st %02X) pc=%04X\n", b.acia_last, b.acia_st, mc.pc);
        b.acia_st &= (uint8_t)~0x81;
        m6502_set_irq(&mc, 0);                        /* l'ACIA relache sa ligne IRQ */
        return b.acia_last;
    default: return rg[R_CPU0][a];
    }
}
static void bega_wr(void *u, uint16_t a, uint8_t v)
{
    (void)u;
    if (a >= 0x4000) return;
    switch (a) {
    case 0x1006: if ((v & 3) == 3) b.acia_st = 0x02; else b.acia_ctl = v; return;
    case 0x1007: b.acia_st &= (uint8_t)~0x82; m6502_set_irq(&mc, 0); ldp_write(v); return;
    case 0x1004: b.snd_latch = v; m6502_irq_hold(&ms); return;
    default: break;
    }
    rg[R_CPU0][a] = v;
    if (a >= 0x1800 && a < 0x1838) bega_color(a & 0xFF, v);
}

/* ------------------------------------------------------------------ */
/* Bus : GP World (Sega 1984)                                           */
/* ------------------------------------------------------------------ */
static void gpw_color(int i)
{
    /* C800-C9FF : couleurs des tuiles (256 x 16 bits), CA00-CBFF : couleurs des sprites */
    const uint8_t *m = rg[R_CPU0];
    uint8_t lo = m[0xC800 + 2 * i], hi = m[0xC801 + 2 * i];
    int idx = i < 256 ? 256 + i : i - 256;
    pal565[idx] = rgb565(w4(lo & 15), w4(lo >> 4), w4(hi & 15));
    pal_opaque[idx] = i < 256 ? (uint8_t)((lo | (hi & 15)) != 0) : 1;   /* tuile de couleur 0 : video */
}
static uint8_t gpw_rd(void *u, uint16_t a)
{
    (void)u;
    switch (a) {
    case 0xD800: return b.in_latch;
    case 0xDA00: return b.steer;
    case 0xDA20: return (b.pedal_sel & 1) ? b.accel : b.brake;
    default: return rg[R_CPU0][a];
    }
}
static void gpw_wr(void *u, uint16_t a, uint8_t v)
{
    (void)u;
    if (a < 0xC000) return;
    if (a == 0xD800) { b.out_latch = v; return; }
    if (a == 0xD801) return;
    if (a == 0xDA02) { b.pedal_sel = v; rg[R_CPU0][a] = v; return; }   /* relu par SET/RES (HL) : bit 0 pedale, bit 1 ... */
    if (a == 0xDAC0 || a == 0xDAE0) {       /* son : choc (0x90 = explosion, sinon accrochage) */
        brd_cmd_log[brd_cmd_pos++ & 127] = 0xDC000000u | ((uint32_t)v << 16) | (b.fields & 0xFFFF);
        if (v != 0xFF) gpw_sfx(v == 0x90 ? 0x30 : 0x0B);   /* FF : ecrit toutes les ~3 s, rien */
        return;
    }
    if (a == 0xDA01 && v != 0xFF) {         /* son : ordres a la carte analogique (echantillons sous Hypseus) */
        static uint8_t last = 0xFF;
        if (v != last) brd_cmd_log[brd_cmd_pos++ & 127] = 0xDA000000u | ((uint32_t)v << 16) | (b.fields & 0xFFFF);
        last = v;
        switch (v) {
        case 0xDC: case 0xDE: gpw_sfx(0x31); break;              /* pneus */
        case 0xEC: case 0xEE: gpw_sfx(0x32); break;              /* feu de depart */
        case 0xF4: gpw_sfx(0x33); break;                         /* compte a rebours */
        case 0xF9: case 0xFB: gpw_sfx(0x20); break;              /* piece */
        default: break;
        }
    }
    rg[R_CPU0][a] = v;
    if (a >= 0xC800 && a < 0xCC00) gpw_color((a - 0xC800) >> 1);
}
static uint8_t gpw_in(z80 *z, uint8_t p)
{
    (void)z;
    switch (p) {
    case 0x80: return b.gear;
    case 0x81: return b.in[0];
    case 0x82: return b.dip[0];
    case 0x83: return b.dip[1];
    default: return 0xFF;
    }
}
static void gpw_out(z80 *z, uint8_t p, uint8_t v)
{
    (void)z;
    if (p == 0x01) {
        b.nmi_en = (v >> 6) & 1;
        if (!(v & 0x40) && v == 0) { ldv_write(0xA3); rg[R_CPU0][0xE02E] = 0; }
    }
}

/* ------------------------------------------------------------------ */
/* Bus : Cliff Hanger (Stern 1983) : Z80 4 MHz, TMS9128, Pioneer PR-8210 */
/* ------------------------------------------------------------------ */
static uint8_t *vram;               /* 16 Ko (dans R_GFX1) */
static void pr_command(uint16_t w)
{
    w &= 0x3FF;
    if (w == b.pr_old) return;
    TR("[%u] pr8210 %03X (cmd %02X) frame %ld\n", (unsigned)b.fields, w, (w >> 2) & 0x1F, (long)b.frame);                       /* le lecteur n'agit qu'au changement */
    b.pr_old = w;
    if (!w) return;
    brd_cmd_log[brd_cmd_pos++ & 127] = ((uint32_t)((w >> 2) & 0xFF) << 24) | ((uint32_t)(b.fields & 0xFF) << 16) | ((uint32_t)b.frame & 0xFFFF);
    if ((w & 0x383) != 0x80) return;
    uint8_t c = (uint8_t)((w >> 2) & 0x1F);
    static const uint8_t dig[10] = { 0x01, 0x11, 0x09, 0x19, 0x05, 0x15, 0x0D, 0x1D, 0x03, 0x13 };
    for (int d = 0; d < 10; d++)
        if (c == dig[d]) { if (b.pr_seek && b.pr_nd < 5) b.pr_dig[b.pr_nd++] = (char)('0' + d); return; }
    switch (c) {
    case 0x14: b.playing = 1; b.spd_num = b.spd_den = 1; break;
    case 0x0A: b.playing = 0; break;
    case 0x04: b.playing = 0; b.frame++; break;
    case 0x12: b.playing = 0; if (b.frame > 0) b.frame--; break;
    case 0x0E: b.audio1 = !b.audio1; break;
    case 0x16: b.audio2 = !b.audio2; break;
    case 0x1A:
        /* comme le PR-8210 (et Hypseus) : apres le 1er SEEK, chaque SEEK execute les chiffres recus
           depuis le precedent (aucun chiffre = remise a zero). Un interrupteur ouvrir/fermer se
           desynchronisait et le jeu renvoyait ses recherches en boucle. */
        if (b.pr_seek && b.pr_nd) {
            int32_t f = 0;
            for (int i = 0; i < b.pr_nd; i++) f = f * 10 + (b.pr_dig[i] - '0');
            b.frame = f; b.playing = 0; b.spd_acc = 0;
        }
        b.pr_seek = 1; b.pr_nd = 0;
        break;
    default: break;
    }
}
static void pr_blip(void)
{
    uint32_t now = (uint32_t)zc[0].cyc + b.fields * 66733u;
    uint32_t ec = now - b.pr_last_cyc;
    b.pr_last_cyc = now;
    if (ec >= 12000) { b.pr_n = 0; b.pr_bits = 0; return; }
    b.pr_bits = (uint16_t)((b.pr_bits << 1) | (ec > 5500 ? 1 : 0));
    if (++b.pr_n > 9) { pr_command(b.pr_bits); b.pr_n = 0; b.pr_bits = 0; }
}
static void vdp_ctrl(uint8_t v)
{
    if (!b.vdp_flag) { b.vdp_latch = v; b.vdp_flag = 1; return; }
    b.vdp_flag = 0;
    if (v & 0x80) { b.vdp_reg[v & 7] = b.vdp_latch; return; }
    b.vdp_addr = (uint16_t)(b.vdp_latch | ((v & 0x3F) << 8));
    if (!(v & 0x40)) { b.vdp_rbuf = vram[b.vdp_addr & 0x3FFF]; b.vdp_addr++; }
}
static uint8_t cliff_rd(void *u, uint16_t a) { (void)u; return rg[R_CPU0][a]; }
static void cliff_wr(void *u, uint16_t a, uint8_t v) { (void)u; if (a >= 0xE000 && a < 0xF000) rg[R_CPU0][a] = v; }
static uint8_t cliff_in(z80 *z, uint8_t p)
{
    (void)z;
    switch (p) {
    case 0x45: { uint8_t r = b.vdp_rbuf; b.vdp_rbuf = vram[b.vdp_addr & 0x3FFF]; b.vdp_addr++; b.vdp_flag = 0; return r; }
    case 0x55: { uint8_t r = b.vdp_st; b.vdp_st &= 0x7F; b.vdp_flag = 0; return r; }
    case 0x50: return b.frame_valid ? (uint8_t)((b.frame_str[3] << 4) | b.frame_str[4]) : 0;
    case 0x51: return b.frame_valid ? (uint8_t)((b.frame_str[1] << 4) | b.frame_str[2]) : 0;
    case 0x52: return b.frame_valid ? (uint8_t)(0xF8 | b.frame_str[0]) : 0;
    case 0x53: zc[0].int_pending = false; return 0;
    case 0x62:                                        /* banques : 1 = DIP, 5 = boutons, 6 = manette */
        switch (b.cbank) { case 1: return b.dip[1]; case 3: return 0x3F; case 5: return b.in[0]; case 6: return b.in[1]; default: return 0xFF; }
    default: return 0xFF;
    }
}
static void cliff_latch_frame(void)
{
    int32_t f = b.frame;
    b.frame_valid = f > 0;
    for (int i = 4; i >= 0; i--) { b.frame_str[i] = (uint8_t)(f % 10); f /= 10; }
}
static void cliff_out(z80 *z, uint8_t p, uint8_t v)
{
    (void)z;
    switch (p) {
    case 0x44: vram[b.vdp_addr & 0x3FFF] = v; b.vdp_addr++; b.vdp_flag = 0; break;
    case 0x54: vdp_ctrl(v); break;
    case 0x46: {
        static uint8_t last46 = 0xEE;
        if (v != last46) {
            last46 = v;
            uint16_t ra = (uint16_t)(rg[R_CPU0][z->sp] | (rg[R_CPU0][(uint16_t)(z->sp + 1)] << 8));
            brd_cmd_log[brd_cmd_pos++ & 127] = 0xEE000000u | ((uint32_t)v << 16) | ra;
        }
        b.tones = v & 3; if (v & 0x10) b.transp_req = 1; break;
    }
    case 0x57: cliff_latch_frame(); break;
    case 0x60: b.cbank = (v == 0x0F) ? 0 : (v & 0x0F); break;
    case 0x66: if (v & 1) pr_blip(); break;
    default: break;
    }
}
/* palette TMS9918 */
static const uint8_t tms_rgb[16][3] = {
    {0,0,0},{0,0,0},{33,200,66},{94,220,120},{84,85,237},{125,118,252},{212,82,77},{66,235,245},
    {252,85,84},{255,121,120},{212,193,84},{230,206,128},{33,176,59},{201,91,186},{204,204,204},{255,255,255} };
static void draw_cliff(void)
{
    const uint8_t *r = b.vdp_reg;
    if (!(r[1] & 0x40)) return;                       /* ecran eteint */
    /* sans demande de transparence (port 0x46 bit 4, renouvelee a chaque NMI), le TMS9128
       couvre la video : fond opaque. Avec : la video se voit a travers le fond et les cases vides. */
    bool opq = !b.transp;
    if (opq) {
        uint16_t bd = pal565[1 + (r[7] & 15)];
        for (int i = 0; i < 320 * 240; i++) fbp[i] = bd;
    }
    bool m1 = r[1] & 0x10, m3 = r[0] & 0x02;
    uint16_t nt = (uint16_t)((r[2] & 0x0F) << 10);
    if (m1) {                                         /* mode texte 40x24 (6 px) */
        uint16_t pg = (uint16_t)((r[4] & 7) << 11);
        uint8_t fg = r[7] >> 4;
        for (int ty = 0; ty < 24; ty++)
            for (int tx = 0; tx < 40; tx++) {
                uint8_t code = vram[(nt + ty * 40 + tx) & 0x3FFF];
                for (int y = 0; y < 8; y++) {
                    uint8_t pat = vram[(pg + code * 8 + y) & 0x3FFF];
                    for (int x = 0; x < 6; x++)
                        if ((pat >> (7 - x)) & 1) put(8 + tx * 6 + x, ty * 8 + y, (uint16_t)(1 + fg));
                }
            }
        return;
    }
    uint16_t pg = m3 ? (uint16_t)((r[4] & 4) << 11) : (uint16_t)((r[4] & 7) << 11);
    uint16_t ct = m3 ? (uint16_t)((r[3] & 0x80) << 6) : (uint16_t)(r[3] << 6);
    uint16_t pmask = m3 ? (uint16_t)(((r[4] & 3) << 8) | 0xFF) : 0x3FF;
    uint16_t cmask = m3 ? (uint16_t)(((r[3] & 0x7F) << 3) | 7) : 0x3FF;
    for (int ty = 0; ty < 24; ty++)
        for (int tx = 0; tx < 32; tx++) {
            uint8_t code = vram[(nt + ty * 32 + tx) & 0x3FFF];
            if (!opq && (code == 0x00 || code == 0xFF)) continue;   /* case vide : video */
            for (int y = 0; y < 8; y++) {
                uint8_t pat, col;
                if (m3) {
                    uint16_t idx = (uint16_t)((ty >> 3) * 256 + code);
                    pat = vram[(pg + ((idx & pmask) * 8) + y) & 0x3FFF];
                    col = vram[(ct + ((idx & cmask) * 8) + y) & 0x3FFF];
                } else {
                    pat = vram[(pg + code * 8 + y) & 0x3FFF];
                    col = vram[(ct + (code >> 3)) & 0x3FFF];
                }
                uint8_t fg = col >> 4, bgc = col & 15;
                /* transparence demandee : tout le fond des cases laisse voir la video, seul le
                   dessin reste (comme Hypseus) ; sinon les ecrans rouges "YOU'VE BLOWN IT" / bleus
                   "PLAYER 1" cachaient la mort et la reprise de la scene pendant 1 a 2 minutes */
                if (!opq) bgc = 0;
                for (int x = 0; x < 8; x++) {
                    uint8_t c = ((pat >> (7 - x)) & 1) ? fg : bgc;
                    if (c) put(tx * 8 + x, ty * 8 + y, (uint16_t)(1 + c));
                }
            }
        }
    /* sprites */
    uint16_t sa = (uint16_t)((r[5] & 0x7F) << 7), sp = (uint16_t)((r[6] & 7) << 11);
    int size = (r[1] & 2) ? 16 : 8, mag = (r[1] & 1) ? 2 : 1;
    int last = 32;
    for (int i = 0; i < 32; i++) if (vram[(sa + i * 4) & 0x3FFF] == 0xD0) { last = i; break; }
    for (int i = last - 1; i >= 0; i--) {
        const uint8_t *e = &vram[(sa + i * 4) & 0x3FFF];
        int y = e[0] + 1; if (y > 0xE0) y -= 256;
        int x = e[1] - ((e[3] & 0x80) ? 32 : 0);
        uint8_t name = size == 16 ? (e[2] & 0xFC) : e[2], c = e[3] & 15;
        if (!c) continue;
        for (int yy = 0; yy < size; yy++)
            for (int xx = 0; xx < size; xx++) {
                int q = (xx >= 8 ? 16 : 0) + yy;
                uint8_t pat = vram[(sp + name * 8 + q) & 0x3FFF];
                if (!((pat >> (7 - (xx & 7))) & 1)) continue;
                for (int my = 0; my < mag; my++)
                    for (int mx = 0; mx < mag; mx++) put(x + xx * mag + mx, y + yy * mag + my, (uint16_t)(1 + c));
            }
    }
}

/* ------------------------------------------------------------------ */
/* Processeurs son                                                      */
/* ------------------------------------------------------------------ */
static uint8_t bitrev(uint8_t v) { v = (uint8_t)((v >> 4) | (v << 4)); v = (uint8_t)(((v & 0xCC) >> 2) | ((v & 0x33) << 2)); return (uint8_t)(((v & 0xAA) >> 1) | ((v & 0x55) << 1)); }
/* Interstellar : Z80 son (2 x SN76496) */
static uint8_t isnd_rd(void *u, uint16_t a) { (void)u; if (a < 0x2000) return rg[R_CPU1][a]; if (a >= 0x4000 && a < 0x4800) return rg[R_CPU1][a - 0x2000]; return 0xFF; }
static void isnd_wr(void *u, uint16_t a, uint8_t v) { (void)u; if (a >= 0x4000 && a < 0x4800) rg[R_CPU1][a - 0x2000] = v; }
static uint8_t isnd_in(z80 *z, uint8_t p) { (void)z; if (p == 0) return b.snd_latch; if (p == 1) b.snd_nmi_armed = 1; return 0; }
static void isnd_out(z80 *z, uint8_t p, uint8_t v) { (void)z; if (p == 1) sn_write(&sn[0], bitrev(v)); else if (p == 2) sn_write(&sn[1], bitrev(v)); }
/* Data East : 6502 son (2 x AY-3-8910) */
static uint8_t dsnd_rd(void *u, uint16_t a)
{
    (void)u;
    if (a == 0xA000) return b.snd_latch;
    if (a < 0x800) return rg[R_CPU1][a];
    if (a >= 0xE000) return rg[R_CPU1][0x800 + (a - 0xE000)];
    return 0xFF;
}
static void dsnd_wr(void *u, uint16_t a, uint8_t v)
{
    (void)u;
    switch (a) {
    case 0x2000: ay_write(&ay[0], ay[0].latch, v); return;
    case 0x4000: ay[0].latch = v; return;
    case 0x6000: ay_write(&ay[1], ay[1].latch, v); return;
    case 0x8000: ay[1].latch = v; return;
    default: if (a < 0x0800) rg[R_CPU1][a] = v; return;
    }
}

/* Sega : la carte son joue des echantillons (non fournis) ; on les remplace par des
 * bruitages synthetises simples, declenches par l'ecriture en D800 */
static void sega_sfx(uint8_t v)
{
    uint8_t k = v & 15;
    if (k == 0) return;
    if (!strncmp(bg->id, "galaxy", 6)) {   /* banc : FC = piece, FF = depart, FB = tir, FA = tir ennemi, FD = explosion */
        if (k == 0xF || k < 0xA) return;
        if (k == 0xC) k = 0x20;            /* piece : "ding" court (etait une alarme a bips = bruit strident) */
        else if (k == 0xD) k = 0x9;        /* explosion : bruit grave */
    }
    /* une alarme en cours n'est pas relancee (Star Blazer reecrit sans cesse la meme) */
    if (b.sfx_pos < b.sfx_len && ((k >= 0xC && k < 0x10) || k == b.sfx_kind)) return;
    b.sfx_kind = k; b.sfx_pos = 0; b.sfx_phase = 0;
    b.sfx_len = k == 0x20 ? 2000 : (k >= 0xC) ? 6600 : (k == 0xB ? 2600 : k == 0x9 ? 7700 : 4400);
}
/* GP World : bruitages synthetises (la borne a une carte son analogique ; Hypseus joue des echantillons) :
   0x30 explosion (bruit grave 1,2 s), 0x0B accrochage, 0x31 pneus (bruit aigu), 0x32 feu de depart (bip aigu),
   0x33 compte a rebours (bip grave), 0x20 piece. Un bruit en cours n'est pas relance par le meme ordre
   (le jeu le reecrit a chaque image) ; l'explosion n'est interrompue par rien. */
static void gpw_sfx(uint8_t k)
{
    if (b.sfx_pos < b.sfx_len && (k == b.sfx_kind || b.sfx_kind == 0x30)) return;
    if (!b.sfx_rng) b.sfx_rng = 1;
    b.sfx_kind = k; b.sfx_pos = 0; b.sfx_phase = 0;
    b.sfx_len = k == 0x30 ? 26000 : k == 0x31 ? 3300 : k == 0x32 ? 11000 : k == 0x33 ? 4400 : k == 0x20 ? 2000 : 2600;
}
static void sfx_mix(int16_t *buf, int n)
{
    for (int i = 0; i < n && b.sfx_pos < b.sfx_len; i++, b.sfx_pos++) {
        int env = 2200 - (int)(2200u * b.sfx_pos / b.sfx_len);
        int32_t s;
        if (b.sfx_kind == 0x32 || b.sfx_kind == 0x33) {  /* GP World : bips du feu de depart */
            b.sfx_phase += (b.sfx_kind == 0x32 ? 1000u : 500u) * 65536u / 22050u;
            s = ((b.sfx_phase >> 15) & 1) ? 2000 : -2000;
        } else if (b.sfx_kind == 0x30 || b.sfx_kind == 0x31) {   /* GP World : explosion (grave, forte) / pneus (aigu) */
            b.sfx_rng ^= b.sfx_rng << 13; b.sfx_rng ^= b.sfx_rng >> 17; b.sfx_rng ^= b.sfx_rng << 5;
            int div = b.sfx_kind == 0x30 ? 6 : 1;
            if ((b.sfx_pos % div) == 0) b.sfx_phase = b.sfx_rng;
            int e = b.sfx_kind == 0x30 ? env * 5 : env * 2;
            s = ((int32_t)(b.sfx_phase & 0xFFFF) - 32768) * e / 32768;
            b.sfx_lp += (s - b.sfx_lp) / (b.sfx_kind == 0x30 ? 4 : 2);
            s = b.sfx_lp;
        } else if (b.sfx_kind == 0x20) {                        /* piece : ding 1,3 kHz */
            b.sfx_phase += 1300u * 65536u / 22050u;
            s = ((b.sfx_phase >> 15) & 1) ? env * 2 : -env * 2;
        } else if (b.sfx_kind >= 0xC) {                         /* alarme : bips */
            b.sfx_phase += 800u * 65536u / 22050u;
            s = ((b.sfx_phase >> 15) & 1) ? env : -env;
            if ((b.sfx_pos / 1100) & 1) s = 0;
        } else {                                         /* tir / explosion : bruit */
            b.sfx_rng ^= b.sfx_rng << 13; b.sfx_rng ^= b.sfx_rng >> 17; b.sfx_rng ^= b.sfx_rng << 5;
            int div = b.sfx_kind == 0xB ? 1 : 3;
            if ((b.sfx_pos % div) == 0) b.sfx_phase = b.sfx_rng;
            s = ((int32_t)(b.sfx_phase & 0xFFFF) - 32768) * env * 3 / 32768;   /* x3 : couvert par le son du disque */
            b.sfx_lp += (s - b.sfx_lp) / 3;                  /* bruit adouci (moins de craquement) */
            s = b.sfx_lp;
        }
        int32_t o = buf[i] + s;
        buf[i] = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
    }
}

/* ------------------------------------------------------------------ */
/* Dessin de la superposition (256x256)                                 */
/* ------------------------------------------------------------------ */
static bool sdq_blank(int tx, int ty)
{
    uint8_t code = rg[R_CPU0][0x5C00 + ty * 32 + tx];
    if (code == 0x20) return true;            /* espace : son dessin n'est pas vide (couleur transparente) */
    const uint8_t *t = rg[R_GFX1] + code * 32;
    for (int i = 0; i < 32; i++) if (t[i]) return false;
    return true;
}
static void draw_sdq(void)
{
    const uint8_t *vr = rg[R_CPU0] + 0x5C00, *gfx = rg[R_GFX1];
    bool trans = (b.io & 0x80) != 0;
    hud_plan(32, 32, sdq_blank);
    for (int ty = 0; ty < 32; ty++)
        for (int tx = 0; tx < 32; tx++) {
            hud_tile(tx, ty);
            int code = vr[ty * 32 + tx];
            const uint8_t *t = gfx + (code & 0xFF) * 32;
            for (int y = 0; y < 8; y++)
                for (int x = 0; x < 8; x++) {
                    uint8_t byte = t[y * 4 + (x >> 1)];
                    int pix = (x & 1) ? (byte & 15) : (byte >> 4);
                    int c = b.color_bank * 16 + pix;
                    bool tr = trans && (c == 7 || c == 15 || c >= 16);
                    if (!tr) put(tx * 8 + x, ty * 8 + y, (uint16_t)(c + 1));
                }
        }
    hud_ox = hud_oy = 0;
}

static void sega_sprite(int i)
{
    const uint8_t *e = rg[R_CPU0] + 0xC000 + i * 16;
    int top = e[0], bottom = e[1];
    if (!bottom || bottom - top <= 0) return;
    int x0 = e[2] + ((e[3] & 1) << 8) - 3;
    int16_t skip = (int16_t)(e[4] | (e[5] << 8));
    uint16_t addr = (uint16_t)(e[6] | (e[7] << 8));
    const uint8_t *spr = rg[R_GFX2];
    for (int row = top + 1; row <= bottom && row < 256; row++) {
        addr = (uint16_t)(addr + skip);
        if (row - bg->yoff < 0) continue;
        uint16_t src = addr;
        int x = x0;
        for (int n = 0; n < 128; n++) {
            uint8_t lo = spr[src & 0x7FFF], hi = spr[(src & 0x7FFF) + 0x8000];
            if (lo == 0xFF && hi == 0xFF) break;
            int a1 = (lo >> 4) | (hi & 0xF0), a2 = (lo & 15) | ((hi & 15) << 4);
            if (src & 0x8000) { int t = a1; a1 = a2; a2 = t; src--; } else src++;
            if (a1) put(x, row, (uint16_t)a1);
            if (a2) put(x + 1, row, (uint16_t)a2);
            x += 2;
            if (x >= 256) break;
        }
    }
}

/* Cobra Command : codes 00-7F et E0-FF = texte, 80-DF = dessin du cockpit (pas de fond) */
static bool cobra_text(uint8_t c) { return c < 0x80 || c >= 0xE0; }
static bool cobra_blank(uint8_t c)
{
    for (int y = 0; y < 8; y++) if (rg[R_GFX1][c * 8 + y] | rg[R_GFX1][0x800 + c * 8 + y]) return false;
    return true;
}
static bool cobra_textcell(const uint8_t *fix, int tx, int ty)
{
    uint8_t c = fix[ty * 32 + tx];
    if (!cobra_text(c)) return false;
    if (!cobra_blank(c)) return true;
    /* espace entre deux mots : fond aussi s'il y a du texte de chaque cote sur la ligne */
    bool l = false, r = false;
    for (int k = tx - 1; k >= 0 && k >= tx - 3; k--) { uint8_t d = fix[ty * 32 + k]; if (cobra_text(d) && !cobra_blank(d)) { l = true; break; } }
    for (int k = tx + 1; k < 32 && k <= tx + 3; k++) { uint8_t d = fix[ty * 32 + k]; if (cobra_text(d) && !cobra_blank(d)) { r = true; break; } }
    return l && r;
}
static bool sega_blank(int tx, int ty)
{
    uint8_t c = rg[R_CPU0][0xF000 + ty * 32 + tx];
    for (int y = 0; y < 8; y++) if (rg[R_GFX1][c * 8 + y] | rg[R_GFX1][0x800 + c * 8 + y]) return false;
    return true;
}
static void draw_sega(void)
{
    /* Cobra : fond noir derriere les textes au-dessus du cockpit (PLAYER 1 START illisible sur la video) ;
       les cadres du cockpit ont deja leur fond dans les tuiles */
    const bool boxes = vstretch;   /* Cobra seulement ; remis 2026-11-30 a la demande de l'utilisateur (lisibilite) */
    for (int i = 0; i < 32; i++) sega_sprite(i);
    const uint8_t *fix = rg[R_CPU0] + 0xF000, *g0 = rg[R_GFX1], *g1 = rg[R_GFX1] + 0x800, *prom = rg[R_PROM];
    hud_plan(32, 32, sega_blank);
    for (int ty = 0; ty < 32; ty++)
        for (int tx = 0; tx < 32; tx++) {
            hud_tile(tx, ty);
            uint8_t code = fix[ty * 32 + tx];
            if (boxes && ty * 8 - bg->yoff < 150 && cobra_textcell(fix, tx, ty)) {
                for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) put(tx * 8 + x, ty * 8 + y, 256);
            }
            /* Cobra : certaines tuiles (cadres de score) donnent une couleur au pixel 0 -> fond opaque */
            const bool bg0 = bg->board == BD_SEGAH && prom[(((code >> 3) << 2) | (b.color_bank << 7)) & 0x1FF] != 0;
            for (int y = 0; y < 8; y++) {
                uint8_t p0 = g0[code * 8 + y], p1 = g1[code * 8 + y];
                if (!(p0 | p1) && !bg0) continue;
                for (int x = 0; x < 8; x++) {
                    int pix = ((p0 >> (7 - x)) & 1) | (((p1 >> (7 - x)) & 1) << 1);
                    if (!pix && !bg0) continue;
                    int idx = pix | ((code >> 3) << 2) | (b.color_bank << 7);
                    uint8_t c = prom[idx & 0x1FF];
                    if (c) put(tx * 8 + x, ty * 8 + y, (uint16_t)(256 + c));
                }
            }
        }
    hud_ox = hud_oy = 0;
}

static void draw_esh(void)
{
    const uint8_t *tr = rg[R_CPU0] + 0xF000, *ta = rg[R_CPU0] + 0xF400, *gfx = rg[R_GFX1];
    for (int ty = 0; ty < 32; ty++)
        for (int tx = 0; tx < 32; tx++) {
            int i = ty * 32 + tx;
            uint8_t attr = ta[i];
            int pal = attr & 15;
            int tile = tr[i] + ((attr & 0x10) ? 0x100 : 0);
            bool hide = (attr & 0xC0) && b.blink >= 26;   /* clignotement lent : sert de curseur (choix easy/medium/hard) */
            if (!pal) continue;
            for (int y = 0; y < 8; y++) {
                uint8_t a0 = gfx[(tile * 8 + y) & 0xFFF], a1 = gfx[0x1000 + ((tile * 8 + y) & 0xFFF)],
                        a2 = gfx[0x2000 + ((tile * 8 + y) & 0xFFF)];
                bool lh = hide && (!(attr & 0x40) || !(y & 1) || (attr & 0x80));
                for (int x = 0; x < 8; x++) {
                    int pix = lh ? 0 : (((a0 >> (7 - x)) & 1) | (((a1 >> (7 - x)) & 1) << 1) | (((a2 >> (7 - x)) & 1) << 2));
                    put(tx * 8 + x, ty * 8 + y, (uint16_t)(pix | (pal << 3) | (b.pal_hi << 7)));
                }
            }
        }
}

static void istl_tile(int code, int pal, int px, int py, bool fx, bool fy)
{
    const uint8_t *g = rg[R_GFX1];
    for (int y = 0; y < 8; y++) {
        int sy = fy ? 7 - y : y;
        int oy = py + y;
        if (oy < 0 || oy >= 256) continue;
        uint8_t p0 = g[(code * 8 + sy) & 0x1FFF], p1 = g[0x2000 + ((code * 8 + sy) & 0x1FFF)],
                p2 = g[0x4000 + ((code * 8 + sy) & 0x1FFF)];
        for (int x = 0; x < 8; x++) {
            int sx = fx ? 7 - x : x;
            int pix = ((p0 >> (7 - sx)) & 1) | (((p1 >> (7 - sx)) & 1) << 1) | (((p2 >> (7 - sx)) & 1) << 2);
            int ox = px + x;
            if (pix) put(ox, oy, (uint16_t)((pal << 3) | pix));
        }
    }
}
static bool istl_blank(int tx, int ty)
{
    const uint8_t *g = rg[R_GFX1];
    int code = rg[R_CPU0][0xA800 + ty * 32 + tx];
    for (int y = 0; y < 8; y++) { int o = (code * 8 + y) & 0x1FFF; if (g[o] | g[0x2000 + o] | g[0x4000 + o]) return false; }
    return true;
}
static void draw_istl(void)
{
    if (pal_opaque[0]) for (int i = 0; i < 320 * 240; i++) fbp[i] = pal565[0];   /* fond uni */
    const uint8_t *sp = rg[R_CPU0] + 0xB000;
    for (int i = 127; i >= 0; i--) {
        const uint8_t *e = sp + i * 4;
        if (e[1] == 0xFF || e[3] == 0xFF || e[0] == 0) continue;
        int y = 240 - e[0], x = e[3], code = e[1] * 4, pal = e[2] & 15;
        bool fx = (e[2] >> 6) & 1, fy = (e[2] >> 7) & 1;
        for (int q = 0; q < 4; q++) {
            int qx = (q & 1) ? 8 : 0, qy = (q & 2) ? 8 : 0;
            if (fx) qx = 8 - qx;
            if (fy) qy = 8 - qy;
            istl_tile(code + q, pal, x + qx, y + qy, fx, fy);
        }
    }
    const uint8_t *tr = rg[R_CPU0] + 0xA800, *ta = rg[R_CPU0] + 0xAC00;
    hud_plan(32, 32, istl_blank);
    for (int ty = 0; ty < 32; ty++)
        for (int tx = 0; tx < 32; tx++) {
            hud_tile(tx, ty);
            istl_tile(tr[ty * 32 + tx], ta[ty * 32 + tx] & 15, tx * 8, ty * 8, false, false);
        }
    hud_ox = hud_oy = 0;
}

static void bega_tile8(const uint8_t *g, int code, int px, int py)
{
    for (int y = 0; y < 8; y++) {
        int oy = py + y;
        if (oy < 0 || oy >= 256) continue;
        int o = (code * 8 + (7 - y)) & 0x1FFF;            /* motifs ranges a l'envers (haut en bas) */
        uint8_t p2 = g[o], p1 = g[0x2000 + o], p0 = g[0x4000 + o];
        if (!(p0 | p1 | p2)) continue;
        for (int x = 0; x < 8; x++) {
            int pix = (((p2 >> x) & 1) << 2) | (((p1 >> x) & 1) << 1) | ((p0 >> x) & 1);   /* bit 0 a gauche */
            int ox = px + x;
            if (pix) put(ox, oy, (uint16_t)(48 + pix));
        }
    }
}
static void bega_sprite(const uint8_t *g, const uint8_t *e)
{
    if (!(e[0] & 1)) return;
    int x = e[3], y = e[2];
    if (x >= 240 || y < 8 || y >= 232) return;
    bool fy = (e[0] >> 1) & 1, fx = (e[0] >> 2) & 1;
    int base = e[1] * 32;
    for (int r = 0; r < 16; r++) {
        int sr = fy ? r : 15 - r, oy = y + r;             /* motifs ranges a l'envers */
        if (oy < 0 || oy >= 256) continue;
        for (int half = 0; half < 2; half++) {
            /* moitie gauche = octets 0-15, moitie droite = octets 16-31 ; bit 0 a gauche (comme les tuiles) */
            int o = (base + sr + half * 16) & 0x1FFF;
            uint8_t p2 = g[o], p1 = g[0x2000 + o], p0 = g[0x4000 + o];
            if (!(p0 | p1 | p2)) continue;
            for (int xx = 0; xx < 8; xx++) {
                int pix = (((p2 >> xx) & 1) << 2) | (((p1 >> xx) & 1) << 1) | ((p0 >> xx) & 1);
                int col = half * 8 + xx;
                if (fx) col = 15 - col;
                int ox = x + col;
                if (pix) put(ox, oy, (uint16_t)(48 + pix));
            }
        }
    }
}
static void draw_bega(void)
{
    const uint8_t *m = rg[R_CPU0];
    static const uint16_t lists[4] = { 0x3800, 0x3BE0, 0x2800, 0x2BE0 };
    for (int l = 0; l < 4; l++)
        for (int i = 0; i < 8; i++) bega_sprite(   /* 8 sprites par ligne de 32 octets */l < 2 ? rg[R_GFX1] : rg[R_GFX2], m + lists[l] + i * 4);
    for (int set = 0; set < 2; set++) {
        uint16_t code_base = set == 0 ? 0x2800 : 0x3800;
        const uint8_t *g = set == 0 ? rg[R_GFX2] : rg[R_GFX1];
        for (int ty = 1; ty < 31; ty++)
            for (int tx = 0; tx < 32; tx++) {
                int i = ty * 32 + tx;
                int code = m[code_base + i] | ((m[code_base + 0x400 + i] & 3) << 8);
                bega_tile8(g, code, tx * 8, ty * 8);
            }
    }
}

static void draw_gpw(void)
{
    const uint8_t *m = rg[R_CPU0], *spr = rg[R_SPR];
    /* Notre voiture = sprites 9-15. Video fixe, mais le jeu place les adversaires comme si l'image suivait notre
       voiture (video de l'utilisateur 2026-12-02 : voiture a droite -> adversaire a gauche dans les arbres) :
       adversaires decales de 70 % de l'ecart de notre voiture au centre. */
    int pdx = 0;
    {   const uint8_t *e = m + 0xC000 + 10 * 8;
        if (e[1] > e[0] && e[1] >= 215 && e[2] != 0xFF) pdx = ((e[2] | ((e[3] & 1) << 8)) - 164 + 48 - 178) * 7 / 10; }
    for (int i = 0; i < 256; i++) {          /* 256 entrees (C000-C7FF) */
        const uint8_t *e = m + 0xC000 + i * 8;
        int top = e[0], bottom = e[1];
        if (!bottom || bottom <= top || e[2] == 0xFF) continue;
        int x0 = (e[2] | ((e[3] & 1) << 8)) - 164;
        bool own = i >= 9 && i <= 15;
        (void)pdx;   /* decalage selon notre voiture retire : donnee console 2026-12-02 (voiture a gauche, adversaire lointain
                        aussi a gauche) contredit l'hypothese */
        uint32_t bank = (uint32_t)((e[3] >> 1) & 7) * 0x10000u;
        int group = (e[3] >> 4) & 15;
        int16_t skip = (int16_t)(e[4] | (e[5] << 8));
        uint16_t addr = (uint16_t)(e[6] | (e[7] << 8));
        if (skip == 0 && bottom - top > 16) continue;   /* meme ligne repetee (sprite 1 du menu) : pave plein */
        for (int row = top + 1; row <= bottom; row++) {
            /* +15 lignes (avant ecrasement 256 -> 240) : video de l'utilisateur 2026-12-02 = voiture 15 lignes au-dessus
               du bas et adversaires 15 lignes trop hauts (dans les arbres) ; ainsi notre voiture touche le bas */
            /* notre voiture au ras du bas ; adversaires : plus pres = plus bas, decalage FIXE par sprite (calcule
               sur le haut du sprite : un decalage par ligne sautait des lignes = rayures transparentes) */
            int y = own ? row + 30 : row + 12 + 18 * top / 228;
            addr = (uint16_t)(addr + skip);
            uint16_t s = addr;
            /* sens de lecture fixe pour la ligne (bit 15 du debut de ligne) : avant, il etait relu a chaque
               octet -> en passant 8000 -> 7FFF la fin de ligne n'etait plus reconnue (trainees jusqu'au bord) */
            bool rev = (addr & 0x8000) != 0;
            int x = x0;
            for (int n = 0; n < 96; n++) {
                uint32_t o = bank + (s & 0x7FFF);
                if (o + 0x8000 >= 0x30000) break;
                uint8_t lo = spr[o], hi = spr[o + 0x8000];
                /* 4 pixels : moitie haute (quartet fort, faible) puis moitie basse ; 0 et F transparents */
                uint8_t px4[4] = { (uint8_t)(hi >> 4), (uint8_t)(hi & 15), (uint8_t)(lo >> 4), (uint8_t)(lo & 15) };
                for (int k = 0; k < 4; k++) {
                    int pix = px4[rev ? 3 - k : k];
                    if (pix != 0xF && pix != 0) put(x, y, (uint16_t)(pix + 16 * group));
                    x++;
                }
                if (rev ? (hi & 0xF0) == 0xF0 : (lo & 0x0F) == 0x0F) break;   /* fin de ligne */
                if (rev) s--; else s++;
            }
        }
    }
    const uint8_t *g = rg[R_GFX1];
    for (int row = 0; row < 32; row++)
        for (int col = 19; col < 64; col++) {
            uint8_t code = m[0xD000 + row * 64 + col];
            int px = 5 + (col - 19) * 7, py = 5 + row * 8 + (row >= 20 ? 35 : 0);   /* CREDIT / logo SEGA (lignes 25-26) au ras du bas */
            for (int y = 0; y < 8; y++) {
                uint8_t a = g[code * 8 + y], bb = g[0x800 + code * 8 + y];
                if (!(a | bb) || py + y >= 256) continue;
                for (int x = 0; x < 7; x++) {
                    int pix = ((a >> (7 - x)) & 1) | (((bb >> (7 - x)) & 1) << 1);
                    if (pix) put(px + x, py + y, (uint16_t)(256 + (pix | (code & 0xFC))));
                }
            }
        }
}

/* ------------------------------------------------------------------ */
/* Bus : Dragon's Lair II / Space Ace '91 (Leland 1991, 8088)          */
/*  ROM 64 Ko en F0000, RAM en bas de memoire (le jeu se recopie en     */
/*  1000:0000). Ports : 201 = manette, 202 = pieces + EEPROM serie,     */
/*  2F8-2FF = UART COM2 vers le lecteur Sony LDP-1450, 20 = fin d'IRQ,  */
/*  42/43/61 = haut-parleur facon PC. IRQ : minuterie 18,2 Hz (vecteur  */
/*  1C) et reception serie (vecteur 0B).                                */
/* ------------------------------------------------------------------ */
enum { DL2_RAM = 0x40000 };
static uint8_t dl2_rd(void *u, uint32_t a)
{
    (void)u;
    if (a < DL2_RAM) return rg[R_CPU1][a];
    if (a >= 0xF0000) return rg[R_CPU0][a - 0xF0000];
    return 0xFF;
}
static void dl2_wr(void *u, uint32_t a, uint8_t v) { (void)u; if (a < DL2_RAM) rg[R_CPU1][a] = v; }
static void dl2_irq_update(void) { i86_set_irq(&ic, b.irq_vec_pend != 0); }
static uint8_t dl2_ack(void *u)
{
    (void)u;
    uint8_t v;
    if (b.irq_vec_pend & 2) { b.irq_vec_pend &= (uint8_t)~2; v = 0x0B; }
    else { b.irq_vec_pend &= (uint8_t)~1; v = 0x1C; }
    dl2_irq_update();
    return v;
}
static void dl2_serial_check(void) { if (b.ser_ier && qready()) { b.irq_vec_pend |= 2; dl2_irq_update(); } }

/* EEPROM serie : bit 2 = CS, bit 1 = horloge, bit 0 = donnee ; reponse sur bit 0 du port 202.
   Depart (1) + code sur 2 bits, adresse 8 bits, puis 16 bits de donnees (fort en premier). */
static void dl2_eeprom(uint8_t v)
{
    bool cs = v & 4, clk = v & 2, di = v & 1;
    if (!cs) { b.ee_phase = 0; b.ee_sr = 0; b.ee_cnt = 0; b.ee_clk = clk; return; }
    if (clk && !b.ee_clk) {
        switch (b.ee_phase) {
        case 0:
            b.ee_sr = (uint16_t)((b.ee_sr << 1) | di);
            if (b.ee_sr & 4) { b.ee_op = b.ee_sr & 3; b.ee_phase = 1; b.ee_cnt = 0; b.ee_addr = 0; }
            break;
        case 1:
            b.ee_addr = (uint16_t)(((b.ee_addr << 1) | di) & 0xFF);
            if (++b.ee_cnt == 8) {
                b.ee_cnt = 0; b.ee_phase = 2;
                if (b.ee_op == 2) b.bank1 = (uint8_t)((b.bank1 & ~1) | ((ee_mem[b.ee_addr] >> 15) & 1));
                else b.bank1 |= 1;
                if (b.ee_op == 1) ee_mem[b.ee_addr] = 0;
            }
            break;
        case 2:
            if (b.ee_op == 2) {
                b.ee_cnt++;
                int bit = 15 - b.ee_cnt;
                b.bank1 = (uint8_t)((b.bank1 & ~1) | (bit >= 0 ? (ee_mem[b.ee_addr] >> bit) & 1 : 0));
            } else if (b.ee_op == 1 && b.ee_cnt < 16) {
                ee_mem[b.ee_addr] = (uint16_t)((ee_mem[b.ee_addr] << 1) | di);
                if (++b.ee_cnt == 16) b.bank1 |= 1;          /* pret */
            }
            break;
        }
    }
    b.ee_clk = clk;
}
static uint8_t dl2_in(void *u, uint16_t p)
{
    (void)u;
    switch (p) {
    case 0x201: return b.in[0];
    case 0x202: return b.bank1;
    case 0x2F8: { uint8_t v = qget(); return v; }
    case 0x2F9: return b.ser_ier;
    case 0x2FA: return qready() ? 4 : 1;                       /* IIR : donnee recue / rien */
    case 0x2FD: return (uint8_t)(0x60 | (qready() ? 1 : 0));   /* LSR : emetteur vide, donnee prete */
    case 0x2FE: return 0x30;                                   /* MSR : CTS + DSR */
    default: return 0xFF;
    }
}
static void dl2_out(void *u, uint16_t p, uint8_t v)
{
    (void)u;
    switch (p) {
    case 0x20: if (v == 0x20) dl2_serial_check(); break;      /* fin d'interruption */
    case 0x42:
        if (b.pit_lsb_next) { b.pit_div = (uint16_t)((b.pit_div & 0xFF00) | v); b.pit_lsb_next = 0; }
        else { b.pit_div = (uint16_t)((b.pit_div & 0x00FF) | (v << 8)); b.pit_lsb_next = 1; }
        break;
    case 0x43: b.pit_ctl = v; b.pit_lsb_next = 1; break;
    case 0x61: b.port61 = v; break;
    case 0x202:
        /* pieces : le bit 2 reste a 1 jusqu'a ce que le jeu actionne son compteur mecanique (bit 6) ; le jeu
           ne prend qu'une piece par ~1,3 s (80 trames : impulsions du compteur), une impulsion plus courte est perdue */
        if (v & 0x40) {
            if (b.bank1 & 0x04) { if (b.coin_q) b.coin_q--; }
            b.bank1 &= (uint8_t)~0x3C;
        } else if (b.coin_q) b.bank1 |= 0x04;
        dl2_eeprom(v);
        break;
    case 0x2F8: ldp_write(v); break;
    case 0x2F9: b.ser_ier = v; dl2_serial_check(); break;
    default: break;
    }
}
/* correctif de la v3.19 : deux "INC AX" qui devraient etre "INC AL" dans les routines
   du lecteur (sinon l'initialisation du LDP echoue parfois) ; code decale d'un octet */
static void dl2_patch(void)
{
    uint8_t *r = rg[R_CPU0];
    static const uint16_t fix1[] = { 0x0B9A, 0x0BA0, 0x0BA7, 0x0BB1, 0x0BBB, 0x0BC5, 0x0BCC, 0x0BD6, 0x0BE0, 0x0BE6 };
    static const uint16_t fix2[] = { 0x0C3A, 0x0C40, 0x0C47, 0x0C49 };
    if (strcmp(bg->id, "lair2") || r[0x0B91] != 0x40 || r[0x0C37] != 0x40) return;
    memmove(r + 0x0B93, r + 0x0B92, 85); r[0x0B91] = 0xFE; r[0x0B92] = 0xC0;
    for (unsigned i = 0; i < sizeof(fix1) / 2; i++) r[fix1[i]]--;
    memmove(r + 0x0C39, r + 0x0C38, 17); r[0x0C37] = 0xFE; r[0x0C38] = 0xC0;
    for (unsigned i = 0; i < sizeof(fix2) / 2; i++) r[fix2[i]]--;
}

/* ------------------------------------------------------------------ */
/* API                                                                 */
/* ------------------------------------------------------------------ */
static const bgame_t *bfind(const char *id)
{
    char low[40];
    size_t n = 0;
    for (; id[n] && n < sizeof(low) - 1; n++) low[n] = (char)((id[n] >= 'A' && id[n] <= 'Z') ? id[n] + 32 : id[n]);
    low[n] = 0;
    for (size_t k = 0; k < sizeof(aliases) / sizeof(aliases[0]); k++)
        if (!strcmp(low, aliases[k].alias)) { id = aliases[k].id; goto found; }
    id = low;
found:
    for (int i = 0; i < NBGAMES; i++) if (!strcmp(bgames[i].id, id)) return &bgames[i];
    return NULL;
}

bool brd_supported(const char *id) { return bfind(id) != NULL; }
static void gt_start(const char *bios_dir);
static void tq_start(const char *bios_dir);
static void bl_start(void);
static void ff_start(void);
static void ff_blank_tables(void);
static void ff_input(int ri, bool down);
static bool ff_load_spr(const char *bios_dir, char *err, int errlen);
static void tq_input(int ri, bool down);

FILE *rom_open_ci(const char *dir, const char *name);   /* rom_lair.c */

bool brd_start(const char *id, const char *bios_dir, char *err, int errlen)
{
    bg = bfind(id);
    if (!bg) { snprintf(err, errlen, "unknown game %s", id); return false; }
    uint32_t need = bg->board == BD_CUBE ? 0 : 1u << R_CPU0;               /* seulement les zones utilisees par ce jeu */
    for (int i = 0; i < 24 && bg->f[i].file; i++) need |= 1u << bg->f[i].region;
    uint32_t rsize[R_COUNT];
    for (int r = 0; r < R_COUNT; r++) rsize[r] = r == R_CPU0 ? 0x10000 : 0;
    for (int i = 0; i < 24 && bg->f[i].file; i++) {
        uint32_t e = bg->f[i].off + bg->f[i].size;
        if (e > rsize[bg->f[i].region]) rsize[bg->f[i].region] = e;
    }
    if (bg->board == BD_ISTL) { rsize[R_CPU2] = 0x2000; rsize[R_CPU1] = 0x2800; }
    if (bg->board == BD_BEGA) rsize[R_CPU1] = 0x2800;
    if (bg->board == BD_SEGA || bg->board == BD_SEGAH) { rsize[R_GFX2] = 0x10000; rsize[R_PROM] = 0x200; }
    if (bg->board == BD_GPW) rsize[R_SPR] = 0x30000;
    if (bg->board == BD_FFOX) need &= ~(1u << R_SPR);     /* sprites charges a part (blocs uniques) */
    if (bg->board == BD_CLIFF) { rsize[R_GFX1] = 0x4000; need |= 1u << R_GFX1; }
    if (bg->board == BD_DL2) { rsize[R_CPU1] = DL2_RAM; need |= 1u << R_CPU1; }
    for (int r = 0; r < R_COUNT; r++) {
        if (!(need & (1u << r))) continue;
        rg[r] = (uint8_t *)gw_malloc(rsize[r]);       /* un seul jeu par session */
        if (!rg[r]) { snprintf(err, errlen, "not enough memory (%u KB)", (unsigned)(rsize[r] / 1024)); return false; }
        memset(rg[r], 0, rsize[r]);
    }
    if (bg->board == BD_BEGA && !(need & (1u << R_GFX2))) rg[R_GFX2] = rg[R_GFX1];
    ow = bg->board == BD_GPW ? 360 : bg->board == BD_BADL ? 288 : 256;
    {   /* recentrage de la superposition (mesure sur la console : marges egales gauche/droite, haut/bas) */
        static const struct { const char *id; int8_t dx, dy; } ctr[] = {
            { "astron", 0, -4 }, { "blazer", 0, -4 }, { "galaxy", 0, -4 }, { "sdq", 15, -14 },
            { "badlands", -8, 0 }, { "roadblaster", -4, 0 }, { "bega", 5, 0 }, { "mach3", 7, 0 },
        };
        ov_dx = ov_dy = 0;
        for (size_t i = 0; i < sizeof(ctr) / sizeof(ctr[0]); i++)
            if (!strcmp(ctr[i].id, bg->id)) { ov_dx = ctr[i].dx; ov_dy = ctr[i].dy; }
        /* scores dans les coins : Astron Belt, Galaxy Ranger, Star Blazer, Badlands, Super Don Quix-ote */
        hud_on = !strncmp(bg->id, "astron", 6) || !strncmp(bg->id, "galaxy", 6) || !strcmp(bg->id, "blazer")
              || !strcmp(bg->id, "badlands") || !strcmp(bg->id, "sdq") || !strcmp(bg->id, "interstellar");
        for (int i = 0; i < 6; i++) hud_sh[i] = 9999;
        hud_top_lim = !strcmp(bg->id, "sdq") ? 40 : 48;
        if (hud_on && !hud_tdx) hud_tdx = (int8_t (*)[36])gw_malloc(32 * 36);
        vstretch = !strncmp(bg->id, "cobra", 5);
        vsq256 = bg->board == BD_GPW;   /* sans decalage : les voitures doivent tomber sur la route de la video */
    }

    for (int i = 0; i < 24 && bg->f[i].file; i++) {
        const rf_t *f = &bg->f[i];
        if (bg->board == BD_FFOX && f->region == R_SPR) continue;
        char dir[200];
        snprintf(dir, sizeof(dir), "%s/%s", bios_dir, f->dir ? f->dir : bg->dir);
        FILE *fp = rom_open_ci(dir, f->file);
        if (!fp && f->dir) { snprintf(dir, sizeof(dir), "%s/%s", bios_dir, bg->dir); fp = rom_open_ci(dir, f->file); }
        if (!fp) { snprintf(err, errlen, "missing ROM: %s/%s", dir, f->file); return false; }
        if (0) { fclose(fp); snprintf(err, errlen, "misplaced ROM"); return false; }
        size_t r = fread(rg[f->region] + f->off, 1, f->size, fp);
        fclose(fp);
        if (r != f->size) { snprintf(err, errlen, "ROM too short: %s", f->file); return false; }
    }

    if (bg->board == BD_FFOX && !ff_load_spr(bios_dir, err, errlen)) return false;
    memset(&b, 0, sizeof(b));
    memset(pal565, 0, sizeof(pal565));
    memset(pal_opaque, 0, sizeof(pal_opaque));
    pal565[256] = 0; pal_opaque[256] = 1;      /* noir opaque (fond du texte de Cobra) */
    for (int i = 1; i < 256; i++) {            /* RRRGGGBB ; Cobra (carte Hitachi, PROM ic-13) : BBGGGRRR */
        if (bg->board == BD_SEGAH) pal565[256 + i] = rgb565((i & 7) * 255 / 7, ((i >> 3) & 7) * 255 / 7, ((i >> 6) & 3) * 255 / 3);
        else pal565[256 + i] = rgb565(((i >> 5) & 7) * 255 / 7, ((i >> 2) & 7) * 255 / 7, (i & 3) * 255 / 3);
        pal_opaque[256 + i] = 1;
    }
    b.ldv_out = 0xFC;
    ldv_prev = 0xFF;
    b.audio1 = b.audio2 = 1;
    b.in[0] = b.in[1] = b.in[2] = b.in[3] = 0xFF;
    b.dip[0] = bg->dip0;
    b.dip[1] = bg->dip1;
    b.out_latch = 0xFF;
    b.snd_nmi_armed = 1; b.sfx_rng = 1;
    b.nmi2_armed = b.coin_armed = 1;
    b.acia_st = 0x02;

    memset(zc, 0, sizeof(zc));
    z80_init(&zc[0]);
    switch (bg->board) {
    case BD_SDQ:
        sn_init(&sn[0], 2500000);
        sdq_palette();
        zc[0].read_byte = sdq_rd; zc[0].write_byte = sdq_wr; zc[0].port_in = sdq_in; zc[0].port_out = sdq_out;
        break;
    case BD_SEGA: case BD_SEGAH:
        if (rg[R_BANK] && (need & (1u << R_BANK))) memcpy(rg[R_CPU0] + 0x8000, rg[R_BANK], 0x4000);
        else rg[R_BANK] = NULL;
        zc[0].read_byte = sega_rd; zc[0].write_byte = sega_wr; zc[0].port_in = sega_in; zc[0].port_out = sega_out;
        break;
    case BD_ESH:
        esh_palette();
        zc[0].read_byte = esh_rd; zc[0].write_byte = esh_wr; zc[0].port_in = esh_in; zc[0].port_out = esh_out;
        rg[R_CPU0][0xE463] = 5; rg[R_CPU0][0xE465] = 1;      /* reglages par defaut (NVRAM) */
        break;
    case BD_ISTL:
        istl_palette();
        b.in[0] = 0x00; b.in[1] = 0x30 | 0x00;
        zc[0].read_byte = istl_rd; zc[0].write_byte = istl_wr; zc[0].port_in = istl_in; zc[0].port_out = istl_out;
        sn_init(&sn[0], 3072000); sn_init(&sn[1], 3072000);
        z80_init(&zc[2]);
        zc[2].read_byte = isnd_rd; zc[2].write_byte = isnd_wr; zc[2].port_in = isnd_in; zc[2].port_out = isnd_out;
        z80_init(&zc[1]);
        zc[1].read_byte = istl2_rd; zc[1].write_byte = istl2_wr; zc[1].port_in = istl2_in; zc[1].port_out = istl2_out;
        break;
    case BD_CLIFF:
        vram = rg[R_GFX1];
        for (int c = 0; c < 16; c++) { pal565[1 + c] = rgb565(tms_rgb[c][0], tms_rgb[c][1], tms_rgb[c][2]); pal_opaque[1 + c] = 1; }
        zc[0].read_byte = cliff_rd; zc[0].write_byte = cliff_wr; zc[0].port_in = cliff_in; zc[0].port_out = cliff_out;
        b.pr_old = 0xFFFF;
        break;
    case BD_GPW:
        zc[0].read_byte = gpw_rd; zc[0].write_byte = gpw_wr; zc[0].port_in = gpw_in; zc[0].port_out = gpw_out;
        b.steer = 0xFF; b.gear = 0xFF; b.accel = 0; b.brake = 0;
        break;
    case BD_DL2:
        dl2_patch();
        memset(&ic, 0, sizeof(ic));
        ic.rd = dl2_rd; ic.wr = dl2_wr; ic.in = dl2_in; ic.out = dl2_out; ic.irq_ack = dl2_ack;
        i86_reset(&ic);
        memset(ee_mem, 0, sizeof(ee_mem));
        b.bank1 = 0x01;
        b.playing = 1;                                      /* le LDP-1450 demarre en lecture */
        break;
    case BD_BEGA:
        memset(&mc, 0, sizeof(mc));
        mc.read = bega_rd; mc.write = bega_wr;
        m6502_reset(&mc);
        memset(&ms, 0, sizeof(ms));
        ms.read = dsnd_rd; ms.write = dsnd_wr;
        m6502_reset(&ms);
        ay_init(&ay[0], 1500000); ay_init(&ay[1], 1500000);
        break;
    case BD_GTLB:
        gt_start(bios_dir);
        break;
    case BD_TQ:
        tq_start(bios_dir);
        break;
    case BD_BADL:
        bl_start();
        break;
    case BD_FFOX:
        ff_start();
        break;
    case BD_CUBE:
        vbi_raw = false;
        if (!cqst_start(bios_dir, err, errlen)) return false;
        break;
    }
    return true;
}

void brd_input(int ri, bool down)
{
    /* { octet, bit } par entree et par carte ; actif a l'etat bas sauf Interstellar */
    typedef struct { int8_t reg; uint8_t bit; } m_t;
    static const m_t sdq_m[RI_COUNT]  = { [RI_UP] = {0, 0x80}, [RI_DOWN] = {0, 0x08}, [RI_LEFT] = {0, 0x02}, [RI_RIGHT] = {0, 0x20},
                                          [RI_BUTTON1] = {1, 0x20}, [RI_START1] = {1, 0x80}, [RI_START2] = {1, 0x40},
                                          [RI_COIN1] = {1, 0x08}, [RI_BUTTON2] = {-1, 0} };
    static const m_t sega_m[RI_COUNT] = { [RI_UP] = {1, 0x08}, [RI_DOWN] = {1, 0x04}, [RI_LEFT] = {1, 0x02}, [RI_RIGHT] = {1, 0x01},
                                          [RI_BUTTON1] = {1, 0x10}, [RI_START1] = {0, 0x10}, [RI_START2] = {0, 0x40},
                                          [RI_COIN1] = {0, 0x01}, [RI_BUTTON2] = {0, 0x40} };
    static const m_t esh_m[RI_COUNT]  = { [RI_UP] = {1, 0x01}, [RI_DOWN] = {1, 0x02}, [RI_LEFT] = {1, 0x04}, [RI_RIGHT] = {1, 0x08},
                                          [RI_BUTTON1] = {1, 0x10}, [RI_START1] = {0, 0x04}, [RI_START2] = {0, 0x08},
                                          [RI_COIN1] = {0, 0x01}, [RI_BUTTON2] = {1, 0x20} };
    static const m_t istl_m[RI_COUNT] = { [RI_UP] = {0, 0x04}, [RI_DOWN] = {0, 0x08}, [RI_LEFT] = {0, 0x02}, [RI_RIGHT] = {0, 0x01},
                                          [RI_BUTTON1] = {0, 0x10}, [RI_BUTTON2] = {0, 0x20}, [RI_START1] = {1, 0x80},
                                          [RI_START2] = {1, 0x40}, [RI_COIN1] = {1, 0x20} };
    static const m_t bega_m[RI_COUNT] = { [RI_UP] = {0, 0x02}, [RI_DOWN] = {0, 0x01}, [RI_LEFT] = {0, 0x04}, [RI_RIGHT] = {0, 0x08},
                                          [RI_BUTTON1] = {0, 0x10}, [RI_BUTTON2] = {0, 0x20}, [RI_SKILL3] = {0, 0x40},
                                          [RI_START1] = {1, 0x20}, [RI_START2] = {1, 0x10}, [RI_COIN1] = {1, 0x40} };
    /* Bega's Battle : tir = IN0 bit 0x40 (lu au front en 48A0 ; trait jaune verifie au banc) */
    static const m_t begab_m[RI_COUNT] = { [RI_UP] = {0, 0x02}, [RI_DOWN] = {0, 0x01}, [RI_LEFT] = {0, 0x04}, [RI_RIGHT] = {0, 0x08},
                                          [RI_BUTTON1] = {0, 0x40}, [RI_BUTTON2] = {0, 0x10}, [RI_SKILL3] = {0, 0x20},
                                          [RI_START1] = {1, 0x20}, [RI_START2] = {1, 0x10}, [RI_COIN1] = {1, 0x40} };
    if (!bg || ri < 0 || ri >= RI_COUNT) return;
    if (bg->board == BD_DL2 && ri == RI_START1 && down) ldp_hide = 1;
    if (bg->board == BD_CLIFF) {        /* Cliff Hanger : banque 5 = boutons, banque 6 = manette */
        static const struct { int8_t reg; uint8_t bit; } cm[RI_COUNT] = {
            [RI_UP] = {1, 0x01}, [RI_RIGHT] = {1, 0x02}, [RI_DOWN] = {1, 0x04}, [RI_LEFT] = {1, 0x08},
            [RI_START1] = {0, 0x04}, [RI_BUTTON1] = {0, 0x04}, [RI_BUTTON2] = {0, 0x10}, [RI_START2] = {0, 0x08} };   /* action = 0x04 (bouton A) */
        if (ri == RI_COIN1) { if (down && b.coin_q < 4) b.coin_q++; return; }
        if (!cm[ri].bit) return;
        if (down) b.in[cm[ri].reg] &= (uint8_t)~cm[ri].bit; else b.in[cm[ri].reg] |= cm[ri].bit;
        return;
    }
    if (bg->board == BD_DL2) {          /* Dragon's Lair II : port 201, actif a l'etat bas */
        static const uint8_t dm[RI_COUNT] = { [RI_UP] = 0x01, [RI_DOWN] = 0x02, [RI_LEFT] = 0x04, [RI_RIGHT] = 0x08,
                                              [RI_START1] = 0x10, [RI_START2] = 0x20, [RI_BUTTON1] = 0x40 };
        /* une pression = une piece (le credit s affiche tout de suite, voir coin_field) */
        if (ri == RI_COIN1) { if (down && b.coin_q < 16) b.coin_q++; return; }
        if (!dm[ri]) return;
        if (down) b.in[0] &= (uint8_t)~dm[ri]; else b.in[0] |= dm[ri];
        return;
    }
    if (bg->board == BD_TQ) { tq_input(ri, down); return; }
    if (bg->board == BD_FFOX) { ff_input(ri, down); return; }
    if (bg->board == BD_CUBE) { cqst_input(ri, down); return; }
    if (bg->board == BD_BADL) {         /* 1800 : 01 piece, 08 START1, 10 START2, 20 tir (actifs a 0) */
        uint8_t bit = ri == RI_START1 ? 0x08 : ri == RI_START2 ? 0x10 : ri == RI_BUTTON1 ? 0x20 : 0;
        if (ri == RI_COIN1) { if (down && b.coin_q < 4) b.coin_q++; return; }
        if (!bit) return;
        if (down) b.in[0] &= (uint8_t)~bit; else b.in[0] |= bit;
        return;
    }
    if (bg->board == BD_GTLB) {         /* Gottlieb : IN1 (pieces, starts) et IN4 (manette), actifs a 1 */
        uint8_t m1 = 0, m4 = 0;
        bool uvt = !strcmp(bg->id, "uvt");
        switch (ri) {
        case RI_UP: m4 = 0x01; break;
        case RI_DOWN: m4 = 0x02; break;
        case RI_LEFT: m4 = 0x04; break;
        case RI_RIGHT: m4 = 0x08; break;
        case RI_BUTTON1: m4 = uvt ? 0x10 : 0x80; break;   /* M.A.C.H. 3 : gachette (0x40/0x80), missiles (0x20) */
        case RI_BUTTON2: m4 = uvt ? 0x20 : 0x20; break;
        case RI_SKILL1: m4 = uvt ? 0x40 : 0; break;
        case RI_START1: m1 = 0x40; break;
        case RI_START2: m1 = 0x80; break;
        case RI_COIN1: if (down && b.coin_q < 4) b.coin_q++; return;
        default: return;
        }
        if (m1) { if (down) b.in[0] |= m1; else b.in[0] &= (uint8_t)~m1; }
        if (m4) { if (down) b.in[1] |= m4; else b.in[1] &= (uint8_t)~m4; }
        return;
    }
    if (bg->board == BD_GPW) {          /* GP World : volant, boite, pedales */
        switch (ri) {
        case RI_LEFT:  b.steer_dir = down ? -1 : 0; return;
        case RI_RIGHT: b.steer_dir = down ? 1 : 0; return;
        case RI_UP:    if (down) b.gear = 0x00; return;        /* rapport haut */
        case RI_DOWN:  if (down) b.gear = 0xFF; return;        /* rapport bas */
        case RI_BUTTON1: b.accel = down ? 0xFF : 0x00; return;
        case RI_BUTTON2: b.brake = down ? 0xFF : 0x00; return;
        case RI_START1: if (down) b.in[0] &= (uint8_t)~0x10; else b.in[0] |= 0x10; return;
        case RI_COIN1: if (down && b.coin_q < 4) b.coin_q++; return;
        default: return;
        }
    }
    const m_t *m = bg->board == BD_SDQ ? sdq_m : bg->board == BD_ESH ? esh_m : bg->board == BD_ISTL ? istl_m :
                   bg->board == BD_BEGA ? (!strcmp(bg->id, "bega") ? begab_m : bega_m) : sega_m;
    if (ri == RI_COIN1) { if (down && b.coin_q < 4) b.coin_q++; return; }
    if (m[ri].reg < 0 || !m[ri].bit) return;
    uint8_t *r = &b.in[m[ri].reg];
    bool active_high = bg->board == BD_ISTL && !(m[ri].reg == 1 && m[ri].bit == 0x20);
    uint8_t bit = m[ri].bit;
    if (!strcmp(bg->id, "cobraab") && ri == RI_START2) bit = 0x20;   /* Cobra : START2 / bouton 2 */
    if (down == active_high) *r |= bit; else *r &= (uint8_t)~bit;
}

/* ------------------------------------------------------------------ */
/* Konami Badlands (GX455)                                             */
/*   0000 R DSW1 | 0800 R DSW2, W commande LD-V1000 | 1000 R etat LD-V1000 */
/*   1004/1006/1007 W bit 0 : NMI (echange lecteur) / IRQ / FIRQ autorisees */
/*   1800 R entrees (actives a 0), W SN76496 | 4000-47FF tuiles 64x32 | 5800 chien de garde */
/* ------------------------------------------------------------------ */
#define BL_FIRQ_PER_FIELD 8
static uint8_t bl_irq_en, bl_firq_en;
static uint16_t bl_vec_irq, bl_vec_firq;
static uint8_t bl_rd(void *u, uint16_t a)
{
    (void)u;
    if (a >= 0x4000) return rg[R_CPU0][a];
    switch (a & 0xF800) {
    case 0x0000: return b.dip[0];
    case 0x0800: return b.dip[1];
    case 0x1000: return b.in_latch;
    case 0x1800: return b.in[0];
    }
    return 0xFF;
}
static void bl_wr(void *u, uint16_t a, uint8_t v)
{
    (void)u;
    if (a >= 0x4000) { if (a < 0x4C00) rg[R_CPU0][a] = v; return; }
    switch (a) {
    case 0x0800: b.out_latch = v; return;
    case 0x1003: b.bgctl = v; return;                   /* superposition transparente (?) */
    case 0x1004: b.nmi_en = v & 1; return;
    case 0x1006: bl_irq_en = v & 1; if (!bl_irq_en) m6809_set_irq(&bc, 0); return;
    case 0x1007: bl_firq_en = v & 1; if (!bl_firq_en) m6809_set_firq(&bc, 0); return;
    case 0x1800: sn_write(&sn[0], bitrev(v)); return;   /* bus de donnees du SN76496 cable a l'envers (banc : 80 01 90 91 92... = decroissance) */
    }
}
static void bl_palette(void)
{
    for (int i = 0; i < 16; i++) {
        uint8_t c = rg[R_PROM][i];
        int r = w3(c & 1, (c >> 1) & 1, (c >> 2) & 1);
        int g = w3((c >> 3) & 1, (c >> 4) & 1, (c >> 5) & 1);
        int bl = ((c >> 6) & 1 ? 0x47 : 0) + ((c >> 7) & 1 ? 0x97 : 0);
        pal565[i] = rgb565(r, g, bl);
        pal_opaque[i] = (uint8_t)(i != 0);              /* couleur 0 : la video passe */
    }
}
static void bl_start(void)
{
    sn_init(&sn[0], 1536000);
    bl_palette();
    memset(&bc, 0, sizeof(bc));
    bc.read = bl_rd; bc.write = bl_wr;
    m6809_reset(&bc);
    bl_vec_irq = (uint16_t)((rg[R_CPU0][0xFFF8] << 8) | rg[R_CPU0][0xFFF9]);
    bl_vec_firq = (uint16_t)((rg[R_CPU0][0xFFF6] << 8) | rg[R_CPU0][0xFFF7]);
    bl_irq_en = bl_firq_en = 0;
    b.nmi_en = 0;
    b.in[0] = 0xFF;
}
static void bl_run(unsigned long lim)
{
    while (bc.cyc < lim) {
        unsigned long c0 = bc.cyc;
        m6809_step(&bc);
        if (bc.cyc == c0) bc.cyc += 2;
        if (bc.pc == bl_vec_irq) m6809_set_irq(&bc, 0);       /* ligne tenue jusqu'a la prise en compte */
        if (bc.pc == bl_vec_firq) m6809_set_firq(&bc, 0);
    }
}
static void bl_run_field(void)
{
    const uint32_t fc = 1536000u * 1000u / 59940u;
    disc_field();
    b.in_latch = ldv_read();
    ldv_write(b.out_latch);
    bc.cyc = 0;
    if (b.nmi_en) m6809_nmi(&bc);                        /* echange avec le lecteur */
    for (int k = 0; k < BL_FIRQ_PER_FIELD; k++) {
        if (bl_firq_en) m6809_set_firq(&bc, 1);
        if (k == BL_FIRQ_PER_FIELD / 2 && bl_irq_en) m6809_set_irq(&bc, 1);   /* strobe de commande du lecteur */
        bl_run((unsigned long)fc * (k + 1) / BL_FIRQ_PER_FIELD);
    }
}
static bool bl_blank(int tx, int ty)
{
    const uint8_t *t = rg[R_GFX1] + rg[R_CPU0][0x4000 + ty * 64 + tx + 4] * 32;
    for (int i = 0; i < 32; i++) if (t[i]) return false;
    return true;
}
static void bl_draw(void)
{
    const uint8_t *vr = rg[R_CPU0] + 0x4000, *gfx = rg[R_GFX1];
    hud_plan(32, 36, bl_blank);
    for (int ty = 0; ty < 32; ty++)
        for (int tx = 0; tx < 36; tx++) {          /* colonnes 4 a 39 visibles (288 points) */
            hud_tile(tx, ty);
            const uint8_t *t = gfx + vr[ty * 64 + tx + 4] * 32;
            for (int y = 0; y < 8; y++)
                for (int x = 0; x < 8; x++) {
                    uint8_t byte = t[y * 4 + (x >> 1)];
                    int pix = (x & 1) ? (byte & 15) : (byte >> 4);
                    if (pix) put(tx * 8 + x, ty * 8 + y, (uint16_t)pix);
                }
        }
    hud_ox = hud_oy = 0;
}

/* ------------------------------------------------------------------ */
/* Atari Firefox (1984)                                                */
/*   6809 1,79 MHz : 0000 RAM, 1000 tuiles 64x64, 2000 sprites (4 banques), */
/*   2800/2C00 palettes R,G,B (B bits 1-0 = opacite), 3000 ROM en banques,  */
/*   4000 NOVRAM, 4100-4107 lectures, 4200-42A0 ecritures.                 */
/*   Lecteur Philips VP-931 : commandes de 3 octets (Fd dd dd = aller a     */
/*   l'image, 00 F0 nn = reculer de nn pistes, 00 E0 nn = avancer),         */
/*   reponse de 6 octets par image (Fd dd dd = numero d'image) par FIRQ.    */
/*   Son : 6502 1,79 MHz, RIOT 6532, 4 POKEY, voix TMS5220 (tms5220.c).     */
/* ------------------------------------------------------------------ */
typedef struct {
    uint8_t  bank, sbank, latch0, dsklatch, dread, cmd[3], ncmd, jumped;
    uint8_t  q[16], qh, qn;
    uint8_t  adc[2], adc_ch, adc_val;
    uint8_t  snd1, snd2, pend1, pend2, snd_reset;
    int8_t   dx, dy;                      /* manche (croix) */
    uint8_t  hold_x, hold_y;
    /* RIOT 6532 */
    uint8_t  ra_ddr, rb_ddr, ra_out, rb_out, r_ifr, r_tie, r_pa7_en, r_pa7_pos, r_last_pa7;
    int32_t  r_timer; uint16_t r_div; uint8_t r_exp;
    uint32_t snd_cyc;
} ff_t;
static ff_t ff;
static uint32_t *ff_lut;                    /* couleur x opacite (0-3), champs V<<21 R<<11 B */
static uint16_t *ff_pal; static uint8_t *ff_alpha;      /* alloues par ff_start (memoire statique = moins d'arene) */
static m6502 fs;                            /* 6502 son */

static void ff_disc_cmd(void)
{
    brd_cmd_log[brd_cmd_pos++ & 127] = ((uint32_t)ff.cmd[0] << 24) | ((uint32_t)ff.cmd[1] << 16) | ((uint32_t)ff.cmd[2] << 8) | (b.fields & 0xFF);
    const uint8_t *c = ff.cmd;
    if ((c[0] & 0xF0) == 0xF0) {               /* recherche : numero d'image en BCD (5 chiffres) */
        b.frame = (c[0] & 7) * 10000 + (c[1] >> 4) * 1000 + (c[1] & 15) * 100 + (c[2] >> 4) * 10 + (c[2] & 15);
        b.playing = 1; ff.jumped = 1;
    } else if (c[0] == 0 && (c[1] == 0xF0 || c[1] == 0xE0)) {   /* saut de pistes : F0 arriere, E0 avant */
        int n = (c[2] >> 4) * 10 + (c[2] & 15);
        if (c[1] == 0xF0) n = -n;
        /* 1re trame de l'image : saut immediat ; 2e trame : l'image suivante est cur + 1 + n (image fixe = reculer de 1) */
        if (b.fields & 1) { b.frame += 1 + n; ff.jumped = 1; } else b.frame += n;
        if (b.frame < 0) b.frame = 0;
        b.playing = 1;
    }
}
static void ff_push(uint8_t v) { if (ff.qn < 16) { ff.q[(ff.qh + ff.qn) & 15] = v; ff.qn++; } }
static uint8_t ffb(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

__attribute__((section(".text.ffhot"))) static uint8_t ff_rd(void *u, uint16_t a)
{
    (void)u;
    uint8_t *m = rg[R_CPU0];
    if (a < 0x3000) return m[a];
    if (a < 0x4000) {
        uint32_t o;
        if (ff.bank < 4) o = 0x10000u + ff.bank * 0x1000u;
        else if (ff.bank >= 16 && ff.bank < 24) o = 0x14000u + (ff.bank - 16u) * 0x1000u - (ff.bank >= 22 ? 0x2000u : 0);
        else return 0xFF;
        return m[o + (a & 0xFFF)];
    }
    if (a < 0x4100) return m[a];
    if (a < 0x4200) switch (a & 7) {
        case 0: return b.in[0];
        case 1: return (uint8_t)((b.in[1] & 0x1F) | (ff.pend1 ? 0x80 : 0) | (ff.pend2 ? 0x40 : 0) | (b.vblank ? 0x20 : 0));
        case 2: return (uint8_t)(0x1F | 0x40 | (ff.qn ? 0 : 0x80));
        case 3: return b.dip[0];
        case 4: return b.dip[1];
        case 5: return ff.dread;
        case 6: ff.pend2 = 0; return ff.snd2;
        default: return ff.adc_val;
    }
    if (a >= 0x4400) return m[a];
    return 0xFF;
}
static void ff_snd_reset(bool on);
__attribute__((section(".text.ffhot"))) static void ff_wr(void *u, uint16_t a, uint8_t v)
{
    (void)u;
    uint8_t *m = rg[R_CPU0];
    if (a < 0x2B00 || (a >= 0x2C00 && a < 0x2F00)) { m[a] = v; return; }
    if (a < 0x3000) { ff.sbank = v & 3; return; }
    if (a >= 0x4000 && a < 0x4100) { m[a] = v; return; }
    if ((a & 0xFF00) != 0x4200) return;
    switch (a & 0xB8) {
    case 0x00: m6809_set_irq(&bc, 0); break;
    case 0x08: m6809_set_firq(&bc, 0); break;
    case 0x18: if (ff.qn) { ff.dread = ff.q[ff.qh]; ff.qh = (ff.qh + 1) & 15; ff.qn--; } break;
    case 0x20: case 0x28: ff.adc_ch = a & 3; ff.adc_val = ff.adc_ch < 2 ? ff.adc[ff.adc_ch] : 0x80; break;
    case 0x80: {
        int bit = a & 7, old = (ff.latch0 >> bit) & 1, nw = v >> 7;
        if (nw) ff.latch0 |= (uint8_t)(1 << bit); else ff.latch0 &= (uint8_t)~(1 << bit);
        if (bit == 7 && old && !nw) { ff.cmd[ff.ncmd++] = ff.dsklatch; if (ff.ncmd == 3) { ff_disc_cmd(); ff.ncmd = 0; } }
        if (bit == 1 && old != nw) ff_snd_reset(nw != 0);
        if (bit == 4) b.audio2 = (uint8_t)nw;
        if (bit == 5) b.audio1 = (uint8_t)nw;
        break;
    }
    case 0x90: ff.bank = v & 0x1F; break;
    case 0x98: ff.snd1 = v; ff.pend1 = 1; if (!ff.snd_reset) m6502_nmi(&fs); break;
    case 0xA0: ff.dsklatch = v; break;
    }
}

/* ---- son : 6502 + RIOT 6532 + 4 POKEY ---- */
/* Les POKEY recoivent jusqu'a ~120 ecritures par image (enveloppes) : le son est calcule au fur et a mesure du
   6502, dans une file videe par brd_mix (avant : seuls les derniers reglages de l'image comptaient = son hache). */
enum { FF_FIFO = 2048, FF_VOICE = 512 };
static int16_t *ff_fifo;
static tms5220 *ff_tms;                     /* voix */
static int ff_fn, ff_fpos;       /* echantillons en file / deja faits dans la trame */
static void ff_snd_to(int pos)
{
    int n = pos - ff_fpos;
    if (!ff_fifo || n < 16) return;
    ff_fpos = pos;
    if (n > FF_FIFO - ff_fn) n = FF_FIFO - ff_fn;
    if (n <= 0) return;
    memset(ff_fifo + ff_fn, 0, (size_t)n * 2);
    for (int k = 0; k < 4; k++) pokey_mix(&pk[k], ff_fifo + ff_fn, n, 22050, 160);
    if (ff_tms) tms5220_mix(ff_tms, ff_fifo + ff_fn, n, 22050, FF_VOICE);
    ff_fn += n;
}
static void ff_snd_mix(int16_t *buf, int n, int rate)
{
    int m = ff_fn < n ? ff_fn : n;
    for (int i = 0; i < n; i++) buf[i] = (int16_t)(buf[i] * 5 / 8);        /* disque : marge pour les bruitages */
    for (int i = 0; i < m; i++) { int32_t o = buf[i] + ff_fifo[i]; buf[i] = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o); }
    if (m < n) {
        for (int k = 0; k < 4; k++) pokey_mix(&pk[k], buf + m, n - m, rate, 160);
        if (ff_tms) tms5220_mix(ff_tms, buf + m, n - m, rate, FF_VOICE);
    }
    ff_fn -= m;
    if (ff_fn > 1100) ff_fn = 1100;                        /* jamais plus de ~50 ms de retard */
    if (ff_fn > 0) memmove(ff_fifo, ff_fifo + m, (size_t)ff_fn * 2);
}
static void ff_riot_irq(void) { m6502_set_irq(&fs, (ff.r_ifr & 0x80 && ff.r_tie) || (ff.r_ifr & 0x40 && ff.r_pa7_en)); }
static uint8_t ff_pa(void)
{
    /* PA7 = commande du 6809 en attente, PA6 = reponse non lue, PA4 = 1, PA2 = TMS5220 prete (0) */
    uint8_t in = (uint8_t)((ff.pend1 ? 0x80 : 0) | (ff.pend2 ? 0x40 : 0) | 0x10 | (ff_tms && !tms5220_ready(ff_tms) ? 4 : 0));
    return (uint8_t)((ff.ra_out & ff.ra_ddr) | (in & ~ff.ra_ddr));
}
static void ff_pa7_edge(void)
{
    uint8_t p7 = ff.pend1 ? 1 : 0;
    if (p7 != ff.r_last_pa7 && p7 == ff.r_pa7_pos) { ff.r_ifr |= 0x40; ff_riot_irq(); }
    ff.r_last_pa7 = p7;
}
__attribute__((section(".text.ffhot"))) static uint8_t ffs_rd(void *u, uint16_t a)
{
    (void)u;
    if (a < 0x0800) return rg[R_CPU1][a];
    if (a < 0x1000) {
        if (!(a & 0x80)) return rg[R_CPU1][0x0800 + (a & 0x7F)];     /* RAM du RIOT */
        uint8_t r = a & 0x1F;
        if (!(r & 4)) switch (r & 3) {
            case 0: return ff_pa();
            case 1: return ff.ra_ddr;
            case 2: return (uint8_t)((ff.rb_out & ff.rb_ddr) | (0x60 & ~ff.rb_ddr));   /* etat TMS5220 : tampon vide */
            default: return ff.rb_ddr;
        }
        if (r & 1) { uint8_t f = ff.r_ifr; ff.r_ifr &= (uint8_t)~0x40; ff_riot_irq(); return f; }
        ff.r_tie = (r & 8) != 0; ff.r_ifr &= (uint8_t)~0x80; ff_riot_irq();
        return ff.r_exp ? (uint8_t)ff.r_timer : (uint8_t)(ff.r_timer / ff.r_div);
    }
    if (a < 0x1800) { ff.pend1 = 0; ff_pa7_edge(); return ff.snd1; }
    if (a >= 0x2000 && a < 0x4000) return pokey_read(&pk[(a >> 11) & 3], (uint8_t)(a & 15));
    if (a >= 0xC000) return rg[R_CPU1][0x3000 + (a - 0xC000)];
    if (a >= 0x8000) return rg[R_CPU1][0x1000 + (a & 0x1FFF)];       /* 136026.128 vue 2 fois */
    return 0xFF;
}
static void ffs_wr(void *u, uint16_t a, uint8_t v)
{
    (void)u;
    if (a < 0x0800) { rg[R_CPU1][a] = v; return; }
    if (a < 0x1000) {
        if (!(a & 0x80)) { rg[R_CPU1][0x0800 + (a & 0x7F)] = v; return; }
        uint8_t r = a & 0x1F;
        if (!(r & 4)) switch (r & 3) {
            case 0: {          /* PA0 qui descend = octet du port B ecrit dans la puce de voix */
                const bool ws = (ff.ra_out & 1) && !(v & 1);
                ff.ra_out = v;
                if (ws && ff_tms) { ff_snd_to((int)(fs.cyc * 368u / (1789773u * 1000u / 59940u))); tms5220_write(ff_tms, ff.rb_out); }
                return;
            }
            case 1: ff.ra_ddr = v; return;
            case 2: ff.rb_out = v; return;
            default: ff.rb_ddr = v; return;
        }
        if (r & 0x10) {                    /* minuterie : diviseur 1/8/64/1024 */
            static const uint16_t dv[4] = { 1, 8, 64, 1024 };
            ff.r_div = dv[r & 3]; ff.r_timer = (int32_t)v * ff.r_div; ff.r_exp = 0; ff.r_tie = (r & 8) != 0;
            ff.r_ifr &= (uint8_t)~0x80; ff_riot_irq();
        } else { ff.r_pa7_en = (r & 2) != 0; ff.r_pa7_pos = r & 1; ff_riot_irq(); }
        return;
    }
    if (a >= 0x1800 && a < 0x2000) { ff.snd2 = v; ff.pend2 = 1; return; }
    if (a >= 0x2000 && a < 0x4000) { ff_snd_to((int)(fs.cyc * 368u / (1789773u * 1000u / 59940u)));
        pokey_write(&pk[(a >> 11) & 3], (uint8_t)(a & 15), v); }
}
static void ff_snd_reset(bool on)
{
    ff.snd_reset = on;
    if (on) { ff.pend1 = ff.pend2 = 0; if (ff_tms) tms5220_init(ff_tms); return; }
    memset(&fs, 0, sizeof(fs));
    fs.read = ffs_rd; fs.write = ffs_wr;
    m6502_reset(&fs);
}
__attribute__((section(".text.ffhot"))) static void ff_snd_run(unsigned long lim)
{
    if (ff.snd_reset) { fs.cyc = lim; return; }
    while (fs.cyc < lim) {
        unsigned long c0 = fs.cyc;
        /* boucle d'attente A02A-A097 (73 % du temps) : files vides -> saut jusqu'a l'interruption suivante */
        if (fs.pc == 0xA02A && !fs.nmi_pending && !fs.irq_line && !fs.irq_hold) {
            const uint8_t *r = rg[R_CPU1];
            if (r[0x4C6] == r[0x4C7] && r[0x4EA] == r[0x4EB]) {
                unsigned long n = lim - c0;
                if (!ff.r_exp && ff.r_timer >= 0 && n > (unsigned long)ff.r_timer + 1) n = (unsigned long)ff.r_timer + 1;
                fs.cyc += n;
            }
        }
        if (fs.cyc == c0) m6502_step(&fs);
        if (fs.cyc == c0) fs.cyc += 2;
        int32_t el = (int32_t)(fs.cyc - c0);
        ff.r_timer -= el;
        if (ff.r_timer < 0) {
            if (!ff.r_exp) { ff.r_exp = 1; ff.r_ifr |= 0x80; ff_riot_irq(); }
            ff.r_timer &= 0xFF;                            /* apres expiration : 1 par cycle */
        }
    }
}

static void ff_start(void)
{
    memset(&ff, 0, sizeof(ff));
    memset(rg[R_CPU0], 0, 0x4400);             /* RAM, video, NOVRAM */
    memset(rg[R_CPU1], 0, 0x0800);
    for (int k = 0; k < 4; k++) pokey_init(&pk[k], 1789773);
    ff_lut = (uint32_t *)gw_malloc(272 * 7); ff_pal = (uint16_t *)(ff_lut + 272); ff_alpha = (uint8_t *)(ff_pal + 272);
    ff_tms = (tms5220 *)gw_malloc(sizeof(tms5220)); if (ff_tms) tms5220_init(ff_tms);
    ff_fifo = (int16_t *)gw_malloc(FF_FIFO * sizeof(int16_t)); ff_fn = ff_fpos = 0;
    memset(&bc, 0, sizeof(bc));
    bc.read = ff_rd; bc.write = ff_wr;
    bc.mem = rg[R_CPU0]; bc.rd_lo = 0x3000; bc.rd_hi = 0x4400; bc.wr_lo = 0x2B00;
    m6809_reset(&bc);
    ff.latch0 = 0xFF; ff.r_div = 1; ff.r_timer = 0xFF;
    ff.adc[0] = 0x72; ff.adc[1] = 0x9C;      /* viseur au centre de l'ecran */
    vbi_raw = false;
    ff_snd_reset(true);
    ff_snd_reset(false);
    ff_blank_tables();
    b.in[0] = 0xFE; b.in[1] = 0x17;
    b.playing = 1; b.frame = 1;
}

static void ff_input(int ri, bool down)
{
    switch (ri) {
    case RI_UP:    ff.dy = down ? 1 : (ff.dy > 0 ? 0 : ff.dy); return;      /* haut = viseur vers le haut */
    case RI_DOWN:  ff.dy = down ? -1 : (ff.dy < 0 ? 0 : ff.dy); return;
    case RI_LEFT:  ff.dx = down ? -1 : (ff.dx < 0 ? 0 : ff.dx); return;
    case RI_RIGHT: ff.dx = down ? 1 : (ff.dx > 0 ? 0 : ff.dx); return;
    case RI_COIN1: if (down && b.coin_q < 3) b.coin_q += 2; return;      /* une partie = 2 pieces */
    default: break;
    }
    uint8_t bit = ri == RI_BUTTON1 ? 0x80 : ri == RI_BUTTON2 ? 0x40 : ri == RI_START1 ? 0x20 : ri == RI_START2 ? 0x10 : 0;
    if (!bit) return;
    if (down) b.in[0] &= (uint8_t)~bit; else b.in[0] |= bit;
}
static uint8_t ff_axis(uint8_t v, int8_t d, uint8_t *hold)
{
    /* la croix deplace le manche et il reste en place au relachement (viseur precis, comme une souris) ;
       vitesse croissante tant que la direction est tenue */
    if (!d) { *hold = 0; return v; }
    if (*hold < 24) (*hold)++;
    int x = v + d * (2 + *hold / 3);
    return (uint8_t)(x < 0x10 ? 0x10 : x > 0xF0 ? 0xF0 : x);
}

static void ff_run_field(void)
{
    const uint32_t fc = 1789773u * 1000u / 59940u;
    const int half = (int)(b.fields & 1);
    if (!half) {
        if (b.playing) { if (ff.jumped) ff.jumped = 0; else b.frame++; }
        ff.adc[0] = ff_axis(ff.adc[0], ff.dy, &ff.hold_y);   /* tangage */
        ff.adc[1] = ff_axis(ff.adc[1], ff.dx, &ff.hold_x);   /* lacet */
    }
    bc.cyc = 0; fs.cyc = 0;
    const int SL = 16;
    bool sent = false;
    for (int k = 0; k < SL; k++) {
        const unsigned long lim = (unsigned long)fc * (k + 1) / SL;
        b.vblank = (uint8_t)(k < 2);                       /* a chaque trame */
        if (!(k & 3)) m6809_set_irq(&bc, 1);               /* 4 IRQ par trame (DDB2 : 4 phases, la 0 au VBLANK) */
        if (!sent && k == 2) {                             /* code d'image : F = 1re trame, A = 2e trame */
            sent = true;
            int32_t f = b.frame < 0 ? 0 : b.frame;
            uint8_t b0 = (uint8_t)((half ? 0xA0 : 0xF0) | ((f / 10000) & 7)), b1 = ffb((int)(f / 100 % 100)), b2 = ffb((int)(f % 100));
            ff_push(b0); ff_push(b1); ff_push(b2); ff_push(b0); ff_push(b1); ff_push(b2);
            m6809_set_firq(&bc, 1);
        }
        bool idle = false;
        while (bc.cyc < lim) {
            unsigned long c0 = bc.cyc;
            /* boucle principale 4807 : tire un nombre au hasard en attendant la trame (bit 0 de $6D) ->
               un seul tirage par tranche, puis saut */
            if (bc.pc == 0x4807 && !(rg[R_CPU0][0x6D] & 1) && !bc.irq_line && !bc.firq_line) {
                if (idle) { bc.cyc = lim; break; }
                idle = true;
            }
            m6809_step(&bc);
            if (bc.cyc == c0) bc.cyc += 2;
        }
        ff_snd_run(lim);
    }
    ff_snd_to(368); ff_fpos = 0;
}

/* ---- image : 368 x 480 (x 56-423) ramene a 320 x 240 ---- */
/* Sprites : 5 plans x 1024 blocs de 32 octets (160 Ko) ; seuls les blocs non vides et distincts sont gardes
   (~87 Ko) + un index par plan (10 Ko). Sinon la memoire manquait et le jeu ne demarrait pas. */
static uint8_t *ff_sblk; static uint16_t *ff_sidx;
static bool ff_load_spr(const char *bios_dir, char *err, int errlen)
{
    uint32_t cap = 3072, n = 0;
    if (!ff_sidx) ff_sidx = (uint16_t *)gw_malloc(5 * 1024 * sizeof(uint16_t));
    if (!ff_sblk) ff_sblk = (uint8_t *)gw_malloc(cap * 32);
    uint8_t *buf = (uint8_t *)gw_malloc(0x4000);
    uint16_t *hash = (uint16_t *)gw_malloc(4096 * sizeof(uint16_t));
    bool ok = ff_sidx && ff_sblk && buf && hash;
    if (!ok) snprintf(err, errlen, "not enough memory (sprites)");
    if (ok) { memset(ff_sidx, 0xFF, 5 * 1024 * sizeof(uint16_t)); memset(hash, 0xFF, 4096 * sizeof(uint16_t)); }
    for (int i = 0; ok && i < 24 && bg->f[i].file; i++) {
        const rf_t *f = &bg->f[i];
        if (f->region != R_SPR) continue;
        char dir[200];
        snprintf(dir, sizeof(dir), "%s/%s", bios_dir, bg->dir);
        FILE *fp = rom_open_ci(dir, f->file);
        if (!fp) { snprintf(err, errlen, "missing ROM: %s/%s", dir, f->file); ok = false; break; }
        size_t r = fread(buf, 1, 0x4000, fp);
        fclose(fp);
        if (r != 0x4000) { snprintf(err, errlen, "ROM too short: %s", f->file); ok = false; break; }
        const int k = (int)(f->off >> 15), c0 = (int)((f->off >> 14) & 1) * 512;
        for (int j = 0; j < 512; j++) {
            const uint8_t *blk = buf + j * 32;
            uint32_t h = 2166136261u; bool z = true;
            for (int q = 0; q < 32; q++) { h = (h ^ blk[q]) * 16777619u; z &= blk[q] == 0; }
            if (z) continue;                                   /* bloc vide */
            uint32_t slot = h & 4095;
            while (hash[slot] != 0xFFFF && memcmp(ff_sblk + hash[slot] * 32u, blk, 32)) slot = (slot + 1) & 4095;
            if (hash[slot] == 0xFFFF) {
                if (n == cap) {
                    uint8_t *nb = (uint8_t *)gw_realloc(ff_sblk, (cap + 512) * 32);
                    if (!nb || n >= 4000) { snprintf(err, errlen, "not enough memory (sprites)"); ok = false; break; }
                    ff_sblk = nb; cap += 512;
                }
                memcpy(ff_sblk + n * 32u, blk, 32);
                hash[slot] = (uint16_t)n++;
            }
            ff_sidx[k * 1024 + c0 + j] = hash[slot];
        }
    }
    if (buf) gw_free(buf);
    if (hash) gw_free(hash);
    if (ok && n < cap) { uint8_t *nb = (uint8_t *)gw_realloc(ff_sblk, (n ? n : 1) * 32); if (nb) ff_sblk = nb; }
    return ok;
}

static uint8_t ff_tblank[256 / 8];          /* tuiles vides (1 bit chacune) */
static void ff_blank_tables(void)
{
    memset(ff_tblank, 0, sizeof(ff_tblank));
    for (int t = 0; t < 256; t++) {
        bool e = true;
        for (int i = 0; i < 32 && e; i++) e = rg[R_GFX1][t * 32 + i] == 0;
        if (e) ff_tblank[t >> 3] |= (uint8_t)(1 << (t & 7));
    }
}
#define FF_FILL 16                          /* fond = couleur 0 des sprites (flash jaune, ecrans unis) */
/* une ligne (0-479) de l'image 368 points : numeros de couleur ; renvoie vrai si autre chose que le fond */
typedef struct { int ns, nt, trow; uint8_t spr[32], col[46], code[46]; } ff_vis_t;   /* sprites actifs, tuiles non vides de la rangee */
static bool ff_line(int y, uint16_t *ln, int *px0, int *px1, ff_vis_t *vis, bool *dirty)
{
    const uint8_t *m = rg[R_CPU0], *sp = m + 0x2000 + ff.sbank * 512;
    int lo = 368, hi = 0;                    /* colonnes touchees [lo, hi) */
    if (*dirty) { uint32_t *w = (uint32_t *)ln; for (int x = 0; x < 184; x++) w[x] = FF_FILL * 0x10001u; *dirty = false; }
    for (int q = 0; q < vis->ns; q++) {      /* sprites : 8 tuiles 16x16 empilees vers le haut */
        const uint8_t *e = sp + vis->spr[q] * 16;
        const int X = e[2] | ((e[0] & 2) << 7), t = y - 500 + (e[1] | ((e[0] & 1) << 8));
        if (t > 15 || t < -112) continue;
        const int r = t < 0 ? (15 - t) >> 4 : 0;
        int py = t + 16 * r;
        if (r > 7 || py > 15) continue;
        const int x0 = X + 8 - 56;
        if (x0 >= 368 || x0 <= -16) continue;
        if (e[0] & 0x10) py = 15 - py;
        const int code = ((e[0] >> 6) << 8) | e[15 - r], col = FF_FILL + ((e[0] >> 2) & 3) * 64;
        uint16_t pl[5]; uint16_t nz = 0;
        for (int k = 0; k < 5; k++) {
            const uint16_t bk = ff_sidx[k * 1024 + code];
            if (bk == 0xFFFF) { pl[k] = 0; continue; }
            const uint8_t *g = ff_sblk + bk * 32u + py * 2;
            pl[k] = (uint16_t)((g[0] << 8) | g[1]); nz |= pl[k];
        }
        if (!nz) continue;
        if (x0 < lo) lo = x0 < 0 ? 0 : x0;
        if (x0 + 16 > hi) hi = x0 + 16 > 368 ? 368 : x0 + 16;
        for (int px = 0; px < 16; px++) {
            const int sh = (e[0] & 0x20) ? px : 15 - px;
            if (!((nz >> sh) & 1) || (unsigned)(x0 + px) >= 368u) continue;
            int pen = 0;
            for (int k = 0; k < 5; k++) pen |= ((pl[k] >> sh) & 1) << (4 - k);
            ln[x0 + px] = (uint16_t)(col + pen);
        }
    }
    const uint8_t *tg = rg[R_GFX1] + (y & 7) * 4;
    if (vis->trow != (y >> 3)) {
        const uint8_t *tr = m + 0x1000 + (y >> 3) * 64 + 7;
        vis->trow = y >> 3; vis->nt = 0;
        for (int tx = 0; tx < 46; tx++) {
            const int code = tr[tx];
            if (ff_tblank[code >> 3] & (1 << (code & 7))) continue;
            vis->col[vis->nt] = (uint8_t)tx; vis->code[vis->nt++] = (uint8_t)code;
        }
    }
    for (int q = 0; q < vis->nt; q++) {      /* tuiles 8x8 par-dessus */
        const int tx = vis->col[q], code = vis->code[q];
        const uint8_t *t = tg + code * 32;
        uint16_t *o = ln + tx * 8;
        if (tx * 8 < lo) lo = tx * 8;
        if (tx * 8 + 8 > hi) hi = tx * 8 + 8;
        for (int k = 0; k < 4; k++, o += 2) {
            if (t[k] >> 4) o[0] = t[k] >> 4;
            if (t[k] & 15) o[1] = t[k] & 15;
        }
    }
    if (lo < *px0) *px0 = lo;
    if (hi > *px1) *px1 = hi;
    *dirty = hi > lo;
    return hi > lo;
}
/* Video convertie depuis le CHD avec ses 524 lignes (bande verte = lignes techniques du disque en haut) :
   la borne n'affiche que 480 lignes a partir de la 44e -> lignes 20-239 etirees sur tout l'ecran. */
static void vbi_zoom(void)
{
    if (!vbi_raw) {
        const uint16_t p = fbp[2 * 320 + 160], q = fbp[4 * 320 + 80];
        #define VBI_GREEN(c) (((c) >> 11) < 6 && (((c) >> 5) & 63) > 24 && ((c) & 31) < 6)
        if (!VBI_GREEN(p) || !VBI_GREEN(q)) return;
        vbi_raw = true;
    }
    for (int y = 0; y < 240; y++) memmove(fbp + y * 320, fbp + (20 + y * 11 / 12) * 320, 640);
}
static void ff_draw(void)
{
    const uint8_t *m = rg[R_CPU0];
    uint16_t l0[368] __attribute__((aligned(4))), l1[368] __attribute__((aligned(4)));
    vbi_zoom();
    for (int i = 0; i < 16 + 256; i++) {
        const uint8_t *c = i < 16 ? m + 0x2C00 + i : m + 0x2800 + (i - 16);
        const uint8_t a = i ? (uint8_t)(c[0x200] & 3) : 0;
        const uint16_t p = rgb565(c[0], c[0x100], c[0x200]);
        ff_pal[i] = p; ff_alpha[i] = a;
        ff_lut[i] = (((uint32_t)p | ((uint32_t)p << 16)) & 0x07E0F81Fu) * a;
    }
    /* lettres : fond = couleur 1, halo = 7, coeur = 12 (noir, 1 point de large : illisible en 320x240) ->
       coeur de la couleur du texte (blanc si le halo est transparent), fond jamais totalement transparent */
    #define FF_SET(i, c, al) (ff_pal[i] = (c), ff_alpha[i] = (al), ff_lut[i] = (((uint32_t)(c) | ((uint32_t)(c) << 16)) & 0x07E0F81Fu) * (al))
    if (ff_pal[12] == 0 && ff_alpha[12] == 3) {
        if (ff_alpha[7] < 2) FF_SET(7, 0xFFFF, 2);
        const uint16_t c7 = ff_pal[7];
        FF_SET(12, c7, 3);
        if (ff_alpha[1] == 0) FF_SET(1, 0, 2);
    }
    const uint8_t fa = ff_alpha[FF_FILL];
    ff_vis_t vis; vis.ns = vis.nt = 0; vis.trow = -1;
    bool dirt0 = true, dirt1 = true;
    for (int q = 0; q < 32; q++) { const uint8_t *e = m + 0x2000 + ff.sbank * 512 + q * 16; if (e[2] || (e[0] & 2)) vis.spr[vis.ns++] = (uint8_t)q; }
    for (int yo = 0; yo < 240; yo++) {
        int lo = 368, hi = 0;
        ff_line(yo * 2, l0, &lo, &hi, &vis, &dirt0);
        ff_line(yo * 2 + 1, l1, &lo, &hi, &vis, &dirt1);
        uint16_t *d = fbp + yo * 320;
        /* seules les colonnes touchees sont melangees point par point ; ailleurs = fond */
        int xa = 320, xb = 320;
        if (hi > lo) { xa = lo * 320 / 368 - 2; xb = hi * 320 / 368 + 2; if (xa < 0) xa = 0; if (xb > 320) xb = 320; }
        if (fa) {
            const uint16_t c = ff_pal[FF_FILL];
            const uint32_t fl = ff_lut[FF_FILL];
            for (int x = 0; x < 320; x++) {
                if (x == xa) { x = xb; if (x >= 320) break; }
                if (fa == 3) { d[x] = c; continue; }
                uint32_t acc = fl + (((uint32_t)d[x] | ((uint32_t)d[x] << 16)) & 0x07E0F81Fu) * (3u - fa);
                const uint32_t B = ((acc & 0x7FF) * 171) >> 9, R = (((acc >> 11) & 0x3FF) * 171) >> 9, G = ((acc >> 21) * 171) >> 9;
                d[x] = (uint16_t)((R << 11) | (G << 5) | B);
            }
        }
        /* chaque point = moyenne de 2 x 2 points de la borne (368x480 -> 320x240) */
        for (int x = xa, a16 = xa * 368; x < xb; x++, a16 += 368) {
            const int a = a16 / 320, b2 = (a16 + 367) / 320;
            const int p0 = l0[a], p1 = l0[b2], p2 = l1[a], p3 = l1[b2];
            uint32_t w, acc;
            if (p0 == p1 && p0 == p2 && p0 == p3) {
                w = ff_alpha[p0];
                if (!w) continue;
                if (w == 3) { d[x] = ff_pal[p0]; continue; }
                w *= 4; acc = ff_lut[p0] * 4;
            } else {
                w = (uint32_t)ff_alpha[p0] + ff_alpha[p1] + ff_alpha[p2] + ff_alpha[p3];
                if (!w) continue;
                acc = ff_lut[p0] + ff_lut[p1] + ff_lut[p2] + ff_lut[p3];
            }
            acc += (((uint32_t)d[x] | ((uint32_t)d[x] << 16)) & 0x07E0F81Fu) * (12 - w);
            const uint32_t B = ((acc & 0x7FF) * 171) >> 11, R = (((acc >> 11) & 0x3FF) * 171) >> 11, G = ((acc >> 21) * 171) >> 11;
            d[x] = (uint16_t)((R << 11) | (G << 5) | B);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Execution                                                           */
/* ------------------------------------------------------------------ */
static uint32_t cpu_hz(void)
{
    switch (bg->board) {
    case BD_SDQ:  return 2500000;
    case BD_CLIFF: return 4000000;
    case BD_DL2: return 10000000;
    case BD_GTLB: return 5000000;
    case BD_TQ: return 4000000;
    case BD_BADL: return 1536000;
    case BD_FFOX: return 1789773;
    case BD_SEGA: case BD_SEGAH: case BD_GPW: return 5000000;   /* GP World : comme Hypseus (5 MHz) */
    case BD_ESH: case BD_ISTL: return 3072000;
    default: return 2500000;          /* Data East */
    }
}

static void z_run(z80 *z, unsigned long until)
{
    while (z->cyc < until) {
        unsigned long c0 = z->cyc;
        z80_step(z);
        if (z->cyc == c0) z->cyc += 4;
    }
}
#ifdef BRD_TRACE
uint32_t pchist[0x10000];
#endif
/* une interruption peut-elle etre prise a la prochaine instruction ? */
static bool m_irq_possible(const m6502 *c) { return c->nmi_pending || ((c->irq_line || c->irq_hold) && !(c->p & 0x04)); }
/* JMP sur lui-meme (attente d'interruption, ex. 6502 son de Bega : JMP $E043) */
static bool m_selfjmp(m6502 *c)
{
    if (c->read(c->userdata, c->pc) != 0x4C) return false;
    uint16_t t = (uint16_t)(c->read(c->userdata, (uint16_t)(c->pc + 1)) | (c->read(c->userdata, (uint16_t)(c->pc + 2)) << 8));
    return t == c->pc;
}
/* attente d'une case de page zero changee par l'interruption : LDA zp / CMP #n / Bcc vers le LDA
   (6502 son de Road Blaster : LDA $12 / CMP #2 / BCC, 97 % de son temps) */
static bool m_zpwait(m6502 *c)
{
    uint16_t pc = c->pc;
    if (c->read(c->userdata, pc) != 0xA5 || c->read(c->userdata, (uint16_t)(pc + 2)) != 0xC9
        || c->read(c->userdata, (uint16_t)(pc + 5)) != 0xFA) return false;
    uint8_t v = c->read(c->userdata, c->read(c->userdata, (uint16_t)(pc + 1)));
    uint8_t n = c->read(c->userdata, (uint16_t)(pc + 3)), br = c->read(c->userdata, (uint16_t)(pc + 4));
    switch (br) {
    case 0x90: return v < n;    /* BCC */
    case 0xB0: return v >= n;   /* BCS */
    case 0xD0: return v != n;   /* BNE */
    case 0xF0: return v == n;   /* BEQ */
    }
    return false;
}
static void m_run(unsigned long until)
{
    while (mc.cyc < until) {
        /* attentes du VBLANK (Bega's Battle : LDA $1003 / BPL ou BMI sur elle-meme) : rien ne change
           pendant la boucle, on avance l'horloge au lieu d'emuler chaque tour (le 6502 y passait
           l'essentiel de son temps -> images irregulieres) */
        if (bg->board == BD_BEGA && mc.pc >= 0x4000 && mc.pc < 0xFFF0 && !m_irq_possible(&mc)) {
            const uint8_t *r = rg[R_CPU0] + mc.pc;
            if (r[0] == 0xAD && r[1] == 0x03 && r[2] == 0x10 && r[4] == 0xFB) {
                if (r[3] == 0x10 && mc.cyc >= 2900) { mc.cyc = until; break; }             /* attend le debut du VBLANK */
                if (r[3] == 0x30 && mc.cyc + 8 < 2900) { mc.cyc = until < 2900 ? until : 2900; continue; }   /* attend sa fin */
            }
        }
        unsigned long c0 = mc.cyc;
#ifdef BRD_TRACE
        pchist[mc.pc]++;
#endif
        m6502_step(&mc);
        if (mc.cyc == c0) mc.cyc += 2;
    }
}

/* ------------------------------------------------------------------ */
/* Bus : Gottlieb (M.A.C.H. 3 1983, Us vs. Them 1984) : 8088 5 MHz,    */
/* Pioneer PR-8210, tuiles + sprites 4 bpp, carte son rev2 (2 x 6502)  */
/* ------------------------------------------------------------------ */
FILE *rom_open_ci(const char *dir, const char *name);   /* rom_lair.c */
static struct {
    uint8_t  sel, search, aready, mach3, cmd_last, snd_last, snd_latch;
    uint8_t  cmd_irq, irq_d, irq_y;     /* ordre qui a declenche l'IRQ : lu par le 6502 meme si le 8088 a deja ecrit 00 */
    uint8_t  sctl, psg_latch, nmi_rate, dac, dacvol;
    uint16_t aoff;
    uint16_t flash[16]; uint8_t flash_t[16];   /* couleurs allumees 2 trames (viseur de M.A.C.H. 3) : gardees pour l'image suivante */
    int32_t  pkt_frame;
    uint32_t spr_q, dmask, ymask, nmi_acc;
    uint32_t abase;                     /* debut de l'enregistrement courant dans m3target.bin */
    uint8_t  dram[0x400], yram[0x400];
    uint8_t  abuf[1024];
} gt;
static FILE *gt_target;                 /* m3target.bin (donnees du canal audio droit), reste ouvert */
static char  gt_target_dir[200];
/* DAC : evenements dates dans la trame -> echantillons 22 050 Hz dans une file */
static uint16_t *gt_ev_t; static int16_t *gt_ev_v; static int gt_nev;   /* alloues par gt_start (memoire Singe) */
static int16_t *gt_fifo; static uint16_t gt_fh, gt_ft; static int16_t gt_dac_out, gt_last_smp;
static uint32_t gt_smp_acc;

static void gt_palette(int e)
{
    const uint8_t *p = rg[R_CPU0] + 0x5000 + e * 2;
    pal565[e] = rgb565(w4(p[1] & 15), w4(p[0] >> 4), w4(p[0] & 15));
    pal_opaque[e] = e != 0;
}
static int32_t gt_frame(void) { return gt.search ? 0 : b.frame; }
static void gt_ld_cmd(uint8_t v)
{
    if (v) brd_cmd_log[brd_cmd_pos++ & 127] = ((uint32_t)v << 24) | ((uint32_t)(b.fields & 0xFF) << 16) | ((uint32_t)b.frame & 0xFFFF);
    if (gt.mach3 && v == 0x24 && b.frame > 53 * 44) { gt.aready = 10; gt.aoff = 0; }   /* reprise du flux audio */
    if (v == gt.cmd_last) return;          /* le lecteur n'agit qu'au changement (0 = separateur) */
    gt.cmd_last = v;
    if ((v & 0xE0) != 0x20) return;
    uint8_t c = v & 0x1F;
    static const uint8_t dig[10] = { 0x01, 0x11, 0x09, 0x19, 0x05, 0x15, 0x0D, 0x1D, 0x03, 0x13 };
    for (int d = 0; d < 10; d++)
        if (c == dig[d]) { if (b.pr_seek && b.pr_nd < 5) b.pr_dig[b.pr_nd++] = (char)('0' + d); return; }
    switch (c) {
    case 0x14: if (!gt.search) { b.playing = 1; b.spd_num = b.spd_den = 1; } break;
    case 0x0A: b.playing = 0; break;
    case 0x04: b.playing = 0; b.frame++; break;
    case 0x12: b.playing = 0; if (b.frame > 0) b.frame--; break;
    case 0x0E: b.audio1 = !b.audio1; break;
    case 0x16: b.audio2 = !b.audio2; break;
    case 0x1A:
        if (!b.pr_seek) { b.pr_seek = 1; b.pr_nd = 0; }
        else {
            if (b.pr_nd) {
                int32_t f = 0;
                for (int i = 0; i < b.pr_nd; i++) f = f * 10 + (b.pr_dig[i] - '0');
                b.frame = f; b.playing = 0; b.spd_acc = 0;
                gt.search = gt.mach3 ? 4 : 20;   /* recherche (image 0, "disque pret" a 0) : Us vs Them verifie qu elle dure */
            }
            b.pr_seek = 0; b.pr_nd = 0;
        }
        break;
    default: break;
    }
}
static uint8_t gt_io_rd(int r)
{
    int32_t f = gt_frame();
    switch (r) {
    case 0: return b.dip[0];
    case 1: return b.in[0];
    case 4: return b.in[1];
    case 5: return (uint8_t)((((f / 10) % 10) << 4) | (f % 10));
    case 6: return (uint8_t)((((f / 1000) % 10) << 4) | ((f / 100) % 10));
    case 7:
        if (gt.sel) {
            uint8_t s = (uint8_t)(((f / 10000) & 7) | 0x10);
            if (gt.aready) s |= 0x08;
            if (f) s |= 0x20;                       /* image lue (lecture ou arret sur image) */
            if (gt.mach3 && (b.frame < 53 * 44 || gt.search)) s |= 0x80;
            return s;
        } else {
            uint8_t v = gt.abuf[1 + gt.aoff];
            if (++gt.aoff >= 1023) gt.aoff = 0;
            return v;
        }
    default: return 0;
    }
}
static void gt_snd_cmd(uint8_t v)
{
    if (v != gt.snd_last) gt_sw_log[gt_sw_pos++ & 63] = v;
    /* verrou transparent : toute valeur != FF passe ; IRQ seulement si l'ordre precedent etait FF */
    if (v != 0xFF) {
        gt.snd_latch = v;
        if (gt.snd_last == 0xFF) { m6502_set_irq(&mc, 1); m6502_set_irq(&ms, 1); gt.irq_d = gt.irq_y = 1; gt.cmd_irq = v; }
    }
    gt.snd_last = v;
}
static uint8_t gt_rd(void *u, uint32_t a)
{
    (void)u;
    a &= 0xFFFF;
    uint8_t *m = rg[R_CPU0];
    if (a < 0x3000) return m[a];
    if (a < 0x3800) return m[0x3000 + (a & 0xFF)];
    if (a < 0x4000) return m[0x3800 + (a & 0x3FF)];
    if (a < 0x5000) return m[a];
    if (a < 0x5800) return m[0x5000 + (a & 0x1F)];
    if (a < 0x6000) return gt_io_rd(a & 7);
    return m[a];
}
static void gt_wr(void *u, uint32_t a, uint8_t v)
{
    (void)u;
    a &= 0xFFFF;
    uint8_t *m = rg[R_CPU0];
    if (a < 0x3000) m[a] = v;
    else if (a < 0x3800) m[0x3000 + (a & 0xFF)] = v;
    else if (a < 0x4000) m[0x3800 + (a & 0x3FF)] = v;
    else if (a < 0x5000) m[a] = v;
    else if (a < 0x5800) { m[0x5000 + (a & 0x1F)] = v; gt_palette((int)((a & 0x1F) >> 1)); }
    else if (a < 0x6000) {
        switch (a & 7) {
        case 2: gt_snd_cmd(v); break;
        case 3: if (v != b.bgctl) brd_cmd_log[brd_cmd_pos++ & 127] = 0xEE000000u | ((uint32_t)v << 16) | (b.fields & 0xFFFF); b.bgctl = v; break;
        case 5: gt_ld_cmd(v); break;
        case 6: gt.sel = v & 1; break;
        default: break;
        }
    }
}
static uint8_t gt_in(void *u, uint16_t p) { (void)u; (void)p; return 0xFF; }
static void gt_out(void *u, uint16_t p, uint8_t v) { (void)u; (void)p; (void)v; }
static uint8_t gt_ack(void *u) { (void)u; return 0; }

/* 6502 "donnees" : RAM 0-3FF, DAC 4000/4001, ordre 8000-BFFF, ROM C000-FFFF */
static uint8_t gtd_rd(void *u, uint16_t a)
{
    (void)u;
    if (a < 0x4000) return gt.dram[a & 0x3FF];
    if (a >= 0xC000) return rg[R_CPU1][a & gt.dmask];
    if (a >= 0x8000) { m6502_set_irq(&mc, 0); if (gt.irq_d) { gt.irq_d = 0; return gt.cmd_irq; } return gt.snd_latch; }
    return 0xFF;
}
static void gtd_wr(void *u, uint16_t a, uint8_t v)
{
    (void)u;
    if (a < 0x4000) { gt.dram[a & 0x3FF] = v; return; }
    if (a < 0x8000) {
        if (a & 1) gt.dac = v; else gt.dacvol = v;
        if (gt_nev < 512) { gt_ev_t[gt_nev] = (uint16_t)mc.cyc; gt_ev_v[gt_nev] = (int16_t)(((int)gt.dac - 128) * gt.dacvol / 2); gt_nev++; }
    }
}
/* 6502 "voix" : RAM 0-3FF, SP0250 2000, controle 4000, SB2 6000, AY 8000, NMI A000, ordre A800, NMI dcpu B000 */
static void gt_sctl(uint8_t v)
{
    uint8_t old = gt.sctl;
    if ((old & 4) && !(v & 4)) {           /* front descendant de BDIR : ecriture dans l'AY */
        /* puce (bit 3) et BC1 (bit 4) pris dans la NOUVELLE valeur, comme sur la carte
           (avant : ancienne valeur -> ecritures vers la mauvaise puce, bip de M.A.C.H. 3) */
        ay_t *a = &ay[(v & 8) ? 0 : 1];
        if (v & 0x10) a->latch = gt.psg_latch & 15; else ay_write(a, a->latch, gt.psg_latch);
    }
    gt.sctl = v;
}
static uint8_t gty_rd(void *u, uint16_t a)
{
    (void)u;
    if (a < 0x2000) return gt.yram[a & 0x3FF];
    if (a >= 0xC000) return rg[R_CPU2][a & gt.ymask];
    if (a >= 0x6000 && a < 0x8000) return 0xFF;          /* SB2 : SP0250 pret (bit 7), interrupteur "Sound Test" bit 6 = Off (1) ; 0x80 = test son -> bip */
    if (a >= 0xA800 && a < 0xB000) { m6502_set_irq(&ms, 0); if (gt.irq_y) { gt.irq_y = 0; return gt.cmd_irq; } return gt.snd_latch; }
    if (a >= 0xB000 && a < 0xB800) m6502_nmi(&mc);
    return 0xFF;
}
static void gty_wr(void *u, uint16_t a, uint8_t v)
{
    (void)u;
    if (a < 0x2000) gt.yram[a & 0x3FF] = v;
    else if (a < 0x4000) { /* SP0250 : voix non emulee */ }
    else if (a < 0x6000) gt_sctl(v);
    else if (a >= 0x8000 && a < 0xA000) gt.psg_latch = v;
    else if (a >= 0xA000 && a < 0xA800) gt.nmi_rate = v;
    else if (a >= 0xB000 && a < 0xB800) m6502_nmi(&mc);
}
/* m3target.bin : 949 enregistrements de 1 Ko, enregistrement p = paquet 44+p (53 images par paquet) */
static void gt_target_field(void)
{
    if (!gt.mach3) return;
    if (gt.aready) gt.aready--;            /* tampon pret ~10 trames (le NMI du jeu occupe toute la premiere) */
    if (gt.search) return;
    int32_t f = b.frame;
    if (f % 53 || f == gt.pkt_frame) return;
    gt.pkt_frame = f;
    int32_t p = f / 53 - 44;
    if (p < 0 || p >= 949) return;
    uint32_t base = (uint32_t)p * 1024u;
    if (gt_target && base != gt.abase) {
        if (fseek(gt_target, (long)base, SEEK_SET) == 0 && fread(gt.abuf, 1, 1024, gt_target) == 1024) gt.abase = base;
        else gt.abase = 0xFFFFFFFF;
    }
    gt.aoff = 0; gt.aready = 10;
}
static void gt_cpu_run(m6502 *c, uint32_t lim)
{
    while (c->cyc < lim) {
        if (!m_irq_possible(c) && m_selfjmp(c)) { c->cyc = lim; break; }   /* attente d'interruption */
        unsigned long c0 = c->cyc; m6502_step(c); if (c->cyc == c0) c->cyc += 2;
    }
}
static void gt_snd_run(uint32_t until)
{
    const uint32_t step = 256;
    for (uint32_t t = (uint32_t)ms.cyc; t < until; t += step) {
        uint32_t lim = t + step < until ? t + step : until;
        uint32_t per = 1024u * (256u - gt.nmi_rate);
        gt.nmi_acc += lim - t;
        if (gt.nmi_acc >= per) { gt.nmi_acc -= per; if (gt.sctl & 1) m6502_nmi(&ms); }
        gt_cpu_run(&mc, lim);
        gt_cpu_run(&ms, lim);
    }
}
/* fin de trame son : evenements DAC -> echantillons */
static void gt_dac_field(uint32_t fc)
{
    gt_smp_acc += 22050u * 1000u;
    uint32_t n = gt_smp_acc / 59940u;
    gt_smp_acc -= n * 59940u;
    /* moyenne de la valeur du DAC sur la duree de chaque echantillon (et non sa valeur a un instant) :
       le jeu y envoie des impulsions de quelques microsecondes (piece, choix de la difficulte d'Us vs Them)
       qui tombaient au hasard sur 0, 1 ou 2 echantillons -> craquements */
    int e = 0;
    uint32_t t0 = 0;
    for (uint32_t s = 0; s < n; s++) {
        uint32_t t1 = (s + 1) * fc / n;
        int64_t acc = 0;
        uint32_t t = t0;
        while (e < gt_nev && gt_ev_t[e] <= t1) {
            uint32_t te = gt_ev_t[e] > t ? gt_ev_t[e] : t;
            acc += (int64_t)gt_dac_out * (te - t);
            t = te; gt_dac_out = gt_ev_v[e++];
        }
        acc += (int64_t)gt_dac_out * (t1 - t);
        int16_t v = t1 > t0 ? (int16_t)(acc / (int64_t)(t1 - t0)) : gt_dac_out;
        t0 = t1;
        uint16_t nt = (uint16_t)((gt_ft + 1) & 4095);
        if (nt == gt_fh) gt_fh = (uint16_t)((gt_fh + 1) & 4095);
        gt_fifo[gt_ft] = v; gt_ft = nt;
    }
    if (gt_nev) gt_dac_out = gt_ev_v[gt_nev - 1];
    gt_nev = 0;
}
static void gt_mix(int16_t *buf, int n)
{
    uint16_t lvl = (uint16_t)((gt_ft - gt_fh) & 4095);
    while (lvl > 2400) { gt_fh = (uint16_t)((gt_fh + 1) & 4095); lvl--; }   /* retard borne (~0,1 s) */
    int32_t pd = 0;
    for (int i = 0; i < n; i++) {
        if (gt_fh != gt_ft) { gt_last_smp = gt_fifo[gt_fh]; gt_fh = (uint16_t)((gt_fh + 1) & 4095); }
        int32_t a = gt_last_smp < 0 ? -gt_last_smp : gt_last_smp; if (a > pd) pd = a;
        /* le DAC reste souvent sur une valeur fixe (tension continue ~9600) : ajoutee au son du disque elle
           saturait (craquements). Filtre coupe-continu (pole 0,995) et gain 1/2. */
        static int32_t dc_x, dc_y;
        int32_t y = (int32_t)gt_last_smp - dc_x + (dc_y * 255) / 256;
        dc_x = gt_last_smp; dc_y = y;
        /* saut brutal du DAC (choix de la difficulte d'Us vs Them) : craquement -> pente limitee */
        static int32_t last_y;
        int32_t yd = y / 2;
        if (yd - last_y > 2500) yd = last_y + 2500; else if (yd - last_y < -2500) yd = last_y - 2500;
        last_y = yd;
        /* filtre de sortie de la carte son (passe-bas ~3,5 kHz) : impulsions de 1-2 echantillons adoucies */
        static int32_t lp_y;
        lp_y += ((yd - lp_y) * 160) / 256;
        yd = lp_y;
        /* Us vs Them : disque / 3 (tirs et musique des AY couverts par la bande son ; "on entend presque pas") */
        int32_t o = (gt.mach3 ? buf[i] : buf[i] / 3) + yd;
        buf[i] = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
    }
    (void)pd;
    for (int b0 = 0; b0 < n; b0 += 256) {      /* par blocs de 256 sur la pile (pas de tampon fixe) */
        int16_t t0[256], t1[256];
        int m = n - b0 < 256 ? n - b0 : 256;
        memset(t0, 0, m * 2); memset(t1, 0, m * 2);
        ay_mix(&ay[0], t0, m, 22050, 560); ay_mix(&ay[1], t1, m, 22050, 560);   /* tirs / musique : x2 (trop faibles a cote du disque) */
        for (int i = 0; i < m; i++) {
            int32_t o = buf[b0 + i] + t0[i] + t1[i];
            buf[b0 + i] = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
        }
    }
}
static void gt_run_field(void)
{
    const uint32_t fc = 5000000u / 5994u * 100u, fs = 1000000u / 5994u * 100u;
    disc_field();
    if (gt.search) gt.search--;
    gt_target_field();
    ic.cyc = 0; mc.cyc = ms.cyc = 0;
    if (b.fields > 1) i86_nmi(&ic);                    /* VBLANK (le premier vient une trame apres la mise sous tension) */
    for (uint32_t k = 1; k <= 16; k++) {
        i86_run(&ic, fc * k / 16);
        gt_snd_run(fs * k / 16);
    }
    gt_dac_field(fs);
    /* M.A.C.H. 3 : le viseur du choix de difficulte (couleur 8, routine C050) n'est allume que 2 trames
       a deux reprises toutes les 64 -> on le garde 8 trames pour qu'il se voie sur l'ecran de la console */
    if (gt.mach3) for (int e = 1; e < 16; e++) {
        if (pal565[e]) { gt.flash[e] = pal565[e]; gt.flash_t[e] = 8; }
        else if (gt.flash_t[e]) gt.flash_t[e]--;
    }
}
static void gt_tile(int code, int px, int py)
{
    const uint8_t *g = rg[R_GFX1] + code * 32;
    for (int y = 0; y < 8; y++, g += 4) {
        if (!(g[0] | g[1] | g[2] | g[3])) continue;
        for (int x = 0; x < 8; x++) {
            int pix = (g[x >> 1] >> ((x & 1) ? 0 : 4)) & 15;
            if (pix) put(px + x, py + y, (uint16_t)pix);
        }
    }
}
static void draw_gt_main(void);
/* une couleur que le jeu n'allume que 2 trames (viseur clignotant de M.A.C.H. 3) tomberait souvent entre deux
   images dessinees (une image pour 2 trames) : on la montre dans l'image qui suit */
static void draw_gt(void)
{
    uint16_t save[16];
    for (int e = 1; e < 16; e++) { save[e] = pal565[e]; if (!pal565[e] && gt.flash_t[e]) pal565[e] = gt.flash[e]; }
    draw_gt_main();
    for (int e = 1; e < 16; e++) pal565[e] = save[e];
}
static void draw_gt_main(void)
{
    const uint8_t *m = rg[R_CPU0];
    /* bit 2 = superposition affichee, bit 3 = genlock : la video du disque n'est visible que si les deux
       sont a 1 (comme MAME) ; sinon fond de couleur 0 */
    if ((b.bgctl & 0x0C) != 0x0C) for (int i = 0; i < 320 * 240; i++) fbp[i] = 0;
    if (!(b.bgctl & 0x04)) return;
    for (int pass = 0; pass < 2; pass++) {
        bool tiles = (pass == 0) != ((b.bgctl & 1) != 0);  /* bit 0 : fond par-dessus les sprites */
        if (tiles) {
            for (int ty = 0; ty < 30; ty++)
                for (int tx = 0; tx < 32; tx++) gt_tile(m[0x3800 + ty * 32 + tx], tx * 8, ty * 8);
            continue;
        }
        uint32_t nspr = gt.spr_q / 32;
        for (int o = 0; o < 256; o += 4) {
            const uint8_t *e = m + 0x3000 + o;
            int sx = e[1] - 4, sy = e[0] - 13;
            uint32_t code = ((255u ^ e[2]) + 256u * ((b.bgctl >> 1) & 1)) % nspr;
            const uint8_t *g = rg[R_SPR] + code * 32;
            for (int y = 0; y < 16; y++) {
                int oy = sy + y;
                if (oy < 0 || oy >= 240) continue;
                const uint8_t *r0 = g + y * 2, *r1 = r0 + gt.spr_q, *r2 = r1 + gt.spr_q, *r3 = r2 + gt.spr_q;
                if (!(r0[0] | r0[1] | r1[0] | r1[1] | r2[0] | r2[1] | r3[0] | r3[1])) continue;
                for (int x = 0; x < 16; x++) {
                    int ox = sx + x;
                    if (ox < 8 || ox >= 256) continue;
                    int by = x >> 3, bt = 7 - (x & 7);
                    int pix = (((r0[by] >> bt) & 1) << 3) | (((r1[by] >> bt) & 1) << 2) | (((r2[by] >> bt) & 1) << 1) | ((r3[by] >> bt) & 1);
                    if (pix) put(ox, oy, (uint16_t)pix);
                }
            }
        }
    }
}
static void gt_start(const char *bios_dir)
{
    memset(&gt, 0, sizeof(gt));
    gt.mach3 = !strcmp(bg->id, "mach3");
    gt.pkt_frame = -1; gt.abase = 0xFFFFFFFF;
    gt.cmd_last = 0xFF; gt.snd_last = 0xFF;
    gt.dac = 0x80;
    if (!gt_fifo) { gt_fifo = (int16_t *)gw_malloc(4096 * 2); gt_ev_t = (uint16_t *)gw_malloc(512 * 2); gt_ev_v = (int16_t *)gw_malloc(512 * 2); }
    gt_nev = 0; gt_fh = gt_ft = 0; gt_dac_out = gt_last_smp = 0; gt_smp_acc = 0;
    uint32_t dsz = 0, ysz = 0, ssz = 0;
    for (int i = 0; i < 24 && bg->f[i].file; i++) {
        if (bg->f[i].region == R_CPU1) dsz = bg->f[i].size;
        if (bg->f[i].region == R_CPU2) ysz = bg->f[i].size;
        if (bg->f[i].region == R_SPR) ssz = bg->f[i].size;
    }
    gt.dmask = dsz - 1; gt.ymask = ysz - 1; gt.spr_q = ssz;
    for (int e = 0; e < 16; e++) gt_palette(e);
    b.in[0] = 0x21; b.in[1] = 0x00;                    /* service et tilt actifs a 0 */
    b.audio1 = b.audio2 = 1; b.playing = 0; b.frame = 0;
    b.pr_seek = 0; b.pr_nd = 0;
    memset(&ic, 0, sizeof(ic));
    ic.rd = gt_rd; ic.wr = gt_wr; ic.in = gt_in; ic.out = gt_out; ic.irq_ack = gt_ack;
    i86_reset(&ic);
    memset(&mc, 0, sizeof(mc)); mc.read = gtd_rd; mc.write = gtd_wr; m6502_reset(&mc);
    memset(&ms, 0, sizeof(ms)); ms.read = gty_rd; ms.write = gty_wr; m6502_reset(&ms);
    ay_init(&ay[0], 2000000); ay_init(&ay[1], 2000000);
    if (gt_target) { fclose(gt_target); gt_target = NULL; }
    if (gt.mach3) {
        char dir[200];
        snprintf(dir, sizeof(dir), "%s/%s", bios_dir, bg->dir);
        gt_target = rom_open_ci(dir, "m3target.bin");
        memcpy(gt_target_dir, dir, sizeof(gt_target_dir));
    }
}

/* ------------------------------------------------------------------ */
/* Bus : Thayer's Quest (RDI 1984) : Z80 4 MHz, LD-V1000 par ports,   */
/* clavier (COP421 non emule : codes livres par interruption), voix    */
/* SSI-263 non emulee (phrases affichees en sous-titres)               */
/* ------------------------------------------------------------------ */
static struct {
    uint8_t  key, data_req, per_req, spk_req, ctl_mode, f1_strobe, tmr_req;
    int32_t  per_t;                     /* cycles avant l'interruption periodique (-1 = arretee) */
    int32_t  spk_t;                     /* SSI-263 : cycles avant la fin du phoneme en cours (-1 = aucun) */
    uint32_t tmr_acc;                   /* minuterie COP 30,5 Hz : cycles accumules */
    uint8_t  still_t;                   /* trames depuis l'arret du disque */
    uint8_t  tmr_pend;                  /* impulsions en retard */
    uint8_t  tmr_cnt;                   /* debordements du COP, 0-60 */
    uint8_t  spk_halt;                  /* phoneme non muet en cours : processeur arrete (comme Hypseus) */
    uint8_t  spk_infl, spk_amp;         /* registres 1 (intonation) et 3 (amplitude, quartet bas) */
    uint8_t  spk_rate;                  /* registre 2 (debit, quartet haut) */
    uint8_t  seg[16];                   /* afficheurs 7 segments (quartets) */
    char     sub[200]; uint16_t sub_t;  /* sous-titre et duree restante (trames) */
    uint8_t  menu, cur;                 /* clavier a l'ecran */
    uint8_t  menu_run;                  /* trames jouees clavier ouvert, apres une touche (le jeu la lit) */
    uint8_t  seen, srch;                /* strobe lu par le programme ; duree de la recherche */
} tq;
/* clavier a l'ecran : 2 colonnes ; commandes (codes '0'-'9'), touches 1-4 (0x80-0x83 : 3 = entree, vu dans
   la saisie du nom), objets et lettres (ASCII) */
typedef struct { uint8_t code; const char *name; } tq_key_t;
static const tq_key_t tq_keys[] = {
    { '1', "YES" }, { '0', "NO" }, { '2', "ITEMS" }, { '3', "DROP ITEM" }, { '4', "GIVE SCORE" },
    { '5', "REPLAY" }, { '6', "COMBINE" }, { '7', "SAVE GAME" }, { '8', "UPDATE" }, { '9', "HINT" },
    { 0x82, "3 ENTER (CONFIRM)" }, { 0x83, "4 SPACE" }, { 0x80, "1 ERASE" }, { 0x81, "2" },
    { 'A', "A" }, { 'B', "B SILVER WHEAT" }, { 'C', "C SPELL OF SEEING" }, { 'D', "D GREAT CIRCLET" },
    { 'E', "E BLACK MACE" }, { 'F', "F HUNTING HORN" }, { 'G', "G LONGBOW" }, { 'H', "H MEDALLION" },
    { 'I', "I CROWN" }, { 'J', "J ONYX SEAL" }, { 'K', "K ORB OF QUOID" }, { 'L', "L" },
    { 'M', "M SPELL OF UNDERST." }, { 'N', "N STAFF" }, { 'O', "O CRYSTAL" }, { 'P', "P" }, { 'Q', "Q" },
    { 'R', "R BLOOD SWORD" }, { 'S', "S DAGGER" }, { 'T', "T CHALICE" }, { 'U', "U COLDFIRE" },
    { 'V', "V SHIELD" }, { 'W', "W AMULET" }, { 'X', "X SCEPTER" }, { 'Y', "Y COINS" }, { 'Z', "Z SPELL OF RELEASE" },
};
#define TQ_NKEYS (int)(sizeof(tq_keys) / sizeof(tq_keys[0]))

/* en partie (BE00 = 7) et delai de choix en cours (BE23 bit 0) */
static bool tq_choice(void) { const uint8_t *m = rg[R_CPU0]; return m[0xBE00] == 7 && (m[0xBE23] & 1); }
/* image arretee en partie, aucune phrase en cours : le jeu attend une touche (choix sans limite de temps) */
static bool tq_wait(void) { return tq_choice() || (rg[R_CPU0][0xBE00] == 7 && tq.still_t >= 60 && !tq.spk_halt); }
static void tq_press(uint8_t code) { tq.key = code; tq.data_req = 1; }
static void tq_irq_update(void)
{
    bool on = tq.data_req || tq.per_req || tq.spk_req || tq.tmr_req;
    zc[0].int_pending = on;
    zc[0].int_data = 0xFF;
}
static void tq_phrase_end(void)
{
    const uint8_t *m = rg[R_CPU0];
    unsigned n = m[0xA6D3];
    if (n > 190) n = 190;
    if (tqv_ready()) {             /* voix enregistree + sous-titre en anglais (tqvoice.bin) */
        tqv_phrase(m + 0xA500, (int)n, tq.sub, (int)sizeof(tq.sub));
        size_t l = strlen(tq.sub);
        if (l) tq.sub_t = (uint16_t)(150 + l * 5);
        return;
    }
    unsigned j = 0;
    for (unsigned i = 0; i < n && j < sizeof(tq.sub) - 1; i++) {
        char c = (char)(m[0xA500 + i] & 0x7F);
        if (c == '/' || c == '(' || c == ')' || c < ' ') continue;
        if (c == ' ' && j && tq.sub[j - 1] == ' ') continue;
        tq.sub[j++] = c;
    }
    tq.sub[j] = 0;
    if (j) tq.sub_t = (uint16_t)(150 + j * 5);      /* ~2,5 s + 12 car./s */
}
static uint8_t tq_rd(void *u, uint16_t a)
{
    (void)u;
    if (a == 0xBE17) return 0x01;                    /* etat du COP (comme Hypseus) */
    if (a >= 0xE000) return 0xFF;
    return rg[R_CPU0][a];
}
static void tq_wr(void *u, uint16_t a, uint8_t v) { (void)u; if (a >= 0x8000 && a < 0xC000) rg[R_CPU0][a] = v; }
static uint8_t tq_in(z80 *z, uint8_t p)
{
    (void)z;
    switch (p) {
    case 0x40: return (uint8_t)(0x48 | (tq.tmr_req ? 0 : 0x10) | (tq.spk_req ? 0 : 0x04) | (tq.data_req ? 0 : 0x20));
    case 0x80: return tq.key;
    case 0xF0: return b.in_latch;
    case 0xF1: {                                     /* bit 6 = strobe d'etat, bit 7 = strobe de commande (actifs a 0) */
        uint8_t v = (uint8_t)((b.in[0] & 0x3F) | 0xC0);
        if (tq.f1_strobe && zc[0].iff1) tq.seen = 1;   /* lu hors interruption */
        if (tq.f1_strobe == 1) v &= (uint8_t)~0x40;
        if (tq.f1_strobe == 2) v &= (uint8_t)~0x80;
        return v;
    }
    case 0xF2: return b.dip[0];
    default: return 0xFF;
    }
}
static void tq_out(z80 *z, uint8_t p, uint8_t v)
{
    (void)z;
    switch (p) {
    case 0x00:
        if (tq.ctl_mode) {
            /* sous-titre au debut de la phrase (texte deja pret en A500) ; l'arret est repete sans cesse */
            if (v == 0xC0) { tq.spk_req = 1; tq_phrase_end(); }
            else if (v == 0x00) { tq.spk_req = 0; tq.spk_t = -1; }
        } else {
            /* phoneme : la demande A/R revient a la fin de sa duree (fiche SSI-263 : trame =
               4096 x (16 - debit) periodes d'horloge, phoneme = trame x (4 - duree)). Horloge 2 MHz (comme
               MAME) -> 12 a 50 ms par phoneme ; sans cela la voix "durait" 0,1 ms et le jeu enchainait
               ses scenes avant la fin (Hypseus met le processeur en pause pendant la phrase). */
            uint32_t fr = 4096u * 2u * (16u - (tq.spk_rate >> 4));
            tq.spk_req = 0;
            tq.spk_t = (int32_t)(fr * (4u - (v >> 6)));
            tq.spk_halt = (v & 0x3F) != 0;
            if (!tqv_ready()) ssi_phoneme(v, (uint32_t)tq.spk_t / 4u, tq.spk_infl, tq.spk_amp);   /* voix (ssi263.c), Z80 4 MHz */
        }
        break;
    case 0x01: tq.spk_infl = v; break;
    case 0x02: tq.spk_rate = v; break;
    case 0x03:
        if (v & 0x80) tq.ctl_mode = 1; else if (v & 0x70) tq.ctl_mode = 0;
        tq.spk_amp = v & 0x0F;
        break;
    case 0x20: if (v == 0x20) tq.key = 0xFA; break;
    case 0xA0: tq.tmr_req = 0; if (tq.tmr_pend) { tq.tmr_pend--; tq.tmr_req = 1; } break;
    case 0xC0: tq.data_req = 0; tq.key = 0; break;
    case 0xF3: tq.per_req = 0; tq.per_t = 33000; break;   /* monostable 8,25 ms */
    case 0xF4: b.out_latch = v; break;
    case 0xF6: case 0xF7: tq.seg[(p == 0xF7 ? 8 : 0) + ((v >> 4) & 7)] = v & 15; break;
    default: break;
    }
    tq_irq_update();
}
static void tq_run_to(uint32_t until)
{
    while (zc[0].cyc < until) {
        uint32_t lim = (uint32_t)zc[0].cyc + 128 < until ? (uint32_t)zc[0].cyc + 128 : until;
        uint32_t c0 = (uint32_t)zc[0].cyc;
        tq_irq_update();
        /* Comme Hypseus : le processeur du jeu est arrete pendant que la voix prononce un son (pas pendant
           les silences 00 que le jeu envoie sans arret) ; le disque, lui, continue. Le jeu arrete ses scenes
           a des numeros d'image : sous Hypseus ces arrets tombent donc apres les phrases dites pendant la
           scene, et la video correspond a cela (sinon chaque scene etait coupee avant sa fin). */
        if (tq.spk_t >= 0 && tq.spk_halt) zc[0].cyc = lim;
        else z_run(&zc[0], lim);
        if (tq.per_t >= 0) {
            tq.per_t -= (int32_t)((uint32_t)zc[0].cyc - c0);
            if (tq.per_t < 0) { tq.per_req = 1; tq.per_t = -1; }
        }
        if (tq.spk_t >= 0) {
            tq.spk_t -= (int32_t)((uint32_t)zc[0].cyc - c0);
            if (tq.spk_t < 0) { tq.spk_req = 1; tq.spk_t = -1; }
        }
    }
}
static void tq_strobe(uint8_t n, uint32_t len)
{
    tq.f1_strobe = n; tq.seen = 0;
    uint32_t t0 = (uint32_t)zc[0].cyc;
    tq_run_to(t0 + len);
    while (!tq.seen && (uint32_t)zc[0].cyc < t0 + 10000) tq_run_to((uint32_t)zc[0].cyc + 32);
    tq.f1_strobe = 0;
}
static void tq_run_field(void)
{
    const uint32_t fc = 4000000u / 5994u * 100u;
    if (tq.menu && !tq.menu_run && !tq.data_req) return;   /* clavier a l'ecran ouvert : jeu en pause (delais de saisie ~8 s) */
    if (tq.menu_run) tq.menu_run--;
    disc_field();
    if (tq.sub_t) tq.sub_t--;
    if (b.playing) tq.still_t = 0; else if (tq.still_t < 255) tq.still_t++;
    /* recherche : le jeu attend l'etat D0 sans envoyer d'octet "no entry" -> terminee apres ~3 trames */
    if ((b.ldv_out & 0x7F) == 0x50) { if (++tq.srch >= 3) { b.ldv_out = 0xD0; tq.srch = 0; } } else tq.srch = 0;
    zc[0].cyc = 0;
    /* strobes du LD-V1000 : etat ~500 us apres la synchro (26 us), commande 54 us plus tard (25 us).
       Le monostable de 8,25 ms (lecture des pieces) se cale sur la demi-trame et son interruption masquait
       le strobe a chaque fois : un strobe dure donc au moins jusqu'a ce que le programme l'ait lu (2,5 ms max). */
    tq_run_to(2000);
    b.in_latch = ldv_read();
    tq_strobe(1, 104);
    tq_run_to((uint32_t)zc[0].cyc + 216);
    tq_strobe(2, 100);
    ldv_write(b.out_latch);
    tq_run_to(fc / 2);
    /* minuterie du COP421 : 31 Hz = 31 impulsions (D0) par seconde de 61 debordements de 1024 x 16 us, lu dans la ROM
       tq_cop.bin (routine 34C ; le compteur fait 1 s tous les 61 debordements). Les scenes durent alors jusqu'aux
       cartons de choix de la video (1072-1095 portes, ~2933-2956 Glendoe/Waterfalls/Forest). 60 ou 50 Hz coupaient les scenes et les choix trop tot.
       Pendant le choix (BE23 bit 0) elle va 2 fois moins vite (confort : ~5 s au lieu de 2,6). */
    tq.tmr_acc += tq_choice() ? fc / 2 : fc;
    while (tq.tmr_acc >= 65536u) {                /* 1 debordement du COP ; impulsion si le compteur 0-60 est pair */
        tq.tmr_acc -= 65536u;
        if (!(tq.tmr_cnt & 1)) {
            if (tq.tmr_req && b.playing && tq.tmr_pend < 250) tq.tmr_pend++;   /* processeur arrete par la voix pendant une scene : impulsion gardee */
            tq.tmr_req = 1;
        }
        if (++tq.tmr_cnt >= 61) tq.tmr_cnt = 0;
    }
    tq_run_to(fc);
}
static void tq_input(int ri, bool down)
{
    if (ri == RI_COIN1) { if (down && b.coin_q < 4) b.coin_q++; return; }
    if (!down) return;
    if (ri == RI_BUTTON2) { tq.menu = !tq.menu; tq.menu_run = 0; return; }   /* B : clavier a l'ecran */
    if (!tq.menu) {
        if (ri == RI_BUTTON1) tq_press('1');                        /* A = OUI */
        else if (ri == RI_START1) tq_press('0');                    /* X = NON */
        /* croix = touches de choix 1-4 (0x80-0x83) : l'image figee en fin de scene = moment du choix (~1,3 s,
           sinon vie perdue ; scene 1 : 3 = bonne porte, 4 = mort) - le clavier a l'ecran etait trop lent */
        else if (ri == RI_UP) tq_press(0x80);
        else if (ri == RI_RIGHT) tq_press(0x81);
        else if (ri == RI_DOWN) tq_press(0x82);
        else if (ri == RI_LEFT) tq_press(0x83);
        return;
    }
    int rows = (TQ_NKEYS + 1) / 2, r = tq.cur % rows, c = tq.cur / rows;
    switch (ri) {
    case RI_UP: r = (r + rows - 1) % rows; break;
    case RI_DOWN: r = (r + 1) % rows; break;
    case RI_LEFT: case RI_RIGHT: c = !c; break;
    /* A : tape la touche, clavier garde ouvert (un nom se tape lettre apres lettre) ; le jeu tourne
       ~0,2 s pour la lire puis se remet en pause */
    case RI_BUTTON1: tq_press(tq_keys[tq.cur].code); tq.menu_run = 12; return;
    case RI_START1: tq.menu = 0; tq.menu_run = 0; return;
    default: return;
    }
    int k = c * rows + r;
    if (k >= TQ_NKEYS) k = TQ_NKEYS - 1;
    tq.cur = (uint8_t)k;
}
static void tq_draw(void)
{
    if (!tq.menu) return;
    for (int y = 14; y < 226; y++) for (int x = 4; x < 316; x++) fbp[y * 320 + x] = 0;   /* fond noir du clavier */
}
static void tq_text(void (*text)(int x, int y, const char *s, uint16_t c))
{
    char l[48];
    char line[64];                                /* afficheurs 14-15 : unites de temps restantes (BCD) */
    snprintf(line, sizeof(line), "TIME %c%c Y:+TIME ^1 >2 v3 <4 B:KEYS",
             tq.seg[14] <= 9 ? '0' + tq.seg[14] : ' ', tq.seg[15] <= 9 ? '0' + tq.seg[15] : ' ');
    text(4, 2, line, 0xFFE0);
    if (tq.menu) {
        int rows = (TQ_NKEYS + 1) / 2;
        text(8, 16, "A=TYPE (STAYS OPEN)  B/X=CLOSE", 0x07FF);
        for (int k = 0; k < TQ_NKEYS; k++)
            text(8 + (k / rows) * 156, 28 + (k % rows) * 10, tq_keys[k].name, k == tq.cur ? 0xF800 : 0xFFFF);
        return;
    }
    if (tq_wait() && !tq.sub_t)                   /* image fixe : le jeu attend un choix */
        text(52, 190, "CHOOSE:  ^1  >2  v3  <4", 0xFFE0);
    if (tq.sub_t && tq.sub[0]) {                  /* sous-titres (voix non emulee) : 3 lignes de 38 car. */
        const char *s = tq.sub;
        int y = 206;
        for (int n = 0; n < 3 && *s; n++, y += 10) {
            int len = (int)strlen(s), cut = len;
            if (cut > 38) { cut = 38; while (cut > 20 && s[cut] != ' ') cut--; }
            memcpy(l, s, (size_t)cut); l[cut] = 0;
            text(6, y, l, 0xFFFF);
            s += cut; while (*s == ' ') s++;
        }
    }
}
static void tq_start(const char *bios_dir)
{
    memset(&tq, 0, sizeof(tq));
    ssi_reset();
    {
        char dir[200];
        snprintf(dir, sizeof(dir), "%s/%s", bios_dir, bg->dir);
        tqv_open(dir);
    }
    tq.per_t = 33000; tq.spk_t = -1;
    memset(tq.seg, 15, sizeof(tq.seg));
    b.in[0] = 0x3F;                     /* DSW B = F (service arrete, LD-V1000), pieces au repos */
    b.ldv_out = 0xFC;
    zc[0].read_byte = tq_rd; zc[0].write_byte = tq_wr; zc[0].port_in = tq_in; zc[0].port_out = tq_out;
}

/* piece : bit actif pendant 3 trames */
static void coin_field(void)
{
    if (bg->board == BD_DL2) {   /* pieces : port 202 */
        if (b.coin_q) b.bank1 |= 0x04;
        /* le compteur de credits (RAM 19C1E) monte des la piece, mais le programme n'envoie le texte
           "CREDIT n" au lecteur que ~2 s plus tard : on l'affiche tout de suite (meme texte, meme ligne) */
        static uint8_t last_cr = 0xFF;
        uint8_t cr = rg[R_CPU1][0x19C1E];
        if (cr != last_cr && last_cr != 0xFF && cr > last_cr && cr < 100 && !ldp_hide) {
            snprintf(ldp_txt[2], sizeof ldp_txt[2], cr < 10 ? "CREDIT   %u" : "CREDIT  %u", (unsigned)cr);
            ldp_txt[1][0] = 0;
        }
        last_cr = cr;
        return;
    }
    bool was = b.coin_t > 0;
    if (b.coin_t) b.coin_t--;
    else if (b.coin_q) { b.coin_q--; b.coin_t = 6; }
    bool on = b.coin_t > 3;
    if (bg->board == BD_GTLB) { if (on) b.in[0] |= 0x04; else b.in[0] &= (uint8_t)~0x04; return; }
    int reg; uint8_t bit;
    switch (bg->board) {
    case BD_SDQ: reg = 1; bit = 0x08; break;
    case BD_ESH: reg = 0; bit = 0x01; break;
    case BD_ISTL: reg = 1; bit = 0x20; break;
    case BD_TQ: reg = 0; bit = 0x10; break;
    case BD_FFOX: reg = 1; bit = 0x02; break;
    case BD_BEGA: reg = 1; bit = 0x40; break;
    default: reg = 0; bit = 0x01; break;
    }
    if (on) b.in[reg] &= (uint8_t)~bit; else b.in[reg] |= bit;
    if (on && !was) {
        if (bg->board == BD_BEGA) m6502_nmi(&mc);
        if (bg->board == BD_ISTL && b.coin_armed) { b.coin_armed = 0; z80_gen_nmi(&zc[0]); }
    }
    (void)was;
}

static void run_field(void)
{
    const uint32_t fc = (uint32_t)((uint64_t)cpu_hz() * 1000u / 59940u);
    b.fields++;
    coin_field();
    switch (bg->board) {
    case BD_SDQ:
        disc_field();
        b.in_latch = ldv_read();
        ldv_write(b.out_latch);
        zc[0].cyc = 0;
        z80_gen_int(&zc[0], 0xFF);
        z_run(&zc[0], fc);
        break;
    case BD_SEGA:
        disc_field();
        zc[0].cyc = 0;
        z80_gen_int(&zc[0], 0xFF);
        if (b.nmi_en) { ldv_write(b.out_latch); b.in_latch = ldv_read(); z80_gen_nmi(&zc[0]); }
        /* la ligne IRQ ne reste haute que ~100 us (comme MAME) : pendant le NMI (interruptions masquees)
           elle retombe et l'IRQ est perdue. Gardee jusqu'a son acceptation, le jeu comptait 2 fois par
           trame -> chrono et temps restant 1,8x trop rapides (course finie au bout de quelques secondes) */
        z_run(&zc[0], 500);
        zc[0].int_pending = 0;
        z_run(&zc[0], fc);
        break;
    case BD_SEGAH: {
        disc_field();
        zc[0].cyc = 0;
        z80_gen_int(&zc[0], 0xFF);
        const uint32_t step = cpu_hz() / 500;              /* 8251 cadence toutes les 2 ms */
        for (uint32_t t = 0; t < fc; t += step) {
            vip_think();
            bool rx = b.rx_en && qready(), tx = b.tx_en;
            if (b.nmi_en && (rx || tx)) z80_gen_nmi(&zc[0]);
            z_run(&zc[0], t + step < fc ? t + step : fc);
        }
        break;
    }
    case BD_CLIFF:
        disc_field();
        zc[0].cyc = 0;
        if (b.playing || b.frame > 0) z80_gen_int(&zc[0], 0xFF);   /* code Philips lu sur la trame */
        z_run(&zc[0], fc - 3000);
        b.vdp_st |= 0x80;                                 /* fin d'image du TMS9128 */
        if (b.vdp_reg[1] & 0x20) {
            b.transp = b.transp_req; b.transp_req = 0;   /* la demande vaut pour une image */
            z80_gen_nmi(&zc[0]);
        }
        z_run(&zc[0], fc);
        break;
    case BD_GPW: {
        disc_field();
        /* volant : chaque trame maintenue efface un bit de plus (gauche 0x10.., droite 0x01..) */
        if (b.steer_dir) {
            if (b.steer_t < 12) b.steer_t++;
            int lv = 1 + b.steer_t / 4;
            uint8_t mask = 0;
            for (int k = 0; k < lv; k++) mask |= (uint8_t)((b.steer_dir < 0 ? 0x10 : 0x01) << k);
            b.steer = (uint8_t)~mask;
        } else { b.steer = 0xFF; b.steer_t = 0; }
        zc[0].cyc = 0;
        z80_gen_int(&zc[0], 0xFF);
        if (b.nmi_en) { ldv_write(b.out_latch); b.in_latch = ldv_read(); z80_gen_nmi(&zc[0]); }
        z_run(&zc[0], fc);
        break;
    }
    case BD_ESH:
        disc_field();
        if (++b.blink >= 40) b.blink = 0;                  /* clignotement ~1,5 Hz (6 Hz paraissait trop rapide) */
        zc[0].cyc = 0;
        z80_gen_int(&zc[0], 0xFF);
        z_run(&zc[0], 2800);                               /* strobe commande ~0,9 ms apres la synchro */
        z80_gen_nmi(&zc[0]);
        z_run(&zc[0], fc);
        break;
    case BD_ISTL:
        disc_field();
        zc[0].cyc = zc[1].cyc = 0;
        z80_gen_int(&zc[0], 0xFF);
        z80_gen_int(&zc[1], 0xFF);
        zc[2].cyc = 0;
        for (int k = 1; k <= 8; k++) {                     /* entrelacement des Z80 */
            z_run(&zc[0], fc * k / 8);
            z_run(&zc[1], fc * k / 8);
            z_run(&zc[2], fc * k / 8);
        }
        break;
    case BD_DL2: {
        disc_field();
        ldp_field();
        ic.cyc = 0;
        const uint32_t step = cpu_hz() / 1067, tick = cpu_hz() / 182 * 10;   /* 0,94 ms ; 18,2 Hz */
        for (uint32_t t = 0; t < fc; t += step) {
            dl2_serial_check();
            b.tmr_acc += step;
            if (b.tmr_acc >= tick) { b.tmr_acc -= tick; b.irq_vec_pend |= 1; dl2_irq_update(); }
            i86_run(&ic, t + step < fc ? t + step : fc);
        }
        break;
    }
    case BD_GTLB:
        gt_run_field();
        break;
    case BD_TQ:
        tq_run_field();
        break;
    case BD_BADL:
        bl_run_field();
        break;
    case BD_FFOX:
        ff_run_field();
        break;
    case BD_CUBE:
        cqst_field(&b.frame, &b.playing);
        break;
    case BD_BEGA: {
        disc_field();
        ldp_field();
        b.vblank = 1;
        mc.cyc = 0;
        const uint32_t step = cpu_hz() * 94u / 100000u;    /* sondage serie : 0,94 ms */
        for (uint32_t t = 0; t < fc; t += step) {
            if (qready()) { b.acia_st = (uint8_t)((b.acia_ctl & 0x80) ? 0x83 : 0x03); m6502_set_irq(&mc, (b.acia_ctl & 0x80) != 0); }
            else { if (!(b.acia_st & 1)) b.acia_st |= 0x02; m6502_set_irq(&mc, 0); }
            m_run(t + step < fc ? t + step : fc);
            if (!(b.acia_st & 0x80)) m6502_set_irq(&mc, 0);
        }
        ms.cyc = 0;                                        /* 6502 son : NMI toutes les 2 ms */
        for (uint32_t t = 0; t < fc; t += cpu_hz() / 500) {
            m6502_nmi(&ms);
            const unsigned long lim = t + cpu_hz() / 500 < fc ? t + cpu_hz() / 500 : fc;
            while (ms.cyc < lim) {
                if (!m_irq_possible(&ms) && (m_selfjmp(&ms) || m_zpwait(&ms))) { ms.cyc = lim; break; }   /* attente du NMI suivant */
                unsigned long c0 = ms.cyc; m6502_step(&ms); if (ms.cyc == c0) ms.cyc += 2;
            }
        }

        break;
    }
    }
}

void brd_run_tick(uint32_t out_fps_milli)
{
    if (!bg) return;
    if (!out_fps_milli) out_fps_milli = 24000;
    if (bg->board == BD_CUBE) cqst_tick();
    b.field_acc += 59940;
    while (b.field_acc >= out_fps_milli) { b.field_acc -= out_fps_milli; run_field(); }
}

int32_t  brd_disc_frame(void) { return b.frame; }
void brd_draw_text(void (*text)(int x, int y, const char *s, uint16_t c))
{
    if (bg && bg->board == BD_TQ) tq_text(text);
    if (bg && bg->board == BD_DL2 && ldp_ton && !ldp_hide) {   /* texte du LDP-1450, centre (police 8 px), sans fond */
        int y = (int)((ldp_txy >> 8) * 38 / 10) - 10;
        if (y < 8) y = 8; if (y > 200) y = 200;
        for (int l = 0; l < 3; l++, y += 14) {
            const char *t = ldp_txt[l];
            while (*t == ' ') t++;                         /* espaces de tete / de fin retires (ligne vide = rien) */
            int n = (int)strlen(t);
            while (n > 0 && t[n - 1] == ' ') n--;
            if (n <= 0) continue;
            char tmp[24]; memcpy(tmp, t, (size_t)n); tmp[n] = 0;
            text(160 - n * 4, y, tmp, 0xFFFF);
        }
    }
}
bool     brd_text_transparent(void) { return bg && bg->board == BD_DL2; }
bool brd_disc_fast(void) { return (bg && bg->board == BD_CUBE && cqst_fast()) || (bg && b.playing && b.spd_num > (b.spd_den ? b.spd_den : 1)); }
void brd_load(uint32_t cyc, uint32_t t0) { if (bg && bg->board == BD_CUBE) cqst_slow(cyc, t0); }
int brd_disc_lane(void) { return bg && bg->board == BD_CUBE ? cqst_lane() : 0; }
bool brd_music(void) { return bg && bg->board == BD_CUBE && cqst_music(); }
uint8_t brd_overlay_slow(void) { return !bg ? 0 : bg->board == BD_FFOX ? 28 : bg->board == BD_CUBE ? 40 : 0; }
uint32_t brd_disc_fps(void) { return bg ? bg->disc_milli : 29970; }
bool     brd_disc_audio_on(void) { return b.playing && (b.audio1 || b.audio2); }
uint16_t brd_debug_pc(void) { return bg && (bg->board == BD_BADL || bg->board == BD_FFOX) ? bc.pc : bg && bg->board == BD_BEGA ? mc.pc : bg && (bg->board == BD_GTLB || bg->board == BD_DL2) ? ic.ip : zc[0].pc; }

void brd_mix(int16_t *buf, int n, int rate)
{
    if (!bg) return;
    switch (bg->board) {
    case BD_SDQ:  sn_mix(&sn[0], buf, n, rate, 256); break;
    case BD_ISTL: sn_mix(&sn[0], buf, n, rate, 200); sn_mix(&sn[1], buf, n, rate, 200); break;
    case BD_BEGA: { int g = !strcmp(bg->id, "bega") ? 768 : 256;   /* Bega : tir x3 (couvert par le disque) */
        ay_mix(&ay[0], buf, n, rate, g); ay_mix(&ay[1], buf, n, rate, g); break; }
    case BD_GTLB: gt_mix(buf, n); break;
    case BD_BADL: sn_mix(&sn[0], buf, n, rate, 256); break;
    case BD_FFOX: ff_snd_mix(buf, n, rate); break;
    case BD_CUBE: cqst_mix(buf, n); break;
    case BD_TQ: ssi_mix(buf, n, rate); tqv_mix(buf, n, rate); break;
    case BD_DL2: break;      /* ports 42/43/61 : declencheurs d'echantillons sonores (pas de bip PC) */
    case BD_SEGA: case BD_SEGAH: case BD_GPW: sfx_mix(buf, n); break;
    case BD_CLIFF:                                         /* 2 generateurs de tonalite (555) */
        for (int i = 0; i < n; i++) {
            int32_t o = buf[i];
            if (b.tones & 1) { b.tone_ph[0] += 880u * 65536u / (uint32_t)rate; o += ((b.tone_ph[0] >> 15) & 1) ? 2000 : -2000; }
            if (b.tones & 2) { b.tone_ph[1] += 440u * 65536u / (uint32_t)rate; o += ((b.tone_ph[1] >> 15) & 1) ? 2000 : -2000; }
            buf[i] = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
        }
        break;
    case BD_ESH:
        if (b.sfx_len) {                                   /* bip 2 kHz, court */
            for (int i = 0; i < n && b.sfx_len; i++, b.sfx_len--) {
                b.sfx_phase += 2000u * 65536u / (uint32_t)rate;
                int32_t o = buf[i] + (((b.sfx_phase >> 15) & 1) ? 2500 : -2500);
                buf[i] = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
            }
        }
        break;
    }
}

/* superposition 256x256 -> ecran 320x240 (decalage vertical propre a chaque carte) */
/* veille : le firmware demonte la carte SD -> fichiers fermes avant, rouverts au reveil */
void brd_suspend(void) { if (gt_target) { fclose(gt_target); gt_target = NULL; } if (bg && bg->board == BD_TQ) tqv_suspend(); }
void brd_resume(void)
{
    if (!gt_target && gt_target_dir[0] && bg && bg->board == BD_GTLB) { gt_target = rom_open_ci(gt_target_dir, "m3target.bin"); gt.abase = 0xFFFFFFFFu; }
    if (bg && bg->board == BD_TQ) tqv_resume();
}

void brd_draw_overlay(uint16_t *fb)
{
    if (!bg) return;
    static int xs_w, xs_dx;
    if (xs_w != ow || xs_dx != ov_dx) {
        xs_dx = ov_dx;
        for (int x = 0; x < ow; x++) {
            int a0 = x * 320 / ow + ov_dx, a1 = (x + 1) * 320 / ow + ov_dx;
            xs0[x] = (int16_t)(a0 < 0 ? 0 : a0 > 320 ? 320 : a0);
            xs1[x] = (int16_t)(a1 < 0 ? 0 : a1 > 320 ? 320 : a1);
        }
        /* recentrage : la colonne du bord couvre aussi la bande laissee libre (sinon, sur les ecrans noirs
           de Bega's Battle, la video restait visible dans une bande a gauche) */
        if (ov_dx > 0) xs0[0] = 0;
        if (ov_dx < 0) xs1[ow - 1] = 320;
        xs_w = ow;
    }
    fbp = fb;
    flip = false;
    switch (bg->board) {
    case BD_SDQ: draw_sdq(); break;
    case BD_SEGA: case BD_SEGAH: draw_sega(); break;
    case BD_ESH: draw_esh(); break;
    case BD_ISTL: draw_istl(); break;
    case BD_BEGA: draw_bega(); break;
    case BD_GPW: draw_gpw(); break;
    case BD_CLIFF: draw_cliff(); break;
    case BD_GTLB: draw_gt(); break;
    case BD_TQ: tq_draw(); break;
    case BD_BADL: bl_draw(); break;
    case BD_FFOX: ff_draw(); break;
    case BD_CUBE: vbi_zoom(); cqst_draw(fbp); break;
    }
}
#ifdef BRD_TRACE
uint8_t brd_dbg_io(void) { return b.io; }
uint8_t brd_dbg_ovl(int i) { (void)i; return 0; }
#endif
#ifdef BRD_TRACE
uint8_t brd_dbg_mem(uint16_t a) { return rg[R_CPU0][a]; }
void brd_dbg_regs(void) { printf("6502 pc=%04X p=%02X acia=%02X ctl=%02X ", mc.pc, mc.p, b.acia_st, b.acia_ctl); printf("q=%d rx=%d tx=%d mode=%d ", b.qt - b.qh, b.rx_en, b.tx_en, b.uart_mode_next); printf("nmi_en=%d I=%02X iff1=%d im=%d pc=%04X status=%02X FA01=%02X FA02=%02X FA50=%02X FA5B=%02X\n", b.nmi_en, zc[0].i, zc[0].iff1, zc[0].interrupt_mode, zc[0].pc, b.ldv_out, rg[R_CPU0][0xFA01], rg[R_CPU0][0xFA02], rg[R_CPU0][0xFA50], rg[R_CPU0][0xFA5B]); }
#endif
#ifdef BRD_TRACE
void brd_dbg_dump(void) { for (int r = 0; r < 4; r++) { int base = r == 0 ? 0xF000 : r == 1 ? 0xF200 : r == 2 ? 0xC000 : 0xE000; printf("%04X:", base); int nz = 0; for (int i = 0; i < 0x200; i++) nz += rg[R_CPU0][base + i] != 0; printf(" nonzero=%d  ", nz); for (int i = 0; i < 32; i++) printf("%02X ", rg[R_CPU0][base + i]); printf("\n"); } }
#endif
#ifdef BRD_TRACE
void brd_dbg_sprites(void) { for (int i = 0; i < 32; i++) { const uint8_t *e = rg[R_CPU0] + 0xC000 + i * 16; if (e[1]) { printf("spr%02d:", i); for (int k = 0; k < 16; k++) printf(" %02X", e[k]); printf("\n"); } } }
#endif
#ifdef BRD_TRACE
uint8_t brd_dbg_transp(void) { return b.transp; }
#endif
#ifdef BRD_TRACE
uint8_t brd_dbg_ram(uint32_t a) { return rg[R_CPU1][a]; }
#endif
