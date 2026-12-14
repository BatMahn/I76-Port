/*
 * i76splash - the game's launcher: the CD's autorun program SPLASH.EXE (AUTORUN.INF "open=splash.exe"), rebuilt.
 * What it does was read from SPLASH.EXE (image base 0x400000; docs/DECOMP.md "SPLASH.EXE", re/spdis.py); the
 * pictures, the music and the previews are read at run time from the player's game folder (the CD's SP256\*.BMP,
 * MUSIC.WAV, AVI\*.AVI) and SPLASH.EXE's own resources (IDB_BITMAP, the icon) - nothing of the game is in the port.
 *
 * The original (WinMain 0x403b50, window procedure 0x403510):
 *   - one copy at a time (0x403a50: FindWindow of its class, brought to the front instead); a black popup over the
 *     whole screen (class "Start Interstate '76 Control Screen", 0x403a50) holding a 640 x 480 popup in its middle
 *     ("Start Interstate '76", 0x403950: black class brush), the picture SP256\SCREEN.BMP (0x4024b0)
 *   - buttons are owner-drawn Windows buttons (0x403da0: "button", style 0x5000000b, at x, y+2, w x h-2), each two
 *     bitmaps (0x403c80): the "up" one drawn normally, the "dn" one (flames) while the mouse holds it down
 *     (WM_DRAWITEM 0x403470 -> 0x403e80: ODS_SELECTED picks +0x228 over +0x224; blitted from the bitmaps' row 2)
 *   - four sets of buttons (the tables at 0x40a110 / 0x40a120) and the play / install and exit buttons beside them:
 *       main      PLAY (INSTALL when the game is not installed), EXIT, MORE
 *       more      PLAY / INSTALL, EXIT, UNINSTALL, PREVIEWS, ELECTRONIC REGISTRATION, ABOUT ACTIVISION, I'76 HELP,
 *                 ACTIVISION WEBPAGE (MORE: 0x402a60)
 *       previews  TIME COMMANDO DEMO, DARK REIGN AVI, MERCENARIES DEMO, HYPERBLADE DEMO, A 10 CUBA AVI, HEAVY GEAR
 *                 AVI, BACK (PREVIEWS: 0x402840 asks for disc 1, then 0x402b60)
 *       play      FULL SCREEN, WINDOW, BACK (PLAY: 0x402ad0)
 *   - MUSIC.WAV loops from the start (PlaySound SND_FILENAME | SND_LOOP | SND_ASYNC, 0x402817) and stops when
 *     anything is started
 *   - what each button does: the command switch 0x403000 (table 0x4033d0 / 0x403434, ids from 0x65)
 *
 * The port (ASSUMPTIONS.md "splash" says where it differs and why):
 *   PLAY, then FULL SCREEN or WINDOW  start the game - the port's i76 beside the launcher (i76game.exe in the
 *                 Windows zip, whose I76.exe is this launcher) - as a child process: "i76 <game folder>
 *                 -fullscreen" or "-windowed" (the original: i76.exe from the registry's App Paths, WINDOW adding
 *                 " /GDI", 0x4030c9 / 0x4030f2). The game opens on its own main menu. The launcher hides while it
 *                 runs and ends when it ends (the original closed at once, 0x402f20); if the game fails it comes
 *                 back with the reason
 *   PREVIEWS      the three AVIs play (tools/i76avi.c: Cinepak, as Video for Windows did for VIDDLL.DLL) centred on
 *                 black, a click or Space stops them (0x4036af, 0x4035bd), then the previews again with the music
 *   ABOUT ACTIVISION  SP256\ABOUT.BMP behind the buttons (0x403074), until a screen change puts SCREEN.BMP back
 *   ACTIVISION WEBPAGE  the web browser at http://www.activision.com (0x40339e: the "http" shell command + the URL)
 *   I'76 HELP     the original runs "help.exe readme.hlp" (WinHelp, which current systems no longer have): the
 *                 game folder's README.TXT (the CD's technical notes) is opened instead, in the system's viewer
 *   UNINSTALL, ELECTRONIC REGISTRATION, the three DEMOs, INSTALL  shown and pressed as in the original; nothing is
 *                 run - a short note says why (the original's own message boxes where it had them: "Interstate
 *                 '76 is not installed.", "Please insert Interstate '76 Disc 1")
 *   EXIT          quits
 * "Installed" (0x4019e0 / 0x401a80: the registry's App Paths and Activision key, and i76.exe there) is, for the
 * port: the game folder holds I76.ZFS and the game program is beside the launcher. The port adds one thing of its
 * own, kept apart from the original's art: a small "PORT SETTINGS" line under the buttons, in the game's
 * BASE6X7.FNT, opening a panel for what the original has no place for (the game folder, the music folder's state,
 * whole-multiple scaling, the cutscenes' look and shape - I76PORT.CFG - and this launcher's full screen).
 *
 * The game folder: the first argument, else I76_DIR, else the one remembered (launcher_game_folder= in the per-user
 * I76PORT.CFG, bookmark.h's bm_folder without a game folder), else "I76-game" where the game looks (FOLDER_SETUP.md);
 * the first that holds I76.ZFS. None: a folder chooser, and the choice remembered.
 *
 * The window: as the original, the whole screen black with the 640 x 480 picture in the middle (here scaled by the
 * largest whole multiple that fits); Alt+Enter (Cmd+F on macOS) for a window instead, kept as launcher_fullscreen=.
 *
 *   i76splash [gamefolder] [-windowed|-fullscreen] [-test "command; command ..."]
 * -test (for headless checks, SDL_VIDEO_DRIVER=offscreen): one command a frame - click x,y / down x,y / up x,y /
 *   move x,y (the 640 x 480 picture's coordinates), key <name> (SDL key name), wait <ms>, shot <file.bmp> (the
 *   window as drawn), folder <path> (as if chosen in the folder dialog), waitgame <s> (wait for the game started,
 *   at most s seconds), killgame, quit. Message boxes are printed instead of shown.
 */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/bookmark.h"
#include "../src/vidfx.h"
#include "i76avi.h"

#ifndef I76_VERSION
#define I76_VERSION "dev"
#endif
#ifdef _WIN32
#define EXE ".exe"
#else
#define EXE ""
#endif

#define W 640
#define H 480

/* ---------------------------------------------------------------------------------------------------------------- */
/* the original's buttons: 0x401d60 (the objects' init 0x403c80(up, dn, id, x, y, w, h)), in its order */

enum { B_BACK7B, B_BACK7C, B_ABTI, B_ABACT, B_INST, B_EREG, B_UNINS, B_HLP, B_MORE, B_EXIT, B_PLAY, B_PREV, B_TIME,
       B_DR, B_MERC, B_HB, B_CUBA, B_BLAST, B_WEB, B_SINFO, B_FULL, B_WIN, B_BACK9A, NBTN };
static const struct { unsigned obj; int id; const char *up, *dn; int x, y, w, h; } BTN[NBTN] = {
    { 0x411690, 0x7b, "backu", "backd", 545, 419, 100, 65 },      /* never created (no set holds it) */
    { 0x411af0, 0x7c, "backu", "backd", 545, 419, 100, 65 },      /* previews' BACK */
    { 0x411e30, 0x6a, "abtiup", "abtidn", 0, 0, 96, 79 },         /* never created; its bitmaps are not on the CD */
    { 0x40f558, 0x6b, "abactup", "abactdn", 503, 0, 137, 80 },
    { 0x40e718, 0x70, "instup", "instdn", 235, 382, 169, 81 },
    { 0x40d8d8, 0x69, "eregup", "eregdn", 501, 107, 139, 70 },
    { 0x4106d0, 0x6d, "uninsup", "uninsdn", 508, 202, 132, 59 },
    { 0x410380, 0x6c, "hlpup", "hlpdn", 0, 108, 116, 64 },
    { 0x410918, 0x67, "moreup", "moredn", 0, 411, 136, 69 },
    { 0x410b48, 0x68, "exitup", "exitdn", 545, 419, 95, 61 },
    { 0x40f788, 0x65, "playup", "playdn", 235, 382, 169, 81 },
    { 0x411230, 0x83, "prevup", "prevdn", 0, 202, 112, 59 },
    { 0x40d450, 0x85, "timeup", "timedn", 0, 0, 164, 80 },
    { 0x40f210, 0x86, "drup", "drdn", 0, 98, 131, 84 },
    { 0x40fcf0, 0x87, "mercup", "mercdn", 0, 194, 148, 89 },
    { 0x411460, 0x88, "hbup", "hbdn", 504, 199, 136, 80 },
    { 0x40e948, 0x89, "cubaup", "cubadn", 520, 99, 120, 83 },
    { 0x40e1b0, 0x8a, "blastup", "blastdn", 472, 0, 168, 86 },
    { 0x40eed8, 0x96, "webu", "webd", 0, 0, 137, 80 },
    { 0x40d680, 0x97, "sinfou", "sinfod", 503, 0, 137, 80 },      /* never created; its bitmaps are not on the CD */
    { 0x410150, 0x98, "fullu", "fulld", 0, 335, 215, 81 },
    { 0x40ff20, 0x99, "winu", "wind", 445, 335, 194, 83 },
    { 0x40e4e8, 0x9a, "backu", "backd", 545, 419, 100, 65 },      /* play's BACK */
};
/* the sets: 0x40a110 (lists at 0x40a0c0) with their counts at 0x40a120 */
static const int SET0[] = { B_MORE }, SET1[] = { B_UNINS, B_PREV, B_EREG, B_ABACT, B_HLP, B_WEB },
                 SET2[] = { B_TIME, B_DR, B_MERC, B_HB, B_CUBA, B_BLAST, B_BACK7C }, SET3[] = { B_FULL, B_WIN, B_BACK9A };
static const int *const SETS[4] = { SET0, SET1, SET2, SET3 };
static const int SETN[4] = { 1, 6, 7, 3 };
enum { BG_SCREEN, BG_ABOUT, BG_ABTI, BG_MOVIE, NBG };   /* 0x410fa4, 0x410fa8, 0x40e3dc, 0x4106c8 */
#define PORT_LINK NBTN                                   /* the port's own "PORT SETTINGS" line */

typedef struct { int w, h; uint32_t *px; } image;

/* ---------------------------------------------------------------------------------------------------------------- */
/* the launcher's state */

static struct {
    char game[1024];          /* the game folder */
    char prog[1100];          /* the game program */
    char user_cfg[1100];      /* the per-user I76PORT.CFG (launcher_*) */
    char game_cfg[1100];      /* the game's I76PORT.CFG (beside I76PLYR.DEF) */
    char splash_exe[1100];    /* the game folder's SPLASH.EXE ("" none) */
    image up[NBTN], dn[NBTN], bg[NBG];
    uint8_t *font;            /* BASE6X7.FNT (NULL: SDL's debug font) */
    size_t font_len;
    int have_art;             /* SP256\SCREEN.BMP read */
    /* the original's variables */
    int screen;               /* 0x41207c: 0 main, 1 more, 2 previews, 3 play, 7 a preview playing */
    int bgi;                  /* 0x41205c */
    int installed;            /* 0x41206c */
    int more_seen;            /* 0x412098 */
    int launching;            /* 0x412080: commands ignored */
    Uint64 more_block;        /* 0x412068 until the 1 s timer 0x29a */
    int alive[NBTN];          /* the button windows that exist */
    int pressed, inside;      /* the button held down (capture) and whether the pointer is on it */
    /* the port's */
    int settings;             /* the settings panel open */
    int set_pressed;          /* its row held down (-1) */
    float mx, my;             /* the pointer in picture coordinates */
    int fullscreen;           /* this launcher's window */
    int integer_scale, videos, video_fit, game_fullscreen;   /* the game's I76PORT.CFG */
    char music_state[300];
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex;
    uint32_t canvas[W * H];
    SDL_AudioDeviceID dev;
    SDL_AudioStream *music, *movie_audio;
    uint8_t *music_wav;
    Uint32 music_len;
    int music_on;
    i76avi *avi;
    Uint64 avi_start;
    int avi_shown;
    uint32_t *avi_pic;
    SDL_Process *child;
    Uint64 child_start;
    int test;                 /* -test: messages printed */
    SDL_AtomicInt have_pending;
    char pending_folder[1100];
    int choosing;             /* a folder dialog is open */
    int need_folder;          /* no game folder yet: nothing but the chooser */
    int quit;
} S;

/* ---------------------------------------------------------------------------------------------------------------- */
/* small helpers */

static void note(SDL_MessageBoxFlags kind, const char *title, const char *text)
{
    printf("splash: [%s] %s\n", title, text);
    fflush(stdout);
    if (!S.test) SDL_ShowSimpleMessageBox(kind, title, text, S.win);
}

static int exists(const char *p, SDL_PathType t)
{
    SDL_PathInfo i;
    return SDL_GetPathInfo(p, &i) && i.type == t;
}

typedef struct { const char *want; char got[256]; } ci_ctx;
static SDL_EnumerationResult SDLCALL ci_cb(void *ud, const char *dir, const char *name)
{
    (void)dir;
    ci_ctx *c = ud;
    if (SDL_strcasecmp(name, c->want)) return SDL_ENUM_CONTINUE;
    snprintf(c->got, sizeof c->got, "%s", name);
    return SDL_ENUM_SUCCESS;
}

/* dir + rel ('/'-separated) with every part found whatever its case (the CD's names are upper case, a copy made
 * on Linux may be lower); 0 if it exists */
static int ci_path(const char *dir, const char *rel, char *out, size_t n)
{
    char cur[1100], part[256];
    snprintf(cur, sizeof cur, "%s", dir);
    while (*rel) {
        size_t k = strcspn(rel, "/");
        snprintf(part, sizeof part, "%.*s", (int)k, rel);
        rel += k + (rel[k] == '/');
        ci_ctx c = { part, "" };
        if (!SDL_EnumerateDirectory(cur, ci_cb, &c) || !c.got[0]) return -1;
        size_t l = strlen(cur);
        char sep[2] = { 0, 0 };
        if (l && cur[l - 1] != '/' && cur[l - 1] != '\\') sep[0] = '/';
        size_t room = sizeof cur - strlen(cur) - 1;
        if (strlen(sep) + strlen(c.got) > room) return -1;
        strcat(cur, sep);
        strcat(cur, c.got);
    }
    snprintf(out, n, "%s", cur);
    return 0;
}

static uint8_t *game_file(const char *rel, size_t *len)
{
    char p[1100];
    if (!S.game[0] || ci_path(S.game, rel, p, sizeof p)) return NULL;
    return SDL_LoadFile(p, len);
}

static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return rd16(p) | rd16(p + 2) << 16; }

/* a DIB (BITMAPINFOHEADER, its colour table and bits; 1, 4, 8 or 24 bits, uncompressed) as 0xffRRGGBB; for an
 * icon's DIB (icon != 0) the height is doubled and the AND mask after the colours makes pixels clear */
static int dib(const uint8_t *d, size_t len, image *im, int icon)
{
    memset(im, 0, sizeof *im);
    if (len < 40 || rd32(d) < 40) return -1;
    int32_t w = (int32_t)rd32(d + 4), h = (int32_t)rd32(d + 8);
    int bpp = (int)rd16(d + 14), comp = (int)rd32(d + 16), top = h < 0;
    if (h < 0) h = -h;
    if (icon) h /= 2;
    if (w < 1 || h < 1 || w > 4096 || h > 4096 || comp || (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24)) return -1;
    uint32_t ncol = bpp <= 8 ? (rd32(d + 32) ? rd32(d + 32) : 1u << bpp) : 0;
    if (ncol > 256) return -1;
    size_t pal = rd32(d), bits = pal + 4 * (size_t)ncol, stride = (((size_t)w * (size_t)bpp + 31) / 32) * 4;
    size_t mstride = (((size_t)w + 31) / 32) * 4;
    if (bits + stride * (size_t)h + (icon ? mstride * (size_t)h : 0) > len) return -1;
    im->px = malloc(sizeof *im->px * (size_t)w * (size_t)h);
    if (!im->px) return -1;
    im->w = w;
    im->h = h;
    for (int y = 0; y < h; y++) {
        const uint8_t *row = d + bits + stride * (size_t)(top ? y : h - 1 - y);
        const uint8_t *mrow = d + bits + stride * (size_t)h + mstride * (size_t)(h - 1 - y);
        for (int x = 0; x < w; x++) {
            uint32_t c;
            if (bpp == 24) c = (uint32_t)row[x * 3 + 2] << 16 | (uint32_t)row[x * 3 + 1] << 8 | row[x * 3];
            else {
                unsigned i = bpp == 8 ? row[x] : bpp == 4 ? (row[x / 2] >> (x & 1 ? 0 : 4)) & 15 : (row[x / 8] >> (7 - (x & 7))) & 1;
                const uint8_t *q = d + pal + 4 * (size_t)(i < ncol ? i : 0);
                c = (uint32_t)q[2] << 16 | (uint32_t)q[1] << 8 | q[0];
            }
            int clear = icon && (mrow[x / 8] >> (7 - (x & 7))) & 1;
            im->px[(size_t)y * (size_t)w + (size_t)x] = (clear ? 0u : 0xff000000u) | c;
        }
    }
    return 0;
}

static int bmp_load(const char *rel, image *im)
{
    size_t len = 0;
    uint8_t *d = game_file(rel, &len);
    int r = -1;
    if (d && len > 14 && d[0] == 'B' && d[1] == 'M') r = dib(d + 14, len - 14, im, 0);
    SDL_free(d);
    return r;
}

/* SPLASH.EXE's resource of type t named name (or numbered id when name is NULL): its bytes in the loaded file */
static const uint8_t *pe_res(const uint8_t *d, size_t len, unsigned t, const char *name, unsigned id, size_t *n)
{
    if (len < 0x40 || d[0] != 'M' || d[1] != 'Z') return NULL;
    uint32_t pe = rd32(d + 0x3c);
    if (pe + 0x18 + 0x60 + 8 * 3 > len || memcmp(d + pe, "PE\0\0", 4)) return NULL;
    unsigned nsec = rd16(d + pe + 6), opt = rd16(d + pe + 20);
    const uint8_t *sec = d + pe + 24 + opt;
    uint32_t rva = rd32(d + pe + 24 + 0x70);   /* data directory 2: the resources (PE32) */
    if ((size_t)(sec - d) + 40 * (size_t)nsec > len) return NULL;
    #define RVA2OFF(r, o) do { o = 0; for (unsigned s_ = 0; s_ < nsec; s_++) { uint32_t va_ = rd32(sec + 40 * s_ + 12), sz_ = rd32(sec + 40 * s_ + 16), raw_ = rd32(sec + 40 * s_ + 20); \
        if ((r) >= va_ && (r) < va_ + sz_) o = raw_ + ((r) - va_); } } while (0)
    size_t base;
    RVA2OFF(rva, base);
    if (!base || base + 16 > len) return NULL;
    size_t dir = base;
    for (int level = 0; level < 3; level++) {
        if (dir + 16 > len) return NULL;
        unsigned nn = rd16(d + dir + 12), ni = rd16(d + dir + 14);
        size_t found = 0;
        for (unsigned e = 0; e < nn + ni && dir + 16 + 8 * (e + 1) <= len; e++) {
            uint32_t key = rd32(d + dir + 16 + 8 * e), off = rd32(d + dir + 16 + 8 * e + 4);
            int match = level == 2;   /* any language */
            if (level == 0) match = !(key & 0x80000000u) && key == t;
            if (level == 1) {
                if (name && (key & 0x80000000u)) {
                    size_t s = base + (key & 0x7fffffffu);
                    unsigned l = s + 2 <= len ? rd16(d + s) : 0;
                    match = l == strlen(name) && s + 2 + 2 * l <= len;
                    for (unsigned k = 0; match && k < l; k++) match = rd16(d + s + 2 + 2 * k) == (unsigned char)name[k];
                } else if (!name) match = !(key & 0x80000000u) && key == id;
            }
            if (match) { found = base + (off & 0x7fffffffu); if (level < 2 && !(off & 0x80000000u)) return NULL; break; }
        }
        if (!found) return NULL;
        dir = found;
    }
    if (dir + 8 > len) return NULL;
    size_t o;
    RVA2OFF(rd32(d + dir), o);
    *n = rd32(d + dir + 4);
    #undef RVA2OFF
    return o && o + *n <= len ? d + o : NULL;
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* settings files: "key=value" lines; a key set rewrites its line and keeps every other */

static char *cfg_get(const char *path, const char *key, char *out, size_t n)
{
    size_t len = 0, kl = strlen(key);
    char *d = path[0] ? SDL_LoadFile(path, &len) : NULL;
    char *r = NULL;
    for (char *p = d; p && *p;) {
        char *e = strchr(p, '\n');
        size_t l = e ? (size_t)(e - p) : strlen(p);
        while (l && (p[l - 1] == '\r' || p[l - 1] == ' ')) l--;
        if (l > kl && !strncmp(p, key, kl) && p[kl] == '=') { snprintf(out, n, "%.*s", (int)(l - kl - 1), p + kl + 1); r = out; }
        p = e ? e + 1 : p + strlen(p);
    }
    SDL_free(d);
    return r;
}

static void cfg_set(const char *path, const char *key, const char *val, const char *header)
{
    if (!path[0]) return;
    size_t len = 0, kl = strlen(key);
    char *d = SDL_LoadFile(path, &len);
    FILE *f = fopen(path, "wb");
    if (!f) { SDL_free(d); printf("splash: cannot write %s\n", path); return; }
    int done = 0;
    if (!d && header) fprintf(f, "%s\n", header);
    for (char *p = d; p && *p;) {
        char *e = strchr(p, '\n');
        size_t l = e ? (size_t)(e - p) : strlen(p);
        if (l > kl && !strncmp(p, key, kl) && p[kl] == '=') {
            if (!done) fprintf(f, "%s=%s\n", key, val);
            done = 1;
        } else fprintf(f, "%.*s\n", (int)(l && p[l - 1] == '\r' ? l - 1 : l), p);
        p = e ? e + 1 : p + strlen(p);
    }
    if (!done) fprintf(f, "%s=%s\n", key, val);
    fclose(f);
    SDL_free(d);
}

static int cfg_int(const char *path, const char *key, int def)
{
    char v[64];
    return cfg_get(path, key, v, sizeof v) ? atoi(v) : def;
}

#define USER_HEADER "# Interstate '76 port: the launcher's choices (launcher_*) - the port's own file, the original has none."
#define GAME_HEADER "# Interstate '76 port: the game window (the port's own file - the original has none). Delete it for the defaults."

/* the game's I76PORT.CFG (tools/i76win.h): the settings the panel shows */
static void read_game_cfg(void)
{
    char v[64];
    S.integer_scale = cfg_int(S.game_cfg, "integer_scale", 0) != 0;
    S.game_fullscreen = cfg_int(S.game_cfg, "fullscreen", 0) != 0;
    S.videos = cfg_get(S.game_cfg, "videos", v, sizeof v) && vidfx_look_named(v) >= 0 ? vidfx_look_named(v) : 0;
    S.video_fit = cfg_get(S.game_cfg, "video_fit", v, sizeof v) && vidfx_fit_named(v) >= 0 ? vidfx_fit_named(v) : 0;
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* the game folder, the game program */

static int holds_game(const char *dir)
{
    char p[1100];
    return dir && dir[0] && !ci_path(dir, "I76.ZFS", p, sizeof p) && exists(p, SDL_PATHTYPE_FILE);
}

/* the music folder's state for the panel (music.h's rules: "music", TrackNN.wav / .flac / .ogg / .mp3) */
typedef struct { int n, lo, hi; } trk;
static SDL_EnumerationResult SDLCALL music_cb(void *ud, const char *dir, const char *name)
{
    (void)dir;
    trk *t = ud;
    const char *dot = strrchr(name, '.');
    if (SDL_strncasecmp(name, "track", 5) || !dot) return SDL_ENUM_CONTINUE;
    if (SDL_strcasecmp(dot, ".wav") && SDL_strcasecmp(dot, ".flac") && SDL_strcasecmp(dot, ".ogg") && SDL_strcasecmp(dot, ".mp3")) return SDL_ENUM_CONTINUE;
    int k = 0, digits = 0;
    for (const char *c = name + 5; c < dot && *c >= '0' && *c <= '9'; c++, digits++) k = k * 10 + (*c - '0');
    if (!digits || name + 5 + digits != dot || k < 1 || k > 50) return SDL_ENUM_CONTINUE;
    t->n++;
    if (!t->lo || k < t->lo) t->lo = k;
    if (k > t->hi) t->hi = k;
    return SDL_ENUM_CONTINUE;
}

static void music_status(void)
{
    char p[1100];
    trk t = { 0, 0, 0 };
    if (!S.game[0] || ci_path(S.game, "music", p, sizeof p) || !exists(p, SDL_PATHTYPE_DIRECTORY)) {
        snprintf(S.music_state, sizeof S.music_state, "NO MUSIC FOLDER - THE GAME PLAYS WITHOUT MUSIC (FOLDER_SETUP.MD)");
        return;
    }
    SDL_EnumerateDirectory(p, music_cb, &t);
    if (!t.n) snprintf(S.music_state, sizeof S.music_state, "A MUSIC FOLDER WITH NO TRACKNN FILES IN IT");
    else snprintf(S.music_state, sizeof S.music_state, "%d TRACK%s (%d - %d) IN THE MUSIC FOLDER", t.n, t.n > 1 ? "S" : "", t.lo, t.hi);
}

static int self_is(const char *argv0, const char *name)
{
    const char *b = argv0 ? argv0 : "";
    for (const char *c = b; *c; c++) if (*c == '/' || *c == '\\') b = c + 1;
    size_t n = strlen(name);
    return !SDL_strncasecmp(b, name, n) && (!b[n] || !SDL_strcasecmp(b + n, ".exe"));
}

/* the game: beside the launcher - i76game.exe first (the Windows zip, where I76.exe is this launcher), then i76; in a
 * macOS app SDL's base path is Contents/Resources/, the programs are in Contents/MacOS/ */
static void find_program(const char *argv0)
{
    const char *base = SDL_GetBasePath();
    const char *names[] = { "i76game" EXE, "i76" EXE }, *dirs[] = { "", "../MacOS/" };
    S.prog[0] = 0;
    for (int d = 0; d < 2 && base && !S.prog[0]; d++)
        for (int i = 0; i < 2 && !S.prog[0]; i++) {
            if (i == 1 && !d && self_is(argv0, "i76")) continue;   /* (a launcher called i76 itself) */
            char p[1100];
            snprintf(p, sizeof p, "%s%s%s", base, dirs[d], names[i]);
            if (exists(p, SDL_PATHTYPE_FILE)) snprintf(S.prog, sizeof S.prog, "%s", p);
        }
    printf("splash: game program %s\n", S.prog[0] ? S.prog : "(not found beside the launcher)");
}

static void load_art(void);

/* a game folder chosen: its art, settings, state */
static void use_game(const char *dir)
{
    /* absolute: the game is started in its folder (0x402f20) with the folder as its argument */
    int rel = dir[0] != '/' && dir[0] != '\\' && !(dir[0] && dir[1] == ':');
    char *cwd = rel ? SDL_GetCurrentDirectory() : NULL;   /* ends with a separator */
    snprintf(S.game, sizeof S.game, "%s%s", cwd ? cwd : "", dir);
    SDL_free(cwd);
    char folder[1100];
    S.game_cfg[0] = 0;
    if (bm_folder(S.game, folder, sizeof folder) >= 0) bm_path(folder, "I76PORT.CFG", S.game_cfg, sizeof S.game_cfg);
    read_game_cfg();
    music_status();
    S.installed = holds_game(S.game) && S.prog[0];   /* 0x4019e0 && 0x401a80, the port's terms */
    load_art();
    printf("splash: game folder %s (%s), settings %s\n", S.game, S.have_art ? "launcher art found" : "no SP256 art",
           S.game_cfg[0] ? S.game_cfg : "not kept");
}

static int find_game(const char *arg)
{
    char cand[10][1100], v[1100];
    int n = 0;
    if (arg) snprintf(cand[n++], sizeof cand[0], "%s", arg);
    if (getenv("I76_DIR")) snprintf(cand[n++], sizeof cand[0], "%s", getenv("I76_DIR"));
    if (cfg_get(S.user_cfg, "launcher_game_folder", v, sizeof v)) snprintf(cand[n++], sizeof cand[0], "%s", v);
    snprintf(cand[n++], sizeof cand[0], "I76-game");
    const char *base = SDL_GetBasePath();
    if (base) {
        snprintf(cand[n++], sizeof cand[0], "%sI76-game", base);
        snprintf(cand[n++], sizeof cand[0], "%s../../../I76-game", base);
    }
    const char *home = SDL_GetUserFolder(SDL_FOLDER_HOME), *docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    if (home) snprintf(cand[n++], sizeof cand[0], "%sI76-game", home);
    if (docs) snprintf(cand[n++], sizeof cand[0], "%sI76-game", docs);
    for (int i = 0; i < n; i++)
        if (holds_game(cand[i])) { use_game(cand[i]); return 0; }
    return -1;
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* the art: 0x4024b0 (backgrounds, IDB_BITMAP), 0x4020c0 (every button's two bitmaps) */

static void free_image(image *im) { free(im->px); memset(im, 0, sizeof *im); }

static void load_art(void)
{
    char p[300];
    for (int i = 0; i < NBTN; i++) {
        free_image(&S.up[i]);
        free_image(&S.dn[i]);
        snprintf(p, sizeof p, "SP256/%s.bmp", BTN[i].up);
        bmp_load(p, &S.up[i]);
        snprintf(p, sizeof p, "SP256/%s.bmp", BTN[i].dn);
        bmp_load(p, &S.dn[i]);
    }
    for (int i = 0; i < NBG; i++) free_image(&S.bg[i]);
    S.have_art = !bmp_load("SP256/screen.bmp", &S.bg[BG_SCREEN]);
    bmp_load("SP256/about.bmp", &S.bg[BG_ABOUT]);
    bmp_load("SP256/abti76.bmp", &S.bg[BG_ABTI]);   /* not on the CD (0x403021 cannot show it: no button) */
    /* IDB_BITMAP ("Can't load Movie.bmp"), the background while a preview plays: SPLASH.EXE's own resource */
    size_t len = 0, n = 0;
    uint8_t *exe = game_file("SPLASH.EXE", &len);
    const uint8_t *r = exe ? pe_res(exe, len, 2, "IDB_BITMAP", 0, &n) : NULL;
    if (r) dib(r, n, &S.bg[BG_MOVIE], 0);
    /* the window's icon: SPLASH.EXE's icon group (id 111 - 0x403950 asks for "IDI_ICON1", which it does not have),
     * the largest of its pictures; else the CD's ICON.ICO */
    image icon = { 0, 0, NULL };
    const uint8_t *grp = exe ? pe_res(exe, len, 14, NULL, 111, &n) : NULL;
    if (grp && n >= 6) {
        unsigned cnt = rd16(grp + 4), best = 0, bestw = 0;
        for (unsigned i = 0; i < cnt && 6 + 14 * (i + 1) <= n; i++) {
            unsigned w = grp[6 + 14 * i] ? grp[6 + 14 * i] : 256;
            if (w > bestw) { bestw = w; best = rd16(grp + 6 + 14 * i + 12); }
        }
        size_t in = 0;
        const uint8_t *ic = pe_res(exe, len, 3, NULL, best, &in);
        if (ic) dib(ic, in, &icon, 1);
    }
    SDL_free(exe);
    if (!icon.px) {
        uint8_t *ico = game_file("ICON.ICO", &len);
        if (ico && len > 22 && rd16(ico + 4) > 0) {
            uint32_t sz = rd32(ico + 6 + 8), off = rd32(ico + 6 + 12);
            if (off + (size_t)sz <= len) dib(ico + off, sz, &icon, 1);
        }
        SDL_free(ico);
    }
    if (icon.px && S.win) {
        SDL_Surface *s = SDL_CreateSurfaceFrom(icon.w, icon.h, SDL_PIXELFORMAT_ARGB8888, icon.px, icon.w * 4);
        if (s) { SDL_SetWindowIcon(S.win, s); SDL_DestroySurface(s); }
    }
    free_image(&icon);
    SDL_free(S.font);
    S.font = game_file("BASE6X7.FNT", &S.font_len);
    if (S.font && (S.font_len < 16 || S.font[0] != '1' || S.font[1] != '.')) { SDL_free(S.font); S.font = NULL; }
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* sound: MUSIC.WAV looped (0x402817 PlaySound(SND_FILENAME | SND_LOOP | SND_ASYNC)), PlaySound(NULL) to stop */

static void music_start(void)
{
    if (!S.dev) return;
    if (!S.music_wav) {
        char p[1100];
        SDL_AudioSpec spec;
        if (ci_path(S.game, "MUSIC.WAV", p, sizeof p) || !SDL_LoadWAV(p, &spec, &S.music_wav, &S.music_len)) return;
        S.music = SDL_CreateAudioStream(&spec, NULL);
        if (S.music && !SDL_BindAudioStream(S.dev, S.music)) { SDL_DestroyAudioStream(S.music); S.music = NULL; }
    }
    if (!S.music) return;
    SDL_ClearAudioStream(S.music);
    S.music_on = 1;
}

static void music_stop(void)
{
    S.music_on = 0;
    if (S.music) SDL_ClearAudioStream(S.music);
}

static void music_feed(void)
{
    if (S.music_on && S.music && SDL_GetAudioStreamQueued(S.music) < (int)S.music_len / 2)
        SDL_PutAudioStreamData(S.music, S.music_wav, (int)S.music_len);
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* the original's screens */

static void create(int b) { S.alive[b] = 1; }                      /* 0x403da0 */
static void destroy(int b) { S.alive[b] = 0; if (S.pressed == b) S.pressed = -1; }   /* 0x403e20 */
static void set_create(int s) { for (int i = 0; i < SETN[s]; i++) create(SETS[s][i]); }    /* 0x402300 */
static void set_destroy(int s) { if (s >= 0 && s < 4) for (int i = 0; i < SETN[s]; i++) destroy(SETS[s][i]); }   /* 0x402360 */
static int play_or_install(void) { return S.installed ? B_PLAY : B_INST; }

static void start_main(void)   /* the end of 0x4024b0 */
{
    S.bgi = BG_SCREEN;
    S.screen = 0;
    create(play_or_install());
    create(B_EXIT);
    set_create(0);
    music_start();
}

static void back_main(void)   /* 0x402910: BACK 0x7b (no set holds that button) */
{
    S.screen = 0;
    S.bgi = BG_SCREEN;
    set_destroy(1);
    set_create(0);
}

static void back_more(void)   /* 0x402990: the previews' BACK */
{
    S.screen = 1;
    S.bgi = BG_SCREEN;
    set_destroy(2);
    set_create(1);
    create(play_or_install());
    create(B_EXIT);
}

static void more(void)   /* 0x402a60 (after 0x403161 blocked commands for the 1 s timer 0x29a) */
{
    S.more_seen = 1;
    S.screen = 1;
    set_destroy(0);
    set_create(1);
}

static void play(void)   /* 0x402ad0: the background is left as it is */
{
    set_destroy(S.screen);
    destroy(B_PLAY);
    destroy(B_EXIT);
    S.screen = 3;
    set_create(3);
}

static void previews(void)   /* 0x402b60 */
{
    S.screen = 2;
    set_destroy(1);
    destroy(play_or_install());
    destroy(B_EXIT);
    set_create(2);
}

static void back_play(void)   /* 0x402c80: the play screen's BACK */
{
    set_destroy(3);
    S.screen = S.more_seen ? 1 : 0;
    S.bgi = BG_SCREEN;
    create(B_EXIT);
    create(B_PLAY);
    set_create(S.screen);
}

static void movie_screen(void)   /* 0x4028e0 */
{
    S.screen = 7;
    S.bgi = BG_MOVIE;
    set_destroy(2);
}

static void movie_done(void)   /* 0x402bf0 (from the timer 0x309 once the movie stopped) */
{
    avi_close(S.avi);
    S.avi = NULL;
    if (S.movie_audio) SDL_ClearAudioStream(S.movie_audio);
    S.screen = 2;
    S.bgi = BG_SCREEN;
    set_create(2);
    music_start();
}

/* 0x402d70: the AVI folder's file centred on the window (0x402e04), played (WM_USER+1, 0x4037b5) */
static void movie(const char *name)
{
    char rel[64], p[1100], err[300];
    music_stop();
    movie_screen();
    snprintf(rel, sizeof rel, "AVI/%s", name);
    S.avi = ci_path(S.game, rel, p, sizeof p) ? NULL : avi_open(p, err, sizeof err);
    if (!S.avi) {
        /* the original: "Couldn't open the video driver!" (0x402dd3) and it closes; the port goes back instead */
        if (ci_path(S.game, rel, p, sizeof p)) snprintf(err, sizeof err, "%s is not in the game folder's AVI folder", name);
        char m[500];
        snprintf(m, sizeof m, "Can't play the movie!\n\n%s", err);
        note(SDL_MESSAGEBOX_WARNING, "Wow!", m);
        movie_done();
        return;
    }
    free(S.avi_pic);
    S.avi_pic = malloc(sizeof *S.avi_pic * (size_t)avi_width(S.avi) * (size_t)avi_height(S.avi));
    size_t alen = 0;
    int bits = 0, ch = 0, rate = 0;
    const uint8_t *pcm = avi_audio(S.avi, &alen, &bits, &ch, &rate);
    if (pcm && S.dev) {
        SDL_AudioSpec spec = { bits == 8 ? SDL_AUDIO_U8 : SDL_AUDIO_S16LE, ch, rate };
        if (S.movie_audio) SDL_SetAudioStreamFormat(S.movie_audio, &spec, NULL);
        else if ((S.movie_audio = SDL_CreateAudioStream(&spec, NULL)) && !SDL_BindAudioStream(S.dev, S.movie_audio)) {
            SDL_DestroyAudioStream(S.movie_audio);
            S.movie_audio = NULL;
        }
        if (S.movie_audio) SDL_PutAudioStreamData(S.movie_audio, pcm, (int)alen);
    }
    S.avi_start = SDL_GetTicksNS();
    S.avi_shown = -1;
    printf("splash: playing %s (%d x %d, %d frames)\n", name, avi_width(S.avi), avi_height(S.avi), avi_frames(S.avi));
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* the game, started */

static void launch(int fullscreen)
{
    if (!S.prog[0]) {
        note(SDL_MESSAGEBOX_ERROR, "Fatal", "The game program (i76) was not found beside the launcher.");
        return;
    }
    const char *args[] = { S.prog, S.game, fullscreen ? "-fullscreen" : "-windowed", NULL };
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_INHERITED);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_INHERITED);
    /* 0x402f20: CreateProcess in the game's own folder */
    SDL_SetStringProperty(p, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, S.game);
    printf("splash: start %s \"%s\" %s\n", S.prog, S.game, args[2]);
    fflush(stdout);
    S.child = SDL_CreateProcessWithProperties(p);
    SDL_DestroyProperties(p);
    if (!S.child) {
        char m[600];
        snprintf(m, sizeof m, "CreateProcess == 0; ErrorCode:%s", SDL_GetError());   /* 0x402fa3's message */
        note(SDL_MESSAGEBOX_ERROR, "Fatal", m);
        return;
    }
    S.launching = 1;
    S.child_start = SDL_GetTicks();
    music_stop();
    SDL_HideWindow(S.win);
}

static void poll_child(void)
{
    int code = 0;
    if (!S.child || !SDL_WaitProcess(S.child, false, &code)) return;
    SDL_DestroyProcess(S.child);
    S.child = NULL;
    printf("splash: the game ended (exit code %d after %.1f s)\n", code, (SDL_GetTicks() - S.child_start) / 1000.0);
    fflush(stdout);
    if (code == 0) { S.quit = 1; return; }
    S.launching = 0;
    SDL_ShowWindow(S.win);
    SDL_RaiseWindow(S.win);
    char m[300];
    snprintf(m, sizeof m, "The game ended with exit code %d. Its messages are in the console (or start it from a terminal "
             "to see them).", code);
    note(SDL_MESSAGEBOX_ERROR, "Interstate '76 port", m);
    music_start();
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* the command switch 0x403000 */

static void open_file(const char *path)
{
    char url[1300];
    snprintf(url, sizeof url, "file://%s%s", path[0] == '/' ? "" : "/", path);
    for (char *c = url; *c; c++) if (*c == '\\') *c = '/';
    if (!SDL_OpenURL(url)) note(SDL_MESSAGEBOX_WARNING, "Information", SDL_GetError());
    else printf("splash: opened %s\n", url);
}

static void command(int id)
{
    char p[1100], m[1600];
    printf("splash: command 0x%x\n", id);
    fflush(stdout);
    switch (id) {
    case 0x65: play(); break;                                       /* PLAY */
    case 0x67: S.more_block = SDL_GetTicks() + 1000; more(); break; /* MORE */
    case 0x68: music_stop(); S.launching = 1; S.quit = 1; break;    /* EXIT */
    case 0x69:                                                      /* ELECTRONIC REGISTRATION: %s\register.exe */
        note(SDL_MESSAGEBOX_INFORMATION, "Information", "Electronic Registration (REGISTER.EXE) sent your registration to "
             "Activision by modem in 1997. The service is long gone, so the port does not run it.");
        break;
    case 0x6a: S.bgi = BG_ABTI; break;                              /* (no button) */
    case 0x6b: S.bgi = BG_ABOUT; break;                             /* ABOUT ACTIVISION */
    case 0x6c:                                                      /* I'76 HELP: "help.exe readme.hlp" */
        if (!ci_path(S.game, "README.TXT", p, sizeof p)) open_file(p);
        else note(SDL_MESSAGEBOX_INFORMATION, "Information", "The game's help (README.HLP) is a WinHelp file, which current "
                  "systems cannot open, and the CD's README.TXT is not in the game folder.");
        break;
    case 0x6d:                                                      /* UNINSTALL */
        if (S.installed) {
            char f[1100] = "";
            bm_folder(S.game, f, sizeof f);
            snprintf(m, sizeof m, "The port installs nothing, so there is nothing to uninstall: delete the port's folder "
                     "(or app) to remove it. Your game folder is yours and is left alone; the port's settings and saves are in "
                     "%s.", f[0] ? f : "the game folder");
            note(SDL_MESSAGEBOX_WARNING, "WARNING", m);
        } else note(SDL_MESSAGEBOX_INFORMATION, "Information", "Interstate '76 is not installed.");
        break;
    case 0x70:                                                      /* INSTALL: %s\setup.exe */
        snprintf(m, sizeof m, "The port needs no installing: it plays from your copy of the game (the folder holding "
                 "I76.ZFS - FOLDER_SETUP.md). What is missing: %s",
                 !S.prog[0] ? "the game program (i76) beside this launcher." : "I76.ZFS in the game folder.");
        note(SDL_MESSAGEBOX_INFORMATION, "Information", m);
        break;
    case 0x83:                                                      /* PREVIEWS */
        if (ci_path(S.game, "AVI", p, sizeof p)) {                  /* 0x402840: i76.exe on the CD's drive */
            note(SDL_MESSAGEBOX_INFORMATION, "Information", "Please insert Interstate '76 Disc 1");
            break;
        }
        previews();
        break;
    case 0x85: case 0x87: case 0x88:                                /* the demos: Demo\Time\setup.exe, ... */
        snprintf(m, sizeof m, "%s is a demo of another Activision game for Windows 95 (in the CD's DEMO folder); the "
                 "port does not run it.", id == 0x85 ? "Time Commando" : id == 0x87 ? "MechWarrior 2: Mercenaries" : "HyperBlade");
        note(SDL_MESSAGEBOX_INFORMATION, "Information", m);
        break;
    case 0x86: movie("dark.avi"); break;                            /* DARK REIGN AVI */
    case 0x89: movie("cuba.avi"); break;                            /* A 10 CUBA AVI */
    case 0x8a: movie("gear.avi"); break;                            /* HEAVY GEAR AVI */
    case 0x96:                                                      /* ACTIVISION WEBPAGE */
        if (!SDL_OpenURL("http://www.activision.com")) printf("splash: no web browser: %s\n", SDL_GetError());
        break;
    case 0x98: launch(1); break;                                    /* FULL SCREEN */
    case 0x99: launch(0); break;                                    /* WINDOW (the original: " /GDI") */
    case 0x9a: back_play(); break;                                  /* BACK (play) */
    case 0x7b: back_main(); break;
    case 0x7c: back_more(); break;                                  /* BACK (previews) */
    default: break;
    }
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* the port's settings panel */

enum { R_FOLDER, R_MUSIC, R_GAMEWIN, R_SCALE, R_LOOK, R_FIT, R_LAUNCHER, R_DONE, NROW };
#define PX 64
#define PY 96
#define PW 512
#define PH 300

static void SDLCALL folder_chosen(void *ud, const char *const *list, int filter)
{
    (void)ud;
    (void)filter;
    if (!list) snprintf(S.pending_folder, sizeof S.pending_folder, "\x02%s", SDL_GetError());   /* no dialog */
    else if (!list[0]) S.pending_folder[0] = 0;
    else snprintf(S.pending_folder, sizeof S.pending_folder, "%s", list[0]);
    SDL_SetAtomicInt(&S.have_pending, 1);
}

static void choose_folder(void)
{
    if (S.choosing) return;
    S.choosing = 1;
    printf("splash: folder dialog\n");
    if (!S.test) SDL_ShowOpenFolderDialog(folder_chosen, NULL, S.win, S.game[0] ? S.game : NULL, false);
}

static void folder_answer(const char *path)
{
    S.choosing = 0;
    if (path[0] == 2) {   /* the system has no folder dialog */
        char m[1400];
        snprintf(m, sizeof m, "No folder dialog could be opened (%s). Start the launcher with the game folder as its "
                 "argument, or set I76_DIR to it (FOLDER_SETUP.md).", path + 1);
        note(SDL_MESSAGEBOX_ERROR, "Interstate '76 port", m);
        if (S.need_folder) S.quit = 1;
        return;
    }
    if (!path[0]) {   /* cancelled */
        if (S.need_folder) S.quit = 1;
        return;
    }
    if (!holds_game(path)) {
        char m[1300];
        snprintf(m, sizeof m, "%s does not hold I76.ZFS. Choose the folder with your copy of the game (FOLDER_SETUP.md).", path);
        note(SDL_MESSAGEBOX_WARNING, "Interstate '76 port", m);
        if (S.need_folder) choose_folder();
        return;
    }
    cfg_set(S.user_cfg, "launcher_game_folder", path, USER_HEADER);
    int first = S.need_folder;
    S.need_folder = 0;
    if (S.music) { SDL_DestroyAudioStream(S.music); S.music = NULL; }
    SDL_free(S.music_wav);
    S.music_wav = NULL;
    use_game(path);
    if (first) start_main();
    else if (S.music_on || S.screen != 7) music_start();
}

static void setting_click(int row)
{
    char v[32];
    switch (row) {
    case R_FOLDER: choose_folder(); break;
    case R_SCALE:
        S.integer_scale = !S.integer_scale;
        cfg_set(S.game_cfg, "integer_scale", S.integer_scale ? "1" : "0", GAME_HEADER);
        break;
    case R_LOOK:
        S.videos = (S.videos + 1) % VIDFX_COUNT;
        cfg_set(S.game_cfg, "videos", VIDFX_NAME[S.videos], GAME_HEADER);
        break;
    case R_FIT:
        S.video_fit = (S.video_fit + 1) % VIDFX_FIT_COUNT;
        cfg_set(S.game_cfg, "video_fit", VIDFX_FIT_NAME[S.video_fit], GAME_HEADER);
        break;
    case R_LAUNCHER:
        S.fullscreen = !S.fullscreen;
        SDL_SetWindowFullscreen(S.win, S.fullscreen);
        snprintf(v, sizeof v, "%d", S.fullscreen);
        cfg_set(S.user_cfg, "launcher_fullscreen", v, USER_HEADER);
        break;
    case R_DONE: S.settings = 0; break;
    default: break;
    }
}

static int row_y(int r) { return r == R_DONE ? PY + PH - 30 : PY + 44 + r * 28; }
static int row_hit(float x, float y)
{
    for (int r = 0; r < NROW; r++) {
        int y0 = row_y(r);
        if (r == R_DONE) { if (x >= PX + PW / 2 - 40 && x < PX + PW / 2 + 40 && y >= y0 - 4 && y < y0 + 14) return r; }
        else if (x >= PX + 8 && x < PX + PW - 8 && y >= y0 - 4 && y < y0 + 22) return r;
    }
    return -1;
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* drawing */

static void blit(const image *im, int sx, int sy, int dx, int dy, int w, int h)
{
    if (!im->px) return;
    for (int y = 0; y < h; y++) {
        int yy = sy + y, ty = dy + y;
        if (yy < 0 || yy >= im->h || ty < 0 || ty >= H) continue;
        for (int x = 0; x < w; x++) {
            int xx = sx + x, tx = dx + x;
            if (xx < 0 || xx >= im->w || tx < 0 || tx >= W) continue;
            uint32_t c = im->px[(size_t)yy * (size_t)im->w + (size_t)xx];
            if (c >> 24) S.canvas[ty * W + tx] = c;
        }
    }
}

static void fill(int x, int y, int w, int h, uint32_t c, int alpha)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) {
            if (i < 0 || j < 0 || i >= W || j >= H) continue;
            uint32_t *d = &S.canvas[j * W + i];
            if (alpha >= 255) { *d = c; continue; }
            uint32_t r = (((*d >> 16) & 255) * (unsigned)(255 - alpha) + ((c >> 16) & 255) * (unsigned)alpha) / 255;
            uint32_t g = (((*d >> 8) & 255) * (unsigned)(255 - alpha) + ((c >> 8) & 255) * (unsigned)alpha) / 255;
            uint32_t b = ((*d & 255) * (unsigned)(255 - alpha) + (c & 255) * (unsigned)alpha) / 255;
            *d = 0xff000000u | r << 16 | g << 8 | b;
        }
}

static const char *upper(const char *s)
{
    static char b[4][1200];
    static int k;
    char *o = b[k++ & 3];
    size_t i = 0;
    for (; s[i] && i < sizeof b[0] - 1; i++) o[i] = (char)SDL_toupper((unsigned char)s[i]);
    o[i] = 0;
    return o;
}

/* BASE6X7.FNT (fnt.h's format) in one colour; returns the width */
static int text(int x, int y, const char *s, uint32_t c, int measure)
{
    int x0 = x;
    if (!S.font) return (int)strlen(s) * 6;
    s = upper(s);   /* BASE6X7.FNT has capitals only */
    uint32_t n = rd32(S.font + 4), h = rd32(S.font + 8), clear = rd32(S.font + 12);
    for (; *s; s++) {
        unsigned ch = (unsigned char)*s;
        if (ch >= n) ch = '?';
        if (16 + 4 * (size_t)ch + 4 > S.font_len) break;
        uint32_t o = rd32(S.font + 16 + 4 * (size_t)ch);
        if ((size_t)o + 4 > S.font_len) break;
        uint32_t gw = rd32(S.font + o);
        if ((size_t)o + 4 + (size_t)gw * h > S.font_len) break;
        if (!measure)
            for (uint32_t gy = 0; gy < h; gy++)
                for (uint32_t gx = 0; gx < gw; gx++)
                    if (S.font[o + 4 + gy * gw + gx] != clear) fill(x + (int)gx, y + (int)gy, 1, 1, c, 255);
        x += (int)gw;
    }
    return x - x0;
}

/* text with its start cut ("...") to fit maxw */
static void text_fit(int x, int y, const char *s, uint32_t c, int maxw)
{
    char b[1400];
    snprintf(b, sizeof b, "%.1300s", s);
    const char *t = b;
    while (text(0, 0, t, 0, 1) > maxw && strlen(t) > 4) {
        t++;
        char tmp[1400];
        snprintf(tmp, sizeof tmp, "...%.1300s", t + 3);
        snprintf(b, sizeof b, "%s", tmp);
        t = b;
    }
    text(x, y, t, c, 0);
}

#define C_DIM   0xff8c8c8cu
#define C_LIT   0xffffffffu
#define C_LABEL 0xffd8a040u
#define C_TEXT  0xffd0d0d0u

static int link_x(void) { return W / 2 - text(0, 0, "PORT SETTINGS", 0, 1) / 2; }
static int link_hit(float x, float y)
{
    int w = text(0, 0, "PORT SETTINGS", 0, 1);
    return S.font && S.have_art && S.screen != 7 && !S.settings && x >= link_x() - 4 && x < link_x() + w + 4 && y >= 466 && y < 479;
}

static void draw_settings(void)
{
    fill(PX, PY, PW, PH, 0xff000000u, 215);
    fill(PX, PY, PW, 1, C_DIM, 255);
    fill(PX, PY + PH - 1, PW, 1, C_DIM, 255);
    fill(PX, PY, 1, PH, C_DIM, 255);
    fill(PX + PW - 1, PY, 1, PH, C_DIM, 255);
    text(PX + 12, PY + 10, "INTERSTATE '76 PORT " I76_VERSION " - SETTINGS", C_LIT, 0);
    text(PX + 12, PY + 22, "THE PORT'S OWN: NOT PART OF THE ORIGINAL LAUNCHER", C_DIM, 0);
    char v[1300];
    for (int r = 0; r < R_DONE; r++) {
        int y = row_y(r), hot = S.set_pressed == r && row_hit(S.mx, S.my) == r;
        const char *label = "", *val = "";
        int click = 1;
        switch (r) {
        case R_FOLDER: label = "GAME FOLDER (CLICK TO CHANGE)"; val = upper(S.game); break;
        case R_MUSIC: label = "MUSIC"; val = S.music_state; click = 0; break;
        case R_GAMEWIN:
            label = "GAME WINDOW";
            snprintf(v, sizeof v, "CHOSEN WITH PLAY: FULL SCREEN OR WINDOW (LAST: %s)", S.game_fullscreen ? "FULL SCREEN" : "WINDOW");
            val = v;
            click = 0;
            break;
        case R_SCALE: label = "WHOLE-MULTIPLE SCALING (CLICK)"; val = S.integer_scale ? "ON - SHARP PIXELS, BLACK BORDERS" : "OFF - THE PICTURE FILLS THE WINDOW (4:3)"; break;
        case R_LOOK: label = "CUTSCENE LOOK (CLICK)"; val = upper(VIDFX_LABEL[S.videos]); break;
        case R_FIT: label = "CUTSCENE SHAPE (CLICK)"; val = upper(VIDFX_FIT_LABEL[S.video_fit]); break;
        case R_LAUNCHER: label = "THIS LAUNCHER (CLICK, OR ALT+ENTER)"; val = S.fullscreen ? "FULL SCREEN" : "WINDOW"; break;
        default: break;
        }
        if (click && row_hit(S.mx, S.my) == r) fill(PX + 8, y - 4, PW - 16, 26, 0xff303030u, 255);
        text(PX + 14, y, label, hot ? C_LIT : C_LABEL, 0);
        text_fit(PX + 22, y + 10, val, hot ? C_LIT : C_TEXT, PW - 40);
    }
    int y = row_y(R_DONE), dw = text(0, 0, "DONE", 0, 1);
    int hover = row_hit(S.mx, S.my) == R_DONE;
    if (hover) fill(PX + PW / 2 - 40, y - 4, 80, 16, 0xff303030u, 255);
    text(PX + PW / 2 - dw / 2, y, "DONE", hover ? C_LIT : C_LABEL, 0);
    snprintf(v, sizeof v, "GAME PROGRAM: %s", S.prog[0] ? upper(S.prog) : "NOT FOUND");
    text_fit(PX + 14, y - 16, v, C_DIM, PW - 28);
}

static void draw(void)
{
    for (int i = 0; i < W * H; i++) S.canvas[i] = 0xff000000u;   /* the class brush: black (0x403950) */
    if (S.need_folder) return;
    const image *bg = &S.bg[S.bgi];
    blit(bg, 0, 0, 0, 0, W, H);                                      /* 0x402420 -> 0x4023a0: BitBlt 640 x 480 */
    if (S.screen == 7 && S.avi && S.avi_pic && S.avi_shown >= 0) {
        int aw = avi_width(S.avi), ah = avi_height(S.avi), ox = (W - aw) / 2, oy = (H - ah) / 2;
        image f = { aw, ah, S.avi_pic };
        blit(&f, 0, 0, ox, oy, aw, ah);
    }
    for (int b = 0; b < NBTN; b++) {
        if (!S.alive[b]) continue;
        int down = S.pressed == b && S.inside;                       /* ODS_SELECTED */
        blit(down ? &S.dn[b] : &S.up[b], 0, 2, BTN[b].x, BTN[b].y + 2, BTN[b].w, BTN[b].h - 2);   /* 0x403e80 */
    }
    if (S.font && S.have_art && S.screen != 7 && !S.settings) {
        int hot = link_hit(S.mx, S.my);
        text(link_x(), 469, "PORT SETTINGS", S.pressed == PORT_LINK && S.inside ? C_LIT : hot ? 0xffc0c0c0u : 0xff6a6a6au, 0);
    }
    if (S.settings) draw_settings();
}

static void present(void)
{
    SDL_UpdateTexture(S.tex, NULL, S.canvas, W * 4);
    SDL_SetRenderDrawColor(S.ren, 0, 0, 0, 255);
    SDL_RenderClear(S.ren);
    SDL_RenderTexture(S.ren, S.tex, NULL, NULL);
    if (S.need_folder) {
        SDL_SetRenderDrawColor(S.ren, 200, 200, 200, 255);
        SDL_RenderDebugText(S.ren, 120, 230, "Choose your Interstate '76 game folder");
        SDL_RenderDebugText(S.ren, 120, 244, "(the folder holding I76.ZFS - FOLDER_SETUP.md)");
    } else if (!S.have_art) {
        SDL_SetRenderDrawColor(S.ren, 200, 200, 200, 255);
        SDL_RenderDebugText(S.ren, 60, 200, "The launcher's pictures (the CD's SP256 folder) are not");
        SDL_RenderDebugText(S.ren, 60, 212, "in the game folder. P: play  F: choose folder  Esc: quit");
    }
}

static void present_mode(void)
{
    int ow = 0, oh = 0;
    SDL_GetRenderOutputSize(S.ren, &ow, &oh);
    SDL_SetRenderLogicalPresentation(S.ren, W, H, ow >= W && oh >= H ? SDL_LOGICAL_PRESENTATION_INTEGER_SCALE
                                                                     : SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* input */

static int hit_button(float x, float y)
{
    for (int b = NBTN - 1; b >= 0; b--)
        if (S.alive[b] && x >= BTN[b].x && x < BTN[b].x + BTN[b].w && y >= BTN[b].y + 2 && y < BTN[b].y + BTN[b].h) return b;
    return -1;
}

static void stop_movie(void)   /* 0x4036af / 0x4035bd: VIDDLL stop and close; the 0x309 timer then sees it stopped */
{
    if (S.screen == 7 && S.avi) movie_done();
}

static void mouse_down(float x, float y)
{
    S.mx = x;
    S.my = y;
    if (S.screen == 7) { stop_movie(); return; }
    if (S.need_folder || !S.have_art) return;
    if (S.settings) {
        int r = row_hit(x, y);
        S.set_pressed = r;
        if (r < 0 && (x < PX || y < PY || x >= PX + PW || y >= PY + PH)) S.settings = 0;   /* a click beside it */
        return;
    }
    if (link_hit(x, y)) { S.pressed = PORT_LINK; S.inside = 1; return; }
    S.pressed = hit_button(x, y);
    S.inside = S.pressed >= 0;
}

static void mouse_move(float x, float y)
{
    S.mx = x;
    S.my = y;
    if (S.pressed == PORT_LINK) S.inside = link_hit(x, y);
    else if (S.pressed >= 0) S.inside = x >= BTN[S.pressed].x && x < BTN[S.pressed].x + BTN[S.pressed].w &&
                                        y >= BTN[S.pressed].y + 2 && y < BTN[S.pressed].y + BTN[S.pressed].h;
}

static void mouse_up(float x, float y)
{
    mouse_move(x, y);
    if (S.settings) {
        int r = row_hit(x, y);
        if (r >= 0 && r == S.set_pressed) setting_click(r);
        S.set_pressed = -1;
        return;
    }
    int b = S.pressed, in = S.inside;
    S.pressed = -1;
    S.inside = 0;
    if (b < 0 || !in) return;
    if (b == PORT_LINK) { S.settings = 1; read_game_cfg(); music_status(); S.set_pressed = -1; return; }
    /* WM_COMMAND (0x4035ee): ignored once something is started or for the second after MORE */
    if (S.launching || SDL_GetTicks() < S.more_block) { printf("splash: command 0x%x ignored\n", BTN[b].id); return; }
    command(BTN[b].id);
}

static void key_down(SDL_Keycode k, SDL_Keymod mod)
{
    int alt_enter = (k == SDLK_RETURN || k == SDLK_KP_ENTER) && (mod & SDL_KMOD_ALT);
#ifdef __APPLE__
    alt_enter |= k == SDLK_F && (mod & SDL_KMOD_GUI);
#endif
    if (alt_enter) { setting_click(R_LAUNCHER); return; }
    if (S.screen == 7 && k == SDLK_SPACE) { stop_movie(); return; }   /* WM_KEYDOWN VK_SPACE (0x4035bd) */
    if (S.settings && k == SDLK_ESCAPE) { S.settings = 0; return; }
    if (!S.have_art && !S.need_folder) {   /* the port's fallback screen */
        if (k == SDLK_P) launch(S.game_fullscreen);
        else if (k == SDLK_F) choose_folder();
        else if (k == SDLK_ESCAPE) S.quit = 1;
    }
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* -test */

static const char *test_script;
static Uint64 test_wait_until;
static int test_waitgame;

static void to_window(float x, float y, float *wx, float *wy)
{
    SDL_RenderCoordinatesToWindow(S.ren, x, y, wx, wy);
}

static void test_step(void)
{
    if (!test_script || SDL_GetTicks() < test_wait_until) return;
    if (test_waitgame) {
        if (S.child && SDL_GetTicks() < test_wait_until + (Uint64)test_waitgame * 1000) return;
        test_waitgame = 0;
    }
    while (*test_script == ' ' || *test_script == ';') test_script++;
    if (!*test_script) { test_script = NULL; return; }
    char cmd[1100];
    size_t n = strcspn(test_script, ";");
    snprintf(cmd, sizeof cmd, "%.*s", (int)n, test_script);
    test_script += n;
    printf("test: %s\n", cmd);
    fflush(stdout);
    float x = 0, y = 0;
    char *arg = strchr(cmd, ' ');
    if (arg) *arg++ = 0;
    else arg = cmd + strlen(cmd);
    if (sscanf(arg, "%f,%f", &x, &y) == 2) {}
    if (!strcmp(cmd, "click")) { mouse_down(x, y); mouse_up(x, y); }
    else if (!strcmp(cmd, "down")) mouse_down(x, y);
    else if (!strcmp(cmd, "up")) mouse_up(x, y);
    else if (!strcmp(cmd, "move")) mouse_move(x, y);
    else if (!strcmp(cmd, "key")) key_down(SDL_GetKeyFromName(arg), SDL_KMOD_NONE);
    else if (!strcmp(cmd, "wait")) test_wait_until = SDL_GetTicks() + (Uint64)atoi(arg);
    else if (!strcmp(cmd, "folder")) folder_answer(arg);
    else if (!strcmp(cmd, "waitgame")) { test_waitgame = atoi(arg); test_wait_until = SDL_GetTicks(); }
    else if (!strcmp(cmd, "killgame")) { if (S.child) SDL_KillProcess(S.child, true); }
    else if (!strcmp(cmd, "quit")) S.quit = 1;
    else if (!strcmp(cmd, "shot")) {
        draw();
        present();
        SDL_SetRenderLogicalPresentation(S.ren, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);   /* the whole output */
        SDL_Surface *s = SDL_RenderReadPixels(S.ren, NULL);
        present_mode();
        if (!s || !SDL_SaveBMP(s, arg)) printf("test: shot failed: %s\n", SDL_GetError());
        else printf("test: %s %d x %d\n", arg, s->w, s->h);
        SDL_DestroySurface(s);
    } else if (!strcmp(cmd, "canvas")) {   /* the 640 x 480 picture itself */
        draw();
        SDL_Surface *s = SDL_CreateSurfaceFrom(W, H, SDL_PIXELFORMAT_ARGB8888, S.canvas, W * 4);
        if (!s || !SDL_SaveBMP(s, arg)) printf("test: canvas failed: %s\n", SDL_GetError());
        SDL_DestroySurface(s);
    } else printf("test: unknown command %s\n", cmd);
    (void)to_window;
}

/* ---------------------------------------------------------------------------------------------------------------- */

int main(int argc, char **argv)
{
    const char *arg = NULL;
    int force_fs = -1;
    for (int i = 1; i < argc; i++) {
        if (!strncmp(argv[i], "-psn", 4)) continue;   /* macOS Finder's process serial number */
        if (!strcmp(argv[i], "-test") && i + 1 < argc) { test_script = argv[++i]; S.test = 1; }
        else if (!strcmp(argv[i], "-windowed")) force_fs = 0;
        else if (!strcmp(argv[i], "-fullscreen")) force_fs = 1;
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            fprintf(stderr, "usage: i76splash [gamefolder] [-windowed|-fullscreen] [-test \"commands\"]\n");
            return 2;
        } else if (argv[i][0] != '-') arg = argv[i];
    }
    printf("Interstate '76 port %s - launcher\n", I76_VERSION);
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    S.pressed = -1;
    S.set_pressed = -1;
    char folder[1100];
    if (bm_folder(NULL, folder, sizeof folder) >= 0) bm_path(folder, "I76PORT.CFG", S.user_cfg, sizeof S.user_cfg);
    S.fullscreen = force_fs >= 0 ? force_fs : cfg_int(S.user_cfg, "launcher_fullscreen", 1) != 0;
    find_program(argc > 0 ? argv[0] : NULL);

    /* the window: the whole screen black, the picture in its middle (0x403a50); or a window of whole multiples */
    SDL_DisplayID d = SDL_GetPrimaryDisplay();
    SDL_Rect ub = { 0, 0, 2 * W, 2 * H };
    if (!d || !SDL_GetDisplayUsableBounds(d, &ub) || ub.w < 1 || ub.h < 1) { ub.w = 2 * W; ub.h = 2 * H; }
    int k = 1;
    while (W * (k + 1) <= ub.w * 85 / 100 && H * (k + 1) <= ub.h * 85 / 100) k++;
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetStringProperty(p, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Start Interstate '76");   /* 0x40a1a8 */
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, W * k);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, H * k);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_X_NUMBER, (int)SDL_WINDOWPOS_CENTERED_DISPLAY(d));
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_Y_NUMBER, (int)SDL_WINDOWPOS_CENTERED_DISPLAY(d));
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, S.fullscreen != 0);
    S.win = SDL_CreateWindowWithProperties(p);
    SDL_DestroyProperties(p);
    S.ren = S.win ? SDL_CreateRenderer(S.win, NULL) : NULL;
    S.tex = S.ren ? SDL_CreateTexture(S.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H) : NULL;
    if (!S.tex) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_SetTextureScaleMode(S.tex, SDL_SCALEMODE_NEAREST);
    SDL_SetRenderVSync(S.ren, 1);
    present_mode();
    S.dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, NULL);
    if (!S.dev) printf("splash: no sound: %s\n", SDL_GetError());

    if (find_game(arg)) {
        S.need_folder = 1;
        printf("splash: no game folder found - asking for one\n");
        choose_folder();
    } else start_main();

    while (!S.quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_EVENT_QUIT: S.quit = 1; break;
            case SDL_EVENT_KEY_DOWN: if (!e.key.repeat) key_down(e.key.key, e.key.mod); break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
            case SDL_EVENT_MOUSE_MOTION: {
                SDL_ConvertEventToRenderCoordinates(S.ren, &e);
                float x = e.type == SDL_EVENT_MOUSE_MOTION ? e.motion.x : e.button.x, y = e.type == SDL_EVENT_MOUSE_MOTION ? e.motion.y : e.button.y;
                if (e.type == SDL_EVENT_MOUSE_MOTION) mouse_move(x, y);
                else if (e.button.button == SDL_BUTTON_LEFT) {
                    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) mouse_down(x, y);
                    else mouse_up(x, y);
                }
                break;
            }
            case SDL_EVENT_WINDOW_ENTER_FULLSCREEN: S.fullscreen = 1; break;
            case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN: S.fullscreen = 0; break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED: present_mode(); break;
            default: break;
            }
        }
        if (SDL_GetAtomicInt(&S.have_pending)) {
            SDL_SetAtomicInt(&S.have_pending, 0);
            char f[1100];
            snprintf(f, sizeof f, "%s", S.pending_folder);
            folder_answer(f);
        }
        if (S.child) {   /* the game runs: the launcher waits hidden */
            poll_child();
            test_step();
            SDL_Delay(50);
            continue;
        }
        music_feed();
        if (S.screen == 7 && S.avi) {   /* the 0x309 timer's poll: the movie's next frame, its end */
            int f = (int)((SDL_GetTicksNS() - S.avi_start) / 1e9 / avi_frame_seconds(S.avi));
            if (f >= avi_frames(S.avi)) movie_done();
            else if (f != S.avi_shown && !avi_decode(S.avi, f, S.avi_pic)) S.avi_shown = f;
        }
        test_step();
        if (S.quit) break;
        draw();
        present();
        SDL_RenderPresent(S.ren);
    }
    if (S.child) { printf("splash: leaving the game running\n"); SDL_DestroyProcess(S.child); }
    avi_close(S.avi);
    free(S.avi_pic);
    for (int i = 0; i < NBTN; i++) { free_image(&S.up[i]); free_image(&S.dn[i]); }
    for (int i = 0; i < NBG; i++) free_image(&S.bg[i]);
    SDL_free(S.font);
    SDL_free(S.music_wav);
    if (S.music) SDL_DestroyAudioStream(S.music);
    if (S.movie_audio) SDL_DestroyAudioStream(S.movie_audio);
    if (S.dev) SDL_CloseAudioDevice(S.dev);
    SDL_DestroyTexture(S.tex);
    SDL_DestroyRenderer(S.ren);
    SDL_DestroyWindow(S.win);
    SDL_Quit();
    return 0;
}
