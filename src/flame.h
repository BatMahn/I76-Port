/*
 * flame.h - the flame stream's picture, rebuilt from I76.EXE (docs/DECOMP.md "The flame stream's picture"; the stream
 * itself - its points, tests and burns - is proj.c's).
 *
 * The art (0x46ce90, once at the start from 0x401290): three records of 57 dwords at 0x4dcb00, one per stream mode
 * (the GDF kind - 9: 0 flamethrower, 1 gas launcher, 2 napalm / Pyro-Tomic), each 13 .MAP names - four frames of the
 * far end "xf?1_101" .. 104, four of the middle 201 .. 204, four of the start at the gun 301 .. 304, and the end cap
 * 401 (xfl1, xfm1, xfh1) - loaded by 0x47dfc0 (the .VQM of the same name), then the polygon kind: 0x54 (textured,
 * texel 255 transparent, flat: no LUM) when all thirteen loaded, else 0xe3.
 *
 * The cross-sections (0x46d3d0's point loop, interleaved with proj.c's laying of the points): every point of the
 * stream has a triangle, the one before it (0x4dca38: (0.15, 0, 0), (-0.075, 0.1299, 0), (-0.075, -0.1299, 0) in the
 * gun's frame; once the stream has met something 0x4dca60: (0, -0.01, 0), (0.1299, 0, 0), (-0.1299, 0, 0)) scaled by
 * s and put at the point with the gun's rotation (0x452740) into the record's ring of 20 (+0x8c, 9 floats a slot).
 * s starts at 1 and grows by g = 0.05 x n x 2.3 / n (0.115) a point; at each point where the stream meets something
 * (or has met it) g becomes (1 - (n - this slot) / (n - the slot of the first meeting)) x 1.5 x g - 0 at the first
 * meeting, so the sections stop growing there.
 *
 * The picture (0x46d3d0's second half): the frame counters +0x28, +0x2c, +0x30, +0x34 step (mod 4, 4, 4, 1) once a
 * laying, each segment drawing with the values before the step. For each segment from the head to the tail (slot to
 * the next): skipped when a sphere of 10 round the middle of (the next section's third corner, this one's first) is
 * outside the view (0x43d180); else three quads over the corner pairs (0, 1), (1, 2), (2, 0) (0x4dca88) - this
 * slot's corner a, the next's a, the next's b, this one's b with u, v (1, 1), (0, 1), (0, 0), (1, 0) (0x4dcab8,
 * 0x4dcac4, 0x4dcaa0, 0x4dcaac; a third value 1 each) - textured with the far-end frame for the segment just before
 * the tail, the start frame for the one at the head, else the middle frame; then a triangle over the next section's
 * corners (u, v (0, 0), (1, 0), (1, 1)) with the cap. Each goes into the depth buckets by its nearest corner (0x48e060,
 * 0x48db50).
 */
#ifndef I76_FLAME_H
#define I76_FLAME_H
#include "i76fs.h"
#include "swr.h"
#include "tex.h"

#define FLAME_SLOTS 20

typedef struct {
    int        kind[3];        /* 0x4dcbe0 + 0xe4 x mode: 0x54 when the mode's 13 pictures loaded, else 0xe3 */
    tex_image *tex[3][13];     /* end 0 - 3, middle 4 - 7, start 8 - 11, cap 12 */
} flame_art;

/* the picture's part of a stream record (0x46d160's 0x360 bytes) */
typedef struct {
    float sec[FLAME_SLOTS][9]; /* +0x8c: each point's triangle in the world */
    float tri[9];              /* the loop's triangle for the next point */
    float scale, grow;         /* the loop's s and g */
    int   met_slot;            /* the slot of the first meeting, -1 none */
    int   anim[4];             /* +0x28, +0x2c, +0x30, +0x34 */
    int   draw_anim[4];        /* their values before this laying's step: what the picture shows */
    int   head, tail, mode, ok;
} flame_pic;

/* 0x46ce90; NULL only without memory. flame_art_free takes NULL */
flame_art *flame_art_load(i76fs *fs);
void flame_art_free(flame_art *a);
/* 0x46d160: a new record's counters (+0x28 .. +0x34 = 0) */
void flame_pic_reset(flame_pic *p);
/* the point loop: begin with the record's point count n; for each point (slot of the ring, the gun's rows M - right,
 * up, forward - and the point P), before the point moves on, with met the stream's meeting flag so far; meet at a
 * point where the stream meets something (or has met it) after the hit test; end after the loop */
void flame_pic_begin(flame_pic *p, int n);
void flame_pic_point(flame_pic *p, int slot, const float M[9], const float P[3], int met);
void flame_pic_meet(flame_pic *p, int n, int slot);
void flame_pic_end(flame_pic *p, int head, int tail, int mode);
/* the picture of one record (fx.c's overlay through proj_flame_draw); pal the mission's palette */
void flame_pic_draw(const flame_pic *p, const flame_art *a, swr_target *t, const swr_camera *c, const uint8_t *pal);
/* fidrender: where flame_pic_draw's polygons go - fn(ctx, ...) for each (fx.c files them into the depth buckets as
 * 0x46d3d0 does, type 8 by the nearest corner); NULL: painted at once */
typedef void (*flame_sink_fn)(void *ctx, swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p);
void flame_set_sink(flame_sink_fn fn, void *ctx);
#endif
