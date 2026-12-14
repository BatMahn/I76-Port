/*
 * i76win.h - the game's window for players (the "window" pass; all of it is the port's own - the original runs
 * full screen through DirectDraw at the options' resolution, ASSUMPTIONS.md "window"):
 *
 *   - the 640 x 480 picture kept 4:3 in any window shape, with black bars (SDL's logical presentation), optionally
 *     scaled by whole multiples only (integer_scale) - while the window is big enough for 1x
 *   - full screen on and off: Alt+Enter everywhere, Cmd+F (and Cmd+Ctrl+F) on macOS. None of these is bound in the
 *     shipped INPUT.MAP or GAMEKEY.MAP (Enter alone is weapon_cycle, F11 is PRESET_VIEW_5, F12 TOGGLE_VIDEOMODE, Alt+F
 *     the release build's dead TOGGLE_FRAMERATE): the key press that toggles is kept from the game
 *   - the window's size, place and full-screen state kept in I76PORT.CFG beside I76PLYR.DEF (bookmark.h's folder:
 *     the game folder when it is writable, else the per-user folder or I76_SAVE_DIR) and put back next time; a
 *     place no longer on any display is dropped (centred instead)
 *   - a default size for the display: 4:3 at 85 % of its usable height (integer_scale: the largest whole multiple of
 *     640 x 480 that fits 92 % of it), centred
 *   - high pixel density windows (macOS Retina: the picture is scaled to the display's own pixels)
 *
 * I76PORT.CFG is plain text, one "key=value" a line, '#' a comment; unknown keys are ignored and kept out:
 *     window=1280x960        the windowed size (screen coordinates: points on macOS, pixels elsewhere)
 *     position=200,100       the windowed top-left corner (absent: centred)
 *     fullscreen=0           1: start full screen (the desktop's own mode, no mode change)
 *     integer_scale=0        1: whole-multiple scaling only
 *     videos=original        vidfx: the cutscenes' look - original (the default: as before), smooth, scanlines, crt,
 *                            crt_curved (src/vidfx.h, from the MechWarrior 2 port; a port presentation option)
 *     video_fit=4:3          vidfx: the cutscenes' shape - 4:3 (the default: black bars), fill (cropped), stretch
 */
#ifndef I76_WIN_H
#define I76_WIN_H
#include <SDL3/SDL.h>

/* the settings file, read from folder (NULL or "": none - the defaults) */
void win_load(const char *folder);
/* a command-line option of this file: -fullscreen, -windowed, -integer, -smooth (no integer scaling); vidfx:
 * -videos=<look>, -video_fit=<fit> (kept in the file as the others); 1 if it was one */
int  win_option(const char *arg);
/* the window and its renderer for a w x h picture; NULL on failure (SDL_GetError) */
SDL_Window *win_open(const char *title, int w, int h, SDL_Renderer **ren);
/* every event through here first: 1 when it was the full-screen key (leave it out of the game) */
int  win_event(const SDL_Event *e);
/* a point in window coordinates (a mouse event's or SDL_GetMouseState's) in the picture's 0 .. w, 0 .. h; 1 if it
 * is on the picture, 0 if on a black bar or outside (x, y then clamped to the picture) */
int  win_picture_point(float wx, float wy, float *x, float *y);
/* the mouse pointer: hidden while a mission plays (1), shown in the menus (0) */
void win_mission_cursor(int in_mission);
/* write I76PORT.CFG (also done on every full-screen toggle) and forget the window */
void win_close(void);
/* vidfx: the cutscenes' look (VIDFX_*) and *fit (VIDFX_FIT_*); win_movie_next: the next look (which 0) or fit (1),
 * written to the file at once */
int  win_movie_look(int *fit);
void win_movie_next(int which);
/* the file's path ("" none) for messages */
const char *win_cfg_path(void);
#endif
