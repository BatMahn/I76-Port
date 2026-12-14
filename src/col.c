/*
 * col.c - objects running into one another, rebuilt from I76.EXE: cars against cars, and cars against buildings.
 *
 *   0x469db0  every frame: each moving object's reach over the frame (its bounding sphere swept along its velocity),
 *             then every pair of moving objects, then every moving object against every fixed one
 *   0x469f80  one pair: the reaches must overlap in x and z, the spheres must come within touch during the frame
 *             (0x46a1d0), and then the shapes are tried - by kind (object record +0x14): 1 a box (cars), 3 the
 *             object's own parts (buildings)
 *   0x479db0  a building's parts, one after another: its sphere (round the part's origin, the record's radius) first,
 *             then by the part's kind (flags 0xf000, else its object's class's: 0x46b480 / 0x46b830): 0x2000 the
 *             part's box, exactly as a car's; 0x3000 the part's faces (0x47aeb0); 0x4000 / 0x5000 the part's centre
 *             against the car's box grown by the part's radius x 1 / x 0.75 (0x47b270). The part's sphere and box are
 *             its SDF record's (scene_object_piece, 0x494790)
 *   0x479be0  box against box: eight points round one box's waist (corners and the middles of the sides), each
 *             carried along its own velocity, against the other's box in the other's frame (0x47a0f0, 0x476df0);
 *             the earliest to enter wins; if none does, the other way round
 *   0x425d20  both objects are handed their half of the contact (a car keeps it for 0x472890: dyn.c) - except a
 *             car on top of a class 11 - 13 part, which only hears "vvbo1.wav" (0x469f80, 0x477600)
 *
 * Where it runs: 0x401290's game frame calls 0x469db0 (0x401fef) before the keys (0x480870) and before every
 * object's step (0x425a20 -> the class's +0xc function; cars 0x429c70 -> 0x472360 -> 0x472890).
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"

typedef struct {
    game_entity *e;
    float pos[3], vel[3];       /* 0x471b30: the sphere's middle in the world, and the object's velocity */
    float radius;
    float lo[2], hi[2];         /* 0x469db0: reach in x and z */
} body;

/* 0x46a1d0: do two moving points come within `reach` of each other in the next `most` seconds? */
static int spheres_meet(const body *a, const body *b, float reach, float most)
{
    float d[3], rv[3], l2 = 0, dot = 0, still = 1;
    for (int i = 0; i < 3; i++) {
        if (!(a->vel[i] * a->vel[i] < 1e-8f) || !(b->vel[i] * b->vel[i] < 1e-8f)) still = 0;
        d[i] = b->pos[i] - a->pos[i];
        rv[i] = a->vel[i] - b->vel[i];
        l2 += rv[i] * rv[i];
        dot += d[i] * rv[i];
    }
    if (still) return 0;
    float t = most;
    if (!(l2 < 0.0001f) && !(dot / l2 > most)) t = dot / l2;
    if (t > 0)
        for (int i = 0; i < 3; i++) d[i] -= t * rv[i];
    return reach * reach >= d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
}

/* 0x4770f0: when a point moving at v from p is between lo and hi */
static int slab(float p, float v, float lo, float hi, float *in, float *out)
{
    float t0, t1;
    if (v > -0.0001f && v < 0.0001f) {
        if (lo > p || hi < p) return 0;
        t0 = -1e30f;
        t1 = 1e30f;
    } else {
        t0 = (lo - p) / v;
        t1 = (hi - p) / v;
    }
    *in = t1 < t0 ? t1 : t0;
    *out = t1 < t0 ? t0 : t1;
    return !(*out < 0);
}

/* 0x476df0: when a moving point enters a box, and through which face. Not if it is already inside */
static int enters(const float p[3], const float v[3], const float lo[3], const float hi[3], float dt, float *when, float n[3])
{
    static const int order[3] = { 0, 2, 1 };       /* x, then z, then y - which decides ties */
    float in = 0, out = 0, i1, o1;
    int axis = 0;
    for (int k = 0; k < 3; k++) {
        int a = order[k];
        if (!slab(p[a], v[a], lo[a], hi[a], &i1, &o1)) return 0;
        if (k == 0) { in = i1; out = o1; continue; }
        if (i1 > in) { in = i1; axis = a; }
        if (o1 < out) out = o1;
    }
    if (out < in || out < 0 || dt < in || in < 0) return 0;
    *when = in;
    n[0] = n[1] = n[2] = 0;
    n[axis] = v[axis] > 0 ? -1.0f : 1.0f;
    return 1;
}

typedef struct {
    float pos[3], r[3], u[3], f[3];     /* where its space is in the world */
    float lo[3], hi[3];                 /* its box in that space */
    float vel[3], av[3];                /* velocity, and turning rates about its own axes */
} obb;

typedef struct { float time, r[3], vel[3], n[3]; } touch;

/* 0x47a0f0: p's eight points against q's box. p's half of the contact goes to tp, q's to tq */
static int points_into_box(const obb *p, const obb *q, float dt, touch *tp, touch *tq)
{
    float mid[3], best = 1e30f, best_pt[3] = { 0 }, best_rel[3] = { 0 }, best_n[3] = { 0 }, best_pos[3] = { 0 }, best_lv[3] = { 0 };
    for (int i = 0; i < 3; i++) mid[i] = (p->lo[i] + p->hi[i]) * 0.5f;
    const float pts[8][3] = {
        { p->lo[0], mid[1], p->lo[2] }, { mid[0], mid[1], p->lo[2] }, { p->hi[0], mid[1], p->lo[2] }, { p->hi[0], mid[1], mid[2] },
        { p->hi[0], mid[1], p->hi[2] }, { mid[0], mid[1], p->hi[2] }, { p->lo[0], mid[1], p->hi[2] }, { p->lo[0], mid[1], mid[2] } };
    for (int k = 0; k < 8; k++) {
        const float *r = pts[k];
        /* the point in the world and its velocity (0x471bb0), then both as q sees them */
        float t[3] = { r[1] * p->av[2] - r[2] * p->av[1], r[2] * p->av[0] - r[0] * p->av[2], r[0] * p->av[1] - r[1] * p->av[0] };
        float w[3], rel[3], lp[3], lv[3], when, n[3];
        for (int i = 0; i < 3; i++) {
            w[i] = p->pos[i] + p->r[i] * r[0] + p->u[i] * r[1] + p->f[i] * r[2] - q->pos[i];
            rel[i] = p->r[i] * t[0] + p->u[i] * t[1] + p->f[i] * t[2] + p->vel[i] - q->vel[i];
        }
        lp[0] = w[0] * q->r[0] + w[1] * q->r[1] + w[2] * q->r[2];
        lp[1] = w[0] * q->u[0] + w[1] * q->u[1] + w[2] * q->u[2];
        lp[2] = w[0] * q->f[0] + w[1] * q->f[1] + w[2] * q->f[2];
        lv[0] = rel[0] * q->r[0] + rel[1] * q->r[1] + rel[2] * q->r[2];
        lv[1] = rel[0] * q->u[0] + rel[1] * q->u[1] + rel[2] * q->u[2];
        lv[2] = rel[0] * q->f[0] + rel[1] * q->f[1] + rel[2] * q->f[2];
        if (!enters(lp, lv, q->lo, q->hi, dt, &when, n) || !(best > when)) continue;
        best = when;
        memcpy(best_pt, r, sizeof best_pt);
        memcpy(best_rel, rel, sizeof best_rel);
        memcpy(best_n, n, sizeof best_n);
        memcpy(best_pos, lp, sizeof best_pos);
        memcpy(best_lv, lv, sizeof best_lv);
    }
    if (best >= 1e30f) return 0;
    tp->time = tq->time = best;
    for (int i = 0; i < 3; i++) {
        float wn = q->r[i] * best_n[0] + q->u[i] * best_n[1] + q->f[i] * best_n[2];
        tp->r[i] = best_pt[i];
        tp->vel[i] = -best_rel[i];
        tp->n[i] = wn;
        tq->r[i] = best_lv[i] * best + best_pos[i];
        tq->vel[i] = best_rel[i];
        tq->n[i] = -wn;
    }
    return 1;
}

static void car_box(const game_entity *e, obb *b)
{
    for (int i = 0; i < 3; i++) {
        b->pos[i] = e->pos[i];
        b->r[i] = e->right[i]; b->u[i] = e->up[i]; b->f[i] = e->fwd[i];
        b->lo[i] = e->car.box_lo[i]; b->hi[i] = e->car.box_hi[i];
        b->vel[i] = e->car.vel[i]; b->av[i] = e->car.angvel[i];
    }
}

/* 0x479340 (x and z), 0x479600 (x and y), 0x4798c0 (y and z): is (u, w) inside a face, looked at along the axis its
 * normal leans on most. First the corners must lie on both sides of the point in both directions; then each edge
 * that crosses the line w is put on the point's left or right - a crossing on each side is inside (the faces are
 * convex), two on one side outside; on an edge counts as inside */
static int inside_face(const geo_face *fc, const float *wv, int a, int b, float u, float w)
{
    int n = fc->corners, bits = 0, left = 0, right = 0;
    for (int k = n - 1; k >= 0 && bits != 15; k--) {
        const float *p = wv + fc->corner[k].vertex * 3;
        bits |= p[a] > u ? 2 : 1;
        bits |= w < p[b] ? 8 : 4;
    }
    if (bits != 15) return 0;
    const float *c = wv + fc->corner[0].vertex * 3;
    for (int k = n - 1; k >= 0; k--) {
        const float *p = wv + fc->corner[k].vertex * 3;
        int side = 0;                                 /* -1 the crossing is left of the point, 1 right */
        if (p[b] < w && c[b] < w) goto next;          /* both below the line */
        if (p[b] > w && c[b] > w) goto next;          /* both above */
        if (p[b] == w && c[b] == w)                   /* along the line: on it if the point is between */
            return !((p[a] < u && c[a] < u) || (p[a] > u && c[a] > u));
        if (p[b] == w) goto next;
        if (p[a] < u && c[a] < u) side = -1;
        else if (p[a] > u && c[a] > u) side = 1;
        else {
            float x = (c[a] - p[a]) / (c[b] - p[b]) * (w - p[b]) - u + p[a];
            if (x < 0) side = -1;
            else if (!(x > 0)) return 1;              /* on the edge */
            else side = 1;
        }
        if (side < 0) {
            if (left) return 0;
            if (right) return 1;
            left = 1;
        } else {
            if (right) return 0;
            if (left) return 1;
            right = 1;
        }
    next:
        c = p;
    }
    return 0;
}

/* 0x478e70, set up once by 0x46b830 for a part of kind 0x3000: the model's vertices in the world, and each face of
 * three or more corners with its normal turned into the world and reversed (the models' normals face inward, so this
 * one faces out) and the plane's offset taken from its first corner. The list is built by putting each face in
 * front, so it runs from the model's last face to its first */
typedef struct { const geo_model *g; float *wv; } world_mesh;

static int mesh_build(const scene_part *pt, world_mesh *m)
{
    static float *buf;
    static int cap;
    const geo_model *g = pt->geo;
    if (g->nvert > cap) {
        float *nb = realloc(buf, (size_t)g->nvert * 3 * sizeof *nb);
        if (!nb) return -1;
        buf = nb;
        cap = g->nvert;
    }
    for (int i = 0; i < g->nvert; i++) {
        const float *q = g->pos + i * 3;
        for (int k = 0; k < 3; k++) buf[i * 3 + k] = pt->pos[k] + pt->r[k] * q[0] + pt->u[k] * q[1] + pt->f[k] * q[2];
    }
    m->g = g;
    m->wv = buf;
    return 0;
}

/* 0x479160: when a point moving at v from p goes in through a face's front, within this frame, and where */
static int through_face(const world_mesh *m, const geo_face *fc, const float pt_r[3], const float pt_u[3], const float pt_f[3],
                        const float p[3], const float v[3], float dt, float *when, float n[3])
{
    float out[3], d = 0;
    for (int k = 0; k < 3; k++) out[k] = -(pt_r[k] * fc->plane[0] + pt_u[k] * fc->plane[1] + pt_f[k] * fc->plane[2]);
    const float *v0 = m->wv + fc->corner[0].vertex * 3;
    d = -(v0[0] * out[0] + v0[1] * out[1] + v0[2] * out[2]);
    float towards = out[0] * v[0] + out[1] * v[1] + out[2] * v[2];
    if (!(towards <= -0.0001f)) return 0;
    float ahead = out[0] * p[0] + out[1] * p[1] + out[2] * p[2] + d;
    if (!(ahead > 0)) return 0;
    float t = -(ahead / towards);
    if (dt < t) return 0;
    float q[3] = { p[0] + v[0] * t, p[1] + v[1] * t, p[2] + v[2] * t };
    /* 0x479290: drop the axis the normal leans on most */
    float ax = fabsf(out[0]), ay = fabsf(out[1]), az = fabsf(out[2]);
    int in;
    if (ay > ax) in = ay > az ? inside_face(fc, m->wv, 0, 2, q[0], q[2]) : inside_face(fc, m->wv, 0, 1, q[0], q[1]);
    else in = ax > az ? inside_face(fc, m->wv, 1, 2, q[1], q[2]) : inside_face(fc, m->wv, 0, 1, q[0], q[1]);
    if (!in) return 0;
    *when = t;
    memcpy(n, out, sizeof out);
    return 1;
}

/* 0x479070: the first face a moving point goes through */
static int through_mesh(const world_mesh *m, const scene_part *pt, const float p[3], const float v[3], float dt, float *when, float n[3])
{
    float best = 1e30f, t, fn[3];
    for (int i = m->g->nface - 1; i >= 0; i--) {
        const geo_face *fc = &m->g->face[i];
        if (fc->corners < 3) continue;
        if (!through_face(m, fc, pt->r, pt->u, pt->f, p, v, dt, &t, fn) || t < 0 || !(best > t)) continue;
        best = t;
        memcpy(n, fn, sizeof fn);
    }
    if (!(best < 1e30f)) return 0;
    *when = best;
    return 1;
}

/* the point r of p's box in the world, and its velocity there (0x452740, 0x471bb0) */
static void point_motion(const obb *p, const float r[3], float w[3], float v[3])
{
    float t[3] = { r[1] * p->av[2] - r[2] * p->av[1], r[2] * p->av[0] - r[0] * p->av[2], r[0] * p->av[1] - r[1] * p->av[0] };
    for (int i = 0; i < 3; i++) {
        w[i] = p->pos[i] + p->r[i] * r[0] + p->u[i] * r[1] + p->f[i] * r[2];
        v[i] = p->r[i] * t[0] + p->u[i] * t[1] + p->f[i] * t[2] + p->vel[i];
    }
}

/* 0x47aeb0: the four corners of the moving object's box, at its middle height, each along its own velocity against
 * a part's faces (kind 0x3000: trees, open frames); the earliest wins. Only the moving object's half of the contact
 * is kept here (the fixed part's half is answered by nothing) */
static int corners_into_faces(const obb *a, const scene_part *pt, float dt, touch *ta)
{
    world_mesh m;
    if (pt->geo->nvert < 3 || mesh_build(pt, &m)) return 0;    /* 0x46b830: no faces with fewer than three vertices */
    float mid = (a->lo[1] + a->hi[1]) * 0.5f, best = 1e30f, best_pt[3] = { 0 }, best_v[3] = { 0 }, best_n[3] = { 0 };
    const float pts[4][3] = { { a->lo[0], mid, a->lo[2] }, { a->hi[0], mid, a->lo[2] }, { a->hi[0], mid, a->hi[2] }, { a->lo[0], mid, a->hi[2] } };
    for (int k = 0; k < 4; k++) {
        float w[3], v[3], t, n[3];
        point_motion(a, pts[k], w, v);
        if (!through_mesh(&m, pt, w, v, dt, &t, n) || !(best > t)) continue;
        best = t;
        memcpy(best_pt, pts[k], sizeof best_pt);
        memcpy(best_v, v, sizeof best_v);
        memcpy(best_n, n, sizeof best_n);
    }
    if (!(best < 1e30f)) return 0;
    ta->time = best;
    for (int i = 0; i < 3; i++) {
        ta->r[i] = best_pt[i];
        ta->vel[i] = -best_v[i];
        ta->n[i] = best_n[i];
    }
    return 1;
}

/* 0x47b270 (kinds 0x4000 with scale 1, 0x5000 - signs, poles - with 0.75): the part's centre against the moving
 * object's box grown by the part's radius x scale, in the moving object's space, moving at minus its velocity (its
 * turning is left out). The growth stays on the moving object's box for the rest of this object's parts, as it does
 * in the original (the box is 0x479d10's copy). The point of the body that touched is handed on as the normal of
 * the face it came through, in the body's space - so the original writes it */
static int pole_into_box(obb *a, const scene_part *pt, float scale, float dt, touch *ta)
{
    float c[3], d[3], lv[3], when, n[3];
    for (int i = 0; i < 3; i++)
        c[i] = pt->pos[i] + pt->r[i] * pt->centre[0] + pt->u[i] * pt->centre[1] + pt->f[i] * pt->centre[2] - a->pos[i];
    d[0] = c[0] * a->r[0] + c[1] * a->r[1] + c[2] * a->r[2];
    d[1] = c[0] * a->u[0] + c[1] * a->u[1] + c[2] * a->u[2];
    d[2] = c[0] * a->f[0] + c[1] * a->f[1] + c[2] * a->f[2];
    lv[0] = -(a->vel[0] * a->r[0] + a->vel[1] * a->r[1] + a->vel[2] * a->r[2]);
    lv[1] = -(a->vel[0] * a->u[0] + a->vel[1] * a->u[1] + a->vel[2] * a->u[2]);
    lv[2] = -(a->vel[0] * a->f[0] + a->vel[1] * a->f[1] + a->vel[2] * a->f[2]);
    float grow = pt->radius * scale;
    for (int i = 0; i < 3; i++) { a->lo[i] -= grow; a->hi[i] += grow; }
    if (!enters(d, lv, a->lo, a->hi, dt, &when, n)) return 0;
    ta->time = when;
    for (int i = 0; i < 3; i++) {
        ta->r[i] = n[i];
        ta->vel[i] = -a->vel[i];
        ta->n[i] = -(a->r[i] * n[0] + a->u[i] * n[1] + a->f[i] * n[2]);
    }
    return 1;
}

/* 0x46b480 / 0x46b830: a part's kind - its own flags', else its object's class's; none (0x1000) for class 55
 * parts, parts with flag bit 0, and parts without a model */
static uint32_t part_kind(uint32_t cls, const scene_part *p)
{
    uint32_t k = p->flags & 0xf000;
    if (!k) {
        if (cls == 2 || cls == 7 || cls == 8 || cls == 10) k = 0x2000;
        else if (cls == 3 || cls == 11 || cls == 12) k = 0x3000;
        else if (cls == 4) k = 0x5000;
    }
    if (k == 0x1000 || p->cls == 55 || (p->flags & 1)) return 0x1000;
    return k;
}

/* 0x42a7a0: a car keeps its half of the contact for 0x472890 (dyn.c) unless it is dead */
static void car_touched(game_entity *e, const touch *t, int other, float mass, const float vel[3])
{
    dyn_car *c = &e->car;
    if (c->flags & DYN_DEAD_MASK) return;
    c->contact.valid = 1;
    c->contact.other = other;
    c->contact.other_mass = mass;
    c->contact.time = t->time;
    for (int i = 0; i < 3; i++) {
        c->contact.other_vel[i] = vel[i];
        c->contact.r[i] = t->r[i];
        c->contact.vel[i] = t->vel[i];
        c->contact.n[i] = t->n[i];
    }
}

static void reach(body *b, float dt)
{
    for (int k = 0; k < 2; k++) {
        float p0 = b->pos[k * 2], p1 = b->vel[k * 2] * dt + p0;
        b->lo[k] = (p1 < p0 ? p1 : p0) - b->radius;
        b->hi[k] = (p1 < p0 ? p0 : p1) + b->radius;
    }
}

static int reaches_overlap(const body *a, const body *b)
{
    return b->hi[0] >= a->lo[0] && !(a->hi[0] < b->lo[0]) && !(a->lo[1] > b->hi[1]) && b->lo[1] <= a->hi[1];
}

static void sound(game *g, const game_entity *a, const game_entity *b, const char *clip)
{
    /* 0x46b340 / 0x469f80: 0x468580 at the first of the two that is a vehicle - a */
    (void)b;
    sfx_play(g, clip, (int)(a - g->ent));
}

/* 0x4768c0 for one part of a fixed object, as a shot's path asks it (0x46a9b0 -> 0x476610, object kind 3 -> 0x476870:
 * no extra radius, faces on): the path against the sphere round the part's centre (its SDF record's, radius x 0.75
 * for kind 0x5000) over dt (0x46a1d0); within it, kinds 0x4000 / 0x5000 are hit at the time of the nearest approach,
 * kind 0x3000 (with a model of three or more vertices) by the first face the point goes in through (0x479070), the
 * others by the part's box - left to the caller (2). -1: the part takes no part (no model, kind 0x1000, a ground pad) */
int col_shot_part(game *g, int ent, int k, const float p[3], const float v[3], float dt, float *when, float n[3])
{
    game_entity *s = &g->ent[ent];
    scene_part pt;
    if (scene_object_piece(g->scn, s->scene_id, k, &pt) || pt.cls == 81) return -1;
    uint32_t kind = part_kind(s->def->cls, &pt);
    if (kind == 0x1000) return -1;
    float c[3], d[3], l2 = 0, dot = 0, t = dt;
    for (int i = 0; i < 3; i++) c[i] = pt.pos[i] + pt.r[i] * pt.centre[0] + pt.u[i] * pt.centre[1] + pt.f[i] * pt.centre[2];
    for (int i = 0; i < 3; i++) { d[i] = c[i] - p[i]; l2 += v[i] * v[i]; dot += d[i] * v[i]; }
    if (!(l2 < 0.0001f) && !(dot / l2 > dt)) t = dot / l2;
    if (!(t > 0)) t = 0;
    for (int i = 0; i < 3; i++) d[i] -= t * v[i];
    float rad = pt.radius * (kind == 0x5000 ? 0.75f : 1.0f);
    if (rad * rad < d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) return 0;
    if (kind == 0x4000 || kind == 0x5000) {
        *when = t;
        float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        for (int i = 0; i < 3; i++) n[i] = l > 0 ? -d[i] / l : -v[i];
        return 1;
    }
    world_mesh m;
    if (kind == 0x3000 && pt.geo && pt.geo->nvert >= 3 && !mesh_build(&pt, &m)) return through_mesh(&m, &pt, p, v, dt, when, n);
    return 2;
}

/* t0913: 0x413570's test of one part against the line p + v t (t 0 .. dt), with 0x476610's growth (3 there) and
 * faces off (its last argument 0): kind 0x1000 never; 0x4000 / 0x5000 the sphere (radius, x 0.75 for 0x5000, + grow)
 * is the hit (1); else the sphere grown passes the part on to its box grown by the same (2); 0 a miss, -1 no part */
int col_line_part(const game *g, int ent, int k, const float p[3], const float v[3], float dt, float grow)
{
    const game_entity *s = &g->ent[ent];
    scene_part pt;
    if (scene_object_piece(g->scn, s->scene_id, k, &pt) || pt.cls == 81) return -1;
    uint32_t kind = part_kind(s->def->cls, &pt);
    if (kind == 0x1000) return -1;
    float c[3], d[3], l2 = 0, dot = 0, t = dt;
    for (int i = 0; i < 3; i++) c[i] = pt.pos[i] + pt.r[i] * pt.centre[0] + pt.u[i] * pt.centre[1] + pt.f[i] * pt.centre[2];
    for (int i = 0; i < 3; i++) { d[i] = c[i] - p[i]; l2 += v[i] * v[i]; dot += d[i] * v[i]; }
    if (!(l2 < 0.0001f) && !(dot / l2 > dt)) t = dot / l2;
    if (!(t > 0)) t = 0;
    for (int i = 0; i < 3; i++) d[i] -= t * v[i];
    float rad = pt.radius * (kind == 0x5000 ? 0.75f : 1.0f) + grow;
    if (rad * rad < d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) return 0;
    return kind == 0x4000 || kind == 0x5000 ? 1 : 2;
}

int game_collide(game *g, float dt)
{
    static body cars[256], fixed;        /* 256: the original's limit on objects */
    static const float still[3] = { 0, 0, 0 };
    int n = 0, hits = 0;
    if (g->scn) scene_links_clear(g->scn);   /* fidrender: the links are the frame's (0x48d820 clears them after drawing) */
    for (int i = 0; i < g->nent && n < 256; i++) {
        game_entity *e = &g->ent[i];
        if (!e->has_car || !e->solid) continue;
        body *b = &cars[n++];
        b->e = e;
        b->radius = e->bound_radius;
        for (int k = 0; k < 3; k++) {
            b->pos[k] = e->pos[k] + e->right[k] * e->bound_centre[0] + e->up[k] * e->bound_centre[1] + e->fwd[k] * e->bound_centre[2];
            b->vel[k] = e->car.vel[k];
        }
        reach(b, dt);
    }
    for (int i = 0; i < n; i++) {
        body *a = &cars[i];
        obb abox, bbox;
        touch ta, tb;
        /* the other moving objects */
        for (int j = i + 1; j < n; j++) {
            body *b = &cars[j];
            if (!reaches_overlap(a, b) || !spheres_meet(a, b, a->radius + b->radius, dt)) continue;
            car_box(a->e, &abox);
            car_box(b->e, &bbox);
            if (!points_into_box(&abox, &bbox, dt, &ta, &tb) && !points_into_box(&bbox, &abox, dt, &tb, &ta)) continue;
            float am = a->e->car.mass, bm = b->e->car.mass, av[3], bv[3];
            memcpy(av, a->e->car.vel, sizeof av);
            memcpy(bv, b->e->car.vel, sizeof bv);
            car_touched(a->e, &ta, 1, bm, bv);
            car_touched(b->e, &tb, 1, am, av);
            {   /* 0x42a7a0 for each: the damage, from the difference of the two velocities (combat.c) */
                float dab[3], dba[3];
                for (int k = 0; k < 3; k++) { dab[k] = av[k] - bv[k]; dba[k] = bv[k] - av[k]; }
                combat_contact(g, (int)(a->e - g->ent), -1, (int)(b->e - g->ent), dab, ta.n, ta.r);
                combat_contact(g, (int)(b->e - g->ent), -1, (int)(a->e - g->ent), dba, tb.n, tb.r);
            }
            hits++;
            /* 0x46b340: two cars, by how fast they met */
            float v2 = ta.vel[0] * ta.vel[0] + ta.vel[1] * ta.vel[1] + ta.vel[2] * ta.vel[2];
            sound(g, a->e, b->e, v2 > 2025.0f ? "vvch2.wav" : v2 <= 500.0f ? "vvcbb3.wav" : "vvcre2.wav");
        }
        /* the fixed ones: buildings, part by part (0x479db0) */
        for (int j = 0; j < g->nent; j++) {
            game_entity *s = &g->ent[j];
            /* 0x46b480: classes 2, 7, 8, 10 (boxes), 3, 11, 12 (faces), 4 (poles) take part; anything else - road
             * pieces among them - never does */
            uint32_t cls = s->def->cls;
            if (!s->solid || s->has_car || !(cls == 2 || cls == 3 || cls == 4 || cls == 7 || cls == 10 || cls == 11 || cls == 12)) continue;
            fixed.e = s;
            fixed.radius = s->bound_radius;
            for (int k = 0; k < 3; k++) {
                fixed.pos[k] = s->pos[k] + s->right[k] * s->bound_centre[0] + s->up[k] * s->bound_centre[1] + s->fwd[k] * s->bound_centre[2];
                fixed.vel[k] = 0;
            }
            reach(&fixed, dt);
            /* fidrender: 0x469db0 links the pair for the picture once 0x469f80 has found the reaches overlapping
             * (0x577170) - 0x48d530, the depth buckets' links (scene.h); the picture only */
            if (g->scn && reaches_overlap(a, &fixed)) scene_link(g->scn, s->scene_id, a->e->scene_id);
            if (!reaches_overlap(a, &fixed) || !spheres_meet(a, &fixed, a->radius + fixed.radius, dt)) continue;
            car_box(a->e, &abox);                  /* 0x479d10's copy of the moving object */
            int parts = scene_object_models(g->scn, s->scene_id), hit = 0, k = 0, boxed = 0;
            uint32_t hit_cls = 0;
            for (; k < parts && !hit; k++) {
                scene_part pt;
                body part = { 0 };
                if (scene_object_piece(g->scn, s->scene_id, k, &pt)) continue;
                if (pt.cls == 81) continue;        /* 0x493ed0: a ground pad goes to the ground list (0x48e120), not here */
                uint32_t kind = part_kind(cls, &pt);
                if (kind == 0x1000) continue;
                /* the part's sphere is round its origin (0x479db0) */
                memcpy(part.pos, pt.pos, sizeof part.pos);
                if (!spheres_meet(a, &part, a->radius + pt.radius, dt)) continue;
                switch (kind) {
                case 0x2000:
                    memset(&bbox, 0, sizeof bbox);
                    memcpy(bbox.pos, pt.pos, sizeof bbox.pos);
                    memcpy(bbox.r, pt.r, sizeof bbox.r);
                    memcpy(bbox.u, pt.u, sizeof bbox.u);
                    memcpy(bbox.f, pt.f, sizeof bbox.f);
                    memcpy(bbox.lo, pt.lo, sizeof bbox.lo);
                    memcpy(bbox.hi, pt.hi, sizeof bbox.hi);
                    hit = points_into_box(&abox, &bbox, dt, &ta, &tb) || points_into_box(&bbox, &abox, dt, &tb, &ta);
                    boxed = 1;
                    break;
                case 0x3000: hit = corners_into_faces(&abox, &pt, dt, &ta); break;
                case 0x4000: hit = pole_into_box(&abox, &pt, 1.0f, dt, &ta); break;
                case 0x5000: hit = pole_into_box(&abox, &pt, 0.75f, dt, &ta); break;
                }
                hit_cls = pt.cls;
            }
            if (!hit) continue;
            /* 0x469f80 / 0x477600: a car on top of a part of class 11 - 13 (ramps, bridge decks: the contact's normal
             * more than 0.3 up) is not stopped; it only hears "vvbo1.wav" */
            if (hit_cls >= 11 && hit_cls <= 13 && ta.n[1] > 0.3f) {
                sound(g, a->e, a->e, "vvbo1.wav");
                continue;
            }
            if (!boxed) {
                /* the faces and pole tests fill only the car's record; the part's half (as 0x47aeb0 / 0x47b270 hand
                 * it on) is taken as the mirror of the car's - merge note, ASSUMPTIONS.md */
                tb = ta;
                for (int i = 0; i < 3; i++) tb.n[i] = -ta.n[i];
            }
            /* 0x42a7a0: the car keeps no contact - so is neither stopped nor turned - from a part of class 4 (signs,
             * poles), nor from one of class 3 (trees) already destroyed (entity flag 0x200) */
            if (!(hit_cls == 4 || (hit_cls == 3 && combat_part_destroyed(g, j, scene_object_part_index(g->scn, s->scene_id, k - 1)))))
                car_touched(a->e, &ta, 2, 0, still);
            /* 0x42a7a0 for the car, 0x4306f0 for the part it ran into: the damage (combat.c) */
            combat_contact(g, (int)(a->e - g->ent), -1, j, a->e->car.vel, ta.n, ta.r);
            combat_contact(g, j, k - 1, (int)(a->e - g->ent), a->e->car.vel, tb.n, tb.r);
            hits++;
            /* 0x46b340: a car and something that is not one */
            float v2 = ta.vel[0] * ta.vel[0] + ta.vel[1] * ta.vel[1] + ta.vel[2] * ta.vel[2];
            sound(g, a->e, a->e, v2 <= 500.0f ? "vnvcs1.wav" : "vnvcs3.wav");
        }
    }
    return hits;
}
