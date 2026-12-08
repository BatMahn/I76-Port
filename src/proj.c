/*
 * proj.c - the projectile kinds other than bullets, and their explosions (proj.h says what is rebuilt; docs/DECOMP.md
 * "Projectiles" has the addresses, ASSUMPTIONS.md what is not traced).
 */
#include "proj.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "flame.h"
#include "fx.h"
#include "game.h"
#include "special.h"

#define PROJ_MAX     1024
#define PROJ_PER_KIND 160          /* the type record's +0x2c (0x458c50: 0xa0): past it the oldest goes (0x458f40) */
#define MAX_XDF      48
#define MAX_CLUSTER  32
#define RAND_SCALE   3.05185e-05f  /* 0x4a6234: 1 / 32767 */
#define DEG          0.0174533f    /* 0x4a624c */

typedef struct {
    int      used, kind, shooter, target, n, damage;
    unsigned seq;
    uint16_t types;
    float    life, life0;          /* +4, +8 */
    float    m[9], pos[3];         /* the entity: rows right, up, fwd; position */
    float    lv[3];                /* +0x14: velocity in its own frame */
    float    maxspeed, pull;       /* +0x38 (ORDF +4); the type's +0x38 (ORDF +8) */
    float    travelled;            /* +0x40 */
    char     xdf[8][14];           /* ORDF names 1, 3, 5, 7: the effect on the ground, a car, a building, the rest;
                                    * [4 + k] names 2, 4, 6, 8: their sounds (0x45c950 -> 0x468640) */
} pshot;

typedef struct { int active; float p[3], timer; } bomblet;
typedef struct {                   /* 0x45e4e0's record (0x124 bytes) */
    int used, shooter, damage, count;
    uint16_t types;
    char xdf[8][14];               /* the shot's effects and their sounds */
    bomblet b[14];
} cluster;

typedef struct { char name[14]; int ok; float damage, radius; } xdf_info;

#define MAX_FLAME   16             /* 0x401290 -> 0x46ce90(16): the ring of records at 0x4dcdac */
#define FLAME_RING  20             /* 0x5771f8 / 0x5771a8: next and previous over 20 slots */
typedef struct {                   /* 0x46d160's record (0x360 bytes) */
    int      gun;                  /* +4: the gun (here: its car, entity index; -1 free) */
    const float *key;              /* the port: which of the car's guns */
    float    gm[12];               /* the gun in the car */
    int      firing;               /* +0x10 */
    int      count, head, tail;    /* +0x14, +0x18, +0x1c */
    int      mode;                 /* +0x24: kind - 9 (the picture's tables only) */
    int      damage;               /* +0x40 */
    char     xdf[14];              /* +0x38: the type's +0x80 (ORDF name 3) */
    int      has_prev;             /* +0x88 */
    float    tip[3];               /* +0x70: the last point of the last frame (+0x48's matrix position) */
    flame_pic pic;                 /* flame.c: +0x28 .. +0x34, +0x8c (the picture) */
} flame;

struct proj_sys {
    pshot    s[PROJ_MAX];
    cluster  c[MAX_CLUSTER];
    unsigned seq, rnd;
    float    dt;                   /* 0x450f30: the frame's time */
    int      nent;
    float   *oil;                  /* the vehicle record's +0x450 timer, for flag 0x80000000 */
    int     *radar;                /* 0x421ba0: each car's radar target (entity index), -1 none */
    xdf_info x[MAX_XDF];
    int      nx;
    flame    f[MAX_FLAME];
    int      fcur;                 /* 0x4dcdac */
    flame_art *fart;               /* flame.c: 0x46ce90's pictures */
    int      trace;
    proj_stats st;
    int      cam;                  /* 0x573484: the player's last shot of kinds 2 - 5, 7, 8 (its record), -1 none */
    unsigned cam_seq;
};

/* ---- small helpers ---- */

/* 0x496200: rand() as Microsoft's C runtime has it (one stream of the port's own: the original shares it) */
static int crand(proj_sys *p)
{
    p->rnd = p->rnd * 214013u + 2531011u;
    return (int)((p->rnd >> 16) & 0x7fff);
}

static float frand(proj_sys *p) { return (float)crand(p) * RAND_SCALE; }

static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float len3(const float *a) { return sqrtf(dot3(a, a)); }

static int is_null(const char *s) { return !s[0] || !strcmp(s, "null"); }
static int is_vehicle_cls(uint32_t c) { return c == 1 || c == 8 || c == 9; }      /* 0x42e570 */
static int is_structure_cls(uint32_t c) { return c == 2 || c == 3 || c == 4 || c == 11 || c == 12; }   /* 0x42e5a0 */

/* 0x4527c0(out, A, M) for rotations: out row i = sum_j A[i][j] x M row j */
static void mat_pre(const float A[9], float M[9])
{
    float o[9];
    for (int i = 0; i < 3; i++)
        for (int c = 0; c < 3; c++) o[i * 3 + c] = A[i * 3] * M[c] + A[i * 3 + 1] * M[3 + c] + A[i * 3 + 2] * M[6 + c];
    memcpy(M, o, sizeof o);
}

/* 0x451820: a turn about up by a (radians): right (c, 0, -s), up (0, 1, 0), fwd (s, 0, c) */
static void yaw(float M[9], float a)
{
    float s = sinf(a), c = cosf(a), R[9] = { c, 0, -s, 0, 1, 0, s, 0, c };
    mat_pre(R, M);
}

/* 0x451880: a turn about right: up (0, c, s), fwd (0, -s, c) */
static void pitch(float M[9], float a)
{
    float s = sinf(a), c = cosf(a), R[9] = { 1, 0, 0, 0, c, s, 0, -s, c };
    mat_pre(R, M);
}

/* 0x45acc0(ent, a, b): the turns of a and b degrees, each only when above 0 */
static void turn_ab(float M[9], float a, float b)
{
    if (a > 0) yaw(M, a * DEG);
    if (b > 0) pitch(M, b * DEG);
}

/* 0x4522e0: the frame looking along dir: right = (fz, 0, -fx) / |..| ((1, 0, 0) when fx^2 + fz^2 < 0.02), up = f x r */
static void orient(float M[9], const float dir[3])
{
    float l = len3(dir);
    if (!(l > 0)) return;                          /* (a zero direction: the original divides by it) */
    float f[3] = { dir[0] / l, dir[1] / l, dir[2] / l }, r[3];
    if (f[0] * f[0] + f[2] * f[2] < 0.02f) { r[0] = 1; r[1] = 0; r[2] = 0; }
    else {
        float k = 1.0f / sqrtf(f[0] * f[0] + f[2] * f[2]);
        r[0] = f[2] * k; r[1] = 0; r[2] = -f[0] * k;
    }
    M[0] = r[0]; M[1] = r[1]; M[2] = r[2];
    M[3] = f[1] * r[2] - f[2] * r[1];
    M[4] = f[2] * r[0] - f[0] * r[2];
    M[5] = f[0] * r[1] - f[1] * r[0];
    M[6] = f[0]; M[7] = f[1]; M[8] = f[2];
}

static void to_world(const float M[9], const float l[3], float w[3])
{
    for (int i = 0; i < 3; i++) w[i] = M[i] * l[0] + M[3 + i] * l[1] + M[6 + i] * l[2];
}

static void to_local(const float M[9], const float w[3], float l[3])
{
    for (int i = 0; i < 3; i++) l[i] = dot3(M + 3 * i, w);
}

/* 0x471730: the step under a constant acceleration */
static void motion(float p[3], float v[3], const float a[3], float dt)
{
    for (int i = 0; i < 3; i++) {
        float da = a[i] * dt;
        p[i] += (v[i] + da * 0.5f) * dt;
        v[i] += da;
    }
}

/* a car's or object's frame and the centre of its bounding sphere in the world (0x4240e0's sphere) */
static void sphere_world(const game_entity *e, float c[3])
{
    for (int k = 0; k < 3; k++)
        c[k] = e->pos[k] + e->right[k] * e->bound_centre[0] + e->up[k] * e->bound_centre[1] + e->fwd[k] * e->bound_centre[2];
}

/* 0x45d710: where a missile aims at a target - 0x424130's point (here the bounding sphere's centre), and for a
 * structure 0.6 over the ground under it */
static void aim_point(game *g, int t, float a[3])
{
    sphere_world(&g->ent[t], a);
    if (is_structure_cls(g->ent[t].def->cls)) a[1] = msn_height(g->msn, a[0], a[2]) + 0.6f;
}

/* 0x45cfd0: the path from p0 to end against the ground, in steps of 1; under it, nine halvings of the last step (a
 * point within 0.02 over the ground, or under it, ends them). Returns 1 with end the point hit */
static int ground_hit(game *g, const float p0[3], float end[3])
{
    float d[3] = { end[0] - p0[0], end[1] - p0[1], end[2] - p0[2] }, l = len3(d);
    float step[3] = { 0, 0, 0 }, p[3], q[3];
    if (l > 0)
        for (int i = 0; i < 3; i++) step[i] = d[i] / l;
    int n = (int)l + 1;                            /* ftol(|d|) + 1, the points 0 .. n */
    memcpy(p, p0, sizeof p);
    memcpy(q, p0, sizeof q);
    for (int k = 0; k <= n; k++) {
        /* (0x48e210: a point outside the map is a hit at the start - the port has no such test) */
        float h = msn_height(g->msn, p[0], p[2]);
        if (h < p[1]) {
            memcpy(q, p, sizeof q);
            for (int i = 0; i < 3; i++) p[i] += step[i];
            continue;
        }
        if (k == 0) { memcpy(end, p, sizeof p); return 1; }
        for (int it = 0; it <= 8; it++) {
            float m[3] = { q[0] + (p[0] - q[0]) * 0.5f, q[1] + (p[1] - q[1]) * 0.5f, q[2] + (p[2] - q[2]) * 0.5f };
            float hm = msn_height(g->msn, m[0], m[2]);
            if (m[1] - hm < 0.02f) { memcpy(end, m, sizeof m); return 1; }
            memcpy(q, m, sizeof q);
        }
        memcpy(end, p, sizeof p);
        return 1;
    }
    return 0;
}

/* ---- explosions ---- */

/* the .XDF's XDFC: +0x1c damage, +0x20 radius (0x493210 -> 0x453f50: the effect table's +0x14, +0x18) */
static const xdf_info *xdf_get(game *g, proj_sys *p, const char *name)
{
    for (int i = 0; i < p->nx; i++)
        if (!strcmp(p->x[i].name, name)) return &p->x[i];
    if (p->nx >= MAX_XDF) return NULL;
    xdf_info *x = &p->x[p->nx++];
    memset(x, 0, sizeof *x);
    snprintf(x->name, sizeof x->name, "%s", name);
    char file[24];
    size_t len = 0;
    snprintf(file, sizeof file, "%s%s", name, strchr(name, '.') ? "" : ".xdf");
    uint8_t *d = i76fs_read(g->fs, file, &len);
    if (d) {
        bwd2_chunk ch[8];
        int nc = bwd2_chunks(d, len, ch, 8);
        const bwd2_chunk *c = nc > 0 ? bwd2_find(ch, nc > 8 ? 8 : nc, "XDFC", 0) : NULL;
        if (c && c->size >= 0x24) {
            x->ok = 1;
            x->damage = bwd2_f32(c->data + 0x1c);
            x->radius = bwd2_f32(c->data + 0x20);
        }
        free(d);
    }
    return x;
}

/* 0x4540d0 -> 0x46a3e0: an effect at p; with damage, every car whose bounding circle (x, z) reaches the radius takes
 * the damage whole, as type 2 (0x4543a0); the point given is its sphere's edge toward the blast, the normal from it */
static void explode(game *g, proj_sys *p, const char *name, int attacker, const float at[3])
{
    if (is_null(name)) return;
    fx_spawn_xdf(g, name, at);                     /* fx.c: 0x4540d0's picture */
    const xdf_info *x = xdf_get(g, p, name);
    p->st.explosions++;
    if (!x || !x->ok || x->damage == 0) return;
    if (p->trace) printf("  [%6.2f] explosion %s at %.1f %.1f %.1f: %g within %g\n", g->time, name, at[0], at[1], at[2], x->damage, x->radius);
    for (int i = 0; i < g->nent; i++) {
        game_entity *e = &g->ent[i];
        /* the lists 0x46b1e0 walks: the moving objects (cars) and the fixed ones; structures as a whole are not
         * damaged by the port (their own record is not rebuilt) */
        if (!e->solid || e->scene_id < 0 || !e->has_car) continue;
        float c[3];
        sphere_world(e, c);
        float dx = c[0] - at[0], dz = c[2] - at[2], rr = x->radius + e->bound_radius;   /* 0x46b190 */
        if (dx * dx + dz * dz > rr * rr) continue;
        float d[3] = { c[0] - at[0], c[1] - at[1], c[2] - at[2] }, n[3], u[3], pt[3], v[3] = { 0, 0, 0 };
        if (d[0] * d[0] < 1e-8f && d[1] * d[1] < 1e-8f && d[2] * d[2] < 1e-8f) { n[0] = 0; n[1] = 0; n[2] = 1; }
        else {
            float k = 1.0f / len3(d);
            for (int j = 0; j < 3; j++) n[j] = -d[j] * k;
        }
        for (int j = 0; j < 3; j++) { u[j] = -n[j]; pt[j] = u[j] * e->bound_radius; }
        dmg_info D;
        memset(&D, 0, sizeof D);
        D.attacker = attacker;
        D.types = 2;
        D.amount[1] = (int32_t)x->damage;          /* ftol */
        p->st.area_hits++;
        p->st.area_damage += D.amount[1];
        combat_damage(g, i, &D, attacker, v, n, pt);
    }
}

/* fx.c's way in: 0x4540d0 for a wreck or a structure (attacker -1: 0x4543a0 leaves the record's +0 at 0) */
void proj_explode(game *g, const char *xdf, int attacker, const float at[3])
{
    proj_sys *p = combat_proj(g);
    if (p) explode(g, p, xdf, attacker, at);
}

static void hit_effect(game *g, proj_sys *p, char xdf[8][14], int attacker, const float at[3], int cls);

/* 0x4609d0's hit (kinds 1, 6, 18, combat.c): 0x45c950 two units back along the step from `from` to `at` */
void proj_bullet_hit(game *g, const gdf_def *d, int attacker, const float from[3], const float at[3], int cls)
{
    proj_sys *p = combat_proj(g);
    if (!p) return;
    char x[8][14];
    for (int k = 0; k < 4; k++) snprintf(x[k], sizeof x[k], "%s", d->ord_name[1 + 2 * k]);
    for (int k = 0; k < 4; k++) snprintf(x[4 + k], sizeof x[k], "%s", d->ord_name[2 + 2 * k]);
    float u[3] = { at[0] - from[0], at[1] - from[1], at[2] - from[2] }, l = len3(u), e[3];
    for (int i = 0; i < 3; i++) e[i] = l > 0 ? at[i] - u[i] / l * 2.0f : at[i];
    hit_effect(g, p, x, attacker, e, cls);
}

/* 0x45c950: the type's effect for what was hit (class -1: the ground) */
static void hit_effect(game *g, proj_sys *p, char xdf[8][14], int attacker, const float at[3], int cls)
{
    /* by class - 1: the byte table 0x45cb50 (0 1 2 3 7 7 7 4 4 7 5 6) into the jumps 0x45cb30 (+0x80, +0x98, +0xb0,
     * +0x80, +0x80, +0xb0, +0x98, none): 1 / 4 / 8 / 9 the car's, 2 / 12 the building's, 3 / 11 the rest's */
    static const signed char slot[12] = { 1, 2, 3, 1, -1, -1, -1, 1, 1, -1, 3, 2 };
    int k = cls == -1 ? 0 : cls >= 1 && cls <= 12 ? slot[cls - 1] : -1;
    if (k >= 0) explode(g, p, xdf[k], attacker, at);
    /* 0x468640(the sound, the effect's object): only when 0x4540d0 made one (its name is not "null"); loud, left there */
    if (k >= 0 && !is_null(xdf[k]) && !is_null(xdf[4 + k])) sfx_play_at(g, xdf[4 + k], at);
}

/* ---- the cars ---- */

/* 0x42d3e0: oil under a car - +0x450 = 2 s and flags 0x80000400 (0x475d00 then takes the grip away) */
static void oil_car(game *g, proj_sys *p, int ent)
{
    if (!g->ent[ent].has_car || g->ent[ent].def->cls != 1) return;
    p->oil[ent] = 2.0f;
    g->ent[ent].car.flags |= 0x80000400u;
}

void proj_car_timer(game *g, int ent, unsigned flags, float t)
{
    proj_sys *p = combat_proj(g);
    if (!p || ent < 0 || ent >= g->nent || ent >= p->nent || !g->ent[ent].has_car) return;
    p->oil[ent] = t;
    g->ent[ent].car.flags |= flags | 0x80000000u;
}

/* 0x475db0 -> 0x476020: a mine or blox under a car throws it: the spin of the corner it went off at (table 0x4a66b8)
 * x a, the velocity x c when faster than 2, 4b up (at most 20) */
static void throw_car(game *g, int ent, const float at[3], float a, float b, float c)
{
    static const float spin[4][3] = { { 0.392699f, 0, 0.19635f }, { 0.392699f, 0, -0.19635f },
                                       { -0.392699f, 0, 0.19635f }, { -0.392699f, 0, -0.19635f } };
    game_entity *e = &g->ent[ent];
    dyn_car *car = &e->car;
    float d[3] = { at[0] - e->pos[0], at[1] - e->pos[1], at[2] - e->pos[2] };
    float x = dot3(d, e->right), z = dot3(d, e->fwd);
    int q = x > 0 ? (z > 0 ? 1 : 3) : (z > 0 ? 0 : 2);
    for (int i = 0; i < 3; i++) car->angvel[i] = spin[q][i] * a;
    if (car->speed > 2) for (int i = 0; i < 3; i++) car->vel[i] *= c;
    car->vel[1] += b * 4.0f;
    if (car->vel[1] > 20) car->vel[1] = 20;
    car->speed = len3(car->vel);
    car->inv_speed = car->speed > 0.0001f ? 1.0f / car->speed : 1e30f;
    car->flags |= 4;
}

/* ---- set-up ---- */

proj_sys *proj_new(game *g)
{
    proj_sys *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->rnd = 1;                                    /* the C runtime's seed */
    p->nent = g->nent;
    p->oil = calloc((size_t)g->nent + 1, sizeof *p->oil);
    p->radar = malloc(((size_t)g->nent + 1) * sizeof *p->radar);
    if (!p->oil || !p->radar) { free(p->oil); free(p->radar); free(p); return NULL; }
    for (int i = 0; i <= g->nent; i++) p->radar[i] = -1;
    for (int i = 0; i < MAX_FLAME; i++) p->f[i].gun = -1;
    p->dt = 1.0f / 30;
    p->cam = -1;
    p->fart = flame_art_load(g->fs);               /* 0x401290 -> 0x46ce90 */
    return p;
}

void proj_free(proj_sys *p)
{
    if (!p) return;
    free(p->oil);
    free(p->radar);
    flame_art_free(p->fart);
    free(p);
}

/* ---- firing ---- */

/* the gun in the world: its frame (rows) and position, from its matrix in the car */
static void gun_frame(const game_entity *e, const float gm[12], float M[9], float pos[3])
{
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) M[r * 3 + c] = e->right[c] * gm[r * 3] + e->up[c] * gm[r * 3 + 1] + e->fwd[c] * gm[r * 3 + 2];
    for (int c = 0; c < 3; c++) pos[c] = e->pos[c] + e->right[c] * gm[9] + e->up[c] * gm[10] + e->fwd[c] * gm[11];
}

/* 0x45ac50 then a step along the projectile's own axis */
static void nudge(const float M[9], float pos[3], float k)
{
    float l = len3(M + 6);
    if (!(l > 0)) return;
    for (int i = 0; i < 3; i++) pos[i] += M[6 + i] / l * k;
}

/* 0x46add0: a lock holds while the two headings are within acos 0.84 of each other (or of opposite ones) */
static int lock_holds(const float fwd[3], const game_entity *t) { return fabsf(dot3(fwd, t->fwd)) > 0.84f; }

/* 0x45d420 -> 0x46ae70: the nearest moving object (car) other than the shooter within 650 (its reach: here its
 * position) that is ahead within acos(sqrt(0.883022)) = 20 degrees of the heading and that a lock would hold for */
static int seek(game *g, const float pos[3], const float fwd[3], int shooter)
{
    double best = 422500.0;                        /* 650^2 */
    int found = -1;
    for (int i = 0; i < g->nent; i++) {
        const game_entity *e = &g->ent[i];
        if (i == shooter || !e->has_car || !e->solid || e->scene_id < 0) continue;
        float r[3] = { pos[0] - e->pos[0], pos[1] - e->pos[1], pos[2] - e->pos[2] };
        if (dot3(r, r) > 422500.0f) continue;
        if (!lock_holds(fwd, e)) continue;
        float c[3], v[3];
        sphere_world(e, c);
        for (int k = 0; k < 3; k++) v[k] = c[k] - pos[k];
        float dt = dot3(fwd, v);
        if (dt < 0) continue;
        double vv = (double)dot3(v, v);
        if (!(vv * 0.883022 < (double)dt * dt)) continue;
        if (!(best > vv)) continue;
        best = vv;
        found = i;
    }
    return found;
}

/* 0x45d350: the projectile's frame turned to look at its target from where it is */
static void aim_at(game *g, pshot *s, int t)
{
    float a[3], d[3];
    aim_point(g, t, a);
    for (int i = 0; i < 3; i++) d[i] = a[i] - s->pos[i];
    orient(s->m, d);
}

/* 0x459e40 (by kind) and the start of 0x458f40 */
static void muzzle(game *g, proj_sys *p, int ent, const float gm[12], const gdf_def *d, float M[9], float pos[3])
{
    const game_entity *e = &g->ent[ent];
    float sp = d->t7c;                             /* GDFC +0x62: the spread, degrees */
    gun_frame(e, gm, M, pos);
    float a = frand(p) * (sp * 2.0f) - sp;
    float b = frand(p) * (sp * 2.0f) - sp;
    float c = frand(p) * 0.6f;
    switch (d->kind) {
    case 1: case 4: case 5: case 6: case 7: case 14: case 15: case 16: case 18: case 19:
        /* only when both draws are above 0: the turn of a, of b - spread (never above 0), and c along */
        if (a > 0 && b > 0) {
            if (a > 0) yaw(M, a * DEG);
            if (b - sp > 0) pitch(M, (b - sp) * DEG);
            nudge(M, pos, c);
        }
        break;
    case 2: case 8:
        turn_ab(M, a, b - sp);
        nudge(M, pos, frand(p) * 0.75f - 0.375f);
        break;
    case 3:
        nudge(M, pos, c);
        nudge(M, pos, frand(p) * 0.2f - 0.1f);
        break;
    case 12: case 17: {
        /* droppers: a step of speed x dt x 0.2 out, a turn, a random step of up to car speed x dt + 1.5, then on the
         * ground (0x477290: the ground's height + 0.0001; the frame laid on the ground's normal, 0x452170, is not
         * rebuilt) */
        float a2 = frand(p) * (sp * 2.0f) - sp;
        nudge(M, pos, d->speed * p->dt * 0.2f);
        turn_ab(M, a2, 0);
        float k = (e->has_car ? e->car.speed : 0) * p->dt + 1.5f;
        nudge(M, pos, k * frand(p));
        pos[1] = msn_height(g->msn, pos[0], pos[2]) + 0.0001f;
        break;
    }
    default:
        break;
    }
}

void proj_muzzle(game *g, int ent, const float gm[12], const gdf_def *d, float t, float M[9], float pos[3])
{
    proj_sys *p = combat_proj(g);
    if (!p) return;
    muzzle(g, p, ent, gm, d, M, pos);
    for (int i = 0; i < 3; i++) (void)crand(p);    /* 0x458f40: the three random tumble rates (+0x2c) */
    /* the car has moved through the whole frame: back by its velocity over the part still to come (0x42a740) */
    if (g->ent[ent].has_car)
        for (int i = 0; i < 3; i++) pos[i] -= g->ent[ent].car.vel[i] * t;
}

static void proj_update(game *g, proj_sys *p, pshot *s, float dt);

/* ---- the flame stream (kinds 9 - 11) ---- */

/* 0x46d090(gun, mode, damage, name): the gun's record (0x46d160 takes the next of the ring for a gun without one,
 * whatever it held, for modes 0 - 2), then one segment more - while under 19 and the ring has room - and firing */
static void flame_shot(game *g, proj_sys *p, int ent, const float gm[12], int mode, int damage, const char *xdf)
{
    flame *f = NULL;
    for (int i = 0; i < MAX_FLAME && !f; i++)
        if (p->f[i].gun == ent && p->f[i].key == gm) f = &p->f[i];
    if (!f) {
        if (mode >= 3) return;
        f = &p->f[p->fcur];
        p->fcur = (p->fcur + 1) % MAX_FLAME;
        memset(f, 0, sizeof *f);
        f->gun = ent;
        f->key = gm;
        memcpy(f->gm, gm, sizeof f->gm);
        f->mode = mode;
        f->count = 1;                              /* +0x14 = 1, +0x18 = +0x1c = 0 */
        f->damage = damage;
        flame_pic_reset(&f->pic);                  /* 0x46d160: +0x28 .. +0x34 = 0 */
        snprintf(f->xdf, sizeof f->xdf, "%s", xdf);
        (void)g;
    }
    if (f->count < 19 && f->head != (f->tail + 1) % FLAME_RING) {
        f->tail = (f->tail + 1) % FLAME_RING;
        f->count++;
    }
    f->firing = 1;
}

/* 0x46d300, once a frame before the stream is laid: a record whose gun did not fire loses two segments (the tail
 * goes back), and goes when none is left; every firing flag is then cleared */
static void flame_shrink(proj_sys *p)
{
    for (int i = 0; i < MAX_FLAME; i++) {
        flame *f = &p->f[i];
        if (f->gun < 0) continue;
        if (!f->firing) {
            for (int k = 0; k < 2 && f->head != f->tail; k++) {
                f->tail = (f->tail + FLAME_RING - 1) % FLAME_RING;
                f->count--;
            }
            if (f->head == f->tail) { f->gun = -1; f->count = 0; continue; }   /* 0x46df40 */
        }
        f->firing = 0;
    }
}

/* 0x46a6d0(a, r = 1, b, record): every object but the attacker whose bounding sphere (0x4240e0) comes within 1 of a
 * and whose shape (0x476610) the path from a along a - b (over one step: to 2a - b) enters is burnt by the record
 * (0x45db40, the point in its frame); 1 if anything was */
static int flame_hits(game *g, proj_sys *p, const float a[3], const float b[3], const dmg_info *D)
{
    float v[3] = { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
    int any = 0;
    for (int i = 0; i < g->nent; i++) {
        const game_entity *e = &g->ent[i];
        if (i == D->attacker || !e->solid || e->scene_id < 0) continue;
        float c[3];
        sphere_world(e, c);
        float d[3] = { a[0] - c[0], a[1] - c[1], a[2] - c[2] }, rr = e->bound_radius + 1.0f;
        if (!(rr * rr > dot3(d, d))) continue;
        float when, lp[3];
        int part;
        if (!combat_sweep(g, i, a, v, 1.0f, &when, lp, &part)) continue;
        /* the point in the hit object's frame (0x452910 / 0x452740): lp is already that for a car; for a structure
         * it is the part's (the port has no frame for the part's entity) */
        combat_hurt(g, i, part, D, lp);
        p->st.flame_hits++;
        p->st.flame_damage += D->amount[2];
        if (p->trace)
            printf("  [%6.2f] flame of %s burns %s for %d (point %.2f %.2f %.2f)\n", g->time, g->ent[D->attacker].def->name, e->def->name,
                   D->amount[2], a[0], a[1], a[2]);
        any = 1;
    }
    return any;
}

/* 0x46d3d0's first half, for each record with a gun and segments: the stream laid from the muzzle and its tests */
static void flame_frame(game *g, proj_sys *p)
{
    int live = 0, segs = 0;
    for (int i = 0; i < MAX_FLAME; i++) {
        flame *f = &p->f[i];
        if (f->gun < 0) continue;
        const game_entity *car = &g->ent[f->gun];
        /* a gun or car on its way out frees the record (0x46df40) */
        if (car->dead) { f->gun = -1; continue; }
        if (f->head == f->tail) continue;
        live++;
        float M[9], P[3], B[3] = { 0, 0, 0 }, tip[3];
        gun_frame(car, f->gm, M, P);
        const float *F = M + 6;
        float dt = p->dt, tstep = dt / (float)f->count, t = 0;
        int n = f->count, l = 0, exploded = 0;
        dmg_info D;
        memset(&D, 0, sizeof D);
        D.attacker = f->gun;                       /* +0x12c: the car (+8) */
        D.types = 4;
        D.amount[2] = (int32_t)((double)f->damage * dt);   /* fild qword x frame time, ftol */
        if (D.amount[2] == 0) D.amount[2] = 1;
        memcpy(tip, f->tip, sizeof tip);
        flame_pic_begin(&f->pic, n);               /* flame.c: the cross-sections, slot l - 1 (the head is 0) */
        do {
            flame_pic_point(&f->pic, (f->head + l) % FLAME_RING, M, P, exploded);
            l++;
            float vy = t * t * -9.8f * 0.65f + F[1], V[3] = { F[0], vy, F[2] }, A[3];
            t += tstep;
            memcpy(A, P, sizeof A);
            if (l == 1) memcpy(B, P, sizeof B);
            else {
                int hit = flame_hits(g, p, A, B, &D);
                if (f->has_prev) {
                    if (!exploded && !hit) {
                        float k = (float)l / ((float)n + 1.0f);
                        k = k * k * dt * 0.85f;
                        float a[3] = { F[0] + P[0], vy + P[1], F[2] + P[2] };
                        for (int j = 0; j < 3; j++) V[j] += (tip[j] - a[j]) * k;
                    } else {
                        flame_pic_meet(&f->pic, n, (f->head + l - 1) % FLAME_RING);
                        V[0] = F[0] * 0.125f;
                        V[1] = 0.01f;
                        V[2] = F[2] * 0.125f;
                        explode(g, p, f->xdf, f->gun, P);
                        exploded = 1;
                    }
                }
            }
            for (int j = 0; j < 3; j++) P[j] += V[j];
        } while (n > l);
        segs += l;
        memcpy(f->tip, P, sizeof f->tip);          /* +0x48 <- the gun's matrix with the last point as position */
        f->has_prev = 1;
        flame_pic_end(&f->pic, f->head, f->tail, f->mode);
    }
    p->st.flames = live;
    p->st.flame_segments = segs;
}

/* fx.c's overlay: every stream's picture (flame.c) */
void proj_flame_draw(game *g, swr_target *t, const swr_camera *c)
{
    proj_sys *p = combat_proj(g);
    if (!p || !p->fart || !g->scn) return;
    for (int i = 0; i < MAX_FLAME; i++)
        if (p->f[i].gun >= 0 && p->f[i].head != p->f[i].tail) flame_pic_draw(&p->f[i].pic, p->fart, t, c, scene_palette(g->scn));
}

void proj_fire(game *g, int ent, const float gm[12], const gdf_def *d, int n, float t)
{
    proj_sys *p = combat_proj(g);
    if (!p || n <= 0) return;
    p->st.fired += n;
    int kind = (int)d->kind;
    /* kinds 9 - 11: the flame stream, a call of 0x46d090 for each shot; 13: nothing */
    if (kind >= 9 && kind <= 11) {
        for (int k = 0; k < n; k++) flame_shot(g, p, ent, gm, kind - 9, (int)d->damage, d->ord_name[3]);
        return;
    }
    if (kind == 13 || kind < 1 || kind > 19) return;
    /* the target 0x458710 gives the shot: kind 3 seeks one from the gun (0x45d420), kind 8 the radar's (0x421ba0) */
    int target = -1;
    float gM[9], gpos[3];
    gun_frame(&g->ent[ent], gm, gM, gpos);
    if (kind == 3) target = seek(g, gpos, gM + 6, ent);
    else if (kind == 8) target = p->radar[ent];
    /* a free record; past 160 of the kind the oldest goes */
    int live = 0, oldest = -1, freei = -1;
    for (int i = 0; i < PROJ_MAX; i++) {
        if (!p->s[i].used) { if (freei < 0) freei = i; continue; }
        if (p->s[i].kind != kind) continue;
        live++;
        if (oldest < 0 || p->s[i].seq < p->s[oldest].seq) oldest = i;
    }
    if (live >= PROJ_PER_KIND && oldest >= 0) { p->s[oldest].used = 0; freei = oldest; }
    if (freei < 0) return;
    pshot *s = &p->s[freei];
    memset(s, 0, sizeof *s);
    s->used = 1;
    s->seq = ++p->seq;
    s->kind = kind;
    s->shooter = ent;
    s->target = target;
    s->n = n;
    s->damage = (int)d->damage;
    s->types = (uint16_t)d->ord_damage_types;
    s->maxspeed = d->ord_4;
    s->pull = d->ord_8;
    for (int k = 0; k < 4; k++) snprintf(s->xdf[k], sizeof s->xdf[k], "%s", d->ord_name[1 + 2 * k]);
    for (int k = 0; k < 4; k++) snprintf(s->xdf[4 + k], sizeof s->xdf[k], "%s", d->ord_name[2 + 2 * k]);
    muzzle(g, p, ent, gm, d, s->m, s->pos);
    if (kind == 3 && target >= 0) aim_at(g, s, target);
    for (int i = 0; i < 3; i++) (void)crand(p);    /* the tumble rates */
    if (g->ent[ent].has_car)
        for (int i = 0; i < 3; i++) s->pos[i] -= g->ent[ent].car.vel[i] * t;
    /* 0x458f40 -> 0x45c8e0: the shot a PRESET_VIEW_5 camera follows (0x406d40), for a shooter with entity flag 0x10 */
    if ((kind == 2 || kind == 3 || kind == 4 || kind == 5 || kind == 7 || kind == 8) && ent == g->player) { p->cam = freei; p->cam_seq = s->seq; }
    s->life = s->life0 = d->life != 0 ? d->life : 5.0f;
    s->lv[2] = (kind == 14 || kind == 15 || kind == 16 || kind == 19) ? 5.0f : d->speed;
    if (p->trace)
        printf("  [%6.2f] %s fires %s (kind %d) at %.2f %.2f %.2f heading %.3f %.3f %.3f%s%s\n", g->time, g->ent[ent].def->name, d->name, kind,
               s->pos[0], s->pos[1], s->pos[2], s->m[6], s->m[7], s->m[8], target >= 0 ? " target " : "", target >= 0 ? g->ent[target].def->name : "");
    /* the rest of the frame at once */
    if (t > 0) {
        s->life -= t;
        if (s->life < 0) { s->used = 0; p->st.expired++; }
        else proj_update(g, p, s, t);
    }
}

float proj_drop_gap(game *g, int ent, float gap)
{
    /* 0x458340: below 20, the gap grows toward 1 s as the car slows: 1 + (gap - 1) x 0.05 x speed */
    float speed = g->ent[ent].has_car ? g->ent[ent].car.speed : 0;
    if (speed < 20) gap = -(1.0f - gap) * 0.05f * speed + 1.0f;
    return gap;
}

void proj_set_radar_target(game *g, int ent, int target)
{
    proj_sys *p = combat_proj(g);
    if (p && ent >= 0 && ent < p->nent) p->radar[ent] = target;
}

int proj_radar_target(const game *g, int ent)
{
    const proj_sys *p = g->combat ? combat_proj((game *)g) : NULL;
    return p && ent >= 0 && ent < p->nent ? p->radar[ent] : -1;
}

/* ---- the updates ---- */

/* the speed toward ORDF +4: by (max - v) x k when 0 <= h <= 0.95 and the gap is 0.005 or more, else at once */
static void speed_toward(pshot *s, float h, float k)
{
    if (h >= 0 && h <= 0.95f && fabsf(s->maxspeed - s->lv[2]) >= 0.005f) s->lv[2] += (s->maxspeed - s->lv[2]) * k;
    else s->lv[2] = s->maxspeed;
}

/* the hit tests of 0x45f8b0 / 0x460f40 / 0x460480 / 0x45fce0 / 0x461340: each of the record's shots against the
 * objects (the shooter passed over for the first 70), the ground if nothing; any: 1 if any test hit (else the last) */
static int flight_hits(game *g, pshot *s, float end[3], float dt, int any, int *hit, int *cls)
{
    int r = 0;
    *hit = -1;
    *cls = -1;
    for (int k = 0; k < s->n; k++) {
        int ignore = s->travelled > 70.0f ? -1 : s->shooter, h, c;
        int got = combat_probe(g, s->kind, s->shooter, s->damage, s->types, s->pos, end, dt, ignore, &h, &c);
        if (got) { *hit = h; *cls = c; }
        r = any ? (r | got) : got;
    }
    if (!r && ground_hit(g, s->pos, end)) { r = 2; *hit = -1; *cls = -1; }
    return r;
}

static void bomblets(game *g, proj_sys *p, const pshot *s);

/* 2 (0x45f8b0), 4 / 7 (0x460f40), 5 (0x461340), 8 (0x45fce0), 3 (0x460480). Returns 0 when the projectile is gone */
static int fly(game *g, proj_sys *p, pshot *s, float dt)
{
    float start[3], end[3], w[3], d[3], acc[3] = { 0, s->pull * -9.8f, 0 };
    memcpy(start, s->pos, sizeof start);
    memcpy(end, s->pos, sizeof end);
    if (s->kind == 8 && s->target >= 0) {
        /* 0x421e30 / 0x42d340: a target gone (here: a dead car) is let go */
        const game_entity *t = &g->ent[s->target];
        if (t->dead || (t->has_car && (t->car.flags & 0x20)) || special_jammed(g, s->target)) s->target = -1;
    }
    if (s->kind == 8 && s->target >= 0) {
        /* toward the target by at most 0.75 x sin(error), and no more than 3, 15 or 20 degrees' sine a frame
         * below 15, from 15 to 150 and beyond 150 flown */
        float a[3], u[3];
        aim_point(g, s->target, a);
        for (int i = 0; i < 3; i++) u[i] = a[i] - s->pos[i];
        float l = len3(u);
        if (l > 0) {
            for (int i = 0; i < 3; i++) u[i] /= l;
            const float *f = s->m + 6;
            if (dot3(u, f) < 0.998f) {
                float ax[3] = { f[1] * u[2] - f[2] * u[1], f[2] * u[0] - f[0] * u[2], f[0] * u[1] - f[1] * u[0] };
                float sn = len3(ax), turn = sn * 0.75f, tr = s->travelled;
                if (tr < 15 && turn > 0.0523359f) turn = 0.0523359f;
                if (tr >= 15 && tr < 150 && turn > 0.258819f) turn = 0.258819f;
                if (tr > 150 && turn > 0.34202f) turn = 0.34202f;
                if (sn > 0) {
                    /* 0x451e40 -> 0x451bb0: the turn of -turn about the axis, as a quaternion's matrix; 0x4527c0
                     * puts it before the frame (so the axis, found in the world, is applied in the missile's frame) */
                    float h = -turn * 0.5f, qs = sinf(h), x = ax[0] / sn * qs, y = ax[1] / sn * qs, z = ax[2] / sn * qs, q = cosf(h);
                    float R[9] = { 1 - 2 * (y * y + z * z), 2 * (x * y - z * q), 2 * (x * z + y * q),
                                   2 * (x * y + z * q), 1 - 2 * (x * x + z * z), 2 * (y * z - x * q),
                                   2 * (x * z - y * q), 2 * (y * z + x * q), 1 - 2 * (x * x + y * y) };
                    mat_pre(R, s->m);
                }
            }
        }
    }
    switch (s->kind) {
    case 2: speed_toward(s, p->dt * 0.5f, p->dt * 0.5f); break;   /* 0x450f30's time, halved */
    case 3: speed_toward(s, p->dt, p->dt); break;
    default: speed_toward(s, dt, dt); break;
    }
    to_world(s->m, s->lv, w);
    if (s->kind == 3) for (int i = 0; i < 3; i++) end[i] += w[i] * dt;   /* no pull */
    else motion(end, w, acc, dt);
    to_local(s->m, w, s->lv);
    if (s->kind == 8) {
        /* 0x48e210 / 0x491f00: kept 0.5 over the ground (outside the map it would be gone) */
        float gy = msn_height(g->msn, end[0], end[2]) + 0.5f;
        if (gy > end[1]) end[1] = gy;
    }
    int hit, cls, r = flight_hits(g, s, end, dt, s->kind == 2 || s->kind == 4 || s->kind == 7 || s->kind == 5, &hit, &cls);
    for (int i = 0; i < 3; i++) d[i] = end[i] - start[i];
    s->travelled += len3(d);
    if (!r) {
        memcpy(s->pos, end, sizeof end);
        if (s->kind == 3) {
            if (s->target >= 0 && lock_holds(s->m + 6, &g->ent[s->target])) aim_at(g, s, s->target);
            else {
                s->target = seek(g, s->pos, s->m + 6, s->shooter);
                if (s->target >= 0) aim_at(g, s, s->target);
                else if (len3(d) > 0.01f) orient(s->m, d);
            }
        } else orient(s->m, d);
        return 1;
    }
    /* hit: turned along the last step (kind 3: its velocity) when it is longer than 0.01, stopped, the effect */
    const float *dir = s->kind == 3 ? w : d;
    if (len3(dir) > 0.01f) orient(s->m, dir);
    memcpy(s->pos, end, sizeof end);
    memset(s->lv, 0, sizeof s->lv);
    if (r == 2) p->st.ground++;
    else p->st.hits++;
    if (p->trace)
        printf("  [%6.2f] kind %d %s at %.2f %.2f %.2f after %.1f flown, %.2f s%s%s\n", g->time, s->kind, r == 2 ? "hits the ground" : "hits",
               end[0], end[1], end[2], s->travelled, s->life0 - s->life, hit >= 0 ? " - " : "", hit >= 0 ? g->ent[hit].def->name : "");
    hit_effect(g, p, s->xdf, s->shooter, end, cls);
    if (s->kind == 5) bomblets(g, p, s);
    return 0;
}

/* 12 (0x45f100), 17 (0x45f260): on the ground for its life, a probe 1 up each frame for each of its shots (the shooter passed over for the
 * first 2 s); oil makes a car slide. Never gone by a hit */
static int lie(game *g, proj_sys *p, pshot *s, float dt)
{
    float age = s->life0 - s->life;
    for (int k = 0; k < s->n; k++) {
        /* to 1 over it (the point is put back after each test: the effect goes where the oil lies) */
        float pt[3] = { s->pos[0], s->pos[1] + 1.0f, s->pos[2] };
        int hit, cls, ignore = age > 2.0f ? -1 : s->shooter;
        if (!combat_probe(g, s->kind, s->shooter, s->damage, s->types, s->pos, pt, dt, ignore, &hit, &cls)) continue;
        p->st.hits++;
        if (s->kind == 12 && hit >= 0 && is_vehicle_cls(g->ent[hit].def->cls)) oil_car(g, p, hit);
        hit_effect(g, p, s->xdf, s->shooter, s->pos, cls);
    }
    return 1;
}

/* 14 - 16, 19 (0x45e720): dropped things. Below a speed of 1 they lie on the ground; otherwise they fly under the
 * type's pull - the ground contact and bounce of 0x45f390 is not rebuilt: reaching the ground they stop on it. Then
 * the same probe as the oil's; a hit ends them, and a car is thrown (mines 1, 2, 0.75; blox 0.5, 0.5, 0.5) */
static int drop(game *g, proj_sys *p, pshot *s, float dt)
{
    float start[3], end[3], w[3], acc[3] = { 0, s->pull * -9.8f, 0 };
    memcpy(start, s->pos, sizeof start);
    memcpy(end, s->pos, sizeof end);
    if (len3(s->lv) < 1.0f) end[1] = msn_height(g->msn, end[0], end[2]);
    else {
        to_world(s->m, s->lv, w);
        motion(end, w, acc, dt);
        to_local(s->m, w, s->lv);
        if (ground_hit(g, start, end)) {
            end[1] = msn_height(g->msn, end[0], end[2]);
            memset(s->lv, 0, sizeof s->lv);
        }
    }
    float d[3] = { end[0] - start[0], end[1] - start[1], end[2] - start[2] };
    s->travelled += len3(d);
    memcpy(s->pos, end, sizeof end);
    float age = s->life0 - s->life, *base = s->pos;
    int any = 0, hit = -1, cls = -1;
    for (int k = 0; k < s->n; k++) {
        float pt[3] = { base[0], base[1] + 1.0f, base[2] };
        int h, c, ignore = age > 2.0f ? -1 : s->shooter;
        if (combat_probe(g, s->kind, s->shooter, s->damage, s->types, s->pos, pt, dt, ignore, &h, &c)) { any = 1; hit = h; cls = c; }
    }
    if (!any) return 1;
    p->st.hits++;
    if (p->trace)
        printf("  [%6.2f] kind %d under %s at %.2f %.2f %.2f, %.1f s after the drop\n", g->time, s->kind, hit >= 0 ? g->ent[hit].def->name : "?",
               base[0], base[1], base[2], age);
    hit_effect(g, p, s->xdf, s->shooter, base, cls);
    if (hit >= 0 && cls == 1) {
        if (s->kind == 15) throw_car(g, hit, base, 1.0f, 2.0f, 0.75f);
        else if (s->kind == 16) throw_car(g, hit, base, 0.5f, 0.5f, 0.5f);
    }
    return 0;
}

/* 0x45e4e0: where the cluster bomb lands, ftol(rand x 4) + 8 bomblets within 10 in x and z, on the ground, each going
 * off after up to 1.8 s (the record has one slot more, which never goes off: the record is freed first) */
static void bomblets(game *g, proj_sys *p, const pshot *s)
{
    cluster *c = NULL;
    for (int i = 0; i < MAX_CLUSTER && !c; i++)
        if (!p->c[i].used) c = &p->c[i];
    if (!c) return;
    memset(c, 0, sizeof *c);
    c->used = 1;
    c->shooter = s->shooter;
    c->damage = s->damage;
    c->types = s->types;
    memcpy(c->xdf, s->xdf, sizeof c->xdf);
    c->count = (int)(frand(p) * 4.0f) + 8;
    for (int i = 0; i < 14; i++) {
        bomblet *b = &c->b[i];
        if (c->count < i) continue;
        float x = s->pos[0] + frand(p) * 20.0f - 10.0f;
        float z = s->pos[2] + frand(p) * 20.0f - 10.0f;
        b->p[0] = x;
        b->p[2] = z;
        b->p[1] = msn_height(g->msn, x, z);
        b->timer = frand(p) * 1.8f;
        b->active = 1;
    }
}

/* 0x45e620: each bomblet whose time has run out probes where it lies and goes off */
static void cluster_tick(game *g, proj_sys *p)
{
    for (int i = 0; i < MAX_CLUSTER; i++) {
        cluster *c = &p->c[i];
        if (!c->used) continue;
        for (int k = 0; k < 14; k++) {
            bomblet *b = &c->b[k];
            if (!b->active) continue;
            if (!(0 > b->timer)) { b->timer -= p->dt; continue; }
            float pt[3];
            int hit, cls;
            memcpy(pt, b->p, sizeof pt);
            if (combat_probe(g, 5, c->shooter, c->damage, c->types, b->p, pt, p->dt, -1, &hit, &cls)) p->st.hits++;
            hit_effect(g, p, c->xdf, c->shooter, pt, cls);
            c->count--;
            b->active = 0;
        }
        if (c->count == 0) c->used = 0;
    }
}

/* 0x459b50 for proj.c's kinds; clears the record when the projectile is gone */
static void proj_update(game *g, proj_sys *p, pshot *s, float dt)
{
    int alive;
    switch (s->kind) {
    case 2: case 3: case 4: case 5: case 7: case 8: alive = fly(g, p, s, dt); break;
    case 12: case 17: alive = lie(g, p, s, dt); break;
    case 14: case 15: case 16: case 19: alive = drop(g, p, s, dt); break;
    default: alive = 1; break;
    }
    if (!alive) s->used = 0;
}

void proj_begin(game *g, float dt)
{
    proj_sys *p = combat_proj(g);
    if (!p) return;
    p->dt = dt;
    /* 0x42b830: the +0x450 timer of the cars with flag 0x80000000 (oil); when it runs out the flag goes, and unless
     * the flags call for something else (8, 0x8000), 0x400 with 0x800, 0x8000 and 8 */
    for (int i = 0; i < g->nent && i < p->nent; i++) {
        dyn_car *c = &g->ent[i].car;
        if (!g->ent[i].has_car || !(c->flags & 0x80000000u)) continue;
        p->oil[i] -= dt;
        if (p->oil[i] > 0) continue;
        p->oil[i] = 0;
        uint32_t f = c->flags & 0x7fffffffu, m = f & 0x8c08u;
        c->flags = (m == 8 || m == 0x8000) ? f : (f & 0xffff73f7u);
    }
}

void proj_tick(game *g, float dt)
{
    proj_sys *p = combat_proj(g);
    if (!p) return;
    /* 0x4597a0: the bomblets, then every projectile lives dt less and moves while it has life left */
    cluster_tick(g, p);
    int live = 0;
    for (int i = 0; i < PROJ_MAX; i++) {
        pshot *s = &p->s[i];
        if (!s->used) continue;
        s->life -= dt;
        if (s->life < 0) {
            s->used = 0;
            p->st.expired++;
            if (p->trace && s->kind != 12 && s->kind != 17)
                printf("  [%6.2f] kind %d expires at %.2f %.2f %.2f after %.1f flown\n", g->time, s->kind, s->pos[0], s->pos[1], s->pos[2], s->travelled);
            continue;
        }
        proj_update(g, p, s, dt);
        live += s->used;
    }
    p->st.live = live;
    /* the stream is laid in the frame's drawing (0x407550: 0x46d300, then 0x46d3d0), after the frame's shots */
    flame_shrink(p);
    flame_frame(g, p);
}

/* ---- the harness ---- */

void proj_get_stats(const game *g, proj_stats *out)
{
    proj_sys *p = g->combat ? combat_proj((game *)g) : NULL;
    if (p) *out = p->st;
    else memset(out, 0, sizeof *out);
}

void proj_trace(game *g, int on)
{
    proj_sys *p = combat_proj(g);
    if (p) p->trace = on;
}

int proj_camera_shot(const game *g)
{
    /* 0x45c910; the record's end clears it (0x459b50 -> 0x45c8f0): here the record no longer holds that shot */
    const proj_sys *p = g->combat ? combat_proj((game *)g) : NULL;
    if (!p || p->cam < 0 || p->cam >= PROJ_MAX || !p->s[p->cam].used || p->s[p->cam].seq != p->cam_seq) return -1;
    return (int)(p->cam_seq & 0x7fffffff);
}

int proj_shot_frame(const game *g, int shot, float m[12])
{
    const proj_sys *p = g->combat ? combat_proj((game *)g) : NULL;
    if (!p || shot < 0) return -1;
    for (int i = 0; i < PROJ_MAX; i++) {
        const pshot *s = &p->s[i];
        if (!s->used || (int)(s->seq & 0x7fffffff) != shot) continue;
        memcpy(m, s->m, 9 * sizeof *m);
        memcpy(m + 9, s->pos, 3 * sizeof *m);
        return 0;
    }
    return -1;
}

int proj_get(const game *g, int k, int *kind, float pos[3], float *travelled, float *age)
{
    proj_sys *p = g->combat ? combat_proj((game *)g) : NULL;
    if (!p) return -1;
    for (int i = 0; i < PROJ_MAX; i++) {
        if (!p->s[i].used) continue;
        if (k-- > 0) continue;
        *kind = p->s[i].kind;
        memcpy(pos, p->s[i].pos, 3 * sizeof *pos);
        *travelled = p->s[i].travelled;
        *age = p->s[i].life0 - p->s[i].life;
        return 0;
    }
    return -1;
}
