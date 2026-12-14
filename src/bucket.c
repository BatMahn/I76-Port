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
typedef struct { int type, n, next; float key; int user, ent, group; float xmin, xmax, far; } rec;   /* the record's +0xc, +0, +0x14, +0x10;
                                                                              * ent: the sphere's entity (+0x1c), group:
                                                                              * its +0x3c (0x48d820), -1 none */

/* fidrender: the links (0x48d530, 0x48d400, 0x48d450; 0x48d710 makes the pools). A group (0x90 bytes from 0x5f31ac,
 * 0xb40 bytes: 20 of them) is { +0 the fixed entity, +4 its collision record, +8 a bucket, +0xc the count, +0x10 up to
 * 8 members of 16 bytes: +0 the entity, +8 the record, +0xc its bucket }; the table 0x582124 (count 0x5821c0, at most
 * 20) is { group, member } per linked mover */
#define LINK_GROUPS 20
#define LINK_MEMBERS 8
#define LINK_TABLE 20
typedef struct { int ent, bucket; } link_member;
typedef struct { int owner, bucket, count; link_member m[LINK_MEMBERS]; } link_group;

struct bucket_list {
    bucket bk[NBUCKET], rg[NBUCKET];
    rec *r;
    int nr, capr;
    range_ent *e;
    int ne, cape;
    float base, last;
    link_group grp[LINK_GROUPS];
    int ngrp;
    struct { int g, m; } tab[LINK_TABLE];
    int ntab;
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

/* 0x48d400(entity, bucket): the table's entry for a linked mover - its member gets the bucket. Returns the entry's index,
 * -1 when the entity is not in the table */
static int link_find(bucket_list *b, int ent, long bucket_idx)
{
    for (int i = 0; i < b->ntab; i++) {
        link_member *m = &b->grp[b->tab[i].g].m[b->tab[i].m];
        if (m->ent == ent) {
            m->bucket = (int)bucket_idx;
            return i;
        }
    }
    return -1;
}

/* the record r into its bucket (0x48db50's second half; also 0x48d820's re-filing). Returns 0 filed, -1 dropped, 1
 * not filed because its entity is a member of a live group (0x48d400) */
static int file_rec(bucket_list *b, int r, float key, float xmin, float xmax, float far)
{
    int type = b->r[r].type, n = b->r[r].n;
    if (b->base > key) return -1;
    long idx = rnd((double)key - (double)b->base), moved = 0;
    if (idx > 0x1000 || n > 16 || type == 12) return -1;
    if (type == BUCKET_ROAD || type == BUCKET_SHADOW) add_ranges(b, idx, key, xmin, xmax, far);   /* 0x48d0c0 / 0x48d2a0 */
    else if (type > 1) moved = range_home(b, idx, xmin, xmax);
    if (moved > 0) idx = moved;
    /* fidrender: types 5 and 6 look their entity up in 0x48d400's table (links made by 0x48d530 for movers whose reach
     * overlaps a fixed object's); a member of a group whose fixed entity is still there (0x424b90 clears it when it is
     * out of view) is not filed - its bucket goes to the member, and the group's record paints it in its own tree */
    if ((type == 5 || type == 6) && b->r[r].ent >= 0) {
        int e = link_find(b, b->r[r].ent, idx);
        if (e >= 0 && b->grp[b->tab[e].g].owner >= 0) return 1;
    }
    b->r[r].key = key;
    b->r[r].next = -1;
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

static int insert(bucket_list *b, int type, float key, int n, int user, int ent, float xmin, float xmax, float far)
{
    /* 0x48db50 */
    if (b->base > key) return -1;
    long idx = rnd((double)key - (double)b->base);
    if (idx > 0x1000 || n > 16 || type == 12) return -1;
    if (b->nr == b->capr) {
        int cap = b->capr ? b->capr * 2 : 4096;
        rec *p = realloc(b->r, (size_t)cap * sizeof *p);
        if (!p) return -1;
        b->r = p;
        b->capr = cap;
    }
    int r = b->nr++;
    b->r[r] = (rec){ type, n, -1, key, user, ent, -1, xmin, xmax, far };
    int got = file_rec(b, r, key, xmin, xmax, far);
    if (got) b->nr--;   /* not kept: the record was the last one made */
    return got;
}

int bucket_add_poly(bucket_list *b, int type, float key, const float *x, const float *z, int n, int user)
{
    float xmin = n > 0 ? x[0] : 0, xmax = xmin, far = n > 0 ? z[0] : 0;
    for (int i = 1; i < n; i++) {
        if (x[i] - xmax > 0) xmax = x[i];
        if (x[i] - xmin < 0) xmin = x[i];
        if (z[i] - far > 0) far = z[i];
    }
    return insert(b, type, key, n, user, -1, xmin, xmax, far);
}

int bucket_add_sphere(bucket_list *b, int type, float key, float x, float z, float r, int user)
{
    return insert(b, type, key, 0, user, -1, x - r, x + r, z + r);
}

int bucket_add_object(bucket_list *b, int type, float key, float x, float z, float r, int user, int ent)
{
    return insert(b, type, key, 0, user, ent, x - r, x + r, z + r);
}

/* 0x48d530(fixed, mover) from 0x469db0 (the caller leaves out the cockpit's own car in a cockpit view) */
void bucket_link(bucket_list *b, int fixed, int mover)
{
    if (link_find(b, mover, 0) >= 0) return;          /* linked already: 0x48d400(mover, 0) */
    if (b->ngrp >= LINK_GROUPS) return;               /* the pool 0x5f31ac .. 0x5f3184 is full */
    int g = -1;
    for (int i = 0; i < b->ngrp; i++)
        if (b->grp[i].owner == fixed) { g = i; break; }
    if (g >= 0) {
        if (b->grp[g].count == LINK_MEMBERS) return;
    } else {
        g = b->ngrp++;
        memset(&b->grp[g], 0, sizeof b->grp[g]);
        b->grp[g].owner = fixed;
        b->grp[g].bucket = 1000000;                   /* +8 = 0xf4240 */
    }
    link_group *G = &b->grp[g];
    G->m[G->count].ent = mover;
    G->m[G->count].bucket = 0;                        /* +0xc: the pool's zero until 0x48d400 writes it */
    G->count++;
    if (b->ntab < LINK_TABLE) {
        b->tab[b->ntab].g = g;
        b->tab[b->ntab].m = G->count - 1;
        b->ntab++;
    }
}

void bucket_links_clear(bucket_list *b)
{
    /* 0x48d820 with its clear flag: the table emptied and the pool zeroed (0x2d0 dwords) */
    memset(b->grp, 0, sizeof b->grp);
    b->ngrp = 0;
    b->ntab = 0;
}

void bucket_link_off(bucket_list *b, int fixed)
{
    /* 0x424fd7: a world-list entry 0x43d180 does not see - its group (if it has one) loses its entity and bucket */
    for (int i = 0; i < b->ngrp; i++)
        if (b->grp[i].owner == fixed) {
            b->grp[i].owner = -1;
            b->grp[i].bucket = 0;
            return;
        }
}

int bucket_link_members(const bucket_list *b, int fixed, int *out, int most)
{
    for (int i = 0; i < b->ngrp; i++)
        if (b->grp[i].owner == fixed) {
            int n = 0;
            for (int k = 0; k < b->grp[i].count && n < most; k++) out[n++] = b->grp[i].m[k].ent;
            return n;
        }
    return 0;
}

void bucket_paint(bucket_list *b, void (*fn)(void *ctx, int user, int type), void *ctx)
{
    /* 0x48d820: from bucket 0x5f319c (at most 4096) down to bucket 0, each bucket's records from its head; a record of
     * type 12 or more, or of 16 corners or more, ends its bucket */
    float last = b->last > 4096.0f ? 4096.0f : b->last;
    long start = rnd((double)last), base = rnd((double)b->base);
    for (long i = start < NBUCKET - 1 ? start : NBUCKET - 1; i >= 0; i--)
        for (int p = b->bk[i].head, next; p >= 0; p = next) {
            rec *q = &b->r[p];
            next = q->next;
            if (q->type >= 12 || q->n >= 16) break;
            if (q->type == 6 && q->n == 0 && q->group < 0 && q->ent >= 0) {
                /* fidrender, 0x48d8f6 .. 0x48d9f1: a type 6 whose entity owns a group takes this bucket as the group's
                 * (+8) and is painted in the nearest of it and its members' buckets (+0xc): when one is nearer the
                 * record is filed again there - the bucket plus the rounded base (a key), no further than the bucket
                 * before this one (the original compares that key with this bucket's index), not under the base -
                 * and the group keeps that key as its bucket */
                for (int g = 0; g < b->ngrp; g++)
                    if (b->grp[g].owner == q->ent) {
                        link_group *G = &b->grp[g];
                        G->bucket = (int)i;
                        q->group = g;
                        long least = G->bucket;
                        for (int k = 0; k < G->count; k++)
                            if (least > G->m[k].bucket) least = G->m[k].bucket;
                        if (least != G->bucket) {
                            least += base;
                            if (least > i) least = i - 1;
                            float key = (float)least;
                            if (key < b->base) key = b->base;
                            b->r[p].group = g;
                            file_rec(b, p, key, q->xmin, q->xmax, q->far);
                            G->bucket = (int)least;
                            q = NULL;
                        }
                        break;
                    }
                if (!q) continue;
            }
            fn(ctx, b->r[p].user, b->r[p].type);
        }
    clear(b);
}
