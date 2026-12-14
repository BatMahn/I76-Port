/*
 * igmenu.h - the in-game menu I76.EXE opens over a mission on GAMEKEY.MAP's MAIN_MENU (Esc), rebuilt from the retail
 * I76.EXE (docs/DECOMP.md "The in-game menu (the igmenu work)" has every address):
 *
 *   0x4809b0  MAIN_MENU: with the game's state 0x4db008 & 0x10 (the menu up) 0x44b9c0 closes it, else 0x44b8f0 opens it
 *   0x44b8f0  open: the pending screen mode 0x4d8544 = 0x4d8540 = 0x5e14d0, the main page's items, the abort page's
 *             items by the mission (Reconfigure only without "no salvage management" and outside t01 / t13 / t17),
 *             0x44bc40 (fonts, the check mark x1.map, the page), I76PLYR.DEF's bytes kept (0x5e1490 -> 0x5e14f0), the
 *             state 0x10 (the game stops: 0x450fa0 gives dt 0 with state & 0x3e)
 *   0x44bf30  a page: its background (<6|3><name>.map), the text picture, each item's handler with event 6
 *   0x44ce70  drawing: the text picture cleared to 255, each item (0x44d090), then the background and the text
 *             picture (255 see-through) in the middle of the screen; the world under it is drawn every frame (0x40240b)
 *   0x44d7f0  the mouse (WM_LBUTTONDOWN / UP from 0x402c90 while the state is 0x10) - the menu has no keys but Esc
 *   0x44b9c0  close: the screen mode, I76PLYR.DEF written, the sound options applied, the state back to 1
 *   handlers  0x44c170 .. 0x44df90: events 4 (pressed), 2 (the screen mode's step), 6 (value from the option), 7 (option
 *             from the value), 8 (kept: Done), 9 (put back: Cancel)
 *
 * Text is GDI TrueType (ttf.h): "Lee" (the game folder's LEE_____.TTF) and "Arial Bold" (the system's; the port looks
 * for arialbd.ttf and the metric-compatible Liberation Sans Bold, else uses Lee - ASSUMPTIONS.md).
 *
 * Portable C, no SDL: the caller draws the world, then igmenu_draw over it, and feeds the left button's presses and
 * releases in 640 x 480 picture coordinates. What the handlers do to the game comes back through igmenu_effects.
 */
#ifndef I76_IGMENU_H
#define I76_IGMENU_H
#include <stddef.h>
#include <stdint.h>

#include "bookmark.h"
#include "i76fs.h"

typedef struct igmenu igmenu;

/* fs: the game folder (the pages' art, LEE_____.TTF); pal: the mission's palette (256 x RGB) the menu is drawn in;
 * mission: the mission file's name ("t01.msn": 0x484410 keeps its letter and number for the page codes and 0x401290 the
 * Reconfigure rule); folder: where I76PLYR.DEF is written on closing (NULL: not written). NULL if the art is missing */
igmenu *igmenu_new(i76fs *fs, const uint8_t pal[768], const char *mission, const char *folder);
void igmenu_free(igmenu *m);

/* 0x44b8f0 with I76PLYR.DEF's bytes as the game has them (0x5e1490: record, detail, sound, flags). 1 if it opened */
int  igmenu_open(igmenu *m, const bm_plyr *plyr);
/* fixes: 0x44dc80, the page after a lost mission (text: the failure line, or NULL) or a cheater's win (cheater_won 1):
 * the message, [Turn off Cheater Options,] Replay, [Reconfigure,] Abort Mission, Exit Game. The outcome is 0 while it is
 * up (0x401290 runs its loop until it is not); its close function (0x44dd80) makes 0 into 2. 1 if it opened */
int  igmenu_open_end(igmenu *m, const bm_plyr *plyr, int cheater_won, const char *text);
/* 0x44b9c0 (MAIN_MENU again); the menu's own Exit / Cancel / Yes / No close it the same way */
void igmenu_close(igmenu *m);
int  igmenu_is_open(const igmenu *m);
/* the left button pressed (down 1) or let go (0) at x, y (WM_LBUTTONDOWN / WM_LBUTTONUP -> 0x44d7f0) */
void igmenu_mouse(igmenu *m, int down, int x, int y);
/* 0x44ce70 over a 640 x 480 RGB picture of the world (rows top first) */
void igmenu_draw(igmenu *m, uint8_t *rgb, int w, int h);

/* the mission's outcome 0x4a80f4 as the menu left it: 5 the mission goes on, 2 Abort Mission, 7 Replay, 8 Reconfigure,
 * 10 Exit Game (0x401280 from 0x44ce20 / 0x44c270 / 0x44c300 / 0x44cdf0) */
int  igmenu_outcome(const igmenu *m);
/* I76PLYR.DEF's bytes as the menu has them now (0x5e1490 ..) */
const bm_plyr *igmenu_plyr(const igmenu *m);

/* what the handlers asked of the game since the last call */
enum {
    IGM_FX_DETAIL = 1,   /* the 14 detail bytes changed: apply them (scene_set_detail, the mirror) */
    IGM_FX_BRIGHT = 2,   /* Monitor Brightness (0x43c2d0, at once on every change) */
    IGM_FX_AUDIO  = 4,   /* the sound bytes: levels / channels (0x4671d0, 0x467100; 0x468800 / 0x46fd20 on closing) */
    IGM_FX_ARCADE = 8,   /* arcade physics kept (0x475c70: the player's car's 0x10000) - igmenu_plyr()->flags & 1 */
    IGM_FX_SOUND  = 16,  /* a sound to play now: "cammo.wav" (SFX level, 0x468910) or "croger.wav" (voice, 0x468970) */
    IGM_FX_RESUME = 32,  /* closed with the mission going on: sounds resumed (0x467a20), the music restarted (0x4686c0) */
    IGM_FX_CHEAT_OFF = 64 /* fixes: the end page's Turn off Cheater Options (0x44dbe0: 0x4e8a78 = 0, flags & ~0x1c written) */
};
unsigned igmenu_effects(igmenu *m, char sound[16]);

/* the tools' scripted input, space-separated: "c:x,y" a click (press, release), "d:x,y" / "u:x,y" a press / a release,
 * "esc" MAIN_MENU (opens or closes), "p:name" calls shot(ctx, name). Returns the number of events run */
int  igmenu_script(igmenu *m, const bm_plyr *plyr, const char *script, void (*shot)(void *ctx, const char *name), void *ctx);
#endif
