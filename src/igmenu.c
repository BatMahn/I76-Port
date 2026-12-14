/*
 * igmenu.c - the in-game menu (I76.EXE 0x44b8f0 .. 0x44df90); igmenu.h and docs/DECOMP.md "The in-game menu (the
 * igmenu work)" say where each part was read from.
 */
#include "igmenu.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tex.h"
#include "ttf.h"

/* ---- the original's records ---- */

typedef struct { int x0, y0, x1, y1; } rect;
typedef struct item item;
typedef int (*handler)(igmenu *m, item *it, int ev);
/* an item, 0x3c bytes: +0 flags, +4 label, +8 handler, +0xc layout row, +0x10 values, +0x14 value names, +0x18 value,
 * +0x1c the label's rectangle, +0x2c the value's (both copied from the layout row by 0x44ce70) */
struct item {
    int flags;
    const char *label;
    handler h;
    int row, count;
    const char *const *names;
    int value;
    rect lab, val;
};
/* item flags (+0): 0x200 a main entry, 2 / 4 a button, 8 an option, 0x10 a line of text, 0x40 a check box, 0x80 a
 * row of marks (the sound levels), 0x100 a number; 0x400 the other text font; 0x800 the screen mode (event 2 steps
 * it); 0x1000 the values start at 1; 0x2000 the last value wraps round; 0x4000 1 is shown as a number, not "Off" */

enum { P_MAIN, P_ABORT, P_PLAY, P_GRAPHIC, P_AUDIO, P_EXIT, P_CHEATER, P_END /* fixes: 0x4da958 */, P_COUNT };
/* a page header: +0 the page Cancel / Done / No go back to (0: the menu closes), +8 the background's name,
 * +0x18 / +0x1c the items, +0x20 the item drawn selected, +0x24 the page's code (0x44bc40) */
typedef struct {
    int parent;
    const char *map;
    item *items;
    int n, sel, code;
} page;

struct igmenu {
    i76fs *fs;
    uint8_t pal[768];
    char folder[1024];
    int have_folder;
    /* the art: the backgrounds (one per page) and the check mark x1.map (0x5e13a8 / 0x5e143c) */
    tex_image *bg[P_COUNT], *check;
    /* the fonts (0x44bc40: 0x5e13bc, 0x5e13c4, 0x5e13c8, 0x5e13cc, 0x5e13d0, 0x5e13d4, 0x5e13c0) */
    ttf *lee, *arial;
    ttf_size font[7];
    uint8_t ink, pen, brush;   /* SetTextColor 0x02101010, the black pen, GRAY_BRUSH - as the picture's nearest */
    /* the pages and their items (the original's are static data: their values and selections stay between openings) */
    page pg[P_COUNT];
    item it_main[5], it_abort5[5], it_abort4[4], it_play[8], it_gfx[14], it_audio[6], it_exit[4], it_cheat[3];
    item it_end[6];            /* fixes: the end page's (0x4da6c0 / 0x4da828) */
    int end_page;              /* fixes: opened by 0x44dc80 - its close function is 0x44dd80 */
    int cur;                   /* 0x5e1390, -1 when closed */
    int open;                  /* the state 0x4db008 is 0x10 */
    int ox, oy, tw, th;        /* 0x5e13ac / 0x5e13b0: where the page is; the text picture's size (+0x30 / +0x34) */
    uint8_t *text;             /* 0x5e140c: the text picture */
    int pressed;               /* 0x5e1480 */
    int done;                  /* 0x5e1484: 1 Done, 0 Cancel */
    /* the game's side */
    bm_plyr cur_plyr, saved;   /* 0x5e1490 (I76PLYR.DEF's 0x58 bytes) and the copy made on opening (0x5e14f0) */
    int res_pending, res_kept; /* 0x4d8544 / 0x4d8540 */
    int outcome;               /* 0x4a80f4 */
    int mission_kind, mission_no, no_reconfig;   /* 0x606e24, 0x606e20, 0x58dc88 */
    int codes_for;             /* 0x4d8740: the mission the page codes were made for */
    unsigned seed;             /* the CRT's rand() (0x496200) */
    unsigned fx;
    char sound[16];
};

/* ---- the layout: 0x4d8748 (screen modes below 6), 50 rows of two {x, y, w, h} made {x0, y0, x0 + w, y0 + h} once
 * (0x44bc40). Only the rows the pages use have sizes; the rest are as stored ---- */
static const int layout[50][8] = {
    { 40, 25, 225, 30, 0, 0, 0, 0 },
    { 21, 84, 275, 24, 226, 84, 75, 24 }, { 21, 107, 275, 24, 226, 107, 75, 24 }, { 21, 130, 275, 24, 226, 130, 75, 24 },
    { 21, 153, 275, 24, 226, 153, 75, 24 }, { 21, 176, 275, 24, 226, 176, 75, 24 }, { 21, 199, 275, 24, 226, 199, 75, 24 },
    { 21, 222, 275, 24, 226, 222, 75, 24 }, { 21, 245, 275, 24, 226, 245, 75, 24 }, { 21, 268, 275, 24, 226, 268, 75, 24 },
    { 21, 291, 275, 24, 226, 291, 75, 24 }, { 21, 314, 275, 24, 226, 314, 75, 24 }, { 21, 337, 275, 24, 226, 337, 75, 24 },
    { 21, 360, 275, 24, 226, 360, 75, 24 }, { 21, 383, 275, 24, 226, 383, 75, 24 },
    { 158, 407, 60, 19, 0, 0, 0, 0 }, { 229, 407, 60, 19, 0, 0, 0, 0 }, { 87, 407, 60, 19, 0, 0, 0, 0 },
    { 21, 84, 275, 24, 2, 84, 30, 30 }, { 21, 130, 275, 24, 2, 130, 30, 30 }, { 21, 176, 275, 24, 2, 176, 30, 30 },
    { 21, 222, 275, 24, 2, 222, 30, 30 }, { 21, 268, 275, 24, 2, 268, 30, 30 }, { 21, 314, 275, 24, 2, 314, 30, 30 },
    { 52, 377, 108, 19, 34, 377, 30, 30 }, { 178, 377, 108, 19, 160, 377, 30, 30 },
    { 40, 245, 40, 24, 0, 0, 0, 0 }, { 130, 245, 50, 24, 0, 0, 0, 0 }, { 222, 245, 40, 24, 0, 0, 0, 0 },
    { 21, 84, 204, 19, 0, 0, 0, 0 }, { 21, 102, 204, 19, 0, 0, 0, 0 }, { 21, 120, 204, 19, 0, 0, 0, 0 },
    { 21, 138, 204, 19, 0, 0, 0, 0 }, { 21, 156, 204, 19, 0, 0, 0, 0 }, { 21, 174, 204, 19, 0, 0, 0, 0 },
    { 21, 192, 204, 19, 0, 0, 0, 0 }, { 21, 210, 204, 19, 0, 0, 0, 0 }, { 21, 228, 204, 19, 0, 0, 0, 0 },
    { 21, 246, 204, 19, 0, 0, 0, 0 }, { 21, 264, 204, 19, 0, 0, 0, 0 }, { 21, 282, 204, 19, 0, 0, 0, 0 },
    { 21, 300, 204, 19, 0, 0, 0, 0 }, { 21, 318, 204, 19, 0, 0, 0, 0 }, { 21, 336, 204, 19, 0, 0, 0, 0 },
    { 21, 354, 204, 19, 0, 0, 0, 0 }, { 21, 372, 204, 19, 0, 0, 0, 0 },
    { 21, 107, 275, 240, 0, 0, 0, 0 }, { 130, 383, 34, 24, 0, 0, 0, 0 }, { 40, 383, 34, 24, 0, 0, 0, 0 },
    { 222, 383, 34, 24, 0, 0, 0, 0 },
};

/* the value names (0x4d9d78 ..) and the main entries' prices (0x4d93cc ..) */
static const char *const n_res[] = { "Error", "1600x1268", "1280x1024", "1024x768", "800x600", "640x480", "480x360", "320x200" };
static const char *const n_vis[] = { "Near", "Med.", "Far" };
static const char *const n_onoff[] = { "Off", "On" };
static const char *const n_lmh[] = { "Low", "Med.", "High" };
static const char *const n_lh[] = { "Low", "High" };
static const char *const n_olh[] = { "Off", "Low", "High" };
static const char *const n_abort[] = { "$6.78" }, *const n_play[] = { "$5.34" }, *const n_gfx[] = { "$8.98" }, *const n_audio[] = { "$9.01" };

/* the screen modes the display offers (0x4d65c8 + 28 x mode, filled from DirectDraw's list): the port's picture is
 * always 640 x 480, so that is the only one (ASSUMPTIONS.md) */
static int mode_offered(int mode) { return mode == 5; }

/* ---- the game's side of the handlers ---- */

static void set_outcome(igmenu *m, int o) { m->outcome = o; }   /* 0x401280 */
static void page_open(igmenu *m, int p);
static void close_menu(igmenu *m);

/* ---- handlers: the main page (0x4d9548) ---- */
static void abort_items(igmenu *m)
{
    /* 0x44b8f0 / 0x44c1a0: Reconfigure only outside a network game (0x4a80e0: none in the port), without "no salvage
     * management" (flags & 2) and outside t01, t13 and t17 (0x58dc88, 0x401a26) */
    if (!(m->cur_plyr.flags & 2) && !m->no_reconfig) { m->pg[P_ABORT].items = m->it_abort5; m->pg[P_ABORT].n = 5; }
    else { m->pg[P_ABORT].items = m->it_abort4; m->pg[P_ABORT].n = 4; }
}
static int h_abort_page(igmenu *m, item *it, int ev) { (void)it; if (ev == 4) { abort_items(m); page_open(m, P_ABORT); } return 1; }   /* 0x44c1a0 */
static int h_play_page(igmenu *m, item *it, int ev) { (void)it; if (ev == 4) page_open(m, P_PLAY); return 1; }      /* 0x44c210 */
static int h_gfx_page(igmenu *m, item *it, int ev) { (void)it; if (ev == 4) page_open(m, P_GRAPHIC); return 1; }    /* 0x44c230 */
static int h_audio_page(igmenu *m, item *it, int ev) { (void)it; if (ev == 4) page_open(m, P_AUDIO); return 1; }    /* 0x44c250 */

/* ---- the abort page (0x4d9848 / 0x4d9978) ---- */
static int h_replay(igmenu *m, item *it, int ev)   /* 0x44c270 (the network game's part - 0x461900 - is not here) */
{
    (void)it;
    if (ev != 4) return 0;
    set_outcome(m, 7);
    close_menu(m);
    return 0;
}
static int h_reconfigure(igmenu *m, item *it, int ev)   /* 0x44c300 */
{
    (void)it;
    if (ev != 4) return 0;
    set_outcome(m, 8);
    close_menu(m);
    return 0;
}
static int h_yes_exit(igmenu *m, item *it, int ev) { (void)it; if (ev == 4) { set_outcome(m, 10); close_menu(m); } return 0; }   /* 0x44cdf0 */
static int h_yes_abort(igmenu *m, item *it, int ev) { (void)it; if (ev == 4) { set_outcome(m, 2); close_menu(m); } return 0; }   /* 0x44ce20 */
static int h_exit_ask(igmenu *m, item *it, int ev) { (void)it; if (ev == 4) { m->it_exit[0].h = h_yes_exit; page_open(m, P_EXIT); } return 1; }    /* 0x44c330 */
static int h_abort_ask(igmenu *m, item *it, int ev) { (void)it; if (ev == 4) { m->it_exit[0].h = h_yes_abort; page_open(m, P_EXIT); } return 1; }  /* 0x44c360 */
/* 0x44ce50: No - the page's parent, which for the question is none: the menu closes */
static int h_no(igmenu *m, item *it, int ev) { (void)it; if (ev == 4) { page_open(m, m->pg[m->cur].parent); return 1; } return 0; }

/* ---- the buttons ---- */
static int h_done(igmenu *m, item *it, int ev)   /* 0x44de80 */
{
    (void)it;
    if (ev != 4) return 1;
    page *p = &m->pg[m->cur];
    int was = m->cur;
    for (int i = 0; i < p->n; i++)
        if (p->items[i].h && !(p->items[i].flags & 2)) p->items[i].h(m, &p->items[i], 8);
    m->done = 1;
    if (was != P_GRAPHIC && was == P_PLAY && (m->cur_plyr.flags & 0x1c)) page_open(m, P_CHEATER);   /* 0x4da628 */
    else page_open(m, m->pg[m->cur].parent);
    return 1;
}
static int h_cancel(igmenu *m, item *it, int ev)   /* 0x44df20: events 4, 5 and 9 */
{
    (void)it;
    if (!(ev == 4 || ev == 5 || ev == 9)) return 1;
    page *p = &m->pg[m->cur];
    for (int i = 0; i < p->n; i++)
        if (p->items[i].h && !(p->items[i].flags & 2)) p->items[i].h(m, &p->items[i], 9);
    m->done = 0;
    page_open(m, m->pg[m->cur].parent);
    return 1;
}
static int h_reset(igmenu *m, item *it, int ev)   /* 0x44df90: the preset for the processor (0x44e260) */
{
    (void)it;
    if (ev != 4) return 1;
    /* 0x4daf38 + 14 x class; class 3 (166 MHz or more) is the port's choice, as bookmark.c's defaults */
    static const uint8_t preset3[14] = { 5, 1, 1, 1, 1, 1, 2, 2, 1, 1, 1, 1, 3, 1 };
    memcpy(m->cur_plyr.detail, preset3, 14);
    m->res_pending = m->cur_plyr.detail[0];
    m->cur_plyr.detail[0] = (uint8_t)m->res_kept;
    m->fx |= IGM_FX_DETAIL;
    page_open(m, m->cur);
    return 1;
}
/* the cheater's page (0x4da570) */
static int h_cheater(igmenu *m, item *it, int ev)   /* 0x44db80 */
{
    (void)it;
    if (ev != 4) return 1;
    m->saved.flags = m->cur_plyr.flags;
    page_open(m, P_MAIN);
    return 1;
}
static int h_swinger(igmenu *m, item *it, int ev)   /* 0x44dbb0 */
{
    (void)it;
    if (ev == 4) { page_open(m, P_PLAY); return 1; }
    if (ev == 6) m->pg[m->cur].sel = 2;
    return 1;
}

/* ---- fixes: the end page (0x4da958, 0x44dc80) ---- */
static int h_cheat_off(igmenu *m, item *it, int ev)   /* 0x44dbe0 */
{
    (void)it;
    if (ev != 4) return 1;
    /* the cheat options off (0x5e14e4 &= ~0x1c), I76PLYR.DEF written ("wb", 0x58 bytes), 0x4e8a78 = 0; the first item
     * says so, the second goes, the third is selected, the page again */
    m->cur_plyr.flags &= ~0x1cu;
    if (m->have_folder) bm_plyr_write(m->folder, &m->cur_plyr);
    m->fx |= IGM_FX_CHEAT_OFF;
    page *p = &m->pg[P_END];
    p->items[0].label = "Yeah! Now you're respectable. What next?";   /* 0x4dae78 */
    p->items[1].label = NULL;
    p->items[1].flags = 0;
    p->items[1].h = NULL;
    p->sel = 2;
    page_open(m, P_END);
    return 1;
}

/* ---- Play Options (0x4d9b00): flag bit k of I76PLYR.DEF +0x54 (0x5e14e4) ---- */
static int flag_item(igmenu *m, item *it, int ev, uint32_t bit)   /* 0x44c390 / 0x44c410 / 0x44c4b0 / 0x44c520 / 0x44c590 / 0x44c600 */
{
    if (ev == 6) it->value = (m->cur_plyr.flags & bit) != 0;
    else if (ev == 8) {
        if (it->value) m->cur_plyr.flags |= bit;
        else m->cur_plyr.flags &= ~bit;
        if (bit == 1) m->fx |= IGM_FX_ARCADE;                         /* 0x475c70(on) */
        if (bit == 2) abort_items(m);                                  /* 0x44c410: the abort page's items again */
    } else if (ev == 9) m->cur_plyr.flags = m->saved.flags;          /* 0x5e1544 */
    return 1;
}
static int h_flag1(igmenu *m, item *it, int ev) { return flag_item(m, it, ev, 1); }
static int h_flag2(igmenu *m, item *it, int ev) { return flag_item(m, it, ev, 2); }
static int h_flag4(igmenu *m, item *it, int ev) { return flag_item(m, it, ev, 4); }
static int h_flag8(igmenu *m, item *it, int ev) { return flag_item(m, it, ev, 8); }
static int h_flag10(igmenu *m, item *it, int ev) { return flag_item(m, it, ev, 0x10); }
static int h_flag20(igmenu *m, item *it, int ev) { return flag_item(m, it, ev, 0x20); }

/* ---- Graphic Detail (0x4d9e00): detail byte n of 0x5e14d0, its kept copy 0x5e1530 + n ---- */
static int h_res(igmenu *m, item *it, int ev)   /* 0x44c670 */
{
    if (ev == 6) it->value = m->res_pending;
    else if (ev == 8) { m->res_pending = it->value; m->saved.detail[0] = (uint8_t)it->value; }
    else if (ev == 9) m->res_pending = m->saved.detail[0];
    else if (ev == 2 || ev == 3) {
        /* 0x44c6db: a step (event 2 up, 3 down), again while the display does not offer that mode */
        for (int guard = 0; guard < 64; guard++) {
            int v = it->value;
            if (it->count == 1) it->value = 0;
            else if (ev == 2) {
                v++;
                if (v >= it->count) v = (it->flags & 0x180) && !(it->flags & 0x2000) ? v - 1 : (it->flags & 0x1000) >> 12;
                it->value = v;
            } else {
                v--;
                if ((it->flags & 0x1000) >> 12 > v) v = (it->flags & 0x180) && !(it->flags & 0x2000) ? v + 1 : it->count - 1;
                it->value = v;
            }
            if (mode_offered(it->value)) break;
        }
    }
    return 1;
}
/* the common shape: 6 value = byte, 7 byte = value (and live effects), 8 kept = byte (and effects), 9 byte = kept */
static int detail_item(igmenu *m, item *it, int ev, int n, int fx7, int fx8)
{
    if (ev == 6) it->value = m->cur_plyr.detail[n];
    else if (ev == 7) { m->cur_plyr.detail[n] = (uint8_t)it->value; m->fx |= (unsigned)fx7; }
    else if (ev == 8) { m->saved.detail[n] = m->cur_plyr.detail[n]; m->fx |= (unsigned)fx8; }
    else if (ev == 9) { m->cur_plyr.detail[n] = m->saved.detail[n]; m->fx |= (unsigned)(fx7 | fx8); }
    return 1;
}
/* 0x44c7a0 Monitor Brightness: 0x43c2d0 at once on 7 and 9 */
static int h_bright(igmenu *m, item *it, int ev) { return detail_item(m, it, ev, 0xc, IGM_FX_BRIGHT, 0); }
/* 0x44c830 Visibility Range: 0x403360 on 8 */
static int h_vis(igmenu *m, item *it, int ev) { return detail_item(m, it, ev, 0xa, IGM_FX_DETAIL, IGM_FX_DETAIL); }
/* 0x44c8b0 Rear Mirror: 0x403360 and 0x471330 on 8 */
static int h_mirror(igmenu *m, item *it, int ev) { return detail_item(m, it, ev, 0xd, IGM_FX_DETAIL, IGM_FX_DETAIL); }
/* 0x44c930 Clouds: on 8, 0x407a10 (on) / 0x407b10 (off) when it differs from the kept byte */
static int h_clouds(igmenu *m, item *it, int ev) { return detail_item(m, it, ev, 1, IGM_FX_DETAIL, IGM_FX_DETAIL); }
/* 0x44ca30 Terrain Textures: 0x48e690 on 8 */
static int h_textures(igmenu *m, item *it, int ev) { return detail_item(m, it, ev, 0xb, IGM_FX_DETAIL, IGM_FX_DETAIL); }
/* 0x44caa0 Terrain Resolution: 0x48e300(byte) on 8 */
static int h_terres(igmenu *m, item *it, int ev) { return detail_item(m, it, ev, 7, IGM_FX_DETAIL, IGM_FX_DETAIL); }
/* 0x44cb70 Shadow Detail */
static int h_shadow(igmenu *m, item *it, int ev) { return detail_item(m, it, ev, 6, IGM_FX_DETAIL, IGM_FX_DETAIL); }
static int h_terdetail(igmenu *m, item *it, int ev)   /* 0x44cb20: no event 8 - the kept byte is the one from opening */
{
    if (ev == 8) return 1;
    return detail_item(m, it, ev, 2, IGM_FX_DETAIL, IGM_FX_DETAIL);
}
static int h_objdetail(igmenu *m, item *it, int ev)   /* 0x44c9c0 */
{
    if (ev == 8) {
        /* as the code has it: byte +5 (0x5e14d5) into the kept +9 (0x5e1539), then 0x424320 */
        m->saved.detail[9] = m->cur_plyr.detail[5];
        m->fx |= IGM_FX_DETAIL;
        return 1;
    }
    if (ev == 9) {   /* and the kept +5 (0x5e1535) back into +9 */
        m->cur_plyr.detail[9] = m->saved.detail[5];
        m->fx |= IGM_FX_DETAIL;
        return 1;
    }
    return detail_item(m, it, ev, 9, IGM_FX_DETAIL, 0);
}

/* ---- Audio Control (0x4da1e0): sound byte n of 0x5e14de, kept 0x5e153e + n ---- */
static int sound_item(igmenu *m, item *it, int ev, int n, const char *wav)   /* 0x44cbe0 / 0x44cc70 / 0x44cd00 */
{
    if (ev == 6) it->value = m->cur_plyr.audio[n];
    else if (ev == 7) {
        m->cur_plyr.audio[n] = (uint8_t)it->value;
        m->fx |= IGM_FX_AUDIO;                     /* 0x4688f0 / 0x468910 / 0x468970: 0x4671d0 with the level */
        if (wav) { m->fx |= IGM_FX_SOUND; snprintf(m->sound, sizeof m->sound, "%s", wav); }
    } else if (ev == 8) m->saved.audio[n] = m->cur_plyr.audio[n];
    else if (ev == 9) { m->cur_plyr.audio[n] = m->saved.audio[n]; m->fx |= IGM_FX_AUDIO; }   /* 0x4671d0(-1, -1, -1) */
    return 1;
}
static int h_music(igmenu *m, item *it, int ev) { return sound_item(m, it, ev, 0, NULL); }
static int h_sfx(igmenu *m, item *it, int ev) { return sound_item(m, it, ev, 1, "cammo.wav"); }
static int h_voice(igmenu *m, item *it, int ev) { return sound_item(m, it, ev, 2, "croger.wav"); }
static int h_channels(igmenu *m, item *it, int ev)   /* 0x44cd90: no event 7; 8 writes the byte and the kept copy */
{
    if (ev == 6) it->value = m->cur_plyr.audio[3];
    else if (ev == 8) { m->cur_plyr.audio[3] = (uint8_t)it->value; m->saved.audio[3] = (uint8_t)it->value; }
    else if (ev == 9) m->cur_plyr.audio[3] = m->saved.audio[3];
    return 1;
}

/* ---- the item tables, as in the EXE's data ---- */
static const item t_main[5] = {   /* 0x4d9548 */
    { 0x200, "Abort Mission", h_abort_page, 1, 1, n_abort, 0, { 0 }, { 0 } },
    { 0x200, "Play Options", h_play_page, 3, 1, n_play, 0, { 0 }, { 0 } },
    { 0x200, "Graphic Detail", h_gfx_page, 4, 1, n_gfx, 0, { 0 }, { 0 } },
    { 0x200, "Audio Control", h_audio_page, 5, 1, n_audio, 0, { 0 }, { 0 } },
    { 2, "Exit", h_cancel, 16, 0, NULL, 0, { 0 }, { 0 } },
};
static const item t_abort5[5] = {   /* 0x4d9848 */
    { 0x200, "Replay", h_replay, 1, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Reconfigure", h_reconfigure, 3, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Abort Mission", h_abort_ask, 5, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Exit Game", h_exit_ask, 7, 0, NULL, 0, { 0 }, { 0 } },
    { 2, "Cancel", h_cancel, 16, 0, NULL, 0, { 0 }, { 0 } },
};
static const item t_abort4[4] = {   /* 0x4d9978 */
    { 0x200, "Replay", h_replay, 1, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Abort Mission", h_abort_ask, 3, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Exit Game", h_exit_ask, 5, 0, NULL, 0, { 0 }, { 0 } },
    { 2, "Cancel", h_cancel, 16, 0, NULL, 0, { 0 }, { 0 } },
};
static const item t_play[8] = {   /* 0x4d9b00 */
    { 0x40, "Arcade Phys.", h_flag1, 18, 2, NULL, 0, { 0 }, { 0 } },
    { 0x40, "No Salv. Manag.", h_flag2, 19, 2, NULL, 0, { 0 }, { 0 } },
    { 0x40, "Unlim. Ammo", h_flag4, 20, 2, NULL, 0, { 0 }, { 0 } },
    { 0x40, "Unlim. Armor", h_flag8, 21, 2, NULL, 0, { 0 }, { 0 } },
    { 0x40, "Unlim. Chas. Rein.", h_flag10, 22, 2, NULL, 0, { 0 }, { 0 } },
    { 0x40, "Unlim. Wiper Fluid", h_flag20, 23, 2, NULL, 0, { 0 }, { 0 } },
    { 2, "Done", h_done, 15, 0, NULL, 0, { 0 }, { 0 } },
    { 2, "Cancel", h_cancel, 16, 0, NULL, 0, { 0 }, { 0 } },
};
static const item t_gfx[14] = {   /* 0x4d9e00 */
    { 0x1808, "Screen Resolution", h_res, 1, 8, n_res, 0, { 0 }, { 0 } },
    { 0x7100, "Monitor Brightness", h_bright, 2, 11, NULL, 0, { 0 }, { 0 } },
    { 8, "Visibility Range", h_vis, 4, 3, n_vis, 0, { 0 }, { 0 } },
    { 8, "Clouds", h_clouds, 5, 2, n_onoff, 0, { 0 }, { 0 } },
    { 8, "Terrain Textures", h_textures, 7, 2, n_onoff, 0, { 0 }, { 0 } },
    { 8, "Terrain Resolution", h_terres, 8, 3, n_lmh, 0, { 0 }, { 0 } },
    { 8, "Terrain Detail", h_terdetail, 10, 2, n_lh, 0, { 0 }, { 0 } },
    { 8, "Object Detail", h_objdetail, 11, 2, n_lh, 0, { 0 }, { 0 } },
    { 8, "Shadow Detail", h_shadow, 12, 3, n_olh, 0, { 0 }, { 0 } },
    { 8, "Rear Mirror", h_mirror, 14, 3, n_olh, 0, { 0 }, { 0 } },
    { 4, "Reset", h_reset, 17, 0, NULL, 0, { 0 }, { 0 } },
    { 2, "Done", h_done, 15, 0, NULL, 0, { 0 }, { 0 } },
    { 2, "Cancel", h_cancel, 16, 0, NULL, 0, { 0 }, { 0 } },
    { 0, NULL, NULL, 0, 0, NULL, 0, { 0 }, { 0 } },   /* the page says 14 items: the last is empty */
};
static const item t_audio[6] = {   /* 0x4da1e0 */
    { 0x1080, "Music Level", h_music, 2, 11, NULL, 0, { 0 }, { 0 } },
    { 0x1080, "SFX Level", h_sfx, 5, 11, NULL, 0, { 0 }, { 0 } },
    { 0x1080, "Voice Level", h_voice, 8, 11, NULL, 0, { 0 }, { 0 } },
    { 0x1080, "Number Of Channels", h_channels, 11, 9, NULL, 0, { 0 }, { 0 } },
    { 2, "Done", h_done, 15, 0, NULL, 0, { 0 }, { 0 } },
    { 2, "Cancel", h_cancel, 16, 0, NULL, 0, { 0 }, { 0 } },
};
static const item t_exit[4] = {   /* 0x4da3e0; "Yes" gets 0x44cdf0 or 0x44ce20 when the page opens */
    { 0x200, "Yes", NULL, 26, 0, NULL, 0, { 0 }, { 0 } },
    { 0x10, "Are you gonna leave me, Sweetheart?", NULL, 2, 0, NULL, 0, { 0 }, { 0 } },
    { 0x10, NULL, NULL, 27, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "No", h_no, 28, 0, NULL, 0, { 0 }, { 0 } },
};
static const item t_cheat[3] = {   /* 0x4da570 */
    { 0x10, "You have chosen an option that would make you a cheater. Cheaters aren't allowed to advance.", NULL, 46, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "I'm a cheater", h_cheater, 11, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "I'm a swinger", h_swinger, 13, 0, NULL, 0, { 0 }, { 0 } },
};

static const item t_end6[6] = {   /* fixes: 0x4da6c0 */
    { 0x10, NULL, NULL, 46, 0, NULL, 0, { 0 }, { 0 } },
    { 0, NULL, NULL, 7, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Replay", h_replay, 8, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Reconfigure", h_reconfigure, 9, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Abort Mission", h_abort_ask, 10, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Exit Game", h_exit_ask, 11, 0, NULL, 0, { 0 }, { 0 } },
};
static const item t_end5[5] = {   /* fixes: 0x4da828 */
    { 0x10, NULL, NULL, 46, 0, NULL, 0, { 0 }, { 0 } },
    { 0, NULL, NULL, 8, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Replay", h_replay, 9, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Abort Mission", h_abort_ask, 10, 0, NULL, 0, { 0 }, { 0 } },
    { 0x200, "Exit Game", h_exit_ask, 11, 0, NULL, 0, { 0 }, { 0 } },
};

/* ---- fonts and colours ---- */

static uint8_t nearest(const uint8_t *pal, int r, int g, int b)
{
    /* GDI's nearest colour in the picture's colour table (the palette 0x4d6900 the text picture is made with) */
    int best = 0, bd = 1 << 30;
    for (int i = 0; i < 256; i++) {
        int dr = pal[i * 3] - r, dg = pal[i * 3 + 1] - g, db = pal[i * 3 + 2] - b, d = dr * dr + dg * dg + db * db;
        if (d < bd) { bd = d; best = i; }
    }
    return (uint8_t)best;
}

static ttf *load_file_font(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    uint8_t *d = NULL;
    long n = 0;
    if (!fseek(fp, 0, SEEK_END) && (n = ftell(fp)) > 0 && n < (32L << 20) && !fseek(fp, 0, SEEK_SET) && (d = malloc((size_t)n))) {
        if (fread(d, 1, (size_t)n, fp) != (size_t)n) { free(d); d = NULL; }
    }
    fclose(fp);
    ttf *f = d ? ttf_new(d, (size_t)n) : NULL;
    free(d);
    return f;
}

/* "Arial Bold": not on the CD - the system's Arial Bold, else Liberation Sans Bold (made to Arial's metrics) */
static ttf *find_arial_bold(void)
{
    char path[1100];
    const char *win = getenv("WINDIR");
    if (!win) win = getenv("SystemRoot");
    if (win) {
        snprintf(path, sizeof path, "%s/Fonts/arialbd.ttf", win);
        ttf *f = load_file_font(path);
        if (f) return f;
    }
    static const char *const cand[] = {
        "/System/Library/Fonts/Supplemental/Arial Bold.ttf", "/Library/Fonts/Arial Bold.ttf",
        "/usr/share/fonts/truetype/msttcorefonts/Arial_Bold.ttf", "/usr/share/fonts/truetype/msttcorefonts/arialbd.ttf",
        "/usr/share/fonts/corefonts/arialbd.ttf", "/usr/share/fonts/TTF/arialbd.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf", "/usr/share/fonts/truetype/liberation2/LiberationSans-Bold.ttf",
        "/usr/share/fonts/liberation-sans/LiberationSans-Bold.ttf", "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/TTF/LiberationSans-Bold.ttf",
    };
    for (size_t i = 0; i < sizeof cand / sizeof cand[0]; i++) {
        ttf *f = load_file_font(cand[i]);
        if (f) return f;
    }
    return NULL;
}

/* MSVC's rand() (0x496200) */
static int msrand(igmenu *m)
{
    m->seed = m->seed * 214013u + 2531011u;
    return (int)((m->seed >> 16) & 0x7fff);
}

igmenu *igmenu_new(i76fs *fs, const uint8_t pal[768], const char *mission, const char *folder)
{
    igmenu *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    m->fs = fs;
    memcpy(m->pal, pal, 768);
    if (folder) { snprintf(m->folder, sizeof m->folder, "%s", folder); m->have_folder = 1; }
    m->cur = -1;
    m->outcome = 5;
    m->seed = 1;
    m->codes_for = -1;
    /* 0x484410: a mission file named letter + number ("t01.msn") gives the kind (m 1, t 2, s 3) and the number */
    m->mission_no = 0x27;
    if (mission) {
        const char *dot = strchr(mission, '.');
        size_t l = dot ? (size_t)(dot - mission) : strlen(mission);
        if (l == 3) {
            int no = atoi(mission + 1);
            if (no > 0) {
                m->mission_no = no;
                char c = mission[0];
                m->mission_kind = c == 'm' ? 1 : c == 't' ? 2 : c == 's' ? 3 : 0;
            }
        }
        /* 0x401a26: t01, t13 and t17 have no Reconfigure (0x58dc88) */
        m->no_reconfig = !strncmp(mission, "t01", 3) || !strncmp(mission, "t13", 3) || !strncmp(mission, "t17", 3);
    }
    /* the pages (0x4d9678, 0x4d9a68, 0x4d9ce0, 0x4da148, 0x4da348, 0x4da4d0, 0x4da628) */
    memcpy(m->it_main, t_main, sizeof t_main);
    memcpy(m->it_abort5, t_abort5, sizeof t_abort5);
    memcpy(m->it_abort4, t_abort4, sizeof t_abort4);
    memcpy(m->it_play, t_play, sizeof t_play);
    memcpy(m->it_gfx, t_gfx, sizeof t_gfx);
    memcpy(m->it_audio, t_audio, sizeof t_audio);
    memcpy(m->it_exit, t_exit, sizeof t_exit);
    memcpy(m->it_cheat, t_cheat, sizeof t_cheat);
    m->pg[P_MAIN] = (page){ -1, "mainmn1.map", m->it_main, 5, 0, 0 };
    m->pg[P_ABORT] = (page){ P_MAIN, "abrtms1.map", m->it_abort5, 5, 0, 0 };
    m->pg[P_PLAY] = (page){ P_MAIN, "plyopt1.map", m->it_play, 8, 0, 0 };
    m->pg[P_GRAPHIC] = (page){ P_MAIN, "grxdet1.map", m->it_gfx, 14, 0, 0 };
    m->pg[P_AUDIO] = (page){ P_MAIN, "audcon1.map", m->it_audio, 6, 0, 0 };
    m->pg[P_EXIT] = (page){ -1, "extgme1.map", m->it_exit, 4, 0, 0 };
    m->pg[P_CHEATER] = (page){ -1, "plyopt1.map", m->it_cheat, 3, 0, 0 };
    m->pg[P_END] = (page){ -1, "extgme1.map", m->it_end, 6, 0, 0 };   /* fixes: 0x4da958 (its code +0x24 never set: 0) */
    /* the art: "6" + the name for screen modes below 6 (0x4929c0 with 0x4eb557) */
    char name[32];
    for (int p = 0; p < P_COUNT; p++) {
        snprintf(name, sizeof name, "6%s", m->pg[p].map);
        m->bg[p] = tex_load(fs, name);
        if (!m->bg[p]) { igmenu_free(m); return NULL; }
    }
    m->check = tex_load(fs, "6x1.map");
    if (!m->check) { igmenu_free(m); return NULL; }
    /* the fonts: "Lee" is the CD's LEE_____.TTF (0x439c80 installs it), "Arial Bold" the system's */
    size_t len = 0;
    uint8_t *d = i76fs_read(fs, "LEE_____.TTF", &len);
    m->lee = d ? ttf_new(d, len) : NULL;
    free(d);
    m->arial = find_arial_bold();
    ttf *lee = m->lee ? m->lee : m->arial, *arial = m->arial ? m->arial : m->lee;
    if (!lee) { igmenu_free(m); return NULL; }
    /* the records for screen modes 1 - 5 (0x4d8548 ..): Lee 36, Arial Bold 14, Lee 18, Lee 18, Arial Bold 14, Lee 18,
     * Arial Bold 16 */
    static const int cell[7] = { 36, 14, 18, 18, 14, 18, 16 }, is_arial[7] = { 0, 1, 0, 0, 1, 0, 1 };
    for (int k = 0; k < 7; k++) ttf_at(is_arial[k] ? arial : lee, cell[k], &m->font[k]);
    m->ink = nearest(m->pal, 16, 16, 16);
    m->pen = nearest(m->pal, 0, 0, 0);
    m->brush = nearest(m->pal, 128, 128, 128);
    return m;
}

void igmenu_free(igmenu *m)
{
    if (!m) return;
    for (int p = 0; p < P_COUNT; p++) tex_free(m->bg[p]);
    tex_free(m->check);
    ttf_free(m->lee);
    ttf_free(m->arial);
    free(m->text);
    free(m);
}

/* ---- pages ---- */

static void place_items(igmenu *m, page *p)
{
    /* 0x44ce70: each item's rectangles from its layout row */
    for (int i = 0; i < p->n; i++) {
        item *it = &p->items[i];
        const int *r = layout[it->row >= 0 && it->row < 50 ? it->row : 0];
        it->lab = (rect){ r[0], r[1], r[0] + r[2], r[1] + r[3] };
        it->val = (rect){ r[4], r[5], r[4] + r[6], r[5] + r[7] };
    }
    (void)m;
}

/* 0x44bf30: a page, or (none) the menu closed through the close function (0x5e147c = 0x44b9c0) */
static void page_open(igmenu *m, int pi)
{
    if (pi < 0) { close_menu(m); return; }
    page *p = &m->pg[pi];
    m->cur = pi;
    const tex_image *bg = m->bg[pi];
    m->tw = (bg->w + 3) & ~3;   /* +0x30: the width rounded up to 4 */
    m->th = bg->h;
    /* the middle of the screen (0x58d860 / 0x58d864: 640 x 480), halved as C does */
    m->ox = (640 - bg->w) / 2;
    m->oy = (480 - bg->h) / 2;
    free(m->text);
    m->text = malloc((size_t)m->tw * (size_t)m->th);
    place_items(m, p);
    for (int i = 0; i < p->n; i++)
        if (p->items[i].h) p->items[i].h(m, &p->items[i], 6);
    m->pressed = 0;
}

int igmenu_open(igmenu *m, const bm_plyr *plyr)
{
    if (!m || m->open) return 0;
    m->cur_plyr = *plyr;
    /* 0x44b8f0 */
    m->res_pending = m->res_kept = m->cur_plyr.detail[0];
    abort_items(m);
    /* 0x44bc40: the page codes, made again when the mission is another (rand() % 992 + 1000 x (900 + number) for the
     * main page, then one more for each of the next six pages in the data's order) */
    if (m->codes_for != m->mission_no) {
        int c = msrand(m) % 0x3e0 + (m->mission_no * 5 + 0x1194) * 200;
        static const int order[6] = { P_MAIN, -1 /* 0x4d97b0: the save point page, not here */, P_ABORT, P_PLAY, P_GRAPHIC, P_AUDIO };
        for (int k = 0; k < 6; k++, c++)
            if (order[k] >= 0) m->pg[order[k]].code = c;
        m->pg[P_EXIT].code = c;
        m->codes_for = m->mission_no;
    }
    m->outcome = 5;
    m->open = 1;
    page_open(m, P_MAIN);
    m->saved = m->cur_plyr;   /* 0x5e1490 -> 0x5e14f0 */
    m->fx = 0;
    return 1;
}

static void close_menu(igmenu *m)
{
    if (m->open && m->end_page) {
        /* fixes: the end page's close function 0x44dd80 - all freed (0x44bb10), outcome 0 becomes 2, state 1 */
        if (m->outcome == 0) m->outcome = 2;
        m->open = 0;
        m->cur = -1;
        m->pressed = 0;
        free(m->text);
        m->text = NULL;
        return;
    }
    /* 0x44b9c0 */
    if (!m->open) return;
    m->cur_plyr.detail[0] = (uint8_t)m->res_pending;   /* the mode set again when it changed (the port has one) */
    if (m->have_folder) bm_plyr_write(m->folder, &m->cur_plyr);   /* I76PLYR.DEF, 0x58 bytes "wb" */
    m->fx |= IGM_FX_AUDIO | IGM_FX_DETAIL;   /* 0x468800 / 0x46fd20 / 0x467100 / 0x4671d0(-1, -1, -1) */
    m->res_pending = m->res_kept = 0;
    if (m->outcome == 5) m->fx |= IGM_FX_RESUME;   /* 0x467a20, 0x4686c0(-1, 0) */
    m->open = 0;
    m->cur = -1;
    m->pressed = 0;
    free(m->text);
    m->text = NULL;
}

int igmenu_open_end(igmenu *m, const bm_plyr *plyr, int cheater_won, const char *text)
{
    /* fixes: 0x44dc80 - after a lost mission (outcome 0) or a cheater's win (0xb, which becomes 0) */
    if (!m || m->open) return 0;
    m->cur_plyr = *plyr;
    /* the items: with Reconfigure (0x4da6c0, 6) as the abort page's rule (network 0x4a80e0, flags & 2, 0x58dc88), else
     * 0x4da828 (5); the exit question's No comes back here (0x4da4d0 = 0x4da958) */
    if (!(m->cur_plyr.flags & 2) && !m->no_reconfig) { memcpy(m->it_end, t_end6, sizeof t_end6); m->pg[P_END].n = 6; }
    else { memcpy(m->it_end, t_end5, sizeof t_end5); m->pg[P_END].n = 5; }
    m->pg[P_EXIT].parent = P_END;
    if (cheater_won) {
        m->outcome = 0;   /* 0x401280(0) */
        m->it_end[0].label = "Congratulations! You won! Not too bad for a cheater. Sorry, but you can't advance.";   /* 0x4daec0 */
        m->it_end[1].label = "Turn off Cheater Options";   /* 0x4daea4 */
        m->it_end[1].flags = 0x200;
        m->it_end[1].h = h_cheat_off;
        m->pg[P_END].sel = 1;
    } else {
        /* 0x41f290: the failure line 0x5ad258 chose (failAllObj's: game.c fail_reason), NULL without one */
        m->outcome = 0;
        m->it_end[0].label = text;
        m->pg[P_END].sel = 2;
    }
    /* 0x44bc40(0x4da958, 0x44dd80): the codes as igmenu_open makes them */
    if (m->codes_for != m->mission_no) {
        int c = msrand(m) % 0x3e0 + (m->mission_no * 5 + 0x1194) * 200;
        static const int order[6] = { P_MAIN, -1, P_ABORT, P_PLAY, P_GRAPHIC, P_AUDIO };
        for (int k = 0; k < 6; k++, c++)
            if (order[k] >= 0) m->pg[order[k]].code = c;
        m->pg[P_EXIT].code = c;
        m->codes_for = m->mission_no;
    }
    m->end_page = 1;
    m->open = 1;
    page_open(m, P_END);
    m->fx = 0;
    return 1;
}

void igmenu_close(igmenu *m) { if (m) close_menu(m); }
int  igmenu_is_open(const igmenu *m) { return m && m->open; }
int  igmenu_outcome(const igmenu *m) { return m ? m->outcome : 5; }
const bm_plyr *igmenu_plyr(const igmenu *m) { return m ? &m->cur_plyr : NULL; }

unsigned igmenu_effects(igmenu *m, char sound[16])
{
    if (!m) return 0;
    unsigned f = m->fx;
    if (sound) snprintf(sound, 16, "%s", (f & IGM_FX_SOUND) ? m->sound : "");
    m->fx = 0;
    return f;
}

/* ---- the mouse (0x44d7f0) ---- */

void igmenu_mouse(igmenu *m, int down, int x, int y)
{
    if (!m || !m->open || m->cur < 0) return;
    if (x < m->ox || x > m->ox + m->tw || y < m->oy || y > m->oy + m->th) return;
    x -= m->ox;
    y -= m->oy;
    int pi = m->cur;
    page *p = &m->pg[pi];
    int found = -1, mark = -1;
    for (int i = 0; i < p->n && found < 0; i++) {
        item *it = &p->items[i];
        mark = -1;
        if (!it->h) continue;
        if ((x >= it->lab.x0 && x <= it->lab.x1 && y >= it->lab.y0 && y <= it->lab.y1) ||
            (x >= it->val.x0 && x <= it->val.x1 && y >= it->val.y0 && y <= it->val.y1)) { found = i; break; }
        if (!(it->flags & 0x80)) continue;
        /* a row of marks: boxes of 17 from the label's x + 5, y + 0x1c */
        int bx = it->lab.x0 + 5, by = it->lab.y0 + 0x1c;
        for (int k = 0; k < it->count - 1; k++, bx += 0x11)
            if (x >= bx && x <= bx + 0x11 && y >= by && y <= by + 0x11) { found = i; mark = k; break; }
    }
    if (found < 0) { m->pressed = 0; return; }
    item *it = &p->items[found];
    if (down) {
        p->sel = found;
        if ((it->flags & 0x80) && mark != -1) it->value = mark + 1;
        m->pressed = 1;
        return;
    }
    if (!m->pressed || p->sel != found) { m->pressed = 0; return; }
    m->pressed = 0;
    if ((it->flags & 0x80) && mark != -1 && it->value - mark != 1) return;
    int ev;
    if (it->flags & 0x206) ev = 4;
    else if (it->flags & 0x800) { it->h(m, it, 2); ev = 7; }
    else if ((it->flags & 0x80) && mark != -1) ev = 7;
    else {
        int v = it->value;
        if (it->count == 1) v = 0;
        else {
            v++;
            if (v >= it->count) v = (it->flags & 0x180) && !(it->flags & 0x2000) ? v - 1 : (it->flags & 0x1000) >> 12;
        }
        it->value = v;
        ev = 7;
    }
    it->h(m, it, ev);
}

/* ---- drawing (0x44ce70, 0x44d090) ---- */

static void blit_key(igmenu *m, const tex_image *src, int x, int y)
{
    /* 0x43d910 mode 1 into the text picture: 255 left see-through, the rows in their stored order (only mode 5 reads
     * them backwards) */
    for (int r = 0; r < src->h; r++) {
        int dy = y + r;
        if (dy < 0 || dy >= m->th) continue;
        const uint8_t *s = src->pix + (size_t)r * (size_t)src->w;
        for (int c = 0; c < src->w; c++) {
            int dx = x + c;
            if (dx < 0 || dx >= m->tw || s[c] == 255) continue;
            m->text[(size_t)dy * (size_t)m->tw + (size_t)dx] = s[c];
        }
    }
}

static void text_out(igmenu *m, const ttf_size *f, int x, int y, const char *s, int n)
{
    ttf_draw(f, m->text, m->tw, m->th, x, y, s, n, m->ink);
}

/* 0x453b90: the text from (x0, y0), broken at a space before what does not fit in x1 - x0, lines lh apart */
static void wrapped(igmenu *m, const ttf_size *f, rect r, const char *s, int lh)
{
    int x = r.x0, y = r.y0, width = r.x1 - r.x0;
    for (int guard = 0; guard < 64 && *s; guard++) {
        int len = (int)strlen(s), fit = ttf_fit(f, s, len, width);
        if (width >= ttf_extent(f, s, len)) { if (fit) text_out(m, f, x, y, s, len); return; }
        int n = fit;
        while (--n > 0 && !isspace((unsigned char)s[n])) {}
        if (n <= 0) n = fit;
        if (n <= 0) return;   /* (the original would go round for ever) */
        text_out(m, f, x, y, s, n);
        y += lh;
        s += n;
        while (*s && isspace((unsigned char)*s)) s++;
    }
}

static void rectangle(igmenu *m, rect r)
{
    /* Rectangle: the black pen round the inside of x0 .. x1 - 1, y0 .. y1 - 1, filled with GRAY_BRUSH */
    for (int y = r.y0; y < r.y1; y++) {
        if (y < 0 || y >= m->th) continue;
        for (int x = r.x0; x < r.x1; x++) {
            if (x < 0 || x >= m->tw) continue;
            int edge = y == r.y0 || y == r.y1 - 1 || x == r.x0 || x == r.x1 - 1;
            m->text[(size_t)y * (size_t)m->tw + (size_t)x] = edge ? m->pen : m->brush;
        }
    }
}

static const ttf_size *item_font(igmenu *m, int flags, const ttf_size *was)
{
    switch (flags & 0x3ff) {
    case 1: return &m->font[0];
    case 2: case 4: return &m->font[1];
    case 8: case 0x10: case 0x40: case 0x200: return (flags & 0x400) ? &m->font[3] : &m->font[2];
    case 0x20: return &m->font[4];
    case 0x80: case 0x100: return &m->font[5];
    default: return was;   /* no SelectObject: the font before stays */
    }
}

static void draw_item(igmenu *m, item *it, int selected, const ttf_size **font)
{
    const ttf_size *f = *font = item_font(m, it->flags, *font);
    rect r = it->lab;
    if (it->flags & 0x40) r.x0 += m->check->w + 2;
    if (selected) rectangle(m, r);
    if (it->label && f) {
        r.x0 += 3;   /* screen modes below 6: + 3, + 3, lines 0x18 apart */
        r.y0 += 3;
        wrapped(m, f, r, it->label, 0x18);
    }
    rect v = it->val;
    const char *text = NULL;
    char num[16];
    if ((it->flags & 0x60) && it->value) {
        if (it->flags & 0x40) blit_key(m, m->check, v.x0 + m->check->w + 5, v.y0 + 3);
        else blit_key(m, m->check, v.x0, v.y0);
    } else if (it->flags & 0x180) {
        if (it->value && !((it->flags & 0x1000) && it->value == 1 && !(it->flags & 0x4000))) {
            snprintf(num, sizeof num, "%d.00", it->value);
            text = num;
        } else text = "Off";
        if (!(it->flags & 0x100))
            for (int k = 0; k < it->value; k++) blit_key(m, m->check, it->lab.x0 + 5 + k * 0x11, it->lab.y0 + 0x1c);
    } else if (it->names) text = it->names[it->value];
    if (text && f) {
        int n = (int)strlen(text), cx = ttf_extent(f, text, n);
        if (v.x1 - v.x0 < cx) v.x0 = v.x1 - cx;
        text_out(m, f, v.x0, v.y0, text, n);
    }
}

void igmenu_draw(igmenu *m, uint8_t *rgb, int w, int h)
{
    if (!m || !m->open || m->cur < 0 || !m->text) return;
    page *p = &m->pg[m->cur];
    memset(m->text, 255, (size_t)m->tw * (size_t)m->th);
    const ttf_size *font = NULL;
    if (m->mission_kind) {
        /* the page's code "%05d-%03d" at (0xe2, 0x3c) in the version font (screen modes below 6) */
        char code[24];
        snprintf(code, sizeof code, "%05d-%03d", p->code / 1000, p->code % 1000);
        font = &m->font[6];
        text_out(m, font, 0xe2, 0x3c, code, (int)strlen(code));
    }
    for (int i = 0; i < p->n; i++) draw_item(m, &p->items[i], p->sel == i, &font);
    /* the background (mode 0) and the text picture (mode 1) at the page's place */
    const tex_image *bg = m->bg[m->cur];
    for (int r = 0; r < m->th; r++) {
        int y = m->oy + r;
        if (y < 0 || y >= h) continue;
        const uint8_t *s = bg->pix + (size_t)r * (size_t)bg->w, *t = m->text + (size_t)r * (size_t)m->tw;
        for (int c = 0; c < m->tw; c++) {
            int x = m->ox + c;
            if (x < 0 || x >= w) continue;
            int v = t[c] != 255 ? t[c] : c < bg->w ? s[c] : -1;
            if (v >= 0) memcpy(rgb + ((size_t)y * (size_t)w + (size_t)x) * 3, m->pal + v * 3, 3);
        }
    }
}

/* ---- scripts for the tools ---- */

int igmenu_script(igmenu *m, const bm_plyr *plyr, const char *script, void (*shot)(void *ctx, const char *name), void *ctx)
{
    int n = 0;
    const char *p = script;
    while (p && *p) {
        while (*p == ' ') p++;
        if (!*p) break;
        int x = 0, y = 0;
        char name[256];
        if (sscanf(p, "c:%d,%d", &x, &y) == 2) { igmenu_mouse(m, 1, x, y); igmenu_mouse(m, 0, x, y); }
        else if (sscanf(p, "d:%d,%d", &x, &y) == 2) igmenu_mouse(m, 1, x, y);
        else if (sscanf(p, "u:%d,%d", &x, &y) == 2) igmenu_mouse(m, 0, x, y);
        else if (!strncmp(p, "esc", 3)) { if (igmenu_is_open(m)) igmenu_close(m); else igmenu_open(m, plyr); }
        else if (sscanf(p, "p:%255[^ ]", name) == 1) { if (shot) shot(ctx, name); }
        n++;
        while (*p && *p != ' ') p++;
    }
    return n;
}
