/* vidfx.h - optional CPU looks for the Smacker cutscenes (I76PORT.CFG videos= / video_fit=, the -videos= / -video_fit=
 * options, the V / F keys while a cutscene plays: tools/i76.c, tools/i76win.c).
 * A PORT PRESENTATION OPTION, not original behaviour: the original shows its cutscenes stretched over its full-screen
 * mode (I76.EXE 0x44e6e0), which ORIGINAL with the 4:3 fit keeps (the port's picture as before this file).
 *
 * Ported from the MechWarrior 2 port (github.com/BatMahn/MW2-Port, src/vidfx.c / vidfx.h, v2.55 - the same owner and
 * licence, GPL-2.0-or-later), there adapted from its Mercenaries fork and the GBL port. The looks' constants and
 * arithmetic are the MW2 port's, unchanged; this copy adds the names, the fits and the fitted picture's geometry (in
 * the MW2 port those are in portcfg.c and tools/mw2shell.c's movie_fit_rect / movie_frame).
 *
 * Input is palette-indexed; output is RGB24 at the requested pixel size.
 * ORIGINAL uses solid source-pixel blocks; SMOOTH uses Mitchell-Netravali taps;
 * SCANLINES uses narrow source-line beams; CRT adds bloom and an aperture grille;
 * CRT_CURVED adds the GBL filter's two-pass curved-screen approximation.
 * (I76's game draws ORIGINAL itself - the movie's own texture scaled by the renderer, as before - so the vidfx ORIGINAL
 * code is there for the test hook's comparison and kept as the MW2 port has it.)
 */
#ifndef I76_VIDFX_H
#define I76_VIDFX_H
#include <stdint.h>
enum { VIDFX_ORIGINAL, VIDFX_SMOOTH, VIDFX_SCANLINES, VIDFX_CRT, VIDFX_CRT_CURVED, VIDFX_COUNT };
/* the picture's shape in the window: 4:3 the whole picture, black bars (the default); FILL 4:3 kept, the window covered
 * (the picture's edges cropped); STRETCH the whole window */
enum { VIDFX_FIT_43, VIDFX_FIT_FILL, VIDFX_FIT_STRETCH, VIDFX_FIT_COUNT };
extern const char *const VIDFX_NAME[VIDFX_COUNT];          /* "original", "smooth", "scanlines", "crt", "crt_curved" */
extern const char *const VIDFX_LABEL[VIDFX_COUNT];         /* "FMV ORIGINAL" ... "FMV CURVED CRT" (the MW2 port's) */
extern const char *const VIDFX_FIT_NAME[VIDFX_FIT_COUNT];  /* "4:3", "fill", "stretch" */
extern const char *const VIDFX_FIT_LABEL[VIDFX_FIT_COUNT]; /* "FMV 4:3", "FMV FILL", "FMV STRETCH" */
/* a name (as above) -> its index, -1 if none */
int vidfx_look_named(const char *s);
int vidfx_fit_named(const char *s);

typedef struct { int x, y, w, h; } vidfx_rect;
/* the fitted picture (4:3) in a w x h output: its place and size (x, y negative when FILL crops) */
vidfx_rect vidfx_fit_rect(int fit, int w, int h);
/* a sw x sh movie fitted into a w x h output: *d the picture's place; the picture drawn at its size times sc (1: the
 * output's pixels; less when the CPU can't keep up - the GPU then scales it up), *iw x *ih; the rows of it inside the
 * output ya .. yb-1. 0, or -1 when it can't be drawn in a look (the picture smaller than the movie, or too large) */
int vidfx_geometry(int fit, int w, int h, int sw, int sh, double sc, vidfx_rect *d, int *iw, int *ih, int *ya, int *yb);

typedef struct vidfx vidfx;
vidfx *vidfx_new(void);
void vidfx_free(vidfx *v);
/* Return 0 on success, -1 for invalid dimensions/pitch or allocation failure.
 * Output must be at least the source size; the presenter can downscale later.
 * On error the output is unspecified and must not be presented as a good frame.
 * Source dimensions are bounded to 4096; output dimensions to 8192.
 */
int vidfx_render(vidfx *v, int mode, const uint8_t *pix, int sw, int sh,
                 const uint8_t (*pal)[3], uint8_t *out, int ow, int oh, int pitch);
/* The same in two steps, so the output rows can be drawn on several threads: vidfx_prepare does the frame's source-sized
 * work (0, or -1 as vidfx_render), then vidfx_rows draws output rows y0 .. y1-1 (0 <= y0) into out (row y at out + (y - y0)
 * pitch: out is row y0's start); calls for separate bands may run at the same time. Same pixels as vidfx_render. */
int vidfx_prepare(vidfx *v, int mode, const uint8_t *pix, int sw, int sh, const uint8_t (*pal)[3], int ow, int oh);
int vidfx_rows(vidfx *v, uint8_t *out, int pitch, int y0, int y1);
/* (I76 port) vidfx_prepare in parts, for threads: vidfx_prepare_begin (the tables; -1 as vidfx_prepare, else the number of
 * stages n), then for each stage 0 .. n-1 in turn vidfx_prepare_part over every SOURCE row 0 .. sh-1 - in bands that may
 * run at the same time within a stage; a stage starts when the one before has finished. Same pixels as vidfx_prepare */
int vidfx_prepare_begin(vidfx *v, int mode, const uint8_t *pix, int sw, int sh, const uint8_t (*pal)[3], int ow, int oh);
void vidfx_prepare_part(vidfx *v, int stage, int y0, int y1);
#endif
