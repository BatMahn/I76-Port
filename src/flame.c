/* flame.c - the flame stream's picture (flame.h; I76.EXE 0x46ce90 and 0x46d3d0's second half) */
#include "flame.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 0x4dcb00: the three records' names (13 each, the order of 0x46ce90's four loops) */
static const char *const art_prefix[3] = { "xfl1", "xfm1", "xfh1" };
static const int art_frame[13] = { 101, 102, 103, 104, 201, 202, 203, 204, 301, 302, 303, 304, 401 };

/* 0x4dca38, 0x4dca60: the cross-section before and after the stream meets something (x right, y up, z forward) */
static const float tri_free[9] = { 0.15f, 0.0f, 0.0f, -0.075f, 0.1299f, 0.0f, -0.075f, -0.1299f, 0.0f };
static const float tri_met[9] = { 0.0f, -0.01f, 0.0f, 0.1299f, 0.0f, 0.0f, -0.1299f, 0.0f, 0.0f };
/* 0x4dca88: the quads' corner pairs; 0x4dcaa0 .. 0x4dcac4: u, v (and a third value, 1) */
static const int pair[3][2] = { { 0, 1 }, { 1, 2 }, { 2, 0 } };
static const float uv_a0[2] = { 0, 0 }, uv_ac[2] = { 1, 0 }, uv_b8[2] = { 1, 1 }, uv_c4[2] = { 0, 1 };

flame_art *flame_art_load(i76fs *fs)
{
    flame_art *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    for (int m = 0; m < 3; m++) {
        int all = 1;
        for (int k = 0; k < 13; k++) {
            char name[16];
            snprintf(name, sizeof name, "%s_%d.map", art_prefix[m], art_frame[k]);
            a->tex[m][k] = tex_load(fs, name);     /* 0x47dfc0: the .vqm of that name, else the .map */
            if (!a->tex[m][k]) {
                all = 0;
                fprintf(stderr, "Flamer frame (%s) missing\n", name);   /* 0x407470 with 0x4dce14 .. 0x4dcdb0 */
            }
        }
        a->kind[m] = all ? 0x54 : 0xe3;
    }
    return a;
}

void flame_art_free(flame_art *a)
{
    if (!a) return;
    for (int m = 0; m < 3; m++)
        for (int k = 0; k < 13; k++) tex_free(a->tex[m][k]);
    free(a);
}

void flame_pic_reset(flame_pic *p)
{
    memset(p, 0, sizeof *p);
    p->met_slot = -1;
}

void flame_pic_begin(flame_pic *p, int n)
{
    /* 0x46d47c .. 0x46d4aa: s = 1, the meeting slot -1, g = 0.05 x n x 2.3 / n (on the x87 stack, stored as a float) */
    p->scale = 1.0f;
    p->met_slot = -1;
    p->grow = (float)((double)0.05f * (double)n * (double)2.3f / (double)n);
    memcpy(p->tri, tri_free, sizeof p->tri);       /* 0x46d4f0: the first point's triangle, unscaled */
    p->ok = 0;
}

void flame_pic_point(flame_pic *p, int slot, const float M[9], const float P[3], int met)
{
    if (slot < 0 || slot >= FLAME_SLOTS) return;
    /* 0x46d53a: 0x452740 of the loop's triangle by the gun's rows at the point */
    for (int k = 0; k < 3; k++) {
        const float *q = p->tri + k * 3;
        for (int c = 0; c < 3; c++) p->sec[slot][k * 3 + c] = P[c] + q[0] * M[c] + q[1] * M[3 + c] + q[2] * M[6 + c];
    }
    /* 0x46d566 .. 0x46d6fa: the next point's triangle by the meeting flag, x s; then s += g */
    memcpy(p->tri, met ? tri_met : tri_free, sizeof p->tri);
    for (int k = 0; k < 9; k++) p->tri[k] *= p->scale;
    p->scale += p->grow;
}

void flame_pic_meet(flame_pic *p, int n, int slot)
{
    /* 0x46d8ee .. 0x46d955: the first meeting's slot kept; g = (1 - (n - slot) / (n - first)) x 1.5 x g (fild / fidiv
     * on the x87 stack). The ring's head is always slot 0 (0x46d160), so first < n and the divisor is never 0 */
    if (p->met_slot == -1) p->met_slot = slot;
    int den = n - p->met_slot, num = n - slot;
    if (den == 0) return;
    p->grow = (float)((1.0 - (double)num / (double)den) * (double)1.5f * (double)p->grow);
}

void flame_pic_end(flame_pic *p, int head, int tail, int mode)
{
    /* 0x46db07 .. 0x46db69: the frames shown are the counters' values before they step (mod 4, 4, 4 and 1) */
    static const int mod[4] = { 4, 4, 4, 1 };
    for (int k = 0; k < 4; k++) {
        p->draw_anim[k] = p->anim[k];
        p->anim[k] = (p->anim[k] + 1) % mod[k];
    }
    p->head = head;
    p->tail = tail;
    p->mode = mode;
    p->ok = 1;
}

static flame_sink_fn sink;
static void *sink_ctx;

void flame_set_sink(flame_sink_fn fn, void *ctx)
{
    sink = fn;
    sink_ctx = ctx;
}

static void poly(swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p)
{
    if (sink) sink(sink_ctx, t, c, v, n, p);
    else swr_poly_paint(t, c, v, n, p);
}

static void corner(swr_vertex *v, const float *pos, const float uv[2])
{
    memcpy(v->p, pos, sizeof v->p);
    v->u = uv[0];
    v->v = uv[1];
    v->i = 1.0f;
}

static int finite3(const float *p) { return isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]); }

void flame_pic_draw(const flame_pic *p, const flame_art *a, swr_target *t, const swr_camera *c, const uint8_t *pal)
{
    if (!p || !a || !p->ok || p->mode < 0 || p->mode > 2 || p->head == p->tail) return;
    if (p->head < 0 || p->head >= FLAME_SLOTS || p->tail < 0 || p->tail >= FLAME_SLOTS) return;
    const int m = p->mode;
    /* kind 0x54: textured, texel 255 left out, flat (no LUM: 0x44a570 / 0x447640 as the models' textured flat faces);
     * kind 0xe3 (a picture missing) is not drawn here (ASSUMPTIONS.md) */
    if (a->kind[m] != 0x54) return;
    swr_paint paint = { .pal = pal, .key = 255, .edge = 1, .gouraud = 0 };
    int slot = p->head, guard = 0;
    do {
        int next = (slot + 1) % FLAME_SLOTS;       /* 0x5771f8 */
        const float *s0 = p->sec[slot], *s1 = p->sec[next];
        /* 0x46db78: the far end's frames for the segment before the tail, the start's at the head, else the middle's */
        int frame = p->tail - slot == 1 ? p->draw_anim[0] : slot == p->head ? 8 + p->draw_anim[2] : 4 + p->draw_anim[1];
        int ok = finite3(s0) && finite3(s0 + 3) && finite3(s0 + 6) && finite3(s1) && finite3(s1 + 3) && finite3(s1 + 6);
        /* 0x43d180 (a sphere of 10 round the middle of s1's third corner and s0's first against the view) is left to
         * the rasteriser's clipping (ASSUMPTIONS.md) */
        if (ok) {
            for (int q = 0; q < 3; q++) {
                int i = pair[q][0], j = pair[q][1];
                swr_vertex v[4];
                corner(&v[0], s0 + i * 3, uv_b8);
                corner(&v[1], s1 + i * 3, uv_c4);
                corner(&v[2], s1 + j * 3, uv_a0);
                corner(&v[3], s0 + j * 3, uv_ac);
                paint.tex = a->tex[m][frame];
                poly(t, c, v, 4, &paint);
            }
            swr_vertex v[3];
            corner(&v[0], s1, uv_a0);
            corner(&v[1], s1 + 3, uv_ac);
            corner(&v[2], s1 + 6, uv_b8);
            paint.tex = a->tex[m][12 + p->draw_anim[3]];
            poly(t, c, v, 3, &paint);
        }
        slot = next;
    } while (slot != p->tail && ++guard < FLAME_SLOTS);
}
