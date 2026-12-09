/*
 * turret.c - weapons on turrets: the parts, and their turning toward the radar target (turret.h; docs/DECOMP.md
 * "Turrets" has the addresses, ASSUMPTIONS.md what is the port's own).
 *
 * Matrices are I76.EXE's: 12 floats, rows right, up, forward, then the position (an entity's +0x18 .. +0x40, the
 * position there as doubles); a point (x, y, z) of the frame is pos + x right + y up + z forward.
 */
#include "turret.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ai_combat.h"
#include "bwd2.h"
#include "game.h"
#include "i76fs.h"
#include "proj.h"
#include "radar.h"
#include "scene.h"

struct turret {
    int   ent;
    int   pitch;              /* 0x455560's [esp+0x30]: 0 for family 3 index 13 (T+0x54 == 3, T+0x50 == 13 - 10) */
    float speed;              /* T+0x6c: GDFC +0x56 */
    float hard[12];           /* W+8: the hardpoint's frame in the car (0x4863d0) */
    float base[12];           /* the GGEO's first class-63 part ("..TU") under W+8 */
    float yaw[12];            /* the "wpns" entity 0x457160 puts between base and gun */
    float gun[12];            /* the second class-63 part ("..GN") under it */
    float muzzle[12];         /* W+4 under the gun (0x486db0) */
    int   model_base, model_gun;   /* their models in the car's scene object, -1 none */
    float wear;               /* W+0xc / T+0x5c (combat.c sets it each frame: turret_wear) */
};

static const float ident[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };

/* 0x4527c0(out, a, b): a's frame placed in b's - out row i = sum a[i][j] b row j, out pos = a pos x b + b pos */
static void mul(float out[12], const float a[12], const float b[12])
{
    float o[12];
    for (int i = 0; i < 4; i++)
        for (int c = 0; c < 3; c++)
            o[i * 3 + c] = a[i * 3] * b[c] + a[i * 3 + 1] * b[3 + c] + a[i * 3 + 2] * b[6 + c] + (i == 3 ? b[9 + c] : 0.0f);
    memcpy(out, o, sizeof o);
}

/* 0x452910 for a frame whose rows are orthonormal (the transpose; see ASSUMPTIONS.md) */
static void inverse(float out[12], const float m[12])
{
    float o[12];
    for (int i = 0; i < 3; i++)
        for (int c = 0; c < 3; c++) o[i * 3 + c] = m[c * 3 + i];
    for (int c = 0; c < 3; c++) o[9 + c] = -(m[9] * m[c * 3] + m[10] * m[c * 3 + 1] + m[11] * m[c * 3 + 2]);
    memcpy(out, o, sizeof o);
}

static void record(float m[12], const uint8_t *p)
{
    for (int k = 0; k < 12; k++) m[k] = bwd2_f32(p + 8 + 4 * k);
}

/* the gun's frame in the car: gun in yaw in base in the hardpoint (0x42e6d0 up to the car) */
static void gun_in_car(const turret *t, float out[12])
{
    mul(out, t->gun, t->yaw);
    mul(out, out, t->base);
    mul(out, out, t->hard);
}

void turret_gun(const turret *t, float out[12])
{
    float g[12];
    gun_in_car(t, g);
    mul(out, t->muzzle, g);
}

void turret_angles(const turret *t, float *yaw, float *pitch)
{
    *yaw = atan2f(t->yaw[6], t->yaw[8]);
    *pitch = asinf(t->gun[7] < -1 ? -1 : t->gun[7] > 1 ? 1 : t->gun[7]);
}

static void place_models(game *g, turret *t)
{
    float m[12];
    int id = g->ent[t->ent].scene_id;
    if (id < 0) return;
    if (t->model_base >= 0) {
        mul(m, t->base, t->hard);
        scene_object_model_local(g->scn, id, t->model_base, m, m + 3, m + 6, m + 9);
    }
    if (t->model_gun >= 0) {
        gun_in_car(t, m);
        scene_object_model_local(g->scn, id, t->model_gun, m, m + 3, m + 6, m + 9);
    }
}

turret *turret_new(game *g, int ent, const char *gdf, const gdf_def *d, const float hard[12])
{
    size_t len = 0;
    uint8_t *data = i76fs_read(g->fs, gdf, &len);
    bwd2_chunk ch[16];
    if (!data) return NULL;
    int n = bwd2_chunks(data, len, ch, 16);
    const bwd2_chunk *c = n > 0 ? bwd2_find(ch, n > 16 ? 16 : n, "GGEO", 0) : NULL;
    /* GGEO: u32 parts, then 12 groups of 100-byte part records (0x486db0 -> 0x493c10 / 0x493c90): 3 detail levels for
     * each hardpoint type 1, 2, 3, 5 (type 4 builds none); a turret is type 3, groups 6 .. 8 - the port draws the
     * full detail, group 6 */
    uint32_t parts = c && c->size >= 4 ? bwd2_u32(c->data) : 0;
    if (!c || parts == 0 || parts > 16 || c->size < 4 + (size_t)parts * 12 * 100 || d->ngpof != 4) { free(data); return NULL; }
    const uint8_t *grp = c->data + 4 + (size_t)6 * parts * 100;
    /* 0x457160: down the first children from W+8, the second class-63 part and its parent, itself class 63 (the
     * GGEO's parent names stand for the links 0x493c90 makes) */
    int base = -1, gun = -1;
    char name[9], parent[9], bname[9] = "", gname[9] = "";
    for (uint32_t k = 0; k < parts && base < 0; k++) {
        const uint8_t *p = grp + k * 100;
        bwd2_objname(name, p);
        bwd2_objname(parent, p + 56);
        if (!strcmp(parent, "world") && bwd2_u32(p + 92) == 63 && strcmp(name, "null")) { base = (int)k; memcpy(bname, name, 9); }
    }
    for (uint32_t k = 0; k < parts && base >= 0 && gun < 0; k++) {
        const uint8_t *p = grp + k * 100;
        bwd2_objname(name, p);
        bwd2_objname(parent, p + 56);
        if (!strcmp(parent, bname) && bwd2_u32(p + 92) == 63) { gun = (int)k; memcpy(gname, name, 9); }
    }
    if (base < 0 || gun < 0) { free(data); return NULL; }   /* 0x455560: fewer than three class-63 entities - never turned */
    turret *t = calloc(1, sizeof *t);
    if (t) t->wear = 1.0f;
    if (!t) { free(data); return NULL; }
    t->ent = ent;
    t->pitch = !(d->family == 3 && d->index == 13);
    t->speed = d->speed;
    memcpy(t->hard, hard, sizeof t->hard);
    record(t->base, grp + base * 100);
    record(t->gun, grp + gun * 100);
    free(data);
    /* 0x486db0: the muzzle = GPOF record 2 (W+8's frame) in the gun's frame as the parts first stand */
    float chain[12], inv[12];
    mul(chain, t->gun, t->base);
    inverse(inv, chain);
    mul(t->muzzle, d->gpof[2], inv);
    /* 0x457160: the yaw entity - identity, at the gun's x and z (entity +0x40 / +0x50); the gun keeps its y */
    memcpy(t->yaw, ident, sizeof t->yaw);
    t->yaw[9] = t->gun[9];
    t->yaw[11] = t->gun[11];
    t->gun[9] = t->gun[11] = 0;
    /* the models, in the car's scene object */
    t->model_base = t->model_gun = -1;
    int id = g->ent[ent].scene_id;
    if (id >= 0) {
        t->model_base = scene_object_add_model(g->scn, id, bname, ident, ident + 3, ident + 6, ident + 9);
        t->model_gun = scene_object_add_model(g->scn, id, gname, ident, ident + 3, ident + 6, ident + 9);
        place_models(g, t);
    }
    return t;
}

void turret_free(turret *t) { free(t); }

void turret_wear(turret *t, float share) { if (t) t->wear = share; }

static float sign_of(float a) { return a == 0 ? 0.0f : a > 0 ? 1.0f : -1.0f; }

int turret_frame(game *g, turret *t, float dt, float out[12])
{
    const game_entity *e = &g->ent[t->ent];
    int target = proj_radar_target(g, t->ent), on = 0;
    float v[3];
    if (target < 0 || target >= g->nent || target == t->ent) {
        /* back to rest: (-yaw fwd.x, -gun fwd.y, yaw fwd.z) */
        v[0] = -t->yaw[6];
        v[1] = -t->gun[7];
        v[2] = t->yaw[8];
    } else {
        const game_entity *te = &g->ent[target];
        float car[12], M[12], inv[12], T[12], rel[12];
        memcpy(car, e->right, 12);
        memcpy(car + 3, e->up, 12);
        memcpy(car + 6, e->fwd, 12);
        memcpy(car + 9, e->pos, 12);
        gun_in_car(t, M);
        mul(M, M, car);                                    /* 0x42e6d0: the gun in the world */
        /* the shot's velocity: the gun's forward axis x GDF speed + the car's velocity (0x423b50, 0x4561a0) */
        float myv[3], sp, tv[3] = { 0, 0, 0 }, sv[3], tc, p[3];
        aic_motion(e, myv, &sp);
        if (te->has_car) aic_motion(te, tv, &sp);           /* 0x425be0 */
        for (int k = 0; k < 3; k++) sv[k] = M[6 + k] * t->speed + myv[k];
        tc = aic_closest(te->pos, tv, M + 9, sv);          /* 0x4139f0(target, its velocity, gun, shot) */
        if (tc < 0) tc = 0;
        else if (tc > 5.0f) tc = 5.0f;
        aic_predict(g, target, tc, p);                     /* 0x413810 */
        memcpy(T, te->right, 12);
        memcpy(T + 3, te->up, 12);
        memcpy(T + 6, te->fwd, 12);
        memcpy(T + 9, p, 12);
        inverse(inv, M);
        mul(rel, T, inv);                                  /* the target's frame in the gun's */
        /* 0x424060's record +4 (the bounding sphere's centre) through it, else its position */
        for (int k = 0; k < 3; k++)
            v[k] = te->bound_centre[0] * rel[k] + te->bound_centre[1] * rel[3 + k] + te->bound_centre[2] * rel[6 + k] + rel[9 + k];
        float l2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
        if (l2 > 0) {
            float r = (float)(1.0 / sqrt((double)l2));     /* 0x416a60 then 0x4529a0 */
            for (int k = 0; k < 3; k++) v[k] *= r;
        }
    }
    /* the frame's step: dt x (W+0xc / T+0x5c: the weapon's hit points left, 0x455560) x 1.5, x 6 for class 9 */
    float rate = dt * t->wear * (e->def->cls == 9 ? 6.0f : 1.5f);
    /* yaw */
    float h2 = v[2] * v[2] + v[0] * v[0], a = h2;
    if (h2 > 0.001f) a = atan2f(v[0], v[2]);
    float step = rate * sign_of(a);
    if ((a - step) * a < 0) step = a;
    {
        float s = sinf(step), c = cosf(step), R[12] = { c, 0, -s, 0, 1, 0, s, 0, c, 0, 0, 0 };
        mul(t->yaw, R, t->yaw);
        double n = 1.0 / sqrt((double)t->yaw[0] * t->yaw[0] + (double)t->yaw[2] * t->yaw[2]);
        if (n > 1.001) {
            t->yaw[0] = (float)(t->yaw[0] * n);
            t->yaw[2] = (float)(t->yaw[2] * n);
            t->yaw[6] = (float)(t->yaw[6] * n);
            t->yaw[8] = (float)(t->yaw[8] * n);
        }
    }
    if (t->pitch && fabs((double)a) < 1.570796298) {
        float y = v[1] < -1 ? -1 : v[1] > 1 ? 1 : v[1];   /* (asin of a rounding past 1 would be NaN: the port's clamp) */
        float pa = asinf(y);
        float ps = rate * sign_of(pa);
        if ((pa - ps) * pa < 0) ps = pa;
        float s = sinf(ps), c = cosf(ps), R[12] = { 1, 0, 0, 0, c, -s, 0, s, c, 0, 0, 0 }, m[12];
        mul(m, R, t->gun);
        if (fabs((double)m[5]) < 0.95) {
            double n = 1.0 / sqrt((double)m[7] * m[7] + (double)m[8] * m[8]);
            if (n > 1.001) {
                m[4] = (float)(m[4] * n);
                m[5] = (float)(m[5] * n);
                m[7] = (float)(m[7] * n);
                m[8] = (float)(m[8] * n);
            }
            memcpy(t->gun, m, sizeof m);
        }
        if (fabs((double)pa) < 0.0349065844 && fabs((double)a) < 0.0349065844) on = 1;
    } else if (fabs((double)a) < 0.0349065844) {
        on = 1;
    }
    place_models(g, t);
    {   /* 0x421df0: the radar is given the gun's world matrix (the yaw entity's when pitch was not tried: here the
         * gun's always) - what the radar camera (0x4210b0, not rebuilt) looks through */
        float car[12], W[12];
        memcpy(car, e->right, 12);
        memcpy(car + 3, e->up, 12);
        memcpy(car + 6, e->fwd, 12);
        memcpy(car + 9, e->pos, 12);
        gun_in_car(t, W);
        mul(W, W, car);
        radar_gun(g, t->ent, W);
    }
    turret_gun(t, out);
    return on;
}
