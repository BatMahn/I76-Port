/*
 * radarcam.h - the radar camera, rebuilt from I76.EXE 0x4210b0 (and its set-up in 0x41fbc0 / 0x41fcf0; docs/DECOMP.md
 * "The radar camera").
 *
 * 0x4208f0 (the player's radar picture) with a target held (radar flag 0x10), the camera on (flag 2,
 * radar_camera_toggle: 0x421430), the mask loaded (0x4d3aa4: 0x41fbc0 found `zradmask.map`, else "Radar Mask not
 * found, Radar Camara will be disabled") and a turret gun's matrix given this frame (+0x50: 0x421df0 from 0x455560 -
 * only a car with a turret has one) paints only this, instead of the sweep, lamps and blips:
 *   - the picture (the radar record's +0x80, the radar texture's size): rows 0 .. 5h/8 (stored bottom first) filled
 *     with 0x50a5d8 = nearest(0.5, 0.5, 0.5), rows 5h/8 .. h with 0x50a658 = nearest(0.7, 0.7, 0.7) (0x4392f0 clip,
 *     0x439420 fill)
 *   - a view (0x43c8a0(picture, 30, -1, 500, 1): the field of view clamped to 0.785398 .. 2.35619 - so 2.35619 -,
 *     far 500 within 100 .. 1000), zoomed by 0x43ca60(10) - clamped to 0.5 .. 8, so 8 -, placed at the radar record's
 *     +0x10 matrix (0x43cf00): the turret gun's world matrix; the depth buckets' range -10 .. 500 (0x5f31a4 /
 *     0x5f319c); the world drawn into it (0x424550, 0x46c5e0, 0x46e950, 0x48d820) - no sky
 *   - every pixel through 0x50a3a0 (0x43d8a0): for each palette entry, the colour-ramp entry 0x50a4d8[j] (j < 255,
 *     the first of the least) whose luminance 0.3 r + 0.59 g + 0.11 b is nearest its own - the picture in the radar's
 *     greens
 *   - `zradmask.map` over it with 0x43d910 mode 1 (0x5d0450 with row 1 made 255 by 0x43c0c0(1, 0xff), and its last
 *     entry made [0x58dcb8] for the blit): mask 255 keeps the view, mask 1 gives 255, anything else is the mask's
 * The port draws the world with scene_draw (focal = zoom / tan(fov / 2)) and takes the pixels nothing painted (the
 * sky's) as the grey fill.
 */
#ifndef I76_RADARCAM_H
#define I76_RADARCAM_H
#include <stdint.h>

struct game;
typedef struct radarcam radarcam;

radarcam *radarcam_new(void);
void radarcam_free(radarcam *rc);
/* 0x4208f0's test for the camera path: target held, flag 2, the gun's matrix given (the mask is radarcam_paint's) */
int  radarcam_active(const struct game *g);
/* 0x4210b0 into pix (w x h palette indices, rows top first, the radar picture); pal the mission's palette, ramp the
 * radar's colour ramp (0x50a4d8), mask zradmask.map (rows top first, mw x mh; NULL: not drawn - 0x4d3aa4 clear).
 * Returns 1 when it painted */
int  radarcam_paint(radarcam *rc, const struct game *g, const uint8_t pal[768], const uint8_t ramp[256], const uint8_t *mask,
                    int mw, int mh, uint8_t *pix, int w, int h);
/* the port's counter, for the harness: pictures painted */
int  radarcam_count(const radarcam *rc);
#endif
