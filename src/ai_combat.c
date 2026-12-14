/*
 * ai_combat.c - the computer's drivers in a fight (ai_combat.h says what is rebuilt; docs/DECOMP.md "The drivers'
 * combat" has the addresses, ASSUMPTIONS.md what had to be assumed). Addresses are I76.EXE's.
 */
#include "ai_combat.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "stab.h"
#include "ai_aim.h"

#define PI_F  3.14159265f
#define QUARTER_PI 0.785398163f    /* 0x4a57cc */

long aic_road_branch_frames;

/* 0x4d2f20: the move, by [mode][distance band][the target's eighth from my nose][my eighth from its nose]. Modes in
 * use: 1 (row 6), 2 and 4 (row 28); 0 and 3 belong to rows nothing reaches. Moves: 0 / 2 cruise 45 degrees left /
 * right of my heading, 1 / 3 the same at full speed, 4 pursue, 5 charge, 6 come alongside, 7 break away, 8 pursue
 * and brake when close and pointing at it, 10 full speed straight on, 11 cruise straight on, 12 / 13 nothing,
 * 14 as 8 further out */
static const signed char move_table[5][5][8][8] = {
    { /* mode 0 */
        { {5,5,5,5,5,5,5,5}, {5,5,4,5,5,5,5,5}, {3,3,4,4,4,4,4,4}, {3,2,2,2,2,0,0,0},
          {7,3,2,2,4,0,0,1}, {1,2,2,2,0,0,0,0}, {1,4,4,4,4,4,4,1}, {5,5,5,5,5,5,4,5} },
        { {5,5,5,5,5,5,5,5}, {5,5,4,5,5,5,5,5}, {3,3,4,4,4,4,4,4}, {2,2,2,2,2,0,0,0},
          {7,2,2,2,4,0,0,0}, {0,2,2,2,0,0,0,0}, {1,4,4,4,4,4,4,1}, {5,5,5,5,5,5,4,5} },
        { {5,5,5,5,5,5,5,5}, {5,5,4,4,5,5,5,5}, {3,3,4,4,4,4,4,4}, {2,2,4,4,4,0,0,0},
          {7,2,2,2,4,0,0,0}, {0,2,2,2,4,4,4,0}, {1,4,4,4,4,4,4,1}, {5,5,5,5,5,4,4,5} },
        { {5,5,5,5,5,5,5,5}, {5,5,4,4,5,5,5,5}, {3,3,4,4,4,4,4,4}, {3,3,2,2,4,2,0,1},
          {7,2,2,2,4,0,0,0}, {1,3,0,0,0,0,0,1}, {1,4,4,4,4,4,4,1}, {5,5,5,5,5,4,4,5} },
        { {5,5,5,5,5,5,5,5}, {5,5,4,4,5,5,5,5}, {3,3,4,4,4,4,4,4}, {2,2,2,2,2,2,2,2},
          {3,2,2,2,4,0,0,0}, {0,0,0,0,0,0,0,0}, {1,4,4,4,4,4,4,1}, {5,5,5,5,5,4,4,5} },
    },
    { /* mode 1 */
        { {7,1,8,6,6,6,8,3}, {10,10,4,8,8,6,6,3}, {3,3,8,8,8,8,8,8}, {2,2,8,8,8,0,0,0},
          {7,3,2,2,8,0,0,1}, {0,2,2,2,8,8,8,0}, {1,8,8,8,8,8,8,1}, {10,1,6,6,6,6,8,10} },
        { {7,1,8,6,6,6,8,0}, {10,10,8,6,6,6,6,3}, {3,3,8,8,8,8,8,8}, {2,2,8,8,8,8,0,0},
          {7,3,2,2,8,0,0,1}, {0,2,2,8,8,8,8,0}, {1,8,8,8,6,6,8,1}, {10,1,6,6,6,6,8,10} },
        { {7,1,6,6,6,6,6,3}, {10,10,8,6,6,6,6,3}, {3,3,8,8,8,8,8,8}, {2,2,4,4,4,4,0,0},
          {7,3,2,4,4,4,0,1}, {0,2,2,4,4,4,4,0}, {1,4,4,4,6,6,4,1}, {10,1,6,6,6,6,4,10} },
        { {7,1,5,6,6,6,5,3}, {10,10,5,5,5,6,6,3}, {3,3,4,4,4,4,4,4}, {2,2,4,4,4,4,0,0},
          {7,3,2,4,4,4,0,1}, {0,2,2,4,4,4,4,0}, {1,4,4,4,6,6,4,1}, {10,1,6,6,6,6,5,10} },
        { {5,5,5,5,5,5,5,5}, {5,5,5,5,5,5,5,5}, {3,3,4,4,4,4,4,4}, {2,2,4,4,4,4,0,0},
          {7,3,2,4,4,4,0,1}, {0,2,2,4,4,4,4,0}, {1,4,4,4,4,4,4,1}, {5,5,5,5,5,5,5,5} },
    },
    { /* mode 2 */
        { {7,2,2,2,0,0,0,0}, {10,10,10,10,10,10,10,10}, {3,3,2,2,2,2,3,3}, {3,2,2,2,2,2,2,3},
          {11,0,0,0,4,2,2,2}, {1,1,0,0,0,0,0,0}, {1,1,1,1,0,0,0,1}, {10,10,10,10,10,10,10,10} },
        { {7,3,3,3,0,1,1,1}, {10,10,10,10,10,10,10,10}, {3,2,2,2,2,2,3,3}, {3,3,2,2,2,2,2,3},
          {11,0,0,0,4,2,2,2}, {1,1,0,0,0,0,0,0}, {1,1,1,1,0,0,0,1}, {10,10,10,10,10,10,10,10} },
        { {10,3,3,5,5,5,1,1}, {3,3,3,3,3,10,3,3}, {3,3,2,2,2,2,3,3}, {3,2,2,2,2,2,2,3},
          {11,0,0,0,4,2,2,2}, {1,1,0,0,0,0,0,0}, {1,1,1,1,0,0,0,1}, {1,1,1,10,1,1,1,1} },
        { {10,3,5,5,5,5,5,1}, {3,3,3,3,3,3,3,3}, {3,3,2,2,2,2,3,3}, {3,2,2,2,2,2,2,3},
          {11,0,0,0,4,2,2,2}, {1,1,0,0,0,0,0,0}, {1,1,1,1,0,0,0,1}, {1,1,1,1,1,1,1,1} },
        { {5,5,5,5,5,5,5,5}, {5,5,4,4,6,5,5,5}, {3,3,4,4,4,4,4,4}, {2,2,2,2,2,2,2,2},
          {3,2,2,2,4,0,0,0}, {0,0,0,0,0,0,0,0}, {1,4,4,4,4,4,4,1}, {5,5,5,5,6,4,4,5} },
    },
    { /* mode 3 */
        { {8,8,6,6,6,6,8,8}, {8,10,4,8,8,6,6,8}, {3,3,8,8,8,8,8,8}, {2,2,8,8,8,0,0,0},
          {7,3,2,2,8,0,0,1}, {0,2,2,2,8,8,8,0}, {1,8,8,8,8,8,8,1}, {10,1,6,6,8,8,8,10} },
        { {8,8,8,6,6,6,8,8}, {8,8,8,6,6,6,6,8}, {3,3,8,8,8,8,8,8}, {2,2,8,8,8,8,0,0},
          {7,2,2,2,8,0,0,0}, {0,2,2,8,8,8,8,0}, {1,8,8,8,6,6,8,1}, {8,8,6,6,6,6,8,8} },
        { {6,6,6,6,6,6,6,6}, {6,6,8,6,6,6,6,6}, {2,2,4,4,4,4,4,4}, {2,2,4,4,4,4,0,0},
          {7,2,2,4,4,4,0,0}, {0,2,2,4,4,4,4,0}, {0,4,4,4,6,6,4,0}, {6,6,6,6,6,6,4,6} },
        { {6,6,5,6,6,6,5,6}, {6,6,5,6,5,6,6,6}, {2,2,4,4,4,4,4,4}, {2,2,4,4,4,4,0,0},
          {7,2,2,4,4,4,0,1}, {0,2,2,4,4,4,4,0}, {0,4,4,4,6,6,4,0}, {6,6,6,6,5,6,5,6} },
        { {5,5,5,5,5,5,5,5}, {5,5,5,5,5,5,5,5}, {2,2,4,4,4,4,4,4}, {2,2,4,4,4,4,0,0},
          {7,2,2,4,4,4,0,0}, {0,2,2,4,4,4,4,0}, {0,4,4,4,4,4,4,0}, {5,5,5,5,5,5,5,5} },
    },
    { /* mode 4 */
        { {7,0,0,0,7,2,2,2}, {0,0,0,0,0,0,0,0}, {1,1,1,1,1,1,1,1}, {1,1,1,1,1,1,1,1},
          {7,3,3,3,7,1,1,1}, {3,3,3,3,3,3,3,3}, {3,3,3,3,3,3,3,3}, {3,3,3,3,3,3,3,3} },
        { {7,0,0,0,7,2,2,2}, {0,0,0,0,0,0,0,0}, {1,1,1,1,1,1,1,1}, {1,1,1,1,1,1,1,1},
          {7,3,3,3,7,1,1,1}, {3,3,3,3,3,3,3,3}, {3,3,3,3,3,3,3,3}, {3,3,3,3,3,3,3,3} },
        { {7,0,0,0,7,2,2,2}, {0,0,0,0,0,0,0,0}, {1,1,1,1,1,1,1,1}, {1,1,1,1,1,1,1,1},
          {7,3,3,3,7,1,1,1}, {3,3,3,3,3,3,3,3}, {3,3,3,3,3,3,3,3}, {3,3,3,3,3,3,3,3} },
        { {5,5,6,6,6,6,6,5}, {5,5,4,4,6,6,5,5}, {3,3,4,4,4,4,4,4}, {3,3,2,2,4,2,0,1},
          {7,2,2,2,4,0,0,0}, {1,3,0,0,0,0,0,1}, {1,4,4,4,4,4,4,1}, {5,5,5,6,6,4,4,5} },
        { {5,5,5,5,5,5,5,5}, {5,5,4,4,6,5,5,5}, {3,3,4,4,4,4,4,4}, {2,2,2,2,2,2,2,2},
          {3,2,2,2,4,0,0,0}, {0,0,0,0,0,0,0,0}, {1,4,4,4,4,4,4,1}, {5,5,5,5,6,4,4,5} },
    },
};

/* ---- what the moves look at ---- */

static int is_vehicle(const game *g, int i)   /* 0x42e570: classes 1, 8, 9 */
{
    uint32_t c;
    if (i < 0) return 0;
    c = g->ent[i].def->cls;
    return g->ent[i].has_car && (c == 1 || c == 8 || c == 9);
}

static float bearing(const game_entity *a, const game_entity *b)   /* 0x423220: from a to b */
{
    float dx = b->pos[0] - a->pos[0], dz = b->pos[2] - a->pos[2];
    if (dx == 0 && dz == 0) return 0;
    return atan2f(dx, dz);
}

static float dist2d(const game_entity *a, const game_entity *b)    /* 0x4227b0 */
{
    float dx = b->pos[0] - a->pos[0], dz = b->pos[2] - a->pos[2];
    return sqrtf(dx * dx + dz * dz);
}

static float dist3d(const game_entity *a, const game_entity *b)    /* 0x422dc0 */
{
    float dx = b->pos[0] - a->pos[0], dy = b->pos[1] - a->pos[1], dz = b->pos[2] - a->pos[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

/* 0x42e500: which eighth of the circle the bearing is in, counted from the heading; 0 is straight ahead */
static int eighth(float heading, float bear)
{
    float d = bear - heading;
    if (bear < heading) d += 6.28318548f;
    if (d > 5.89048624f) d -= 5.89048624f;
    else d += 0.392699093f;
    int s = (int)floor((double)(d * 1.27323949f));
    return s < 0 ? 0 : s > 7 ? 7 : s;              /* (the clamp is the port's: a rounding at 2 pi) */
}

/* 0x409c90: the cruising speed - 10 for class 9, else +0xa994 */
static float cruise(const game *g, const game_entity *e)
{
    (void)g;
    return e->def->cls == 9 ? 10.0f : e->ai->cruise;
}

/* 0x4139f0: when the two points moving at their velocities are closest: (p1 - p2).(v2 - v1) / |v2 - v1|^2 */
static float closest(const float p1[3], const float v1[3], const float p2[3], const float v2[3])
{
    float dv[3], dp[3], l2 = 0, dot = 0;
    for (int i = 0; i < 3; i++) {
        dv[i] = v2[i] - v1[i];
        dp[i] = p1[i] - p2[i];
        l2 += dv[i] * dv[i];
        dot += dv[i] * dp[i];
    }
    if (fabsf(l2) < 0.01f) return 1e7f;
    return dot / l2;
}

/* 0x413810: where an object will be in t seconds: a car on the circle it is turning on (its yaw rate +0xcc), or
 * straight on when that is under 0.05; 0.09 s added to t. Anything else stays where it is */
static void predict(const game *g, int i, float t, float out[3])
{
    const game_entity *e = &g->ent[i];
    if (!is_vehicle(g, i)) { memcpy(out, e->pos, sizeof e->pos); return; }
    float vel[3], speed, c = e->car.angvel[1];
    aic_motion(e, vel, &speed);
    if (fabsf(c) < 0.05f) {
        for (int k = 0; k < 3; k++) out[k] = vel[k] * (t + 0.09f) + e->pos[k];
        return;
    }
    float a = e->car.direction * (c > 0 ? -1.0f : 1.0f);
    float r = speed / fabsf(c);
    float phi = ((t + 0.09f) * c - 1.57079637f) * a;
    float lx = sinf(phi) * r, lz = cosf(phi) * r;
    for (int k = 0; k < 3; k++) {
        float centre = e->pos[k] + (k == 1 ? 0 : e->right[k] * a * r);
        out[k] = centre + e->right[k] * lx + e->fwd[k] * lz;
    }
}

float aic_closest(const float p1[3], const float v1[3], const float p2[3], const float v2[3]) { return closest(p1, v1, p2, v2); }
void  aic_predict(const game *g, int i, float t, float out[3]) { predict(g, i, t, out); }

/* 0x4089d0: the first of the car's weapons that points ahead (within 0.96 of the car's forward axis, not on a
 * turret) - its projectile speed is the lead 0x41d900 allows for; 0 if none */
static float lead_speed(const game *g, int ei)
{
    combat_gun gun[8];
    int n = combat_guns(g, ei, gun, 8);
    const game_entity *e = &g->ent[ei];
    for (int k = 0; k < n; k++) {
        if (gun[k].turret) continue;
        if (gun[k].fwd[0] * e->fwd[0] + gun[k].fwd[1] * e->fwd[1] + gun[k].fwd[2] * e->fwd[2] > 0.96f) return gun[k].ord_speed;
    }
    return -1.0f;
}

/* ---- the moves ---- */

/* 0x41d900: pursue - steer for where the target will be when a shot from the front guns would meet it, and match
 * its speed with a share of the gap (gap = distance less 20) */
static void pursue(game *g, int ei, int ti)
{
    game_entity *e = &g->ent[ei], *t = &g->ent[ti];
    float d[3], tspeed = 0, tc = 0;
    if (is_vehicle(g, ti)) {
        float myvel[3], myspeed, tvel[3], p[3], s = lead_speed(g, ei);
        aic_motion(e, myvel, &myspeed);
        if (s >= 0)
            for (int k = 0; k < 3; k++) myvel[k] += e->fwd[k] * s;
        aic_motion(t, tvel, &tspeed);
        tc = closest(e->pos, myvel, t->pos, tvel);
        if (tc < 0.01f) tc = 0.01f;
        else if (tc > 5.0f) tc = 5.0f;
        predict(g, ti, tc, p);
        for (int k = 0; k < 3; k++) d[k] = p[k] - e->pos[k];
    } else {
        /* the original leaves the target's speed unset here (whatever is on the stack): the port takes 0 */
        for (int k = 0; k < 3; k++) d[k] = t->pos[k] - e->pos[k];
    }
    float heading = atan2f(d[0], d[2]);
    float gap = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) - 20.0f;
    if (gap < 0) gap = 0;
    aic_steer(g, e, heading);
    int pointing = fabs(e->car.steer) < 0.4;
    if (tspeed < 1.0f) {
        if (!pointing) aic_speed(g, e, cruise(g, e));
        else if (gap < 4.0f) aic_stop(g, e);
        else { float v = (gap - 1.0f) * 0.3f; aic_speed(g, e, v > 0 ? v : 0); }
        return;
    }
    if (pointing) {
        if (gap > 150.0f) aic_speed(g, e, 1000.0f);
        else if (gap < 1.0f) aic_speed(g, e, tspeed * 0.5f);
        else if (gap > 50.0f) { float v = (gap - 2.0f) * 0.7f; aic_speed(g, e, (v > 0 ? v : 0) + tspeed); }
        else { float v = gap - 1.0f; aic_speed(g, e, (v > 0 ? v : 0) * 0.4f + tspeed); }
        return;
    }
    if (gap >= 100.0f) { aic_speed(g, e, cruise(g, e)); return; }
    float along = d[0] * e->fwd[0] + d[1] * e->fwd[1] + d[2] * e->fwd[2];
    float same = t->fwd[0] * e->fwd[0] + t->fwd[1] * e->fwd[1] + t->fwd[2] * e->fwd[2];
    if (same > 0.7f && along < 0) aic_speed(g, e, tspeed * 0.75f);
    else if (tc > 0) aic_speed(g, e, tspeed - 5.0f);
    else aic_speed(g, e, cruise(g, e));
}

/* 0x41ddf0: charge - full speed at where the target will be when the two are closest */
static void charge(game *g, int ei, int ti)
{
    game_entity *e = &g->ent[ei], *t = &g->ent[ti];
    float d[3];
    if (is_vehicle(g, ti)) {
        float myvel[3], myspeed, tvel[3], tspeed, p[3];
        aic_motion(e, myvel, &myspeed);
        aic_motion(t, tvel, &tspeed);
        float tc = closest(e->pos, myvel, t->pos, tvel);
        if (tc < 0.01f) tc = 0.01f;
        else if (tc > 5.0f) tc = 5.0f;
        predict(g, ti, tc, p);
        for (int k = 0; k < 3; k++) d[k] = p[k] - e->pos[k];
    } else {
        for (int k = 0; k < 3; k++) d[k] = t->pos[k] - e->pos[k];
    }
    float heading = atan2f(d[0], d[2]);
    aic_speed(g, e, 1000.0f);
    aic_steer(g, e, heading);
}

/* 0x414db0: the velocity that would take the car to where the target will be in |gap| / (speed + 25) seconds
 * (0.4 .. 1.75); over 25 it is cut by 25, and while the car is moving it is given the car's own speed x 0.9 - the
 * latter two only when they do not point back against the car's motion */
static void approach(game *g, int ei, int ti, float out[3])
{
    game_entity *e = &g->ent[ei];
    float d[3], myvel[3], myspeed, p[3], v[3], r[3];
    for (int k = 0; k < 3; k++) d[k] = g->ent[ti].pos[k] - e->pos[k];
    aic_motion(e, myvel, &myspeed);
    float t = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / (myspeed + 25.0f);
    if (t < 0.4f) t = 0.4f;
    else if (t > 1.75f) t = 1.75f;
    predict(g, ti, t, p);
    for (int k = 0; k < 3; k++) v[k] = (p[k] - e->pos[k]) / t;
    float vl = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (vl > 25.0f) { float m = -25.0f / vl + 1.0f; for (int k = 0; k < 3; k++) r[k] = v[k] * m; }
    else if (vl > -0.0001f && vl < 0.0001f) { for (int k = 0; k < 3; k++) r[k] = v[k] * 1000.0f; }
    else { float m = myspeed / vl * 0.9f; for (int k = 0; k < 3; k++) r[k] = v[k] * m; }
    if (myvel[0] * r[0] + myvel[1] * r[1] + myvel[2] * r[2] > 0) memcpy(out, r, sizeof r);
    else memcpy(out, v, sizeof v);
}

/* 0x41df40: come alongside - steer along 0x414db0's velocity; a standing target is crept up to and stopped 60
 * short of; a moving one is matched with that velocity's size while the throttle is under 0.4 */
static void alongside(game *g, int ei, int ti, float heading, float dist)
{
    game_entity *e = &g->ent[ei];
    float v[3], tvel[3], tspeed, h;
    approach(g, ei, ti, v);
    h = fabs(v[0]) < 0.0001 && fabs(v[2]) < 0.0001 ? heading : atan2f(v[0], v[2]);
    aic_steer(g, e, h);
    aic_motion(&g->ent[ti], tvel, &tspeed);
    if (tspeed < 1.0f) {
        if (fabsf(aic_angle_diff(heading, h)) < 0.19f) {
            if (dist < 60.0f) aic_stop(g, e);
            else aic_speed(g, e, (dist - 60.0f) * 0.2f);
        } else {
            aic_speed(g, e, cruise(g, e));
        }
        return;
    }
    if (fabs(e->car.throttle) > 0.4) aic_speed(g, e, cruise(g, e));
    else aic_speed(g, e, sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]));
}

/* 0x41e0d0: one frame of fighting, the move picked from 0x4d2f20 */
static void fight(game *g, int ei, int ti, int mode)
{
    game_entity *e = &g->ent[ei], *t = &g->ent[ti];
    float my_h = aic_heading(e), bear = bearing(e, t), his_h = 0, back = 0, dist;
    int mine = eighth(my_h, bear), his = 4, band;
    if (is_vehicle(g, ti)) {
        his_h = aic_heading(t);
        back = bearing(t, e);
        if (!(t->car.flags & DYN_SLIDING)) his = eighth(his_h, back);
    }
    dist = dist2d(e, t);
    if (dist < 24.0f) band = dist < 9.0f ? 0 : 1;
    else band = dist < 200.0f ? (dist < 60.0f ? 2 : 3) : 4;
    switch (move_table[mode][band][mine][his]) {
    case 0: aic_speed(g, e, cruise(g, e)); aic_steer(g, e, my_h - QUARTER_PI); break;
    case 1: aic_speed(g, e, 1000.0f); aic_steer(g, e, my_h - QUARTER_PI); break;
    case 2: aic_speed(g, e, cruise(g, e)); aic_steer(g, e, my_h + QUARTER_PI); break;
    case 3: aic_speed(g, e, 1000.0f); aic_steer(g, e, my_h + QUARTER_PI); break;
    case 4: pursue(g, ei, ti); break;
    case 5: charge(g, ei, ti); break;
    case 6: alongside(g, ei, ti, my_h, dist); break;
    case 7: {
        /* break away: full speed, 45 degrees off, to the side away from where the target's nose points */
        float rel = aic_angle_diff(my_h, bear), his_rel = aic_angle_diff(his_h, back);
        aic_speed(g, e, 1000.0f);
        if (!(fabs(rel) < 1.5707963267948966)) aic_steer(g, e, his_rel < 0 ? my_h - QUARTER_PI : my_h + QUARTER_PI);
        else aic_steer(g, e, his_rel > 0 ? my_h - QUARTER_PI : my_h + QUARTER_PI);
        break;
    }
    case 8: case 14: {
        float rel = fabsf(aic_angle_diff(my_h, bear));
        pursue(g, ei, ti);
        if (move_table[mode][band][mine][his] == 8 ? dist < 24.0f && rel < 0.19 : dist < 140.0f && rel < 0.1) aic_stop(g, e);
        break;
    }
    case 10: aic_speed(g, e, 1000.0f); aic_steer(g, e, my_h); break;
    case 11: aic_speed(g, e, cruise(g, e)); aic_steer(g, e, my_h); break;
    case 12: case 13: break;
    default: fprintf(stderr, "ai_combat: invalid move\n"); break;   /* 0x4d36a0 */
    }
}

/* ---- row 6: attack ---- */

void aic_attack_enter(game *g, int ei, int ti)
{
    /* 0x417b00: 20 - 34 s before timeUp; the target counted as attacked; forwards, handbrake off, speed 35 */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    int r = aic_rand(g) % 15;
    a->until = (float)g->time + (float)r + 20.0f;
    a->attacking = ti;
    e->car.ebrake = 0;
    e->car.mode = DYN_MODE_DRIVE;
    e->car.direction = 1.0f;
    a->speed = 35.0f;
}

void aic_attack_run(game *g, int ei, int ti) { fight(g, ei, ti, 1); }   /* 0x417c00 */

/* 0x4098f0: may this car attack the target - fewer other live cars are after it than the target's +0xa948 allows
 * (always yes for something that is not a car) */
static int room_to_attack(game *g, int ei, int ti)
{
    int count = 0, most;
    if (!is_vehicle(g, ti)) return 1;
    most = g->ent[ti].ai ? g->ent[ti].ai->max_attackers : 1;
    for (int i = 0; i < g->nent; i++) {
        const game_entity *o = &g->ent[i];
        if (i == ti || i == ei || !o->has_car || !o->ai || (o->car.flags & 0x20)) continue;
        if (o->ai->attacking != ti) continue;
        if (++count >= most) return 0;
    }
    return 1;
}

int aic_too_many(game *g, int ei, int ti)
{
    /* 0x4198c0: only the player's car limits its attackers */
    if (g->player < 0 || ti != g->player) return 0;
    return !room_to_attack(g, ei, ti);
}

/* [0x505458] = 0x421e30(the player's car): set while the player's car has vehicle flag 0x40000 (a jammer's, as
 * termJam names it; 0x421f30 sets it: special.c) */
static int jamming(const game *g)
{
    return g->player >= 0 && (g->ent[g->player].car.flags & 0x40000u) != 0;
}

/* 0x413570: a clear line from the car to the target. The ground (0x45cfd0: unit steps) from 1.5 above the car's
 * origin to 1.5 above the target's bounding-sphere centre (0x4223e0); then (aiclear2) every object of the collision
 * lists (0x46b1e0 / 0x46b230) but the cars and class-8 / 9 objects (0x42e570) and the target, against the point
 * moving from 1.5 above the car's sphere centre to the target's over one frame (v = the difference x 1 / dt,
 * 0x450e60): its sphere + 3 (0x41370a, 0x46a1d0), then its shape grown by 3, faces off (0x476610, pushed at
 * 0x413762 / 0x413768). Any hit refuses */
long aic_line_asked, aic_line_refused;
static int line_clear(game *g, int ei, int ti)
{
    const game_entity *e = &g->ent[ei];
    float c[3], p1[3], d[3];
    aia_centre(g, ei, c);
    aia_centre(g, ti, p1);
    c[1] += 1.5f;
    p1[1] += 1.5f;
    float p0[3] = { e->pos[0], e->pos[1] + 1.5f, e->pos[2] };
    for (int k = 0; k < 3; k++) d[k] = p1[k] - p0[k];
    float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    int n = (int)len + 1;
    for (int s = 1; s < n && len > 0; s++) {
        float x = p0[0] + d[0] / len * (float)s, y = p0[1] + d[1] / len * (float)s, z = p0[2] + d[2] / len * (float)s;
        if (y < msn_height(g->msn, x, z)) return 0;
    }
    float dt = g->ai.dt > 0.0001f ? g->ai.dt : 0.0001f, v[3];
    for (int k = 0; k < 3; k++) v[k] = (p1[k] - c[k]) * (1.0f / dt);
    for (int oi = 0; oi < g->nent; oi++) {
        uint32_t cls = g->ent[oi].def->cls;
        if (oi == ti || cls == 1 || cls == 8 || cls == 9) continue;
        if (ai_line_object(g, oi, c, v, dt, 3.0f) == 1) return 0;
    }
    return 1;
}
/* the fire tests' use (0x41461d, 0x413fd7), counted for the harness */
static int fire_line_clear(game *g, int ei, int ti)
{
    aic_line_asked++;
    if (line_clear(g, ei, ti)) return 1;
    aic_line_refused++;
    return 0;
}
int aic_line_clear(game *g, int ei, int ti) { return fire_line_clear(g, ei, ti); }   /* for ai_aim.c */

/* 0x4099e0: one car a frame may look (the k-th to ask gets it, k going round) - the port keeps the round in two
 * statics (0x50545c, 0x505448, 0x50544c), reset at the drivers' frame end by 0x409020 only while jamming */
static int look_turn(void) { return 1; }

int aic_jammed(game *g, int ei, int ti)
{
    /* 0x419930: out of sight for over 5 s, while jamming */
    ai_car *a = g->ent[ei].ai;
    if (!jamming(g)) { a->seen = (float)g->time; return 0; }
    if (look_turn() && line_clear(g, ei, ti)) a->seen = (float)g->time;
    return a->seen + 5.0f < (float)g->time;
}

int aic_far(game *g, int ei, int ti)
{
    /* 0x419450 */
    const game_entity *e = &g->ent[ei], *t = &g->ent[ti];
    if (e->def->cls == 9) return dist2d(e, t) > 720.0f;
    if (!is_vehicle(g, ti)) return dist2d(e, t) > 200.0f;
    if (fabs((double)t->pos[1] - (double)e->pos[1]) > 30.0) return 1;
    return dist3d(e, t) > 180.0f;
}

int aic_slide_test(game *g, int ei, int ti)
{
    /* 0x41a580: one frame in (1 - steering skill) x 40 + 8 at random, at 12 or more, when the sideways pull
     * (yaw rate x speed) is over 13 */
    game_entity *e = &g->ent[ei];
    const dyn_car *c = &e->car;
    if (e->def->cls == 9 || !is_vehicle(g, ti)) return 0;
    int r = aic_rand(g), n = (int)((1.0f - e->ai->steer_skill) * 40.0f) + 8;
    if (r % n) return 0;
    if (!(c->speed >= 12.0f)) return 0;
    float hold = dyn_grip_sum(c) * 7.84f, yaw;
    if (c->turn * c->speed * c->speed > hold) yaw = c->steer / c->speed * hold;
    else yaw = c->turn * c->steer * c->speed;
    return fabsf(yaw * c->speed) > 13.0f;
}

int aic_rammed(game *g, int ei, int ti) { (void)ti; return combat_rammed(g, ei); }                    /* 0x417ad0 */
int aic_time_up(game *g, int ei, int ti) { (void)ti; return (float)g->time > g->ent[ei].ai->until; }  /* 0x418260 */

int aic_term_rw(game *g, int ei, int ti)
{
    /* 0x41a7b0: within the reach (bounding radius + 35) of a target that is not a car */
    const game_entity *t = &g->ent[ti];
    if (is_vehicle(g, ti)) return 0;
    return dist2d(&g->ent[ei], t) < t->bound_radius + 35.0f;
}

/* ---- row 7: a handbrake slide for half a second ---- */

void aic_slide_enter(game *g, int ei, int ti)
{
    /* 0x41a6f0: full lock the way the wheel already turns, the handbrake on */
    game_entity *e = &g->ent[ei];
    (void)ti;
    e->car.steer = e->car.steer < 0 ? -1.0f : 1.0f;
    e->car.ebrake = 1;
    e->ai->back_until = (float)g->time + 0.5f;
    e->ai->slide_first = 1;
}

void aic_slide_run(game *g, int ei, int ti)
{
    /* 0x41a760: the handbrake off after the first frame; 0x40a410: the throttle towards the most the tyres take,
     * by the throttle skill, at most 0.75 + skill / 4 */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    dyn_world w;
    (void)ti;
    if (a->slide_first) a->slide_first = 0;
    else e->car.ebrake = 0;
    game_dyn_world(g, &w);
    float skill = a->throttle_skill, thr0 = e->car.throttle;
    float m = dyn_max_throttle(&e->car, &w, 1.0f);
    float thr = (m - thr0) * skill + thr0, cap = skill * 0.25f + 0.75f;
    if (cap < thr) thr = cap;
    e->car.throttle = thr;
}

/* ---- rows 20 / 21: drive to where the target was ---- */

void aic_far_enter(game *g, int ei, int ti)
{
    /* 0x4194f0: the driver's own path of one point - the target's position - searched at speed 35 */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    e->car.ebrake = 0;
    memcpy(a->own_pt, g->ent[ti].pos, sizeof a->own_pt);
    snprintf(a->own.name, sizeof a->own.name, "target");
    a->own.npoints = 1;
    a->own.pts = a->own_pt;
    a->want_path = AI_OWN_PATH;
    a->speed = 35.0f;
    a->state = 2;
    /* 0x40f6a0: the path taken up from its first point (the path-done flag +0x9c is left as it is) */
    a->point = 0;
    a->path = a->want_path;
    a->npoints = a->own.npoints;
    a->node = 0;
    e->car.direction = 1.0f;
    e->car.mode = DYN_MODE_DRIVE;
}

int aic_term_tf(game *g, int ei, int ti)
{
    /* 0x4195a0 "termTF": within 180 (720 for class 9), in three dimensions */
    const game_entity *e = &g->ent[ei];
    return dist3d(e, &g->ent[ti]) <= (e->def->cls == 9 ? 720.0f : 180.0f);
}

/* ---- row 28: the player has enough attackers - wait your turn ---- */

static void ondeck_time(game *g, ai_car *a)
{
    int r = aic_rand(g) % 5;
    a->until = (float)g->time + (float)r + 4.0f;
}

void aic_ondeck_enter(game *g, int ei, int ti)
{
    /* 0x4195f0: not counted as an attacker; a way of waiting - 0 within 30, else at random - for 3 - 7 s */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    e->car.ebrake = 0;
    e->car.direction = 1.0f;
    e->car.mode = DYN_MODE_DRIVE;
    a->attacking = -1;
    int r = aic_rand(g) % 5;
    a->until = (float)g->time + (float)r + 3.0f;
    if (dist2d(e, &g->ent[ti]) < 30.0f) a->deck_side = 0;
    else a->deck_side = aic_rand(g) % 2;
    /* (+0xa99c from 0x409a90, which returns 0, and the fields that go with it: nothing reads them here) */
}

/* 0x41c250: both on one road - the target a car on a road surface (2 - 4: 0x419fd0) and the nearest road the same
 * for both (0x490f80) */
static int same_road(game *g, int ei, int ti)
{
    const game_entity *e = &g->ent[ei], *t = &g->ent[ti];
    if (e->def->cls == 9) return 0;
    if (!is_vehicle(g, ti) || t->car.surface < 2 || t->car.surface > 4) return 0;
    int mine = aic_road_of(g, e->pos[0], e->pos[2]);
    return mine >= 0 && mine == aic_road_of(g, t->pos[0], t->pos[2]);
}

void aic_ondeck_run(game *g, int ei, int ti)
{
    /* 0x419730: within 50 keep close (way 0), beyond 160 keep off (way 1), between them change ways every 4 - 8 s */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    float d = dist2d(e, &g->ent[ti]);
    if (d < 50.0f) { a->deck_side = 0; ondeck_time(g, a); }
    else if (d > 160.0f) { a->deck_side = 1; ondeck_time(g, a); }
    else if (!((float)g->time < a->until)) { ondeck_time(g, a); a->deck_side = a->deck_side < 1; }
    if (a->deck_side != 0 && a->deck_side != 1) return;
    /* on one road the original follows the road instead (0x41c6b0 for way 0, 0x41c3a0 -> 0x41ba90 for way 1):
     * not rebuilt - the port counts those frames and fights as off the road */
    if (same_road(g, ei, ti)) aic_road_branch_frames++;
    fight(g, ei, ti, a->deck_side == 0 ? 4 : 2);
}

void aic_ondeck_leave(game *g, int ei, int ti) { g->ent[ei].ai->attacking = ti; }        /* 0x419910 */
int  aic_ondeck_over(game *g, int ei, int ti) { return room_to_attack(g, ei, ti); }      /* 0x4198f0 */

/* ---- row 29: the target is lost behind a jammer - circle ---- */

void aic_jam_run(game *g, int ei, int ti)
{
    /* 0x418220: speed 10, one radian left of the way the car points */
    game_entity *e = &g->ent[ei];
    (void)ti;
    aic_speed(g, e, 10.0f);
    aic_steer(g, e, aic_heading(e) + 1.0f);
}

int aic_term_jam(game *g, int ei, int ti)
{
    /* 0x4199a0: seen within the last 5 s */
    ai_car *a = g->ent[ei].ai;
    if (!jamming(g)) { a->seen = (float)g->time; return 1; }
    if (look_turn() && line_clear(g, ei, ti)) a->seen = (float)g->time;
    return !(a->seen + 5.0f < (float)g->time);
}

/* ---- firing (0x40f410, 0x413b10) ---- */

/* 0x41461d: hand guns, guns, cannons, unguided rockets */
static int aim_gun(game *g, int ei, int ti, float skill_d, float skill_c, const combat_gun *gun)
{
    const game_entity *e = &g->ent[ei], *t = &g->ent[ti];
    int r = aic_rand(g) % 1000;
    r += aic_rand(g) % 1000;
    r += aic_rand(g) % 1000;
    if (skill_d * 6000.0f < (float)r) return 0;
    float myvel[3], myspeed, tv[3] = { 0, 0, 0 }, tspeed = 0, pv[3], d[3], dv[3], l2 = 0, dot = 0, tc, c[3];
    aia_centre(g, ti, c);                                    /* 0x4223e0: the target's bounding-sphere centre */
    aic_motion(e, myvel, &myspeed);
    if (is_vehicle(g, ti)) aic_motion(t, tv, &tspeed);
    for (int k = 0; k < 3; k++) {
        pv[k] = gun->fwd[k] * gun->ord_speed + myvel[k];     /* the shot's velocity */
        d[k] = gun->pos[k] - c[k];
        dv[k] = tv[k] - pv[k];
        l2 += dv[k] * dv[k];
        dot += dv[k] * d[k];
    }
    tc = fabsf(l2) < 0.01f ? 1e7f : dot / l2;                /* when the shot passes closest */
    float jitter = (1.0f - skill_c) * 1.1f;
    int j = aic_rand(g) % 1000 - 500;
    tc += (float)j * jitter * 0.0005f;
    if (tc < 0) tc = 0;
    if (!(tc < 4.0f)) return 0;
    float miss2 = 0;
    for (int k = 0; k < 3; k++) {
        float pp = pv[k] * tc + gun->pos[k], pt = c[k] + tv[k] * tc;   /* 0x414d50 */
        miss2 += (pp - pt) * (pp - pt);
    }
    float miss = sqrtf(miss2), room;
    if (is_vehicle(g, ti)) {
        double dx = (double)e->pos[0] - t->pos[0], dz = (double)e->pos[2] - t->pos[2], h2 = dx * dx + dz * dz;
        room = h2 < 144.0 ? 3.0f : h2 < 625.0 ? 6.0f : 10.0f;
        if (gun->family == 4) room *= 0.7f;
    } else {
        room = 20.0f;
    }
    if (!(room > miss)) return 0;
    if (!fire_line_clear(g, ei, ti)) return 0;
    /* no friend (a car of the shooter's team within 100) where the shot will pass within 8 - unless the friend is
     * within 8 of the shooter, and then only within 2 of the shot */
    for (int i = 0; i < g->nent; i++) {
        const game_entity *o = &g->ent[i];
        if (i == ei || i == ti || !is_vehicle(g, i)) continue;
        float hx = e->pos[0] - o->pos[0], hz = e->pos[2] - o->pos[2], h2 = hx * hx + hz * hz;
        if (h2 > 10000.0f) continue;
        if ((o->def->team & 7) != (e->def->team & 7)) continue;
        float ov[3], ospeed, d2[3], dv2[3], ll = 0, dd = 0, t2;
        aic_motion(o, ov, &ospeed);
        for (int k = 0; k < 3; k++) {
            d2[k] = gun->pos[k] - o->pos[k];
            dv2[k] = ov[k] - pv[k];
            ll += dv2[k] * dv2[k];
            dd += dv2[k] * d2[k];
        }
        t2 = fabsf(ll) < 0.01f ? 1e7f : dd / ll;
        if (t2 < 0) t2 = 0;
        if (!(t2 < 4.0f)) continue;
        float m2 = 0;
        for (int k = 0; k < 3; k++) {
            float pp = gun->pos[k] + pv[k] * t2, po = o->pos[k] + ov[k] * t2;
            m2 += (pp - po) * (pp - po);
        }
        float m = sqrtf(m2);
        if (g->player < 0) return 0;
        if (!(m < 8.0f)) continue;
        if (!(h2 < 64.0f)) return 0;
        if (m < 2.0f) return 0;
    }
    return 1;
}

/* 0x4143f4: droppers - the target, a car behind this one (as it moves), will be within 2.5 of here within 7 s */
static int aim_dropper(game *g, int ei, int ti)
{
    const game_entity *e = &g->ent[ei], *t = &g->ent[ti];
    if (!is_vehicle(g, ti) || e->def->cls == 8) return 0;
    if (!(e->car.direction >= 1.0f)) return 0;
    if (e->def->cls == 1 && (e->car.flags & DYN_AIRBORNE)) return 0;   /* the shooter's own vehicle +0x454 & 4 */
    float myvel[3], myspeed, tv[3], tspeed, tc, p[3];
    aic_motion(e, myvel, &myspeed);
    float ahead = (t->pos[0] - e->pos[0]) * myvel[0] + (t->pos[1] - e->pos[1]) * myvel[1] + (t->pos[2] - e->pos[2]) * myvel[2];
    if (ahead > 0) return 0;
    aic_motion(t, tv, &tspeed);
    tc = tspeed < 0.001f ? 9.9f : dist2d(e, t) / tspeed;
    if (tc < 0) { if (tc < -1.0f) return 0; tc = 0; }
    else if (tc > 7.0f) return 0;
    predict(g, ti, tc, p);
    float m2 = 0;
    for (int k = 0; k < 3; k++) m2 += (e->pos[k] - p[k]) * (e->pos[k] - p[k]);
    return m2 < 6.25f;
}

/* 0x413b10: the aim test, by the weapon's family (the weapon-type table's +0x54; the jump table 0x414d0c) */
static int aim(game *g, int ei, int ti, const combat_gun *gun)
{
    const ai_car *a = g->ent[ei].ai;
    return aic_aim_skilled(g, ei, ti, a->skill_a828, a->skill_a824, gun);
}

/* sact.c (0x428e80): 0x413b10 with the skills given - the class-8 guns ask with 1 and 1 */
int aic_aim_skilled(game *g, int ei, int ti, float skill_d, float skill_c, const combat_gun *gun)
{
    switch (gun->family) {
    case 1: case 2: return aim_gun(g, ei, ti, skill_d, skill_c, gun);
    case 3: return aia_mortar(g, ei, ti, skill_d, gun);                 /* 0x413b64 (ai_aim.c) */
    case 4:
        /* indices 1 - 3 and 11 - 13 guided (0x413fd7, ai_aim.c: byte table 0x414d34); the others aim as guns */
        if ((gun->index >= 1 && gun->index <= 3) || (gun->index >= 11 && gun->index <= 13)) return aia_guided(g, ei, ti, skill_d, gun);
        return aim_gun(g, ei, ti, skill_d, skill_c, gun);
    case 5: return aia_flame(g, ei, ti, gun);                           /* 0x414288 (ai_aim.c) */
    case 6: return aim_dropper(g, ei, ti);
    default: return 0;              /* 0x4a936c / 0x4a9394: an error */
    }
}

void aic_fire(game *g, int ei, int ti)
{
    combat_gun gun[8];
    if (ti < 0 || ti >= g->nent || !g->ent[ei].ai) return;
    int n = combat_guns(g, ei, gun, 8);
    for (int k = 0; k < n; k++)
        if (aim(g, ei, ti, &gun[k])) {
            combat_pull(g, ei, k);
            g->ent[ei].ai->pulls++;
        }
}

/* ---- the script ---- */

int aic_action(game *g, int m, int id, int argc)
{
    fsm_vm *vm = fsm_vm_of(g->script, m);
    if (id == FSM_ATTACK) {
        /* case 2 of 0x40d0d0 (entity, target[, unused]): 0x40cc10(entity, target, 0) */
        int32_t *me = fsm_ref(g->script, m, vm->arg[0]), *tg = argc > 1 ? fsm_ref(g->script, m, vm->arg[1]) : NULL;
        int ei = me && *me >= 0 && *me < g->nscript ? g->script_ent[*me] : -1;
        int ti = tg && *tg >= 0 && *tg < g->nscript ? g->script_ent[*tg] : -1;
        if (ei >= 0) ai_order(g, ei, ti, AI_ATTACK);
        return -1;
    }
    if (id != FSM_NEARESTENEMY) return -2;
    if (argc < 2) return -1;
    int32_t *me = fsm_ref(g->script, m, vm->arg[0]), *var = fsm_ref(g->script, m, vm->arg[1]);
    if (!me || !var || *me < 0 || *me >= g->nscript || g->script_ent[*me] < 0) return -1;
    /* 0x409590 (entity, variable): the nearest (in x and z) live car of another team - team 0 is left out in a
     * single-player game - into the variable as the script's number for it */
    const game_entity *e = &g->ent[g->script_ent[*me]];
    int team = e->def->team & 7, best = -1;
    float least = 3.4028235e38f;
    for (int i = 0; i < g->nent; i++) {
        const game_entity *o = &g->ent[i];
        int t = o->def->team & 7;
        if (!o->has_car || t == 0 || t == team || (o->car.flags & 0x20)) continue;
        float dx = o->pos[0] - e->pos[0], dz = o->pos[2] - e->pos[2], d2 = dx * dx + dz * dz;
        if (d2 < least) { least = d2; best = i; }
    }
    if (best < 0) {
        /* none: the variable gets the entity table's next (empty) slot */
        *var = g->nscript;
        return -1;
    }
    /* its row in the script's table, a new one if it has none (0x4096b0 .. 0x409762: stab.h) */
    int k = stab_number(g, best);
    if (k >= 0) *var = k;
    return -1;
}
