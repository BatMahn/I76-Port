/*
 * heli.c - helicopters (object class 9): their record, flight, death, the drivers' class-9 controls and the rotors'
 * texture animation. heli.h says what each part was read from; addresses are I76.EXE's.
 */
#include "heli.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ai_combat.h"
#include "debris.h"
#include "fx.h"
#include "game.h"
#include "tex.h"

#define ROTOR_FRAMES 16

/* the class-9 record, vehicle +0x508 (0x431390: 0x18 bytes) */
typedef struct {
    int   on;            /* the port: this entity is a helicopter with a record */
    int   hp, hp_max;    /* +0, +4 */
    float inv;           /* +8: 1 / 600, set at creation and never again (0x431390) */
    float thr, steer;    /* +0xc, +0x10: the controls as the rotors follow them */
    float height;        /* +0x14: the height kept over the ground */
} hrec;

/* a texture animation record (0x47eac0: +0 next, +4 interval, +8 count, +0xc frame, +0x14 mode 0) on one model */
typedef struct {
    int    ent, k;
    char   from[14];
    char   names[ROTOR_FRAMES][9];
    int    count, frame;
    float  interval;
    double next;
} rotor;

struct heli_sys {
    int    n;
    hrec  *r;
    rotor *rot;
    int    nrot, cap;
};

static void ground(game *g, float x, float y, float z, float *h)
{
    /* 0x477290(x, y, z, &h, 0): structure surfaces, else the terrain */
    dyn_world w;
    game_dyn_world(g, &w);
    w.ground(w.user, x, y, z, h, NULL);
}

static hrec *rec_of(const game *g, int ent)
{
    heli_sys *h = g->heli;
    if (!h || ent < 0 || ent >= h->n || !h->r[ent].on) return NULL;
    return &h->r[ent];
}

static void sync(game *g, int ent)
{
    game_entity *e = &g->ent[ent];
    const dyn_car *c = &e->car;
    for (int i = 0; i < 3; i++) {
        e->pos[i] = (float)c->pos[i];
        e->right[i] = c->right[i];
        e->up[i] = c->up[i];
        e->fwd[i] = c->fwd[i];
    }
    e->yaw = atan2f(c->fwd[0], c->fwd[2]);
    if (e->scene_id >= 0) scene_move(g->scn, e->scene_id, e->right, e->up, e->fwd, e->pos);
}

/* ---- the rotors: TMT animations started by the texture loader (0x47bb20 -> 0x47eac0) ---- */

static void rotor_scan(game *g, heli_sys *h, int ent)
{
    const game_entity *e = &g->ent[ent];
    int models = scene_object_models(g->scn, e->scene_id);
    for (int k = 0; k < models; k++) {
        scene_part pt;
        if (scene_object_piece(g->scn, e->scene_id, k, &pt) || !pt.geo) continue;
        for (int f = 0; f < pt.geo->nface; f++) {
            const char *t = pt.geo->face[f].texture;
            int seen = 0;
            if (!t[0]) continue;
            for (int q = 0; q < h->nrot; q++)
                if (h->rot[q].ent == ent && h->rot[q].k == k && !strcmp(h->rot[q].from, t)) seen = 1;
            if (seen) continue;
            char file[24];
            size_t len = 0;
            snprintf(file, sizeof file, "%s.tmt", t);
            uint8_t *d = i76fs_read(g->fs, file, &len);
            if (!d) continue;
            /* 0x47ca60: header +0x14 dimensions, +0x18 .. their sizes, +0x28 rate, +0x2c flags; the count handed to
             * the animation is the last dimension's size (record +0x20) */
            if (len >= 0x30) {
                int32_t dims, flags, last = 0;
                float rate;
                memcpy(&dims, d + 0x14, 4);
                memcpy(&flags, d + 0x2c, 4);
                memcpy(&rate, d + 0x28, 4);
                if (dims >= 1 && dims <= 4) memcpy(&last, d + 0x14 + 4 * dims, 4);
                /* bit 0: animated; bit 1: 0x47eac0 (cycling) - bit 0 alone (0x47eb50, once, then 0x47cf90) is not
                 * on any helicopter's model and is left alone */
                if ((flags & 3) == 3 && rate > 0 && last > 1) {
                    if (h->nrot == h->cap) {
                        int cap = h->cap ? h->cap * 2 : 8;
                        rotor *nr = realloc(h->rot, (size_t)cap * sizeof *nr);
                        if (!nr) { free(d); return; }
                        h->rot = nr;
                        h->cap = cap;
                    }
                    rotor *r = &h->rot[h->nrot];
                    memset(r, 0, sizeof *r);
                    int nn = tex_tmt(d, len, r->names, ROTOR_FRAMES);
                    if (nn > 0) {
                        r->ent = ent;
                        r->k = k;
                        snprintf(r->from, sizeof r->from, "%s", t);
                        r->count = last < nn ? last : nn;
                        r->interval = 1.0f / rate;
                        r->next = g->time + r->interval;
                        r->frame = 0;
                        for (int q = 0; q < r->count; q++)
                            for (char *c = r->names[q]; *c; c++) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
                        scene_part_swap(g->scn, e->scene_id, k, r->from, r->names[0]);
                        h->nrot++;
                    }
                }
            }
            free(d);
        }
    }
}

static void rotor_tick(game *g)
{
    heli_sys *h = g->heli;
    for (int q = 0; q < h->nrot; q++) {
        rotor *r = &h->rot[q];
        int moved = 0;
        if (g->ent[r->ent].dead) continue;
        /* 0x47ec60: while now is past next: next += interval, frame + 1 (mode 0 wraps) */
        while (g->time > r->next) {
            r->next += r->interval;
            if (++r->frame >= r->count) r->frame = 0;
            moved = 1;
        }
        if (moved) scene_part_swap(g->scn, g->ent[r->ent].scene_id, r->k, r->from, r->names[r->frame]);
    }
}

/* ---- set-up ---- */

heli_sys *heli_new(game *g)
{
    heli_sys *h = calloc(1, sizeof *h);
    if (!h) return NULL;
    h->n = g->nent;
    h->r = calloc((size_t)g->nent + 1, sizeof *h->r);
    if (!h->r) { free(h); return NULL; }
    g->heli = h;
    for (int i = 0; i < g->nent; i++) {
        game_entity *e = &g->ent[i];
        if (e->def->cls != 9 || !e->has_car) continue;
        hrec *r = &h->r[i];
        dyn_car *c = &e->car;
        int armour[4] = { 600, 600, 600, 600 }, chassis[4];
        r->on = 1;
        /* 0x431390: +0 = +4 = 600, +8 = 1 / 600, the rest 0; vehicle flags 0x81 */
        r->hp = r->hp_max = 600;
        r->inv = 1.0f / 600.0f;
        c->flags = 0x81;
        c->heli = 1;
        /* 0x4313f0: +0 = +4 = the vehicle's +0x138 (the front armour, 0x4852a0) */
        if (!combat_vehicle(g, i, armour, chassis)) r->hp = r->hp_max = armour[0];
        /* no lower than the terrain under it (0x491f00) */
        float t = msn_height(g->msn, (float)c->pos[0], (float)c->pos[2]);
        if (t > c->pos[1]) c->pos[1] = t;
        memset(c->vel, 0, sizeof c->vel);
        memset(c->angvel, 0, sizeof c->angvel);
        c->speed = 0;
        sync(g, i);
        if (e->scene_id >= 0) rotor_scan(g, h, i);
    }
    return h;
}

void heli_free(heli_sys *h)
{
    if (!h) return;
    free(h->r);
    free(h->rot);
    free(h);
}

void heli_set_height(game *g, int ent, float height)
{
    /* 0x4328f0 */
    hrec *r = rec_of(g, ent);
    if (!r) return;
    r->height = height;
    if (height > 0) g->ent[ent].car.flags &= ~0x80u;
}

double heli_health(const game *g, int ent)
{
    /* 0x40aae0, class 9 (0x40aea1) */
    const hrec *r = rec_of(g, ent);
    if (!r || r->hp_max < 1) return 100.0;
    return (double)((float)r->hp * r->inv * 100.0f);
}

int heli_info(const game *g, int ent, int *hp, float *height, float *gnd)
{
    const hrec *r = rec_of(g, ent);
    if (!r) return 0;
    const dyn_car *c = &g->ent[ent].car;
    *hp = r->hp;
    *height = r->height;
    *gnd = msn_height(g->msn, (float)c->pos[0], (float)c->pos[2]);
    return 1;
}

/* the start of the fall: hit points 0, flag 0x10, the spin, and "x1_bldx1" at it (0x4314c6 .. 0x431567, 0x431cbf ..
 * 0x431d4e) */
static void start_dying(game *g, int ent, hrec *r)
{
    game_entity *e = &g->ent[ent];
    dyn_car *c = &e->car;
    r->hp = 0;
    c->flags |= 0x10;
    c->angvel[0] = 0.2f;
    c->angvel[1] = 0;
    c->angvel[2] = -0.5f;
    fx_explode_key(g, "x1_bldx1", e->pos);
    char line[64];
    snprintf(line, sizeof line, "hit: %s (helicopter) going down", e->def->name);
    game_log(g, line);
}

void heli_damage(game *g, int ent, const dmg_info *D)
{
    /* 0x431c60: each counted type in turn; one bigger than the hit points left starts the fall */
    hrec *r = rec_of(g, ent);
    if (!r || !D) return;
    if (g->ent[ent].car.flags & 0x30) return;
    for (int k = 0; k < 4; k++) {
        if (!(D->types & (1u << k))) continue;
        if (D->amount[k] > r->hp) { start_dying(g, ent, r); return; }
        r->hp -= D->amount[k];
    }
}

/* ---- the flight (0x431de0) ---- */

/* 0x471d40: the rows turned by w x dt - rotZ(c) x (rotX(a) x rotY(b)), each angle -rate x dt (as wreck.c's) */
static void turn(float m[9], const float w[3], float dt)
{
    float a = -(w[0] * dt), b = -(w[1] * dt), gm = -(w[2] * dt);
    float sa = sinf(a), ca = cosf(a), sb = sinf(b), cb = cosf(b), sg = sinf(gm), cg = cosf(gm);
    const float ry[3][3] = { { cb, 0, -sb }, { 0, 1, 0 }, { sb, 0, cb } };
    const float rx[3][3] = { { 1, 0, 0 }, { 0, ca, sa }, { 0, -sa, ca } };
    const float rz[3][3] = { { cg, sg, 0 }, { -sg, cg, 0 }, { 0, 0, 1 } };
    float t[3][3], r[3][3], o[9];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) t[i][k] = rx[i][0] * ry[0][k] + rx[i][1] * ry[1][k] + rx[i][2] * ry[2][k];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) r[i][k] = rz[i][0] * t[0][k] + rz[i][1] * t[1][k] + rz[i][2] * t[2][k];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) o[i * 3 + k] = r[i][0] * m[k] + r[i][1] * m[3 + k] + r[i][2] * m[6 + k];
    memcpy(m, o, sizeof o);
}

/* 0x452170(up, forward): right = unit(up x forward), up as given, forward = right x up */
static void frame_from(float m[9], const float u[3], const float f[3])
{
    float r[3] = { u[1] * f[2] - u[2] * f[1], u[2] * f[0] - u[0] * f[2], u[0] * f[1] - u[1] * f[0] };
    float l = (float)(1.0 / sqrt((double)(r[0] * r[0] + r[1] * r[1] + r[2] * r[2])));   /* 0x4529a0 */
    for (int i = 0; i < 3; i++) r[i] *= l;
    m[0] = r[0]; m[1] = r[1]; m[2] = r[2];
    m[3] = u[0]; m[4] = u[1]; m[5] = u[2];
    m[6] = r[1] * u[2] - r[2] * u[1];
    m[7] = r[2] * u[0] - r[0] * u[2];
    m[8] = r[0] * u[1] - r[1] * u[0];
}

static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

/* the rotors following a control (0x4321ab .. 0x432251) */
static float follow(float now, float want, float dt)
{
    if (dt < 0 || dt > 0.95f) return want;
    float d = want - now;
    if (fabs((double)d) < 0.005) return want;
    return d * dt + now;
}

static void fly(game *g, int ent, hrec *rc, float dt)
{
    game_entity *e = &g->ent[ent];
    dyn_car *c = &e->car;
    const int player = ent == g->player;               /* 0x42e620 */
    uint32_t flags = c->flags;
    float P[3] = { (float)c->pos[0], (float)c->pos[1], (float)c->pos[2] };
    float V[3], A[3], W[3] = { 0, 0, 0 }, M[9], s = c->speed;
    memcpy(V, c->vel, sizeof V);
    memcpy(A, c->vel, sizeof A);
    memcpy(M, c->right, sizeof c->right);
    memcpy(M + 3, c->up, sizeof c->up);
    memcpy(M + 6, c->fwd, sizeof c->fwd);
    /* the nose and the right axis laid level (0x431e9a .. 0x431f46; the right axis' y is never set and never read) */
    float F[3] = { c->fwd[0], 0, c->fwd[2] }, R[3] = { c->right[0], 0, c->right[2] };
    float l = (float)(1.0 / sqrt((double)(F[2] * F[2] + F[0] * F[0])));
    for (int i = 0; i < 3; i++) F[i] *= l;
    l = (float)(1.0 / sqrt((double)(R[2] * R[2] + R[0] * R[0])));
    R[0] *= l;
    R[2] *= l;
    if (flags & 0x10) {
        /* falling (0x431f89 .. 0x43217a) */
        float T[3], G;
        memcpy(T, c->vel, sizeof T);
        memcpy(A, P, sizeof A);
        /* 0x4719a0(A, T, -9.8, dt) */
        A[0] += T[0] * dt;
        A[2] += T[2] * dt;
        A[1] += (T[1] + 0.5f * (-9.8f * dt)) * dt;
        T[1] += -9.8f * dt;
        ground(g, A[0], A[1], A[2], &G);
        if (!(G + 0.5f < A[1])) { A[1] = G; T[1] = 0; }
        memcpy(V, T, sizeof V);
        turn(M, c->angvel, dt);                        /* 0x471d40 */
        memcpy(P, A, sizeof P);
        ground(g, P[0], P[1], P[2], &G);
        if (P[1] == G) flags |= 0x20;
    } else if (!(flags & 0x80)) {
        float thr, st, Wv[3];
        if (P[1] < 10.0f) {
            rc->thr = 0;
            rc->steer = 0;
        } else {
            rc->thr = follow(rc->thr, c->throttle, dt);
            rc->steer = follow(rc->steer, c->steer, dt);
        }
        thr = rc->thr * 20.2f;
        st = rc->steer * -20.2f;
        if (thr > 0 || player) {
            /* 0x4323a7: thrust along the level nose, the sideways push along the level right axis */
            Wv[0] = F[0] * thr + R[0] * st;
            Wv[1] = F[1] * thr;
            Wv[2] = F[2] * thr + R[2] * st;
        } else if (-thr < s) {
            Wv[0] = A[0] / s * thr + R[0] * st;
            Wv[1] = A[1] / s * thr;
            Wv[2] = A[2] / s * thr + R[2] * st;
        } else if (s > 1.0f) {
            Wv[0] = R[0] * st - A[0];
            Wv[1] = -A[1];
            Wv[2] = R[2] * st - A[2];
        } else if (s > 0) {
            Wv[0] = -A[0];
            Wv[1] = -A[1];
            Wv[2] = -A[2];
        } else {
            s = 0;
            A[0] = A[1] = A[2] = 0;
            Wv[0] = Wv[1] = Wv[2] = 0;
        }
        memcpy(W, Wv, sizeof W);
        if (s > 1.0f)
            for (int i = 0; i < 3; i++) W[i] += A[i] * s * -0.00155f;    /* 0x4a5d58 */
        memcpy(V, A, sizeof V);
        /* 0x471730(P, V, W, dt) */
        for (int i = 0; i < 3; i++) {
            float a = W[i] * dt;
            P[i] += (a * 0.5f + V[i]) * dt;
            V[i] += a;
        }
        if (!player && rc->thr < 0 && dot3(V, A) < 0) {
            memset(V, 0, sizeof V);
            memset(W, 0, sizeof W);
        }
        float G1, G2, Y;
        ground(g, P[0], P[1], P[2], &G1);
        if (P[1] < G1) {
            memset(V, 0, sizeof V);
            memset(W, 0, sizeof W);
            flags |= 0x20;
        }
        /* the height: over the ground here or 2 s ahead, whichever is higher */
        ground(g, V[0] * 2.0f + P[0], V[1] * 2.0f + P[1], V[2] * 2.0f + P[2], &G2);
        Y = rc->height + (G2 > G1 ? G2 : G1);
        float k = dt * 0.5f;
        if (k < 0 || k > 0.95f || fabs((double)(Y - P[1])) < 0.005) P[1] = Y;
        else P[1] = (Y - P[1]) * dt * 0.5f + P[1];
    }
    if (!(flags & 0x10)) {
        /* 0x4326d4: no spin; up along the push and gravity, the nose along the way it goes */
        float U[3] = { W[0], W[1] + 19.6f, W[2] };
        float l2 = (float)(1.0 / sqrt((double)(U[2] * U[2] + U[1] * U[1] + U[0] * U[0])));
        for (int i = 0; i < 3; i++) U[i] *= l2;
        memset(c->angvel, 0, sizeof c->angvel);
        if (!(s < 1.0f) && dot3(F, V) > 0) frame_from(M, U, V);
        else frame_from(M, U, F);
    }
    memcpy(c->vel, V, sizeof V);
    c->speed = sqrtf(V[1] * V[1] + V[2] * V[2] + V[0] * V[0]);
    for (int i = 0; i < 3; i++) c->pos[i] = P[i];
    c->flags = flags;
    memcpy(c->right, M, sizeof c->right);
    memcpy(c->up, M + 3, sizeof c->up);
    memcpy(c->fwd, M + 6, sizeof c->fwd);
}

/* the end (0x4315e6 .. 0x431833) */
static void died(game *g, int ent)
{
    game_entity *e = &g->ent[ent];
    e->solid = 0;                                      /* 0x4286c0, 0x42b7d0 -> 0x423eb0: out of the collisions */
    fx_explode_key(g, "x1_bldx1", e->pos);             /* 0x4540d0 at the matrix's place (0x432a70) */
    fx_explode_key(g, "x1_bldx1", e->pos);             /* and at the entity's */
    e->dead = 1;                                       /* 0x42e2d0(ent, 0x201): dead, and not drawn */
    for (int k = 0; k < 10; k++)                       /* 0x45c780: still, 15 s */
        debris_chunk(g, aic_rand(g) % 2 ? "chunk1" : "chunk2", e->pos, (const float[3]){ 0, 0, 0 }, 15.0f);
    sfx_event(g, SFX_EXPLODE, ent);                    /* 0x4683c0(7) */
    sfx_event(g, SFX_ENGINE_OFF, ent);                 /* 0x42b7d0 -> 0x4763b0 */
    if (e->scene_id >= 0) scene_remove(g->scn, e->scene_id);   /* 0x41f4b0: the entity goes */
    char line[64];
    snprintf(line, sizeof line, "destroyed: %s (helicopter)", e->def->name);
    game_log(g, line);
}

void heli_tick(game *g, float dt)
{
    heli_sys *h = g->heli;
    if (!h) return;
    for (int i = 0; i < h->n; i++) {
        hrec *r = &h->r[i];
        if (!r->on) continue;
        game_entity *e = &g->ent[i];
        dyn_car *c = &e->car;
        /* 0x4314a0: a contact kept by 0x42a7a0 (anything that ran into it) starts the fall */
        if (c->contact.valid && !(c->flags & 0x30)) start_dying(g, i, r);
        if (c->flags & 0x20) continue;
        if ((c->flags & 0x80) && c->throttle > 0.0001f) {
            r->height = 20.0f;
            c->flags &= ~0x80u;
        }
        fly(g, i, r, dt);
        sync(g, i);
        if (c->flags & 0x20) died(g, i);
    }
    rotor_tick(g);
}

/* ---- the drivers' controls ---- */

void heli_speed(game *g, int ent, float want)
{
    /* 0x409cc0, class 9 */
    game_entity *e = &g->ent[ent];
    float vel[3], speed;
    aic_motion(e, vel, &speed);                        /* 0x425be0 */
    float drag = speed * speed * 0.00155f;
    float thr = ((want - speed) * (1.0f / g->ai.dt) * 0.15f + drag) * 0.0495049f;
    if (thr < -1.0f) thr = -0.999f;
    else if (thr > 1.0f) thr = 0.999f;
    e->car.throttle = thr;
}

void heli_steer(game *g, int ent, float heading)
{
    /* 0x40a130 -> 0x409fe0 */
    game_entity *e = &g->ent[ent];
    dyn_car *c = &e->car;
    float dt = g->ai.dt, a, b, x;
    const float tau = 6.28318531f;
    if (heading > 3.14159265f) heading -= tau;
    else if (heading < -3.14159265f) heading += tau;
    float cur = aic_heading(e);                        /* 0x42e3f0 -> 0x422020 */
    float d = heading - cur;
    if (cur < heading) { a = d; b = d - tau; }
    else { b = d; a = d + tau; }
    x = fabsf(b) < fabsf(a) ? b : a;
    float err = -x * 0.15f;
    c->steer = sinf(err) * ((c->throttle * dt * 20.2f + c->speed) * dt) / (dt * dt * 20.2f);
    if (c->steer < -1.0f) c->steer = -0.999f;
    else if (c->steer > 1.0f) c->steer = 0.999f;
}

int heli_route(game *g, int ent, const fsm_path *path)
{
    /* 0x41d4f1: no search - one node, the path's point itself */
    game_entity *e = &g->ent[ent];
    ai_car *a = e->ai;
    a->reached = 0;
    a->node = 0;
    a->nnodes = 1;
    a->route[0].x = path->pts[a->point * 3];
    a->route[0].z = path->pts[a->point * 3 + 2];
    a->route[0].road = 0;
    return 0;
}
