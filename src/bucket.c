/*
 * bucket.c - I76.EXE's depth buckets (0x48db50, 0x48d0c0, 0x48d2a0, 0x48d670, 0x48d820); see bucket.h.
 */
#include "bucket.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define NBUCKET 4097   /* 0x48db50 takes an index up to 0x1000; 0x48d820 clears 0x3000 dwords = 4096 buckets of 12 bytes */

typedef struct { int head, tail, count; } bucket;                   /* 0x5f31a8 / 0x5f3180: 12 bytes each */
typedef struct { float xmin, xmax; int home, next; } range_ent;   /* 0x5f31b0: 16 bytes - +0, +4, +8 home bucket, +0xc */
typedef struct { int type, n, next; float key; int user; } rec;     /* the record's +0xc, +0, +0x14, +0x10 */

struct bucket_list {
    bucket bk[NBUCKET], rg[NBUCKET];
    rec *r;
    int nr, capr;
    range_ent *e;
    int ne, cape;
    float base, last;
};

static void clear(bucket_list *b)
{
    for (int i = 0; i < NBUCKET; i++) {
        b->bk[i].head = b->bk[i].tail = -1;
        b->bk[i].count = 0;
        b->rg[i] = b->bk[i];
    }
    b->nr = b->ne = 0;
    /* 0x48d820's end: 0x5f31a4 = 1e6, 0x5f319c = -1e6 until the next frame sets them */
    b->base = 1e6f;
    b->last = -1e6f;
}

bucket_list *bucket_new(void)
{
    bucket_list *b = calloc(1, sizeof *b);
    if (b) clear(b);
    return b;
}

void bucket_free(bucket_list *b)
{
    if (!b) return;
    free(b->r);
    free(b->e);
    free(b);
}

void bucket_range(bucket_list *b, float base, float last)
{
    b->base = base;
    b->last = last;
}

/* the FPU's round to nearest (the 0x4db2d8 add: 1.5 x 2^52) */
static long rnd(double v) { return lrint(v); }

/* 0x48d0c0 / 0x48d2a0: from the record's bucket to its far depth, each bucket gets an entry { x range, home bucket } */
static void add_ranges(bucket_list *b, long home, float key, float xmin, float xmax, float far)
{
    float k = key - b->base, f = far - b->base;
    if (!(k <= f)) return;
    long count = rnd((double)f - (double)k), at = rnd((double)k);
    for (; count > 0; count--, at++) {
        if (at < 0 || at >= NBUCKET) break;
        if (b->ne == b->cape) {
            int cap = b->cape ? b->cape * 2 : 1024;
            range_ent *p = realloc(b->e, (size_t)cap * sizeof *p);
            if (!p) return;
            b->e = p;
            b->cape = cap;
        }
        int i = b->ne++;
        b->e[i] = (range_ent){ xmin, xmax, (int)home, -1 };
        bucket *g = &b->rg[at];
        if (g->head < 0) g->head = i;
        else b->e[g->tail].next = i;
        g->tail = i;
        g->count++;
    }
}

/* 0x48d670: the least home bucket of the ranges in bucket idx whose x range holds the record's least or greatest x;
 * -1 when the bucket has none, 0x80000000 (negative) when none overlaps */
static long range_home(const bucket_list *b, long idx, float xmin, float xmax)
{
    const bucket *g = &b->rg[idx];
    if (g->head < 0) return -1;
    uint32_t best = 0x80000000u;
    for (int i = g->head; i >= 0; i = b->e[i].next) {
        const range_ent *e = &b->e[i];
        int hit = (e->xmax > xmin && e->xmin <= xmin) || (xmax < e->xmax && xmax >= e->xmin);
        if (hit && best > (uint32_t)e->home) best = (uint32_t)e->home;
    }
    return (long)(int32_t)best;
}

static int insert(bucket_list *b, int type, float key, int n, int user, float xmin, float xmax, float far)
{
    /* 0x48db50 */
    if (b->base > key) return -1;
    long idx = rnd((double)key - (double)b->base), moved = 0;
    if (idx > 0x1000 || n > 16 || type == 12) return -1;
    if (type == BUCKET_ROAD || type == BUCKET_SHADOW) add_ranges(b, idx, key, xmin, xmax, far);   /* 0x48d0c0 / 0x48d2a0 */
    else if (type > 1) moved = range_home(b, idx, xmin, xmax);
    if (moved > 0) idx = moved;
    /* types 5 and 6 would look their entity up in 0x48d400's table first (links made by 0x48d530 for objects that
     * touch and 0x48d450 for effects on a holder); the port makes none (ASSUMPTIONS.md) */
    if (b->nr == b->capr) {
        int cap = b->capr ? b->capr * 2 : 4096;
        rec *p = realloc(b->r, (size_t)cap * sizeof *p);
        if (!p) return -1;
        b->r = p;
        b->capr = cap;
    }
    int r = b->nr++;
    b->r[r] = (rec){ type, n, -1, key, user };
    bucket *g = &b->bk[idx];
    g->count++;
    if (g->head < 0) {
        g->head = g->tail = r;
        return 0;
    }
    if (type == BUCKET_MASK) {
        /* before the first record after the head whose type is over 3 */
        for (int prev = g->head, p = b->r[prev].next; p >= 0; prev = p, p = b->r[p].next)
            if (b->r[p].type > 3) {
                b->r[prev].next = r;
                b->r[r].next = p;
                return 0;
            }
    } else {
        /* before the first record of type 4 .. 9 with a smaller key, the head included */
        int p = g->head;
        const rec *h = &b->r[p];
        if (h->key < key && h->type > 3 && h->type < 10) {
            b->r[r].next = p;
            g->head = r;
            return 0;
        }
        for (int prev = p; (p = b->r[prev].next) >= 0; prev = p)
            if (b->r[p].key < key && b->r[p].type > 3 && b->r[p].type < 10) {
                b->r[prev].next = r;
                b->r[r].next = p;
                return 0;
            }
    }
    b->r[g->tail].next = r;
    g->tail = r;
    return 0;
}

int bucket_add_poly(bucket_list *b, int type, float key, const float *x, const float *z, int n, int user)
{
    float xmin = n > 0 ? x[0] : 0, xmax = xmin, far = n > 0 ? z[0] : 0;
    for (int i = 1; i < n; i++) {
        if (x[i] - xmax > 0) xmax = x[i];
        if (x[i] - xmin < 0) xmin = x[i];
        if (z[i] - far > 0) far = z[i];
    }
    return insert(b, type, key, n, user, xmin, xmax, far);
}

int bucket_add_sphere(bucket_list *b, int type, float key, float x, float z, float r, int user)
{
    return insert(b, type, key, 0, user, x - r, x + r, z + r);
}

void bucket_paint(bucket_list *b, void (*fn)(void *ctx, int user, int type), void *ctx)
{
    /* 0x48d820: from bucket 0x5f319c (at most 4096) down to bucket 0, each bucket's records from its head; a record of
     * type 12 or more, or of 16 corners or more, ends its bucket */
    float last = b->last > 4096.0f ? 4096.0f : b->last;
    long start = rnd((double)last);
    for (long i = start < NBUCKET - 1 ? start : NBUCKET - 1; i >= 0; i--)
        for (int p = b->bk[i].head; p >= 0; p = b->r[p].next) {
            if (b->r[p].type >= 12 || b->r[p].n >= 16) break;
            fn(ctx, b->r[p].user, b->r[p].type);
        }
    clear(b);
}
