#include "swr.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void batch_flush_if(const swr_target *t);   /* perf: the batch (swr_batch_begin) */

swr_target *swr_new(int w, int h)
{
    swr_target *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->w = w;
    t->h = h;
    t->rgb = malloc((size_t)w * (size_t)h * 3);
    t->depth = malloc((size_t)w * (size_t)h * sizeof(float));
    t->index = calloc((size_t)w * (size_t)h, 1);
    t->layer = calloc((size_t)w * (size_t)h, 1);
    if (!t->rgb || !t->depth || !t->index || !t->layer) { swr_free(t); return NULL; }
    return t;
}

void swr_free(swr_target *t)
{
    if (!t) return;
    free(t->rgb);
    free(t->depth);
    free(t->index);
    free(t->layer);
    free(t);
}

void swr_clear(swr_target *t, const uint8_t top[3], const uint8_t bottom[3])
{
    batch_flush_if(t);
    /* perf: each row's colour once and the row filled; the depth, index and layer planes cleared at once */
    for (int y = 0; y < t->h; y++) {
        float k = t->h > 1 ? (float)y / (float)(t->h - 1) : 0;
        uint8_t c[3];
        for (int i = 0; i < 3; i++) c[i] = (uint8_t)((float)top[i] + ((float)bottom[i] - (float)top[i]) * k);
        uint8_t *o = t->rgb + (size_t)y * (size_t)t->w * 3;
        size_t row = (size_t)t->w * 3, done = row ? 3 : 0;
        if (row) memcpy(o, c, 3);
        while (done < row) {   /* the row doubled into itself */
            size_t n = done < row - done ? done : row - done;
            memcpy(o + done, o, n);
            done += n;
        }
    }
    memset(t->depth, 0, (size_t)t->w * (size_t)t->h * sizeof *t->depth);
    memset(t->index, 0, (size_t)t->w * (size_t)t->h);
    memset(t->layer, 0, (size_t)t->w * (size_t)t->h);
}

void swr_look(swr_camera *c, const float pos[3], float yaw, float pitch)
{
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    memcpy(c->pos, pos, sizeof c->pos);
    c->fwd[0] = sy * cp; c->fwd[1] = sp; c->fwd[2] = cy * cp;
    c->right[0] = cy; c->right[1] = 0; c->right[2] = -sy;
    c->up[0] = -sy * sp; c->up[1] = cp; c->up[2] = -cy * sp;
}

static int g_painter;

typedef struct { float x, y, iz, uz, vz; } sv;   /* screen x, y; 1/z; u/z; v/z */

static void tri(swr_target *t, const sv *a, const sv *b, const sv *c, const tex_image *tex, const uint8_t *pal,
                const uint8_t rgb[3], float shade, int key)
{
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    if (fabsf(area) < 1e-6f) return;
    float minx = fminf(a->x, fminf(b->x, c->x)), maxx = fmaxf(a->x, fmaxf(b->x, c->x));
    float miny = fminf(a->y, fminf(b->y, c->y)), maxy = fmaxf(a->y, fmaxf(b->y, c->y));
    int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx), y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > t->w - 1) x1 = t->w - 1;
    if (y1 > t->h - 1) y1 = t->h - 1;
    float inv = 1.0f / area;
    uint8_t flat[3];
    for (int i = 0; i < 3; i++) {
        float f = (float)rgb[i] * shade;
        flat[i] = (uint8_t)(f > 255 ? 255 : f);
    }
    for (int y = y0; y <= y1; y++) {
        float py = (float)y + 0.5f;
        for (int x = x0; x <= x1; x++) {
            float px = (float)x + 0.5f;
            float w0 = ((b->x - px) * (c->y - py) - (b->y - py) * (c->x - px)) * inv;
            float w1 = ((c->x - px) * (a->y - py) - (c->y - py) * (a->x - px)) * inv;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float iz = w0 * a->iz + w1 * b->iz + w2 * c->iz;
            size_t at = (size_t)y * (size_t)t->w + (size_t)x;
            if (iz <= t->depth[at]) continue;
            uint8_t *o = t->rgb + at * 3;
            if (tex) {
                float u = (w0 * a->uz + w1 * b->uz + w2 * c->uz) / iz, v = (w0 * a->vz + w1 * b->vz + w2 * c->vz) / iz;
                u -= floorf(u);
                v -= floorf(v);
                int tx = (int)(u * (float)tex->w), ty = (int)(v * (float)tex->h);
                if (tx >= tex->w) tx = tex->w - 1;
                if (ty >= tex->h) ty = tex->h - 1;
                uint8_t idx = tex->pix[(size_t)ty * (size_t)tex->w + (size_t)tx];
                if ((int)idx == key) continue;
                for (int i = 0; i < 3; i++) {
                    float f = (float)pal[idx * 3 + i] * shade;
                    o[i] = (uint8_t)(f > 255 ? 255 : f);
                }
            } else {
                memcpy(o, flat, 3);
            }
            t->depth[at] = iz;
        }
    }
}

typedef struct { float x, y, z, u, v, i; } cv;   /* view space */

/* clip against the near plane and project; returns the screen polygon's vertex count (0: nothing to draw) */
static int project(const swr_target *t, const swr_camera *c, const swr_vertex *v, int n, sv *s, float *si)
{
    cv in[17], out[34];
    if (n < 3 || n > 16) return 0;
    int behind = 0;
    for (int i = 0; i < n; i++) {
        float d[3] = { v[i].p[0] - c->pos[0], v[i].p[1] - c->pos[1], v[i].p[2] - c->pos[2] };
        in[i].x = d[0] * c->right[0] + d[1] * c->right[1] + d[2] * c->right[2];
        in[i].y = d[0] * c->up[0] + d[1] * c->up[1] + d[2] * c->up[2];
        in[i].z = d[0] * c->fwd[0] + d[1] * c->fwd[1] + d[2] * c->fwd[2];
        in[i].u = v[i].u;
        in[i].v = v[i].v;
        in[i].i = v[i].i;
        behind += in[i].z < c->znear;
    }
    if (behind == n) return 0;
    int m = 0;
    if (behind == 0) {
        memcpy(out, in, (size_t)n * sizeof *in);
        m = n;
    } else {
        for (int i = 0; i < n; i++) {
            const cv *a = &in[i], *b = &in[(i + 1) % n];
            int ia = a->z >= c->znear, ib = b->z >= c->znear;
            if (ia) out[m++] = *a;
            if (ia != ib) {
                float k = (c->znear - a->z) / (b->z - a->z);
                cv *o = &out[m++];
                o->x = a->x + (b->x - a->x) * k;
                o->y = a->y + (b->y - a->y) * k;
                o->z = c->znear;
                o->u = a->u + (b->u - a->u) * k;
                o->v = a->v + (b->v - a->v) * k;
                o->i = a->i + (b->i - a->i) * k;
            }
        }
    }
    if (m < 3) return 0;
    float half = (float)t->w * 0.5f, f = c->focal * half;
    for (int i = 0; i < m; i++) {
        float iz = 1.0f / out[i].z;
        s[i].x = half + out[i].x * f * iz;
        s[i].y = (float)t->h * 0.5f - out[i].y * f * iz;
        s[i].iz = iz;
        s[i].uz = out[i].u * iz;
        s[i].vz = out[i].v * iz;
        if (si) si[i] = out[i].i;
    }
    return m;
}

void swr_poly(swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const tex_image *tex, const uint8_t *pal,
              const uint8_t rgb[3], float shade, int key)
{
    sv s[34];
    batch_flush_if(t);
    int m = project(t, c, v, n, s, NULL);
    for (int i = 1; i + 1 < m; i++) tri(t, &s[0], &s[i], &s[i + 1], tex, pal, rgb, shade, key);
}

/* (int)floorf(x) and (int)ceilf(x) exactly, without the library's rounding where the processor has no instruction
 * for it (x86 before SSE4.1). There the truncation (cvttss2si: 0x80000000 for NaN and out of range, as for the
 * library's result) is corrected by one where it went the wrong way - never below 0x80000000 - so every value,
 * out of range ones too, comes out as before (perf). Elsewhere the library's */
#if (defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)) && !defined(__SSE4_1__)
static inline int ifloor(float x)
{
    int i = (int)x;
    return (float)i > x && i != (-2147483647 - 1) ? i - 1 : i;
}
static inline int iceil(float x)
{
    if (!(x > -2147483648.0f && x < 2147483648.0f)) return (int)ceilf(x);
    int i = (int)x;
    return (float)i < x ? i + 1 : i;
}
#else
static inline int ifloor(float x) { return (int)floorf(x); }
static inline int iceil(float x) { return (int)ceilf(x); }
#endif

int swr_lum_row(float shade)
{
    return (iceil((1.0f - shade) * 7936.0f) >> 8) & 0xff;
}

/* perf: the pixels x0 .. x1 of the row through py that can pass tri_paint's inside test. Each of the three tests is
 * an edge function, linear in px, whose float value is within err of its real value (the rounding of the products,
 * of 1 / area and of w2 = 1 - w0 - w1: under 100 x 2^-24 x R^2 for corners within R of every pixel of the box, err is
 * 256 x 2^-24 x R^2). A pixel whose real edge value is beyond err on the outside fails the test, so only those are
 * left out (and one more pixel each side for good measure); the rest are tested exactly as before. Returns 0 when
 * no pixel of the row can pass */
typedef struct { double k[3], m[3], err, s; } tri_edges;
static int tri_edges_set(tri_edges *e, const sv *a, const sv *b, const sv *c, float area, int x0, int x1, int y0, int y1)
{
    const sv *v[3] = { a, b, c };
    double r = 0;
    for (int i = 0; i < 3; i++) {
        double dx0 = fabs((double)v[i]->x - ((double)x0 + 0.5)), dx1 = fabs((double)v[i]->x - ((double)x1 + 0.5));
        double dy0 = fabs((double)v[i]->y - ((double)y0 + 0.5)), dy1 = fabs((double)v[i]->y - ((double)y1 + 0.5));
        double d = fmax(fmax(dx0, dx1), fmax(dy0, dy1));
        if (!(d <= 1e7)) return -1;   /* far away or not finite: every pixel of the box is tested */
        if (d > r) r = d;
    }
    e->err = 256.0 * (1.0 / 16777216.0) * r * r + 1e-6;
    e->s = area > 0 ? 1.0 : -1.0;
    /* the edges (b, c), (c, a), (a, b): (P.x - px)(Q.y - py) - (P.y - py)(Q.x - px) = (P.y - Q.y) px + m(py) */
    for (int i = 0; i < 3; i++) {
        const sv *P = v[(i + 1) % 3], *Q = v[(i + 2) % 3];
        e->k[i] = (double)P->y - (double)Q->y;
        e->m[i] = (double)P->x * (double)Q->y - (double)P->y * (double)Q->x;   /* + py (Q.x - P.x), per row */
    }
    return 0;
}
static int tri_row_span(const tri_edges *e, const sv *a, const sv *b, const sv *c, float py, int *x0, int *x1)
{
    const sv *v[3] = { a, b, c };
    double lo = (double)*x0 + 0.5, hi = (double)*x1 + 0.5;
    for (int i = 0; i < 3; i++) {
        const sv *P = v[(i + 1) % 3], *Q = v[(i + 2) % 3];
        double sk = e->s * e->k[i], sm = e->s * (e->m[i] + (double)py * ((double)Q->x - (double)P->x));
        /* s (k px + m) >= -err */
        if (sk > 0) { double l = (-e->err - sm) / sk; if (l > lo) lo = l; }
        else if (sk < 0) { double h = (-e->err - sm) / sk; if (h < hi) hi = h; }
        else if (sm < -e->err) return 0;
        if (lo > hi) return 0;
    }
    /* px = x + 0.5 */
    double xl = ceil(lo - 0.5) - 1.0, xh = floor(hi - 0.5) + 1.0;
    if (xl > (double)*x0) *x0 = (int)xl;
    if (xh < (double)*x1) *x1 = (int)xh;
    return *x0 <= *x1;
}

/* perf: the rows a part of a batch draws (swr_batch_end): blocks of four rows dealt round the parts */
static int row_mine(int y, int part, int parts) { return parts <= 1 || (y >> 2) % parts == part; }
static int rows_mine(int y0, int y1, int part, int parts)
{
    if (parts <= 1 || (y1 >> 2) - (y0 >> 2) + 1 >= parts) return 1;
    for (int b = y0 >> 2; b <= y1 >> 2; b++)
        if (b % parts == part) return 1;
    return 0;
}

/* painter: swr_painter's setting; part / parts: only the rows of that part (row_mine) */
static void tri_paint(swr_target *t, const sv *a, const sv *b, const sv *c, float ia, float ib, float ic, const swr_paint *p,
                      int painter_on, int part, int parts)
{
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    if (fabsf(area) < 1e-6f) return;
    float minx = fminf(a->x, fminf(b->x, c->x)), maxx = fmaxf(a->x, fmaxf(b->x, c->x));
    float miny = fminf(a->y, fminf(b->y, c->y)), maxy = fmaxf(a->y, fmaxf(b->y, c->y));
    int x0 = ifloor(minx), x1 = iceil(maxx), y0 = ifloor(miny), y1 = iceil(maxy);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > t->w - 1) x1 = t->w - 1;
    if (y1 > t->h - 1) y1 = t->h - 1;
    if (x0 > x1 || y0 > y1 || !rows_mine(y0, y1, part, parts)) return;
    float inv = 1.0f / area;
    const tex_image *tex = p->tex;
    const uint8_t *row = p->lum ? p->lum + ((size_t)swr_lum_row(ia) << 8) : NULL;
    float su = tex ? (float)(p->edge ? tex->w - 1 : tex->w) : 0, sw = tex ? (float)(p->edge ? tex->h - 1 : tex->h) : 0;
    /* perf: the paint's fields in locals (the pixels written never alias them), a repeating texture of a power-of-two
     * size wrapped by a mask (the same as % and + w for any int), and each row only over the pixels that can be in */
    const int dark = p->dark != NULL, background = p->background, over = p->over, edge = p->edge;
    const int gouraud = p->gouraud, blend = p->blend, key = p->key, colour = p->colour, painter = painter_on;
    const int writes = !background && !blend && !over;
    const uint8_t layer_val = p->ground ? 1 : p->tag ? (uint8_t)p->tag : 2;
    const uint8_t *lum = p->lum, *tbl = p->tbl, *pal = p->pal, *darkt = p->dark;
    uint8_t *once = p->once;
    const int tw = tex ? tex->w : 0, th = tex ? tex->h : 0;
    const uint8_t *pix = tex ? tex->pix : NULL;
    const int pow2 = tex && tw > 0 && th > 0 && !(tw & (tw - 1)) && !(th & (th - 1));
    const int W = t->w;
    uint8_t *rgb = t->rgb, *index = t->index, *layer = t->layer;
    float *depth = t->depth;
    /* the corners in locals too: the pixel stores (bytes, which may alias anything) would otherwise make the compiler
     * load them again for every pixel - the same values, the same arithmetic */
    const sv A = *a, B = *b, C = *c;
    tri_edges ed;
    const int narrow = x1 - x0 >= 8 && !tri_edges_set(&ed, a, b, c, area, x0, x1, y0, y1);
    for (int y = y0; y <= y1; y++) {
        if (parts > 1 && !row_mine(y, part, parts)) continue;
        float py = (float)y + 0.5f;
        int xa = x0, xb = x1;
        if (narrow && !tri_row_span(&ed, a, b, c, py, &xa, &xb)) continue;
        for (int x = xa; x <= xb; x++) {
            float px = (float)x + 0.5f;
            float w0 = ((B.x - px) * (C.y - py) - (B.y - py) * (C.x - px)) * inv;
            float w1 = ((C.x - px) * (A.y - py) - (C.y - py) * (A.x - px)) * inv;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float iz = w0 * A.iz + w1 * B.iz + w2 * C.iz;
            size_t at = (size_t)y * (size_t)W + (size_t)x;
            if (dark) {   /* 0x442a70: 0x5c0350[the pixel], each pixel once a frame */
                if (once[at]) continue;
                once[at] = 1;
                int d = darkt[index[at]];
                memcpy(rgb + at * 3, pal + d * 3, 3);
                index[at] = (uint8_t)d;
                continue;
            }
            /* fidrender: with swr_painter on there is no depth test at all - the buckets (0x48d820) paint far to near
             * over whatever is there, as the original, which has no depth buffer */
            if (background ? depth[at] != 0 : !over && !painter && iz <= depth[at])
                continue;
            int idx = colour;
            if (tex) {
                float u = (w0 * A.uz + w1 * B.uz + w2 * C.uz) / iz, v = (w0 * A.vz + w1 * B.vz + w2 * C.vz) / iz;
                int tx, ty;
                if (edge) {
                    tx = ifloor(u * su);
                    ty = ifloor(v * sw);
                    tx = tx < 0 ? 0 : tx >= tw ? tw - 1 : tx;
                    ty = ty < 0 ? 0 : ty >= th ? th - 1 : ty;
                } else if (pow2) {
                    tx = ifloor(u * su) & (tw - 1);
                    ty = ifloor(v * sw) & (th - 1);
                } else {
                    tx = ifloor(u * su) % tw;
                    ty = ifloor(v * sw) % th;
                    if (tx < 0) tx += tw;
                    if (ty < 0) ty += th;
                }
                idx = pix[(size_t)ty * (size_t)tw + (size_t)tx];
                if (idx == key) continue;
            }
            if (lum) {
                if (gouraud) idx = lum[((size_t)swr_lum_row(w0 * ia + w1 * ib + w2 * ic) << 8) | (size_t)idx];
                else idx = row[idx];
            }
            if (blend) {
                int under = index[at];
                idx = blend == 1 ? tbl[(size_t)idx << 8 | (size_t)under] : tbl[(size_t)under << 8 | (size_t)idx];
                if (idx == under) continue;   /* the picture's index unchanged (texel 255, row 255): leave its colour */
            }
            memcpy(rgb + at * 3, pal + idx * 3, 3);
            index[at] = (uint8_t)idx;
            if (writes) {
                depth[at] = iz;
                if (painter) layer[at] = layer_val;
            }
        }
    }
}

/* ---- perf: the batch (swr_batch_begin / swr_batch_end) ---- */

enum { OP_POLY, OP_SPRITE, OP_SPRITE_TBL, OP_BAND, OP_LAYER, OP_PAINTER };
typedef struct {
    int kind, m, at;                /* OP_POLY: m projected corners from batch.sv / batch.si [at] */
    swr_paint p;                    /* OP_POLY */
    float f[7];                     /* the sprites' x0, y0, x1, y1 (iz); the band's ax, ay, a0, bottom, top, scale */
    int i;                          /* OP_SPRITE: base; OP_BAND: the colour; OP_PAINTER: on */
    const tex_image *tex;
    const uint8_t *pal, *lum, *tbl;
} batch_op;
static struct {
    swr_target *t;                  /* the target being batched, NULL: none */
    int painter;                    /* swr_painter's setting when the batch began */
    batch_op *op;
    int nop, capop;
    sv *sv;
    float *si;
    int nsv, capsv;
    swr_runner run;                 /* swr_set_runner's */
    void *ctx;
    int parts;
} batch;

static void batch_flush(void);

/* the polygon's projected corners and shades (the flat shade vertex 0's: after clipping the first vertex may be a new
 * one with an interpolated shade; the original passes the shade unchanged to every vertex of a flat polygon, so use
 * the caller's vertex 0) */
static int poly_project(swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p, sv *s, float *si)
{
    int m = project(t, c, v, n, s, si);
    if (m && !p->gouraud) for (int i = 0; i < m; i++) si[i] = v[0].i;
    return m;
}
static void poly_rows(swr_target *t, const sv *s, const float *si, int m, const swr_paint *p, int painter, int part, int parts)
{
    for (int i = 1; i + 1 < m; i++) tri_paint(t, &s[0], &s[i], &s[i + 1], si[0], si[i], si[i + 1], p, painter, part, parts);
}

/* room for one more op (and m more corners); 0 when there is none - the batch so far is then drawn (batch_flush) and
 * the caller draws at once, so the order holds */
static batch_op *batch_add(int kind, int m)
{
    if (batch.nop == batch.capop) {
        int cap = batch.capop ? batch.capop * 2 : 4096;
        batch_op *o = realloc(batch.op, (size_t)cap * sizeof *o);
        if (!o) { batch_flush(); return NULL; }
        batch.op = o;
        batch.capop = cap;
    }
    if (batch.nsv + m > batch.capsv) {
        int cap = batch.capsv ? batch.capsv * 2 : 16384;
        while (cap < batch.nsv + m) cap *= 2;
        sv *q = realloc(batch.sv, (size_t)cap * sizeof *q);
        if (q) batch.sv = q;
        float *r = q ? realloc(batch.si, (size_t)cap * sizeof *r) : NULL;
        if (r) batch.si = r;
        if (!q || !r) { batch_flush(); return NULL; }
        batch.capsv = cap;
    }
    batch_op *o = &batch.op[batch.nop++];
    memset(o, 0, sizeof *o);
    o->kind = kind;
    o->m = m;
    o->at = batch.nsv;
    batch.nsv += m;
    return o;
}

void swr_poly_paint(swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p)
{
    sv s[34];
    float si[34];
    int m = poly_project(t, c, v, n, p, s, si);
    if (m < 3) return;
    batch_op *o = t == batch.t ? batch_add(OP_POLY, m) : NULL;
    if (o) {
        memcpy(batch.sv + o->at, s, (size_t)m * sizeof *s);
        memcpy(batch.si + o->at, si, (size_t)m * sizeof *si);
        o->p = *p;
        return;
    }
    poly_rows(t, s, si, m, p, g_painter, 0, 1);
}

static void sprite_rows(swr_target *t, float x0, float y0, float x1, float y1, const tex_image *tex, const uint8_t *pal,
                        const uint8_t *lum, int base, int part, int parts)
{
    if (!tex || x1 <= x0 || y1 <= y0) return;
    int ix0 = (int)ceilf(x0 - 0.5f), ix1 = (int)floorf(x1 - 0.5f), iy0 = (int)ceilf(y0 - 0.5f), iy1 = (int)floorf(y1 - 0.5f);
    for (int y = iy0 < 0 ? 0 : iy0; y <= iy1 && y < t->h; y++) {
        if (parts > 1 && !row_mine(y, part, parts)) continue;
        for (int x = ix0 < 0 ? 0 : ix0; x <= ix1 && x < t->w; x++) {
            int tx = (int)(((float)x + 0.5f - x0) / (x1 - x0) * (float)tex->w), ty = (int)(((float)y + 0.5f - y0) / (y1 - y0) * (float)tex->h);
            tx = tx < 0 ? 0 : tx >= tex->w ? tex->w - 1 : tx;
            ty = ty < 0 ? 0 : ty >= tex->h ? tex->h - 1 : ty;
            int texel = tex->pix[(size_t)ty * (size_t)tex->w + (size_t)tx];
            if (texel == 255) continue;
            size_t at = (size_t)y * (size_t)t->w + (size_t)x;
            if (t->depth[at] != 0) continue;
            int idx = lum[(size_t)((base - t->index[at]) & 255) << 8 | (size_t)texel];
            memcpy(t->rgb + at * 3, pal + idx * 3, 3);
            t->index[at] = (uint8_t)idx;
        }
    }
}

void swr_sprite(swr_target *t, float x0, float y0, float x1, float y1, const tex_image *tex, const uint8_t *pal,
                const uint8_t *lum, int base)
{
    batch_op *o = t == batch.t ? batch_add(OP_SPRITE, 0) : NULL;
    if (o) {
        o->f[0] = x0; o->f[1] = y0; o->f[2] = x1; o->f[3] = y1;
        o->tex = tex; o->pal = pal; o->lum = lum; o->i = base;
        return;
    }
    sprite_rows(t, x0, y0, x1, y1, tex, pal, lum, base, 0, 1);
}

static void sprite_tbl_rows(swr_target *t, float x0, float y0, float x1, float y1, float iz, const tex_image *tex,
                            const uint8_t *pal, const uint8_t *tbl, int painter, int part, int parts)
{
    if (!tex || !tex->w || !tex->h || x1 <= x0 || y1 <= y0) return;
    int ix0 = (int)ceilf(x0 - 0.5f), ix1 = (int)floorf(x1 - 0.5f), iy0 = (int)ceilf(y0 - 0.5f), iy1 = (int)floorf(y1 - 0.5f);
    if (iy1 < iy0 || !rows_mine(iy0 < 0 ? 0 : iy0, iy1, part, parts)) return;
    /* perf: a column's texel column and a row's texel row are the same all down it / along it - each is worked out
     * once (by the same expression) instead of for every pixel */
    int xs = ix0 < 0 ? 0 : ix0, xe = ix1 < t->w - 1 ? ix1 : t->w - 1, col[1024];
    int cols = xe - xs + 1 <= 1024;
    for (int x = xs; cols && x <= xe; x++) {
        int tx = (int)(((float)x + 0.5f - x0) / (x1 - x0) * (float)tex->w);
        col[x - xs] = tx < 0 ? 0 : tx >= tex->w ? tex->w - 1 : tx;
    }
    for (int y = iy0 < 0 ? 0 : iy0; y <= iy1 && y < t->h; y++) {
        if (parts > 1 && !row_mine(y, part, parts)) continue;
        int ty = (int)((y1 - ((float)y + 0.5f)) / (y1 - y0) * (float)tex->h);
        ty = ty < 0 ? 0 : ty >= tex->h ? tex->h - 1 : ty;
        const uint8_t *trow = tex->pix + (size_t)ty * (size_t)tex->w;
        for (int x = xs; x <= ix1 && x < t->w; x++) {
            size_t at = (size_t)y * (size_t)t->w + (size_t)x;
            if (!painter && t->depth[at] > iz) continue;
            int tx;
            if (cols) tx = col[x - xs];
            else {
                tx = (int)(((float)x + 0.5f - x0) / (x1 - x0) * (float)tex->w);
                tx = tx < 0 ? 0 : tx >= tex->w ? tex->w - 1 : tx;
            }
            int idx = tbl[(size_t)trow[tx] << 8 | t->index[at]];
            memcpy(t->rgb + at * 3, pal + idx * 3, 3);
            t->index[at] = (uint8_t)idx;
        }
    }
}

void swr_sprite_tbl(swr_target *t, float x0, float y0, float x1, float y1, float iz, const tex_image *tex, const uint8_t *pal,
                    const uint8_t *tbl)
{
    batch_op *o = t == batch.t ? batch_add(OP_SPRITE_TBL, 0) : NULL;
    if (o) {
        o->f[0] = x0; o->f[1] = y0; o->f[2] = x1; o->f[3] = y1; o->f[4] = iz;
        o->tex = tex; o->pal = pal; o->tbl = tbl;
        return;
    }
    sprite_tbl_rows(t, x0, y0, x1, y1, iz, tex, pal, tbl, g_painter, 0, 1);
}

/* the band under the sky (scene.c's draw_band, 0x4080d0): v = ax (x + 0.5) + ay (y + 0.5) + a0 for each pixel; where
 * bottom < v < top and nothing with depth is drawn, colour through the LUM row of (v - top) / scale */
static void band_rows(swr_target *t, float ax, float ay, float a0, float bottom, float top, float scale, int colour,
                      const uint8_t *lum, const uint8_t *pal, int part, int parts)
{
    for (int y = 0; y < t->h; y++) {
        if (parts > 1 && !row_mine(y, part, parts)) continue;
        if (ax == 0) {
            /* perf: with no roll (the right axis level) every pixel of the row has the same v - ax x (x + 0.5) is
             * a zero, which leaves the sum as it is - so the row is tested and its colour worked out once */
            float v = ax * 0.5f + ay * ((float)y + 0.5f) + a0;
            if (!(v > bottom && v < top)) continue;
            float sh = (v - top) / scale;
            sh = sh > 1 ? 1 : sh < 0 ? 0 : sh;
            int idx = lum[(size_t)swr_lum_row(sh) << 8 | (size_t)colour];
            for (int x = 0; x < t->w; x++) {
                size_t at = (size_t)y * (size_t)t->w + (size_t)x;
                if (t->depth[at] != 0) continue;
                memcpy(t->rgb + at * 3, pal + idx * 3, 3);
                t->index[at] = (uint8_t)idx;
            }
            continue;
        }
        for (int x = 0; x < t->w; x++) {
            float v = ax * ((float)x + 0.5f) + ay * ((float)y + 0.5f) + a0;
            if (!(v > bottom && v < top)) continue;
            if (t->depth[(size_t)y * (size_t)t->w + (size_t)x] != 0) continue;
            float sh = (v - top) / scale;
            sh = sh > 1 ? 1 : sh < 0 ? 0 : sh;
            size_t at = (size_t)y * (size_t)t->w + (size_t)x;
            int idx = lum[(size_t)swr_lum_row(sh) << 8 | (size_t)colour];
            memcpy(t->rgb + at * 3, pal + idx * 3, 3);
            t->index[at] = (uint8_t)idx;
        }
    }
}

void swr_band(swr_target *t, float ax, float ay, float a0, float bottom, float top, float scale, int colour,
              const uint8_t *lum, const uint8_t *pal)
{
    batch_op *o = t == batch.t ? batch_add(OP_BAND, 0) : NULL;
    if (o) {
        o->f[0] = ax; o->f[1] = ay; o->f[2] = a0; o->f[3] = bottom; o->f[4] = top; o->f[5] = scale;
        o->i = colour; o->lum = lum; o->pal = pal;
        return;
    }
    band_rows(t, ax, ay, a0, bottom, top, scale, colour, lum, pal, 0, 1);
}

static void layer_rows(swr_target *t, int part, int parts)
{
    for (int y = 0; y < t->h; y++)
        if (parts <= 1 || row_mine(y, part, parts)) memset(t->layer + (size_t)y * (size_t)t->w, 0, (size_t)t->w);
}

void swr_clear_layer(swr_target *t)
{
    if (t == batch.t && batch_add(OP_LAYER, 0)) return;
    layer_rows(t, 0, 1);
}

void swr_painter(int on)
{
    g_painter = on;
    batch_op *o = batch.t ? batch_add(OP_PAINTER, 0) : NULL;
    if (o) o->i = on;
}

/* one part of the batch: every op in order, on that part's rows */
static void batch_job(void *arg, int part, int parts)
{
    (void)arg;
    swr_target *t = batch.t;
    int painter = batch.painter;
    for (int k = 0; k < batch.nop; k++) {
        const batch_op *o = &batch.op[k];
        switch (o->kind) {
        case OP_POLY: poly_rows(t, batch.sv + o->at, batch.si + o->at, o->m, &o->p, painter, part, parts); break;
        case OP_SPRITE: sprite_rows(t, o->f[0], o->f[1], o->f[2], o->f[3], o->tex, o->pal, o->lum, o->i, part, parts); break;
        case OP_SPRITE_TBL:
            sprite_tbl_rows(t, o->f[0], o->f[1], o->f[2], o->f[3], o->f[4], o->tex, o->pal, o->tbl, painter, part, parts);
            break;
        case OP_BAND: band_rows(t, o->f[0], o->f[1], o->f[2], o->f[3], o->f[4], o->f[5], o->i, o->lum, o->pal, part, parts); break;
        case OP_LAYER: layer_rows(t, part, parts); break;
        case OP_PAINTER: painter = o->i; break;
        }
    }
}

/* the ops so far drawn (in parts through the runner) and dropped; the batch stays open */
static void batch_flush(void)
{
    if (!batch.t) return;
    if (batch.nop) {
        if (batch.run && batch.parts > 1) batch.run(batch.ctx, batch_job, NULL, batch.parts);
        else batch_job(NULL, 0, 1);
    }
    batch.nop = batch.nsv = 0;
    batch.painter = g_painter;
}

static void batch_flush_if(const swr_target *t)
{
    if (t && t == batch.t) batch_flush();
}

void swr_set_runner(swr_runner run, void *ctx, int parts)
{
    batch.run = run;
    batch.ctx = ctx;
    batch.parts = parts < 1 ? 1 : parts;
}

void swr_batch_begin(swr_target *t)
{
    if (batch.t) swr_batch_end();
    batch.t = t;
    batch.nop = batch.nsv = 0;
    batch.painter = g_painter;
}

void swr_batch_end(void)
{
    batch_flush();
    batch.t = NULL;
}

/* PNG with stored (uncompressed) deflate blocks: no zlib dependency */
static uint32_t crc_table[256];
static uint32_t crc32_update(uint32_t c, const uint8_t *p, size_t n)
{
    if (!crc_table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t k = i;
            for (int j = 0; j < 8; j++) k = k & 1 ? 0xedb88320u ^ (k >> 1) : k >> 1;
            crc_table[i] = k;
        }
    for (size_t i = 0; i < n; i++) c = crc_table[(c ^ p[i]) & 0xff] ^ (c >> 8);
    return c;
}
static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static int chunk(FILE *f, const char *tag, const uint8_t *d, size_t n)
{
    uint8_t h[8], c[4];
    be32(h, (uint32_t)n);
    memcpy(h + 4, tag, 4);
    uint32_t crc = crc32_update(0xffffffffu, h + 4, 4);
    crc = crc32_update(crc, d, n) ^ 0xffffffffu;
    be32(c, crc);
    return fwrite(h, 1, 8, f) == 8 && fwrite(d, 1, n, f) == n && fwrite(c, 1, 4, f) == 4 ? 0 : -1;
}

int swr_write_png(const swr_target *t, const char *path)
{
    batch_flush_if(t);
    size_t row = (size_t)t->w * 3 + 1, raw = row * (size_t)t->h;
    size_t blocks = (raw + 65534) / 65535, zn = 2 + raw + blocks * 5 + 4;
    uint8_t *z = malloc(zn), *line = malloc(raw);
    FILE *f = fopen(path, "wb");
    int rc = -1;
    if (z && line && f) {
        for (int y = 0; y < t->h; y++) {
            line[(size_t)y * row] = 0;
            memcpy(line + (size_t)y * row + 1, t->rgb + (size_t)y * (size_t)t->w * 3, row - 1);
        }
        size_t o = 0;
        z[o++] = 0x78;
        z[o++] = 0x01;
        uint32_t a = 1, b = 0;
        for (size_t i = 0; i < raw; i++) {
            a = (a + line[i]) % 65521;
            b = (b + a) % 65521;
        }
        for (size_t i = 0; i < raw; i += 65535) {
            size_t n = raw - i < 65535 ? raw - i : 65535;
            z[o++] = i + n == raw;
            z[o++] = (uint8_t)n;
            z[o++] = (uint8_t)(n >> 8);
            z[o++] = (uint8_t)~n;
            z[o++] = (uint8_t)(~n >> 8);
            memcpy(z + o, line + i, n);
            o += n;
        }
        be32(z + o, b << 16 | a);
        o += 4;
        uint8_t ihdr[13] = { 0 };
        be32(ihdr, (uint32_t)t->w);
        be32(ihdr + 4, (uint32_t)t->h);
        ihdr[8] = 8;
        ihdr[9] = 2;
        static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
        if (fwrite(sig, 1, 8, f) == 8 && !chunk(f, "IHDR", ihdr, 13) && !chunk(f, "IDAT", z, o) && !chunk(f, "IEND", sig, 0)) rc = 0;
    }
    if (f && fclose(f)) rc = -1;
    free(z);
    free(line);
    return rc;
}
