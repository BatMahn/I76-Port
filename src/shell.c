/* shell.c - see shell.h. Addresses are I76SHELL.DLL's (image base 0x10000000) unless they start with 0x4. */
#include "shell.h"

#include "bookmark.h"
#include "ctlcfg.h"   /* igmenu: Control Configuration */
#include "input.h"
#include "bwd2.h"
#include "defs.h"
#include "vsf.h"      /* carry: vehscn.vsf */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- DATABASE.MW2 (TMPackDataBaseObj: 0x1001a510 opens it, 0x1001a7d0 / 0x1001a8b0 read an entry) ---- */

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* 0x1001a8b0: u32 unpacked size, then LZSS - a flag byte read LSB first (0x100 marks it spent), 1 = a literal byte,
 * 0 = two bytes lo, hi: offset (lo | hi << 8) & 0xfff, length ((hi & 0xf0) >> 4) + 3, from a 4096-byte window that is
 * zeroed for each entry (0x1008a530) and written from its start. The loop runs while the count of bytes still owed is
 * above 0, taking a whole match even when it is longer than that (the port's buffer has room for it) */
static uint8_t *lzss(const uint8_t *src, size_t n, size_t *outlen)
{
    if (n < 4) return NULL;
    long want = (long)rd32(src);
    if (want < 0 || want > 16L << 20) return NULL;
    uint8_t *out = malloc((size_t)want + 32), win[4096];
    if (!out) return NULL;
    memset(win, 0, sizeof win);
    size_t i = 4, o = 0, w = 0;
    unsigned flags = 2;
    long left = want;
    while (left > 0 && i < n) {
        flags >>= 1;
        if (flags == 1) flags = src[i++] | 0x100u;
        if (i >= n) break;
        if (flags & 1) {
            left--;
            out[o++] = win[w] = src[i++];
            w = (w + 1) & 4095;
        } else {
            if (i + 1 >= n) break;
            unsigned v = src[i] | (unsigned)src[i + 1] << 8, pos = v & 0xfff, len = ((v & 0xf000) >> 12) + 3;
            i += 2;
            left -= (long)len;
            while (len--) {
                uint8_t c = win[pos];
                if (o < (size_t)want + 32) out[o++] = c;
                win[w] = c;
                w = (w + 1) & 4095;
                pos = (pos + 1) & 4095;
            }
        }
    }
    *outlen = (size_t)want < o ? (size_t)want : o;
    return out;
}

uint8_t *shell_db_entry(const shell *s, int id, int unpack, size_t *len);

/* ---- the picture: an 8-bit 640 x 480 bitmap, the background it was loaded with (+0x44 of the 0x1003c670 object,
 * which 0x1003dc50 copies rectangles back from) and the palette ---- */

int shell_pcx(const uint8_t *d, size_t len, uint8_t *pix, uint8_t pal[768])
{
    /* 0x10031b44: rows 0 .. (ymax - ymin) (header +0xa, +6), bytes per line (+0x42) decoded into a row buffer:
     * c & 0xc0 == 0xc0 is a run of c & 0x3f copies of the next byte, else a literal; a row ends once the buffer has
     * its bytes (a run may overshoot; the overshoot is lost). 0x100317ce copies the row in at x 0, clipped */
    if (len < 128 + 768 || d[0] != 0x0a) return -1;
    int rows = (int)(d[10] | d[11] << 8) - (int)(d[6] | d[7] << 8), bpl = d[0x42] | d[0x43] << 8;
    if (rows < 0 || bpl <= 0) return -1;
    uint8_t *row = malloc((size_t)bpl + 64);
    if (!row) return -1;
    size_t i = 128;
    for (int y = 0; y <= rows; y++) {
        int o = 0;
        while (o < bpl && i < len) {
            uint8_t c = d[i++];
            if ((c & 0xc0) == 0xc0) {
                int k = c & 0x3f;
                uint8_t v = i < len ? d[i++] : 0;
                while (k--) { if (o < bpl + 64) row[o] = v; o++; }
            } else row[o++] = c;
        }
        if (y < SHELL_H) memcpy(pix + (size_t)y * SHELL_W, row, (size_t)(bpl < SHELL_W ? bpl : SHELL_W));
    }
    free(row);
    /* 0x1003d3b0: the palette is the file's last 0x300 bytes */
    memcpy(pal, d + len - 768, 768);
    return 0;
}

/* 0x1002df28 / 0x1002dab4 (clipped): frame f of a "1.10" shape file - u32 count at +4, {u32 offset, u32} per frame
 * from +8; at the frame: +8 left, +0xc top, +0x10 right, +0x14 bottom (inclusive, from the point it is drawn at),
 * rows from +0x18: b == 0 ends the row, b == 1 skips <next byte> pixels, even b: b / 2 copies of the next byte, odd
 * b: b / 2 bytes as they are */
static void shp_draw(uint8_t *pix, const uint8_t *d, size_t len, int f, int x, int y)
{
    if (len < 8 || f < 0 || (uint32_t)f >= rd32(d + 4) || 8 + (size_t)f * 8 + 4 > len) return;
    size_t o = rd32(d + 8 + (size_t)f * 8);
    if (o + 0x18 > len) return;
    int l = (int)rd32(d + o + 8), t = (int)rd32(d + o + 12), b = (int)rd32(d + o + 20);
    size_t p = o + 0x18;
    for (int yy = t; yy <= b && p < len; yy++) {
        int xx = l, py = y + yy;
        for (;;) {
            if (p >= len) return;
            uint8_t c = d[p++];
            int n = c >> 1;
            if (!c) break;
            if (c == 1) { if (p < len) xx += d[p++]; continue; }
            for (int k = 0; k < n && p < len; k++, xx++) {
                uint8_t v = c & 1 ? d[p++] : d[p];
                int px = x + xx;
                if (px >= 0 && px < SHELL_W && py >= 0 && py < SHELL_H) pix[(size_t)py * SHELL_W + px] = v;
            }
            if (!(c & 1)) p++;
        }
    }
}

/* ---- the button object (0x1003b8f0 makes one: id, x, y, the shape file, w, h, frame, the caption it shows) ---- */

typedef struct widget {
    int id;                /* +0x00: what the screen's handler switches on (-1: a caption) */
    int x0, x1, y0, y1;    /* +0x04 x, +0x08 x + w - 1, +0x0c y, +0x10 y + h - 1 */
    int w, h;              /* +0x14, +0x18 */
    int frame;             /* +0x1c the frame shown */
    int hover;             /* +0x20 frame - 1: the highlighted frame */
    int base;              /* +0x24 frame */
    int pinned;            /* +0x28: stays highlighted (the opened menu's button) */
    int link;              /* +0x30: the caption drawn while this is highlighted (index in the screen's table, -1) */
} widget;

/* the main menu's buttons as 0x10024c20 makes them, in its order (their objects 0x1008e3c8 ..; frames of DATABASE
 * entry 62, "1.10" with 47 frames: the white highlighted frame is the one before each grey one) */
enum {
    C_TRIP, C_NEWTRIP, C_LOADBM, C_MELEE, C_AUTO, C_INSTANT, C_SCENARIO, C_MULTI, C_OPTIONS, C_EXIT, C_TRAINING,
    W_TRIP, W_MELEE, W_OPTIONS, W_EXIT, W_NEWTRIP, W_TRAINING, W_LOADBM, W_MULTI, W_AUTO, W_HOST, W_JOIN, W_SCENARIO,
    W_INSTANT, W_MODEM, W_IPX, W_INTERNET, W_OTHER, W_NULLMODEM, NWIDGET
};
static const struct { int id, x, y, w, h, frame, link; } menu_def[NWIDGET] = {
    /* captions, 400 x 21 at (130, 460): 0x1008e630 0x1008e438 0x1008e400 0x1008e908 0x1008e470 0x1008e9b0
     * 0x1008e3c8 0x1008e550 0x1008e940 0x1008e6a0 0x1008e518 */
    { -1, 130, 460, 400, 21, 34, -1 }, { -1, 130, 460, 400, 21, 35, -1 }, { -1, 130, 460, 400, 21, 36, -1 },
    { -1, 130, 460, 400, 21, 37, -1 }, { -1, 130, 460, 400, 21, 38, -1 }, { -1, 130, 460, 400, 21, 39, -1 },
    { -1, 130, 460, 400, 21, 40, -1 }, { -1, 130, 460, 400, 21, 41, -1 }, { -1, 130, 460, 400, 21, 42, -1 },
    { -1, 130, 460, 400, 21, 43, -1 }, { -1, 130, 460, 400, 21, 44, -1 },
    { 13, 167, 286, 100, 50, 25, C_TRIP },          /* 0x1008e588 TRIP */
    { 2, 387, 286, 120, 50, 5, C_MELEE },           /* 0x1008e4e0 MELEE */
    { 0, 1, 17, 140, 45, 1, C_OPTIONS },            /* 0x1008e860 OPTIONS */
    { 17, 566, 17, 54, 45, 31, C_EXIT },            /* 0x1008e4a8 EXIT */
    { 11, 150, 340, 70, 22, 23, C_NEWTRIP },        /* 0x1008e780 NEW TRIP */
    { 12, 74, 340, 83, 22, 33, C_TRAINING },        /* 0x1008e6d8 TRAINING */
    { 10, 216, 340, 120, 22, 21, C_LOADBM },        /* 0x1008e828 LOAD BOOKMARK */
    { 15, 345, 340, 100, 22, 29, C_MULTI },         /* 0x1008e748 MULTI MELEE */
    { 1, 445, 340, 90, 22, 3, C_AUTO },             /* 0x1008e5c0 AUTO MELEE */
    { 3, 343, 368, 48, 22, 7, -1 },                 /* 0x1008e5f8 HOST */
    { 5, 393, 368, 48, 22, 11, -1 },                /* 0x1008e898 JOIN */
    { 9, 399, 368, 76, 22, 19, C_SCENARIO },        /* 0x1008e390 SCENARIO */
    { 4, 478, 368, 106, 22, 9, C_INSTANT },         /* 0x1008e710 INSTANT MELEE */
    { 6, 248, 395, 64, 22, 13, -1 },                /* 0x1008e978 MODEM */
    { 7, 324, 395, 39, 22, 15, -1 },                /* 0x1008e7f0 IPX */
    { 14, 373, 395, 68, 22, 27, -1 },               /* 0x1008e8d0 INTERNET */
    { 16, 548, 395, 64, 22, 46, -1 },               /* 0x1008e668 OTHER */
    { 8, 452, 395, 90, 22, 17, -1 },                /* 0x1008e7b8 NULLMODEM */
};

/* the opened sub-menus (0x1008e904) */
#define F_HOST    0x01000000u
#define F_JOIN    0x02000000u
#define F_TRIP    0x10000000u
#define F_MELEE   0x20000000u
#define F_MULTI   0x40000000u
#define F_AUTO    0x80000000u

/* the developers' mission list (0x10068738: 34 records of 7 ints {x0, y0, x1, y1, ?, ?, label}, all labels empty; a
 * point is in one when x0 <= x <= x1 and y0 <= y <= y1, 0x10003b00) on DATABASE entry 14 */
static const short devlist[34][4] = {
    { 43, 181, 113, 201 }, { 43, 215, 113, 235 }, { 43, 249, 113, 269 }, { 43, 283, 113, 303 },
    { 43, 317, 113, 337 }, { 43, 351, 113, 371 }, { 43, 385, 113, 405 }, { 43, 419, 113, 439 },
    { 209, 181, 279, 201 }, { 209, 215, 279, 235 }, { 209, 249, 279, 269 }, { 209, 283, 279, 303 },
    { 209, 317, 279, 337 }, { 209, 351, 279, 371 }, { 209, 385, 279, 405 }, { 209, 419, 279, 439 },
    { 125, 443, 186, 458 },
    { 359, 216, 419, 236 }, { 359, 250, 419, 270 }, { 359, 284, 419, 304 }, { 359, 318, 419, 338 },
    { 359, 352, 419, 372 }, { 359, 386, 419, 406 }, { 359, 420, 419, 440 },
    { 533, 216, 593, 231 }, { 533, 239, 593, 254 }, { 533, 262, 593, 277 }, { 533, 285, 593, 300 },
    { 533, 308, 593, 323 }, { 533, 331, 593, 346 }, { 533, 354, 593, 369 }, { 533, 377, 593, 392 },
    { 533, 400, 593, 415 }, { 533, 423, 593, 438 },
};

/* a node of the part list 0x10068be4 (32 bytes: +0 the catalogue record, +0xc condition, +0x10 where, +0x14 the
 * car record's type) with what the port keeps of its catalogue record (0x54 bytes: +0 name, +0x1e type, +0x4c full) */
typedef struct {
    char name[31];
    int  type;     /* the catalogue's: 2 engine, 3 suspension, 4 brakes, 5 wheel, 7 - 11 weapon, 13 special */
    int  where;    /* +0x10: 1 in the car, 2 in the van, 3 in repair, 4 field salvage */
    int  cond, full;
    int  slot;     /* the port's: a wheel's place (0 - 5: FR FL MR ML BR BL), a weapon's WEPN or a special's SPEC chunk */
    char code[16]; /* carry: the catalogue record's +0x3b - the file or row it stands for ("eng01", "gmlight.gdf") */
    int  seq;      /* fidshell: when it went into repair - the repair order 0x1005c904 keeps them in that order */
} trip_part;

struct shell {
    uint8_t *db;               /* DATABASE.MW2, whole */
    size_t   dblen;
    int      count;            /* entries */
    uint8_t  pix[SHELL_W * SHELL_H], bg[SHELL_W * SHELL_H], pal[768];
    uint8_t *shp;              /* the main menu's buttons (entry 62, 0x10010fb0 -> 0x1005fb00) */
    size_t   shplen;
    int      screen;           /* the message whose handler runs (0xc00e, 0xc020), 0 none */
    widget   w[NWIDGET];
    int      list[16], nlist;  /* 0x1008e894: the buttons that answer the mouse, in order */
    int      hot;              /* 0x10063478: the highlighted button, -1 */
    uint32_t open;             /* 0x1008e904 */
    int      join_host;        /* 0x1008e46c */
    int      armed;            /* 0x1009bf50: the mission list's button went down over an entry */
    int      dev_list;         /* 0x100637a0 */
    /* the mouse, 0x1001f380 (+0x2c x, +0x30 y, +0x34 left button, +0x10 its state) */
    int      mx, my, down, was_down, state;
    /* the port's keyboard: a pointer it moves over the buttons */
    int      kx, ky, key_ptr, key_press, focus, rx, ry;
    /* the hand-off to I76.EXE: mode (0x58d840, from 0x101098c0), the T.R.I.P. mission number (0x4a80dc), the last
     * outcome (0x4a80f4, ShellMain's argument 11), the mission file (block + 0x5d) and the car (0x58d849) */
    int      mode, trip, outcome, port_list;
    char     mission[32], vehicle[32], note[160];
    /* ---- between T.R.I.P. missions (shell2; see "The T.R.I.P. between missions" below) ---- */
    i76fs   *fs;
    uint8_t *font, *dlg, *bars[3];   /* DATABASE 69 (0x10068c10), 36 (0x1005fae0), 33 - 35 (0x10066d38 / 3c / 40) */
    size_t   fontlen, dlglen, barlen[3];
    uint8_t *font71;                 /* DATABASE 71 (0x10068c04): the form's labels */
    size_t   font71len;
    uint8_t *car, *trip4;            /* addon\vehscn.vcf as the shell last wrote it; trip4.spc's car */
    size_t   carlen, trip4len;
    trip_part part[64];              /* the part list 0x10068be4 */
    int      npart;
    int      box[12][64], nbox[12], scroll[12];   /* the salvage screen's lists (0x10066d20 ...) and scroll places */
    int      built;                  /* 0x10066d5c: the lists are made */
    int      touched;                /* 0x10092a38: a part was moved */
    int      hint2;                  /* 0x10092a48 */
    int      salvage_off;            /* 0x10068fe0 & 2 (I76PLYR.DEF; 0 without one) */
    int      modal, modal_yes, modal_no;   /* a dialog over the screen (0x1000fe00 / 0x1000fb10) and where it leads */
    uint32_t rnd;                    /* the C library's rand() (0x10041500) */
    int      barframe[3];            /* 0x10092a40, 0x10092a3c, 0x10092a44 */
    /* ---- shell3: bookmarks, OPTIONS, I76PLYR.DEF, the melee set-up (see "shell3" below) ---- */
    char     folder[1024];           /* bookmark.h's folder */
    int      folder_kind;
    bm_plyr  plyr;                   /* I76PLYR.DEF: the record 0x101098a0, 0x10068fc8, 0x10068fd8, 0x10068fe0 */
    int      from_bm;                /* 0x1008e9f4: the T.R.I.P. went on from a bookmark */
    uint8_t  *font70;                /* DATABASE 70 (0x10068c14) */
    size_t   font70len;
    uint8_t  under_pix[SHELL_W * SHELL_H], under_bg[SHELL_W * SHELL_H], under_pal[768];   /* 0x1003d0e0's copy */
    int      under_screen;
    int      back_menu;              /* 0x1005c7b8 */
    int      dlg_kind;               /* which item table the item screen shows */
    uint32_t flags_was;              /* 0x1008e280 */
    bm_entry bm[BM_MAX];             /* the bookmark list (0x1006143c / 0x1005c7c4) */
    int      nbm, bm_scroll, bm_sel; /* 0x1008b5c4 / 0x1006aea4, 0x1005c7bc */
    int      editing, pend_idx, over, over_idx, bm_done;   /* 0x1008b5bc, 0x1008b5c0 */
    bm_entry pend;                   /* 0x1008b580 */
    char     edit[BM_NAME + 1];      /* 0x10092b18 */
    /* the melee set-up (0x10013040) */
    int      ms_scen, ms_map, ms_scroll, ms_nslot, ms_sel, ms_init;
    struct { int car, variant; char name[32]; } slot[8];   /* 0x1006cbf0 + 0x8ec x i */
    int      names[53], nnames;      /* 0x100603a8: the drivers' names not taken */
    char     cars[64][17];           /* I76CAR.DEF's names (0x10015520) */
    int      ncars;
    char     driver[32];             /* 0x1008a500 */
    int      melee_n;                /* the last launch's opponents (-1: no melee) */
    char     melee_player[16], melee_opp[7][16];
    char     melee_model[33];        /* block +0x2e: the player's car's make / model */
    bm_standing st[16];              /* STANDINGS (0x1009a668) */
    int      nst;
    /* detail: the Graphic Detail / Audio Control pages - the bytes kept for Cancel, each item's hit size (fixed when
     * first made) and the size its text last took; DATABASE 68 (0x10068c08, the screen modes' font) */
    uint8_t  pg_was[14];
    int      pg_w[64], pg_h[64], pg_dw[64], pg_dh[64];
    uint8_t *font68;
    size_t   font68len;
    /* igmenu: Control Configuration (state 7) - the page's lines, the "Press any key or button..." wait, the presses
     * reported since the last frame (shell_control) and whether a joystick is there */
    ctlcfg  *cc;
    int      cc_capture, ev_kind[8], ev_ch[8], nev, joystick;
    /* carry: the car's state between missions (vsf.h) - armour 0x1008ba68 and chassis 0x1008ba50, the add-on bytes
     * (0x101099f4); the van and repair order kept over a mission (user.rpr: 0x1001c7a0 / 0x1001cc10); the form's
     * pickers (0x1000d6d0 parts, 0x1000e7d0 repairs) and the repair order's scroll place (0x1006b0f8) */
    int32_t  armour[4], chassis[4];
    uint8_t  spec_b[3];
    trip_part van[64];
    int      nvan;
    int      pick, pick_frame, pick_box, pick_line, pick_x, pick_y, pick_w, pick_h;
    int      rep_was[64];            /* the repair popup's +0x18: where a part was before it was clicked */
    uint8_t *choice;                 /* carry: DATABASE 64, the cars before mission 17 (0x10066c18) */
    size_t   choicelen;
    /* fidshell: the form's weapons box from the car's hardpoints (0x10006c20: Fwd / Top / Rear lines, their mounts
     * 0x1006b2a8, the droppers), the REPAIR TIME shapes (DATABASE 63, 0x1005fb50), the repair order's scroll places
     * (0x1006b0f8 and its scroll record 0x1005ca10 +0), the scrolled pickers (0x1000f5e0: the screen kept at opening,
     * 0x1006c2e0; the tires' and weapons' scroll places 0x1006b120 / 0x1006b1f8) */
    int      nwl, ndl, wl_mount[8], dl_mount[8], hp_type[16];
    char     wl_label[8][24], dl_label[8][24];
    uint8_t *rtime;
    size_t   rtimelen;
    int      ro_scroll, ro_rec, seq_next;
    int      ls_kind, ls_line, ls_items[64], ls_n, ls_scroll, tire_scroll, weap_scroll;
    uint8_t  ls_save[SHELL_W * SHELL_H];
};

static int load_car(shell *s, const char *name);   /* shell2: the T.R.I.P.'s car */
static void write_car(shell *s);
/* shell3 */
static void options_open(shell *s);
static void graphic_detail_open(shell *s);   /* detail */
static void cc_open(shell *s);               /* igmenu */
static void audio_open(shell *s);
static void load_bm_open(shell *s, int from_menu);
static void save_bm_open(shell *s, int back);
static void melee_setup(shell *s, int scenario);
static void plyr_write(shell *s);
static void dlg_draw(shell *s);
static void trip4_write(shell *s);
static int  trip4_read(shell *s);
static void standings_open(shell *s);
/* carry */
static void vsf_read_shell(shell *s);
static void vsf_write_shell(shell *s);
static void van_keep(shell *s);
static void van_add(shell *s);
static void car_rows(shell *s);
static void parts_picker(shell *s, int line);
static void repair_picker(shell *s);
static int  pick_frame(shell *s);
static void repair_order_draw(shell *s);
static int  repair_order(const shell *s, int out[64]);   /* fidshell */
static void form_hardpoints(shell *s);
static void weapons_draw(shell *s);
static int  ls_frame(shell *s);
static int  specials_frame(shell *s);
static int  repair_order_press(shell *s);
static int  form_press(shell *s, int box);
static int  turret_note(shell *s);
static void ls_open(shell *s, int kind, int line);
static int  wbox_y1(const shell *s);
static int  dbox_y1(const shell *s);
static int  car_parts(shell *s);
static void bar_at(shell *s, const trip_part *p, int x, int y);
static void car_choice(shell *s);
static int  car_choice_frame(shell *s);

uint8_t *shell_db_entry(const shell *s, int id, int unpack, size_t *len)
{
    /* entries are numbered from 1 (0x1001a7d0: "dec ecx"); an entry's size is up to the next offset, the last one's
     * up to the end of the file (0x1001a510) */
    if (id < 1 || id > s->count) return NULL;
    size_t a = rd32(s->db + 4 + (size_t)(id - 1) * 4), b = id < s->count ? rd32(s->db + 4 + (size_t)id * 4) : s->dblen;
    if (a > b || b > s->dblen) return NULL;
    if (unpack) return lzss(s->db + a, b - a, len);
    uint8_t *p = malloc(b - a + 1);
    if (!p) return NULL;
    memcpy(p, s->db + a, b - a);
    *len = b - a;
    return p;
}

/* 0x1003d3b0: a picture entry becomes the screen and its background */
static int load_picture(shell *s, int id)
{
    size_t n = 0;
    uint8_t *d = shell_db_entry(s, id, 1, &n);
    int r = d ? shell_pcx(d, n, s->bg, s->pal) : -1;
    free(d);
    if (!r) memcpy(s->pix, s->bg, sizeof s->pix);
    return r;
}

/* 0x1003dc50: a rectangle of the background back on the screen */
static void restore(shell *s, int x, int y, int w, int h)
{
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++)
            if (xx >= 0 && xx < SHELL_W && yy >= 0 && yy < SHELL_H) s->pix[yy * SHELL_W + xx] = s->bg[yy * SHELL_W + xx];
}

/* 0x1003b950: the button's frame at its place (over what is there: 0x1003dfe0 does not clear), then its caption if
 * it is highlighted (frame == frame - 1 of the base, i.e. +0x1c == +0x20), else the caption's place cleared */
static void wdraw(shell *s, int i)
{
    widget *w = &s->w[i];
    shp_draw(s->pix, s->shp, s->shplen, w->frame, w->x0, w->y0);
    if (w->link < 0) return;
    widget *c = &s->w[w->link];
    if (w->hover == w->frame) shp_draw(s->pix, s->shp, s->shplen, c->frame, c->x0, c->y0);
    else restore(s, c->x0, c->y0, c->w, c->h);
}

/* 0x1003b9c0: the button taken off the screen: not pinned, its own frame, its place and its caption's cleared */
static void whide(shell *s, int i)
{
    widget *w = &s->w[i];
    w->pinned = 0;
    w->frame = w->base;
    restore(s, w->x0, w->y0, w->w, w->h);
    if (w->link >= 0) restore(s, s->w[w->link].x0, s->w[w->link].y0, s->w[w->link].w, s->w[w->link].h);
}

/* 0x10034a30 (no order function: at the end) and 0x10034b70 */
static void list_add(shell *s, int i) { if (s->nlist < 16) s->list[s->nlist++] = i; }
static void list_del(shell *s, int i)
{
    for (int k = 0; k < s->nlist; k++)
        if (s->list[k] == i) {
            memmove(&s->list[k], &s->list[k + 1], (size_t)(s->nlist - k - 1) * sizeof s->list[0]);
            s->nlist--;
            return;
        }
}

/* 0x1003ba20: inside, edges excluded */
static int whit(const widget *w, int x, int y) { return w->x0 < x && x < w->x1 && w->y0 < y && y < w->y1; }

/* 0x10024790: back to the four top buttons, nothing pinned or highlighted (0x10034c20 empties the list) */
static void top_buttons(shell *s)
{
    s->w[W_TRIP].pinned = s->w[W_MELEE].pinned = s->w[W_MULTI].pinned = s->w[W_AUTO].pinned = 0;
    s->w[W_HOST].pinned = s->w[W_JOIN].pinned = 0;
    s->hot = -1;
    s->nlist = 0;
    list_add(s, W_TRIP);
    list_add(s, W_MELEE);
    list_add(s, W_OPTIONS);
    list_add(s, W_EXIT);
}

/* 0x100236d0 (message 0xc00e): the main menu - entry 26 (the logo) with the buttons of entry 62 (0x10010fb0) */
static void main_menu(shell *s)
{
    s->open = 0;
    s->screen = SHELL_MAIN_MENU;
    s->focus = -1;
    s->key_ptr = 0;
    if (load_picture(s, 0x1a)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: entry 26 does not load");
    /* 0x10024c20 */
    s->hot = -1;
    for (int i = 0; i < NWIDGET; i++) {
        widget *w = &s->w[i];
        w->id = menu_def[i].id;
        w->x0 = menu_def[i].x;
        w->x1 = menu_def[i].x + menu_def[i].w - 1;
        w->y0 = menu_def[i].y;
        w->y1 = menu_def[i].y + menu_def[i].h - 1;
        w->w = menu_def[i].w;
        w->h = menu_def[i].h;
        w->frame = w->base = menu_def[i].frame;
        w->hover = menu_def[i].frame - 1;
        w->pinned = 0;
        w->link = menu_def[i].link;
    }
    s->nlist = 0;
    list_add(s, W_TRIP);
    list_add(s, W_MELEE);
    list_add(s, W_OPTIONS);
    list_add(s, W_EXIT);
    wdraw(s, W_TRIP);
    wdraw(s, W_MELEE);
    wdraw(s, W_OPTIONS);
    wdraw(s, W_EXIT);
    for (int k = 0; k < s->nlist; k++) wdraw(s, s->list[k]);
}

/* 0x10040ed0 (message 0xc020): the developers' mission list - entry 14 */
static void mission_list(shell *s)
{
    s->screen = SHELL_MISSION_LIST;
    s->armed = 0;
    s->focus = -1;
    s->key_ptr = 0;
    if (load_picture(s, 14)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: entry 14 does not load");
}

static void open_menu(shell *s, int btn, uint32_t flag, const int *del, int ndel, const int *add, int nadd)
{
    s->open |= flag;
    s->w[btn].pinned = 1;
    for (int k = 0; k < ndel; k++) list_del(s, del[k]);
    for (int k = 0; k < nadd; k++) list_add(s, add[k]);
    for (int k = 0; k < nadd; k++) wdraw(s, add[k]);
}

/* the sub-menus' closing, as 0x100237b0 does it for a click on no button: every open one, in this order */
static void close_menus(shell *s)
{
    static const int host_kids[5] = { W_MODEM, W_IPX, W_INTERNET, W_OTHER, W_NULLMODEM };
    if (s->open & F_HOST) {
        s->w[W_HOST].frame = 0x1d;   /* sic: MULTI MELEE's frame, at HOST's place, until the pointer passes over it */
        s->w[W_HOST].pinned = 0;
        s->open &= ~F_HOST;
        wdraw(s, W_HOST);
        for (int k = 0; k < 5; k++) list_del(s, host_kids[k]);
        for (int k = 0; k < 5; k++) whide(s, host_kids[k]);
    }
    if (s->open & F_JOIN) {          /* never set: JOIN opens with F_HOST (0x10024b20) */
        s->w[W_JOIN].frame = 0x1d;
        s->w[W_JOIN].pinned = 0;
        s->open &= ~F_HOST;          /* sic */
        wdraw(s, W_JOIN);
        for (int k = 0; k < 5; k++) list_del(s, host_kids[k]);
        for (int k = 0; k < 5; k++) whide(s, host_kids[k]);
    }
    if (s->open & F_AUTO) {
        s->w[W_AUTO].frame = 3;
        s->w[W_AUTO].pinned = 0;
        s->open &= ~F_AUTO;
        wdraw(s, W_AUTO);
        list_del(s, W_SCENARIO);
        list_del(s, W_INSTANT);
        whide(s, W_SCENARIO);
        whide(s, W_INSTANT);
    }
    if (s->open & F_MULTI) {
        s->w[W_MULTI].frame = 0x1d;
        s->w[W_MULTI].pinned = 0;
        s->open &= ~F_MULTI;
        wdraw(s, W_MULTI);
        list_del(s, W_HOST);
        list_del(s, W_JOIN);
        whide(s, W_HOST);
        whide(s, W_JOIN);
    }
    if (s->open & F_TRIP) {
        s->w[W_TRIP].frame = 25;
        s->w[W_TRIP].pinned = 0;
        s->open &= ~F_TRIP;
        wdraw(s, W_TRIP);
        list_del(s, W_NEWTRIP);
        list_del(s, W_LOADBM);
        list_del(s, W_TRAINING);
        whide(s, W_NEWTRIP);
        whide(s, W_LOADBM);
        whide(s, W_TRAINING);
        top_buttons(s);
    }
    if (s->open & F_MELEE) {
        s->w[W_MELEE].frame = 5;
        s->w[W_MELEE].pinned = 0;
        s->open &= ~F_MELEE;
        wdraw(s, W_MELEE);
        list_del(s, W_MULTI);
        list_del(s, W_AUTO);
        whide(s, W_MULTI);
        whide(s, W_AUTO);
        top_buttons(s);
    }
}

/* 0x100017b0 (message 0xc022, NEW TRIP) and 0x10001680 (TRAINING): the T.R.I.P. record 0x101098a0 starts over at
 * mission 1 and is copied to the hand-off block; 0x4a80dc = 1; the outcome slot (ShellMain's argument 11) = 5 */
static void new_trip(shell *s, int training)
{
    s->trip = 1;
    s->outcome = 5;
    s->port_list = 0;
    if (training) {
        s->mode = 0;                                   /* 0x101098c0 = 0 */
        snprintf(s->mission, sizeof s->mission, "a01.msn");
    } else {
        s->mode = 2;                                   /* 0x101098c0 = 2: the T.R.I.P. */
    }
    /* the EXE table's +0x14 loads the car into the car record, 0x1001d6a0 writes it as addon\vehscn.vcf and the
     * block's +0x29 names it (shell2) */
    load_car(s, training ? "vppa01.vcf" : "vppt01.vcf");
    s->nvan = 0;          /* carry: a new van */
    car_parts(s);         /* carry: vehscn.vsf of the new car (0x100017b0 -> 0x10020070) */
    vsf_write_shell(s);
    write_car(s);
    free(s->trip4);
    s->trip4 = NULL;
    s->hint2 = 0;
    s->from_bm = 0;
    plyr_write(s);                                     /* shell3: 0x10039f30(0x101098a0) */
}

static int launch(shell *s);

/* ShellMain's ending (0x10026c9e): WM_QUIT with 0xc001 - in the T.R.I.P. the mission file is "t%2.2d.msn" of
 * 0x4a80dc, one on if the last mission was won; a mode of 0 or 1 becomes 2; ShellMain returns 3 */
static int launch(shell *s)
{
    if (s->mode == 2 && !s->port_list) {
        if (s->outcome == SHELL_WON) s->trip++;
        snprintf(s->mission, sizeof s->mission, "t%02d.msn", s->trip);
    }
    if (s->mode == 0 || s->mode == 1) s->mode = 2;
    if (s->mode != 3 && s->mode != 4) s->melee_n = -1;   /* shell3: shell_melee_cars */
    s->screen = 0;
    return SHELL_LAUNCH;
}

/* 0x100237b0 with 0xc004: the main menu's frame */
static int main_menu_frame(shell *s)
{
    int hit = -1;
    for (int k = 0; k < s->nlist && hit < 0; k++)
        if (whit(&s->w[s->list[k]], s->mx, s->my)) hit = s->list[k];
    if (hit >= 0 && hit != s->hot) {
        if (s->hot >= 0 && !s->w[s->hot].pinned) {
            s->w[s->hot].frame = s->w[s->hot].base;
            wdraw(s, s->hot);
        }
        if (!s->w[hit].pinned) {
            s->w[hit].frame = s->w[hit].hover;
            wdraw(s, hit);
            s->hot = hit;
        }
    } else if (s->hot >= 0 && !s->w[s->hot].pinned && s->hot != hit) {
        s->w[s->hot].frame = s->w[s->hot].base;
        wdraw(s, s->hot);
        s->hot = -1;
    }
    if (s->state != 1) return SHELL_RUN;
    if (hit < 0) { close_menus(s); return SHELL_RUN; }
    /* 0x100336d0: the click sound (entry 81) - not played by the port */
    switch (s->w[hit].id) {
    case 13: {   /* TRIP */
        static const int del[4] = { W_TRIP, W_MELEE, W_OPTIONS, W_EXIT }, add[3] = { W_NEWTRIP, W_LOADBM, W_TRAINING };
        open_menu(s, W_TRIP, F_TRIP, del, 4, add, 3);
        break;
    }
    case 2: {    /* MELEE */
        static const int del[4] = { W_TRIP, W_MELEE, W_OPTIONS, W_EXIT }, add[2] = { W_MULTI, W_AUTO };
        open_menu(s, W_MELEE, F_MELEE, del, 4, add, 2);
        break;
    }
    case 1: {    /* AUTO MELEE */
        static const int del[2] = { W_AUTO, W_MULTI }, add[2] = { W_SCENARIO, W_INSTANT };
        open_menu(s, W_AUTO, F_AUTO, del, 2, add, 2);
        break;
    }
    case 15: {   /* MULTI MELEE */
        static const int del[2] = { W_MULTI, W_AUTO }, add[2] = { W_HOST, W_JOIN };
        open_menu(s, W_MULTI, F_MULTI, del, 2, add, 2);
        break;
    }
    case 3:      /* HOST */
    case 5: {    /* JOIN (0x10024b20: the same, with JOIN pinned) */
        static const int del[2] = { W_HOST, W_JOIN }, add[5] = { W_MODEM, W_IPX, W_INTERNET, W_NULLMODEM, W_OTHER };
        s->join_host = s->w[hit].id == 3;
        open_menu(s, hit, F_HOST, del, 2, add, 5);
        break;
    }
    case 11:     /* NEW TRIP: 0xc022 -> 0x100017b0 -> 0xc010 (the launch), or 0xc020 the mission list */
        new_trip(s, 0);
        if (s->dev_list) { mission_list(s); return SHELL_RUN; }
        return launch(s);
    case 12:     /* TRAINING: 0x10001680 -> 0xc010 */
        new_trip(s, 1);
        return launch(s);
    case 17:     /* EXIT: state 8 (0x10025db8) -> 0xc002 -> 0x1002a6d0, PostQuitMessage: ShellMain returns 0xff */
        s->screen = 0;
        return SHELL_QUIT;
    case 0:  options_open(s); break;                   /* shell3: state 0 -> 0x1000cc40 */
    case 10: load_bm_open(s, 1); break;                /* shell3: 0x1005c7b8 = 1, state 11 -> 0x100029c0 */
    case 4:  melee_setup(s, 0); break;                 /* INSTANT MELEE: 0xc021 -> 0x10013040 (shell3) */
    case 9:  melee_setup(s, 1); break;                 /* SCENARIO: 0xc024 -> 0x10013040 state 1 (shell3) */
    case 16: snprintf(s->note, sizeof s->note, "OTHER (0x1000fb10) is not in the port yet"); break;
    default: snprintf(s->note, sizeof s->note, "network play (0xc026) is not in the port"); break;
    }
    return SHELL_RUN;
}

/* 0x10040f90 with 0xc004: the mission list's frame - armed by the button going down over an entry, chosen by its
 * coming up over one; the entry's number + 1 becomes the T.R.I.P. mission (0x58d838, 0x4a80dc) and its car
 * "vppt%2.2d.vcf", then 0xc01c -> 0xc010, the launch */
static int mission_list_frame(shell *s)
{
    int idx = -1;
    for (int k = 0; k < 34 && idx < 0; k++)
        if (devlist[k][0] <= s->mx && s->mx <= devlist[k][2] && devlist[k][1] <= s->my && s->my <= devlist[k][3]) idx = k;
    if (idx < 0) { s->armed = 0; return SHELL_RUN; }
    if (s->state == 0 && s->armed) {
        s->trip = idx + 1;
        char car[32];
        snprintf(car, sizeof car, "vppt%02d.vcf", idx + 1);   /* loaded and written as vehscn.vcf (0x10040f89) */
        load_car(s, car);
        write_car(s);
        plyr_write(s);                                     /* shell3: 0x10040f89 -> 0x10039f30 */
        /* the original goes on to "t%2.2d.msn" for every entry (t18 .. t34 are no missions); the port plays the
         * scenarios and areas the picture names (ASSUMPTIONS.md) */
        s->port_list = idx >= 17;
        if (idx >= 24) snprintf(s->mission, sizeof s->mission, "m%02d.msn", idx - 23);
        else if (idx >= 17) snprintf(s->mission, sizeof s->mission, "s%02d.msn", idx - 16);
        return launch(s);
    }
    if (s->state == 1 && !s->armed) s->armed = 1;
    return SHELL_RUN;
}

/* ==== The T.R.I.P. between missions (the "shell2" work): ShellMain's dispatch after a mission, 0xc01e (0x10020d30),
 * the field salvage screen 0xc017 (0x10034eb0 / 0x100352c0), the notice 0xc015 (0x10033c60 / 0x10034460), the build
 * and repair form 0xc00f (0x10003fe0 / 0x100043d0, its picture and its buttons) and the car handed to the game
 * (addon\vehscn.vcf, 0x1001d6a0). docs/DECOMP.md "The shell between T.R.I.P. missions" ==== */

/* the C library's rand() as the DLL has it (0x10041500: MSVC's) */
static int crand(shell *s) { s->rnd = s->rnd * 214013u + 2531011u; return (int)(s->rnd >> 16 & 0x7fff); }

/* 0x1003e200 -> 0x10031797 -> 0x1003160c: a string in a "1." font (u32 glyph count at +4, height at +8, glyph
 * offsets from +0x10; a glyph is u32 width, then height rows of width bytes), through the colour table 0x1009b0a8
 * (0x1003c670: [0] = 0xff, [i] = i; 0xff is not drawn) - so 0 and 0xff are see-through. Returns the width */
static int text_in(shell *s, const uint8_t *f, size_t flen, int x, int y, const char *str)
{
    if (!f || flen < 0x10) return 0;
    uint32_t n = rd32(f + 4), h = rd32(f + 8);
    int x0 = x;
    for (const unsigned char *p = (const unsigned char *)str; *p; p++) {
        if (*p >= n || 0x14 + (size_t)*p * 4 > flen) continue;
        size_t o = rd32(f + 0x10 + (size_t)*p * 4);
        if (o + 4 > flen) continue;
        uint32_t w = rd32(f + o);
        if (o + 4 + (size_t)w * h > flen) continue;
        const uint8_t *g = f + o + 4;
        for (uint32_t yy = 0; yy < h; yy++)
            for (uint32_t xx = 0; xx < w; xx++) {
                uint8_t v = g[yy * w + xx];
                int px = x + (int)xx, py = y + (int)yy;
                if (v && v != 0xff && px >= 0 && px < SHELL_W && py >= 0 && py < SHELL_H) s->pix[py * SHELL_W + px] = v;
            }
        x += (int)w;
    }
    return x - x0;
}

static int text(shell *s, int x, int y, const char *str) { return text_in(s, s->font, s->fontlen, x, y, str); }

/* 0x1006b0f0 = the font's height (+0x40c, 0x100315d9) + 2: the lists' line spacing */
static int line_h(const shell *s) { return s->font && s->fontlen >= 12 ? (int)rd32(s->font + 8) + 2 : 17; }

/* 0x1003d7c0 with a buffer of 0x0f bytes: a solid rectangle of colour 15 (the dialogs' shadows) */
static void fill(shell *s, int x, int y, int w, int h, uint8_t c)
{
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++)
            if (xx >= 0 && xx < SHELL_W && yy >= 0 && yy < SHELL_H) s->pix[yy * SHELL_W + xx] = c;
}

/* ---- the car: a .VCF as I76.EXE's 0x489cf0 (the EXE table's +0x14) reads it into the shell's car record (2244 bytes
 * at 0x1009bf60), and 0x100206a0 makes the part list from that record's parts (count +0x3c, 32-byte records from
 * +0x40, names from +0x400): the engine, suspension, brakes (COMPNENT.CDF's names), the wheels (FR, FL, MR, ML, BR,
 * BL: the .WDF's WDFC name; "null" sets left out), the weapons (the .GDF's GDFC name, in WEPN order) and the specials
 * (SPEC: 0x4eac44's names), each linked to the catalogue record of that name (the EXE table's +0: 0x4892e0) ---- */

static const char *const special_name[10] = {   /* I76.EXE 0x4eac44 */
    NULL, "Radar Jammer", "NitrousOxide", "Blower", "X-Aust Brake", "Structo Bmpr", "Curb Feelers", "Mud Flaps",
    "Heated Seats", "Cup Holders"
};

/* fidshell: a weapon's catalogue type (I76.EXE 0x489930, from the GDFC's family +0x10 and index +0x14): family 1 (hand
 * guns) 9, 6 (droppers) 8, 2 - 5 7 with +0x22 = 11 (a turret) when the index is 10 or more; another family is the
 * original's error exit ("0x4eace0", 0x495dd0(0)) - the port keeps 7 */
static void gdf_kind(const gdf_def *g, int *type, int *turret)
{
    *turret = 0;
    if (g->family == 1) *type = 9;
    else if (g->family == 6) *type = 8;
    else { *type = 7; *turret = g->family >= 2 && g->family <= 5 && g->index >= 10; }
}

static void add_part(shell *s, const char *name, int type, int slot, const char *code, int full)
{
    if (s->npart >= 64) return;
    trip_part *p = &s->part[s->npart++];
    p->slot = slot;
    snprintf(p->name, sizeof p->name, "%s", name);
    snprintf(p->code, sizeof p->code, "%s", code);
    p->type = type;
    p->where = 1;     /* 0x100206a0: +0x10 = 1, in the car */
    p->seq = 0;
    p->cond = p->full = full;   /* carry: the catalogue's +0x4c; 0x10020fb0 puts vehscn.vsf's conditions in */
}
static int chunk_u32(const uint8_t *d, size_t n, const char *tag, size_t off, int dflt);

static int car_parts(shell *s)
{
    s->npart = 0;
    vcf_def v;
    if (!s->car || vcf_load(s->car, s->carlen, &v)) return -1;
    size_t n = 0;
    uint8_t *d = i76fs_read(s->fs, "compnent.cdf", &n);
    cdf_def c;
    int cdf = d && !cdf_load(d, n, &c);
    free(d);
    char code[16];
    /* carry: each part with its catalogue code (+0x3b: 0x489400 / 0x4896b0 / 0x489560 "eng" / "sus" / "bra" and the
     * row + 1, a wheel's or weapon's file, "spc" and the add-on's number) and full condition (+0x4c: the row's
     * first word, WDFC +0x28, GDFC +0x30; 0 for add-ons, 0x489c40 sets none) */
    snprintf(code, sizeof code, "eng%02u", v.engine + 1u);
    add_part(s, cdf && v.engine < (uint32_t)c.nengine ? c.engine[v.engine].name : "", 2, 0, code,
             cdf && v.engine < (uint32_t)c.nengine ? (int)c.engine[v.engine].w0 : 0);
    snprintf(code, sizeof code, "sus%02u", v.suspension + 1u);
    add_part(s, cdf && v.suspension < (uint32_t)c.nsuspension ? c.suspension[v.suspension].name : "", 3, 0, code,
             cdf && v.suspension < (uint32_t)c.nsuspension ? (int)c.suspension[v.suspension].w0 : 0);
    snprintf(code, sizeof code, "bra%02u", v.brakes + 1u);
    add_part(s, cdf && v.brakes < (uint32_t)c.nbrakes ? c.brakes[v.brakes].name : "", 4, 0, code,
             cdf && v.brakes < (uint32_t)c.nbrakes ? (int)c.brakes[v.brakes].w0 : 0);
    for (int k = 0; k < 3; k++) {
        if (!v.wdf[k][0] || !strcmp(v.wdf[k], "null")) continue;
        wdf_def w;
        memset(&w, 0, sizeof w);
        d = i76fs_read(s->fs, v.wdf[k], &n);
        int ok = d && !wdf_load(d, n, &w), full = chunk_u32(d, n, "WDFC", 0x28, 0);
        free(d);
        add_part(s, ok ? w.name : v.wdf[k], 5, k * 2, v.wdf[k], full);       /* "WHL FR" / "WHL MR" / "WHL BR" */
        add_part(s, ok ? w.name : v.wdf[k], 5, k * 2 + 1, v.wdf[k], full);   /* "WHL FL" / "WHL ML" / "WHL BL" */
        if (ok) wdf_free(&w);
    }
    for (int k = 0; k < v.nweapon; k++) {
        gdf_def g;
        d = i76fs_read(s->fs, v.weapon[k].gdf, &n);
        int ok = d && !gdf_load(d, n, &g), full = chunk_u32(d, n, "GDFC", 0x30, 0), type = 7, turret = 0;
        free(d);
        if (ok) gdf_kind(&g, &type, &turret);   /* fidshell: the catalogue's type (0x489930) */
        (void)turret;
        add_part(s, ok ? g.name : v.weapon[k].gdf, type, (int)v.weapon[k].mount, v.weapon[k].gdf, full);   /* fidshell: slot = the mount */
    }
    bwd2_chunk ch[64];
    int nch = bwd2_chunks(s->car, s->carlen, ch, 64);
    for (int i = 0, j = 0; i < nch; i++)
        if (!strcmp(ch[i].tag, "SPEC") && ch[i].size >= 4) {
            uint32_t k = bwd2_u32(ch[i].data);
            snprintf(code, sizeof code, "spc%02u", k);
            if (k > 0 && k < 10) add_part(s, special_name[k], 13, j, code, 0);
            j++;
        }
    /* 0x100206a0: the record's armour (+0x7fc) and chassis (+0x80c) into 0x1008ba68 / 0x1008ba50 */
    for (int k = 0; k < 4; k++) { s->armour[k] = (int32_t)v.armour[k]; s->chassis[k] = (int32_t)v.chassis[k]; }
    return 0;
}

/* the car file the shell writes for the game: 0x1001d6a0 "addon\vehscn.vcf" (through the EXE table's +0x20 / +8),
 * and the hand-over block's +0x29 = "vehscn.vcf" (0x58d849, which 0x401000 copies to 0x58dcd0 for 0x485030) */
static void wr32le(uint8_t *p, uint32_t v);
static int form_parts(const shell *s, int box0[7], int spec[3]);
static void write_car(shell *s)
{
    /* no car read (a "vppt%2.2d.vcf" the CD does not have - the developers' list past mission 17): the port hands over
     * none and the mission's own car is played (ASSUMPTIONS.md) */
    if (!s->car) { s->vehicle[0] = 0; return; }
    /* the .VCF as read with its weapons (WEPN) and specials (SPEC) made again from the form's lines - 0x1001d6a0 writes
     * the weapons and specials of the car's lists. fidshell: each weapon in the car {its mount, its .GDF} in the order
     * of the mounts, each special on the SPCL. lines 0 - 2 {its number}; a chunk the car had is copied as it was when
     * the same part is still there. The SPEC chunks go where the first one was (else before the first EXIT), the WEPN
     * chunks where the first one was (else before the last EXIT); the front and back wheel sets' .WDF names into
     * VCFC +54 / +80 from the FR and RR tires (DONE has made each pair the same, 0x10007d70) */
    bwd2_chunk ch[64];
    int nch = bwd2_chunks(s->car, s->carlen, ch, 64);
    uint8_t *out = malloc(s->carlen + 64 * 40);
    if (!out) { s->vehicle[0] = 0; return; }
    size_t o = 0;
    if (nch < 0 || nch > 64) { memcpy(out, s->car, s->carlen); o = s->carlen; }
    else {
        int first_spec = -1, first_wepn = -1, nexit = 0, last_exit = -1, first_exit = -1;
        for (int i = 0; i < nch; i++) {
            if (!strcmp(ch[i].tag, "SPEC") && first_spec < 0) first_spec = i;
            if (!strcmp(ch[i].tag, "WEPN") && first_wepn < 0) first_wepn = i;
            if (!strcmp(ch[i].tag, "EXIT")) { if (first_exit < 0) first_exit = i; last_exit = i; nexit++; }
        }
        int spec_at = first_spec >= 0 ? first_spec : first_exit, wepn_at = first_wepn >= 0 ? first_wepn : last_exit;
        if (spec_at < 0) spec_at = nch;
        if (wepn_at < 0) wepn_at = nch;
        for (int i = 0; i <= nch; i++) {
            if (i == spec_at) {
                int box0[7], spec[3];
                form_parts(s, box0, spec);
                for (int k = 0; k < 3; k++) {
                    if (spec[k] < 0) continue;
                    uint32_t num = (uint32_t)atoi(s->part[spec[k]].code + 3);
                    memcpy(out + o, "SPEC", 4);
                    wr32le(out + o + 4, 12);
                    wr32le(out + o + 8, num);
                    o += 12;
                }
            }
            if (i == wepn_at) {
                for (int m = 0; m < 64; m++)
                    for (int p = 0; p < s->npart; p++) {
                        const trip_part *q = &s->part[p];
                        if (q->where != 1 || q->type < 6 || q->type > 11 || q->slot != m) continue;
                        int kept = 0;
                        for (int j = 0; j < nch && !kept; j++)
                            if (!strcmp(ch[j].tag, "WEPN") && ch[j].size >= 17 && bwd2_u32(ch[j].data) == (uint32_t)m) {
                                char g[14];
                                bwd2_name(g, ch[j].data + 4, 13);
                                if (!strcmp(g, q->code)) { memcpy(out + o, ch[j].data - 8, ch[j].size + 8); o += ch[j].size + 8; kept = 1; }
                            }
                        if (!kept) {
                            memcpy(out + o, "WEPN", 4);
                            wr32le(out + o + 4, 25);
                            wr32le(out + o + 8, (uint32_t)m);
                            memset(out + o + 12, 0, 13);
                            memcpy(out + o + 12, q->code, strlen(q->code) < 12 ? strlen(q->code) : 12);
                            o += 25;
                        }
                        break;
                    }
            }
            if (i == nch) break;
            if (!strcmp(ch[i].tag, "WEPN") || !strcmp(ch[i].tag, "SPEC")) continue;
            memcpy(out + o, ch[i].data - 8, ch[i].size + 8);
            if (!strcmp(ch[i].tag, "VCFC") && ch[i].size >= 93) {
                int box0[7], spec[3];
                form_parts(s, box0, spec);
                for (int k = 0; k < 2; k++) {
                    int pi = box0[k ? 5 : 3];
                    uint8_t *at = out + o + 8 + 54 + (k ? 2 : 0) * 13;
                    char cur[14];
                    bwd2_name(cur, at, 13);
                    if (pi >= 0 && strcmp(cur, s->part[pi].code)) {
                        memset(at, 0, 13);
                        memcpy(at, s->part[pi].code, strlen(s->part[pi].code) < 12 ? strlen(s->part[pi].code) : 12);
                    }
                }
            }
            o += ch[i].size + 8;
        }
        (void)nexit;
    }
    /* the written file is the car from now on (0xc01e reads vehscn.vcf back, the EXE table's +0x14) */
    free(s->car);
    s->car = out;
    s->carlen = o;
    s->npart = 0;
    if (i76fs_put(s->fs, "vehscn.vcf", out, o)) { s->vehicle[0] = 0; return; }
    snprintf(s->vehicle, sizeof s->vehicle, "vehscn.vcf");
}

/* the EXE table's +0x14 (0x489cf0): a car file into the car record */
static int load_car(shell *s, const char *name)
{
    size_t n = 0;
    uint8_t *d = i76fs_read(s->fs, name, &n);
    if (!d) {   /* 0x489cf0's message; the car record is left as it was */
        snprintf(s->note, sizeof s->note, "Error loading shell vehicle %s", name);
        return -1;
    }
    free(s->car);
    s->car = d;
    s->carlen = n;
    s->npart = 0;
    return 0;
}

/* ---- the field salvage screen's lists: 0x10066e98, 12 records of 0x20 bytes {id, lines, x0, x1, y0, y1, scroll
 * record, list}: 0 - 5 the car and van's ENGINES, SPECIALS, WEAPONS, WHEELS, BRAKES, SUSPENSIONS, 6 - 11 the field
 * salvage's; then the buttons ACCEPT SALVAGE 12 (0x10067018) and SAVE BOOKMARK 13 (0x10067038). A scroll record (6 -
 * 11; 0x10066d78 ...): +0 the first line shown, the up arrow {x0, x1, y0, y1} at +8, the down arrow at +0x1c ---- */
static const struct { short lines, x0, x1, y0, y1, scroll, up[4], dn[4]; } salv[14] = {
    { 3, 25, 172, 34, 85, 0, {0}, {0} },                     /* ENGINES */
    { 9, 25, 172, 103, 255, 0, {0}, {0} },                   /* SPECIALS */
    { 11, 173, 318, 51, 238, 0, {0}, {0} },                  /* WEAPONS */
    { 11, 320, 465, 50, 238, 0, {0}, {0} },                  /* WHEELS */
    { 5, 464, 613, 34, 118, 0, {0}, {0} },                   /* BRAKES */
    { 4, 469, 613, 136, 203, 0, {0}, {0} },                  /* SUSPENSIONS */
    { 2, 10, 154, 275, 338, 1, { 10, 28, 275, 291 }, { 10, 28, 326, 338 } },
    { 9, 167, 312, 275, 463, 1, { 167, 185, 275, 291 }, { 167, 185, 447, 463 } },
    { 5, 10, 154, 344, 457, 1, { 9, 28, 344, 360 }, { 9, 28, 441, 457 } },
    { 8, 325, 470, 275, 446, 1, { 325, 344, 275, 291 }, { 325, 344, 430, 446 } },
    { 4, 484, 629, 275, 377, 1, { 484, 501, 275, 291 }, { 484, 501, 361, 377 } },
    { 2, 484, 629, 378, 443, 1, { 483, 501, 378, 393 }, { 483, 501, 430, 443 } },
    { 0, 331, 471, 452, 467, 0, {0}, {0} },                  /* ACCEPT SALVAGE */
    { 0, 490, 631, 450, 469, 0, {0}, {0} },                  /* SAVE BOOKMARK */
};
/* which list a catalogue type goes to (0x10035d70): {in the car or van, field salvage} */
static int box_of(int type, int field)
{
    switch (type) {
    case 1: case 4: return field ? 10 : 4;           /* 0x10066d30 / 0x10066d70 */
    case 2: return field ? 6 : 0;                    /* 0x10066d20 / 0x10066d60 */
    case 3: return field ? 11 : 5;                   /* 0x10066d34 / 0x10066d74 */
    case 5: return field ? 9 : 3;                    /* 0x10066d2c / 0x10066d6c */
    case 6: case 7: case 8: case 9: case 10: case 11: return field ? 7 : 2;   /* 0x10066d28 / 0x10066d64 */
    case 12: case 13: return field ? 8 : 1;          /* 0x10066d24 / 0x10066d68 */
    }
    return -1;
}

/* 0x10034a30 with an order function: before the first entry it answers non-zero for, else at the end.
 * 0x100360a0 (the car and van lists): an entry not in the car - the car's parts stay first. 0x100360b0 / 0x1001bb40
 * (field salvage): the catalogue's number (+0x31, not kept by the port: all 0) not below, and the condition not
 * below the entry's */
static void box_add(shell *s, int b, int pi, int order)
{
    int k = 0, n = s->nbox[b];
    if (n >= 64) return;
    if (order == 1) while (k < n && s->part[s->box[b][k]].where == 1) k++;
    else if (order == 2) while (k < n && !(s->part[pi].cond >= s->part[s->box[b][k]].cond)) k++;
    else k = n;
    memmove(&s->box[b][k + 1], &s->box[b][k], (size_t)(n - k) * sizeof s->box[b][0]);
    s->box[b][k] = pi;
    s->nbox[b]++;
}

/* 0x10036100 -> 0x10035d70: the parts into the lists ("EMPTY" ones left out; an eleventh weapon goes to field
 * salvage). 0x1001cc10 would add the van's parts from user.rpr (not kept by the port) */
static void make_lists(shell *s)
{
    memset(s->nbox, 0, sizeof s->nbox);
    memset(s->scroll, 0, sizeof s->scroll);
    for (int i = 0; i < s->npart; i++) {
        trip_part *p = &s->part[i];
        if (!strcmp(p->name, "EMPTY")) continue;
        int b = box_of(p->type, p->where == 4);
        if (b == 2 && s->nbox[2] >= 11) { p->where = 4; b = 7; }
        if (b >= 0) box_add(s, b, i, p->where == 4 ? 2 : 1);
    }
    s->built = 1;
}

/* 0x100366d0: a list redrawn - its place from the picture, then each line: a condition bar under the name when the
 * part is not as new (0x1003dfe0: below a third of full DATABASE 33, below two thirds 34, else 35; frame 0x10092a40 /
 * 3c / 44, each rand() % 5 when the screen opened), and the name at (x0 + 2, y) in font 69 - in the car and van
 * lists prefixed "{ ", "| ", "} " (the font's (C), (V), (R)) for in the car, in the van, in repair. A scrolled list's
 * first line is one line down (under its arrow) and it shows `lines` entries from its scroll place */
static void draw_box(shell *s, int b)
{
    int lh = line_h(s), x = salv[b].x0 + 2, y = salv[b].y0 + 1;
    restore(s, salv[b].x0, salv[b].y0, salv[b].x1 - salv[b].x0 + 1, salv[b].y1 - salv[b].y0 + 1);
    int from = salv[b].scroll ? s->scroll[b] : 0, to = salv[b].scroll ? from + salv[b].lines : s->nbox[b];
    for (int k = from; k < s->nbox[b] && k < to; k++) {
        const trip_part *p = &s->part[s->box[b][k]];
        if (salv[b].scroll) y += lh;
        if (p->cond != p->full) {
            int which = p->cond < p->full / 3.0 ? 0 : p->full / 3.0 * 2.0 > p->cond ? 1 : 2;
            shp_draw(s->pix, s->bars[which], s->barlen[which], s->barframe[which], x, y);
        }
        char line[48];
        if (salv[b].scroll) snprintf(line, sizeof line, "%s", p->name);
        else snprintf(line, sizeof line, "%s%s", p->where == 1 ? "{ " : p->where == 2 ? "| " : p->where == 3 ? "} " : "", p->name);
        text(s, x, y, line);
        if (!salv[b].scroll) y += lh;
    }
}

static void draw_boxes(shell *s) { for (int b = 0; b < 12; b++) draw_box(s, b); }   /* 0x10036950 */

static int in_rect(int x, int y, const short r[4]) { return r[0] < x && x < r[1] && r[2] < y && y < r[3]; }   /* 0x10034d20 */

/* 0x10036980: the line of list b under (x, y) - -1 none, -3 scrolled up, -2 scrolled down */
static int box_line(shell *s, int b, int x, int y)
{
    int lh = line_h(s), dy = y - salv[b].y0;
    if (!salv[b].scroll) return dy / lh;
    if (in_rect(x, y, salv[b].up)) {
        if (--s->scroll[b] < 0) { s->scroll[b] = 0; return -1; }
        return -3;
    }
    if (in_rect(x, y, salv[b].dn)) {
        s->scroll[b]++;
        if (s->nbox[b] - s->scroll[b] < salv[b].lines) { s->scroll[b]--; return -1; }
        return -2;
    }
    if (salv[b].up[3] > y || salv[b].dn[2] < y) return -1;
    return s->scroll[b] + dy / lh - 1;
}

/* 0x10036a60(to, from, x, y): the part clicked in list `from` moves to list `to` - into field salvage (+0x10 = 4,
 * ordered) or out of it into the van (2, at the end); refused when `to` has no scroll and is full. 1: redraw */
static int box_move(shell *s, int to, int from, int x, int y)
{
    int k = box_line(s, from, x, y);
    if (k == -3 || k == -2) return 1;
    if (k == -1 || k >= s->nbox[from]) return 0;
    if (!salv[to].scroll && s->nbox[to] >= salv[to].lines) return 0;
    int pi = s->box[from][k];
    memmove(&s->box[from][k], &s->box[from][k + 1], (size_t)(s->nbox[from] - k - 1) * sizeof s->box[from][0]);
    s->nbox[from]--;
    trip_part *p = &s->part[pi];
    if (p->where == 4) { p->where = 2; box_add(s, to, pi, 0); }
    else { p->where = 4; box_add(s, to, pi, 2); }
    s->touched = 1;
    return 1;
}

/* ---- dialogs. 0x1000fe00 (yes / no): frame 11 of DATABASE 36 at (0x73, 0x82), shadows (0x79, 0x15e, 0x19a, 6) and
 * (0x20d, 0x88, 6, 0xdc), the caller's lines; a press in {254..303, 115..142} answers 1, in {313..357, 115..142} 0
 * (from the frame's corner); then the place (0x73, 0x82, 0x1ac, 0xee) from the picture and the screen's redraw
 * (0x10063790). 0x1000fb10 (a note): frame f at (0xb3, 0xc2), shadows (0xb9, 0x11e, 0x11a, 6) and (0x1cd, 0xc8, 6,
 * 0x5c), until a press inside its button; then (0xb3, 0xc2, 0x122, 0x6e) back ---- */
enum { MODAL_NONE, MODAL_LEAVE_SALVAGE, MODAL_LEAVE_FIELD, MODAL_HINT2, MODAL_FORM_NOTE, MODAL_OVERWRITE, MODAL_CHEAT };

static void yesno(shell *s, int kind, const char *const *lines, const short (*at)[2], int nlines)
{
    shp_draw(s->pix, s->dlg, s->dlglen, 0xb, 0x73, 0x82);
    fill(s, 0x79, 0x15e, 0x19a, 6, 0x0f);
    fill(s, 0x20d, 0x88, 6, 0xdc, 0x0f);
    for (int i = 0; i < nlines; i++) text(s, 0x73 + at[i][0], 0x82 + at[i][1], lines[i]);
    s->modal = kind;
    s->focus = -1;
}

/* 0x1000fb10(f, 0x77, 0x3d, 0x2a, 0x10): a note - frame f with its OK button */
static void note_box(shell *s, int kind, int f)
{
    shp_draw(s->pix, s->dlg, s->dlglen, f, 0xb3, 0xc2);
    fill(s, 0xb9, 0x11e, 0x11a, 6, 0x0f);
    fill(s, 0x1cd, 0xc8, 6, 0x5c, 0x0f);
    s->modal = kind;
    s->focus = -1;
}

static void screen_redraw(shell *s);

static int modal_frame(shell *s)
{
    if (s->state != 1) return -1;
    if (s->modal == MODAL_HINT2 || s->modal == MODAL_FORM_NOTE) {
        int cx = s->mx - 0xb3, cy = s->my - 0xc2;
        if (!(0x77 < cx && cx < 0x77 + 0x2a && 0x3d < cy && cy < 0x3d + 0x10)) return -1;
        restore(s, 0xb3, 0xc2, 0x122, 0x6e);
        s->modal = MODAL_NONE;
        screen_redraw(s);
        return 1;
    }
    static const short yes[4] = { 254, 303, 115, 142 }, no[4] = { 313, 357, 115, 142 };
    int cx = s->mx - 0x73, cy = s->my - 0x82, r = in_rect(cx, cy, yes) ? 1 : in_rect(cx, cy, no) ? 0 : -1;
    if (r < 0) return -1;
    restore(s, 0x73, 0x82, 0x1ac, 0xee);
    s->modal = MODAL_NONE;
    screen_redraw(s);
    return r;
}

/* ---- the screens ---- */

static void repair_form(shell *s);
static int trip_launch(shell *s);

/* 0x10034eb0 (message 0xc017): the field salvage screen - DATABASE 3, or 30 ("NO FIELD SALVAGE AVAILABLE") when the
 * mission to come is 5; the lists made once (0x10066d5c) and drawn. (The sounds 0x52, 0x4d, 0x49 - 0x4c, and after
 * mission 1 the spoken 0x49, are not played) */
static void salvage_screen(shell *s)
{
    s->screen = SHELL_SALVAGE;
    s->focus = -1;
    s->key_ptr = 0;
    s->mode = 2;                                        /* 0x10034ed7: the block's +0x20 */
    for (int i = 0; i < 3; i++) s->barframe[i] = crand(s) % 5;   /* 0x10092a40, 0x10092a3c, 0x10092a44 */
    int next = s->trip + (s->outcome == SHELL_WON);
    if (load_picture(s, next == 5 ? 0x1e : 3)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: the salvage picture does not load");
    if (!s->built) make_lists(s);
    draw_boxes(s);
}

/* 0x100352c0 with 0xc004 */
static int salvage_frame(shell *s)
{
    if (s->state != 1) return SHELL_RUN;
    int hit = -1;
    for (int b = 0; b < 14 && hit < 0; b++)
        if (salv[b].x0 < s->mx && s->mx < salv[b].x1 && salv[b].y0 < s->my && s->my < salv[b].y1) hit = b;   /* 0x10034cc0 */
    if (hit < 0) return SHELL_RUN;
    if (hit < 12) {
        static const int pair[12] = { 6, 8, 7, 9, 10, 11, 0, 2, 1, 3, 4, 5 };   /* the cases of 0x100357f0 */
        int to = pair[hit];
        if (box_move(s, to, hit, s->mx, s->my)) { draw_box(s, hit); draw_box(s, to); }
        return SHELL_RUN;
    }
    if (hit == 13) {   /* SAVE BOOKMARK: state 1 -> 0x1001ad30 (shell3; 0x1005c7b8 is left as it is) */
        save_bm_open(s, s->back_menu);
        return SHELL_RUN;
    }
    /* ACCEPT SALVAGE: after mission 1 with nothing moved, "Leave without taking salvage?" (0x10035830) first */
    if (s->trip == 1 && !s->touched && !s->from_bm) {   /* (0x1008e9f4: not after a bookmark) */
        static const char *const l[1] = { "Leave without taking salvage?" };
        static const short at[1][2] = { { 0x6d, 0x24 } };
        yesno(s, MODAL_LEAVE_SALVAGE, l, at, 1);
        return SHELL_RUN;
    }
    return -1;   /* go on (salvage_accept) */
}

/* 0x1003571d on: after mission 2 (won) the first time, the note frame 32 (0x1000fb10(0x20, 0x77, 0x3d, 0x2a, 0x10));
 * then 0xc00f, the build and repair form */
static void salvage_accept(shell *s)
{
    if (s->trip == 2 && s->outcome == SHELL_WON && !s->hint2) {
        s->hint2 = 1;
        note_box(s, MODAL_HINT2, 0x20);
        return;
    }
    repair_form(s);
}

/* 0x10003fe0 (message 0xc00f): the build and repair form - DATABASE 1 (2 is the melee's chassis form); its hot list
 * 0x1005c9c0 from 0x1005ca40: the six boxes (0 - 5), 6 (9..148, 451..468), FIELD SALVAGE 7, the vehicle's name 8,
 * DONE 9, SAVE BOOKMARK 11 (10 is the melee form's). Drawn by repair_draw (0x10006780, in part) */
static const short repair_hot[12][4] = {
    { 106, 263, 39, 156 }, { 106, 266, 165, 248 }, { 106, 266, 250, 266 }, { 106, 263, 274, 323 }, { 450, 616, 48, 263 },
    { 106, 265, 353, 436 }, { 9, 148, 451, 468 }, { 170, 309, 451, 468 }, { 309, 359, 20, 32 }, { 330, 469, 451, 468 },
    { 251, 266, 330, 348 }, { 490, 631, 450, 469 },
};

/* 0x10006780, in part: the PARTS box (0x1005ca40: 7 lines, x 106 .. 263, y 39 .. 156) and the SPCL. box (0x1005caa0:
 * 3 lines, y 274 .. 323) - their labels (0x1005c9c8 "Engine" .. "Tire RL", 0x1005ca00 "Special 1" .. 3) at (x0 - 0x4b,
 * y0 + 4 + line) in font 71 with the arrow (0x10010f10: DATABASE 36 frame 14 at (0xfe, y0 + 1 + line)), and their
 * parts (0x10006320: the place cleared, each part's condition bar and name at (x0 + 1, y0 + 2 + line) in font 69) -
 * the engine, suspension, brakes and the front and back wheels; the specials. Then the vehicle's name (VDFC's, the car
 * record's +0x14) at (0x52, 0x11) as 0x100043d0's case 8 draws it; (fidshell) the weapons' and droppers' boxes and the
 * repair order. Not rebuilt: the armour box (0x1001eec0), the weight (0x100065e0) and the picture of the car (0x100114d0) */
/* the form's PARTS list (0x1005c900): engine, suspension, brakes and the wheels FR, FL, RR, RL of the car (where 1);
 * the specials' (0x1005c910). -1: none */
static int form_parts(const shell *s, int box0[7], int spec[3])
{
    int ns = 0;
    for (int k = 0; k < 7; k++) box0[k] = -1;
    for (int k = 0; k < 3; k++) spec[k] = -1;
    for (int i = 0; i < s->npart; i++) {
        const trip_part *p = &s->part[i];
        if (p->where != 1) continue;
        if (p->type == 2 && box0[0] < 0) box0[0] = i;
        else if (p->type == 3 && box0[1] < 0) box0[1] = i;
        else if ((p->type == 4 || p->type == 1) && box0[2] < 0) box0[2] = i;
        else if (p->type == 5 && p->slot >= 0 && (p->slot < 2 || p->slot > 3)) box0[3 + (p->slot < 2 ? p->slot : p->slot - 2)] = i;
        /* fidshell: a special's line is its slot (the SPECIALS list's first three in the car, 0x10037910; the picker
         * 0x1000f0b0 puts one on a line) */
        else if ((p->type == 12 || p->type == 13) && p->slot >= 0 && p->slot < 3 && spec[p->slot] < 0) { spec[p->slot] = i; ns++; }
    }
    return ns;
}

static void repair_draw(shell *s)
{
    static const char *const parts_l[7] = { "Engine", "Suspension", "Brakes", "Tire FR", "Tire FL", "Tire RR", "Tire RL" };
    static const char *const spcl_l[3] = { "Special 1", "Special 2", "Special 3" };
    int lh = line_h(s), box0[7], spec[3];
    form_parts(s, box0, spec);
    restore(s, 106, 39, 263 - 106 - 0xe, 156 - 39 + 1);
    restore(s, 106, 274, 263 - 106 - 0xe, 323 - 274 + 1);
    for (int k = 0; k < 7; k++) {
        text_in(s, s->font71, s->font71len, 106 - 0x4b, 39 + 1 + 3 + k * lh, parts_l[k]);
        shp_draw(s->pix, s->dlg, s->dlglen, 0xe, 0xfe, 39 + 1 + k * lh);
        if (box0[k] >= 0) bar_at(s, &s->part[box0[k]], 107, 39 + 2 + k * lh);   /* carry: 0x10006320's bars */
        if (box0[k] >= 0) text(s, 107, 39 + 2 + k * lh, s->part[box0[k]].name);
    }
    for (int k = 0; k < 3; k++) {
        text_in(s, s->font71, s->font71len, 106 - 0x4b, 274 + 1 + 3 + k * lh, spcl_l[k]);
        shp_draw(s->pix, s->dlg, s->dlglen, 0xe, 0xfe, 274 + 1 + k * lh);
        if (spec[k] >= 0) bar_at(s, &s->part[spec[k]], 107, 274 + 2 + k * lh);   /* carry */
        if (spec[k] >= 0) text(s, 107, 274 + 2 + k * lh, s->part[spec[k]].name);
    }
    vcf_def v;
    if (s->car && !vcf_load(s->car, s->carlen, &v)) {
        size_t n = 0;
        uint8_t *d = i76fs_read(s->fs, v.vdf, &n);
        vdf_def vd;
        if (d && !vdf_load(d, n, &vd)) { text(s, 0x52, 0x11, vd.name); vdf_free(&vd); }
        free(d);
    }
    weapons_draw(s);        /* fidshell: 0x10006110, 0x10006320, 0x100063e0 */
    repair_order_draw(s);   /* carry: 0x100064a0 */
}

static void repair_form(shell *s)
{
    s->screen = SHELL_REPAIR;
    s->focus = -1;
    s->key_ptr = 0;
    if (load_picture(s, 1)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: entry 1 does not load");
    if (!s->rtime) s->rtime = shell_db_entry(s, 63, 0, &s->rtimelen);   /* fidshell: 0x10010fe0's 0x1005fb50 */
    s->ls_kind = 0;
    form_hardpoints(s);                                                 /* fidshell: 0x10005ca0 -> 0x10006c20 */
    repair_draw(s);
}

/* 0x100043d0 with 0xc004 (the T.R.I.P.'s buttons) */
static int repair_frame(shell *s)
{
    if (s->ls_kind) return ls_frame(s);          /* fidshell: the scrolled pickers (0x1000dc30) */
    if (s->pick == 3) return specials_frame(s);  /* fidshell: 0x1000f0b0 */
    if (s->pick) return pick_frame(s);   /* carry: the pickers' own loop (0x1000d4c0, 0x1000da90) */
    if (s->state != 1) return SHELL_RUN;
    int hit = -1;
    /* the hot list 0x1005c9c0 (0x10034cc0: the first record with x0 < x < x1, y0 < y < y1): records 0 - 9 and SAVE
     * BOOKMARK 11, less the vehicle's name 8 in a T.R.I.P. (0x10005d52); fidshell: the weapons box's y1 and the
     * droppers' box as 0x10005ca0 makes them */
    for (int b = 0; b < 12 && hit < 0; b++) {
        int y0 = repair_hot[b][2], y1 = repair_hot[b][3];
        if (b == 1) y1 = wbox_y1(s);
        if (b == 2) { y0 = wbox_y1(s); y1 = dbox_y1(s); }
        if (b != 10 && b != 8 && repair_hot[b][0] < s->mx && s->mx < repair_hot[b][1] && y0 < s->my && s->my < y1) hit = b;
    }
    switch (hit) {
    case 7: salvage_screen(s); return SHELL_RUN;   /* FIELD SALVAGE: 0x10018840, 0xc017 */
    case 11: save_bm_open(s, 1); return SHELL_RUN;   /* 0x10005a29: 0x1005c7b8 = 1, state 1 (shell3) */
    case 9: break;
    case -1: return SHELL_RUN;
    case 0:   /* carry: 0x1000eb00 - right of x1 - 12, the line's picker */
        if (s->mx > repair_hot[0][1] - 12) parts_picker(s, (s->my - repair_hot[0][2]) / line_h(s));
        return SHELL_RUN;
    case 4:   /* carry: SELECT REPAIRS (481 < x < 605, 240 < y < 259: 0x1000e7d0); fidshell: the list's own presses (0x10007040) */
        if (481 < s->mx && s->mx < 605 && 240 < s->my && s->my < 259) repair_picker(s);
        else if (repair_order_press(s)) repair_order_draw(s);
        return SHELL_RUN;
    case 1: case 2: case 3: form_press(s, hit); return SHELL_RUN;   /* fidshell: 0x100043d0's cases 1 - 3 */
    case 6: return SHELL_RUN;                                         /* case 6: nothing (0x10005a38) */
    default: snprintf(s->note, sizeof s->note, "the build and repair form's fields (0x100043d0) are not in the port yet"); return SHELL_RUN;
    }
    /* DONE: 0x10007d70 - an engine (else the note "CAN'T GET VERY FAR WITHOUT AN ENGINE", frame 21), a suspension
     * (22), brakes (23), both front wheels and both back ones ("LESS THAN FOUR WHEELS IS BAD", 24), each pair the same
     * ("GOTTA HAVE THE SAME SIZE WHEEL ON AN AXLE", 27); its turret checks (26, 28: fidshell, turret_note). Then after
     * mission 1 "Groove, anything still in 'Field Salvage' gotta be left behind. You okay with that?" (0x10005b10) */
    int box0[7], spec[3], f = 0;
    form_parts(s, box0, spec);
    if (box0[0] < 0) f = 0x15;
    else if (box0[1] < 0) f = 0x16;
    else if (box0[2] < 0) f = 0x17;
    else if (box0[3] < 0 || box0[4] < 0) f = 0x18;
    else if (strcmp(s->part[box0[3]].name, s->part[box0[4]].name)) f = 0x1b;
    else if (box0[5] < 0 || box0[6] < 0) f = 0x18;
    else if (strcmp(s->part[box0[5]].name, s->part[box0[6]].name)) f = 0x1b;
    if (!f) f = turret_note(s);   /* fidshell: 26 / 28 */
    if (f) { note_box(s, MODAL_FORM_NOTE, f); return SHELL_RUN; }
    if (s->trip == 1 && !s->from_bm) {   /* (0x1008e9f4: not after a bookmark) */
        static const char *const l[3] = { "Groove, anything still in 'Field", "Salvage' gotta be left behind. You", "okay with that?" };
        static const short at[3][2] = { { 0x6e, 0x32 }, { 0x64, 0x46 }, { 0x96, 0x5a } };
        yesno(s, MODAL_LEAVE_FIELD, l, at, 3);
        return SHELL_RUN;
    }
    return trip_launch(s);
}

/* DONE's ending (0x100058f1): "reconfig.spc" saved (0x1002bc70 - not kept), after mission 3 "trip4.spc" too, the car
 * written (0x1001d6a0 / 0x1001de30), the block's car = "vehscn.vcf", 0xc010: the launch */
static int trip_launch(shell *s)
{
    car_rows(s);          /* carry: the installed engine, suspension and brakes into the .VCF */
    vsf_write_shell(s);   /* carry: addon\vehscn.vsf (0x1001de30) */
    van_keep(s);          /* carry: user.rpr (0x1001c7a0) */
    write_car(s);
    if (s->trip == 3) {
        free(s->trip4);
        s->trip4 = s->car ? malloc(s->carlen) : NULL;
        if (s->trip4) { memcpy(s->trip4, s->car, s->carlen); s->trip4len = s->carlen; }
        trip4_write(s);                              /* shell3: "trip4.spc" as a file (0x1002bc70) */
    }
    s->built = 0;
    return launch(s);
}

/* 0x10033c60 (message 0xc015): with the salvage option off DATABASE 29 ("SALVAGE AND REPAIR IS NOT AVAILABLE WITH THE
 * SALVAGE MANAGEMENT OPTION OFF"), else 31 ("YOU ARE UNCONCIOUS", before mission 13); buttons NEXT MISSION
 * {182..296, 273..291} and SAVE BOOKMARK {308..447, 273..291} (0x10066bf0 / 0x10066c04) */
static void notice_screen(shell *s)
{
    s->screen = SHELL_NOTICE;
    s->focus = -1;
    s->key_ptr = 0;
    if (load_picture(s, s->salvage_off ? 0x1d : 0x1f)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: the notice does not load");
}

/* 0x10034460 with 0xc004 */
static int notice_frame(shell *s)
{
    static const short next[4] = { 182, 296, 273, 291 }, bm[4] = { 308, 447, 273, 291 };
    if (s->state != 1) return SHELL_RUN;
    if (in_rect(s->mx, s->my, bm)) { save_bm_open(s, 1); return SHELL_RUN; }   /* 0x1003477c: 0x1005c7b8 = 1, state 1 (shell3) */
    if (!in_rect(s->mx, s->my, next)) return SHELL_RUN;
    /* NEXT MISSION: with salvage off, or after any mission but 12, the next mission's own car "vppt%2.2d.vcf" (the
     * mission to come: +1 when won) is loaded; after 12 the car as it is (user.rpr, the van, is not kept) */
    if (s->salvage_off || s->trip != 12) {
        char name[32];
        snprintf(name, sizeof name, "vppt%02d.vcf", s->trip + (s->outcome == SHELL_WON));
        if (!load_car(s, name)) car_parts(s);   /* carry: its parts as new (the catalogue's full conditions) */
    } else van_keep(s);                         /* carry: after mission 12, user.rpr from the lists */
    vsf_write_shell(s);                         /* carry: addon\vehscn.vsf */
    write_car(s);
    s->built = 0;
    plyr_write(s);                                     /* shell3: 0x10034460 -> 0x10039f30 */
    return launch(s);
}

/* the dialogs' redraw (0x10063790): the salvage screen's lists (0x10036950), the form's name */
static void screen_redraw(shell *s)
{
    if (s->screen == SHELL_SALVAGE) draw_boxes(s);
    else if (s->screen == SHELL_REPAIR) repair_draw(s);
    else if (s->screen == SHELL_PLAY_OPTIONS || s->screen == SHELL_OPTIONS || s->screen == SHELL_EXIT_ASK) dlg_draw(s);   /* shell3 */
}

/* 0x10020d30 (message 0xc01e): between T.R.I.P. missions. The car is read back from vehscn.vcf (the EXE table's
 * +0x14); the mission to come is the last one + 1 when it was won; 17 -> 0xc00d (the car choice before the last
 * mission, 0x100337c0: not in the port - it launches with the car as it is); salvage off or 13 to come -> 0xc015;
 * else vehscn.vsf (the car's damage, the table's +0x18 - the port's game writes none) and 0xc017 */
static int between_missions(shell *s)
{
    int next = s->trip + (s->outcome == SHELL_WON);
    s->built = 0;
    s->touched = 0;
    car_parts(s);
    if (next == 17) { car_choice(s); return SHELL_RUN; }   /* carry: 0xc00d (0x100337c0) */
    if (s->salvage_off || next == 13) { notice_screen(s); return SHELL_RUN; }
    vsf_read_shell(s);   /* carry: the table's +0x18 (vehscn.vsf) and 0x10020fb0 */
    van_add(s);          /* carry: user.rpr (0x1001cc10 from 0x10036100) */
    salvage_screen(s);
    return SHELL_RUN;
}

/* ==== carry: the car carried from one T.R.I.P. mission to the next - its parts' conditions (vehscn.vsf, vsf.h), the
 * mission's field salvage (vehscn.vsf's SALV), the van and the repair order (user.rpr, kept in memory), installing
 * parts and choosing repairs on the build and repair form. docs/DECOMP.md "The car carried between T.R.I.P.
 * missions" ==== */

static int chunk_u32(const uint8_t *d, size_t n, const char *tag, size_t off, int dflt)
{
    bwd2_chunk ch[16];
    int nc = d ? bwd2_chunks(d, n, ch, 16) : -1;
    if (nc < 1) return dflt;
    const bwd2_chunk *c = bwd2_find(ch, nc > 16 ? 16 : nc, tag, 0);
    return c && c->size >= off + 4 ? (int)bwd2_u32(c->data + off) : dflt;
}

/* the catalogue record of a code (0x4892e0's records, found by their +0x3b as 0x1001fe10 does): its name, type and
 * full condition (+0x4c) as car_parts gives them. -1: none */
static int cat_info(shell *s, const char *code, char *name, size_t nn, int *type, int *full)
{
    const char *dot = strrchr(code, '.');
    size_t n = 0;
    if (dot && (!strcmp(dot, ".gdf") || !strcmp(dot, ".wdf"))) {
        uint8_t *d = i76fs_read(s->fs, code, &n);
        int r = -1;
        if (d && dot[1] == 'g') {
            gdf_def g;
            int tu;
            if (!gdf_load(d, n, &g)) { snprintf(name, nn, "%s", g.name); gdf_kind(&g, type, &tu); *full = chunk_u32(d, n, "GDFC", 0x30, 0); r = 0; }
        } else if (d) {
            wdf_def w;
            memset(&w, 0, sizeof w);
            if (!wdf_load(d, n, &w)) { snprintf(name, nn, "%s", w.name); *type = 5; *full = chunk_u32(d, n, "WDFC", 0x28, 0); r = 0; wdf_free(&w); }
        }
        free(d);
        return r;
    }
    int k = atoi(code + 3);
    if (!strncmp(code, "spc", 3)) {
        if (k < 1 || k > 9) return -1;
        snprintf(name, nn, "%s", special_name[k]);
        *type = 13;
        *full = 0;
        return 0;
    }
    int t = !strncmp(code, "eng", 3) ? 2 : !strncmp(code, "sus", 3) ? 3 : !strncmp(code, "bra", 3) ? 4 : 0;
    if (!t || k < 1) return -1;
    uint8_t *d = i76fs_read(s->fs, "compnent.cdf", &n);
    cdf_def c;
    int ok = d && !cdf_load(d, n, &c);
    free(d);
    if (!ok) return -1;
    const cdf_part *row = t == 2 ? (k <= c.nengine ? &c.engine[k - 1] : NULL)
                        : t == 3 ? (k <= c.nsuspension ? &c.suspension[k - 1] : NULL) : (k <= c.nbrakes ? &c.brakes[k - 1] : NULL);
    if (!row) return -1;
    snprintf(name, nn, "%s", row->name);
    *type = t;
    *full = (int)row->w0;
    return 0;
}

/* 0x1001fe10(where, code, condition, kind): a node at the end of the part list with the catalogue record of that code.
 * Field salvage (4): the condition given, or with -1 and kind 1 (the mission's .FSI) rand() % 100 - below 5 whole,
 * below 30 three quarters, below 50 a quarter, else half; else whole. The van (2): whole */
static void part_new(shell *s, int where, const char *code, int cond, int kind)
{
    char name[32];
    int type = 0, full = 0;
    if (s->npart >= 64 || cat_info(s, code, name, sizeof name, &type, &full)) return;
    trip_part *p = &s->part[s->npart++];
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%.30s", name);
    snprintf(p->code, sizeof p->code, "%s", code);
    p->type = type;
    p->full = full;
    p->where = where;
    p->slot = -1;
    p->cond = full;
    if (where == 4 && cond != -1) p->cond = cond;
    else if (where == 4 && kind == 1) {
        int r = crand(s) % 100;
        p->cond = r < 5 ? full : r < 30 ? full * 3 / 4 : r < 50 ? full / 4 : full / 2;
    }
}

/* the car's parts in its record's order: wheels (FR, FL, then MR, ML when there are six, BR, BL), weapons */
static int car_wheels(const shell *s, int idx[6])
{
    int n = 0;
    for (int i = 0; i < s->npart && n < 6; i++)
        if (s->part[i].where == 1 && s->part[i].type == 5 && s->part[i].slot >= 0) idx[n++] = i;
    return n;
}
static int car_first(const shell *s, int type)
{
    for (int i = 0; i < s->npart; i++)
        if (s->part[i].where == 1 && (s->part[i].type == type || (type == 4 && s->part[i].type == 1))) return i;
    return -1;
}
/* fidshell: a weapon's slot is its mount (the hardpoint it is on, the car record's +0x784) */
static int weapon_mount(const shell *s, int slot) { (void)s; return slot; }

/* between missions: the table's +0x18 (0x48b420) reads vehscn.vsf - its SALV records through 0x1001fdf0 as field
 * salvage (0x1001fe10(4, ...)) - and 0x10020fb0 puts its values on the car's parts: the engine (type 2), brakes (4),
 * suspension (3), the wheels in the record's order (+0xc, +0x10; then +0x14 .. +0x20 with six, +0x1c / +0x20 with
 * four) and each weapon the condition of the WPST with its mount; armour and chassis (+0x118 / +0x128) into
 * 0x1008ba68 / 0x1008ba50 */
static void vsf_read_shell(shell *s)
{
    size_t n = 0;
    uint8_t *d = i76fs_read(s->fs, "vehscn.vsf", &n);
    vsf_state v;
    if (!d || !n || vsf_parse(d, n, &v)) { free(d); return; }
    free(d);
    for (int k = 0; k < v.nsalv; k++) part_new(s, 4, v.salv[k].name, v.salv[k].cond, v.salv[k].kind);
    memcpy(s->armour, v.armour, sizeof s->armour);
    memcpy(s->chassis, v.chassis, sizeof s->chassis);
    memcpy(s->spec_b, v.spec, 3);
    int i;
    if ((i = car_first(s, 2)) >= 0) s->part[i].cond = v.engine;
    if ((i = car_first(s, 4)) >= 0) s->part[i].cond = v.brakes;
    if ((i = car_first(s, 3)) >= 0) s->part[i].cond = v.suspension;
    int w[6], nw = car_wheels(s, w);
    static const int six[6] = { 0, 1, 2, 3, 4, 5 }, four[4] = { 0, 1, 4, 5 };
    for (int k = 0; k < nw; k++) s->part[w[k]].cond = v.wheel[nw > 4 ? six[k] : four[k < 4 ? k : 3]];
    for (int p = 0; p < s->npart; p++) {
        if (s->part[p].where != 1 || s->part[p].type < 6 || s->part[p].type > 11) continue;
        int m = weapon_mount(s, s->part[p].slot);
        for (int k = 0; k < v.nweap; k++)
            if (v.weap[k].mount == m) { s->part[p].cond = v.weap[k].cond; break; }
    }
}

/* 0x10021370 then the table's +0x1c (0x48b540 -> 0x48b700 -> 0x487c90): the car's parts' conditions back into the
 * record and out as "addon\vehscn.vsf" - VCST's armour and chassis both from +0x118 (the armour), velocity and height
 * 0, each weapon {mount, condition, -1} */
static void vsf_write_shell(shell *s)
{
    vsf_state v;
    memset(&v, 0, sizeof v);
    snprintf(v.car, sizeof v.car, "vehscn.vcf");
    memcpy(v.armour, s->armour, sizeof v.armour);
    memcpy(v.chassis, s->armour, sizeof v.chassis);
    memcpy(v.spec, s->spec_b, 3);
    int i;
    if ((i = car_first(s, 2)) >= 0) v.engine = s->part[i].cond;
    if ((i = car_first(s, 4)) >= 0) v.brakes = s->part[i].cond;
    if ((i = car_first(s, 3)) >= 0) v.suspension = s->part[i].cond;
    int w[6], nw = car_wheels(s, w);
    static const int six[6] = { 0, 1, 2, 3, 4, 5 }, four[4] = { 0, 1, 4, 5 };
    for (int k = 0; k < nw; k++) v.wheel[nw > 4 ? six[k] : four[k < 4 ? k : 3]] = s->part[w[k]].cond;
    for (int p = 0; p < s->npart && v.nweap < VSF_WEAPONS; p++) {
        if (s->part[p].where != 1 || s->part[p].type < 6 || s->part[p].type > 11 || s->part[p].slot < 0) continue;
        v.weap[v.nweap].mount = weapon_mount(s, s->part[p].slot);
        v.weap[v.nweap].cond = s->part[p].cond;
        v.weap[v.nweap].ammo = -1;
        v.nweap++;
    }
    size_t n = 0;
    uint8_t *d = vsf_build(&v, 1, 0, &n);
    if (!d || i76fs_put(s->fs, "vehscn.vsf", d, n)) snprintf(s->note, sizeof s->note, "vehscn.vsf cannot be made");
    free(d);
}

/* user.rpr (0x1001c7a0 at DONE / NEXT MISSION after mission 12): the parts in repair (3), then the van's (2) */
static void van_keep(shell *s)
{
    s->nvan = 0;
    for (int pass = 3; pass >= 2; pass--)
        for (int i = 0; i < s->npart && s->nvan < 64; i++)
            if (s->part[i].where == pass) s->van[s->nvan++] = s->part[i];
}

/* user.rpr read (0x1001cc10): after a won mission the parts in repair come back whole (+0xc = the record's +0x4c) and
 * in the van (+0x10 = 2) */
static void van_add(shell *s)
{
    for (int i = 0; i < s->nvan && s->npart < 64; i++) {
        trip_part *p = &s->part[s->npart++];
        *p = s->van[i];
        if (p->where == 3 && s->outcome == SHELL_WON) { p->cond = p->full; p->where = 2; }
    }
}

/* the .VCF's engine, suspension and brakes rows (VCFC +42, +46, +50) from the parts in the car - what the port can
 * change of the file the original writes whole from the record (0x1001d6a0 -> 0x487d60) */
static void car_rows(shell *s)
{
    bwd2_chunk ch[64];
    int nch = s->car ? bwd2_chunks(s->car, s->carlen, ch, 64) : -1;
    const bwd2_chunk *c = nch > 0 ? bwd2_find(ch, nch > 64 ? 64 : nch, "VCFC", 0) : NULL;
    if (!c || c->size < 54) return;
    uint8_t *at = s->car + (c->data - s->car);
    static const struct { int type; size_t off; } rows[3] = { { 2, 42 }, { 3, 46 }, { 4, 50 } };
    for (int k = 0; k < 3; k++) {
        int i = car_first(s, rows[k].type), r = i >= 0 && strlen(s->part[i].code) > 3 ? atoi(s->part[i].code + 3) : 0;
        if (r > 0) { at[rows[k].off] = (uint8_t)(r - 1); at[rows[k].off + 1] = at[rows[k].off + 2] = at[rows[k].off + 3] = 0; }
    }
}

/* ---- the form's parts picker: 0x1000eb00 (a press in the PARTS box right of x1 - 12): line 0 the engines (DATABASE
 * 36 frame 0, the salvage screen's ENGINES list), 1 the suspensions (frame 1, SUSPENSIONS), 2 the brakes (frame 2,
 * BRAKES); 3 - 6 the tires (0x10007930: frame 10's scrolled list, not rebuilt). 0x1000d6d0 draws it at (0xea,
 * 240 - h / 2), 172 x h (0x1005f8c8: 136, 136, 152) with shadows (x + 6, y + h, w, 6) and (x + w, y + 6, 6, h) in
 * colour 15, each entry's bar and "{ %s" / "| %s" / "} %s" at (x + list x0 + 3, y + list y0 + 1 + line x 0x1006af60)
 * in font 69; its two hot records {x0, x1, y0, y1} from the corner: the list and CANCEL (0x1005f828 / 38, 0x1005f8a8 /
 * b8, 0x1005f888 / 98) ---- */
static const short pk_h[3] = { 136, 136, 152 };
static const short pk_hot[3][2][4] = { { { 13, 158, 29, 96 }, { 88, 158, 110, 125 } }, { { 13, 158, 29, 97 }, { 89, 158, 111, 124 } },
                                       { { 9, 158, 29, 112 }, { 90, 158, 125, 138 } } };
static const int pk_box[3] = { 0, 5, 4 };

static void bar_at(shell *s, const trip_part *p, int x, int y)   /* 0x10036600 */
{
    if (p->cond == p->full) return;
    int which = p->cond < p->full / 3.0 ? 0 : p->full / 3.0 * 2.0 > p->cond ? 1 : 2;
    shp_draw(s->pix, s->bars[which], s->barlen[which], s->barframe[which], x, y);
}
static void part_line(shell *s, const trip_part *p, int x, int y)
{
    char line[48];
    bar_at(s, p, x, y);
    snprintf(line, sizeof line, "%s%s", p->where == 1 ? "{ " : p->where == 2 ? "| " : p->where == 3 ? "} " : "", p->name);
    text(s, x, y, line);
}

static void pick_draw(shell *s)
{
    int f = s->pick_frame, x = s->pick_x, y = s->pick_y, w = s->pick_w, h = s->pick_h, b = s->pick_box, lh = line_h(s);
    fill(s, x + 6, y + h, w, 6, 0x0f);
    fill(s, x + w, y + 6, 6, h, 0x0f);
    shp_draw(s->pix, s->dlg, s->dlglen, f, x, y);
    for (int k = 0; k < s->nbox[b]; k++) part_line(s, &s->part[s->box[b][k]], x + pk_hot[f][0][0] + 3, y + pk_hot[f][0][2] + 1 + k * lh);
}

static void parts_picker(shell *s, int line)
{
    if (line > 6) return;
    if (line > 2) { ls_open(s, 1, line); return; }   /* fidshell: 0x10007930 (LS_TIRES) */
    if (!s->built) make_lists(s);
    s->pick = 1;
    s->pick_frame = line;
    s->pick_line = line;
    s->pick_box = pk_box[line];
    s->pick_w = 0xac;
    s->pick_h = pk_h[line];
    s->pick_x = 0xea;
    s->pick_y = 240 - pk_h[line] / 2;
    pick_draw(s);
}

static void pick_close(shell *s)
{
    restore(s, s->pick_x, s->pick_y, s->pick_w + 10 + (s->pick == 2 ? 2 : 0), s->pick_h + 10 + (s->pick == 2 ? 2 : 0));
    s->pick = 0;
    repair_draw(s);
}

/* ---- SELECT REPAIRS (0x1000e7d0): DATABASE 36 frame 6 (608 x 288) at (16, 96), shadows (x + 12, y + h, w, 12) and
 * (x + w, y + 12, 12, h); the six car and van lists (the hot records 0x1005f908 .. 0x1005f980 {id, x0, x1, y0, y1,
 * list}: ENGINES, SPECIALS, WEAPONS, WHEELS, BRAKES, SUSPENSIONS) each line with its bar and "{ %s" ... at (x + x0 + 3,
 * y + y0 + 2) (0x1000e640); DONE 6 and CANCEL 7. A press (0x1000da90, strict bounds from the corner): a list's line
 * (0x1000ed10) - a part whose condition is not full goes into repair (+0x10 = 3, its old place kept at +0x18) unless
 * the repair time would pass 32 (0x1006b328; a part's time is its kind's weight 0x1005cbc0 times 3 below a third of
 * full, 2 below two thirds, else 1: 0x10008190); a part in repair goes back where it was (or to the van). DONE: the
 * repair order is the parts in repair (0x10006f50 takes them off the car's PARTS list); CANCEL puts every clicked part
 * back (+0x18) ---- */
static const short rp_hot[8][4] = { { 10, 156, 31, 81 }, { 10, 156, 99, 251 }, { 157, 303, 49, 234 }, { 305, 451, 49, 234 },
                                    { 448, 597, 31, 115 }, { 451, 597, 134, 200 }, { 298, 438, 262, 278 }, { 459, 598, 262, 278 } };
static const int rp_weight[14] = { 0, 1, 4, 3, 2, 1, 2, 2, 2, 1, 1, 2, 5, 5 };   /* 0x1005cbc0 */

static int repair_cost(const trip_part *p)
{
    int k = p->cond < p->full * 0.3333333333333333 ? 3 : p->full * 0.3333333333333333 * 2.0 > p->cond ? 2 : 1;
    return k * (p->type >= 0 && p->type < 14 ? rp_weight[p->type] : 0);
}
static int repair_time(const shell *s)   /* 0x10008190: the parts in repair */
{
    int t = 0;
    for (int i = 0; i < s->npart; i++) if (s->part[i].where == 3) t += repair_cost(&s->part[i]);
    return t;
}

static void rp_draw(shell *s)
{
    int x = s->pick_x, y = s->pick_y, lh = line_h(s);
    fill(s, x + 12, y + s->pick_h, s->pick_w, 12, 0x0f);
    fill(s, x + s->pick_w, y + 12, 12, s->pick_h, 0x0f);
    shp_draw(s->pix, s->dlg, s->dlglen, 6, x, y);
    for (int b = 0; b < 6; b++)
        for (int k = 0; k < s->nbox[b]; k++) {
            int ty = y + rp_hot[b][2] + 2 + k * lh;
            if (ty + lh > y + rp_hot[b][3]) break;
            part_line(s, &s->part[s->box[b][k]], x + rp_hot[b][0] + 3, ty);
        }
}

static void repair_picker(shell *s)
{
    if (!s->built) make_lists(s);
    s->pick = 2;
    s->pick_x = 16;
    s->pick_y = 96;
    s->pick_w = 608;
    s->pick_h = 288;
    for (int i = 0; i < 64; i++) s->rep_was[i] = -1;
    rp_draw(s);
}

static int pick_frame(shell *s)
{
    if (s->state != 1) return SHELL_RUN;
    int x = s->mx - s->pick_x, y = s->my - s->pick_y, lh = line_h(s);
    if (s->pick == 1) {   /* 0x1000d4c0 */
        const short (*hot)[4] = pk_hot[s->pick_frame];
        if (in_rect(x, y, hot[1])) { pick_close(s); return SHELL_RUN; }
        if (!in_rect(x, y, hot[0])) return SHELL_RUN;
        int line = (y - hot[0][2]) / lh, b = s->pick_box;
        if (line >= s->nbox[b]) return SHELL_RUN;
        int box0[7], spec[3];
        form_parts(s, box0, spec);
        if (box0[s->pick_line] >= 0) s->part[box0[s->pick_line]].where = 2;   /* the PARTS line's part to the van */
        s->part[s->box[b][line]].where = 1;                                    /* the one picked into the car */
        pick_close(s);
        return SHELL_RUN;
    }
    int hit = -1;
    for (int k = 0; k < 8 && hit < 0; k++) if (in_rect(x, y, rp_hot[k])) hit = k;
    if (hit < 0) return SHELL_RUN;
    if (hit == 6 || hit == 7) {
        if (hit == 7)
            for (int i = 0; i < s->npart; i++) if (s->rep_was[i] >= 0) s->part[i].where = s->rep_was[i];
        pick_close(s);
        return SHELL_RUN;
    }
    int line = (y - rp_hot[hit][2]) / lh;
    if (line < 0 || line >= s->nbox[hit]) return SHELL_RUN;
    int pi = s->box[hit][line];
    trip_part *p = &s->part[pi];
    if (p->cond == p->full) return SHELL_RUN;
    if (p->where == 3) p->where = s->rep_was[pi] >= 0 ? s->rep_was[pi] : 2;
    else {
        int t = repair_time(s);
        if (t >= 32 || t + repair_cost(p) > 32) return SHELL_RUN;   /* 0x10008140: a sound only */
        s->rep_was[pi] = p->where;
        p->where = 3;
        p->seq = ++s->seq_next;   /* fidshell: appended to the repair order (0x1000ed10 -> 0x10034a30 at the end) */
    }
    rp_draw(s);
    return SHELL_RUN;
}

/* the REPAIR ORDER box (0x100064a0 with 0x1005cac0: x 450 .. 616, y 48 .. 263): its place from the picture, then from
 * the scroll place (0x1006b0f8) at most ten parts of the repair order, each its bar and name at (x0 + 1, y0 + line + 2
 * + k x line). fidshell: the order is the order they went in (0x1005c904); the REPAIR TIME bar 0x10010e70 - the
 * repair times (0x10008190's weights x 3 / 2 / 1 by thirds of full) of the lines shown, at most 32, halved: that frame
 * of DATABASE 63 (0x1005fb50, loaded by the form's start 0x10010fe0) at (0x26a, 0x30) */
static void repair_order_draw(shell *s)
{
    int lh = line_h(s), ro[64], n = repair_order(s, ro), t = 0, y = 48 + lh + 2;
    restore(s, 450, 48, 616 - 450 + 1, 263 - 48 + 1);
    for (int k = s->ro_scroll; k < n && k < s->ro_scroll + 10; k++, y += lh) {
        const trip_part *p = &s->part[ro[k]];
        t += repair_cost(p);
        bar_at(s, p, 451, y);
        text(s, 451, y, p->name);
    }
    if (t > 32) t = 32;
    if (s->rtime) shp_draw(s->pix, s->rtime, s->rtimelen, t >> 1, 0x26a, 0x30);
}

/* ==== fidshell: the rest of the build and repair form (0xc00f) ====
 * 0x10006c20 (from the form's start 0x10005ca0): the weapons box's lines from the car record's hardpoints (+0x864 the
 * count, +0x868 12-byte records {mount, side, type} that I76.EXE's 0x489cf0 fills from the .VDF's HLOC in order): type
 * 1 or 3 "#n Top", 2 or 5 with side 1 "#n Fwd" / side 2 "#n Rear" (another side: no line), 4 "#n Dropper" ("#%d %s",
 * a count per label); the lines are Fwd's, Top's, Rear's (their mounts in that order at 0x1006b2a8), the droppers
 * another box under them. 0x10005ca0 makes the weapons box's y1 (0x1005ca74) 165 + lines x line height and the
 * droppers' box (0x1005ca80) that .. + droppers x line height */
static void form_hardpoints(shell *s)
{
    s->nwl = s->ndl = 0;
    for (int i = 0; i < 16; i++) s->hp_type[i] = 0;
    vcf_def v;
    vdf_def vd;
    size_t n = 0;
    if (!s->car || vcf_load(s->car, s->carlen, &v)) return;
    uint8_t *d = i76fs_read(s->fs, v.vdf, &n);
    if (!d || vdf_load(d, n, &vd)) { free(d); return; }
    free(d);
    int fm[8], tm[8], rm[8], nf = 0, nt = 0, nr = 0;
    for (int h = 0; h < vd.nhard && h < 16; h++) {
        int type = (int)vd.hard[h].type, side = (int)vd.hard[h].w1, m = (int)vd.hard[h].mount;
        s->hp_type[h] = type;
        if ((type == 1 || type == 3) && nt < 8) tm[nt++] = m;
        else if ((type == 2 || type == 5) && side == 1 && nf < 8) fm[nf++] = m;
        else if ((type == 2 || type == 5) && side == 2 && nr < 8) rm[nr++] = m;
        else if (type == 4 && s->ndl < 8) {
            snprintf(s->dl_label[s->ndl], sizeof s->dl_label[0], "#%d %s", s->ndl + 1, "Dropper");
            s->dl_mount[s->ndl++] = m;
        }
    }
    vdf_free(&vd);
    for (int k = 0; k < nf && s->nwl < 8; k++, s->nwl++) { s->wl_mount[s->nwl] = fm[k]; snprintf(s->wl_label[s->nwl], sizeof s->wl_label[0], "#%d %s", k + 1, "Fwd"); }
    for (int k = 0; k < nt && s->nwl < 8; k++, s->nwl++) { s->wl_mount[s->nwl] = tm[k]; snprintf(s->wl_label[s->nwl], sizeof s->wl_label[0], "#%d %s", k + 1, "Top"); }
    for (int k = 0; k < nr && s->nwl < 8; k++, s->nwl++) { s->wl_mount[s->nwl] = rm[k]; snprintf(s->wl_label[s->nwl], sizeof s->wl_label[0], "#%d %s", k + 1, "Rear"); }
    if (s->nwl > 6) s->nwl = 6;   /* 0x10034920(6): the weapons lines' list holds six */
}

/* the weapon on a weapons line / a droppers line (0x1005c908 / 0x1005c90c as 0x10036fc0 fills them: the part in the
 * car on that mount), -1 none */
static int weapon_on(const shell *s, int mount)
{
    for (int i = 0; i < s->npart; i++)
        if (s->part[i].where == 1 && s->part[i].type >= 6 && s->part[i].type <= 11 && s->part[i].slot == mount) return i;
    return -1;
}
static int wbox_y1(const shell *s) { return 165 + s->nwl * line_h(s); }        /* 0x1005ca74 */
static int dbox_y1(const shell *s) { return wbox_y1(s) + s->ndl * line_h(s); }  /* 0x1005ca94 */

/* 0x10006110 (the labels: Fwd, Top, Rear, Dropper at (x0 - 0x4b, y + 3) in font 71 with the arrow 0x10010f10 at
 * (0xfe, y), y from y0 + 1 by the line height; "Hand" at (x0 - 0x4b, 0xff) in font 71 and ".45 CAL" at (0x6c, 0xfb) in
 * font 69 - the hand gun, always), 0x10006320 (the weapons lines: the place (x0, y0, x1 - x0 - 0xe, y1 - y0 + 1) from
 * the picture, each line's bar and name at (x0 + 1, y0 + 2 + line)) and 0x100063e0 (the droppers likewise) */
static void weapons_draw(shell *s)
{
    int lh = line_h(s), y = 166, y1 = wbox_y1(s), y2 = dbox_y1(s);
    for (int k = 0; k < s->nwl; k++, y += lh) {
        text_in(s, s->font71, s->font71len, 106 - 0x4b, y + 3, s->wl_label[k]);
        shp_draw(s->pix, s->dlg, s->dlglen, 0xe, 0xfe, y);
    }
    for (int k = 0; k < s->ndl; k++, y += lh) {
        text_in(s, s->font71, s->font71len, 106 - 0x4b, y + 3, s->dl_label[k]);
        shp_draw(s->pix, s->dlg, s->dlglen, 0xe, 0xfe, y);
    }
    text_in(s, s->font71, s->font71len, 106 - 0x4b, 0xff, "Hand");
    text(s, 0x6c, 0xfb, ".45 CAL");
    restore(s, 106, 165, 266 - 106 - 0xe, y1 - 165 + 1);
    for (int k = 0; k < s->nwl; k++) {
        int i = weapon_on(s, s->wl_mount[k]);
        if (i >= 0) { bar_at(s, &s->part[i], 107, 165 + 2 + k * lh); text(s, 107, 165 + 2 + k * lh, s->part[i].name); }
    }
    restore(s, 106, y1, 266 - 106 - 0xe, y2 - y1 + 1);
    for (int k = 0; k < s->ndl; k++) {
        int i = weapon_on(s, s->dl_mount[k]);
        if (i >= 0) { bar_at(s, &s->part[i], 107, y1 + 2 + k * lh); text(s, 107, y1 + 2 + k * lh, s->part[i].name); }
    }
}

/* the repair order 0x1005c904: the parts in repair in the order they went in */
static int repair_order(const shell *s, int out[64])
{
    int n = 0;
    for (int i = 0; i < s->npart && n < 64; i++) if (s->part[i].where == 3) out[n++] = i;
    for (int a = 1; a < n; a++)
        for (int b = a; b > 0 && s->part[out[b - 1]].seq > s->part[out[b]].seq; b--) { int t = out[b]; out[b] = out[b - 1]; out[b - 1] = t; }
    return n;
}

/* ---- the scrolled pickers (0x1000f5e0 with the record 0x1005cc48: x 320 - 172 / 2, y 240 - 268 / 2, 172 x 268, the
 * list at (x + 17, y + 48), 11 lines; hot records 0x1005cbf8 .. {id, x0, x1, y0, y1} from the corner: 0 the up arrow
 * (18..36, 8..24), 1 the down arrow (18..36, 235..251), 2 the list (17..155, 48..231), 3 CANCEL (88..158, 241..257)).
 * Opening: the shadows (x + 6, y + h, w, 6) and (x + w, y + 6, 6, h) in colour 15, the frame (DATABASE 36: 10 the
 * tires', 8 the weapons'), the screen kept (0x1002fa48 into 0x1006c2e0), the scroll place given if the list is longer,
 * else 0, the list drawn. Its frame (0x1000dc30): a press on the list's line (y - (y + 48)) / line + scroll below the
 * count picks it (+0x30) and closes; CANCEL closes; closing puts (x, y, w + 10, h + 10) back from the picture and
 * calls the pick (+0x24). The arrows: scroll -1 (at 0 nothing) / +1 (not past count - lines), the list's place (x +
 * 17, y + 48, 172, 268) from the kept screen and the list again - repeated every 100 ms while the button is held.
 * The lists (0x100077f0, 0x10007220, 0x10007450): from the scroll place, each entry's bar and "{ %s" / "| %s" /
 * "} %s" at (x0, y) in font 69 ---- */
enum { LS_NONE, LS_TIRES, LS_WEAPONS, LS_DROPPERS };
static const short ls_hot[4][4] = { { 18, 36, 8, 24 }, { 18, 36, 235, 251 }, { 17, 155, 48, 231 }, { 88, 158, 241, 257 } };
#define LS_X (320 - 172 / 2)
#define LS_Y (240 - 268 / 2)

static void ls_list_draw(shell *s)
{
    int lh = line_h(s), y = LS_Y + 48;
    for (int i = s->ls_scroll; i < s->ls_n && i < s->ls_scroll + 11; i++, y += lh) {
        const trip_part *p = &s->part[s->ls_items[i]];
        char line[48];
        bar_at(s, p, LS_X + 17, y);
        snprintf(line, sizeof line, "%s%s", p->where == 1 ? "{ " : p->where == 2 ? "| " : p->where == 3 ? "} " : "", p->name);
        text(s, LS_X + 17, y, line);
    }
}

static void ls_open(shell *s, int kind, int line)
{
    if (!s->built) make_lists(s);
    s->ls_kind = kind;
    s->ls_line = line;
    s->ls_n = 0;
    if (kind == LS_TIRES)
        for (int k = 0; k < s->nbox[3] && s->ls_n < 64; k++) s->ls_items[s->ls_n++] = s->box[3][k];   /* 0x10066d2c */
    else   /* 0x10036fc0's end: the WEAPONS list's droppers (catalogue type 8) in order to 0x1005c918, the rest to
            * 0x1005c914 ordered by 0x1001bb40 (as the field salvage lists: the condition, the catalogue's +0x31
            * number not kept - ASSUMPTIONS) */
        for (int k = 0; k < s->nbox[2] && s->ls_n < 64; k++) {
            int pi = s->box[2][k], dropper = s->part[pi].type == 8, at = s->ls_n;
            if ((kind == LS_DROPPERS) != dropper) continue;
            if (!dropper) { at = 0; while (at < s->ls_n && !(s->part[pi].cond >= s->part[s->ls_items[at]].cond)) at++; }
            memmove(&s->ls_items[at + 1], &s->ls_items[at], (size_t)(s->ls_n - at) * sizeof s->ls_items[0]);
            s->ls_items[at] = pi;
            s->ls_n++;
        }
    int keep = kind == LS_TIRES ? s->tire_scroll : s->weap_scroll;   /* 0x1006b120 / 0x1006b1f8 */
    s->ls_scroll = s->ls_n > keep ? keep : 0;
    fill(s, LS_X + 6, LS_Y + 268, 172, 6, 0x0f);
    fill(s, LS_X + 172, LS_Y + 6, 6, 268, 0x0f);
    shp_draw(s->pix, s->dlg, s->dlglen, kind == LS_TIRES ? 10 : 8, LS_X, LS_Y);
    memcpy(s->ls_save, s->pix, sizeof s->ls_save);
    ls_list_draw(s);
}

/* the picks: 0x100076c0 (tires), 0x10007120 (weapons), 0x10007360 (droppers) - the scroll place kept; the part
 * picked into the car (+0x10 = 1) on the clicked line, off any other line it was on; the line's part before it to the
 * van (2); out of the repair order; the form drawn again (0x10006780) */
static void repair_draw(shell *s);
static void ls_close(shell *s, int picked)
{
    if (s->ls_kind == LS_TIRES) s->tire_scroll = s->ls_scroll; else s->weap_scroll = s->ls_scroll;
    restore(s, LS_X, LS_Y, 172 + 10, 268 + 10);
    if (picked >= 0) {
        trip_part *p = &s->part[s->ls_items[picked]];
        int old;
        if (s->ls_kind == LS_TIRES) {
            static const int wslot[4] = { 0, 1, 4, 5 };   /* Tire FR, FL, RR, RL: the wheels' places */
            int box0[7], spec[3];
            form_parts(s, box0, spec);
            old = box0[s->ls_line];
            p->where = 1;
            if (old >= 0 && &s->part[old] != p) { s->part[old].where = 2; s->part[old].slot = -1; }
            p->slot = wslot[s->ls_line - 3];
        } else {
            int m = s->ls_kind == LS_WEAPONS ? s->wl_mount[s->ls_line] : s->dl_mount[s->ls_line];
            old = weapon_on(s, m);
            p->where = 1;
            if (old >= 0 && &s->part[old] != p) { s->part[old].where = 2; s->part[old].slot = -1; }
            p->slot = m;
        }
    }
    s->ls_kind = LS_NONE;
    repair_draw(s);
}

static int ls_frame(shell *s)
{
    if (s->state != 1) return SHELL_RUN;
    int x = s->mx - LS_X, y = s->my - LS_Y, hit = -1;
    for (int k = 0; k < 4 && hit < 0; k++) if (in_rect(x, y, ls_hot[k])) hit = k;
    if (hit == 3) { ls_close(s, -1); return SHELL_RUN; }
    if (hit == 2) {
        int line = (s->my - (LS_Y + 48)) / line_h(s) + s->ls_scroll;
        if (line < s->ls_n) ls_close(s, line);
        return SHELL_RUN;
    }
    if (hit == 0 || hit == 1) {   /* the port: one step a press (the original repeats every 100 ms while held) */
        if (hit == 0 && --s->ls_scroll < 0) { s->ls_scroll = 0; return SHELL_RUN; }
        if (hit == 1 && ++s->ls_scroll + 11 > s->ls_n) { s->ls_scroll--; return SHELL_RUN; }
        for (int yy = LS_Y + 48; yy < LS_Y + 48 + 268 && yy < SHELL_H; yy++)
            memcpy(&s->pix[yy * SHELL_W + LS_X + 17], &s->ls_save[yy * SHELL_W + LS_X + 17], 172);
        ls_list_draw(s);
    }
    return SHELL_RUN;
}

/* ---- the specials' picker (0x1000f310: right of x1 - 12 in the SPCL. box, 0x1000d6d0 with DATABASE 36 frame 5 (220
 * high), the SPECIALS list, hot records 0x1005f848 {13..158, 29..182} and 0x1005f858 {89..158, 194..208}; the
 * record's +0x10 = the SPCL. line). Its frame 0x1000f0b0: a press on the list's line (y - y0 - y) / line below the
 * count: a part named "Empty" is refused (the picker stays); else the line's part to the van, the picked one off the
 * line it is on - or, when it is on none, the first line with a part of its name empties (that part to the van) - and
 * on the line, in the car; CANCEL closes. (Unlike the other pickers it does not take the part out of the repair
 * order) ---- */
static void specials_pick(shell *s, int line)
{
    if (!s->built) make_lists(s);
    s->pick = 3;
    s->pick_frame = 5;
    s->pick_line = line;
    s->pick_box = 1;
    s->pick_w = 0xac;
    s->pick_h = 220;
    s->pick_x = 0xea;
    s->pick_y = 240 - 220 / 2;
    int f = 5, x = s->pick_x, y = s->pick_y, h = s->pick_h, lh = line_h(s);
    fill(s, x + 6, y + h, 0xac, 6, 0x0f);
    fill(s, x + 0xac, y + 6, 6, h, 0x0f);
    shp_draw(s->pix, s->dlg, s->dlglen, f, x, y);
    for (int k = 0; k < s->nbox[1]; k++) part_line(s, &s->part[s->box[1][k]], x + 13 + 3, y + 29 + 1 + k * lh);
}

static void pick_close(shell *s);
static int specials_frame(shell *s)
{
    static const short hot[2][4] = { { 13, 158, 29, 182 }, { 89, 158, 194, 208 } };
    if (s->state != 1) return SHELL_RUN;
    int x = s->mx - s->pick_x, y = s->my - s->pick_y;
    if (in_rect(x, y, hot[1])) { pick_close(s); return SHELL_RUN; }
    if (!in_rect(x, y, hot[0])) return SHELL_RUN;
    int line = (y - hot[0][2]) / line_h(s);
    if (line < 0 || line >= s->nbox[1]) return SHELL_RUN;
    int pi = s->box[1][line], box0[7], spec[3];
    trip_part *p = &s->part[pi];
    if (!strcmp(p->name, "Empty")) return SHELL_RUN;
    form_parts(s, box0, spec);
    int old = spec[s->pick_line], on = -1;
    if (old >= 0) s->part[old].where = 2;
    for (int k = 0; k < 3; k++) if (spec[k] == pi) on = k;
    if (on < 0)
        for (int k = 0; k < 3; k++)
            if (spec[k] >= 0 && !strcmp(s->part[spec[k]].name, p->name)) { s->part[spec[k]].where = 2; s->part[spec[k]].slot = -1; break; }
    if (old >= 0 && old != pi) s->part[old].slot = -1;
    p->where = 1;
    p->slot = s->pick_line;
    pick_close(s);
    return SHELL_RUN;
}

/* 0x10007040 (a press in the REPAIR ORDER box not on SELECT REPAIRS): 0x10036980 with the box's scroll record
 * 0x1005ca10 (+0 its own scroll place; the up arrow {450..468, 48..64}, the down {450..468, 235..264}; between them
 * the line is scroll + (y - y0) / line - 1) - the up arrow: both scroll places down by one (not below 0), the down
 * arrow: up by one while ten lines are still shown (0x10036980) and below the count (0x1006b0f8); a line's part goes
 * to the van (+0x10 = 2, not where it was) and out of the repair order. 1: draw the box again */
static int repair_order_press(shell *s)
{
    static const short up[4] = { 450, 468, 48, 64 }, dn[4] = { 450, 468, 235, 264 };
    int ro[64], n = repair_order(s, ro), k;
    if (in_rect(s->mx, s->my, up)) {
        if (--s->ro_rec < 0) { s->ro_rec = 0; return 0; }
        if (--s->ro_scroll < 0) { s->ro_scroll = 0; return 1; }
        return 1;
    }
    if (in_rect(s->mx, s->my, dn)) {
        if (n - ++s->ro_rec < 10) { s->ro_rec--; return 0; }
        if (n <= ++s->ro_scroll) { s->ro_scroll--; return 1; }
        return 1;
    }
    if (up[3] > s->my || dn[2] < s->my) return 0;
    k = s->ro_rec + (s->my - 48) / line_h(s) - 1;
    if (k < 0 || k >= n) return 0;
    s->part[ro[k]].where = 2;
    return 1;
}

/* the form's other presses (0x100043d0's cases 1 - 3): left of the arrows (x < 0xfe) a part comes off its line -
 * a weapon or special to the van (+0x10 = 2) and the line empty (the placeholder 0x1005c920); a dropper's line empties
 * but the dropper keeps +0x10 = 1 (the code sets no 2 there); the arrow opens the line's picker (0x10007590(line, 1 /
 * 2), 0x1000f310). A line of the weapons box opens its picker only when it has a hardpoint */
static int form_press(shell *s, int box)
{
    int lh = line_h(s), box0[7], spec[3];
    if (box == 1) {
        int line = (s->my - 165) / lh;
        if (line < 0 || line >= s->nwl) return 0;
        if (s->mx >= 0xfe) { ls_open(s, LS_WEAPONS, line); return 1; }
        int i = weapon_on(s, s->wl_mount[line]);
        if (i >= 0) { s->part[i].where = 2; s->part[i].slot = -1; }
    } else if (box == 2) {
        int line = (s->my - wbox_y1(s)) / lh;
        if (line < 0 || line >= s->ndl) return 0;
        if (s->mx >= 0xfe) { ls_open(s, LS_DROPPERS, line); return 1; }
        int i = weapon_on(s, s->dl_mount[line]);
        if (i >= 0) s->part[i].slot = -1;
    } else {
        int line = (s->my - 274) / lh;
        if (line < 0 || line > 2) return 0;
        if (s->mx >= 0xfe) { specials_pick(s, line); return 1; }   /* 0x1000f310: x > x1 - 12 */
        form_parts(s, box0, spec);
        if (spec[line] >= 0) { s->part[spec[line]].where = 2; s->part[spec[line]].slot = -1; }
    }
    repair_draw(s);
    return 1;
}

/* DONE's turret checks (0x10007d70 after the wheels): along the weapons lines, a part whose catalogue +0x22 is 11 (a
 * turret: 0x489930, a GDF of family 2 - 5 with index 10 or more): a second one -> note 26 ("VEHICLES SUPPORT ONE
 * TURRET ONLY"); one on a line whose mount's hardpoint record (+0x868 + mount x 12) is not of type 1 -> note 28 */
static int part_turret(shell *s, const trip_part *p)
{
    size_t n = 0;
    uint8_t *d = i76fs_read(s->fs, p->code, &n);
    gdf_def g;
    int t = 0, tu = 0;
    if (d && !gdf_load(d, n, &g)) gdf_kind(&g, &t, &tu);
    free(d);
    return tu;
}
static int turret_note(shell *s)
{
    int seen = 0;
    for (int k = 0; k < s->nwl; k++) {
        int i = weapon_on(s, s->wl_mount[k]);
        if (i < 0 || !part_turret(s, &s->part[i])) continue;
        if (seen) return 0x1a;
        seen = 1;
        int m = s->wl_mount[k];
        if (m < 0 || m >= 16 || s->hp_type[m] != 1) return 0x1c;
    }
    return 0;
}

/* ---- before mission 17 (0xc00d): 0x100337c0 - DATABASE 27 ("CHOOSE YOUR VEHICLE"), the shapes DATABASE 64
 * (0x10066c18), the hot list 0x10066b60 {id, x0, x1, y0, y1}: 0 (8..198, 195..294), 1 (191..386, 195..305), 2 (304..590,
 * 160..282), 3 (23..57, 60..79); its frame 0x10033880: the record under the pointer (0x10034c60) highlighted - the
 * last one's place {x, y, w, h} (0x10066bb0: (8, 195, 190, 98), (191, 195, 194, 109), (304, 160, 285, 122)) from the
 * picture, the new one's frame of 64 there (records 0 - 2 only); a press on one: I76PLYR.DEF, the car 0
 * "vcgcourf.vcf", 1 "vgoonf.vcf", 2 "vstankf.vcf", 3 "vhelif.vcf" into the record (the table's +0x14), the catalogue,
 * addon\vehscn.vcf and vehscn.vsf (0x1001de30 with no lists), the block's car = "vehscn.vcf" -> 0xc010 ---- */
static const short ch_hot[4][4] = { { 8, 198, 195, 294 }, { 191, 386, 195, 305 }, { 304, 590, 160, 282 }, { 23, 57, 60, 79 } };
static const short ch_at[3][4] = { { 8, 195, 190, 98 }, { 191, 195, 194, 109 }, { 304, 160, 285, 122 } };

static void car_choice(shell *s)
{
    s->screen = SHELL_CAR_CHOICE;
    s->focus = -1;
    s->key_ptr = 0;
    s->pick_line = -1;                                 /* 0x10092a30 */
    if (load_picture(s, 0x1b)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: entry 27 does not load");
    if (!s->choice) s->choice = shell_db_entry(s, 0x40, 0, &s->choicelen);
}

static int car_choice_frame(shell *s)
{
    int hit = -1;
    for (int k = 0; k < 4 && hit < 0; k++) if (in_rect(s->mx, s->my, ch_hot[k])) hit = k;
    if (hit != s->pick_line) {
        if (s->pick_line >= 0 && s->pick_line < 3)
            restore(s, ch_at[s->pick_line][0], ch_at[s->pick_line][1], ch_at[s->pick_line][2], ch_at[s->pick_line][3]);
        if (hit >= 0 && hit < 3) shp_draw(s->pix, s->choice, s->choicelen, hit, ch_at[hit][0], ch_at[hit][1]);
        s->pick_line = hit;
    }
    if (s->state != 1 || hit < 0) return SHELL_RUN;
    static const char *const car[4] = { "vcgcourf.vcf", "vgoonf.vcf", "vstankf.vcf", "vhelif.vcf" };
    plyr_write(s);
    if (load_car(s, car[hit])) return SHELL_RUN;
    car_parts(s);
    vsf_write_shell(s);
    write_car(s);
    return launch(s);
}

/* ==== shell3: the rest a single player needs - SAVE BOOKMARK (state 1, 0x1001ad30), LOAD BOOKMARK (state 11,
 * 0x100029c0) and loading one (0xc01d, 0x10002d80), OPTIONS (state 0, 0x1000cc40) with Play Options (state 4,
 * 0x10021860) and the exit question (state 2, 0x100334b0), I76PLYR.DEF (0x10039e20 / 0x10039f30) and the melee
 * set-up (0x10013040: INSTANT MELEE and SCENARIO). The files are bookmark.c's. docs/DECOMP.md "Bookmarks, OPTIONS
 * and I76PLYR.DEF" and "The melee set-up" ==== */

/* a "1." font's string with ink 1 drawn in colour `ink` (the item tables' colour maps 0x1006c1c8 / 0x1008e288 /
 * 0x10092930: [i] = i but [1] = 0xc8); ink 0 leaves it. Returns the width */
static int text_ink(shell *s, const uint8_t *f, size_t flen, int x, int y, const char *str, int ink)
{
    if (!f || flen < 0x10) return 0;
    uint32_t n = rd32(f + 4), h = rd32(f + 8);
    int x0 = x;
    for (const unsigned char *p = (const unsigned char *)str; *p; p++) {
        if (*p >= n || 0x14 + (size_t)*p * 4 > flen) continue;
        size_t o = rd32(f + 0x10 + (size_t)*p * 4);
        if (o + 4 > flen) continue;
        uint32_t w = rd32(f + o);
        if (o + 4 + (size_t)w * h > flen) continue;
        const uint8_t *g = f + o + 4;
        for (uint32_t yy = 0; yy < h; yy++)
            for (uint32_t xx = 0; xx < w; xx++) {
                uint8_t v = g[yy * w + xx];
                int px = x + (int)xx, py = y + (int)yy;
                if (v == 1 && ink) v = (uint8_t)ink;
                if (v && v != 0xff && px >= 0 && px < SHELL_W && py >= 0 && py < SHELL_H) s->pix[py * SHELL_W + px] = v;
            }
        x += (int)w;
    }
    return x - x0;
}

/* 0x1003c090: a string's width in a font (0 for a character it has no glyph for) */
static int text_w(const uint8_t *f, size_t flen, const char *str)
{
    if (!f || flen < 0x10) return 0;
    uint32_t n = rd32(f + 4);
    int w = 0;
    for (const unsigned char *p = (const unsigned char *)str; *p; p++) {
        if (*p >= n || 0x14 + (size_t)*p * 4 > flen) continue;
        size_t o = rd32(f + 0x10 + (size_t)*p * 4);
        if (o + 4 <= flen) w += (int)rd32(f + o);
    }
    return w;
}
static int font_h(const uint8_t *f, size_t flen) { return f && flen >= 12 ? (int)rd32(f + 8) : 15; }

/* 0x1003d0e0 / 0x1003d100: the screen under an option or bookmark screen, kept and put back */
static void push_screen(shell *s)
{
    memcpy(s->under_pix, s->pix, sizeof s->pix);
    memcpy(s->under_bg, s->bg, sizeof s->bg);
    memcpy(s->under_pal, s->pal, sizeof s->pal);
    s->under_screen = s->screen;
    s->focus = -1;
    s->key_ptr = 0;
}
static void pop_screen(shell *s, int redraw)
{
    memcpy(s->pix, s->under_pix, sizeof s->pix);
    memcpy(s->bg, s->under_bg, sizeof s->bg);
    memcpy(s->pal, s->under_pal, sizeof s->pal);
    s->screen = s->under_screen;
    s->focus = -1;
    s->key_ptr = 0;
    s->modal = MODAL_NONE;
    if (redraw) screen_redraw(s);   /* 0x10063790 */
}

/* ---- I76PLYR.DEF: the record (0x101098a0: +0x18 the mission, +0x20 the mode, +0x29 the car file) and the options,
 * written by 0x10039f30 wherever the shell changes them ---- */
static void wr32le(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void plyr_write(shell *s)
{
    if (s->folder_kind < 0) return;
    wr32le(s->plyr.record + 0x18, (uint32_t)s->trip);
    wr32le(s->plyr.record + 0x20, (uint32_t)s->mode);
    memset(s->plyr.record + 0x29, 0, 0x0f);
    memcpy(s->plyr.record + 0x29, s->vehicle, strlen(s->vehicle) < 0x0e ? strlen(s->vehicle) : 0x0e);
    s->plyr.flags = (s->plyr.flags & ~2u) | (s->salvage_off ? 2u : 0u);
    if (bm_plyr_write(s->folder, &s->plyr)) snprintf(s->note, sizeof s->note, "I76PLYR.DEF cannot be written in %.100s", s->folder);
}

/* "trip4.spc" (0x1002bc70 after mission 3, read back by 0x1002bf00 after mission 4): the port's .cmp format */
static void trip_of(const shell *s, bm_trip *t)
{
    memset(t, 0, sizeof *t);
    t->car = s->car;
    t->carlen = s->car ? s->carlen : 0;
    for (int i = 0; i < s->npart && i < BM_PARTS; i++) {
        const trip_part *p = &s->part[i];
        bm_part *q = &t->part[t->npart++];
        snprintf(q->name, sizeof q->name, "%s", p->name);
        q->type = p->type; q->where = p->where; q->cond = p->cond; q->full = p->full; q->slot = p->slot;
        snprintf(q->code, sizeof q->code, "%s", p->code);   /* carry */
    }
    memcpy(t->armour, s->armour, sizeof t->armour);          /* carry: 0x1008ba68 / 0x1008ba50 */
    memcpy(t->chassis, s->chassis, sizeof t->chassis);
}
static void trip4_write(shell *s)
{
    if (s->folder_kind < 0 || !s->trip4) return;
    bm_trip t;
    memset(&t, 0, sizeof t);
    t.car = s->trip4;
    t.carlen = s->trip4len;
    char p[1200];
    bm_path(s->folder, "trip4.spc", p, sizeof p);
    if (bm_cmp_write(p, &t)) snprintf(s->note, sizeof s->note, "trip4.spc cannot be written in %.100s", s->folder);
}
static int trip4_read(shell *s)
{
    char p[1200];
    bm_trip t;
    bm_path(s->folder, "trip4.spc", p, sizeof p);
    if (s->folder_kind < 0 || bm_cmp_read(p, &t)) return -1;
    free(s->trip4);
    s->trip4 = t.car;
    s->trip4len = t.carlen;
    return 0;
}

/* ---- the item screens: 0x10008430 lays out a table of 0x2c-byte records {x, y, w, h, ?, colour map, ?, make,
 * action, label, id}; makes 0x10008730 (a label in font 70), 0x100086a0 (a button in font 71), 0x10021810 (a label,
 * font 70), 0x100217d0 (Play Options' box: "x" or "" in font 71 by the flag bit); w / h -1: the text's own.
 * 0x100085d0 finds the item under the pointer: x <= px < x + w, y <= py < y + h, items with an action only ---- */
typedef struct { short x, y, w, h; char kind; short id; const char *label; } dlg_item;
enum { DI_LABEL, DI_BUTTON, DI_TEXT, DI_BOX };   /* 0x10008730 (acts), 0x100086a0, 0x10021810 (no action), 0x100217d0 */
static const dlg_item opt_main[] = {   /* 0x1005f1a0: from the main menu */
    { 202, 119, -1, -1, DI_LABEL, 1, "Play Options" }, { 202, 142, -1, -1, DI_LABEL, 2, "Graphic Detail" },
    { 202, 165, -1, -1, DI_LABEL, 3, "Audio Control" }, { 202, 211, -1, -1, DI_LABEL, 4, "Control Configuration" },
    { 202, 234, -1, -1, DI_LABEL, 11, "Modem Setup" }, { 202, 280, -1, -1, DI_LABEL, 5, "Load Bookmark" },
    { 202, 349, -1, -1, DI_LABEL, 10, "Credits" }, { 202, 395, -1, -1, DI_LABEL, 7, "Exit Interstate '76" },
    { 402, 438, 100, -1, DI_BUTTON, 8, "Done" }, { -1, 0, 0, 0, 0, 0, NULL } };
static const dlg_item opt_trip[] = {   /* 0x1005ef90: over the T.R.I.P.'s screens */
    { 202, 119, -1, -1, DI_LABEL, 1, "Play Options" }, { 202, 142, -1, -1, DI_LABEL, 2, "Graphic Detail" },
    { 202, 165, -1, -1, DI_LABEL, 3, "Audio Control" }, { 202, 211, -1, -1, DI_LABEL, 4, "Control Configuration" },
    { 202, 234, -1, -1, DI_LABEL, 11, "Modem Setup" }, { 202, 280, -1, -1, DI_LABEL, 5, "Load Bookmark" },
    { 202, 303, -1, -1, DI_LABEL, 6, "Save Bookmark" }, { 202, 349, -1, -1, DI_LABEL, 10, "Credits" },
    { 202, 395, -1, -1, DI_LABEL, 7, "Exit Interstate '76" }, { 202, 418, -1, -1, DI_LABEL, 9, "Exit\tTrip" },
    { 402, 438, 100, -1, DI_BUTTON, 8, "Done" }, { -1, 0, 0, 0, 0, 0, NULL } };
static const dlg_item opt_other[] = {   /* 0x1005f358: elsewhere */
    { 202, 142, -1, -1, DI_LABEL, 2, "Graphic Detail" }, { 202, 165, -1, -1, DI_LABEL, 3, "Audio Control" },
    { 202, 211, -1, -1, DI_LABEL, 4, "Control Configuration" }, { 202, 234, -1, -1, DI_LABEL, 11, "Modem Setup" },
    { 202, 280, -1, -1, DI_LABEL, 5, "Load Bookmark" }, { 202, 349, -1, -1, DI_LABEL, 10, "Credits" },
    { 202, 395, -1, -1, DI_LABEL, 7, "Exit Interstate '76" }, { 402, 438, 100, -1, DI_BUTTON, 8, "Done" },
    { -1, 0, 0, 0, 0, 0, NULL } };
static const dlg_item play_opt[] = {   /* 0x10061910: the flag bits of 0x10068fe0 (the box's id is its bit) */
    { 222, 139, -1, -1, DI_TEXT, 0, "Arcade Phys." }, { 205, 140, 200, 12, DI_BOX, 1, NULL },
    { 222, 185, -1, -1, DI_TEXT, 0, "No Salv. Manag." }, { 205, 186, 200, 12, DI_BOX, 2, NULL },
    { 222, 231, -1, -1, DI_TEXT, 0, "Unlim. Ammo" }, { 205, 232, 200, 12, DI_BOX, 4, NULL },
    { 222, 277, -1, -1, DI_TEXT, 0, "Unlim. Armor" }, { 205, 278, 200, 12, DI_BOX, 8, NULL },
    { 222, 323, -1, -1, DI_TEXT, 0, "Unlim. Chas. Rein." }, { 205, 324, 200, 12, DI_BOX, 16, NULL },
    { 222, 369, -1, -1, DI_TEXT, 0, "Unlim. Wiper Fluid" }, { 205, 370, 200, 12, DI_BOX, 32, NULL },
    { 350, 438, -1, -1, DI_BUTTON, 1, "Done" }, { 402, 438, -1, -1, DI_BUTTON, 2, "Cancel" },
    { -1, 0, 0, 0, 0, 0, NULL } };
static const dlg_item exit_ask[] = {   /* 0x10066a80 */
    { 213, 142, -1, -1, DI_TEXT, 0, "Are you gonna" }, { 208, 164, -1, -1, DI_TEXT, 0, "leave me, Sweetheart ?" },
    { 218, 254, -1, -1, DI_LABEL, 1, "Yes" }, { 318, 254, -1, -1, DI_LABEL, 2, "No" },
    { -1, 0, 0, 0, 0, 0, NULL } };
enum { DLG_OPT_MAIN, DLG_OPT_TRIP, DLG_OPT_OTHER, DLG_PLAY, DLG_EXIT };
static const dlg_item *dlg_table(const shell *s)
{
    switch (s->dlg_kind) {
    case DLG_OPT_MAIN: return opt_main;
    case DLG_OPT_TRIP: return opt_trip;
    case DLG_OPT_OTHER: return opt_other;
    case DLG_PLAY: return play_opt;
    default: return exit_ask;
    }
}
static const char *dlg_text(const shell *s, const dlg_item *it) { return it->kind == DI_BOX ? (s->plyr.flags & (uint32_t)it->id ? "x" : "") : it->label; }
static const uint8_t *dlg_font(const shell *s, const dlg_item *it, size_t *len)
{
    if (it->kind == DI_BUTTON || it->kind == DI_BOX) { *len = s->font71len; return s->font71; }
    *len = s->font70len;
    return s->font70;
}
static void dlg_rect(const shell *s, const dlg_item *it, int *w, int *h)
{
    size_t fl;
    const uint8_t *f = dlg_font(s, it, &fl);
    *w = it->w >= 0 ? it->w : text_w(f, fl, dlg_text(s, it));
    *h = it->h >= 0 ? it->h : font_h(f, fl);
}
static void dlg_draw(shell *s)
{
    for (const dlg_item *it = dlg_table(s); it->x >= 0; it++) {
        size_t fl;
        const uint8_t *f = dlg_font(s, it, &fl);
        if (it->kind == DI_BOX) restore(s, it->x, it->y, 12, it->h);
        text_ink(s, f, fl, it->x, it->y, dlg_text(s, it), 0xc8);
    }
}
static const dlg_item *dlg_hit(const shell *s)
{
    for (const dlg_item *it = dlg_table(s); it->x >= 0; it++) {
        if (it->kind == DI_TEXT) continue;
        int w, h;
        dlg_rect(s, it, &w, &h);
        if (it->x <= s->mx && s->mx < it->x + w && it->y <= s->my && s->my < it->y + h) return it;
    }
    return NULL;
}
static void dlg_open(shell *s, int screen, int kind, int picture)
{
    push_screen(s);
    s->screen = screen;
    s->dlg_kind = kind;
    if (load_picture(s, picture)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: entry %d does not load", picture);
    dlg_draw(s);
}

/* 0x1000cc40 (state 0): OPTIONS - DATABASE 6 and the table for where it is opened (0x1008e9e8: the main menu 0xc00e,
 * the T.R.I.P. (mode 2), else) */
static void options_open(shell *s)
{
    int kind = s->screen == SHELL_MAIN_MENU ? DLG_OPT_MAIN : s->mode == 2 ? DLG_OPT_TRIP : DLG_OPT_OTHER;
    dlg_open(s, SHELL_OPTIONS, kind, 6);
}

/* 0x10021860 (state 4): Play Options - DATABASE 10, the flags kept (0x1008e280) for Cancel */
static void play_options_open(shell *s)
{
    s->flags_was = s->plyr.flags;
    dlg_open(s, SHELL_PLAY_OPTIONS, DLG_PLAY, 10);
}

/* 0x100334b0 (state 2): "Are you gonna leave me, Sweetheart ?" on DATABASE 8 */
static void exit_ask_open(shell *s) { dlg_open(s, SHELL_EXIT_ASK, DLG_EXIT, 8); }

/* 0x1000cde0 with 0xc004 */
static int options_frame(shell *s)
{
    if (s->state != 1) return SHELL_RUN;
    const dlg_item *it = dlg_hit(s);
    if (!it) return SHELL_RUN;
    /* 0x1000cb30: 0x1006b460 = the id; then 0x1000d05c's cases set the next state and the screen closes (0x1003d100;
     * the screen under it is drawn again only on Done) */
    switch (it->id) {
    case 1: pop_screen(s, 0); play_options_open(s); break;      /* state 4 */
    case 5: pop_screen(s, 0); load_bm_open(s, 0); break;        /* state 11 */
    case 6: pop_screen(s, 0); save_bm_open(s, 0); break;        /* state 1 */
    case 7: pop_screen(s, 0); exit_ask_open(s); break;          /* state 2 */
    case 8: pop_screen(s, 1); break;                            /* Done */
    case 9:                                                     /* Exit Trip: 0x10005f30, 0x10012d90, state 10 -> 0xc00e */
        pop_screen(s, 0);
        s->port_list = 0;
        main_menu(s);
        break;
    case 2: pop_screen(s, 0); graphic_detail_open(s); break;   /* state 5 (detail) */
    case 3: pop_screen(s, 0); audio_open(s); break;            /* state 6 (detail) */
    case 4: pop_screen(s, 0); cc_open(s); break;               /* state 7 (igmenu) */
    case 10: snprintf(s->note, sizeof s->note, "Credits (state 9, 0x10032790) are not in the port"); break;
    case 11: snprintf(s->note, sizeof s->note, "Modem Setup (state 3, 0x100379a0) is not in the port"); break;
    }
    return SHELL_RUN;
}

/* 0x10021900 with 0xc004: a box flips its bit (0x10021850) and is drawn again (0x10008520); Done (1): with any of
 * 0x1c on, "You have chosen an option which will not allow you to advance in the trip. Do you wish to continue?"
 * (0x1000fe00 with 0x10021a80) - no: Play Options again; then I76PLYR.DEF (0x10039f30) and OPTIONS. Cancel (2): the
 * flags as they were, OPTIONS */
static int play_options_frame(shell *s)
{
    if (s->state != 1) return SHELL_RUN;
    const dlg_item *it = dlg_hit(s);
    if (!it) return SHELL_RUN;
    if (it->kind == DI_BOX) {
        s->plyr.flags ^= (uint32_t)it->id;
        s->salvage_off = (s->plyr.flags & 2) != 0;
        dlg_draw(s);
        return SHELL_RUN;
    }
    if (it->id == 1) {
        if (s->plyr.flags & 0x1c) {
            static const char *const l[4] = { "You have chosen an option", "which will not allow you", "to advance in the trip.", "Do you wish to continue?" };
            static const short at[4][2] = { { 0x6d, 0x24 }, { 0x6d, 0x32 }, { 0x70, 0x40 }, { 0x76, 0x54 } };
            yesno(s, MODAL_CHEAT, l, at, 4);
            return SHELL_RUN;
        }
        plyr_write(s);
    } else s->plyr.flags = s->flags_was;
    s->salvage_off = (s->plyr.flags & 2) != 0;
    pop_screen(s, 0);
    options_open(s);
    return SHELL_RUN;
}

/* 0x10033550 with 0xc004: Yes -> state 8 (quit), No -> OPTIONS */
static int exit_ask_frame(shell *s)
{
    if (s->state != 1) return SHELL_RUN;
    const dlg_item *it = dlg_hit(s);
    if (!it) return SHELL_RUN;
    if (it->id == 1) { s->screen = 0; return SHELL_QUIT; }
    pop_screen(s, 0);
    options_open(s);
    return SHELL_RUN;
}

/* ---- detail: OPTIONS' Graphic Detail (state 5, 0x1003e7c0 / 0x1003eef0) and Audio Control (state 6, 0x10039a90 /
 * 0x10039530 / 0x10039b50) pages. Both are 0x10008430 item tables (0x2c-byte records, see dlg_item above) whose value
 * items hold a pointer to an option byte (+0x28, +0x24 for the bars and levels) and a string table (+0x24): the make
 * draws table[byte] (0x1003e6b0 font 70, 0x1003e6e0 font 68) or "%d.00" (0x10039390), the action steps the byte
 * (0x1003e710 .. 0x1003e780, 0x10039440 / 0x10039460) and the whole table is drawn again (0x10008520: every item's
 * old text taken off - 0x10033390 puts back what was under it - and made anew). A value item's w / h are the text's
 * own as first made (0x10008430: the made object's +0x24 / +0x20) and stay so ---- */
enum { PG_LABEL, PG_VALUE, PG_NUM, PG_LEVEL, PG_BAR, PG_BUTTON };
enum { PR_NONE, PR_RES, PR_11, PR_2, PR_3, PR_9, PR_SET };   /* the actions */
typedef struct {
    short x, y, w, h;
    char kind, font68, audio, idx, rule;   /* audio: the byte is plyr.audio[idx], else plyr.detail[idx] */
    const char *const *strs;
    short nstr, id;
    const char *label;
} pg_item;
static const char *const pg_res[8] = { "Error!!", "1600x1200", "1280x1024", "1024x768", "800x600", "640x480", "480x360", "320x200" };   /* 0x10067aa8 */
static const char *const pg_vis[3] = { "Near", "Medium", "Far" };   /* 0x10067ac8 */
static const char *const pg_onoff[2] = { "Off", "On" };            /* 0x10067ad8, 0x10067ae0 */
static const char *const pg_lmh[3] = { "Low", "Medium", "High" };  /* 0x10067ae8 */
static const char *const pg_lh[2] = { "Low", "High" };             /* 0x10067af8, 0x10067b00 */
static const char *const pg_olh[3] = { "Off", "Low", "High" };     /* 0x10067b08, 0x10067b20 */
#define PGL(x, y, t) { x, y, -1, -1, PG_LABEL, 0, 0, 0, PR_NONE, NULL, 0, 0, t }
#define PGV(x, y, i, r, tab, n) { x, y, -1, -1, PG_VALUE, 0, 0, i, r, tab, n, 0, NULL }
#define PGB(x, id, t) { x, 438, -1, -1, PG_BUTTON, 0, 0, 0, PR_NONE, NULL, 0, id, t }
static const pg_item pg_detail[] = {   /* 0x1003e7c0: labels at x 200 (0x10008730), values at x 397 */
    PGL(200, 118, "Screen Resolution"), { 397, 118, -1, -1, PG_VALUE, 1, 0, 0, PR_RES, pg_res, 8, 0, NULL },
    PGL(200, 141, "Monitor Brightness"), { 397, 141, -1, -1, PG_NUM, 0, 0, 0xc, PR_11, NULL, 0, 0, NULL },
    PGL(200, 187, "Visibility Range"), PGV(397, 187, 0xa, PR_3, pg_vis, 3),
    PGL(200, 210, "Clouds"), PGV(397, 210, 1, PR_2, pg_onoff, 2),
    PGL(200, 256, "Terrain Textures"), PGV(397, 256, 0xb, PR_2, pg_onoff, 2),
    PGL(200, 279, "Terrain Resolution"), PGV(397, 279, 7, PR_3, pg_lmh, 3),
    PGL(200, 325, "Terrain Detail"), PGV(397, 325, 2, PR_2, pg_lh, 2),
    PGL(200, 348, "Object Detail"), PGV(397, 348, 9, PR_2, pg_lh, 2),
    PGL(200, 371, "Shadow Detail"), PGV(397, 371, 6, PR_3, pg_olh, 3),
    PGL(200, 417, "Rear Mirror"), PGV(397, 417, 0xd, PR_3, pg_olh, 3),
    PGB(288, 1, "Reset"), PGB(350, 2, "Done"), PGB(402, 3, "Cancel"),
    { -1, 0, 0, 0, 0, 0, 0, 0, 0, NULL, 0, 0, NULL } };
/* 0x10039530: a level (0x100393e0: "Off" at 0 or 1, else "%d.00"; 0x10039440 steps 0 .. 10, 0x10039460 0 .. 8) at
 * x 400 by its label at x 204, then its bars (12 x 15, 17 apart from x 0xca, font 71 "x" when the byte is at least
 * the bar's number, 0x10039480; a press sets the byte to it - 0x100394d0 / 0x100394f0 / 0x10039510 also hand the
 * level to I76.EXE's table +0x38 / +0x3c / +0x40, the channels' 0x100394c0 does not) */
#define PGA(y, i, r, by, nb) { 400, y, -1, -1, PG_LEVEL, 0, 1, i, r, NULL, nb, by, NULL }
static const pg_item pg_audio[] = {
    PGL(204, 140, "Music Level"), PGA(140, 0, PR_11, 0xa4, 10),
    PGL(204, 209, "Sfx Level"), PGA(209, 1, PR_11, 0xe9, 10),
    PGL(204, 278, "Voice Level"), PGA(278, 2, PR_11, 0x12e, 10),
    PGL(204, 347, "Number Of Channels"), PGA(347, 3, PR_9, 0x173, 8),
    PGB(350, 1, "Done"), PGB(402, 2, "Cancel"),
    { -1, 0, 0, 0, 0, 0, 0, 0, 0, NULL, 0, 0, NULL } };
#define PG_MAX 64
static int pg_items(const shell *s, pg_item *out)
{
    int n = 0;
    for (const pg_item *it = s->screen == SHELL_AUDIO ? pg_audio : pg_detail; it->x >= 0 && n < PG_MAX; it++) {
        out[n++] = *it;
        if (it->kind != PG_LEVEL) continue;
        /* the bars after their level (the Music bars inline, the others by 0x10039d20), ids 1 .. nb */
        for (int k = 0; k < it->nstr && n < PG_MAX; k++) {
            pg_item b = { (short)(0xca + 17 * k), it->id, 12, 15, PG_BAR, 0, 1, it->idx, PR_SET, NULL, 0, (short)(k + 1), NULL };
            out[n++] = b;
        }
    }
    return n;
}
static uint8_t *pg_byte(shell *s, const pg_item *it) { return it->audio ? &s->plyr.audio[(int)it->idx] : &s->plyr.detail[(int)it->idx]; }
static void pg_text(shell *s, const pg_item *it, char *out, size_t n)
{
    unsigned v = *pg_byte(s, it);
    switch (it->kind) {
    case PG_LABEL: case PG_BUTTON: snprintf(out, n, "%s", it->label); break;
    case PG_VALUE: snprintf(out, n, "%s", v < (unsigned)it->nstr ? it->strs[v] : ""); break;   /* past the table: a null entry */
    case PG_NUM: snprintf(out, n, "%u.00", v); break;
    case PG_LEVEL: if (v <= 1) snprintf(out, n, "Off"); else snprintf(out, n, "%u.00", v); break;
    default: snprintf(out, n, "%s", v >= (unsigned)it->id ? "x" : ""); break;   /* 0x100673b0 / 0x100673b4 */
    }
}
static const uint8_t *pg_font(const shell *s, const pg_item *it, size_t *len)
{
    if (it->kind == PG_BUTTON || it->kind == PG_BAR) { *len = s->font71len; return s->font71; }
    if (it->font68) { *len = s->font68len; return s->font68; }
    *len = s->font70len;
    return s->font70;
}
/* 0x10008520 (and 0x10008430 the first time): each item's old text off, then made again */
static void pg_draw(shell *s, int first)
{
    pg_item it[PG_MAX];
    int n = pg_items(s, it);
    for (int i = 0; i < n; i++)
        if (!first && s->pg_dw[i] > 0) restore(s, it[i].x, it[i].y, s->pg_dw[i], s->pg_dh[i]);
    for (int i = 0; i < n; i++) {
        char t[32];
        size_t fl;
        const uint8_t *f = pg_font(s, &it[i], &fl);
        pg_text(s, &it[i], t, sizeof t);
        /* labels and buttons through the colour map with [1] = 0xc8; the bars' records have no map (+0x14 = 0) */
        int w = text_ink(s, f, fl, it[i].x, it[i].y, t, it[i].kind == PG_BAR ? 0 : 0xc8);
        s->pg_dw[i] = w;
        s->pg_dh[i] = font_h(f, fl);
        if (first) {
            s->pg_w[i] = it[i].w >= 0 ? it[i].w : w;
            s->pg_h[i] = it[i].h >= 0 ? it[i].h : font_h(f, fl);
        }
    }
}
/* 0x100085d0: the first item under the pointer, x <= px < x + w and y <= py < y + h; only those that act count */
static int pg_hit(const shell *s, pg_item *out)
{
    pg_item it[PG_MAX];
    int n = pg_items(s, it);
    for (int i = 0; i < n; i++) {
        if (it[i].kind == PG_LABEL) continue;
        if (it[i].x <= s->mx && s->mx < it[i].x + s->pg_w[i] && it[i].y <= s->my && s->my < it[i].y + s->pg_h[i]) { *out = it[i]; return i; }
    }
    return -1;
}
static void pg_open(shell *s, int screen)
{
    push_screen(s);
    s->screen = screen;
    /* the bytes kept for Cancel: the 14 detail bytes (0x1009bab8) or the 6 sound bytes (0x10092d1c) */
    memcpy(s->pg_was, screen == SHELL_AUDIO ? s->plyr.audio : s->plyr.detail, screen == SHELL_AUDIO ? 6 : 14);
    int pic = screen == SHELL_AUDIO ? 7 : 9;   /* 0x1003de70(7) / (9) */
    if (load_picture(s, pic)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: entry %d does not load", pic);
    memset(s->pg_dw, 0, sizeof s->pg_dw);
    pg_draw(s, 1);
}
static void graphic_detail_open(shell *s) { pg_open(s, SHELL_GRAPHIC_DETAIL); }
static void audio_open(shell *s) { pg_open(s, SHELL_AUDIO); }
/* back to OPTIONS (0x10063794 = 1, 0x1008ea10 = 0): the page's screen closed (0x1003d100) and state 0 */
static void pg_close(shell *s)
{
    pop_screen(s, 0);
    options_open(s);
}
/* 0x1003eef0 / 0x10039b50 with 0xc004 */
static int pg_frame(shell *s)
{
    if (s->state != 1) return SHELL_RUN;
    pg_item it;
    if (pg_hit(s, &it) < 0) return SHELL_RUN;
    uint8_t *b = pg_byte(s, &it);
    switch (it.rule) {
    case PR_RES: do { if (++*b >= 8) *b = 1; } while (0); break;   /* 0x1003e710: every mode taken as available (ASSUMPTIONS.md) */
    case PR_11: if (++*b > 10) *b = 0; break;      /* 0x1003e740, 0x10039440 */
    case PR_2: if (++*b >= 2) *b = 0; break;       /* 0x1003e760 */
    case PR_3: if (++*b >= 3) *b = 0; break;       /* 0x1003e780 */
    case PR_9: if (++*b > 8) *b = 0; break;        /* 0x10039460 */
    case PR_SET: *b = (uint8_t)it.id; break;       /* 0x100394c0 .. 0x10039510 */
    default: break;
    }
    pg_draw(s, 0);
    if (it.kind != PG_BUTTON) return SHELL_RUN;
    if (s->screen == SHELL_GRAPHIC_DETAIL) {
        if (it.id == 1) {
            /* Reset: I76.EXE's table +0x48 (0x44e260, the preset by the processor) over all 14 bytes, then the page
             * opened again (state 5) - which keeps the new bytes for Cancel */
            bm_plyr p;
            bm_plyr_defaults(&p);
            memcpy(s->plyr.detail, p.detail, 14);
            pop_screen(s, 0);
            graphic_detail_open(s);
            return SHELL_RUN;
        }
        /* Done: table +0x4c (0x44de10) answers 0, so the question 0x1003f120 is never asked: I76PLYR.DEF; Cancel: the
         * bytes back */
        if (it.id == 2) plyr_write(s);
        else memcpy(s->plyr.detail, s->pg_was, 14);
    } else {
        if (it.id == 1) plyr_write(s);   /* Done */
        else memcpy(s->plyr.audio, s->pg_was, 6);   /* Cancel (and the music level handed back, table +0x38) */
    }
    pg_close(s);
    return SHELL_RUN;
}
/* the port's keys on the two pages: Esc as the original's (0x10038640 == 3: OPTIONS, the bytes as they are now, not
 * written), the arrows from item to item, Enter clicks */
static int pg_key(shell *s, int key)
{
    if (s->modal || (s->screen != SHELL_GRAPHIC_DETAIL && s->screen != SHELL_AUDIO)) return 0;
    if (key == SHELL_KEY_ESC) { pg_close(s); return 1; }
    if (key == SHELL_KEY_ENTER) { if (s->key_ptr) s->key_press = 1; return 1; }
    pg_item it[PG_MAX];
    short spot[PG_MAX][2];
    int n = pg_items(s, it), m = 0;
    for (int i = 0; i < n; i++)
        if (it[i].kind != PG_LABEL) {
            spot[m][0] = (short)(it[i].x + (s->pg_w[i] > 2 ? s->pg_w[i] / 2 : 1));
            spot[m++][1] = (short)(it[i].y + (s->pg_h[i] > 2 ? s->pg_h[i] / 2 : 1));
        }
    if (!m) return 1;
    int back = key == SHELL_KEY_UP || key == SHELL_KEY_LEFT;
    int k = s->focus < 0 || s->focus >= m ? (back ? 0 : m - 1) : s->focus;
    k = (k + (back ? m - 1 : 1)) % m;
    s->focus = k;
    s->kx = spot[k][0];
    s->ky = spot[k][1];
    s->key_ptr = 1;
    return 1;
}
/* ---- igmenu: OPTIONS' Control Configuration (state 7): I76SHELL.DLL 0x100093a0 opens it, 0x10009630 is its frame;
 * the lines, INPUT.MAP read and written and a press made a binding are ctlcfg.c's. DATABASE 16 with each line's text
 * in font 68 (0x1003e200 with 0x10068c08); the buttons 0x1005e650: CANCEL 0 (490..630), CALIBRATE 1 (9..147),
 * RESTORE 2 (168..308), DONE 3 (330..470), all at y 450..469 and hit x0 < x < x1, y0 < y < y1 (0x10034c60) ---- */
static uint8_t *cc_file(shell *s, const char *name, size_t *len)
{
    /* the save folder's (where the page writes it), else the game folder's */
    char path[1200];
    if (s->folder_kind >= 0) {
        ctlcfg_path(s->folder, name, path, sizeof path);
        FILE *f = fopen(path, "rb");
        if (f) {
            uint8_t *d = NULL;
            long n = 0;
            if (!fseek(f, 0, SEEK_END) && (n = ftell(f)) >= 0 && !fseek(f, 0, SEEK_SET) && (d = malloc((size_t)n + 1))) {
                if (fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
                else { d[n] = 0; *len = (size_t)n; }
            }
            fclose(f);
            if (d) return d;
        }
    }
    return i76fs_read(s->fs, name, len);
}
static int cc_save(shell *s, const char *name, const void *d, size_t len)
{
    char path[1200];
    if (s->folder_kind < 0) return -1;
    ctlcfg_path(s->folder, name, path, sizeof path);
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int r = fwrite(d, 1, len, f) == len ? 0 : -1;
    return fclose(f) || r ? -1 : 0;
}
/* 0x10009cb0 on a file; input.map missing: CopyFileA(keyboard.map - joystick.map with a joystick -, input.map) */
static void cc_load(shell *s, const char *name)
{
    size_t len = 0;
    uint8_t *d = cc_file(s, name, &len);
    if (!d && !strcmp(name, "input.map")) {
        d = cc_file(s, (s->cc->devices & 0x4000) ? "joystick.map" : "keyboard.map", &len);
        if (d) cc_save(s, "input.map", d, len);
    }
    if (d && !ctlcfg_read(s->cc, (const char *)d, len)) snprintf(s->note, sizeof s->note, "%s", s->cc->err);
    else if (s->cc->err[0]) snprintf(s->note, sizeof s->note, "%s", s->cc->err);
    free(d);
}
/* the picture again (0x1003de70(16)) and every line's text, the lines' rectangles made (0x100093a0, 0x1000b3ba) */
static void cc_draw(shell *s)
{
    if (load_picture(s, 16)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: entry 16 does not load");
    ctlcfg_layout(s->cc, font_h(s->font68, s->font68len) + 5);
    for (int i = 0; i < CC_LINES; i++)
        if (ctlcfg_shown(i)) text_in(s, s->font68, s->font68len, ctlcfg_text_x(i), s->cc->line[i].y0, s->cc->line[i].text);
}
static void cc_open(shell *s)
{
    push_screen(s);
    s->screen = SHELL_CONTROLS;
    if (!s->cc) s->cc = malloc(sizeof *s->cc);
    if (!s->cc) { pop_screen(s, 0); options_open(s); return; }
    ctlcfg_reset(s->cc, s->joystick);
    s->cc_capture = 0;
    cc_load(s, "input.map");
    cc_draw(s);
}
/* back to OPTIONS (0x10063794 = 1, 0x1008ea10 = 0; the list freed and the screen put back, 0x10009a08) */
static void cc_close(shell *s)
{
    s->cc_capture = 0;
    pop_screen(s, 0);
    options_open(s);
}
static int cc_frame(shell *s)
{
    ctlcfg *c = s->cc;
    if (s->cc_capture) {
        /* 0x1000c160's wait: a key first, then the mouse's left, right and middle buttons, then the joystick */
        int kind = -1, ch = 0, lk = 0;
        for (int i = 0; i < s->nev && kind < 0; i++) if (s->ev_kind[i] == INPUT_KEYBOARD) { kind = INPUT_KEYBOARD; ch = s->ev_ch[i]; }
        if (kind < 0 && s->state == 1) { kind = INPUT_MOUSE; ch = 0; }
        for (int i = 0; i < s->nev && kind < 0; i++) if (s->ev_kind[i] == INPUT_MOUSE) { kind = INPUT_MOUSE; ch = s->ev_ch[i]; }
        for (int i = 0; i < s->nev && kind < 0; i++) if (s->ev_kind[i] >= INPUT_JOYSTICK1) { kind = s->ev_kind[i]; ch = s->ev_ch[i]; }
        if (kind < 0) return SHELL_RUN;
        char buf[16];
        const char *name = ctlcfg_press_name(c, kind, ch, &lk, buf);
        if (!name && kind != INPUT_KEYBOARD) return SHELL_RUN;   /* (the loop goes on) */
        s->cc_capture = 0;
        if (name) ctlcfg_bind(c, name, lk);   /* 0x1000b180 (a key with no scan code: 0x1000c160 answers 0) */
        cc_draw(s);
        return SHELL_RUN;
    }
    if (s->state == 1) {
        static const short btn[4][4] = { { 490, 630, 450, 469 }, { 9, 147, 450, 469 }, { 168, 308, 450, 469 }, { 330, 470, 450, 469 } };
        int b = -1;
        for (int k = 0; k < 4 && b < 0; k++)
            if (btn[k][0] < s->mx && s->mx < btn[k][1] && btn[k][2] < s->my && s->my < btn[k][3]) b = k;
        if (b == 0) { cc_close(s); return SHELL_RUN; }   /* CANCEL */
        if (b == 1) { snprintf(s->note, sizeof s->note, "CALIBRATE starts Windows' joystick control panel (control.exe joy.cpl): not in the port"); return SHELL_RUN; }
        if (b == 2) {   /* RESTORE (0x1000a510): keyboard.map, or joystick.map with a joystick */
            int n = c->lineno;
            ctlcfg_reset(c, s->joystick);
            c->lineno = n;
            cc_load(s, (c->devices & 0x4000) ? "joystick.map" : "keyboard.map");
            cc_draw(s);
            return SHELL_RUN;
        }
        if (b == 3) {   /* DONE: 0x1000a6c0 writes input.map (input.def appended), then OPTIONS */
            size_t dl = 0, len = 0;
            uint8_t *def = i76fs_read(s->fs, "input.def", &dl);
            char *map = ctlcfg_write(c, (const char *)def, def ? dl : 0, &len);
            if (!map || cc_save(s, "input.map", map, len)) snprintf(s->note, sizeof s->note, "input.map cannot be written in %.100s", s->folder);
            free(map);
            free(def);
            cc_close(s);
            return SHELL_RUN;
        }
        c->cur = ctlcfg_hit(c, s->mx, s->my);
        /* 0x1000c020: a list of the devices' channels to pick from (0x1000af20, 0x1000f5e0, 0x1000b4d0) - not rebuilt */
        if (c->cur >= 0) snprintf(s->note, sizeof s->note, "Control Configuration's channel list (0x1000c020) is not in the port: right-click the line and press the key or button");
        return SHELL_RUN;
    }
    for (int i = 0; i < s->nev; i++)
        if (s->ev_kind[i] == INPUT_MOUSE && s->ev_ch[i] == 2) {
            /* the right button: the line under the pointer and "Press any key or button..." (0x1000b180 -> 0x1000c160,
             * 0x1000f860: DATABASE 36's frame 0x11 at (0xb3, 0xc2), the line in font 69 at (0xc7, 0xe6)) */
            c->cur = ctlcfg_hit(c, s->mx, s->my);
            if (c->cur < 0) break;
            shp_draw(s->pix, s->dlg, s->dlglen, 0x11, 0xb3, 0xc2);
            text(s, 0xc7, 0xe6, "Press any key or button...");
            fill(s, 0xb9, 0x11e, 0x11a, 6, 0x0f);
            fill(s, 0x1cd, 0xc8, 6, 0x5c, 0x0f);
            s->cc_capture = 1;
            break;
        }
    return SHELL_RUN;
}
/* Esc (0x10038640 == 3): OPTIONS, nothing written; while it waits for a press Esc is the press ("*Esc": no binding) */
static int cc_key(shell *s, int key)
{
    if (s->screen != SHELL_CONTROLS || s->modal) return 0;
    if (key == SHELL_KEY_ESC && !s->cc_capture) cc_close(s);
    return 1;
}
void shell_control(shell *s, int kind, int channel)
{
    if (s->nev < 8) { s->ev_kind[s->nev] = kind; s->ev_ch[s->nev] = channel; s->nev++; }
}
void shell_set_joystick(shell *s, int present) { s->joystick = present != 0; }

/* the options as the game reads them at the start of a mission (I76.EXE 0x44d660: the record, 0x5e14d0, 0x5e14de) */
void shell_audio(const shell *s, uint8_t audio[6]) { memcpy(audio, s->plyr.audio, 6); }

/* ---- the bookmark screens. Both: 10 lines from y 0xb8, 0x1006aea0 / 0x1008b530 = font 69's height + 8 apart, each
 * "Scene %d. " (the mission played + 1 when it was won) at x 0xba and the name at x 0x113 in font 70, the place
 * (0xb8, y, 0x10c, line - 8) cleared first; the buttons' words at (0x148, 0x1a4) and 0x19 past the first's end ---- */
static int bm_line(const shell *s) { return font_h(s->font, s->fontlen) + 8; }
static void bm_scene(const bm_entry *e, char *out, size_t n) { snprintf(out, n, "Scene %d. ", e->outcome == 1 ? e->mission + 1 : e->mission); }
static void bm_list_draw(shell *s)   /* 0x1001b770 / 0x10003070 */
{
    int lh = bm_line(s), y = 0xb8;
    if (s->screen == SHELL_LOAD_BOOKMARK && !s->nbm) {
        text_ink(s, s->font70, s->font70len, 0xe4, 0xfc, "(No Games available)", 0);
        return;
    }
    for (int k = 0; k < 10; k++) restore(s, 0xb8, 0xb8 + k * lh, 0x10c, lh - 8);
    for (int i = s->bm_scroll; i < s->nbm && i < s->bm_scroll + 10; i++, y += lh) {
        char sc[32];
        bm_scene(&s->bm[i], sc, sizeof sc);
        text_ink(s, s->font70, s->font70len, 0xba, y, sc, 0);
        text_ink(s, s->font70, s->font70len, 0x113, y, s->bm[i].name, 0);
    }
}
/* the buttons' hot rectangles (0x100613c0 / 0x1005c7d0 records {id, x0, x1, y0, y1}; the buttons' x from the words'
 * widths, 0x1001ae03 / 0x10003228); 0x10034c60: strictly inside */
static int bm_buttons(shell *s, const char *a, const char *b, int draw)
{
    int w1 = text_w(s->font70, s->font70len, a), x2 = 0x148 + w1 + 0x19, w2 = text_w(s->font70, s->font70len, b);
    if (draw) {
        text_ink(s, s->font70, s->font70len, 0x148, 0x1a4, a, 0);
        text_ink(s, s->font70, s->font70len, x2, 0x1a4, b, 0);
    }
    if (417 < s->my && s->my < 434) {
        if (0x148 < s->mx && s->mx < 0x148 + w1) return 1;
        if (x2 < s->mx && s->mx < x2 + w2) return 2;
    }
    return 0;
}
static int bm_scroll_by(shell *s, int d)   /* the arrows: 0x1001afb8 / 0x1001afde (as 0x10002bad / 0x10002c01) */
{
    s->bm_scroll += d;
    if (s->bm_scroll < 0) { s->bm_scroll = 0; return 0; }
    if (d > 0 && s->nbm - 10 < s->bm_scroll) { s->bm_scroll--; return 0; }
    bm_list_draw(s);
    return 1;
}
static int in_box(const shell *s, int x0, int x1, int y0, int y1) { return x0 < s->mx && s->mx < x1 && y0 < s->my && s->my < y1; }

/* 0x100029c0 (state 11): DATABASE 12 and savegame.dir's bookmarks (0x100031c0) */
static void load_bm_open(shell *s, int from_menu)
{
    push_screen(s);
    if (from_menu) s->back_menu = 1;
    s->screen = SHELL_LOAD_BOOKMARK;
    s->bm_sel = -1;
    s->bm_scroll = 0;
    if (load_picture(s, 12)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: entry 12 does not load");
    s->nbm = s->folder_kind < 0 ? 0 : bm_dir_read(s->folder, s->bm, BM_MAX);
    bm_buttons(s, "Load", "Cancel", 1);
    bm_list_draw(s);
}

/* the bookmark screens' way out (0x10002c97 / 0x1001b659): with 0x1005c7b8 the screen under them again, else with
 * Cancel (or Esc) OPTIONS */
static void bm_close(shell *s, int to_options)
{
    if (s->back_menu) { s->back_menu = 0; pop_screen(s, 1); return; }
    pop_screen(s, 1);
    if (to_options) options_open(s);
}

/* 0xc01d -> 0x10002d80: a bookmark loaded - its .cmp (0x1002bf00: the car and the part list), the mission and its
 * outcome, mode 2, 0x1008e9f4 = 1; then 16 won -> 0xc00d (the car choice, not rebuilt: on to the mission, as
 * between_missions does), salvage off in the bookmark (+0x38 & 2) -> I76PLYR.DEF with it on and 0xc015, mission 12 ->
 * 0xc015, else 0xc017 - both with the option off in I76PLYR.DEF */
static int bm_load(shell *s, const bm_entry *e)
{
    char c[64], p[1200];
    snprintf(c, sizeof c, "%s.cmp", e->file);
    bm_path(s->folder, c, p, sizeof p);
    bm_trip t;
    int r = bm_cmp_read(p, &t);
    if (r) {
        snprintf(s->note, sizeof s->note, r == -2 ? "%s is not a bookmark the port made (the original's .cmp is a memory image the port cannot read)" : "%s cannot be read", c);
        return SHELL_RUN;
    }
    free(s->car);
    s->car = t.car;
    s->carlen = t.carlen;
    s->npart = 0;
    for (int i = 0; i < t.npart && i < 64; i++) {
        trip_part *q = &s->part[s->npart++];
        snprintf(q->name, sizeof q->name, "%s", t.part[i].name);
        q->type = t.part[i].type; q->where = t.part[i].where; q->cond = t.part[i].cond; q->full = t.part[i].full; q->slot = t.part[i].slot;
        snprintf(q->code, sizeof q->code, "%s", t.part[i].code);   /* carry */
    }
    memcpy(s->armour, t.armour, sizeof s->armour);                 /* carry */
    memcpy(s->chassis, t.chassis, sizeof s->chassis);
    s->nvan = 0;
    s->trip = e->mission;
    s->outcome = e->outcome;
    s->mode = 2;
    s->port_list = 0;
    s->from_bm = 1;
    s->built = 0;
    s->touched = 0;
    s->salvage_off = (e->flags & 2) != 0;
    snprintf(s->vehicle, sizeof s->vehicle, "vehscn.vcf");
    plyr_write(s);
    snprintf(s->note, sizeof s->note, "bookmark %s loaded: scene %d", e->file, e->outcome == 1 ? e->mission + 1 : e->mission);
    if (e->mission == 16 && e->outcome == 1) { car_choice(s); return SHELL_RUN; }   /* carry: 0xc00d */
    if (s->salvage_off || e->mission == 12) { notice_screen(s); return SHELL_RUN; }
    salvage_screen(s);
    return SHELL_RUN;
}

/* 0x10002a40 with 0xc004 */
static int load_bm_frame(shell *s)
{
    if (s->state != 1) return SHELL_RUN;
    int b = bm_buttons(s, "Load", "Cancel", 0), lh = bm_line(s);
    if (in_box(s, 201, 221, 158, 176)) bm_scroll_by(s, -1);             /* 0 */
    else if (in_box(s, 201, 221, 413, 430)) bm_scroll_by(s, 1);         /* 1 */
    else if (in_box(s, 185, 452, 179, 408)) {                           /* 2: the line chosen, shown at the top */
        int k = (s->my - 0xb8) / lh + s->bm_scroll;
        if (k < s->nbm) {
            s->bm_sel = k;
            restore(s, 0xb9, 0x80, 0x10e, 0x14);
            char sc[32];
            bm_scene(&s->bm[k], sc, sizeof sc);
            text_ink(s, s->font70, s->font70len, 0xba, 0x84, sc, 0);
            text_ink(s, s->font70, s->font70len, 0x113, 0x84, s->bm[k].name, 0);
        }
    } else if (b == 1) {                                                /* 3: Load -> 0xc01d */
        if (s->bm_sel < 0 || s->bm_sel >= s->nbm) return SHELL_RUN;
        bm_entry e = s->bm[s->bm_sel];
        s->back_menu = 0;
        pop_screen(s, 0);
        return bm_load(s, &e);
    } else if (b == 2) bm_close(s, 1);                                  /* 4: Cancel */
    return SHELL_RUN;
}

/* 0x1001aea0: the name typed - its place (0xb9, 0x80, 0x104, 0x14) cleared, "Scene %d. " (the mission to come) at
 * (0xba, 0x84), the text with its '_' at (0x113, 0x84) */
static void bm_edit_draw(shell *s, int cursor)
{
    restore(s, 0xb9, 0x80, 0x104, 0x14);
    bm_entry cur = { s->trip, "", "", s->outcome, 0 };
    char sc[32], t[BM_NAME + 2];
    bm_scene(&cur, sc, sizeof sc);
    text_ink(s, s->font70, s->font70len, 0xba, 0x84, sc, 0);
    snprintf(t, sizeof t, "%s%s", s->edit, cursor ? "_" : "");
    text_ink(s, s->font70, s->font70len, 0x113, 0x84, t, 0);
}
static void bm_edit_start(shell *s)
{
    s->editing = 1;
    s->over = 0;
    s->edit[0] = 0;
    s->pend.mission = s->trip;                         /* 0x1008b580 = the mission */
    bm_edit_draw(s, 1);
}
static int bm_number(const bm_entry *e) { int n = -1; return sscanf(e->file, "save%d", &n) == 1 ? n : -1; }

/* 0x1001b0a6 on: the typing over - the entry (the one picked, else the new one 0x1008b580) takes the outcome and the
 * salvage bit; a new one gets the number past the highest (0x1001b0d4: "save%3.3d") and joins the list */
static void bm_edit_end(shell *s)
{
    bm_entry *e = s->over ? &s->bm[s->over_idx] : s->pend_idx >= 0 ? &s->bm[s->pend_idx] : &s->pend;
    snprintf(e->name, sizeof e->name, "%s", s->edit);
    e->outcome = s->outcome;
    e->flags = s->salvage_off ? 2u : 0u;
    if (!s->over && s->pend_idx < 0 && s->nbm < BM_MAX) {
        int hi = -1;
        for (int i = 0; i < s->nbm; i++) if (bm_number(&s->bm[i]) > hi) hi = bm_number(&s->bm[i]);
        snprintf(e->file, sizeof e->file, "save%03d", hi + 1);
        s->bm[s->nbm] = *e;
        s->pend_idx = s->nbm++;
    }
    s->editing = 0;
    bm_edit_draw(s, 0);
}

/* 0x1002c220: savegame.dir and save%3.3d.cmp (0x1002bc70) */
static void bm_write(shell *s, int num)
{
    char c[32], p[1200];
    snprintf(c, sizeof c, "save%03d.cmp", num);
    bm_path(s->folder, c, p, sizeof p);
    bm_trip t;
    trip_of(s, &t);
    if (s->folder_kind < 0 || bm_dir_write(s->folder, s->bm, s->nbm) || bm_cmp_write(p, &t))
        snprintf(s->note, sizeof s->note, "the bookmark cannot be written in %.100s", s->folder);
    else snprintf(s->note, sizeof s->note, "bookmark saved: %.120s", p);
    s->bm_done = 1;                                    /* 0x1008b5c0 */
}

/* Save (and the typing ended with Enter): a picked bookmark (0x1008b5bc), or one of the same mission and name as the
 * new one, is asked about - "Overwrite an existing bookmark?" (0x1000fe00 with 0x1001b360), the new entry first out
 * of the list (0x10034b70); no: the screen anew and the typing again */
static void bm_save(shell *s)
{
    int ask = 0;
    if (s->over) ask = 1;
    else if (s->pend_idx >= 0)
        for (int i = 0; i < s->nbm - 1 && !ask; i++)
            if (s->bm[i].mission == s->bm[s->nbm - 1].mission && !strcmp(s->bm[i].name, s->bm[s->nbm - 1].name)) { ask = 1; s->over_idx = i; }
    if (!ask) { if (s->pend_idx >= 0) bm_write(s, bm_number(&s->bm[s->pend_idx])); return; }
    if (s->pend_idx >= 0) {
        memmove(&s->bm[s->pend_idx], &s->bm[s->pend_idx + 1], (size_t)(s->nbm - s->pend_idx - 1) * sizeof s->bm[0]);
        s->nbm--;
        if (s->over_idx > s->pend_idx) s->over_idx--;
        s->pend_idx = -1;
    }
    static const char *const l[1] = { "Overwrite an existing bookmark?" };
    static const short at[1][2] = { { 0x6e, 0x32 } };
    s->over = 1;
    yesno(s, MODAL_OVERWRITE, l, at, 1);
}

/* 0x1001ad30 (state 1): SAVE BOOKMARK - DATABASE 11, the list, the typing begun */
static void save_bm_open(shell *s, int back)
{
    push_screen(s);
    s->back_menu = back;
    s->screen = SHELL_SAVE_BOOKMARK;
    s->bm_scroll = 0;
    s->bm_done = 0;
    s->pend_idx = -1;
    memset(&s->pend, 0, sizeof s->pend);
    if (load_picture(s, 11)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: entry 11 does not load");
    s->nbm = s->folder_kind < 0 ? 0 : bm_dir_read(s->folder, s->bm, BM_MAX);
    bm_buttons(s, "Save", "Cancel", 1);
    bm_list_draw(s);
    bm_edit_start(s);
}

/* 0x1001b390 with 0xc004, and 0x1001aea0's own loop while the name is typed: the arrows, a bookmark picked to write
 * over (0x1001b01b: its mission becomes this one, its name the one typed on), any other press ends the typing */
static int save_bm_frame(shell *s)
{
    if (s->bm_done) { bm_close(s, 0); return SHELL_RUN; }
    if (s->state != 1) return SHELL_RUN;
    int lh = bm_line(s);
    if (s->editing) {
        if (in_box(s, 201, 221, 158, 176)) bm_scroll_by(s, -1);
        else if (in_box(s, 201, 221, 413, 430)) bm_scroll_by(s, 1);
        else if (in_box(s, 185, 452, 179, 408)) {
            int k = (s->my - 0xb8) / lh + s->bm_scroll;
            if (k < s->nbm) {
                s->over = 1;
                s->over_idx = k;
                s->bm[k].mission = s->trip;
                snprintf(s->edit, sizeof s->edit, "%s", s->bm[k].name);
                bm_edit_draw(s, 1);
            }
        } else bm_edit_end(s);
        return SHELL_RUN;
    }
    int b = bm_buttons(s, "Save", "Cancel", 0);
    if (in_box(s, 183, 454, 127, 150)) bm_edit_start(s);                /* 0 */
    else if (in_box(s, 201, 221, 158, 176)) bm_scroll_by(s, -1);        /* 1 */
    else if (in_box(s, 201, 221, 413, 430)) bm_scroll_by(s, 1);         /* 2 */
    else if (b == 1) bm_save(s);                                        /* 4 */
    else if (b == 2) bm_close(s, 1);                                    /* 5 */
    if (s->bm_done) bm_close(s, 0);
    return SHELL_RUN;
}

/* the overwrite question answered */
static void bm_overwrite(shell *s, int yes)
{
    if (yes) { bm_write(s, bm_number(&s->bm[s->over_idx])); s->over = 0; bm_close(s, 0); return; }
    s->over = 0;
    if (load_picture(s, 11)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: entry 11 does not load");
    bm_buttons(s, "Save", "Cancel", 1);
    bm_list_draw(s);
    bm_edit_start(s);
}

void shell_char(shell *s, int c)
{
    if (s->screen != SHELL_SAVE_BOOKMARK || !s->editing || s->modal) return;
    /* 0x10038d60: 0x20 .. 0x7f but '~', a glyph the font has (0x1003c0e0), at most 0x20 characters and the text with
     * its '_' narrower than 0xbe */
    size_t n = strlen(s->edit);
    if (c < 0x20 || c > 0x7f || c == 0x7e || n >= BM_NAME) return;
    char t[BM_NAME + 3];
    snprintf(t, sizeof t, "%s%c_", s->edit, c);
    if (!text_w(s->font70, s->font70len, (char[]){ (char)c, 0 })) return;
    if (text_w(s->font70, s->font70len, t) >= 0xbe) return;
    s->edit[n] = (char)c;
    s->edit[n + 1] = 0;
    bm_edit_draw(s, 1);
}

/* ---- the melee set-up (0x10013040): INSTANT MELEE (state 0, DATABASE 0x18) and SCENARIO (state 1, 0x19) ---- */
static const char *const melee_maps[15][2] = {   /* 0x100605e8: 45 bytes each, the name and at +0x20 the file */
    { "The Crater", "m01.msn" }, { "Dunes", "m02.msn" }, { "Air Base", "m03.msn" }, { "Suburbia", "m04.msn" },
    { "Slick Track", "m05.msn" }, { "Tombstone", "m06.msn" }, { "Hope Springs", "m07.msn" }, { "Creeper Canyon", "m08.msn" },
    { "Mesa Maze", "m09.msn" }, { "Salt Flats", "m10.msn" }, { "Vigilantes' Paradise", "m11.msn" }, { "Night Driver", "m12.msn" },
    { "Dodge", "m13.msn" }, { "Jorczak's Peak", "m14.msn" }, { "A Lot of Asphalt", "m15.msn" } };
static const char *const melee_scen[7][2] = {    /* 0x100608b8 */
    { "Oil Well Well", "s03.msn" }, { "Mondo Burger", "s02.msn" }, { "Seminole", "s04.msn" }, { "Pretty Bus", "s05.msn" },
    { "Race No Shoot", "s06.msn" }, { "Trailer Pk. Madness", "s01.msn" }, { "Milk Toast", "s07.msn" } };
static const char *const driver_names[53] = {    /* 0x10060510 */
    "Torque Daisy", "Flack Driver", "MacRill III", "Thunder Heads", "Sire Screech", "Griffin Farquar", "The Chef",
    "Bob Lemon", "Four Banger", "Highboy", "Jane Brain", "Fire Fly", "Nine Ball", "Dr. Wrinkles", "Sin Dee Racer",
    "Pyre Rider", "Steelwheels", "Buckle Knuckle", "Dualie Dasher", "Mr. Citrus", "Liquid T", "Hell Toupee",
    "Handsome Devil", "Nightmare Fred", "The Black Watch", "Sigh Clone", "Wolf Raider 1", "Wolf Raider 2",
    "Wolf Raider 3", "Wolf Raider 5", "Fatboy", "Gasket Head", "Giggler", "Cromax", "Phil Vegas", "Lillian Chill",
    "Moog Fuel", "Romeo Dare", "Ice Trey", "Radiator Mother", "Blue Llama", "Too Tone", "Adam Sabot", "Brick Baby",
    "Tar Mack", "Mad Hooper", "James Nicely", "Quillery", "Glytch", "Irv", "Wicked", "Redwood", "Zippy" };

static int ms_line(const shell *s) { return line_h(s); }   /* 0x1006b0f0 = font 69's height + 2 */
static int ms_count(const shell *s) { return s->ms_scen ? 7 : 15; }   /* 0x100603c0 / 0x100603c4 (no addon\*.lvl) */
static const char *ms_name(const shell *s, int i) { return s->ms_scen ? melee_scen[i][0] : melee_maps[i][0]; }

/* 0x100160f0's and the + button's new opponent: a name rand() % (names left - 1), taken out; a car rand() % cars */
static void ms_new_slot(shell *s, int k)
{
    int j = s->nnames > 1 ? crand(s) % (s->nnames - 1) : 0;
    snprintf(s->slot[k].name, sizeof s->slot[k].name, "%s", driver_names[s->names[j]]);
    memmove(&s->names[j], &s->names[j + 1], (size_t)(s->nnames - j - 1) * sizeof s->names[0]);
    s->nnames--;
    s->slot[k].car = s->ncars ? crand(s) % s->ncars : 0;
    s->slot[k].variant = 1;
}

/* a slot's car's make / model: the car record's +0 name - the port's: its .VDF's VDFC name */
static void ms_model(shell *s, int k, char *out, size_t n)
{
    char file[32];
    out[0] = 0;
    if (!s->ncars) return;
    snprintf(file, sizeof file, "%s%d.vcf", s->cars[s->slot[k].car], s->slot[k].variant);
    size_t len = 0, vn = 0;
    uint8_t *d = i76fs_read(s->fs, file, &len), *vd = NULL;
    vcf_def v;
    vdf_def vv;
    if (d && !vcf_load(d, len, &v) && (vd = i76fs_read(s->fs, v.vdf, &vn)) && !vdf_load(vd, vn, &vv)) {
        snprintf(out, n, "%s", vv.name);
        vdf_free(&vv);
    }
    free(vd);
    free(d);
}

/* the car panel (0x100167c0, in part): the slot's driver at (0x120, 0x3a); MAKE / MODEL (the car record's +0, here
 * the .VDF's VDFC name) at (0x14a, 0x18f) and VARIANT (+0x14, the .VCF's VCFC name) at (0x124, 0x1a5); the weapons
 * at (0x1d6, 0x3a + line) and the parts from (0x1d6, 0xb1) */
static void ms_car_panel(shell *s)
{
    restore(s, 0x116, 0x3a, 0xaa, 0x12);
    restore(s, 0x1c7, 0x37, 0xa6, 0x6c);
    restore(s, 0xe6, 0xa9, 0x18c, 0x10e);
    int k = s->ms_sel;
    text(s, 0x120, 0x3a, k == 0 ? s->driver : s->slot[k].name);
    if (!s->ncars) return;
    char file[32];
    snprintf(file, sizeof file, "%s%d.vcf", s->cars[s->slot[k].car], s->slot[k].variant);
    size_t n = 0;
    uint8_t *d = i76fs_read(s->fs, file, &n);
    vcf_def v;
    if (!d || vcf_load(d, n, &v)) { free(d); return; }
    text(s, 0x124, 0x1a5, v.name);
    size_t vn = 0;
    uint8_t *vd = i76fs_read(s->fs, v.vdf, &vn);
    vdf_def vv;
    if (vd && !vdf_load(vd, vn, &vv)) { text(s, 0x14a, 0x18f, vv.name); vdf_free(&vv); }
    free(vd);
    int lh = ms_line(s), y = 0x3a;
    for (int w = 0; w < v.nweapon; w++) {
        if (!strcmp(v.weapon[w].gdf, "null")) continue;
        size_t gn = 0;
        uint8_t *gd = i76fs_read(s->fs, v.weapon[w].gdf, &gn);
        gdf_def g;
        int ok = gd && !gdf_load(gd, gn, &g);
        free(gd);
        text(s, 0x1d6, y, ok ? g.name : v.weapon[w].gdf);
        y += lh;
    }
    size_t cn = 0;
    uint8_t *cd = i76fs_read(s->fs, "compnent.cdf", &cn);
    cdf_def c;
    if (cd && !cdf_load(cd, cn, &c)) {
        y = 0xb1;
        if (v.engine < (uint32_t)c.nengine) { text(s, 0x1d6, y, c.engine[v.engine].name); y += lh; }
        if (v.suspension < (uint32_t)c.nsuspension) { text(s, 0x1d6, y, c.suspension[v.suspension].name); y += lh; }
        if (v.brakes < (uint32_t)c.nbrakes) text(s, 0x1d6, y, c.brakes[v.brakes].name);
    }
    free(cd);
    free(d);
}

/* 0x10016550 (instant) / 0x10013288 (scenario): the list from its scroll place, 6 lines, and the chosen one in its box */
static void ms_list_draw(shell *s)
{
    int lh = ms_line(s), x = s->ms_scen ? 0x28 : 0x22;
    if (s->ms_scen) restore(s, 0xb, 0x71, 0xce, 0xa2);
    else restore(s, 0xb, 0x5c, 0xce, 0xb6);
    text(s, x, 0x6d, ms_name(s, s->ms_map));
    for (int i = s->ms_scroll, y = 0x95; i < ms_count(s) && i < s->ms_scroll + 6; i++, y += lh) text(s, x, y, ms_name(s, i));
}

/* the left column (0x1001312a on): the opponents' count "%2.2d" at (0xad, 0x120), the local driver at (0xc, 0x2d),
 * the opponents' names from (0x14, 0x152) */
static void ms_left_draw(shell *s)
{
    if (s->ms_scen) {
        restore(s, 0xb, 0x2c, 0xa0, 0xe);
        text(s, 0xc, 0x2d, s->driver);
        return;
    }
    restore(s, 0xb, 0x27, 0xce, 0x1a4);
    char t[16];
    snprintf(t, sizeof t, "%2.2d", s->ms_nslot - 1);
    text(s, 0xad, 0x120, t);
    text(s, 0xc, 0x2d, s->driver);
    for (int k = 1; k < s->ms_nslot; k++) text(s, 0x14, 0x152 + (k - 1) * ms_line(s), s->slot[k].name);
}

/* fidshell: user.mel (0x1002c470 reads it at the set-up's start, 0x1002c3b0 writes it when the set-up is left by any
 * button but CANCEL - 0x10015405: in an instant melee the driver's name is slot 0's first): 80 bytes - u32 the list
 * entry (0x1006cbe4), u32 the player's car (the record's +0x38), u32 its variant (0x1006c79c -> slot 0), u32 the
 * slots (0x1008a524 - set back to 0 by 0x10012ef4 after reading), char[32] the entry's name (0x1006c7c0), char[32]
 * the driver (0x1008a500); the reader also copies the string at +0x34 to 0x1006c750 (the network set-ups' name,
 * 0x100298b8 - not used by the port). Kept in the save folder (bookmark.h), like I76PLYR.DEF. 0: read */
static int mel_read(shell *s, int *car, int *variant)
{
    char path[1100];
    uint8_t b[80];
    if (s->folder_kind < 0) return -1;
    ctlcfg_path(s->folder, "user.mel", path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    if (n != sizeof b) return -1;
    s->ms_map = (int)rd32(b);
    *car = (int)rd32(b + 4);
    *variant = (int)rd32(b + 8);
    snprintf(s->driver, sizeof s->driver, "%.31s", (const char *)b + 0x30);
    return 0;
}
static void mel_write(shell *s)
{
    char path[1100];
    uint8_t b[80];
    memset(b, 0, sizeof b);
    if (s->folder_kind < 0) return;
    wr32le(b, (uint32_t)s->ms_map);
    wr32le(b + 4, (uint32_t)s->slot[0].car);
    wr32le(b + 8, (uint32_t)s->slot[0].variant);
    wr32le(b + 0xc, (uint32_t)s->ms_nslot);
    snprintf((char *)b + 0x10, 32, "%s", s->ms_scen ? melee_scen[s->ms_map][0] : melee_maps[s->ms_map][0]);
    snprintf((char *)b + 0x30, 32, "%s", s->ms_scen ? s->driver : s->slot[0].name);
    ctlcfg_path(s->folder, "user.mel", path, sizeof path);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite(b, 1, sizeof b, f);
    fclose(f);
}

static void melee_setup(shell *s, int scenario)
{
    s->screen = SHELL_MELEE_SETUP;
    s->focus = -1;
    s->key_ptr = 0;
    s->ms_scen = scenario;
    s->mode = scenario ? 4 : 3;                        /* block +0x20 */
    {   /* fidshell: 0x10012d90 runs at every entry (INSTANT MELEE, SCENARIO, after a melee mission, CANCEL ...) */
        /* 0x10012d90: user.mel (0x1002c470), else the player "Unnamed", the first map, variant 1, car 0 (block +0x38);
         * 0x10015520: I76CAR.DEF's cars (u32 count, 28-byte records, the name at +0xc); 0x100160f0: the names, two
         * slots */
        s->ms_init = 1;
        snprintf(s->driver, sizeof s->driver, "Unnamed");
        int mel_car = 0, mel_var = 1;
        if (mel_read(s, &mel_car, &mel_var)) s->ms_map = 0;
        size_t n = 0;
        uint8_t *d = i76fs_read(s->fs, "i76car.def", &n);
        s->ncars = 0;
        if (d && n >= 4)
            for (uint32_t i = 0; i < rd32(d) && 4 + (size_t)(i + 1) * 28 <= n && s->ncars < 64; i++)
                snprintf(s->cars[s->ncars++], sizeof s->cars[0], "%.16s", (const char *)d + 4 + (size_t)i * 28 + 12);
        free(d);
        s->nnames = 53;
        for (int i = 0; i < 53; i++) s->names[i] = i;
        s->ms_nslot = 2;
        s->ms_sel = 0;
        s->slot[0].car = mel_car >= 0 && mel_car < s->ncars ? mel_car : 0;
        s->slot[0].variant = mel_var;
        snprintf(s->slot[0].name, sizeof s->slot[0].name, "%s", s->driver);
        ms_new_slot(s, 1);
    }
    if (s->ms_map >= ms_count(s) || s->ms_map < 0) s->ms_map = 0;
    s->ms_scroll = 0;
    if (load_picture(s, scenario ? 0x19 : 0x18)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: the melee set-up does not load");
    ms_left_draw(s);
    ms_list_draw(s);
    ms_car_panel(s);
}

/* ENTER AREA (0x10013ce0 / 0x10013f0b): the player's car ("%s%d.vcf" of its slot), the opponents for multicar.def
 * (0x10025b30), the mode and the map's .msn; then 0xc010, the launch */
static int melee_start(shell *s)
{
    char nm[16];
    snprintf(nm, sizeof nm, "%.13s%d", s->ncars ? s->cars[s->slot[0].car] : "valepre", s->slot[0].variant);
    memcpy(s->melee_player, nm, sizeof nm);
    s->melee_n = 0;
    for (int k = 1; !s->ms_scen && k < s->ms_nslot && k <= 7; k++) {
        snprintf(nm, sizeof nm, "%.13s%d", s->cars[s->slot[k].car], s->slot[k].variant);
        memcpy(s->melee_opp[s->melee_n++], nm, sizeof nm);
    }
    char car[24];
    snprintf(car, sizeof car, "%s.vcf", s->melee_player);
    memcpy(s->vehicle, car, sizeof car);
    snprintf(s->mission, sizeof s->mission, "%s", s->ms_scen ? melee_scen[s->ms_map][1] : melee_maps[s->ms_map][1]);
    s->mode = s->ms_scen ? 4 : 3;
    ms_model(s, 0, s->melee_model, sizeof s->melee_model);   /* block +0x2e */
    s->port_list = 0;
    mel_write(s);   /* fidshell: 0x1001544f */
    return launch(s);
}

/* 0x100136c7 with 0xc004, as far as rebuilt: the list and its arrows (scenario 0 - 2, instant 11 - 13), - / + (8 / 9),
 * ENTER AREA (6), CANCEL (15: 0x10012d90 again, the main menu) */
static int melee_setup_frame(shell *s)
{
    if (s->state != 1) return SHELL_RUN;
    int lh = ms_line(s), sc = s->ms_scen;
    if (in_box(s, 31, 216, 150, 270)) {                                 /* 0 / 11: a line of the list */
        int k = (s->my - 0x97) / lh + s->ms_scroll;
        if (k != s->ms_map && k < ms_count(s) && k - s->ms_scroll < 6) { s->ms_map = k; ms_list_draw(s); }
    } else if (in_box(s, 9, 27, 128, 144)) {                            /* 1 / 12 */
        if (--s->ms_scroll < 0) s->ms_scroll = 0;
        ms_list_draw(s);
    } else if (in_box(s, 9, 27, 250, 268)) {                            /* 2 / 13 */
        s->ms_scroll++;
        if (s->ms_scroll >= ms_count(s) || ms_count(s) < 6) s->ms_scroll--;
        ms_list_draw(s);
    } else if (!sc && in_box(s, 150, 166, 288, 303)) {                  /* 8: - (0x100142ef): the last slot's name back */
        if (s->ms_nslot > 1) {
            s->ms_nslot--;
            for (int i = 0; i < 53; i++)
                if (!strcmp(driver_names[i], s->slot[s->ms_nslot].name) && s->nnames < 53) { s->names[s->nnames++] = i; break; }
            if (s->ms_sel == s->ms_nslot) { s->ms_sel = s->ms_nslot - 1; ms_car_panel(s); }
            ms_left_draw(s);
            ms_list_draw(s);
        }
    } else if (!sc && in_box(s, 198, 213, 288, 303)) {                  /* 9: + (0x1001453b): up to 8 slots */
        if (s->ms_nslot < 8) {
            ms_new_slot(s, s->ms_nslot);
            s->ms_nslot++;
            ms_left_draw(s);
            ms_list_draw(s);
        }
    } else if (in_box(s, 229, 369, 453, 471)) return melee_start(s);    /* 6: ENTER AREA */
    else if (in_box(s, 489, 630, 453, 471)) { main_menu(s); return SHELL_RUN; }   /* 15: CANCEL -> 0xc00e */
    else if (in_box(s, 610, 621, 400, 415) || in_box(s, 437, 449, 419, 434) || in_box(s, 456, 616, 422, 435) ||
             in_box(s, 12, 165, 44, 58) || in_box(s, 173, 213, 46, 57) || (!sc && in_box(s, 9, 215, 335, 454)))
        snprintf(s->note, sizeof s->note, "the melee set-up's car, variant, chassis, name and opponent choices (0x100136c7 cases 3 - 5, 7, 10, 14) are not in the port");
    return SHELL_RUN;
}

/* 0x1003bb50 (0xc025): STANDINGS - DATABASE 28 and NSCR.DAT's rows (0x1003be80), each the driver at (0x20, y), the
 * model at (0xbf, y), deaths (+0x48) at (0x1b4, y), kills (+0x4c) at (0x1f4, y), score (+0x50) at (0x229, y) in font 69
 * (itoa 0x10046a90), y from 0x46 by 0x18 */
static void standings_open(shell *s)
{
    s->screen = SHELL_STANDINGS;
    s->focus = -1;
    s->key_ptr = 0;
    if (load_picture(s, 0x1c)) snprintf(s->note, sizeof s->note, "DATABASE.MW2: entry 28 does not load");
    s->nst = s->folder_kind < 0 ? 0 : bm_nscr_read(s->folder, s->st, 16);
    for (int i = 0, y = 0x46; i < s->nst; i++, y += 0x18) {
        char t[16];
        text(s, 0x20, y, s->st[i].name);
        text(s, 0xbf, y, s->st[i].model);
        snprintf(t, sizeof t, "%d", (int)s->st[i].deaths);
        text(s, 0x1b4, y, t);
        snprintf(t, sizeof t, "%d", (int)s->st[i].kills);
        text(s, 0x1f4, y, t);
        snprintf(t, sizeof t, "%d", (int)s->st[i].score);
        text(s, 0x229, y, t);
    }
}

/* 0x1003bcb0 with 0xc004: DONE {249..389, 455..472} (0x10034d20) posts 0xc026 -> 0x10013040 in the state it had (the
 * instant melee's set-up) */
static int standings_frame(shell *s)
{
    if (s->state == 1 && in_box(s, 249, 389, 455, 472)) melee_setup(s, 0);
    return SHELL_RUN;
}

void shell_melee_result(shell *s, int deaths, int kills, long score)
{
    /* I76.EXE 0x463670 in a single-player melee: NSCR.DAT anew with one record - the driver (0x403130), the model
     * (0x403160), +0x44 0, deaths (the player's vehicle +0x454 & 0x8020), kills, score (0x407340) */
    bm_standing r;
    memset(&r, 0, sizeof r);
    snprintf(r.name, sizeof r.name, "%s", s->driver);
    snprintf(r.model, sizeof r.model, "%s", s->melee_model);
    r.deaths = deaths ? 1u : 0u;
    r.kills = (uint32_t)(kills & 0xffff);
    r.score = (uint32_t)score;
    if (s->folder_kind < 0 || bm_nscr_write(s->folder, &r, 1)) snprintf(s->note, sizeof s->note, "NSCR.DAT cannot be written");
}

const char *shell_save_folder(const shell *s, int *kind)
{
    if (kind) *kind = s->folder_kind;
    return s->folder;
}

void shell_options(const shell *s, uint8_t detail[14], uint32_t *flags)
{
    if (detail) memcpy(detail, s->plyr.detail, 14);
    if (flags) *flags = s->plyr.flags;
}

void shell_set_dash3d(shell *s, int dash3d)
{
    /* I76.EXE 0x402562 -> 0x44d7b0: the record, the detail bytes (0x5e14d8 among them) and the rest, as the game has
     * them, back into I76PLYR.DEF */
    if (!bm_plyr_read(s->folder, &s->plyr)) s->salvage_off = (s->plyr.flags & 2) != 0;
    s->plyr.detail[8] = dash3d ? 1 : 0;
    if (s->folder_kind >= 0) bm_plyr_write(s->folder, &s->plyr);
}

int shell_melee_cars(const shell *s, char player[16], char opp[7][16], unsigned *seed, const char **driver)
{
    if (s->melee_n < 0) return -1;
    if (player) snprintf(player, 16, "%s", s->melee_player);
    for (int i = 0; opp && i < s->melee_n; i++) snprintf(opp[i], 16, "%s", s->melee_opp[i]);
    if (seed) *seed = s->rnd;
    if (driver) *driver = s->driver;
    return s->melee_n;
}

shell *shell_new(i76fs *fs, int dev_list, char *err, size_t errn)
{
    shell *s = calloc(1, sizeof *s);
    if (!s) { snprintf(err, errn, "out of memory"); return NULL; }
    s->db = i76fs_read(fs, "DATABASE.MW2", &s->dblen);
    if (!s->db || s->dblen < 8) { snprintf(err, errn, "DATABASE.MW2 (the shell's pictures) is not in the game folder"); shell_free(s); return NULL; }
    s->count = (int)rd32(s->db);
    if (s->count <= 0 || (size_t)s->count * 4 + 4 > s->dblen) { snprintf(err, errn, "DATABASE.MW2: bad header"); shell_free(s); return NULL; }
    s->shp = shell_db_entry(s, 0x3e, 0, &s->shplen);
    if (!s->shp || s->shplen < 8 || memcmp(s->shp, "1.10", 4)) { snprintf(err, errn, "DATABASE.MW2: entry 62 is not a shape file"); shell_free(s); return NULL; }
    s->dev_list = dev_list;
    s->fs = fs;
    s->rnd = 1;
    /* ShellMain's fonts (0x1003c040): DATABASE 69 is 0x10068c10, the lists' and dialogs' font; the dialogs' frames
     * DATABASE 36 (0x10010f80), the condition bars 33 - 35 (0x10034eb0); all used as stored (0x1001a7d0) */
    s->font = shell_db_entry(s, 69, 0, &s->fontlen);
    s->dlg = shell_db_entry(s, 36, 0, &s->dlglen);
    s->font71 = shell_db_entry(s, 71, 0, &s->font71len);
    for (int i = 0; i < 3; i++) s->bars[i] = shell_db_entry(s, 33 + i, 0, &s->barlen[i]);
    /* shell3: DATABASE 70 (0x10068c14); the save folder (bookmark.h); I76PLYR.DEF (ShellMain -> 0x10039e20) */
    s->font70 = shell_db_entry(s, 70, 0, &s->font70len);
    s->font68 = shell_db_entry(s, 68, 0, &s->font68len);   /* detail: 0x10068c08 */
    s->folder_kind = bm_folder(i76fs_dir(fs), s->folder, sizeof s->folder);
    bm_plyr_defaults(&s->plyr);
    if (s->folder_kind >= 0 && !bm_plyr_read(s->folder, &s->plyr)) s->salvage_off = (s->plyr.flags & 2) != 0;
    s->melee_n = -1;
    s->pend_idx = -1;
    s->trip = 1;          /* 0x4a80dc's initial value */
    s->outcome = 5;       /* 0x4a80f4's */
    s->hot = s->focus = -1;
    s->kx = s->ky = -1;
    snprintf(s->mission, sizeof s->mission, "t01.msn");
    /* ShellMain with outcome 5 posts 0xc00e */
    main_menu(s);
    return s;
}

void shell_free(shell *s)
{
    if (!s) return;
    free(s->db);
    free(s->shp);
    free(s->font);
    free(s->dlg);
    free(s->choice);   /* carry */
    free(s->rtime);    /* fidshell */
    free(s->font71);
    free(s->font70);
    free(s->font68);
    free(s->cc);   /* igmenu */
    for (int i = 0; i < 3; i++) free(s->bars[i]);
    free(s->car);
    free(s->trip4);
    free(s);
}

void shell_pointer(shell *s, int x, int y, int left_down)
{
    if (x != s->rx || y != s->ry) s->key_ptr = 0;   /* the real mouse moved: it has the pointer again */
    s->rx = x;
    s->ry = y;
    s->down = left_down;
}

/* shell3: the port's keys on its screens - Esc does what the original's 0x10038640 == 3 does there (OPTIONS / its
 * pages close, the bookmark screens go to OPTIONS, typing ends); on SAVE BOOKMARK while a name is typed Enter ends it
 * and saves (0x10038d60 returning 1); elsewhere the arrows put the pointer on the screen's buttons in turn and Enter
 * clicks there. 1: the key was taken */
static int shell3_key(shell *s, int key)
{
    int sc = s->screen;
    if (sc == SHELL_STANDINGS && !s->modal) {   /* the port's: Enter or Esc is DONE */
        if (key == SHELL_KEY_ENTER || key == SHELL_KEY_ESC) melee_setup(s, 0);
        return 1;
    }
    if (s->modal || (sc != SHELL_OPTIONS && sc != SHELL_PLAY_OPTIONS && sc != SHELL_EXIT_ASK && sc != SHELL_LOAD_BOOKMARK &&
                     sc != SHELL_SAVE_BOOKMARK && sc != SHELL_MELEE_SETUP)) return 0;
    if (sc == SHELL_SAVE_BOOKMARK && s->editing) {
        if (key == SHELL_KEY_ENTER) { bm_edit_end(s); bm_save(s); }
        else if (key == SHELL_KEY_ESC) bm_edit_end(s);
        return 1;
    }
    if (key == SHELL_KEY_ESC) {
        if (sc == SHELL_OPTIONS) pop_screen(s, 1);
        else if (sc == SHELL_PLAY_OPTIONS || sc == SHELL_EXIT_ASK) { pop_screen(s, 0); options_open(s); }
        else if (sc == SHELL_MELEE_SETUP) main_menu(s);
        else { s->back_menu = 0; pop_screen(s, 1); options_open(s); }
        return 1;
    }
    if (key == SHELL_KEY_ENTER) { if (s->key_ptr) s->key_press = 1; return 1; }
    short spot[24][2];
    int n = 0;
    if (sc == SHELL_OPTIONS || sc == SHELL_PLAY_OPTIONS || sc == SHELL_EXIT_ASK) {
        for (const dlg_item *it = dlg_table(s); it->x >= 0 && n < 24; it++) {
            if (it->kind == DI_TEXT) continue;
            int w, h;
            dlg_rect(s, it, &w, &h);
            spot[n][0] = (short)(it->x + (w > 2 ? w / 2 : 1));
            spot[n++][1] = (short)(it->y + (h > 2 ? h / 2 : 1));
        }
    } else if (sc == SHELL_LOAD_BOOKMARK || sc == SHELL_SAVE_BOOKMARK) {
        int lh = bm_line(s), w1 = text_w(s->font70, s->font70len, sc == SHELL_LOAD_BOOKMARK ? "Load" : "Save");
        if (sc == SHELL_SAVE_BOOKMARK) { spot[n][0] = 300; spot[n++][1] = 138; }
        for (int i = s->bm_scroll; i < s->nbm && i < s->bm_scroll + 10 && n < 20; i++) {
            spot[n][0] = 300;
            spot[n++][1] = (short)(0xb8 + (i - s->bm_scroll) * lh + 4);
        }
        spot[n][0] = (short)(0x148 + w1 / 2); spot[n++][1] = 425;
        spot[n][0] = (short)(0x148 + w1 + 0x19 + 10); spot[n++][1] = 425;
    } else {
        int lh = ms_line(s);
        for (int i = s->ms_scroll; i < ms_count(s) && i < s->ms_scroll + 6; i++) {
            spot[n][0] = 100;
            spot[n++][1] = (short)(0x97 + (i - s->ms_scroll) * lh + 2);
        }
        if (!s->ms_scen) { spot[n][0] = 158; spot[n++][1] = 295; spot[n][0] = 205; spot[n++][1] = 295; }
        spot[n][0] = 299; spot[n++][1] = 462;
        spot[n][0] = 559; spot[n++][1] = 462;
    }
    if (!n) return 1;
    int back = key == SHELL_KEY_UP || key == SHELL_KEY_LEFT;
    int k = s->focus < 0 || s->focus >= n ? (back ? 0 : n - 1) : s->focus;
    k = (k + (back ? n - 1 : 1)) % n;
    s->focus = k;
    s->kx = spot[k][0];
    s->ky = spot[k][1];
    s->key_ptr = 1;
    return 1;
}

/* the port's keyboard: the arrows move a pointer from button to button (the main menu: through the ones that answer,
 * in their order; the mission list: up and down a column, left and right across), Enter clicks, Esc clicks on
 * nothing (closing the open sub-menus) or leaves the mission list for the main menu */
void shell_key(shell *s, int key)
{
    if (key == SHELL_KEY_BACK) {   /* shell3: Backspace in the bookmark's name (0x10038f39) */
        size_t n = strlen(s->edit);
        if (s->screen == SHELL_SAVE_BOOKMARK && s->editing && !s->modal && n) { s->edit[n - 1] = 0; bm_edit_draw(s, 1); }
        return;
    }
    if (pg_key(s, key)) return;   /* detail */
    if (cc_key(s, key)) return;   /* igmenu */
    if (shell3_key(s, key)) return;
    if (s->screen == SHELL_MAIN_MENU) {
        if (key == SHELL_KEY_ESC) { s->kx = 0; s->ky = 0; s->key_ptr = 1; s->key_press = 1; return; }
        if (key == SHELL_KEY_ENTER) { if (s->key_ptr) s->key_press = 1; return; }
        if (!s->nlist) return;
        int k = 0;
        while (k < s->nlist && s->list[k] != s->focus) k++;
        if (k == s->nlist) k = key == SHELL_KEY_UP || key == SHELL_KEY_LEFT ? 0 : -1;
        k = (k + (key == SHELL_KEY_UP || key == SHELL_KEY_LEFT ? s->nlist - 1 : 1)) % s->nlist;
        s->focus = s->list[k];
        s->kx = (s->w[s->focus].x0 + s->w[s->focus].x1) / 2;
        s->ky = (s->w[s->focus].y0 + s->w[s->focus].y1) / 2;
        s->key_ptr = 1;
    } else if (s->modal || s->screen == SHELL_SALVAGE || s->screen == SHELL_NOTICE || s->screen == SHELL_REPAIR) {
        /* the port's keys between missions: the arrows go round the screen's buttons (or the dialog's), Enter clicks */
        static const short salv_k[2][2] = { { 401, 459 }, { 560, 459 } }, note_k[2][2] = { { 239, 282 }, { 377, 282 } },
            rep_k[3][2] = { { 239, 459 }, { 399, 459 }, { 560, 459 } }, yn_k[2][2] = { { 393, 258 }, { 450, 258 } },
            hint_k[1][2] = { { 0xb3 + 0x77 + 0x15, 0xc2 + 0x3d + 8 } };
        int note = s->modal == MODAL_HINT2 || s->modal == MODAL_FORM_NOTE;
        const short (*t)[2] = note ? hint_k : s->modal ? yn_k : s->screen == SHELL_SALVAGE ? salv_k
            : s->screen == SHELL_NOTICE ? note_k : rep_k;
        int nt = note ? 1 : s->modal ? 2 : s->screen == SHELL_REPAIR ? 3 : 2;
        if (key == SHELL_KEY_ENTER) { if (s->key_ptr) s->key_press = 1; return; }
        if (key == SHELL_KEY_ESC) return;
        int k = s->focus < 0 || s->focus >= nt ? (key == SHELL_KEY_UP || key == SHELL_KEY_LEFT ? 0 : nt - 1) : s->focus;
        k = (k + (key == SHELL_KEY_UP || key == SHELL_KEY_LEFT ? nt - 1 : 1)) % nt;
        s->focus = k;
        s->kx = t[k][0];
        s->ky = t[k][1];
        s->key_ptr = 1;
    } else if (s->screen == SHELL_MISSION_LIST) {
        if (key == SHELL_KEY_ESC) { main_menu(s); return; }
        if (key == SHELL_KEY_ENTER) { if (s->key_ptr) s->key_press = 1; return; }
        int k = s->focus < 0 || s->focus >= 34 ? 0 : s->focus;
        if (s->key_ptr) {
            if (key == SHELL_KEY_DOWN) k = (k + 1) % 34;
            if (key == SHELL_KEY_UP) k = (k + 33) % 34;
            if (key == SHELL_KEY_RIGHT) k = k < 8 ? k + 8 : k < 17 ? 17 + (k - 8 < 7 ? k - 8 : 6) : k < 24 ? 24 + (k - 17) : k;
            if (key == SHELL_KEY_LEFT) k = k >= 24 ? 17 + (k - 24 < 7 ? k - 24 : 6) : k >= 17 ? 8 + (k - 17) : k >= 8 ? k - 8 : k;
        }
        s->focus = k;
        s->kx = (devlist[k][0] + devlist[k][2]) / 2;
        s->ky = (devlist[k][1] + devlist[k][3]) / 2;
        s->key_ptr = 1;
    }
}

int shell_frame(shell *s)
{
    /* 0x1001f380: where the pointer is, and the left button's state against the last frame's */
    s->mx = s->key_ptr ? s->kx : s->rx;
    s->my = s->key_ptr ? s->ky : s->ry;
    int down = s->down;
    if (s->key_press == 1) { down = 1; s->key_press = 2; }      /* Enter: the button down this frame, up the next */
    else if (s->key_press == 2) { down = 0; s->key_press = 0; }
    s->state = down ? (s->was_down ? 2 : 1) : 0;
    s->was_down = down;
    if (s->screen != SHELL_CONTROLS) s->nev = 0;   /* igmenu: presses count only on Control Configuration */
    if (s->modal) {   /* a dialog's own loop (0x1000fe00 / 0x1000fb10) */
        int kind = s->modal, r = modal_frame(s);
        if (r < 0) return SHELL_RUN;
        if (kind == MODAL_LEAVE_SALVAGE) { if (r) salvage_accept(s); }
        else if (kind == MODAL_LEAVE_FIELD) { if (r) return trip_launch(s); salvage_screen(s); }
        else if (kind == MODAL_HINT2) repair_form(s);
        else if (kind == MODAL_OVERWRITE) bm_overwrite(s, r);               /* shell3 */
        else if (kind == MODAL_CHEAT) {                                     /* shell3: 0x10021972 */
            if (r) plyr_write(s);
            pop_screen(s, 0);
            if (r) options_open(s); else play_options_open(s);
        }
        return SHELL_RUN;
    }
    if (s->screen == SHELL_MAIN_MENU) return main_menu_frame(s);
    if (s->screen == SHELL_MISSION_LIST) return mission_list_frame(s);
    if (s->screen == SHELL_SALVAGE) {
        int r = salvage_frame(s);
        if (r < 0) { salvage_accept(s); return SHELL_RUN; }
        return r;
    }
    if (s->screen == SHELL_REPAIR) return repair_frame(s);
    if (s->screen == SHELL_NOTICE) return notice_frame(s);
    if (s->screen == SHELL_CAR_CHOICE) return car_choice_frame(s);   /* carry */
    /* shell3 */
    if (s->screen == SHELL_OPTIONS) return options_frame(s);
    if (s->screen == SHELL_PLAY_OPTIONS) return play_options_frame(s);
    if (s->screen == SHELL_EXIT_ASK) return exit_ask_frame(s);
    if (s->screen == SHELL_GRAPHIC_DETAIL || s->screen == SHELL_AUDIO) return pg_frame(s);   /* detail */
    if (s->screen == SHELL_CONTROLS) { int r = cc_frame(s); s->nev = 0; return r; }          /* igmenu */
    if (s->screen == SHELL_LOAD_BOOKMARK) return load_bm_frame(s);
    if (s->screen == SHELL_SAVE_BOOKMARK) return save_bm_frame(s);
    if (s->screen == SHELL_MELEE_SETUP) return melee_setup_frame(s);
    if (s->screen == SHELL_STANDINGS) return standings_frame(s);
    return SHELL_RUN;
}

int shell_screen(const shell *s) { return s->screen; }
const char *shell_mission(const shell *s) { return s->mission; }
const char *shell_vehicle(const shell *s) { return s->vehicle; }

const char *shell_note(shell *s)
{
    static char last[160];
    snprintf(last, sizeof last, "%s", s->note);
    s->note[0] = 0;
    return last;
}

/* ShellMain called again after a mission (0x100264c0 from 0x1002672b): outcome 5 or "a01.msn" -> the main menu. In
 * the T.R.I.P. (mode 2): 2 -> the main menu; 8 -> 0xc01e; 1 -> after mission 17 0xc008 (the ending, not in the
 * port: the main menu); after mission 4 with salvage on "trip4.spc" (saved by the form's DONE after mission 3) is
 * loaded and 0xc017 opens at once - without it "You must play trip 3 before trip 4" and ShellMain quits; else
 * 0xc01e (between_missions). 0 (lost) posts no screen (the port: the main menu). Melee modes 3 - 5 go to their own
 * set-up screens (not in the port: the main menu) */
int shell_mission_ended(shell *s, int outcome)
{
    s->outcome = outcome;
    s->was_down = 0;   /* a new ShellMain makes a new mouse object (0x1001f1c0): no button held */
    s->key_press = 0;
    s->modal = MODAL_NONE;
    s->editing = 0;
    /* shell3: ShellMain reads I76PLYR.DEF each time (0x10039e20) - the game wrote it after the mission (0x44d7b0) */
    if (!bm_plyr_read(s->folder, &s->plyr)) s->salvage_off = (s->plyr.flags & 2) != 0;
    /* shell3: the melee modes go back to their set-up (4 -> 0xc024; 3 -> 0xc025 = 0x1003bb50, not rebuilt: the
     * set-up again) */
    if (outcome != 5 && (s->mode == 3 || s->mode == 4)) {
        if (s->mode == 3) standings_open(s);           /* 0xc025: STANDINGS */
        else melee_setup(s, 1);                        /* 0xc024 */
        return SHELL_RUN;
    }
    if (outcome != 5 && strcmp(s->mission, "a01.msn") && s->mode == 2 && !s->port_list) {
        if (outcome == SHELL_WON && s->trip == 17)
            snprintf(s->note, sizeof s->note, "the T.R.I.P.'s ending (0xc008) is not in the port");
        else if (outcome == SHELL_WON && s->trip == 4 && !s->salvage_off) {
            if (!s->trip4) trip4_read(s);                /* shell3: "trip4.spc" from the save folder (0x1002bf00) */
            if (!s->trip4) { snprintf(s->note, sizeof s->note, "Error: You must play trip 3 before trip 4"); return SHELL_QUIT; }
            free(s->car);
            s->car = malloc(s->trip4len);
            if (s->car) { memcpy(s->car, s->trip4, s->trip4len); s->carlen = s->trip4len; }
            s->touched = 0;
            s->built = 0;
            car_parts(s);
            salvage_screen(s);
            return SHELL_RUN;
        } else if (outcome == SHELL_WON || outcome == 8) {
            s->mode = 1;                                 /* shell3: 0x10026927 - the record's mode 1, I76PLYR.DEF */
            plyr_write(s);
            s->mode = 2;
            return between_missions(s);
        }
    }
    s->port_list = 0;
    main_menu(s);
    return SHELL_RUN;
}

void shell_rgb(const shell *s, uint8_t *rgb)
{
    for (int i = 0; i < SHELL_W * SHELL_H; i++) memcpy(rgb + (size_t)i * 3, s->pal + s->pix[i] * 3, 3);
}

int shell_script(shell *s, const char *script, void (*shot)(void *ctx, shell *s), void *ctx)
{
    int r = SHELL_RUN;
    const char *p = script;
    while (p && *p) {
        while (*p == ' ') p++;
        if (!*p) break;
        if (r != SHELL_RUN && !(r == SHELL_LAUNCH && (!strncmp(p, "o:", 2) || !strncmp(p, "v:", 2)))) break;   /* "o:n" (and carry's "v:") go on past a launch */
        int x = 0, y = 0, n = 0, frames = 1;
        char key[16] = "";
        if (sscanf(p, "m:%d,%d", &x, &y) == 2) shell_pointer(s, x, y, 0);
        else if (sscanf(p, "c:%d,%d", &x, &y) == 2) {
            shell_pointer(s, x, y, 1);
            r = shell_frame(s);
            shell_pointer(s, x, y, 0);
        } else if (sscanf(p, "k:%15[a-z]", key) == 1) {
            static const char *names[7] = { "up", "down", "left", "right", "enter", "esc", "back" };
            for (int k = 0; k < 7; k++) if (!strcmp(key, names[k])) shell_key(s, k);
            frames = 2;
        } else if (sscanf(p, "f:%d", &n) == 1) frames = n;
        else if (!strncmp(p, "t:", 2)) {   /* shell3: characters typed, '~' a space */
            for (const char *c = p + 2; *c && *c != ' '; c++) shell_char(s, *c == '~' ? ' ' : *c);
        }
        else if (sscanf(p, "o:%d", &n) == 1) { r = shell_mission_ended(s, n); frames = 0; }   /* a mission ended */
        else if (!strncmp(p, "v:", 2)) {   /* carry: a file as the game's vehscn.vsf (what I76.EXE wrote after a mission) */
            char path[512];
            size_t k = 0, len = 0;
            for (const char *q = p + 2; *q && *q != ' ' && k + 1 < sizeof path; q++) path[k++] = *q;
            path[k] = 0;
            FILE *f = fopen(path, "rb");
            uint8_t *d = f ? malloc(1 << 16) : NULL;
            if (d) len = fread(d, 1, 1 << 16, f);
            if (f) fclose(f);
            if (d && len) i76fs_put(s->fs, "vehscn.vsf", d, len);
            free(d);
            frames = 0;
        }
        else if (*p == 'p') { frames = 0; if (shot) shot(ctx, s); }
        else if (sscanf(p, "r:%d,%d", &x, &y) == 2) { shell_pointer(s, x, y, 0); shell_control(s, INPUT_MOUSE, 2); }   /* igmenu: a right click */
        else if (sscanf(p, "kc:%d", &n) == 1) shell_control(s, INPUT_KEYBOARD, n);   /* igmenu: a key by its channel (input.h) */
        for (int k = 0; k < frames && r == SHELL_RUN; k++) r = shell_frame(s);
        while (*p && *p != ' ') p++;
    }
    return r;
}
