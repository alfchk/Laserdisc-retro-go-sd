/*
 * Core laserdisc pour Game & Watch retro-go SD (v2.0.0-rc1-test)
 *
 * MODE JEU   : si <titre>.gwls est present a cote du <titre>.gwld, le moteur
 *              de scenes reproduit la logique de DirkSimple (Ryan C. Gordon,
 *              licence zlib) : sequences, fenetres d'action, sequences
 *              "sans saut" qui continuent la video, morts, vies, game over,
 *              ordre des salles par rangees et salles ratees a rejouer.
 * MODE LIBRE : sans .gwls, lecteur de reperage (temps + image disque).
 *
 * Commandes MODE JEU :
 *   GAME           : jouer (depuis la demo)
 *   Croix          : haut / bas / gauche / droite (diagonales = 2 directions)
 *   A ou B         : epee
 *   Haut+Gauche maintenus en appuyant sur GAME : vies infinies (comme l'arcade)
 * Commandes MODE LIBRE :
 *   A : lecture/pause    Gauche/Droite : -/+10 s    Haut/Bas : +/-1 min
 *   B (en pause) : image suivante
 *
 * Format .gwls (texte, une directive par ligne, # = commentaire) :
 *   gwls 2
 *   lives N                    vies au depart
 *   offset MS                  decalage ajoute a tous les temps video
 *   attract SCENE / intro SCENE / final SCENE   scenes speciales
 *   scene NOM
 *   seq NOM DEBUT FLAGS FIN CIBLE POINTS
 *       DEBUT  = ms sur la video (.gwld), -1 = pas de saut (la video continue)
 *       FLAGS  = k (tue le joueur) s (image fixe) ou -
 *       FIN    = duree (ms) avant passage a CIBLE
 *   act ENTREE DE A CIBLE POINTS
 *       ENTREE = up down left right action start upleft upright downleft downright
 *   row SCENE SCENE SCENE      une rangee de l'ordre des salles
 *   CIBLE = nom de sequence de la meme scene, _end (fin de salle : reussite,
 *           ou mort si la sequence a le flag k), _start_game,
 *           _game_over_complete
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>

#include "main.h"            /* CMSIS : SCB_CleanDCache_by_Addr */
#include "common.h"
#include "gw_lcd.h"
#include "gw_audio.h"
#include "rom_manager.h"
#include "odroid_system.h"
#include "appid.h"
#include "odroid_overlay.h"
#include "odroid_settings.h"
#include "gw_malloc.h"
#include "rg_storage.h"

#ifndef HOST_BUILD
#include "gw_core_bridge.h"   /* toujours APRES les en-tetes du firmware */
#else
#include "host_compat.h"
#endif

#include "gw_singe.h"
#include "gw_rom.h"

/* Decodeur JPEG materiel (fourni par le firmware via l'ABI) */
uint32_t JPEG_DecodeToFrameInit(uint32_t JPEG_Buffer, uint32_t JPEG_Buffer_Size);
uint32_t JPEG_DecodeToFrame(uint32_t SrcAddress, uint32_t DestAddress, uint16_t x, uint16_t y, uint8_t luma_alpha);

/* ------------------------------------------------------------------------ */
/* Limites                                                                  */
/* ------------------------------------------------------------------------ */
enum {
    N_SMP     = 919,          /* echantillons audio par image (22050 / 24) */
    JPG_MAX   = 48 * 1024,
    MAX_SEG   = 512,
    MAX_SCENE = 48,
    MAX_SEQ   = 640,
    MAX_ACT   = 1152,
    MAX_ROWS  = 16,
    MAX_COLS  = 4,
    MAX_FAIL  = 8,
    NAME_LEN  = 32,
    LINE_LEN  = 160,
};

/* Cibles speciales */
enum { T_END = -1, T_START_GAME = -2, T_GAMEOVER_DONE = -3, T_BAD = -100 };

/* Drapeaux de sequence */
enum { F_KILLS = 1, F_SINGLE = 2 };

/* Entrees (bits) */
enum { IN_UP, IN_DOWN, IN_LEFT, IN_RIGHT, IN_ACTION, IN_START,
       IN_UPLEFT, IN_UPRIGHT, IN_DOWNLEFT, IN_DOWNRIGHT, IN_COUNT };
static const char *const in_names[IN_COUNT] = {
    "up", "down", "left", "right", "action", "start",
    "upleft", "upright", "downleft", "downright" };

/* ------------------------------------------------------------------------ */
/* Format .gwld                                                             */
/* v1 : magic, ver=1, frames, first_disc_frame | offsets[frames] | data     */
/* v2 : magic, ver=2, frames, nseg, out_fps_milli, disc_fps_milli           */
/*      | seg[nseg]{disc_start, idx_start, count, rsv} | offsets | data     */
/* data : u32 jpg_len | jpg | int16 pcm[N_SMP]                              */
/* ------------------------------------------------------------------------ */
typedef struct { uint32_t magic, ver, frames, field3; } gwld_hdr_t;
/* fps_milli : cadence de numerotation du disque pour ce clip (0 = globale) */
typedef struct { int32_t disc_start; uint32_t idx_start, count, fps_milli; } gwld_seg_t;  /* disc_start peut etre negatif (ex. tq : -16) */

static FILE      *gwld_file = NULL;
static FILE      *vh[2];             /* deux acces au .gwld (voir vseek) */
static uint32_t   vpos[2];           /* position (logique) de chaque acces */
static uint8_t    vcur;              /* acces qui lit la video (= gwld_file) */
static char       vpath[256];
static gwld_hdr_t hdr;
static gwld_seg_t segs_static[MAX_SEG];
static gwld_seg_t *segs = segs_static;
static uint32_t   nseg = 0;
static uint32_t   out_fps_milli = 24000, disc_fps_milli = 24000;
static uint32_t   table_pos = 16;
static int32_t    stream_next_idx = -1;

/* --- mesures (lues par la sonde ST-Link, sans effet sur le jeu) --------------------
   512 derniers tours de boucle Singe, en cycles CPU (340 MHz). Symbole : ld_prof. */
typedef struct {
    uint16_t idx;        /* image .gwld lue */
    uint8_t  flags;      /* 1 = image affichee, 2 = recherche dans le fichier, 4 = acces fichier Lua */
    uint8_t  hops;       /* petits sauts en avant apres la recherche (table 1/16) */
    uint32_t c_read;     /* lecture SD + decodage JPEG */
    uint32_t c_lua;      /* singe_frame (script Lua) */
    uint32_t c_fs;       /* dont acces aux fichiers de sauvegarde (io.*) */
    uint32_t c_loop;     /* tour complet */
} ld_prof_ent_t;
typedef struct {
    uint32_t magic;      /* 'LDPF' */
    uint32_t pos;        /* prochaine case ecrite (0..511) */
    uint32_t count;      /* tours mesures */
    uint32_t worst_loop; /* pire tour depuis le debut */
    ld_prof_ent_t e[512];
    int32_t  park_idx;   /* image ou est gare le second acces */
    int32_t  park_seed;  /* offsetDeath du script, converti */
    uint32_t park_step;  /* pas courant (octets) */
    struct {             /* detail des 8 dernieres recherches */
        uint32_t idx, off, vpos0, vpos1, tell0, tell1, used, c_fseek, c_hops, c_data;
    } sk[8];
    uint32_t sk_pos;
} ld_prof_t;
volatile ld_prof_t ld_prof __attribute__((used));
volatile uint32_t ld_prof_fs_cyc;     /* incremente par gw_singe_lib.c */
/* boutons a distance (le firmware de l'utilisateur n'a pas REMOTE_INPUT) : la sonde ecrit
   ici un masque de bits ODROID_INPUT_* (1 = appuye), ajoute aux vrais boutons a chaque tour */
volatile uint32_t ld_remote __attribute__((used));
/* LD_DEBUG : version de test pilotee par la sonde -> pas de pause a la reprise apres veille
   (le firmware relance le jeu "en pause" ; le menu de pause ne lit pas ld_remote). A remettre a 0. */
#define LD_DEBUG 0
#if LD_DEBUG && !defined(HOST_BUILD)
#include "ff.h"
/* releve de /bios/laserdisc (2 niveaux) pour la sonde : "dossier/fichier taille\n" */
volatile char ld_dir[8192] __attribute__((used));
static size_t dbg_add(size_t o, const char *fmt, const char *s, unsigned long n)
{
    if (o >= sizeof(ld_dir) - 1) return sizeof(ld_dir) - 1;
    int k = snprintf((char *)ld_dir + o, sizeof(ld_dir) - o, fmt, s, n);
    if (k < 0) return o;
    o += (size_t)k;
    return o > sizeof(ld_dir) - 1 ? sizeof(ld_dir) - 1 : o;
}
FILE *gw_fopen_spare(const char *path, const char *mode);
/* sonde : lecture d'un fichier de la SD (seq != done -> lit len octets de path a off dans buf) */
typedef struct { volatile uint32_t seq, done, off, len; volatile int32_t got; char path[120]; uint8_t buf[16384]; } ld_fpull_t;
volatile ld_fpull_t ld_fpull __attribute__((used));
static void dbg_fpull_poll(void)
{
    if (ld_fpull.seq == ld_fpull.done) return;
    int32_t got = -1;
    char p[120];
    memcpy(p, (const char *)ld_fpull.path, sizeof(p)); p[sizeof(p) - 1] = 0;
    uint32_t len = ld_fpull.len > sizeof(ld_fpull.buf) ? sizeof(ld_fpull.buf) : ld_fpull.len;
    FILE *f = gw_fopen_spare(p, "rb");
    if (f) {
        if (fseek(f, (long)ld_fpull.off, SEEK_SET) == 0) got = (int32_t)fread((void *)ld_fpull.buf, 1, len, f);
        fclose(f);
    }
    ld_fpull.got = got;
    ld_fpull.done = ld_fpull.seq;
}
static void dbg_list_bios(void)
{
    static DIR d1, d2;
    static FILINFO f1, f2;
    size_t o = 0;
    char sub[200];
    if (f_opendir(&d1, "/roms/laserdisc") == FR_OK) {           /* jeux (.gwld) */
        while (f_readdir(&d1, &f1) == FR_OK && f1.fname[0] && o < sizeof(ld_dir) - 128)
            if (!strstr(f1.fname, ".gwld") && !strstr(f1.fname, ".gwlp") && !strstr(f1.fname, ".gwli") && !strstr(f1.fname, ".txt") && !strstr(f1.fname, ".jpg"))
                o = dbg_add(o, (f1.fattrib & AM_DIR) ? "RD %s %lu\n" : "R %s %lu\n", f1.fname, (unsigned long)f1.fsize);
        f_closedir(&d1);
    }
    static const char *const tops[] = { "/bios", "/roms", "/" };
    for (int t = 0; t < 3; t++)
        if (f_opendir(&d1, tops[t]) == FR_OK) {
            o = dbg_add(o, "== %s %lu\n", tops[t], 0);
            while (f_readdir(&d1, &f1) == FR_OK && f1.fname[0] && o < sizeof(ld_dir) - 128)
                o = dbg_add(o, (f1.fattrib & AM_DIR) ? " D %s %lu\n" : " F %s %lu\n", f1.fname, (unsigned long)f1.fsize);
            f_closedir(&d1);
        }
    if (f_opendir(&d1, "/bios/laserdisc") != FR_OK) { strcpy((char *)ld_dir + o, "pas de /bios/laserdisc\n"); return; }
    while (f_readdir(&d1, &f1) == FR_OK && f1.fname[0] && o < sizeof(ld_dir) - 128) {
        if (f1.fattrib & AM_DIR) {
            o = dbg_add(o, "[%s]\n", f1.fname, 0);
            snprintf(sub, sizeof(sub), "/bios/laserdisc/%s", f1.fname);
            if (f_opendir(&d2, sub) == FR_OK) {
                while (f_readdir(&d2, &f2) == FR_OK && f2.fname[0] && o < sizeof(ld_dir) - 128)
                    o = dbg_add(o, "  %s %lu\n", f2.fname, (unsigned long)f2.fsize);
                f_closedir(&d2);
            }
        } else o = dbg_add(o, "%s %lu\n", f1.fname, (unsigned long)f1.fsize);
    }
    f_closedir(&d1);
}
#endif
static uint8_t prof_seek, prof_hops;

static uint8_t jpg_in[JPG_MAX] __attribute__((aligned(32)));
/* tampon de travail du decodeur JPEG materiel (dans le BSS du core) */
enum { JPEG_WORK_SIZE = 116 * 1024 };   /* 320x240 YCbCr 4:2:0 = 115 200 octets */
static uint8_t jpeg_work[JPEG_WORK_SIZE] __attribute__((aligned(32)));
static int16_t audio_buf[N_SMP];

/* Niveleur de sortie : les bandes son des films sont bien plus faibles que les jeux
 * cartouche et le haut-parleur est petit. Gain automatique jusqu'a x8 (+18 dB),
 * crete visee ~28000 : attaque immediate (jamais d'ecretage = pas de craquements),
 * relache lente (~0,4 s) pour eviter l'effet de pompe. Puis volume de la console. */
static int16_t soft_clip(int32_t y)
{
    /* au-dela de 24000 on compresse (4:1) au lieu d'ecreter net : pas de craquement */
    if (y > 30000) y = 30000 + (y - 30000) / 4;
    else if (y < -30000) y = -30000 + (y + 30000) / 4;
    if (y > 32767) y = 32767; else if (y < -32768) y = -32768;
    return (int16_t)y;
}
/* niveleur de la bande son du disque (en place), image par image.
   L'ancien suivait l'enveloppe echantillon par echantillon : sur une voix grave et forte
   (Borf dans Space Ace) le gain suivait la forme d'onde elle-meme et la deformait, puis la
   compression au-dela de 24000 grÃ©sillait. Ici on connait toute l'image a l'avance (919
   echantillons) : gain calcule sur son pic, jamais de depassement ; baisse immediate,
   remontee progressive (~0,4 s) ; gain max x8 pour les films enregistres trop bas. */
static void ld_level(int16_t *buf, int n)
{
    static int32_t env = 3500, g_prev = 256 * 8;
    /* coupe-bas ~200 Hz (1er ordre) : le petit haut-parleur ne rend pas les graves, qui le
       font seulement saturer et craquer (voix de Borf dans Space Ace) */
    static int32_t hp_x, hp_y;
    for (int i = 0; i < n; i++) {
        int32_t x = buf[i];
        hp_y = (31340 * (hp_y + x - hp_x)) >> 15;
        hp_x = x;
        buf[i] = (int16_t)(hp_y > 32767 ? 32767 : hp_y < -32768 ? -32768 : hp_y);
    }
    int32_t pk = 0;
    for (int i = 0; i < n; i++) { int32_t a = buf[i] < 0 ? -buf[i] : buf[i]; if (a > pk) pk = a; }
    if (pk > env) env = pk; else env -= env / 10;
    if (env < 100) env = 100;
    int32_t g = (28000 << 8) / (env < 3500 ? 3500 : env);   /* Q8 : 256 = x1 */
    if (g > 256 * 8) g = 256 * 8;
    /* porte de bruit : un disque presque muet (souffle, pic ~200 au chargement d'Astron Belt)
       n'est pas amplifie ; le rattrapage x8 ne s'applique qu'a un vrai son (pic > 1000) */
    if (env < 500) { if (g > 256) g = 256; }
    else if (env < 1000) { int32_t gm = 256 + (256 * 8 - 256) * (env - 500) / 500; if (g > gm) g = gm; }
    if (g <= g_prev) {                               /* baisse : tout de suite (pas de depassement) */
        for (int i = 0; i < n; i++) buf[i] = soft_clip((buf[i] * g) >> 8);
    } else {                                         /* hausse : en douceur sur l'image */
        for (int i = 0; i < n; i++) {
            int32_t gi = g_prev + (g - g_prev) * i / n;
            buf[i] = soft_clip((buf[i] * gi) >> 8);
        }
    }
    g_prev = g;
}
static void ld_volume(const int16_t *in, int16_t *out, int n, bool mute)
{
    int32_t vol = common_emu_sound_get_volume();
    for (int i = 0; i < n; i++) out[i] = mute ? 0 : (int16_t)((in[i] * vol) >> 8);
}
static void ld_output(const int16_t *in, int16_t *out, int n, bool mute)
{
    static int16_t tmp[N_SMP];
    if (n > N_SMP) n = N_SMP;
    memcpy(tmp, in, (size_t)n * 2);
    ld_level(tmp, n);
    ld_volume(tmp, out, n, mute);
}

/* ------------------------------------------------------------------------ */
/* Donnees de scenes                                                        */
/* ------------------------------------------------------------------------ */
typedef struct {
    int32_t  start_ms;    /* -1 = pas de saut */
    uint32_t when;        /* fin de sequence (ms) */
    int16_t  target;
    uint16_t points;
    uint16_t first_act;
    uint8_t  nact, flags, scene;
} seq_t;

typedef struct {
    uint16_t from, to;
    int16_t  target;
    uint16_t points;
    uint8_t  input;
} act_t;

typedef struct {
    uint32_t hash;
    uint16_t first_seq, nseq;
    int16_t  start_alive, start_dead, game_over;
} scene_t;

static uint32_t *seq_hash;
static seq_t    *seqs;
static act_t    *acts;
static scene_t  scenes[MAX_SCENE];
static uint8_t  rows[MAX_ROWS][MAX_COLS], row_len[MAX_ROWS];
static int      nseq, nact, nscene, nrows;
static int      start_lives = 5;
static int32_t  time_offset = 0;
static int      attract_scene = -1, intro_scene = -1, final_scene = -1;

/* ------------------------------------------------------------------------ */
/* Etat (sauvegarde telle quelle)                                           */
/* ------------------------------------------------------------------------ */
enum { ST_FREE, ST_GAME, ST_SINGE, ST_ROM };   /* Action Max : core separe (gw-actionmax) */

typedef struct {
    uint32_t magic;
    int32_t  mode;
    uint32_t cur_idx, seq_elapsed, paused, ticks, score;
    int16_t  cur_scene, cur_seq, accepted, lives;
    uint8_t  inf_lives, completed_intro, rerunning, total_failed;
    uint8_t  cur_row, cur_cycle;
    uint8_t  failed[MAX_FAIL];
    uint8_t  chosen[MAX_ROWS];
} ld_state_t;

#define STATE_MAGIC 0x3254444C /* "LDT2" */
static ld_state_t st;

static bool     transitioned;     /* une sequence a demarre pendant ce tick */
static bool     last_noseek;      /* ... et elle ne faisait pas de saut     */
static uint16_t held_mask;        /* boutons maintenus (pour la triche)     */

/* ------------------------------------------------------------------------ */
/* Outils                                                                   */
/* ------------------------------------------------------------------------ */
static uint32_t fnv(const char *s)
{
    uint32_t h = 2166136261u;
    while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; }
    return h;
}

static inline uint32_t frames_to_ms(uint32_t n) { return (uint32_t)((uint64_t)n * 1000000 / out_fps_milli); }
static inline uint32_t ms_to_frames(uint32_t ms) { return (uint32_t)((uint64_t)ms * out_fps_milli / 1000000); }

static uint32_t video_ms_to_idx(int32_t ms)
{
    int64_t m = (int64_t)ms + time_offset;
    if (m < 0) m = 0;
    uint32_t i = (uint32_t)(((uint64_t)m * out_fps_milli + 500000) / 1000000);
    return i < hdr.frames ? i : hdr.frames - 1;
}

static inline uint32_t seg_fps(const gwld_seg_t *s) { return s->fps_milli ? s->fps_milli : disc_fps_milli; }

/* Lecteur laserdisc virtuel : image disque N -> index dans le .gwld.
   (base commune pour les futurs drivers ROM / Singe) */
uint32_t ldp_disc_to_idx(int32_t disc)
{
    if (nseg == 0) return 0;
    const gwld_seg_t *s = &segs[0];
    for (uint32_t i = 0; i < nseg; i++) {
        if (segs[i].disc_start <= disc) s = &segs[i];
        else break;
    }
    if (disc < s->disc_start) return s->idx_start;
    uint64_t rel = ((uint64_t)(uint32_t)(disc - s->disc_start) * out_fps_milli + seg_fps(s) / 2) / seg_fps(s);
    if (rel >= s->count) rel = s->count ? s->count - 1 : 0;
    return s->idx_start + (uint32_t)rel;
}

static int32_t idx_to_disc(uint32_t idx)
{
    for (uint32_t i = 0; i < nseg; i++) {
        const gwld_seg_t *s = &segs[i];
        if (idx >= s->idx_start && idx < s->idx_start + s->count)
            return s->disc_start + (int32_t)((uint64_t)(idx - s->idx_start) * seg_fps(s) / out_fps_milli);
    }
    return (int32_t)idx;
}

static bool have_gwli = false;

/* Index .gwli cree par gwld_index.py pour les .gwld v1 (Gemini) */
static void parse_gwli(const char *text)
{
    gwld_seg_t *tmp = gw_malloc(MAX_SEG * sizeof(gwld_seg_t));
    if (!tmp) return;
    uint32_t n = 0, total = 0, fps = 24000;
    int sd; unsigned a, b, c, d;
    const char *p = text;
    char line[96];
    while (*p) {
        size_t l = 0;
        while (p[l] && p[l] != '\n' && l < sizeof(line) - 1) l++;
        memcpy(line, p, l); line[l] = 0;
        p += l; if (*p == '\n') p++;
        if (sscanf(line, "fps %u", &a) == 1) fps = a;
        else if (sscanf(line, "seg %d %u %u %u", &sd, &b, &c, &d) == 4 && n < MAX_SEG) {
            tmp[n++] = (gwld_seg_t){ sd, b, c, d };
            total += c;
        }
    }
    /* un seul segment de 1 image (paquet fait sans le .gwld) : on l'etend a tout le fichier */
    if (n == 1 && total != hdr.frames) { tmp[0].count = hdr.frames; total = hdr.frames; }
    /* index compte a 24 i/s pour une video a 23,976 (v3) ou leger ecart : on remet a l'echelle */
    if (n > 1 && total != hdr.frames && total > 0) {
        uint32_t diff = total > hdr.frames ? total - hdr.frames : hdr.frames - total;
        if (diff * 50 <= total) {
            for (uint32_t i = 0; i < n; i++)
                tmp[i].idx_start = (uint32_t)(((uint64_t)tmp[i].idx_start * hdr.frames) / total);
            for (uint32_t i = 0; i < n; i++) {
                uint32_t end = (i + 1 < n) ? tmp[i + 1].idx_start : hdr.frames;
                tmp[i].count = end > tmp[i].idx_start ? end - tmp[i].idx_start : 0;
            }
            total = hdr.frames;
        }
    }
    if (hdr.ver == 3) fps = 23976;          /* les .gwld v3 sont a 23,976 i/s */
    if (n == 0 || total != hdr.frames) {
        printf("gwli: index ignore (%lu images au lieu de %lu)\n", (unsigned long)total, (unsigned long)hdr.frames);
        gw_free(tmp); return;
    }
    /* le framefile n'est pas forcement trie : on trie par image disque */
    for (uint32_t i = 1; i < n; i++)
        for (uint32_t j = i; j > 0 && tmp[j - 1].disc_start > tmp[j].disc_start; j--) {
            gwld_seg_t t = tmp[j]; tmp[j] = tmp[j - 1]; tmp[j - 1] = t;
        }
    memcpy(segs, tmp, n * sizeof(gwld_seg_t));
    gw_free(tmp);
    nseg = n;
    out_fps_milli = fps;
    have_gwli = true;
    printf("gwli: %lu segments\n", (unsigned long)n);
}

static void sibling_path(const char *path, const char *ext, char *out, size_t n)
{
    strncpy(out, path, n - 8);
    out[n - 8] = 0;
    char *dot = strrchr(out, '.');
    if (dot) strcpy(dot, ext); else strcat(out, ext);
}

/* Index .gwli a cote du .gwld (ou dans le paquet .gwlp, voir app_main) */
static bool load_gwli(const char *gwld_path)
{
    char p[256];
    sibling_path(gwld_path, ".gwli", p, sizeof(p));
    FILE *f = fopen(p, "r");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *t = gw_malloc(sz + 1);
    if (t) {
        size_t got = fread(t, 1, sz, f);
        t[got] = 0;
        parse_gwli(t);
        gw_free(t);
    }
    fclose(f);
    return true;
}

/* ------------------------------------------------------------------------ */
/* Ouverture .gwld et lecture d'image                                       */
/* ------------------------------------------------------------------------ */
/* Lien "une video = plusieurs jeux" : petit .gwld qui contient
   "GWLK" + u32 version + nom du .gwld video (meme dossier), termine par 0.
   Le jeu garde ses propres .txt / .gwli / .gwlp / sauvegardes ; sans .gwli
   a lui, il prend celui de la video. */
static char linked_video[256];
static char open_err[64];

static bool open_gwld(const char *path)
{
    linked_video[0] = 0;
    open_err[0] = 0;
    gwld_file = fopen(path, "rb");
    if (!gwld_file) { snprintf(open_err, sizeof(open_err), "fopen impossible"); return false; }
    {
        uint8_t lk[8 + 200];
        size_t n = fread(lk, 1, sizeof(lk) - 1, gwld_file);
        if (n > 8 && memcmp(lk, "GWLK", 4) == 0) {
            lk[n] = 0;
            fclose(gwld_file);
            gwld_file = NULL;
            const char *slash = strrchr(path, '/');
            size_t dl = slash ? (size_t)(slash - path + 1) : 0;
            if (dl + strlen((char *)lk + 8) >= sizeof(linked_video)) return false;
            memcpy(linked_video, path, dl);
            strcpy(linked_video + dl, (char *)lk + 8);
            gwld_file = fopen(linked_video, "rb");
            if (!gwld_file) { snprintf(open_err, sizeof(open_err), "video liee introuvable"); return false; }
        } else fseek(gwld_file, 0, SEEK_SET);
    }
    if (fread(&hdr, sizeof(hdr), 1, gwld_file) != 1 || hdr.magic != 0x444C5747 || hdr.frames == 0) {
        snprintf(open_err, sizeof(open_err), "entete %08lX v%lu n%lu", (unsigned long)hdr.magic,
                 (unsigned long)hdr.ver, (unsigned long)hdr.frames);
        goto fail;
    }

    if (hdr.ver == 1 || hdr.ver == 3) {
        /* v3 : meme disposition que v1, mais 23,976 images/s (au lieu de 24) */
        nseg = 1;
        segs[0] = (gwld_seg_t){ (int32_t)hdr.field3, 0, hdr.frames, 0 };
        out_fps_milli = disc_fps_milli = (hdr.ver == 3) ? 23976 : 24000;
        table_pos = 16;
        if (!load_gwli(path) && linked_video[0]) load_gwli(linked_video);
    } else if (hdr.ver == 2) {
        uint32_t fps[2];
        nseg = hdr.field3;
        if (nseg == 0 || nseg > 65536) {
            snprintf(open_err, sizeof(open_err), "v2 : %lu segments ?", (unsigned long)nseg);
            goto fail;
        }
        if (nseg > MAX_SEG) {                 /* beaucoup de clips : table allouee */
            segs = gw_malloc(nseg * sizeof(gwld_seg_t));
            if (!segs) { segs = segs_static; snprintf(open_err, sizeof(open_err), "v2 : memoire"); goto fail; }
        }
        if (fread(fps, 4, 2, gwld_file) != 2) { snprintf(open_err, sizeof(open_err), "v2 : lecture fps"); goto fail; }
        out_fps_milli  = fps[0] ? fps[0] : 24000;
        disc_fps_milli = fps[1] ? fps[1] : 29970;
        if (fread(segs, sizeof(gwld_seg_t), nseg, gwld_file) != nseg) {
            snprintf(open_err, sizeof(open_err), "v2 : lecture segments");
            goto fail;
        }
        table_pos = 24 + nseg * sizeof(gwld_seg_t);
    } else {
        snprintf(open_err, sizeof(open_err), "version %lu inconnue", (unsigned long)hdr.ver);
        goto fail;
    }
    {   /* acces principal + chemin pour rouvrir le second acces */
        const char *vp = linked_video[0] ? linked_video : path;
        size_t l = strlen(vp);
        if (l < sizeof(vpath)) memcpy(vpath, vp, l + 1); else vpath[0] = 0;
        vcur = 0; vh[0] = gwld_file; vh[1] = NULL;
        vpos[0] = (uint32_t)ftell(gwld_file);
    }
    return true;
fail:
    fclose(gwld_file);
    gwld_file = NULL;
    return false;
}

/* Le decodeur JPEG materiel n'a de place que pour du 320x240 en 4:2:0 :
   une image 4:2:2 / 4:4:4 ou plus grande deborderait (plantage). */
static bool bad_jpeg;
static bool jpeg_ok(const uint8_t *j, uint32_t n)
{
    for (uint32_t i = 2; i + 18 < n && i < 2048; ) {
        if (j[i] != 0xFF) return false;
        uint8_t m = j[i + 1];
        uint32_t len = ((uint32_t)j[i + 2] << 8) | j[i + 3];
        if (m == 0xC0 || m == 0xC1 || m == 0xC2) {
            uint32_t h = ((uint32_t)j[i + 5] << 8) | j[i + 6], w = ((uint32_t)j[i + 7] << 8) | j[i + 8];
            uint8_t nc = j[i + 9];
            if (w > 320 || h > 240) return false;
            if (nc == 1) return true;
            return nc == 3 && j[i + 11] == 0x22 && j[i + 14] == 0x11 && j[i + 17] == 0x11;
        }
        if (m == 0xDA) return false;
        i += 2 + len;
    }
    return false;
}

/* ------------------------------------------------------------------------ */
/* Deux acces au meme .gwld                                                  */
/* FatFs (sans "fast seek") parcourt la chaine de clusters a chaque recherche : */
/* en avant depuis la position courante, en arriere depuis le debut du fichier. */
/* Mesure sur la carte de l'utilisateur : ~1 ms par Mo, 330 ms pour aller aux   */
/* morts de Chantze (fin du fichier) = saccade. On garde donc un second acces  */
/* "gare" pres de l'endroit ou le jeu saute souvent (debut des morts...). Il   */
/* y est amene petit a petit, pendant le temps libre de chaque image ; une     */
/* recherche prend l'acces le plus proche. Le firmware n'a que 3 fichiers      */
/* ouverts a la fois : si un fopen echoue, on rend l'acces gare (gw_fopen_spare). */
/* ------------------------------------------------------------------------ */
static uint16_t spare_cooldown;      /* tours avant de rouvrir l'acces gare */
static int32_t  park_hist[16];       /* images visees par les derniers grands sauts */
static uint8_t  park_n, park_w;
static int32_t  park_seed = -1;      /* indice donne par le jeu (offsetDeath des scripts Singe) */
static int32_t  park_idx = -1;       /* image ou garer le second acces */
static uint32_t park_off;            /* sa position dans le fichier */
static bool     park_off_ok;
static uint32_t park_step = 1u << 20;

static uint32_t *otab;
static uint32_t ostride;             /* 1 = table complete ; 16+ = une position sur 16 (jeux Singe) */
static bool otab_tried;

/* table des positions gardee en memoire : une recherche = un seul deplacement */
static void load_otab(bool singe)
{
    if (otab_tried || !gwld_file) return;
    otab_tried = true;
    size_t freem = gw_arena_total() - gw_arena_used();
    if (!singe && freem > hdr.frames * 4 + 96 * 1024) ostride = 1;
    else {   /* jeux Singe : 16 Ko au plus, le reste est pour Lua */
        ostride = 16;
        while ((hdr.frames + ostride - 1) / ostride * 4 > 16 * 1024) ostride *= 2;
    }
    uint32_t n = (hdr.frames + ostride - 1) / ostride;
    if (ostride == 1 || freem > n * 4 + 160 * 1024) otab = gw_malloc(n * 4);
    if (!otab) return;
    static uint32_t chunk[256];
    fseek(gwld_file, table_pos, SEEK_SET);
    for (uint32_t i = 0; i < hdr.frames; i += 256) {
        uint32_t k = hdr.frames - i < 256 ? hdr.frames - i : 256;
        if (fread(chunk, 4, k, gwld_file) != k) { gw_free(otab); otab = NULL; break; }
        for (uint32_t j = 0; j < k; j++) if (((i + j) % ostride) == 0) otab[(i + j) / ostride] = chunk[j];
    }
    vpos[vcur] = (uint32_t)ftell(gwld_file);
    stream_next_idx = -1;
}

/* recherche absolue : on prend l'acces dont la chaine de clusters est la plus courte a suivre */
static void vseek(uint32_t off)
{
    int best = vcur;
    uint32_t bc = off >= vpos[vcur] ? off - vpos[vcur] : off;
    int o = 1 - vcur;
    if (vh[o]) {
        uint32_t c = off >= vpos[o] ? off - vpos[o] : off;
        /* l'acces gare deja en place ne sert que s'il fait vraiment gagner du temps
           (sinon on le garde pour le prochain saut, ex. retour a la scene apres une mort) */
        if (park_off_ok && vpos[o] == park_off) c = c > 0xFFFFFFFFu - (8u << 20) ? 0xFFFFFFFFu : c + (8u << 20);
        if (c < bc) best = o;
    }
    vcur = (uint8_t)best;
    gwld_file = vh[vcur];
    fseek(gwld_file, off, SEEK_SET);
    vpos[vcur] = off;
}
static size_t vread(void *b, size_t sz, size_t n)
{
    size_t r = fread(b, sz, n, gwld_file);
    vpos[vcur] += (uint32_t)(r * sz);
    return r;
}

/* rend l'acces gare (un autre fichier doit s'ouvrir) */
static void ld_release_spare(void)
{
    int p = 1 - vcur;
    if (vh[p]) { fclose(vh[p]); vh[p] = NULL; }
    spare_cooldown = 240;               /* ~10 s avant de le rouvrir */
}
FILE *gw_fopen_spare(const char *path, const char *mode)
{
    FILE *f = fopen(path, mode);
    if (!f && vh[1 - vcur]) { ld_release_spare(); f = fopen(path, mode); }
    return f;
}

/* ou garer : l'image (parmi les sauts recents + l'indice du jeu) qui rend les sauts les moins chers */
static void park_choose(void)
{
    int32_t cand[17]; int nc = 0;
    for (int i = 0; i < park_n; i++) cand[nc++] = park_hist[i];
    if (park_seed >= 0) cand[nc++] = park_seed;
    if (!nc) return;
    int32_t best = -1; uint64_t bc = ~0ull;
    for (int i = 0; i < nc; i++) {
        uint64_t c = 0;
        for (int j = 0; j < nc; j++) {
            int32_t x = cand[j], t = cand[i];
            c += (uint64_t)(x >= t ? x - t : x);
        }
        if (c < bc) { bc = c; best = cand[i]; }
    }
    if (best != park_idx) { park_idx = best; park_off_ok = false; }
}
static void park_note_jump(int32_t idx)
{
    park_hist[park_w] = idx;
    park_w = (uint8_t)((park_w + 1) & 15);
    if (park_n < 16) park_n++;
    park_choose();
}

/* un petit pas (~3 ms) de l'acces gare vers sa place ; appele quand l'image n'a pas demande de recherche */
static void park_step_once(void)
{
    if (park_idx < 0 || !gwld_file) return;
    int p = 1 - vcur;
    if (!vh[p]) {
        if (spare_cooldown) { spare_cooldown--; return; }
        if (!vpath[0] || !(vh[p] = fopen(vpath, "rb"))) { spare_cooldown = 240; return; }
        vpos[p] = 0;
        return;                          /* un fopen par tour suffit */
    }
    FILE *f = vh[p];
    if (!park_off_ok) {
        uint32_t i = (uint32_t)park_idx < hdr.frames ? (uint32_t)park_idx : hdr.frames - 1;
        if (otab) park_off = otab[i / ostride];
        else {   /* table en tete du fichier : recherche courte */
            fseek(f, table_pos + i * 4, SEEK_SET);
            if (fread(&park_off, 4, 1, f) != 1) { park_idx = -1; return; }
            vpos[p] = table_pos + i * 4 + 4;
        }
        park_off_ok = true;
        return;
    }
    if (vpos[p] == park_off) return;     /* en place */
    if (vpos[p] > park_off) { fseek(f, 0, SEEK_SET); vpos[p] = 0; return; }   /* retour au debut : gratuit */
    uint32_t next = park_off - vpos[p] > park_step ? vpos[p] + park_step : park_off;
    uint32_t c0 = common_emu_get_dwt_cycles();
    fseek(f, next, SEEK_SET);
    uint32_t dc = common_emu_get_dwt_cycles() - c0;
    uint32_t moved = next - vpos[p];
    vpos[p] = next;
    /* pas suivant : viser ~3 ms (340 MHz) */
    if (dc > 0 && moved == park_step) {
        uint64_t s = (uint64_t)park_step * 1020000u / dc;
        if (s < 128 * 1024) s = 128 * 1024;
        if (s > 32u << 20) s = 32u << 20;
        park_step = (uint32_t)s;
    }
}

static void read_frame(uint32_t idx, bool decode)
{
    if (!gwld_file || idx >= hdr.frames) { memset(audio_buf, 0, sizeof(audio_buf)); return; }
    load_otab(st.mode == ST_SINGE);      /* normalement deja fait au demarrage */
    if (!vh[vcur]) vh[vcur] = gwld_file;
    /* meme image que le tour precedent (disque arrete, image fixe) : rien a relire.
       Sans "fast seek", revenir en arriere dans le fichier refait tout le chainage FAT. */
    static int32_t cached_idx = -1;
    static bool    cached_jpg;
    static uint32_t cached_len;
    if ((int32_t)idx == cached_idx && (!decode || cached_jpg)) {
        if (decode) {
#ifndef HOST_BUILD
            SCB_CleanDCache_by_Addr((uint32_t *)jpg_in, (cached_len + 31) & ~31);
#endif
            JPEG_DecodeToFrame((uint32_t)jpg_in, (uint32_t)lcd_get_active_buffer(), 0, 0, 0xFF);
        }
        park_step_once();                /* image fixe : temps libre */
        return;
    }
    cached_idx = -1;
    bool seeked = false;
    if ((int32_t)idx != stream_next_idx) {
        seeked = true;
        prof_seek = 1; prof_hops = (uint8_t)(otab && ostride > 1 ? idx % ostride : 0);
        /* grand saut (> ~8 s de video) : on le retient pour savoir ou garer le second acces */
        if (stream_next_idx < 0 || idx > (uint32_t)stream_next_idx + 200 || idx + 200 < (uint32_t)stream_next_idx)
            park_note_jump((int32_t)idx);
        volatile __typeof__(ld_prof.sk[0]) *sk = &ld_prof.sk[ld_prof.sk_pos & 7];
        ld_prof.sk_pos++;
        sk->idx = idx; sk->vpos0 = vpos[0]; sk->vpos1 = vpos[1];
        sk->tell0 = vh[0] ? (uint32_t)ftell(vh[0]) : 0xFFFFFFFF;
        sk->tell1 = vh[1] ? (uint32_t)ftell(vh[1]) : 0xFFFFFFFF;
        uint32_t k0 = common_emu_get_dwt_cycles(), k1 = k0, k2 = k0;
        if (otab && ostride == 1) { sk->off = otab[idx]; vseek(otab[idx]); k1 = k2 = common_emu_get_dwt_cycles(); }
        else if (otab) {
            /* une seule grande recherche (vers l'image reperee), puis on saute en avant d'image en image */
            uint32_t a = idx / ostride;
            sk->off = otab[a];
            vseek(otab[a]);
            k1 = common_emu_get_dwt_cycles();
            /* images intermediaires lues et jetees : fseek(SEEK_CUR) passe par la position du firmware
               et coutait ~70 ms chacun vers 370 Mo (mesure) ; lecture continue = ~2 ms par image */
            for (uint32_t i = a * ostride; i < idx; i++) {
                uint32_t len = 0;
                if (vread(&len, 4, 1) != 1) goto err;
                uint32_t left = len + N_SMP * 2;
                while (left) {
                    uint32_t n = left < JPG_MAX ? left : JPG_MAX;
                    if (vread(jpg_in, 1, n) != n) goto err;
                    left -= n;
                }
            }
            k2 = common_emu_get_dwt_cycles();
        } else {
            uint32_t off = 0;
            vseek(table_pos + idx * 4);
            if (vread(&off, 4, 1) != 1) goto err;
            vseek(off);
            k1 = k2 = common_emu_get_dwt_cycles();
        }
        sk->used = vcur; sk->c_fseek = k1 - k0; sk->c_hops = k2 - k1;
    }
    uint32_t kd = common_emu_get_dwt_cycles();
    uint32_t jlen = 0;
    if (vread(&jlen, 4, 1) != 1) goto err;

    bool ok = decode && jlen <= JPG_MAX;
    if (ok) { if (vread(jpg_in, 1, jlen) != jlen) goto err; }
    else {   /* image non affichee : lue quand meme (pas de fseek SEEK_CUR, voir plus haut) */
        uint32_t left = jlen;
        while (left) {
            uint32_t n = left < JPG_MAX ? left : JPG_MAX;
            if (vread(jpg_in, 1, n) != n) goto err;
            left -= n;
        }
    }

    if (vread(audio_buf, 2, N_SMP) != N_SMP) goto err;
    if (seeked) ld_prof.sk[(ld_prof.sk_pos - 1) & 7].c_data = common_emu_get_dwt_cycles() - kd;
    stream_next_idx = idx + 1;
    if (!seeked) park_step_once();

    if (ok && !jpeg_ok(jpg_in, jlen)) { ok = false; bad_jpeg = true; }
    cached_idx = (int32_t)idx; cached_jpg = ok; cached_len = jlen;
    if (ok) {
#ifndef HOST_BUILD
        SCB_CleanDCache_by_Addr((uint32_t *)jpg_in, (jlen + 31) & ~31);
#endif
        JPEG_DecodeToFrame((uint32_t)jpg_in, (uint32_t)lcd_get_active_buffer(), 0, 0, 0xFF);
    }
    return;
err:
    stream_next_idx = -1;
    memset(audio_buf, 0, sizeof(audio_buf));
}

/* ------------------------------------------------------------------------ */
/* Lecture du .gwls                                                         */
/* ------------------------------------------------------------------------ */
static int find_scene(const char *name)
{
    uint32_t h = fnv(name);
    for (int i = 0; i < nscene; i++) if (scenes[i].hash == h) return i;
    return -1;
}

static int find_seq(int sc, const char *name)
{
    uint32_t h = fnv(name);
    const scene_t *s = &scenes[sc];
    for (int i = s->first_seq; i < s->first_seq + s->nseq; i++) if (seq_hash[i] == h) return i;
    return -1;
}

static int16_t parse_target(int sc, const char *t, int ln, int *errors)
{
    if (strcmp(t, "_end") == 0) return T_END;
    if (strcmp(t, "_start_game") == 0) return T_START_GAME;
    if (strcmp(t, "_game_over_complete") == 0) return T_GAMEOVER_DONE;
    int s = find_seq(sc, t);
    if (s < 0) { printf("gwls:%d sequence inconnue '%s'\n", ln, t); (*errors)++; return T_BAD; }
    return (int16_t)s;
}

/* fgets maison : l'entree fgets de l'ABI n'existe pas dans tous les firmwares */
static char *gw_fgets(char *s, int size, FILE *f)
{
    int i = 0, c = EOF;
    while (i < size - 1 && (c = fgetc(f)) != EOF) {
        s[i++] = (char)c;
        if (c == '\n') break;
    }
    s[i] = 0;
    return (i == 0 && c == EOF) ? NULL : s;
}

static bool load_scenes(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return false;

    char line[LINE_LEN], a[NAME_LEN], b[NAME_LEN], c[NAME_LEN], d[NAME_LEN], fl[8];
    int  i1, ln, errors = 0, sc = -1;
    unsigned u1, u2, u3;

    nseq = nact = nscene = nrows = 0;
    if (!seqs) {
        seq_hash = gw_malloc(MAX_SEQ * sizeof(uint32_t));
        seqs = gw_malloc(MAX_SEQ * sizeof(seq_t));
        acts = gw_malloc(MAX_ACT * sizeof(act_t));
        if (!seq_hash || !seqs || !acts) { fclose(f); return false; }
    }

    /* Passe 1 : scenes et noms de sequences */
    while (gw_fgets(line, sizeof(line), f)) {
        if (sscanf(line, " scene %31s", a) == 1) {
            if (nscene >= MAX_SCENE) { errors++; break; }
            sc = nscene++;
            scenes[sc] = (scene_t){ fnv(a), (uint16_t)nseq, 0, -1, -1, -1 };
        } else if (sc >= 0 && sscanf(line, " seq %31s", a) == 1) {
            if (nseq >= MAX_SEQ) { errors++; break; }
            seq_hash[nseq] = fnv(a);
            seqs[nseq].scene = (uint8_t)sc;
            scenes[sc].nseq++;
            nseq++;
        }
    }

    const uint32_t h_alive = fnv("start_alive"), h_dead = fnv("start_dead"), h_over = fnv("game_over");
    for (int i = 0; i < nseq; i++) {
        scene_t *s = &scenes[seqs[i].scene];
        if (seq_hash[i] == h_alive) s->start_alive = (int16_t)i;
        if (seq_hash[i] == h_dead)  s->start_dead  = (int16_t)i;
        if (seq_hash[i] == h_over)  s->game_over   = (int16_t)i;
    }

    /* Passe 2 : contenu */
    fseek(f, 0, SEEK_SET);
    int cur = -1, qn = 0;
    sc = -1; ln = 0;
    while (gw_fgets(line, sizeof(line), f)) {
        ln++;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\r' || *p == '\n' || *p == 0) continue;

        if (sscanf(p, "gwls %u", &u1) == 1) {
            if (u1 != 2) { printf("gwls: version %u non geree\n", u1); errors++; }
        } else if (sscanf(p, "lives %u", &u1) == 1) {
            start_lives = u1 ? (int)u1 : 5;
        } else if (sscanf(p, "offset %d", &i1) == 1) {
            time_offset = i1;
        } else if (sscanf(p, "attract %31s", a) == 1) {
            attract_scene = find_scene(a);
        } else if (sscanf(p, "intro %31s", a) == 1) {
            intro_scene = find_scene(a);
        } else if (sscanf(p, "final %31s", a) == 1) {
            final_scene = find_scene(a);
        } else if (sscanf(p, "scene %31s", a) == 1) {
            sc = find_scene(a);
            cur = -1;
            qn = sc >= 0 ? scenes[sc].first_seq : 0;
        } else if (sc >= 0 && sscanf(p, "seq %31s %d %7s %u %31s %u", a, &i1, fl, &u1, b, &u2) == 6) {
            cur = qn++;                                   /* meme ordre qu'en passe 1 */
            seq_t *q = &seqs[cur];
            q->start_ms  = i1;
            q->when      = u1;
            q->target    = parse_target(sc, b, ln, &errors);
            q->points    = (uint16_t)u2;
            q->first_act = (uint16_t)nact;
            q->nact      = 0;
            q->flags     = (strchr(fl, 'k') ? F_KILLS : 0) | (strchr(fl, 's') ? F_SINGLE : 0);
        } else if (cur >= 0 && sscanf(p, "act %31s %u %u %31s %u", a, &u1, &u2, b, &u3) == 5) {
            if (nact >= MAX_ACT || seqs[cur].nact == 255) { errors++; continue; }
            int in = -1;
            for (int k = 0; k < IN_COUNT; k++) if (strcmp(a, in_names[k]) == 0) in = k;
            if (in < 0) { printf("gwls:%d entree inconnue '%s'\n", ln, a); errors++; continue; }
            acts[nact] = (act_t){ (uint16_t)u1, (uint16_t)u2, parse_target(sc, b, ln, &errors),
                                  (uint16_t)u3, (uint8_t)in };
            nact++;
            seqs[cur].nact++;
        } else if (strncmp(p, "row ", 4) == 0) {
            int n = sscanf(p, "row %31s %31s %31s %31s", a, b, c, d);
            const char *names[4] = { a, b, c, d };
            if (n < 1 || nrows >= MAX_ROWS) { errors++; continue; }
            row_len[nrows] = 0;
            for (int k = 0; k < n; k++) {
                int s = find_scene(names[k]);
                if (s < 0) { printf("gwls:%d scene inconnue '%s'\n", ln, names[k]); errors++; continue; }
                rows[nrows][row_len[nrows]++] = (uint8_t)s;
            }
            if (row_len[nrows]) nrows++;
        } else {
            printf("gwls:%d ligne ignoree\n", ln);
        }
    }
    fclose(f);

    if (attract_scene < 0 || scenes[attract_scene].start_alive < 0) { printf("gwls: pas de scene attract\n"); errors++; }
    printf("gwls: %d scenes, %d seq, %d act, %d rangees, %d erreur(s)\n", nscene, nseq, nact, nrows, errors);
    return errors == 0;
}

/* ------------------------------------------------------------------------ */
/* Logique de jeu (portage de DirkSimple / lair game.lua)                   */
/* ------------------------------------------------------------------------ */
static void choose_next_scene(bool resurrect);

static void start_sequence(int s)
{
    st.cur_seq = (int16_t)s;
    st.accepted = -1;
    st.seq_elapsed = 0;
    transitioned = true;
    last_noseek = seqs[s].start_ms < 0;
    if (!last_noseek) st.cur_idx = video_ms_to_idx(seqs[s].start_ms);
}

static void start_scene(int sc, bool resurrect)
{
    const scene_t *s = &scenes[sc];
    int q = resurrect ? s->start_dead : s->start_alive;
    if (q < 0) q = resurrect ? s->start_alive : s->start_dead;
    if (q < 0) q = s->first_seq;
    st.cur_scene = (int16_t)sc;
    start_sequence(q);
}

static void start_attract(bool after_game_over) { start_scene(attract_scene, after_game_over); }

static void game_over(bool won)
{
    if (won) { start_attract(false); return; }
    if (st.cur_scene >= 0 && scenes[st.cur_scene].game_over >= 0) start_sequence(scenes[st.cur_scene].game_over);
    else start_attract(true);
}

static void choose_next_scene(bool resurrect)
{
    int cur = st.cur_scene;

    /* 1. bilan de la salle qui vient de se terminer */
    if (cur >= 0) {
        if (cur == final_scene) {
            /* rien */
        } else if (cur == intro_scene) {
            st.completed_intro = 1;
        } else if (st.rerunning) {
            if (!resurrect && st.total_failed > 0) {           /* salle ratee enfin reussie */
                memmove(st.failed, st.failed + 1, MAX_FAIL - 1);
                st.total_failed--;
            }
            if (st.total_failed == 0) st.rerunning = 0;
        } else if (nrows > 0) {
            if (resurrect && st.total_failed < MAX_FAIL) st.failed[st.total_failed++] = (uint8_t)cur;
            if (++st.cur_row >= nrows) {
                st.cur_row = 0;
                if (st.cur_cycle + 1 < row_len[0]) st.cur_cycle++;
            }
        }
    }

    /* 2. choix de la salle suivante */
    if (!st.completed_intro && intro_scene >= 0) {
        start_scene(intro_scene, resurrect);
    } else if (st.rerunning && st.total_failed > 0) {
        start_scene(st.failed[0], resurrect);
    } else if (cur >= 0 && cur == final_scene) {
        if (resurrect) start_scene(final_scene, true);    /* on rejoue le repaire jusqu'a la victoire */
        else game_over(true);                             /* victoire ! */
    } else if (nrows == 0) {
        game_over(true);
    } else {
        int r = st.cur_row;
        if (r == nrows - 1) {
            int col = st.cur_cycle < row_len[r] ? st.cur_cycle : row_len[r] - 1;
            if (st.cur_cycle >= row_len[r] - 1 && st.total_failed > 0) {
                st.rerunning = 1;                          /* d'abord refaire les salles ratees */
                start_scene(st.failed[0], resurrect);
            } else {
                start_scene(rows[r][col], resurrect);
            }
        } else {
            int elig[MAX_COLS], n = 0;
            for (int k = 0; k < row_len[r]; k++) if (!(st.chosen[r] & (1u << k))) elig[n++] = k;
            if (n == 0) {                                  /* securite : rangee epuisee */
                st.chosen[r] = 0;
                for (int k = 0; k < row_len[r]; k++) elig[n++] = k;
            }
            int col = elig[st.ticks % n];
            st.chosen[r] |= (uint8_t)(1u << col);
            start_scene(rows[r][col], resurrect);
        }
    }
}

static void start_game(void)
{
    st.lives = (int16_t)start_lives;
    st.score = 0;
    st.completed_intro = 0;
    st.rerunning = 0;
    st.total_failed = 0;
    st.cur_row = 0;
    st.cur_cycle = 0;
    memset(st.chosen, 0, sizeof(st.chosen));
    memset(st.failed, 0, sizeof(st.failed));
    st.inf_lives = (held_mask & (1u << IN_UP)) && (held_mask & (1u << IN_LEFT));
    st.cur_scene = -1;
    choose_next_scene(false);
}

static void kill_player(void)
{
    if (!st.inf_lives) st.lives--;
    if (st.lives <= 0) game_over(false);
    else choose_next_scene(true);
}

static void check_actions(uint16_t pressed)
{
    if (st.accepted >= 0 || st.cur_seq < 0 || !pressed) return;  /* une seule entree par sequence */
    const seq_t *q = &seqs[st.cur_seq];
    uint32_t t = frames_to_ms(st.seq_elapsed);
    for (int i = 0; i < q->nact; i++) {
        const act_t *a = &acts[q->first_act + i];
        if (t >= a->from && t <= a->to && (pressed & (1u << a->input))) {
            st.accepted = (int16_t)(q->first_act + i);
            return;
        }
    }
    /* entree hors fenetre : ignoree (DirkSimple joue juste un "buzz") */
}

static void check_timeout(void)
{
    for (int guard = 0; guard < 16 && st.cur_seq >= 0; guard++) {
        const seq_t *q = &seqs[st.cur_seq];
        const act_t *a = st.accepted >= 0 ? &acts[st.accepted] : NULL;
        uint32_t t = frames_to_ms(st.seq_elapsed);

        bool done = t >= q->when;
        if (!done && a) {
            if (a->target == T_START_GAME || a->target == T_GAMEOVER_DONE) done = true;     /* interruption */
            else if (a->target >= 0 && seqs[a->target].start_ms >= 0) done = true;          /* la suite fait un saut */
        }
        if (!done) return;

        int16_t tgt = a ? a->target : q->target;
        st.score += a ? a->points : q->points;
        bool kills = q->flags & F_KILLS;

        if (tgt == T_START_GAME) start_game();
        else if (tgt == T_GAMEOVER_DONE) start_attract(true);
        else if (tgt >= 0) start_sequence(tgt);
        else if (kills) kill_player();
        else choose_next_scene(false);

        if (st.cur_seq < 0 || seqs[st.cur_seq].when != 0) return;   /* duree 0 : on enchaine tout de suite */
    }
}

static void game_tick(uint16_t pressed)
{
    st.ticks++;
    transitioned = false;
    if (st.cur_seq < 0) start_attract(false);

    check_actions(pressed);     /* entrees avant la fin de sequence, comme DirkSimple */
    check_timeout();

    const seq_t *q = &seqs[st.cur_seq];
    if (transitioned) {
        if (last_noseek && !(q->flags & F_SINGLE)) {   /* la video continue sans saut */
            st.cur_idx++;
            st.seq_elapsed = 1;
        }
    } else {
        st.seq_elapsed++;
        if (!(q->flags & F_SINGLE)) st.cur_idx++;
    }
    if (st.cur_idx >= hdr.frames) st.cur_idx = hdr.frames - 1;
}

/* ------------------------------------------------------------------------ */
/* Mode libre (reperage)                                                    */
/* ------------------------------------------------------------------------ */
static void seek_rel_ms(int32_t ms)
{
    int32_t n = (int32_t)ms_to_frames(ms < 0 ? -ms : ms);
    int32_t i = (int32_t)st.cur_idx + (ms < 0 ? -n : n);
    if (i < 0) i = 0;
    if (i >= (int32_t)hdr.frames) i = hdr.frames - 1;
    st.cur_idx = (uint32_t)i;
}

static void free_tick(const uint8_t *now, const uint8_t *prev)
{
#define EDGE(k) (now[k] && !prev[k])
    if (EDGE(ODROID_INPUT_A)) st.paused = !st.paused;
    if (EDGE(ODROID_INPUT_LEFT))  seek_rel_ms(-10000);
    if (EDGE(ODROID_INPUT_RIGHT)) seek_rel_ms(10000);
    if (EDGE(ODROID_INPUT_UP))    seek_rel_ms(60000);
    if (EDGE(ODROID_INPUT_DOWN))  seek_rel_ms(-60000);
    if (st.paused && EDGE(ODROID_INPUT_B) && st.cur_idx + 1 < hdr.frames) st.cur_idx++;
    if (!st.paused && ++st.cur_idx >= hdr.frames) st.cur_idx = 0;
#undef EDGE
}

/* viseur a la croix (jeux de tir) : position en 1/16 de pixel, accelere
 * quand on garde la direction appuyee */
static void cursor_step(const uint8_t *now, int32_t *x, int32_t *y, int32_t *speed)
{
    int dx = (now[ODROID_INPUT_RIGHT] ? 1 : 0) - (now[ODROID_INPUT_LEFT] ? 1 : 0);
    int dy = (now[ODROID_INPUT_DOWN] ? 1 : 0) - (now[ODROID_INPUT_UP] ? 1 : 0);
    if (dx || dy) { if (*speed < 14 * 16) *speed += 16; } else *speed = 5 * 16;
    *x += dx * *speed; *y += dy * *speed;
    if (*x < 0) *x = 0;
    if (*x > 319 << 4) *x = 319 << 4;
    if (*y < 0) *y = 0;
    if (*y > 239 << 4) *y = 239 << 4;
}

static void draw_hud(void)
{
    char txt[48];
    if (st.mode == ST_FREE) {
        uint32_t ms = frames_to_ms(st.cur_idx);
        snprintf(txt, sizeof(txt), "%lu:%02lu.%03lu  disc %ld%s",
                 (unsigned long)(ms / 60000), (unsigned long)(ms / 1000 % 60), (unsigned long)(ms % 1000),
                 (long)idx_to_disc(st.cur_idx), st.paused ? "  PAUSE" : "");
        odroid_overlay_draw_text(0, 0, 320, txt, 0xFFFF, 0x0000);
        return;
    }
    if (st.cur_scene < 0) return;
    if (st.cur_scene == attract_scene) {
        if ((st.ticks / 12) & 1) odroid_overlay_draw_text(112, 224, 96, "PRESS GAME", 0xFFFF, 0x0000);
    } else if (st.cur_seq == scenes[st.cur_scene].start_dead) {
        /* tableau de score pendant la resurrection, comme l'arcade */
        if (st.inf_lives) snprintf(txt, sizeof(txt), "SCORE %lu   VIES --", (unsigned long)st.score);
        else snprintf(txt, sizeof(txt), "SCORE %lu   VIES %d", (unsigned long)st.score, st.lives);
        odroid_overlay_draw_text(0, 0, 320, txt, 0xFFFF, 0x0000);
    }
}

/* ------------------------------------------------------------------------ */
/* Sauvegardes                                                              */
/* ------------------------------------------------------------------------ */
static bool SaveState(const char *p)
{
    if (st.mode == ST_SINGE) return false;
    FILE *f = gw_fopen_spare(p, "wb");
    if (!f) return false;
    st.magic = STATE_MAGIC;
    bool ok = fwrite(&st, sizeof(st), 1, f) == 1;
    if (ok && st.mode == ST_ROM) {
        uint32_t n = rom_state_size();
        if (!n) { fclose(f); return false; }     /* cartes sans sauvegarde d'etat */
        uint8_t *b = gw_malloc(n);
        ok = b != NULL;
        if (ok) { rom_state_save(b); ok = fwrite(b, 1, n, f) == n; gw_free(b); }
    }
    fclose(f);
    return ok;
}

static bool LoadState(const char *p)
{
    if (st.mode == ST_SINGE) return false;
    FILE *f = gw_fopen_spare(p, "rb");
    if (!f) return false;
    ld_state_t t;
    bool ok = fread(&t, sizeof(t), 1, f) == 1 && t.magic == STATE_MAGIC
              && t.mode == st.mode && t.cur_idx < hdr.frames;
    if (ok && t.mode == ST_ROM) {
        uint32_t n = rom_state_size();
        uint8_t *b = gw_malloc(n);
        ok = b && fread(b, 1, n, f) == n && rom_state_load(b, n);
        if (b) gw_free(b);
    }
    if (ok && t.mode == ST_GAME)
        ok = t.cur_seq >= 0 && t.cur_seq < nseq && t.cur_scene >= 0 && t.cur_scene < nscene
             && (t.accepted < 0 || t.accepted < nact) && t.total_failed <= MAX_FAIL
             && (nrows == 0 || (t.cur_row < nrows && t.cur_cycle < MAX_COLS));
    fclose(f);
    if (ok) { st = t; stream_next_idx = -1; }
    return ok;
}

static void *Screenshot(void) { return lcd_get_active_buffer(); }

/* --- fonctions de plateforme demandees par le moteur Singe --- */
bool gw_mkdir(const char *path) { return rg_storage_mkdir(path); }
void gw_draw_text(int x, int y, const char *s, uint16_t color)
{
    if (x < 0) x = 0;
    if (x > 300) x = 300;
    odroid_overlay_draw_text((uint16_t)x, (uint16_t)y, (uint16_t)(320 - x), s, color, 0x0000);
}

/* Identifiant du jeu : paquet .gwlp, sinon Titre.txt (ecrit par gwld_tool), sinon nom du fichier */
static void game_id(const char *path, char *out, size_t n)
{
    out[0] = 0;
    const char *pid = gwlp_id();
    if (pid && pid[0]) { strncpy(out, pid, n - 1); out[n - 1] = 0; return; }
    char p[256];
    sibling_path(path, ".txt", p, sizeof(p));
    FILE *f = fopen(p, "r");
    if (f) {
        char line[64] = { 0 };
        /* pas de fgets : absent de certaines versions de l'ABI du firmware (plantage PC=0) */
        if (fread(line, 1, sizeof(line) - 1, f) > 0) {
            size_t i = 0, j = 0;
            while (line[i] == ' ' || line[i] == '\t') i++;
            while (line[i] && line[i] > ' ' && j < n - 1) out[j++] = line[i++];
            out[j] = 0;
        }
        fclose(f);
        if (out[0]) return;
    }
    const char *b = strrchr(path, '/');
    b = b ? b + 1 : path;
    size_t j = 0;
    while (b[j] && b[j] != '.' && j < n - 1) { out[j] = (b[j] >= 'A' && b[j] <= 'Z') ? b[j] + 32 : b[j]; j++; }
    out[j] = 0;
}

static void rom_fail(const char *err)
{
    for (int k = 0; k < 2; k++) {
        lcd_clear_buffers();
        gw_draw_text(8, 100, err, 0xF800);
        gw_draw_text(8, 116, "Mets les ROMs dans /bios/laserdisc/<jeu>/", 0xFFFF);
        lcd_swap();
    }
    for (int i = 0; i < 400; i++) { wdog_refresh(); HAL_Delay(10); }
}

/* Toute la memoire libre du core devient l'arene du moteur (TLSF) */
/* __CORE_BSS_END__ est declare par gw_core_bridge.h (fin du BSS du core) */
static void arena_setup(void)
{
    ram_start = ((uint32_t)&__CORE_BSS_END__ + 31) & ~31u;
    ram_init();
    size_t r = ram_get_free_size();
    if (r > 8192) {
        size_t take = (r - 4096) & ~31u;
        gw_arena_init(ram_malloc(take), take);
    }
    size_t a = ahb_get_free_size();
    if (a > 48 * 1024) { size_t take = a - 32 * 1024; gw_arena_add(ahb_malloc(take), take); }
    size_t d = dtc_get_free_size();
    if (d > 24 * 1024) { size_t take = d - 16 * 1024; gw_arena_add(dtc_malloc(take), take); }
    printf("arene : %u Ko\n", (unsigned)(gw_arena_total() / 1024));
}
static void blit_ld(void) { common_ingame_overlay(); }

static void show_video_errors(void)
{
    if (!gwld_file) {
        gw_draw_text(8, 100, "Video illisible :", 0xF800);
        gw_draw_text(8, 112, open_err[0] ? open_err : "?", 0xFFFF);
    } else if (bad_jpeg) {
        gw_draw_text(8, 100, "Video au mauvais format (4:2:2) :", 0xF800);
        gw_draw_text(8, 112, "reconvertis-la avec gwld_tool.py", 0xFFFF);
    }
}

/* diagnostic de demarrage (temporaire) : une ligne par etape, visible ~0,4 s */
static void diag(const char *s) { (void)s; }   /* etapes de demarrage : coupe */

/* Le disque avance par trames (59,94/s) ou a 29,97 i/s : converti en images du .gwld
   (23,976/24 i/s) il donne 0, 1 ou 2 images par tour (repetitions + sauts = saccades, et
   retours en arriere dans le fichier, tres lents sans "fast seek"). On avance donc d'une
   image par tour tant que le disque joue, en restant a +-1 image de sa position ;
   disque arrete = image exacte ; vrai saut (recherche) = on suit tout de suite. */
static int32_t smooth_idx(int32_t target)
{
    static int32_t vcur = -1, last_t = -1;
    static uint8_t still;
    if (vcur < 0 || target > vcur + 3 || target + 3 < vcur) { vcur = target; still = 0; }
    else {
        if (target != last_t) still = 0; else if (still < 255) still++;
        if (still >= 2) { if (vcur > target + 1 || vcur < target) vcur = target; }
        else {
            vcur++;
            if (vcur > target + 1) vcur = target + 1;
            else if (vcur < target - 1) vcur = target - 1;
        }
    }
    last_t = target;
    if (vcur >= (int32_t)hdr.frames) vcur = (int32_t)hdr.frames - 1;
    if (vcur < 0) vcur = 0;
    return vcur;
}

/* au reveil, le firmware remet l'horloge des reglages : on remet la notre */
static void ld_wake_up(void)
{
    if (odroid_settings_cpu_oc_level_get() == 0) {
        SystemClock_Config(2);
        odroid_audio_init(odroid_audio_sample_rate_get());
        audio_start_playing(N_SMP);
    }
}

/* ------------------------------------------------------------------------ */
/* Point d'entree                                                           */
/* ------------------------------------------------------------------------ */
void app_main(uint8_t load_state, uint8_t start_paused, int8_t save_slot)
{
    gw_core_bridge_init();

    if (LD_DEBUG) start_paused = 0;
    if (start_paused) {
        common_emu_state.pause_after_frames = 2;
        odroid_audio_mute(true);
    } else {
        common_emu_state.pause_after_frames = 0;
    }
    common_emu_state.frame_time_10us = 4166;   /* 24 i/s, recalcule apres lecture du .gwld */

    /* emulation de processeurs + decodage JPEG : on pousse l'horloge (340 MHz) si
       l'utilisateur ne l'a pas deja reglee (meme chose que le core Mega Drive) */
    if (odroid_settings_cpu_oc_level_get() == 0) SystemClock_Config(2);
    odroid_system_init(APPID_CORE, 22050);
    odroid_system_emu_init(&LoadState, &SaveState, &Screenshot, NULL, &ld_wake_up, NULL, NULL);

    JPEG_DecodeToFrameInit((uint32_t)jpeg_work, JPEG_WORK_SIZE);
    lcd_clear_buffers();
    diag("1 core lance");
    arena_setup();
    diag("2 memoire ok");

    /* Disque puis scenes, AVANT de charger une sauvegarde */
    memset(&st, 0, sizeof(st));
    st.cur_scene = st.cur_seq = st.accepted = -1;
    st.mode = ST_FREE;
    bool want_singe = false;
    const char *gpath = ACTIVE_FILE->path;
#if LD_DEBUG
    /* version de test : /cores/laserdisc_debug.txt (ecrit par la sonde) choisit le jeu a ouvrir,
       ex. "/roms/laserdisc/Astron Belt.gwld" ; fichier vide = jeu choisi dans le menu */
    static char dbg_path[256];
    {
        FILE *df = fopen("/cores/laserdisc_debug.txt", "r");
        if (df) {
            size_t n = fread(dbg_path, 1, sizeof(dbg_path) - 1, df);
            fclose(df);
            dbg_path[n] = 0;
            while (n && (dbg_path[n - 1] == '\n' || dbg_path[n - 1] == '\r' || dbg_path[n - 1] == ' ')) dbg_path[--n] = 0;
            if (n > 6) gpath = dbg_path;
        }
    }
#endif
#if LD_DEBUG && !defined(HOST_BUILD)
    dbg_list_bios();
#endif
    bool opened = open_gwld(gpath);
    {
        char m[64];
        if (opened) snprintf(m, sizeof(m), "3 video ok v%lu %lu img", (unsigned long)hdr.ver,
                             (unsigned long)hdr.frames);
        else snprintf(m, sizeof(m), "3 ERR v%lu %.28s", (unsigned long)hdr.ver, open_err);
        diag(m);
    }
    if (opened) {
        char sp[256];
        /* paquet .gwlp : index des clips + jeu Singe eventuel */
        sibling_path(gpath, ".gwlp", sp, sizeof(sp));
        if (gwlp_open(sp)) {
            for (int i = 0; i < gwlp_count(); i++)
                if (gwlp_type(i) == GWLP_INDEX) {
                    char *t = (char *)gwlp_load(i, NULL);
                    if (t) { parse_gwli(t); gw_free(t); }
                }
            want_singe = gwlp_kind() == GWLP_KIND_SINGE;
        }
        diag("4 paquet gwlp teste");
        char gid[40];
        game_id(gpath, gid, sizeof(gid));
        {
            char m[64];
            snprintf(m, sizeof(m), "5 id = %s", gid);
            diag(m);
        }
        if (want_singe) st.mode = ST_SINGE;
        else if (rom_supported(gid)) {
            char err[160];
            for (int k = 0; k < 2; k++) {
                lcd_clear_buffers();
                gw_draw_text(8, 100, "Demarrage du Z80...", 0xFFFF);
                gw_draw_text(8, 112, gid, 0xFFE0);
                lcd_swap();
            }
            if (rom_start(gid, "/bios/laserdisc", err, sizeof(err))) {
                st.mode = ST_ROM;
                /* la numerotation du disque est fixee par le jeu (23,976 pour Dragon's Lair) */
                for (uint32_t i = 0; i < nseg; i++) segs[i].fps_milli = rom_disc_fps();
            } else rom_fail(err);
        } else {
            sibling_path(gpath, ".gwls", sp, sizeof(sp));
            if (load_scenes(sp)) st.mode = ST_GAME;
        }
    }

    lcd_clear_buffers();
    load_otab(st.mode == ST_SINGE);      /* avant Lua, qui prend ensuite toute la memoire libre */
    if (st.mode == ST_SINGE) {
        /* premiere fois : compilation des scripts (quelques secondes) */
        gw_draw_text(60, 110, "Chargement du jeu Singe...", 0xFFFF);
        lcd_swap();
        gw_draw_text(60, 110, "Chargement du jeu Singe...", 0xFFFF);
        singe_start();
        /* scripts du "Framework" Singe : les morts commencent a offsetDeath */
        double od = singe_global_number("offsetDeath", -1);
        if (od > 0) { park_seed = (int32_t)ldp_disc_to_idx((int32_t)od); park_choose(); }
        lcd_clear_buffers();
    } else if (load_state) odroid_system_emu_load_state(save_slot);

    odroid_dialog_choice_t opts[] = { ODROID_DIALOG_CHOICE_LAST };
    odroid_gamepad_state_t joy;
    uint8_t now[ODROID_INPUT_MAX], prev[ODROID_INPUT_MAX];
    memset(prev, 0, sizeof(prev));

    {
        char m[64];
        snprintf(m, sizeof(m), "6 mode %d, boucle", (int)st.mode);
        diag(m);
    }
    common_emu_state.frame_time_10us = (uint16_t)(100000000ULL / out_fps_milli); /* 24 i/s -> 4166 */
    audio_start_playing(N_SMP);
    common_emu_enable_dwt_cycles();
    ld_prof.magic = 0x4650444C;   /* "LDPF" */
    uint32_t prof_t0 = common_emu_get_dwt_cycles();

    while (true) {
        wdog_refresh();
#if LD_DEBUG && !defined(HOST_BUILD)
        dbg_fpull_poll();
#endif
        bool draw = common_emu_frame_loop();
        odroid_input_read_gamepad(&joy);
        {
            uint32_t rm = ld_remote & ~(1u << ODROID_INPUT_POWER);   /* jamais la veille a distance */
            for (int k = 0; k < ODROID_INPUT_MAX; k++) if (rm & (1u << k)) joy.values[k] = 1;
        }
        /* menu / veille du firmware : il peut ouvrir des fichiers (etats, captures, reglages) ;
           on lui rend la place de l'acces video gare (rouvert ~10 s apres) */
        if (joy.values[ODROID_INPUT_MENU] || joy.values[ODROID_INPUT_VOLUME] || joy.values[ODROID_INPUT_POWER])
            if (vh[1 - vcur]) ld_release_spare();
        common_emu_input_loop(&joy, opts, &blit_ld);
        common_emu_input_loop_handle_turbo(&joy);
        for (int k = 0; k < ODROID_INPUT_MAX; k++) now[k] = joy.values[k] ? 1 : 0;

        if (st.mode == ST_SINGE) {
            /* --- jeu Singe --- */
            uint32_t idx = (uint32_t)smooth_idx((int32_t)ldp_disc_to_idx(singe_disc_frame()));
            prof_seek = 0; prof_hops = 0;
            uint32_t pc0 = common_emu_get_dwt_cycles();
            if (gwld_file) read_frame(idx, draw);
            uint32_t pc1 = common_emu_get_dwt_cycles();
#define EDGE(k) (now[k] && !prev[k])
#define FALL(k) (!now[k] && prev[k])
            static const struct { uint8_t key, sw; } map[] = {
                { ODROID_INPUT_UP, SW_UP }, { ODROID_INPUT_DOWN, SW_DOWN },
                { ODROID_INPUT_LEFT, SW_LEFT }, { ODROID_INPUT_RIGHT, SW_RIGHT },
                { ODROID_INPUT_A, SW_BUTTON1 }, { ODROID_INPUT_B, SW_BUTTON2 },
                { ODROID_INPUT_X, SW_START1 }, { ODROID_INPUT_Y, SW_COIN1 },
            };
            /* jeu de tir : la croix deplace le viseur au lieu d'envoyer des directions */
            static int8_t gun = -1;
            static int32_t gx = 160 << 4, gy = 120 << 4, gspd = 0;
            if (gun < 0) {
                /* viseur seulement pour les jeux de tir (le Framework definit aussi onMouseMoved) */
                static const char *const guns[] = { "maddog", "wsjr", "johnny", "cp_hd", "cp2dw", "crime", "space_pirates", "spacepirates",
                                                    "lbh", "bounty", "gallagher", "fastdraw", "marbvice", "tierras", "drugwars", "platoon", "freedomfighter", NULL };
                const char *sc = gwlp_script();
                gun = 0;
                for (int k = 0; guns[k] && sc; k++) if (strstr(sc, guns[k])) gun = singe_wants_mouse() ? (singe_gun_mp() || strstr(sc, "platoon") ? 2 : strstr(sc, "freedomfighter") ? 3 : 1) : 0;   /* 2 : tir = BUTTON3 ; 3 : B + croix = directions */
            }
            /* gun 3 (Freedom Fighter : tir dans une zone, rares actions direction + tir) :
               B maintenu = la croix envoie des directions, le viseur ne bouge pas */
            static uint8_t dir_on[4];
            bool bmod = gun == 3 && now[ODROID_INPUT_B];
            if (gun && !bmod) {
                cursor_step(now, &gx, &gy, &gspd);
                singe_mouse_move(gx >> 4, gy >> 4);
            }
            if (gun == 3)
                for (int k = 0; k < 4; k++) {
                    uint8_t on = bmod && now[map[k].key];
                    if (on != dir_on[k]) { singe_input(map[k].sw, on); dir_on[k] = on; }
                }
            for (size_t k = 0; k < sizeof(map) / sizeof(map[0]); k++) {
                if (gun && k < 4) continue;                  /* UP/DOWN/LEFT/RIGHT */
                if (gun == 3 && map[k].key == ODROID_INPUT_B) continue;
                int sw = map[k].sw;
                if (gun == 2) sw = sw == SW_BUTTON1 ? SW_BUTTON3 : sw == SW_BUTTON2 ? SW_BUTTON1 : sw;   /* A = tir, B = rechargement */
                if (EDGE(map[k].key)) singe_input(sw, true);
                if (FALL(map[k].key)) singe_input(sw, false);
            }
#undef EDGE
#undef FALL
            memcpy(prev, now, sizeof(prev));
            uint32_t fs0 = ld_prof_fs_cyc;
            uint32_t pc2 = common_emu_get_dwt_cycles();
            singe_frame((uint16_t *)lcd_get_active_buffer(), draw);
            uint32_t pc3 = common_emu_get_dwt_cycles();
            {
                uint32_t now_c = common_emu_get_dwt_cycles();
                volatile ld_prof_ent_t *pe = &ld_prof.e[ld_prof.pos & 511];
                uint32_t fs = ld_prof_fs_cyc - fs0;
                pe->idx = (uint16_t)idx;
                int sp = 1 - vcur;
                pe->flags = (uint8_t)((draw ? 1 : 0) | (prof_seek ? 2 : 0) | (fs ? 4 : 0) | (vcur ? 8 : 0)
                                      | (vh[sp] ? 16 : 0) | (vh[sp] && park_off_ok && vpos[sp] == park_off ? 32 : 0));
                pe->hops = prof_hops;
                pe->c_read = pc1 - pc0;
                pe->c_lua = pc3 - pc2;
                pe->c_fs = fs;
                pe->c_loop = now_c - prof_t0;     /* du debut du tour precedent a ici */
                if (ld_prof.count > 2 && pe->c_loop > ld_prof.worst_loop) ld_prof.worst_loop = pe->c_loop;
                prof_t0 = now_c;
                ld_prof.park_idx = park_idx; ld_prof.park_seed = park_seed; ld_prof.park_step = park_step;
                ld_prof.pos = (ld_prof.pos + 1) & 511;
                ld_prof.count++;
            }
            if (singe_quit_requested()) odroid_system_switch_app(0);

            static int16_t mix[N_SMP];
            bool vid = singe_video_audio_on();
            for (int i = 0; i < N_SMP; i++) mix[i] = vid ? audio_buf[i] : 0;
            singe_mix(mix, N_SMP);
            singe_advance();
            ld_output(mix, audio_get_active_buffer(), N_SMP, false);
            if (draw) { blit_ld(); lcd_swap(); }   /* image sautee : ne pas montrer l'ancien tampon */
            common_emu_sound_sync(false);
            continue;
        }

        if (st.mode == ST_ROM) {
            /* --- jeu a ROM (Z80) --- */
#define EDGE(k) (now[k] && !prev[k])
#define FALL(k) (!now[k] && prev[k])
            bool ace = rom_is_ace();
            static const struct { uint8_t key, ri; } rmap[] = {
                { ODROID_INPUT_UP, RI_UP }, { ODROID_INPUT_DOWN, RI_DOWN },
                { ODROID_INPUT_LEFT, RI_LEFT }, { ODROID_INPUT_RIGHT, RI_RIGHT },
                { ODROID_INPUT_A, RI_BUTTON1 }, { ODROID_INPUT_X, RI_START1 },
                { ODROID_INPUT_Y, RI_COIN1 },
            };
            for (size_t k = 0; k < sizeof(rmap) / sizeof(rmap[0]); k++) {
                if (EDGE(rmap[k].key)) rom_input(rmap[k].ri, true);
                if (FALL(rmap[k].key)) rom_input(rmap[k].ri, false);
            }
            if (ace) {   /* Space Ace : START (X) = cadet, B = space ace */
                if (EDGE(ODROID_INPUT_X)) rom_input(RI_SKILL1, true);
                if (FALL(ODROID_INPUT_X)) rom_input(RI_SKILL1, false);
                if (EDGE(ODROID_INPUT_B)) rom_input(RI_SKILL3, true);
                if (FALL(ODROID_INPUT_B)) rom_input(RI_SKILL3, false);
            } else if (rom_has_led_scores()) {
                if (EDGE(ODROID_INPUT_B)) rom_toggle_scores();
            } else {     /* autres cartes : B = bouton 2, START (X) sert aussi de bouton 3 en jeu */
                if (EDGE(ODROID_INPUT_B)) rom_input(RI_BUTTON2, true);
                if (FALL(ODROID_INPUT_B)) rom_input(RI_BUTTON2, false);
                if (EDGE(ODROID_INPUT_X)) rom_input(RI_SKILL3, true);
                if (FALL(ODROID_INPUT_X)) rom_input(RI_SKILL3, false);
            }
#undef EDGE
#undef FALL
            memcpy(prev, now, sizeof(prev));
            uint32_t rc0 = common_emu_get_dwt_cycles();
            rom_run_tick(out_fps_milli);
            st.cur_idx = smooth_idx((int32_t)ldp_disc_to_idx(rom_disc_frame()));
            prof_seek = 0;
            uint32_t rc1 = common_emu_get_dwt_cycles();
            if (gwld_file) read_frame(st.cur_idx, draw);
            uint32_t rc2 = common_emu_get_dwt_cycles();
            if (draw) rom_draw_overlay((uint16_t *)lcd_get_active_buffer());   /* graphismes de la carte */
            rom_draw_scores(gw_draw_text);
            show_video_errors();
            static int16_t rmix[N_SMP];
            static uint32_t last_idx = 0xFFFFFFFF;
            static int32_t gain = 0;              /* 0..256, fondu pour eviter les clics */
            bool vid = rom_disc_audio_on();
            /* image figee alors que le lecteur "joue" (fin de la video convertie atteinte, ex. Star
               Blazer apres la piece) : on rejouerait le meme bloc de son -> bourdonnement strident */
            static uint8_t same_n;
            if (st.cur_idx == last_idx) { if (same_n < 255) same_n++; } else same_n = 0;
            if (same_n >= 3) vid = false;
            /* vrai saut seulement (recherche) : l'image avance de 0 a 2 par tour en lecture normale */
            bool jump = st.cur_idx > last_idx + 30 || st.cur_idx + 30 < last_idx;   /* vraie recherche seulement */
            last_idx = st.cur_idx;
            if (jump) gain = 0;                   /* recherche : on repart du silence */
            int32_t target = vid ? 256 : 0;
            for (int i = 0; i < N_SMP; i++) {
                if (gain < target) gain += 16; else if (gain > target) gain -= 16;
                if (gain > 256) gain = 256;
                if (gain < 0) gain = 0;
                rmix[i] = (int16_t)((audio_buf[i] * gain) >> 8);
            }
            int32_t pk_raw = 0, pk_lvl = 0;
            for (int i = 0; i < N_SMP; i++) { int32_t a = audio_buf[i] < 0 ? -audio_buf[i] : audio_buf[i]; if (a > pk_raw) pk_raw = a; }
            ld_level(rmix, N_SMP);                /* on nivelle le disque seul, puis on ajoute les puces son */
            for (int i = 0; i < N_SMP; i++) { int32_t a = rmix[i] < 0 ? -rmix[i] : rmix[i]; if (a > pk_lvl) pk_lvl = a; }
            rom_mix(rmix, N_SMP, 22050);
            {   /* journal (jeux a ROM) : c_lua = temps du processeur emule, c_fs = pic brut << 16 | pic apres niveleur */
                uint32_t now_c = common_emu_get_dwt_cycles();
                volatile ld_prof_ent_t *pe = &ld_prof.e[ld_prof.pos & 511];
                pe->idx = (uint16_t)st.cur_idx;
                pe->flags = (uint8_t)((draw ? 1 : 0) | (prof_seek ? 2 : 0) | (vid ? 64 : 0) | (jump ? 128 : 0));
                pe->hops = (uint8_t)(gain >> 1);
                pe->c_read = rc2 - rc1; pe->c_lua = rc1 - rc0; pe->c_fs = ((uint32_t)pk_raw << 16) | (uint32_t)pk_lvl;
                pe->c_loop = now_c - prof_t0; prof_t0 = now_c;
                
                ld_prof.pos = (ld_prof.pos + 1) & 511; ld_prof.count++;
            }
            ld_volume(rmix, audio_get_active_buffer(), N_SMP, false);
            if (draw) { blit_ld(); lcd_swap(); }   /* image sautee : ne pas montrer l'ancien tampon */
            common_emu_sound_sync(false);
            continue;
        }

        /* 1. image courante (+ son audio) */
        bool silent = (st.mode == ST_FREE && st.paused);
        if (gwld_file) read_frame(st.cur_idx, draw);
        if (draw && gwld_file) draw_hud();
        show_video_errors();

        /* 2. entrees */
#define EDGE(k) (now[k] && !prev[k])
        bool up = now[ODROID_INPUT_UP], dn = now[ODROID_INPUT_DOWN];
        bool lf = now[ODROID_INPUT_LEFT], rt = now[ODROID_INPUT_RIGHT];
        bool e_up = EDGE(ODROID_INPUT_UP), e_dn = EDGE(ODROID_INPUT_DOWN);
        bool e_lf = EDGE(ODROID_INPUT_LEFT), e_rt = EDGE(ODROID_INPUT_RIGHT);
        uint16_t pressed = 0;
        if (e_up) pressed |= 1u << IN_UP;
        if (e_dn) pressed |= 1u << IN_DOWN;
        if (e_lf) pressed |= 1u << IN_LEFT;
        if (e_rt) pressed |= 1u << IN_RIGHT;
        if (EDGE(ODROID_INPUT_A) || EDGE(ODROID_INPUT_B)) pressed |= 1u << IN_ACTION;
        if (EDGE(ODROID_INPUT_X)) pressed |= 1u << IN_START;
        if (up && lf && (e_up || e_lf)) pressed |= 1u << IN_UPLEFT;
        if (up && rt && (e_up || e_rt)) pressed |= 1u << IN_UPRIGHT;
        if (dn && lf && (e_dn || e_lf)) pressed |= 1u << IN_DOWNLEFT;
        if (dn && rt && (e_dn || e_rt)) pressed |= 1u << IN_DOWNRIGHT;
        held_mask = (up ? 1u << IN_UP : 0) | (dn ? 1u << IN_DOWN : 0) |
                    (lf ? 1u << IN_LEFT : 0) | (rt ? 1u << IN_RIGHT : 0);
#undef EDGE

        /* 3. avancer le disque / la logique */
        if (gwld_file) {
            if (st.mode == ST_FREE) free_tick(now, prev);
            else game_tick(pressed);
        }
        memcpy(prev, now, sizeof(prev));

        /* 4. audio (silence sur image fixe ou pause) */
        bool still = st.mode == ST_GAME && st.cur_seq >= 0 && (seqs[st.cur_seq].flags & F_SINGLE);
        ld_output(audio_buf, audio_get_active_buffer(), N_SMP, silent || still);

        if (draw) { blit_ld(); lcd_swap(); }
        common_emu_sound_sync(false);
    }
}
