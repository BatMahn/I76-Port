/* route.c - roads and links for the drivers' route search (see route.h). Addresses are I76.EXE's. */
#include "route.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "defs.h"
#include "game.h"

#define LINKS 500                     /* 0x505570 .. 0x50a3ac: 500 records of 40 bytes (4109b0 clears them) */

typedef struct {
    int   road;                       /* +0: the RSEG's number */
    int   first, count;               /* where its cross-sections start in the RSEG, +0x14 how many */
    int   last;                       /* +0xc */
    float cx, cz;                     /* +0x18, +0x20 */
} piece;

typedef struct {
    double key;                       /* +0: x * 100000 + z of the grid point */
    int    x, z, x2, z2;              /* +8, +0xc the point, +0x10, +0x14 the other end */
    int    ent, deck;                 /* +0x18 the object (the port: entity index, and its deck in dk) */
} link;

typedef struct { int ent; float pos[3], r[3], u[3], f[3], lo[3], hi[3]; } deck;

struct route_net {
    int    npiece;
    piece *pc;
    int    ndeck;
    deck  *dk;                        /* the port's: each link's deck, kept for 0x411a20 */
    int    nlink;
    link   lk[LINKS];
};

static const struct route_net *net_of(const game *g) { return g->ai.net; }

/* a cross-section's right-hand (+3) or left-hand (+0) edge point */
static const float *xs(const game *g, const piece *p, int idx)
{
    return g->msn->road[p->road].pts + (size_t)(p->first + idx) * 6;
}

/* ---- the pieces (0x492d20, 0x4909e0) ---- */

static int add_piece(struct route_net *n, int *cap, int road, int first, int count)
{
    if (n->npiece == *cap) {
        int c = *cap ? *cap * 2 : 64;
        piece *p = realloc(n->pc, (size_t)c * sizeof *p);
        if (!p) return -1;
        n->pc = p;
        *cap = c;
    }
    piece *p = &n->pc[n->npiece++];
    memset(p, 0, sizeof *p);
    p->road = road;
    p->first = first;
    p->count = count;
    return 0;
}

static int cut_roads(struct route_net *n, const msn_mission *m)
{
    int cap = 0;
    for (int r = 0; r < m->nroad; r++) {
        /* 0x492d20: steps halved (rounded up) until at most 24; pieces of that many while more than 4 steps are
         * left after the next; the rest in one piece unless it is a single step */
        int steps = m->road[r].npoints - 1, s = steps, off = 0, made = -1;
        while (s > 24) s = (s >> 1) + (s & 1);
        while (steps - s - off > 4) {
            if (add_piece(n, &cap, r, off, s + 1)) return -1;
            made = n->npiece - 1;
            off += s;
        }
        if (steps - off > 1) {
            if (add_piece(n, &cap, r, off, steps - off + 1)) return -1;
            made = n->npiece - 1;
        }
        if (made >= 0) n->pc[made].last = 1;
    }
    for (int i = 0; i < n->npiece; i++) {
        /* 0x4909e0: the middle of the box round both edges' points, in x and z */
        piece *p = &n->pc[i];
        const float *q = m->road[p->road].pts + (size_t)p->first * 6;
        double lo_x = 1e10, hi_x = -1e10, lo_z = 1e10, hi_z = -1e10;
        for (int k = 0; k < p->count; k++, q += 6)
            for (int e = 0; e < 6; e += 3) {
                if (q[e] < lo_x) lo_x = q[e];
                if (q[e] > hi_x) hi_x = q[e];
                if (q[e + 2] < lo_z) lo_z = q[e + 2];
                if (q[e + 2] > hi_z) hi_z = q[e + 2];
            }
        p->cx = (float)((lo_x + hi_x) * 0.5);
        p->cz = (float)((lo_z + hi_z) * 0.5);
    }
    return 0;
}

int route_nearest(const game *g, float x, float z, int *idx)
{
    /* 0x490f80 */
    const struct route_net *n = net_of(g);
    struct { double d; int p; } list[8];
    int count = 0, best_p = -1;
    double thr = 1e30;
    if (!n || n->npiece < 1) return -1;
    for (int i = 0; i < n->npiece; i++) {
        double dx = (double)x - n->pc[i].cx, dz = (double)z - n->pc[i].cz, d = dx * dx + dz * dz;
        if (d > thr) continue;
        int at = count < 8 ? count++ : 0;            /* full: the first (the farthest) is replaced */
        list[at].d = d;
        list[at].p = i;
        for (int swapped = 1; swapped && count > 1;) {   /* farthest first */
            swapped = 0;
            for (int k = 0; k + 1 < count; k++)
                if (list[k].d < list[k + 1].d) {
                    double td = list[k].d;
                    int tp = list[k].p;
                    list[k] = list[k + 1];
                    list[k + 1].d = td;
                    list[k + 1].p = tp;
                    swapped = 1;
                }
        }
        thr = list[0].d;
    }
    thr = 1e30;
    for (int c = 0; c < count; c++) {
        const piece *p = &n->pc[list[c].p];
        for (int k = 0; k < p->count; k++) {
            const float *q = xs(g, p, k);
            double dx = (double)q[3] - x, dz = (double)q[5] - z, d = dx * dx + dz * dz;
            if (d <= thr) { thr = d; best_p = list[c].p; *idx = k; }
        }
    }
    return best_p;
}

int route_piece_road(const game *g, int p)
{
    const struct route_net *n = net_of(g);
    return n && p >= 0 && p < n->npiece ? n->pc[p].road : -1;
}

/* 0x412a00's test of one end: within sqrt(111) of the nearest cross-section's right or left edge point */
static int near_road(const game *g, float x, float z, int *road)
{
    int idx = 0, p = route_nearest(g, x, z, &idx);
    if (p < 0) return 0;
    const float *q = xs(g, &net_of(g)->pc[p], idx);
    float rx = x - q[3], rz = z - q[5], lx = x - q[0], lz = z - q[2];
    *road = net_of(g)->pc[p].road;
    return rx * rx + rz * rz <= 111.0f || lx * lx + lz * lz <= 111.0f;
}

int route_shortcut(const game *g, float x, float z, float gx, float gz)
{
    int a, b;
    return near_road(g, x, z, &a) && near_road(g, gx, gz, &b) && a == b;
}

/* ---- one road's lane points (0x411310 and what it calls) ---- */

/* 0x410b20: 2.45 in from the right-hand edge going up the piece's cross-sections, from the left-hand edge going
 * down; the direction is the piece's own (at its ends, from the point before) */
static void lane(const game *g, const piece *pc, int i, int up, float *x, float *z)
{
    const float *p = xs(g, pc, i) + (up ? 3 : 0);
    float dx, dz, a, b;
    int flip;
    if (up) { flip = !(i < pc->count - 1); dx = p[flip ? -6 : 6] - p[0]; dz = p[flip ? -4 : 8] - p[2]; }
    else { flip = !(i > 0); dx = p[flip ? 6 : -6] - p[0]; dz = p[flip ? 8 : -4] - p[2]; }
    float l2 = dx * dx + dz * dz;
    if (l2 > -0.0001f && l2 < 0.0001f) {
        a = 1.0f; b = 0;
    } else {
        float inv = 1.0f / sqrtf(l2);
        a = flip ? -(dx * inv) : dx * inv;
        b = flip ? inv * dz : -(inv * dz);
    }
    *x = b * 2.45f + p[0];
    *z = a * 2.45f + p[2];
}

static float dist2_3(const float *a, const float *b)
{
    float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
    return dx * dx + dy * dy + dz * dz;
}

/* 0x41ada0: the same cross-section, or one at the same place on the same RSEG */
static int same(const game *g, int pa, int ia, int pb, int ib)
{
    const piece *a = &net_of(g)->pc[pa], *b = &net_of(g)->pc[pb];
    if (pa == pb && ia == ib) return 1;
    if (a->road != b->road) return 0;
    return dist2_3(xs(g, b, ib) + 3, xs(g, a, ia) + 3) < 0.001;
}

/* 0x41ac40: one cross-section on (dir 1 up, -1 down), across pieces, over cross-sections at the same place (the
 * one pieces share); 0 at the RSEG's end */
static int step(const game *g, int *pp, int dir, int *idx)
{
    const struct route_net *n = net_of(g);
    const float *start = xs(g, &n->pc[*pp], *idx) + 3;
    for (int tries = 0;; tries++) {
        const piece *p = &n->pc[*pp];
        if (dir == -1) {
            if (*idx == 0) {
                if (*pp == 0 || n->pc[*pp - 1].last) return 0;
                (*pp)--;
                *idx = n->pc[*pp].count - 1;
            } else {
                (*idx)--;
            }
        } else {
            if (p->count - *idx == 1) {
                if (p->last) return 0;
                (*pp)++;
                *idx = 0;
            } else {
                (*idx)++;
            }
        }
        if (dist2_3(xs(g, &n->pc[*pp], *idx) + 3, start) > 0.001) return 1;
        if (tries > 10) { /* 0x41ad56 reports the error (0x407470) and goes on */ }
    }
}

/* 0x41ba40: which way from a to b - up when b's piece is a or comes after it on the RSEG */
static int way(const game *g, int pa, int ia, int pb, int ib)
{
    const struct route_net *n = net_of(g);
    if (pa == pb) return ib > ia ? 1 : -1;
    int p = pa;
    while (!n->pc[p].last) {
        if (p == pb) return 1;
        p++;
    }
    return p == pb ? 1 : -1;
}

/* 0x4111a0: how many cross-sections from a to b that way (each piece counted whole, the shared ones twice) */
static int span(const game *g, int dir, int pa, int ia, int pb, int ib)
{
    const struct route_net *n = net_of(g);
    int d;
    if (dir == 1) {
        if (pb == pa) return ib - ia;
        d = n->pc[pa].count - ia;
        for (int p = pa + 1; p != pb && p < n->npiece; p++) d += n->pc[p].count;
        return d + ib;
    }
    if (pb == pa) return ia - ib;
    if (pa == 0) return ia;
    d = ia;
    int p = pa - 1;
    for (; p != pb && p > 0; p--) d += n->pc[p].count;
    return d - ib + n->pc[p].count;
}

/* 0x4110f0: the RSEG's first and last pieces; 1 when its first and last right-edge points are within 9 units */
static int closed(const game *g, int pa, int *first, int *last)
{
    const struct route_net *n = net_of(g);
    *first = pa;
    while (*first > 0 && !n->pc[*first - 1].last) (*first)--;
    *last = pa;
    while (!n->pc[*last].last && *last + 1 < n->npiece) (*last)++;   /* (0x411137 reports a missing next piece) */
    const float *a = xs(g, &n->pc[*first], 0) + 3, *b = xs(g, &n->pc[*last], n->pc[*last].count - 1) + 3;
    float dx = a[0] - b[0], dz = a[2] - b[2];
    return dx * dx + dz * dz < 81.0f;
}

/* 0x411220: is the way round through the seam (dir) shorter than dist */
static int round_shorter(const game *g, int dir, int dist, int pa, int ia, int last, int first, int pb, int ib)
{
    const struct route_net *n = net_of(g);
    int d, p;
    if (pb == pa) return 0;
    if (dir == 1) {
        d = n->pc[pa].count - ia;
        for (p = pa; !n->pc[p].last; ) {
            p++;
            d += n->pc[p].count;
            if (dist < d) return 0;
        }
        for (p = first; p != pb; p++) {
            d += n->pc[p].count;
            if (dist < d) return 0;
            if (p + 1 >= n->npiece) return 0;
        }
        return dist > d + ib;
    }
    d = ia;
    for (p = pa - 1; p >= 0 && !n->pc[p].last; p--) {
        d += n->pc[p].count;
        if (dist < d) return 0;
    }
    for (p = last; p != pb; p--) {
        d += n->pc[p].count;
        if (dist < d) return 0;
        if (p == 0) return 0;
    }
    return dist > n->pc[p].count - ib + d;
}

static int emit(const game *g, int p, int i, int up, route_pt *out, int *n, int max)
{
    if (*n >= max) return 0;
    lane(g, &net_of(g)->pc[p], i, up, &out[*n].x, &out[*n].z);
    out[(*n)++].flag = 1.0f;
    return 1;
}

void route_walk(const game *g, int pa, int ia, int pb, int ib, route_pt *out, int *n, int max)
{
    /* 0x411310 */
    int dir = way(g, pa, ia, pb, ib), dist = span(g, dir, pa, ia, pb, ib), first, last, wrap = 0, p, i;
    if (closed(g, pa, &first, &last) && round_shorter(g, -dir, dist, pa, ia, last, first, pb, ib)) {
        wrap = 1;
        dir = -dir;
    }
    int end = net_of(g)->pc[last].count - 1;
    p = pa;
    i = ia;
    if (!wrap) {
        for (;;) {
            if (!emit(g, p, i, dir == 1, out, n, max) || same(g, p, i, pb, ib) || !step(g, &p, dir, &i)) return;
        }
    }
    if (dir == -1) {
        /* down to the RSEG's first cross-section, then on from its last (less one if that is the same place) */
        for (;;)
            if (!emit(g, p, i, 0, out, n, max) || same(g, p, i, first, 0) || !step(g, &p, -1, &i)) break;
        if (same(g, first, 0, last, end)) end--;
        p = last;
        i = end;
        for (;;)
            if (!emit(g, p, i, 0, out, n, max) || same(g, p, i, pb, ib) || !step(g, &p, -1, &i)) return;
    }
    /* up to the RSEG's last cross-section, then on from its first (the second if the first is the same place) */
    for (;;)
        if (!emit(g, p, i, 1, out, n, max) || same(g, p, i, last, end) || !step(g, &p, 1, &i)) break;
    i = same(g, last, end, first, 0) ? 1 : 0;
    p = first;
    for (;;)
        if (!emit(g, p, i, 1, out, n, max) || same(g, p, i, pb, ib) || !step(g, &p, 1, &i)) return;
}

/* ---- links (0x4109b0, 0x4100a0, 0x40fe70, 0x4126b0, 0x411a20) ---- */

static int is_root(const def_parts *t, const def_part *p)
{
    /* 0x493ed0: "WORLD" and "NULL" (and a parent that is not found) hang the part on the object itself */
    if (!strcmp(p->parent, "world") || !strcmp(p->parent, "null") || !p->parent[0]) return 1;
    for (int i = 0; i < t->nparts; i++)
        if (!strcmp(t->part[i].name, p->parent)) return 0;
    return 1;
}

/* 0x4100a0 / 0x40ffe0: the first part of class 13 depth first through the entity tree - each part's children in
 * the opposite order to the part table's, as 0x41f320 puts a new entity first among its parent's children */
static int first_deck(const def_parts *t, int parent, int depth)
{
    if (depth > 16) return -1;
    for (int i = t->nparts - 1; i >= 0; i--) {
        const def_part *p = &t->part[i];
        if (parent < 0 ? !is_root(t, p) : (is_root(t, p) || strcmp(p->parent, t->part[parent].name))) continue;
        if (p->cls == 13) return i;
        int r = first_deck(t, i, depth + 1);
        if (r >= 0) return r;
    }
    return -1;
}

static void xdir(const float r[3], const float u[3], const float f[3], const float v[3], float o[3])
{
    for (int k = 0; k < 3; k++) o[k] = r[k] * v[0] + u[k] * v[1] + f[k] * v[2];
}

/* a bridge's deck in the world: its pose (the entity tree's matrices multiplied down from the object's, 0x4527c0
 * from the identity at 0x4db298) and its box (+0x94 .. +0xa0: the part record's centre less / plus its half extents) */
static int deck_of(const game *g, int ent, deck *out)
{
    char file[24];
    size_t len = 0;
    sdf_def sdf;
    const game_entity *e = &g->ent[ent];
    snprintf(file, sizeof file, "%s.sdf", e->def->name);
    uint8_t *d = i76fs_read(g->fs, file, &len);
    if (!d) return -1;
    int rc = sdf_load(d, len, &sdf);
    free(d);
    if (rc) return -1;
    const def_parts *t = &sdf.geo;      /* group 0: the parts the object's entities are made from (0x493ed0) */
    int k = first_deck(t, -1, 0);
    if (k < 0) { sdf_free(&sdf); return -1; }
    /* the part's matrix: its own, then each parent's, then the object's */
    float r[3], u[3], f[3], p[3], tr[3], tu[3], tf[3], tp[3];
    memcpy(r, t->part[k].right, sizeof r);
    memcpy(u, t->part[k].up, sizeof u);
    memcpy(f, t->part[k].fwd, sizeof f);
    memcpy(p, t->part[k].pos, sizeof p);
    for (int i = k, depth = 0; !is_root(t, &t->part[i]) && depth < 16; depth++) {
        int q = 0;
        while (strcmp(t->part[q].name, t->part[i].parent)) q++;
        const def_part *pp = &t->part[q];
        xdir(pp->right, pp->up, pp->fwd, r, tr);
        xdir(pp->right, pp->up, pp->fwd, u, tu);
        xdir(pp->right, pp->up, pp->fwd, f, tf);
        xdir(pp->right, pp->up, pp->fwd, p, tp);
        for (int a = 0; a < 3; a++) { r[a] = tr[a]; u[a] = tu[a]; f[a] = tf[a]; p[a] = tp[a] + pp->pos[a]; }
        i = q;
    }
    xdir(e->right, e->up, e->fwd, r, out->r);
    xdir(e->right, e->up, e->fwd, u, out->u);
    xdir(e->right, e->up, e->fwd, f, out->f);
    xdir(e->right, e->up, e->fwd, p, out->pos);
    for (int a = 0; a < 3; a++) {
        out->pos[a] += e->pos[a];
        out->lo[a] = t->part[k].centre[a] - t->part[k].half[a];
        out->hi[a] = t->part[k].centre[a] + t->part[k].half[a];
    }
    out->ent = ent;
    sdf_free(&sdf);
    return 0;
}

static void add_link(struct route_net *n, int ent, int dk, double a, double b, float c, float d)
{
    /* 0x40fe70: the point rounded to whole units (floor of + 0.5), the other end too */
    if (n->nlink >= LINKS) return;   /* (the original does not check) */
    link *l = &n->lk[n->nlink++];
    l->x = (int)floor(a + 0.5);
    l->z = (int)floor(b + 0.5);
    l->key = (double)l->x * 100000.0 + (double)l->z;
    l->x2 = (int)floor((double)c + 0.5);
    l->z2 = (int)floor((double)d + 0.5);
    l->ent = ent;
    l->deck = dk;
}

static float up10(float v) { int t = (int)v; return (float)(t + (10 - t % 10)); }   /* to the next multiple of 10 */
static float down10(float v) { int t = (int)v; return (float)(t - t % 10); }

static void bridge_links(struct route_net *n, int dk)
{
    /* 0x4100a0 */
    const deck *d = &n->dk[dk];
    int ent = d->ent, part = dk;
    float A[3], B[3];
    float lo[3] = { d->lo[0], d->lo[1], d->lo[2] - 5.0f }, hi[3] = { d->hi[0], d->hi[1], d->hi[2] + 5.0f };
    xdir(d->r, d->u, d->f, lo, A);
    xdir(d->r, d->u, d->f, hi, B);
    for (int k = 0; k < 3; k++) { A[k] += d->pos[k]; B[k] += d->pos[k]; }
    float ax = A[0], az = A[2], bx = B[0], bz = B[2], s, c;
    if (d->f[2] > 0.9f || d->f[2] < -0.9f) {
        /* along z: the ends rounded outward in z, a pair every 5 units of x */
        if (d->f[2] > 0.9f) { bz = up10(bz); az = down10(az); }
        else { bz = down10(bz); az = up10(az); }
        s = bx > ax ? 5.0f : -5.0f;
        for (c = ax; fabsf(s + bx - c) > 2.5f; c += s) {
            add_link(n, ent, part, c, az, c, bz);
            add_link(n, ent, part, c, bz, c, az);
        }
    } else if (d->f[0] > 0.9f || d->f[0] < -0.9f) {
        if (d->f[0] > 0.9f) { bx = up10(bx); ax = down10(ax); }
        else { bx = down10(bx); ax = up10(ax); }
        s = bz > az ? 5.0f : -5.0f;
        for (c = az; fabsf(s + bz - c) > 2.5f; c += s) {
            add_link(n, ent, part, ax, c, bx, c);
            add_link(n, ent, part, bx, c, ax, c);
        }
    }
    /* else 0x410989 reports a bridge that is not along x or z (0x407470) and makes none */
}

/* 0x4126b0 / 0x411a20's lookup: the record of that point (the first made, as the tree finds it), none if its
 * object is destroyed */
static const link *find(const game *g, double key)
{
    const struct route_net *n = net_of(g);
    if (!n) return NULL;
    for (int i = 0; i < n->nlink; i++)
        if (fabs(n->lk[i].key - key) < 1.0) return g->ent[n->lk[i].ent].dead ? NULL : &n->lk[i];
    return NULL;
}

int route_link(const game *g, int x, int z, int *x2, int *z2)
{
    const link *l = find(g, (double)x * 100000.0 + (double)z);
    if (!l) return 0;
    *x2 = l->x2;
    *z2 = l->z2;
    return 1;
}

/* 0x40f2d0: the cosine between a -> b and a -> p, 1 when either is too short to say */
static float cosine(float ax, float az, float bx, float bz, float px, float pz)
{
    float ux = bx - ax, uz = bz - az, vx = px - ax, vz = pz - az;
    float ul = ux * ux + uz * uz, vl = vx * vx + vz * vz;
    if (ul < 0.0001f || vl < 0.0001f) return 1.0f;
    return (ux * vx + uz * vz) / sqrtf(ul * vl);
}

int route_links_pass(const game *g, const route_pt *in, int n, route_pt *out, int max)
{
    /* 0x411a20 */
    int nout = 0;
    for (int i = 0; i < n - 1 && nout < max - 3; i++) {
        const link *l = in[i].flag == 2.0f ? find(g, (double)in[i].x * 100000.0 + (double)in[i].z) : NULL;
        if (!l) {
            /* (a link point whose record is gone would crash the original: [0 + 0x18]) */
            out[nout++] = in[i];
            continue;
        }
        const deck *d = &net_of(g)->dk[l->deck];
        route_pt a = in[i], b = in[i + 1];
        float px = d->pos[0], pz = d->pos[2];
        float cf = cosine(px, pz, d->f[0] + px, d->f[2] + pz, a.x, a.z);
        float cr = cosine(px, pz, d->r[0] + px, d->r[2] + pz, a.x, a.z);
        float s;
        /* which end of the deck the point is at, and which side of its middle: the lane to keep to */
        if (cf < 0) s = cr < -0.01f ? 7.55f : cr > 0.01f ? -2.45f : 1.55f;
        else s = cr > 0.01f ? -7.55f : cr < -0.01f ? 2.45f : -1.55f;
        a.x += d->r[0] * s;
        a.z += d->r[2] * s;
        b.x += d->r[0] * s;
        b.z += d->r[2] * s;
        float dx = b.x - a.x, dz = b.z - a.z, l2 = dx * dx + dz * dz, k;
        k = l2 > -0.0001f && l2 < 0.0001f ? 1000000.0f : 5.0f / sqrtf(l2);
        dx *= k;
        dz *= k;
        out[nout++] = a;
        float cx = a.x, cz = a.z;
        if ((b.x - cx) * (b.x - cx) + (b.z - cz) * (b.z - cz) > 25.0f) {
            do {
                if (nout >= max - 2) break;          /* (the original only reports 2,000 points: 0x402c80) */
                cx += dx;
                cz += dz;
                out[nout].x = cx;
                out[nout].z = cz;
                out[nout++].flag = 2.0f;
            } while ((b.x - cx) * (b.x - cx) + (b.z - cz) * (b.z - cz) > 25.0f);
        }
        out[nout++] = b;
        i++;
    }
    out[nout++] = in[n - 1];
    return nout;
}

/* ---- the net ---- */

struct route_net *route_net_new(const game *g)
{
    struct route_net *n = calloc(1, sizeof *n);
    if (!n) return NULL;
    if (cut_roads(n, g->msn)) { route_net_free(n); return NULL; }
    /* 0x4109b0 (from 0x408cf0, as the mission starts): links for every object of class 12 */
    n->dk = calloc((size_t)g->nent + 1, sizeof *n->dk);
    if (!n->dk) { route_net_free(n); return NULL; }
    for (int i = 0; i < g->nent; i++)
        if (g->ent[i].def->cls == 12 && !deck_of(g, i, &n->dk[n->ndeck])) bridge_links(n, n->ndeck++);
    return n;
}

void route_net_free(struct route_net *n)
{
    if (!n) return;
    free(n->pc);
    free(n->dk);
    free(n);
}
