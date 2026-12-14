/*
 * i76movie.h - vidfx: the cutscenes' looks and fits on the screen (the port's own presentation option, ported from the
 * MechWarrior 2 port's tools/mw2shell.c movie_present / movie_rows / movie_test_shot; the looks are src/vidfx.c).
 *
 * The original shows a Smacker cutscene stretched over its full-screen mode (I76.EXE 0x44e6e0); the port has drawn it
 * as the movie's own 640 x 480 texture through the window's 4:3 presentation (tools/i76win.h). That stays the default
 * (videos=original, video_fit=4:3) and is drawn exactly as before. The other choices (I76PORT.CFG videos= / video_fit=,
 * -videos= / -video_fit=, the V / F keys while a cutscene plays):
 *   - ORIGINAL with FILL / STRETCH: the same texture, scaled by the renderer into the fitted rectangle;
 *   - SMOOTH / SCANLINES / CRT / CRT_CURVED: drawn on the CPU at the window's real pixel size (Retina / 4K included),
 *     its rows shared out over the game's drawing threads (movie_set_runner), into a texture shown 1:1; when the CPU
 *     can't keep up (60 % of the movie's frame time twice running) the picture is drawn smaller for the rest of that
 *     movie (x 3/4 a step, to 1/2) and scaled up by the renderer - as the MW2 port does.
 * When the window is smaller than the movie (a look needs at least its 640 x 480 pixels) the plain picture is shown.
 */
#ifndef I76_MOVIE_H
#define I76_MOVIE_H
#include <SDL3/SDL.h>
#include "../src/smk.h"
#include "../src/swr.h"

/* the threads the looks' rows are drawn on (swr.h's runner: run(ctx, job, arg, parts)); NULL: the calling thread */
void movie_set_runner(swr_runner run, void *ctx);

typedef struct movie_view movie_view;
movie_view *movie_view_new(void);
void movie_view_free(movie_view *mv);
/* the frame m holds onto the current render target (the window, or the test hook's texture), not presented: tex is the
 * movie's own w x h texture with the frame already in it (the default picture). The settings are read every frame
 * (win_movie_look), so a change shows at once */
void movie_view_draw(movie_view *mv, SDL_Renderer *ren, SDL_Texture *tex, const smk *m);
/* a key while a cutscene plays: 1 if it was the port's V (next look) or F (next fit) - the setting changed, written to
 * I76PORT.CFG and named on the picture for two seconds. The original passes no key but Esc and Pause on in a cutscene
 * (the window procedure 0x402c90 in state 0x20), so these take nothing from it */
int  movie_view_key(movie_view *mv, SDL_Scancode sc);

/* TEST ONLY: I76_MOVIE_SHOT="WxH:file.png[:n]" with I76_MOVIE_FRAME=f - when frame f is decoded, the frame as a W x H
 * window shows it (drawn n times, default 1, through the same code into a W x H target texture) to the PNG, the time a
 * look took printed; returns 1 when it was taken (play_movie then stops). I76_MOVIE_KEYS="vf..": those keys pressed first
 * (as movie_view_key; the label then shows). I76_MOVIE_LOG: every frame's geometry and time */
int  movie_test_frame(void);   /* the frame the hook wants (-1: no hook) */
int  movie_test_shot(movie_view *mv, SDL_Renderer *ren, SDL_Texture *tex, const smk *m);
#endif
