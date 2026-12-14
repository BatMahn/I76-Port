/* handgun.c - the driver's hand guns (handgun.h; I76.EXE 0x433e40, 0x4577c0's hand path, 0x458710 -> 0x433b70) */
#include "handgun.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "hands.h"
#include "radar.h"

/* 0x451820: R_y(a) - right (c, 0, -s), up (0, 1, 0), forward (s, 0, c); 0x451880: R_x(a) - up (0, c, s), forward
 * (0, -s, c) (0x452a70 gives sin and cos) */
static void rot_y(float a, float m[9])
{
    float s = sinf(a), c = cosf(a);
    const float r[9] = { c, 0, -s, 0, 1, 0, s, 0, c };
    memcpy(m, r, sizeof r);
}
static void rot_x(float a, float m[9])
{
    float s = sinf(a), c = cosf(a);
    const float r[9] = { 1, 0, 0, 0, c, s, 0, -s, c };
    memcpy(m, r, sizeof r);
}
/* 0x4527c0(out, a, b): a's rows through b (dash.c's m_mul) */
static void mul3(const float a[9], const float b[9], float o[9])
{
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) o[r * 3 + c] = a[r * 3] * b[c] + a[r * 3 + 1] * b[3 + c] + a[r * 3 + 2] * b[6 + c];
}

int handgun_make(const vdf_def *vdf, int k, handgun_def *out)
{
    if (!vdf || (k != 1 && k != 2) || !out) return -1;
    /* 0x433810 calls 0x433e40 only for a part of class 0x20 / 0x21 (group 0's records make the entities) */
    const unsigned hand_cls = k == 1 ? 0x20u : 0x21u, place_cls = k == 1 ? 0x2bu : 0x2cu;
    const def_part *hand = NULL, *place = NULL;
    for (int i = 0; i < vdf->geo.nparts; i++) {
        const def_part *p = &vdf->geo.part[i];   /* group 0 */
        if (p->cls == hand_cls && !hand) hand = p;
        if (p->cls == place_cls && !place) place = p;   /* 0x42e970(car, 0x2b / 0x2c): the first such child */
    }
    if (!hand) return -1;
    memset(out, 0, sizeof *out);
    if (place) {
        /* the part itself becomes the weapon's root (class 0x32), hidden (0x42e2d0(part, 1)); its matrix as built */
        memcpy(out->m, place->right, 12);
        memcpy(out->m + 3, place->up, 12);
        memcpy(out->m + 6, place->fwd, 12);
        memcpy(out->m + 9, place->pos, 12);
    } else {
        /* a new "handgn" entity under the car: R_y(angle) on the identity, then R_x(0x3db2b8c2 = 0.0872665) */
        float y[9], x[9], ident[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, t[9];
        rot_y(k == 1 ? 1.53589f : -1.93732f, y);
        mul3(y, ident, t);
        rot_x(0.0872665f, x);
        mul3(x, t, out->m);
        out->m[9] = k == 1 ? 0.41f : -0.81f;
        out->m[10] = k == 1 ? 1.14f : 1.16f;
        out->m[11] = k == 1 ? 0.05f : -0.12f;
    }
    /* the hardpoint record for 0x454c20: +0x50 the mount (group), +0x48 a, +0x4c b */
    out->mount = k == 1 ? 6 : 5;
    out->a = k == 1 ? 3 : 4;
    out->b = 6;
    /* the type record for 0x454e20 (offsets of 0x433e40's stack record -> the type table) */
    gdf_def *d = &out->d;
    snprintf(d->name, sizeof d->name, "%s", ".45 Handgun");   /* 0x4d6030 */
    d->family = 1;                 /* +0x50 -> T+0x54 */
    d->index = (uint32_t)k;        /* +0x54 -> T+0x50 */
    d->damage = 1;                 /* +0x58 -> T+0x58 */
    d->hp = 0x2d;                  /* +0x5c -> T+0x5c, W+0xc */
    d->life = 2.5f;                /* +0x60 -> T+0x60 */
    d->reload = 0;                 /* +0x64 -> T+0x64 */
    d->rate = 3.0f;                /* +0x68 -> T+0x68 */
    d->rounds = 0xfffffffu;        /* +0x6c -> T+0x74; W+0x18 = the lesser of it and +0xa8 (0xfffffff) */
    d->burst = 1;                  /* +0x70 -> T+0x70 */
    d->speed = 120.0f;             /* +0x74 -> T+0x6c */
    d->kind = 18;                  /* +0x78 -> T+0x78 */
    d->t7c = 0.2f;                 /* +0x7c -> T+0x7c: the spread (proj.c's muzzle) */
    snprintf(d->sound, sizeof d->sound, "%s", "h45ch.wav");   /* +0x88 (0x4d6024) -> W+0x2c */
    /* no muzzle .XDF: GDFC +0x66 has no counterpart here */
    /* the projectile type (0x458c50): +0 kind 18, +8 speed 120 (-> +0x34), +0xc 0 (-> +0x38), +0x10 types 4 (-> +0x60);
     * names as the port's ORDF slots: 1 / 2 the ground, 3 / 4 a car, 5 / 6 a building, 7 / 8 the rest */
    d->ord_kind = 18;
    d->ord_4 = 120.0f;
    d->ord_8 = 0;
    d->ord_damage_types = 4;
    static const char *const names[9] = { "null", "xbulg1.xdf", "wmgr2.wav", "xbulc1.xdf", "wmgr1.wav", "xbulb1.xdf",
                                          "hssr1.wav", "null", "hssr2.wav" };
    for (int i = 0; i < 9; i++) snprintf(d->ord_name[i], sizeof d->ord_name[i], "%s", names[i]);
    return 0;
}

int handgun_away(const game *g)
{
    /* 0x4577c0: 0x433c50(car, 1) and 0x433c50(car, 2) */
    const hands *hs = g->hands;
    return hands_away(hs, 1) && hands_away(hs, 2);
}

unsigned handgun_triggers(const game *g, int fire, int group5, int group6, int rounds5, int rounds6)
{
    const hands *hs = g->hands;
    unsigned bits = 0;
    /* 0x4578e9: hand 2 with group 5 (+0x260), then hand 1 with group 6 (+0x2b8); a trigger set only while held out
     * (0x433cb0) and no shot playing (0x433c10) - otherwise left as it was (the port: not pulled) */
    if (hands_out(hs, 2) && !hands_state(hs, 2) && group5 >= 0 && rounds5 > 0 && fire) bits |= 1u << group5;
    if (hands_out(hs, 1) && !hands_state(hs, 1) && group6 >= 0 && rounds6 > 0 && fire) bits |= 1u << group6;
    return bits;
}

void handgun_shot(game *g, int k)
{
    if (g->hands) hands_shot(g->hands, k, (float)g->time);   /* 0x458710 -> 0x433b70(car, T+0x50) */
}

void handgun_aim(game *g, int car, int k, const float rest[12], float m[12], float aim[2], float dt)
{
    /* fixes: 0x4333f0(W+4, target). The pick: the radar's +0x70 / +0x74 (radar.c, the player's car - the only one
     * with hand guns in the port) */
    int t = g->radar && car == g->player && (k == 1 || k == 2) ? g->radar->hand[k - 1] : -1;
    const game_entity *e = &g->ent[car];
    if (t >= 0 && t < g->nent) {
        /* M = 0x42e6d0(muzzle) with the rest matrix just put back: the root's forward row and place in the world */
        float pos[3], fw[3], a[3], d[3];
        for (int i = 0; i < 3; i++) {
            pos[i] = e->pos[i] + e->right[i] * rest[9] + e->up[i] * rest[10] + e->fwd[i] * rest[11];
            fw[i] = e->right[i] * rest[6] + e->up[i] * rest[7] + e->fwd[i] * rest[8];
        }
        /* 0x45d710: the target's point - 0x424130's (the bounding sphere's centre); the structures' ground + 0.6 never
         * applies (0x46b050 picks cars only) */
        const game_entity *o = &g->ent[t];
        for (int i = 0; i < 3; i++) {
            a[i] = o->pos[i] + o->right[i] * o->bound_centre[0] + o->up[i] * o->bound_centre[1] + o->fwd[i] * o->bound_centre[2];
            d[i] = a[i] - pos[i];
        }
        float hf = sqrtf(fw[2] * fw[2] + fw[0] * fw[0]);
        float hd = sqrtf(d[0] * d[0] + d[2] * d[2]);
        float inv = 1.0f / sqrtf(d[1] * d[1] + hd * hd);          /* 0x4529a0 */
        float sy = d[1] * inv, sh = hd * inv;
        float fy = fw[1] * (1.0f / sqrtf(fw[1] * fw[1] + hf * hf));
        float w = asinf(sy / sqrtf(sy * sy + sh * sh)) - asinf(fy); /* 0x497032 twice, fsubp */
        if (w > 0.174533f) w = 0.174533f;                          /* 0x4a5db4 */
        if (w < -0.174533f) w = -0.174533f;
        aim[0] = -w;                                               /* +0x40 */
    } else aim[0] = 0;
    /* +0x44 toward +0x40: dt x 4 (0x4a5dbc) of the difference a frame, at once when under 0.005 (0x4a5dc8) or when
     * dt x 4 is negative or over 0.95 */
    float rate = dt * 4.0f, diff = aim[0] - aim[1];
    if (rate < 0 || rate > 0.95f || fabsf(diff) < 0.005f) aim[1] = aim[0];
    else aim[1] += dt * diff * 4.0f;
    /* ent+0x18 = 0x4527c0(0x451880(+0x44), rest): the muzzle's rows R_x through the root's; its place the root's */
    float x[9];
    rot_x(aim[1], x);
    mul3(x, rest, m);
    memcpy(m + 9, rest + 9, 3 * sizeof *m);
}
