/*
 * scatter.h - the ground scatter (I76.EXE 0x42edc0, a bucket type 4; option 0x5e14d2, Graphic Detail's "Terrain
 * Detail"), rebuilt by the "detail" work.
 *
 * Where it comes from: WRLD +95 names the mission's "backdrop" .SDF (0x494a30 places it at the origin; the retail
 * missions all name ngscrng1, "Scrounge"). Its SDFC class is 5, and class 5's row of the class table 0x4d3c20 has
 * 0x42ed80 in its second slot: the backdrop's children (its SGEO parts, 16 small quads within 100 units of the
 * origin) become the list 0x550998, each given flag 0x40 and class 5.
 *
 * Each frame, with the option on (0x407550 -> 0x42edc0):
 *   - the grid corner (0x4d5c68 / 0x4d5c70, floats, -1e-7 at the start) moves when the camera (+0x160 / +0x170) is
 *     west or south of it or more than 100 east or north: to the camera's x (and z) less its IEEE remainder by 100
 *     (fprem1), 100 added to a negative remainder - i.e. down to a multiple of 100;
 *   - h0 = the ground under the camera (0x491f00);
 *   - for each child (the list in its order: 0x41f320 puts a new child first, so the parts' last record first) and
 *     each of the nine offsets 0x4d5c78 (-100, 0, 100 in x by -100, 0, 100 in z, x fastest): the place P = offset +
 *     the child's position (+0x40 / +0x50) + the grid corner. The ground's surface type there (0x48e380: the top
 *     3 bits of the nearest corner's word) picks a row of 0x4a5a90 {on, level}: 0 {1, 0}, 1 {1, 1}, 5 {1, 2}, the
 *     others {0, 0}. 0x47dc70(child, level) - and when the child has no model at that level the whole scatter stops
 *     for the frame (`jne 0x42f316`). With a model of 3 vertices or more, a row that is on, the ground at P
 *     (0x491f00) not more than 5 over h0, P's depth not over 120 (`cmp ebp, 0x42f00001; jg`: the float's bits, so
 *     any negative depth passes) and 0x43d180 seeing a sphere of radius 2 there: the model is drawn at P on the
 *     ground, turned about the vertical to face the camera (the matrix 0x58c4a0 0x407550 builds each frame: rows
 *     (b, 0, -a), (0, 1, 0), (a, 0, b) for (a, b) = -(camera fwd x, fwd z) made unit length, (0, -1) when that is
 *     shorter than sqrt(1e-5)), lit by 0x43aa90 and each face filed as its own type-4 polygon by its deepest corner
 *     (scene.h scene_draw_scatter).
 * The levels are the SDF's: group 0 (level 0, NG1_BDY*), 2 (level 1, NG2_BDY*), 4 (level 2, NG3_BDY*), state 0.
 */
#ifndef I76_SCATTER_H
#define I76_SCATTER_H
#include "i76fs.h"
#include "msn.h"
#include "swr.h"

typedef struct scatter scatter;
struct scene;

/* the mission's backdrop as scatter; NULL when the mission names none, it does not load or its class is not 5 */
scatter *scatter_new(i76fs *fs, const msn_mission *m);
void scatter_free(scatter *sc);
/* 0x42edc0 for one frame (scene_draw calls it while it collects the depth buckets, after the objects) */
void scatter_draw(scatter *sc, struct scene *s, swr_target *t, const swr_camera *c);
#endif
