/*
 * swr.h - a small software rasteriser: z-buffered, perspective-correct, 8-bit textures through a palette. The port's
 * reference renderer for checking the loaders without a GPU (tools/i76shot.c) and the picture the SDL viewer shows.
 * Its spans are its own, but swr_poly_paint colours pixels by I76.EXE's rules (palette index, LUM row, transparent
 * texel 255, docs/DECOMP.md "Colours").
 */
#ifndef I76_SWR_H
#define I76_SWR_H
#include <stdint.h>

#include "tex.h"

typedef struct {
    int      w, h;
    uint8_t *rgb;     /* w * h * 3, rows top first */
    float   *depth;   /* w * h, 1 / view depth (0 = empty) */
    uint8_t *index;   /* w * h, the palette index last drawn there by swr_poly_paint / swr_band (0 after a clear) */
    uint8_t *layer;   /* w * h, swr_painter: what last wrote the depth there - 0 nothing, 1 the ground, 2 anything else */
} swr_target;

typedef struct {
    float pos[3], right[3], up[3], fwd[3];   /* orthonormal */
    float focal;                              /* in units of half the picture's width (1 = 90 degrees across) */
    float znear;
} swr_camera;

typedef struct { float p[3], u, v, i; } swr_vertex;   /* i: the vertex's shade 0 .. 1 (swr_paint.lum) */

/* how swr_poly_paint colours a polygon - the original's span drawers (I76.EXE 0x441480, 0x441c90, 0x43ea00,
 * 0x43ecd0, 0x446700 ...): every pixel is a palette index, optionally put through the LUM table */
typedef struct {
    const tex_image *tex;   /* NULL: the flat palette index colour */
    const uint8_t   *pal;   /* 256 x RGB */
    const uint8_t   *lum;   /* 256 x 256, lum[row << 8 | index]; NULL: the index as it is */
    int colour;             /* when tex is NULL */
    int key;                /* texel index left transparent, -1 none (the original's is 255) */
    int edge;               /* 1: texel = u * (w - 1), clamped to the texture (0x441480); 0: u * w, repeating (0x441c90) */
    int gouraud;            /* 1: the LUM row follows the vertices' i across the polygon (0x43ecd0); 0: vertex 0's */
    int background;         /* 1: only where nothing with depth has been drawn yet, and no depth written (the sky) */
    /* translucency through the mission's .TBL (docs/DECOMP.md "Translucency"): 0 none; 1 tbl[texel << 8 | under]
     * (0x443910 / 0x442d90: kinds 0x84, 0x94, 0xd4, 0xd5); 2 tbl[under << 8 | texel] (0x443320 / 0x444150: kinds
     * 0xa4, 0xb4). "under" is the palette index already in the picture; no LUM, depth tested but not written */
    int blend;
    const uint8_t *tbl;     /* 256 x 256, row 255 the identity (0x43c100) */
    int over;               /* 1: over whatever is there - no depth test, no depth written */
    int ground;             /* swr_painter: the ground (1 the terrain, 2 a road) - what is painted later goes over it */
    /* scene.c's face tree (0x4356f0): with swr_painter on, a pixel this tag last wrote (the same record) is painted
     * over without the depth test, and the pixel's layer takes the tag (3 .. 255; 0: none) */
    int tag;
    /* the shadows (shadow.h, kind 0xc0 -> 0x442a70): every pixel becomes dark[the index there] - only where once[] is
     * 0, which it then sets (once a frame) - with no depth test and no depth written */
    const uint8_t *dark;
    uint8_t *once;
} swr_paint;

swr_target *swr_new(int w, int h);
void swr_free(swr_target *t);
void swr_clear(swr_target *t, const uint8_t top[3], const uint8_t bottom[3]);
/* a convex polygon in world space (n <= 16). tex NULL: the flat colour rgb; else texels through pal (256 x RGB),
 * index key (0..255) left transparent (-1: none); shade scales the colour (1 = unlit). wrap: repeat the texture */
void swr_poly(swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const tex_image *tex, const uint8_t *pal,
              const uint8_t rgb[3], float shade, int key);
void swr_poly_paint(swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p);
/* the LUM row a shade picks: ceil((1 - s) * 7936) >> 8, kept to 8 bits as the original's 0xff00 mask does */
int swr_lum_row(float shade);
/* a screen-aligned sprite over pixels x0 .. x1, y0 .. y1 (0x43df60 mode 3), only where nothing with depth has been drawn:
 * texel 255 is left out, any other is drawn as lum[((base - the index already there) & 255) << 8 | texel] */
void swr_sprite(swr_target *t, float x0, float y0, float x1, float y1, const tex_image *tex, const uint8_t *pal,
                const uint8_t *lum, int base);
/* fx.c: a screen-aligned sprite at 1 / depth iz over x0 .. x1, y0 .. y1 (I76.EXE 0x442d90, polygon kind 0x8c), behind
 * anything nearer (with swr_painter on: over whatever is there) and writing no depth: texel row 0 at y1 (the corner with v = 0), each pixel tbl[texel << 8 | the
 * index already there] (the TBL's row 255 is the identity, so texel 255 leaves the pixel) */
void swr_sprite_tbl(swr_target *t, float x0, float y0, float x1, float y1, float iz, const tex_image *tex, const uint8_t *pal,
                    const uint8_t *tbl);
/* scene.c's depth buckets (bucket.h): while on, nothing is depth tested - every polygon is painted over whatever is
 * there, as I76.EXE's buckets, painted far to near without a depth buffer (0x48d820), are (fidrender: before, the
 * depth buffer still decided between records). The depth and layer planes are still written for what is drawn
 * after the buckets */
void swr_painter(int on);
/* perf: the band under the sky (scene.c, 0x4080d0) - for each pixel v = ax (x + 0.5) + ay (y + 0.5) + a0; where
 * bottom < v < top and nothing with depth has been drawn, the colour index through lum's row of (v - top) / scale;
 * and swr_clear_layer: the layer plane cleared */
void swr_band(swr_target *t, float ax, float ay, float a0, float bottom, float top, float scale, int colour,
              const uint8_t *lum, const uint8_t *pal);
void swr_clear_layer(swr_target *t);
/* perf: a batch. From swr_batch_begin(t) to swr_batch_end() the drawing calls on t (swr_poly_paint, swr_sprite,
 * swr_sprite_tbl, swr_band, swr_clear_layer and swr_painter) are kept, in order, and done at swr_batch_end - with the
 * picture's rows dealt out in blocks of four to the runner's parts: run(ctx, job, arg, parts) must call job(arg, k,
 * parts) once for each k = 0 .. parts - 1, from any threads, and return when all are done. Every pixel gets the same
 * operations in the same order as without the batch, so the picture is the same for any number of parts. With no
 * runner (or parts 1) the batch is drawn in the calling thread. swr_clear and swr_write_png on t draw what is kept
 * first */
typedef void (*swr_job)(void *arg, int part, int parts);
typedef void (*swr_runner)(void *ctx, swr_job job, void *arg, int parts);
void swr_set_runner(swr_runner run, void *ctx, int parts);
void swr_batch_begin(swr_target *t);
void swr_batch_end(void);
void swr_look(swr_camera *c, const float pos[3], float yaw, float pitch);
/* 0 on success */
int swr_write_png(const swr_target *t, const char *path);
#endif
