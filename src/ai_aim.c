/*
 * ai_aim.c - the mortar, guided-rocket and flame aim tests of 0x413b10 and the computer's radar targets (0x420170);
 * ai_aim.h says what each does, docs/DECOMP.md "The aim tests by family" has the addresses. Addresses are I76.EXE's.
 */
#include "ai_aim.h"

#include <math.h>

#include "ai_combat.h"
#include "proj.h"
#include "special.h"

static long yes_count[8];
int aia_radars = 1;   /* aiclear2: on, as the original runs it (i76sim -noradars turns it off) */

long aia_yes(int family) { return family >= 0 && family < 8 ? yes_count[family] : 0; }

static int yes(int family) { yes_count[family & 7]++; return 1; }

void aia_centre(const game *g, int ti, float out[3])
{
    const game_entity *t = &g->ent[ti];
    for (int k = 0; k < 3; k++)
        out[k] = t->pos[k] + t->right[k] * t->bound_centre[0] + t->up[k] * t->bound_centre[1] + t->fwd[k] * t->bound_centre[2];
}

/* x87 compares of the original read through the float's bits: a "negative" bit pattern (sign set, not -0) */
static int negative(float f) { return f < 0.0f; }

int aia_mortar(game *g, int ei, int ti, float skill_d, const combat_gun *gun)
{
    const game_entity *e = &g->ent[ei], *t = &g->ent[ti];
    float tv[3], tspeed, p[3];
    if (gun->index == 3) {
        /* 0x413b64: the ezk mortar - a roll on the skill, then a shot at 500 along the nose (or the tail) */
        int r = aic_rand(g) % 1000;
        r += aic_rand(g) % 1000;
        if (skill_d * 3500.0f < (float)r) return 0;
        float dir[3], sv[3];
        float along = gun->fwd[0] * e->fwd[0] + gun->fwd[1] * e->fwd[1] + gun->fwd[2] * e->fwd[2];
        for (int k = 0; k < 3; k++) dir[k] = along > 0 ? e->fwd[k] : -e->fwd[k];
        for (int k = 0; k < 3; k++) sv[k] = dir[k] * 500.0f;
        aic_motion(t, tv, &tspeed);
        float tc = aic_closest(e->pos, sv, t->pos, tv);   /* (shooter - target).(tv - sv) / |tv - sv|^2, 1e7 if < 0.01 */
        if (negative(tc) || tc > 0.2f) return 0;
        aic_predict(g, ti, tc, p);
        float dx = p[0] - (sv[0] * tc + e->pos[0]), dz = p[2] - (sv[2] * tc + e->pos[2]);
        return dx * dx + dz * dz < 400.0f ? yes(3) : 0;
    }
    float k, reach, lim;
    switch (gun->index) {
    case 0: k = 0.3f; reach = 80.0f; lim = 400.0f; break;     /* HE mortar */
    case 1: k = 0.25f; reach = 80.0f; lim = 400.0f; break;    /* WP mortar */
    case 2: k = 0.4f; reach = 80.0f; lim = 150.0f; break;     /* cluster bomb */
    default: return 0;      /* "Unknown mortar type" (0x4a9380): the original goes on with k, reach, lim unset */
    }
    float myv[3], myspeed;
    aic_predict(g, ti, k, p);
    aic_motion(e, myv, &myspeed);
    float dx = p[0] - (reach * gun->fwd[0] + myv[0] * k + e->pos[0]);
    float dz = p[2] - (myv[2] * k + reach * gun->fwd[2] + e->pos[2]);
    return dx * dx + dz * dz < lim ? yes(3) : 0;
}

int aia_guided(game *g, int ei, int ti, float skill_d, const combat_gun *gun)
{
    /* 0x413fd7 */
    const game_entity *t = &g->ent[ti];
    int r = aic_rand(g) % 5000;
    if (skill_d * skill_d * 1000.0f < (float)r) return 0;
    float c[3], d[3];
    aia_centre(g, ti, c);
    for (int k = 0; k < 3; k++) d[k] = c[k] - gun->pos[k];
    float l2 = d[1] * d[1] + d[2] * d[2] + d[0] * d[0];
    if (l2 > 62500.0f) return 0;
    if (l2 > -0.0001f && l2 < 0.0001f) return 0;
    float inv = 1.0f / sqrtf(l2);                              /* 0x4529a0 */
    float dot = d[0] * inv * gun->fwd[0] + d[1] * inv * gun->fwd[1] + d[2] * inv * gun->fwd[2];
    int near = l2 < 625.0f;
    if (!(dot >= (near ? 0.95f : 0.85f))) return 0;
    if (gun->index == 1 || gun->index == 11) {
        /* a heat seeker: the target's nose along the gun's axis, either way */
        float n = fabsf(t->fwd[0] * gun->fwd[0] + t->fwd[1] * gun->fwd[1] + t->fwd[2] * gun->fwd[2]);
        if (!(n > (near ? 0.7 : 0.75))) return 0;
    }
    return aic_line_clear(g, ei, ti) ? yes(4) : 0;
}

int aia_flame(game *g, int ei, int ti, const combat_gun *gun)
{
    /* 0x414288 */
    const game_entity *e = &g->ent[ei], *t = &g->ent[ti];
    double dx = (double)e->pos[0] - t->pos[0], dy = (double)e->pos[1] - t->pos[1], dz = (double)e->pos[2] - t->pos[2];
    float l2 = (float)(dx * dx + dy * dy + dz * dz);
    if (l2 > 400.0f) return 0;
    float c[3], d[3];
    aia_centre(g, ti, c);
    for (int k = 0; k < 3; k++) d[k] = c[k] - gun->pos[k];
    if (l2 > -0.0001f && l2 < 0.0001f) return yes(5);
    float inv = 1.0f / sqrtf(l2);                              /* of the car-to-car distance, as the original has it */
    float dot = d[0] * inv * gun->fwd[0] + d[1] * inv * gun->fwd[1] + d[2] * inv * gun->fwd[2];
    return dot > 0.6f ? yes(5) : 0;
}

void aia_radar_tick(game *g)
{
    /* 0x420170 for every car with a radar (a class-34 part: game_entity.has_radar) but the player's (no player: nothing) */
    if (g->player < 0 || !aia_radars) return;
    int jam = special_jammed(g, g->player);
    for (int i = 0; i < g->nent; i++) {
        const game_entity *e = &g->ent[i];
        if (i == g->player || !e->has_car) continue;
        if (!e->has_radar) { proj_set_radar_target(g, i, -1); continue; }   /* aiclear2: no radar entity: 0x421ba0 -> 0 */
        int target = -1;
        if (e->def->cls == 8) {
            if (!e->dead && !jam) target = g->player;
        } else if (!jam && e->ai && e->ai->depth >= 0) {
            target = e->ai->target;                            /* +0xa9b4 */
        }
        if (target == i) target = -1;
        proj_set_radar_target(g, i, target);
    }
}
