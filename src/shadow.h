/*
 * shadow.h - the shadows of the world objects, as I76.EXE draws them (docs/DECOMP.md "Shadows"):
 *
 *   0x424b90 files, for every object of the world list that is in view and whose middle is less than 50 deep (option
 *            0x5e14d6 on), a shadow record into the depth buckets before the objects themselves: type 11 for the
 *            structures (list B; it leaves ranges as a road does, 0x48d2a0), type 3 for the vehicles (list A, 0x42e640:
 *            classes 1, 7, 9), each by the object's z - r.
 *   0x48cd60 -> 0x4a3c20 paints one: the light (0x43b050), then every part of the object in turn (0x4a36f0; 0x4a3a80 for
 *            a class-9 object): a ray from the part's middle 128 away from the light is followed down to the ground by
 *            halving (0x4a35c0), the ground there becomes a plane through three points around the hit (0x452480), and
 *            each of the part's faces that looks away from the light (plane normal . light in the part's space not
 *            negative) is flattened onto that plane along the light (0x451a30) and drawn as polygon kind 0xc0: every
 *            pixel under it becomes 0x5c0350[pixel], once a frame (0x442a70; the bitmap is cleared by 0x407550 ->
 *            0x439390). A class-9 object's faces without the third flag byte are drawn as kind 0 instead: flat colour
 *            0xfe at shade 0.
 *   0x43b690 builds 0x5c0350 from the palette: each colour's HSV value raised by 0.35 (at most to 0.95, in sixteen
 *            steps) and lowered by 0.6, the nearest palette entry.
 *
 * Not shadows: 0x42edc0 (bucket type 4), which docs/DECOMP.md once listed as "shadows", scatters a list of small
 * models (0x550998) over a 100-unit grid around the camera by the ground's surface type (option 0x5e14d2).
 */
#ifndef I76_SHADOW_H
#define I76_SHADOW_H
#include <stdint.h>

#include "light.h"
#include "msn.h"

/* the bucket types 0x424b90 gives the shadow records */
enum { SHADOW_VEHICLE = 3, SHADOW_STRUCTURE = 11 };

/* 0x43b690's first table (0x5c0350): the darker colour of each palette entry. pal: 256 x RGB */
void shadow_table(uint8_t dark[256], const uint8_t *pal);
/* fidrender: the same function's other table, 0x5af150 - sixteen rows (row k, column c: the palette entry nearest c's
 * colour with its HSV value raised k steps of min(0.35, 0.95 - value) / 16; columns 0xe0 .. 0xef: in every row the
 * entry nearest the column's own colour), the sixteen rows before the TBL (0x5b0150) */
void shadow_bright(uint8_t rows[16 * 256], const uint8_t *pal);

/* 0x43b050: the direction towards the light that casts the object's shadows. By day (day == 1) the sun's (0x5e0460);
 * by night the strongest of the frame's visible lights at the object's middle mid (world) when it beats 1.5 x the
 * moon's strength, else the moon's. m (may be NULL) gives the ground under the lights (0x43a4d0's +0x60) */
void shadow_light(float out[3], int day, const float sun[3], float strength, const light_set *L, const msn_mission *m,
                  const float mid[3]);

/* 0x4a3870 for one part: the ground plane under the part's middle p (world) along the light l, and the projection
 * onto it (0x451a30). -1 when there is no shadow: the ray does not reach the ground within 128 in ten halvings, or
 * the light grazes the plane (n . l under 0.1) */
typedef struct { double n[3], d, k, l[3]; } shadow_proj;
int  shadow_setup(shadow_proj *sp, const msn_mission *m, const float l[3], const float p[3]);
/* a point of the part (world) flattened onto the plane along the light */
void shadow_point(const shadow_proj *sp, const float x[3], float out[3]);
#endif
