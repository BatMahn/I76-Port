/* radarcam.c - the radar camera (radarcam.h; I76.EXE 0x4210b0, the tables of 0x41fcf0) */
#include "radarcam.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "radar.h"
#include "scene.h"
#include "swr.h"

struct radarcam {
    swr_target *t;
    int w, h;
    int have_tab;
    uint8_t tab[256];          /* 0x50a3a0 */
    uint8_t grey5, grey7;      /* 0x50a5d8, 0x50a658 */
    int painted;
};

radarcam *radarcam_new(void) { return calloc(1, sizeof(radarcam)); }

void radarcam_free(radarcam *rc)
{
    if (!rc) return;
    swr_free(rc->t);
    free(rc);
}

int radarcam_count(const radarcam *rc) { return rc ? rc->painted : 0; }

int radarcam_active(const game *g)
{
    const radar_state *r = g->radar;
    /* 0x4208f0: flag 1 and not 4; a target held (0x10) with flag 2 and +0x50 */
    return g->player >= 0 && r && r->built && (r->flags & 1) && !(r->flags & 4) && (r->flags & 0x10) && (r->flags & 2) &&
           r->target >= 0 && r->gun_set;
}

/* 0x43c050: the first entry with the least squared distance */
static uint8_t nearest(const uint8_t *pal, float r, float g, float b)
{
    int best = 0;
    float bd = 1e6f;
    for (int i = 0; i < 256; i++) {
        float dr = r - pal[i * 3] / 255.0f, dg = g - pal[i * 3 + 1] / 255.0f, db = b - pal[i * 3 + 2] / 255.0f;
        float d = dg * dg + dr * dr + db * db;
        if (d < bd) { bd = d; best = i; }
    }
    return (uint8_t)best;
}

static float lum(const uint8_t *pal, int i)
{
    /* 0x43c010's floats, 0.3 r + 0.59 g + 0.11 b (summed b, g, r as the original's x87 order) */
    return pal[i * 3 + 2] / 255.0f * 0.11f + pal[i * 3 + 1] / 255.0f * 0.59f + pal[i * 3] / 255.0f * 0.3f;
}

/* 0x41fcf0's tables: the greys and the luminance map 0x50a3a0 */
static void tables(radarcam *rc, const uint8_t pal[768], const uint8_t ramp[256])
{
    float L[255];
    for (int j = 0; j < 255; j++) L[j] = lum(pal, ramp[j]);
    rc->grey7 = nearest(pal, 0.7f, 0.7f, 0.7f);   /* 0x3f333333 */
    rc->grey5 = nearest(pal, 0.5f, 0.5f, 0.5f);
    for (int i = 0; i < 256; i++) {
        float l = lum(pal, i), best = 1e6f;
        int bj = 0;
        for (int j = 0; j < 255; j++) {
            float d = (l - L[j]) * (l - L[j]);
            if (d < best) { best = d; bj = j; }   /* fcom: strictly less */
        }
        rc->tab[i] = ramp[bj];
    }
    rc->have_tab = 1;
}

int radarcam_paint(radarcam *rc, const game *g, const uint8_t pal[768], const uint8_t ramp[256], const uint8_t *mask,
                   int mw, int mh, uint8_t *pix, int w, int h)
{
    if (!rc || !pix || w <= 0 || h <= 0 || !g->scn || !radarcam_active(g)) return 0;
    if (!mask) return 0;                               /* 0x4d3aa4 clear: no camera */
    if (!rc->have_tab) tables(rc, pal, ramp);
    if (!rc->t || rc->w != w || rc->h != h) {
        swr_free(rc->t);
        rc->t = swr_new(w, h);
        rc->w = w;
        rc->h = h;
        if (!rc->t) return 0;
    }
    const float *m = g->radar->gun;                   /* +0x10: right, up, fwd, position */
    /* 0x43c8a0(picture, 30, -1, 500, 1) clamps the field of view to 2.35619; 0x43ca60(10) the zoom to 8 */
    const float fov = 2.35619f, zoom = 8.0f;
    swr_camera cam;
    memset(&cam, 0, sizeof cam);
    cam.focal = zoom / tanf(fov * 0.5f);
    cam.znear = 0.05f;
    memcpy(cam.right, m, sizeof cam.right);
    memcpy(cam.up, m + 3, sizeof cam.up);
    memcpy(cam.fwd, m + 6, sizeof cam.fwd);
    memcpy(cam.pos, m + 9, sizeof cam.pos);
    static const uint8_t black[3] = { 0, 0, 0 };
    swr_clear(rc->t, black, black);
    /* the fills first (fidrender: 0x4210b0 fills, then paints the buckets over them): stored rows 0 .. 5h/8 (the
     * lower part) 0.5 grey, the rest 0.7 */
    int split = (h * 5) >> 3;
    for (int y = 0; y < h; y++) {
        int stored = h - 1 - y;
        memset(rc->t->index + (size_t)y * (size_t)w, stored < split ? rc->grey5 : rc->grey7, (size_t)w);   /* (row 5h/8 itself: the second fill) */
    }
    /* fidrender: then only the objects (0x424550), the effects (0x46c5e0) and the smoke (0x46e950) into the buckets,
     * ranged -10 .. 500, and 0x48d820 - no terrain, roads or sky */
    scene_draw_side(g->scn, rc->t, &cam, 500.0f, 1);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            size_t o = (size_t)y * (size_t)w + (size_t)x;
            uint8_t v = rc->t->index[o];
            v = rc->tab[v];                                /* 0x43d8a0 through 0x50a3a0 */
            /* 0x43d910 mode 1 with the mask (top-left aligned): 255 the view, 1 -> 255, else the mask */
            if (y < mh && x < mw) {
                uint8_t a = mask[(size_t)y * (size_t)mw + (size_t)x];
                v = a == 255 ? v : a == 1 ? 255 : a;
            }
            pix[o] = v;
        }
    }
    rc->painted++;
    return 1;
}
