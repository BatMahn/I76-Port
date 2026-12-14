#include "dyn.h"

#include <math.h>
#include <string.h>

static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float sum_grip(const dyn_car *c) { return c->wheel[2].grip + c->wheel[1].grip + c->wheel[0].grip + c->wheel[3].grip; }

/* a 3 x 3 rotation applied in front of the car's rows (0x4527c0 with the car as the second matrix) */
static void rows_mul(const float m[3][3], float right[3], float up[3], float fwd[3])
{
    float r[3][3];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) r[i][k] = m[i][0] * right[k] + m[i][1] * up[k] + m[i][2] * fwd[k];
    memcpy(right, r[0], sizeof r[0]);
    memcpy(up, r[1], sizeof r[1]);
    memcpy(fwd, r[2], sizeof r[2]);
}

static void mat_mul(const float a[3][3], const float b[3][3], float o[3][3])
{
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) o[i][k] = a[i][0] * b[0][k] + a[i][1] * b[1][k] + a[i][2] * b[2][k];
}

/* 0x471d40: turn the car by its angular velocity over dt. 0x4518e0 builds rotZ(c) x (rotX(a) x rotY(b)) from the
 * three angles, each -rate x dt */
static void rotate_by(dyn_car *c, const float w[3], float dt)
{
    float a = -(w[0] * dt), b = -(w[1] * dt), g = -(w[2] * dt);
    float sa = sinf(a), ca = cosf(a), sb = sinf(b), cb = cosf(b), sg = sinf(g), cg = cosf(g);
    const float ry[3][3] = { { cb, 0, -sb }, { 0, 1, 0 }, { sb, 0, cb } };
    const float rx[3][3] = { { 1, 0, 0 }, { 0, ca, sa }, { 0, -sa, ca } };
    const float rz[3][3] = { { cg, sg, 0 }, { -sg, cg, 0 }, { 0, 0, 1 } };
    float t[3][3], m[3][3];
    mat_mul(rx, ry, t);
    mat_mul(rz, t, m);
    rows_mul(m, c->right, c->up, c->fwd);
}

/* 0x471860: position by the mean velocity over the step, then the velocity */
static void integrate(double pos[3], float vel[3], const float acc[3], float dt)
{
    for (int i = 0; i < 3; i++) {
        float a = dt * acc[i];
        pos[i] += (double)(dt * (a * 0.5f + vel[i]));
        vel[i] = vel[i] + a;
    }
}

/* 0x451740: a's part along b, and the rest */
static void split(const float a[3], const float b[3], float along[3], float rest[3])
{
    float k = dot3(a, b) / dot3(b, b);
    for (int i = 0; i < 3; i++) {
        along[i] = b[i] * k;
        rest[i] = a[i] - along[i];
    }
}

/* 0x475d00: the surface's friction. While vehicle flag 0x400 is set, any friction above 0.2 becomes none (nothing the
 * port has rebuilt sets that flag yet) */
static float friction(const dyn_car *c, const dyn_world *w)
{
    dyn_surface s = { 1.9f, 0.03f };
    w->surface(w->user, (float)c->pos[0], (float)c->pos[2], &s);
    if (s.friction > 0.2f && (c->flags & 0x400)) return 0;
    return s.friction;
}

static void collide(dyn_car *c, const dyn_world *w, float dt);

/* 0x474400. Returns 1 when the car is in the air or has just landed (the step is then complete) */
static int flight(dyn_car *c, const dyn_world *w, float dt, uint32_t *flags, float *speed)
{
    if (!(c->flags & DYN_AIRBORNE) && (c->flags & DYN_LANDED)) return 0;
    float p[3] = { (float)c->pos[0], (float)c->pos[1], (float)c->pos[2] }, v[3], ground;
    memcpy(v, c->vel, sizeof v);
    /* 0x4719a0 with -9.8 */
    float t = dt * -9.8f;
    p[0] += v[0] * dt;
    p[2] += v[2] * dt;
    p[1] += (t * 0.5f + v[1]) * dt;
    v[1] += t;
    w->ground(w->user, p[0], p[1], p[2], &ground, NULL);
    float h = c->up[1] > 0 ? p[1] : c->up[1] * c->height + p[1];
    float clear = h - ground;
    if (!((c->flags & DYN_AIRBORNE) && c->clearance < clear) && !(clear > 0.5f)) {
        c->clearance = clear;
        if (!(c->flags & DYN_AIRBORNE)) return 0;
        /* touching down */
        c->pos[0] = p[0];
        c->pos[1] = ground;
        c->pos[2] = p[2];
        memcpy(c->vel, v, sizeof v);
        *speed = sqrtf(dot3(v, v));
        *flags = (c->flags & ~(uint32_t)DYN_AIRBORNE) | DYN_LANDED;
        float lateral = dot3(v, c->right);
        if (c->player && (lateral < -1.0f || lateral > 1.0f)) *flags |= DYN_SLIDING;
        return 1;
    }
    c->clearance = clear;
    c->pos[0] = p[0];
    c->pos[1] = p[1];
    c->pos[2] = p[2];
    memcpy(c->vel, v, sizeof v);
    *speed = sqrtf(dot3(v, v));
    /* the nose drops: pitch rate eases to -0.15708 rad/s */
    if (!(c->angvel[0] <= -0.15708f)) {
        float d = -0.15708f - c->angvel[0];
        if (dt < 0 || dt > 0.95f || fabsf(d) < 0.005f) c->angvel[0] = -0.15708f;
        else c->angvel[0] += d * dt;
    }
    *flags = (c->flags | DYN_AIRBORNE) & 0xffffddfdu;
    rotate_by(c, c->angvel, dt);
    return 1;
}

/* 0x474bf0: acceleration along the car from the engine or the brakes; *spin set when the tyres give */
static float drive(dyn_car *c, const dyn_world *w, float thr, int tilted, const float fwd[3], uint32_t flags, int *spin)
{
    if (thr > 0 && (!(flags & DYN_ENGINE_ON) || c->mode == DYN_MODE_NEUTRAL)) return 0;
    float quarter = c->load * 0.25f;
    float along = dot3(c->vel, fwd);
    int backwards = along < 0;
    float grip = friction(c, w) * quarter, f = 0;
    int sliding;
    if (tilted) {
        thr = -1.0f;
        sliding = 1;
    } else {
        sliding = (flags & DYN_SLIDING) != 0;
    }
    if (thr <= -0.0001f) {
        float limit = -(sum_grip(c) * grip);
        if (!(c->speed > 1.0f)) return 0;
        f = c->brake * thr * 8.0f;
        if (sliding) {
            limit = c->inv_speed * along * limit;
            if (backwards) limit = -limit;
        }
        if (c->ebrake) limit *= 0.5f;
        if (tilted) {
            f = limit * 2.0f;
        } else if (limit > f) {
            f = limit;
            *spin = 1;
        }
        return backwards ? -f : f;
    }
    if (thr >= 0.0001f) {
        float limit = (c->wheel[3].grip + c->wheel[2].grip) * grip;
        float a = (sliding ? c->engine.peak * c->engine.health : c->engine.power) * c->inv_mass;
        a *= c->power_scale;
        if (c->flags & DYN_NITRO) a *= 5.0f;
        if (c->speed > 1.0f) a *= c->inv_speed;
        if (a < 0.0001f) a = 0.0001f;
        f = thr * a;
        if (f > limit) {
            f = limit;
            *spin = 1;
        }
        f = c->direction * f;
    }
    return f;
}

/* 0x4759b0: the yaw rate the steering asks for; *slide when the turn is beyond twice the grip, *fade between */
static float steering(dyn_car *c, const dyn_world *w, float speed, int *slide, float *fade)
{
    float steer = c->steer, grip4 = sum_grip(c);
    float soft = friction(c, w) * c->load * c->suspension * grip4 * 0.25f;
    float limit = (c->flags & DYN_ASSIST) ? soft : grip4 * 7.84f;
    float hard = soft * 2.0f, rate;
    /* 0x475e60 (the player, outside multiplayer): a flat front tyre pulls the wheel - no flats yet */
    if (c->turn * speed * speed > limit) rate = limit / speed * steer;
    else rate = c->turn * steer * speed;
    float lateral = fabsf(rate * speed);
    if (lateral > hard) *slide = 1;
    else if (lateral > soft) *fade = (lateral - hard) / (soft - hard);
    return rate;
}

/* 0x475100: resistances (res), gravity along the slope (slope), and - sliding without the arcade model - yaw
 * torque from the wheels */
static void forces(dyn_car *c, const dyn_world *w, int tilted, int sliding, int *slide, float res[3], float slope[3],
                   float torque[3])
{
    static const float gravity[3] = { 0, -9.8f, 0 };
    float quarter = c->load * 0.25f, along[3], tangent[3];
    dyn_surface s = { 1.9f, 0.03f };
    w->surface(w->user, (float)c->pos[0], (float)c->pos[2], &s);
    memset(res, 0, 3 * sizeof(float));
    memset(torque, 0, 3 * sizeof(float));
    if (c->speed >= 1.0f) {
        float air = c->drag * c->speed * c->speed * -0.1f;
        float rolling = c->wheel[2].rolling + c->wheel[1].rolling + c->wheel[0].rolling + c->wheel[3].rolling;
        float k = (air - rolling * s.rolling * quarter) * c->inv_speed;
        for (int i = 0; i < 3; i++) res[i] = c->vel[i] * k;
    }
    split(gravity, c->normal, along, tangent);
    float grip = friction(c, w) * quarter, all = sum_grip(c) * grip;
    if (all * all < dot3(tangent, tangent)) {
        *slide = 1;
        sliding = 1;
    }
    if (!tilted && (!sliding || c->speed < 1.0f)) {
        /* holding the road: only the slope's pull along the car counts */
        float d = dot3(tangent, c->fwd);
        for (int i = 0; i < 3; i++) slope[i] = c->fwd[i] * d;
        return;
    }
    memcpy(slope, tangent, 3 * sizeof(float));
    int locked = tilted || c->throttle < -0.5f || c->ebrake;
    if (c->flags & DYN_ARCADE) {
        /* 0x4754a0: friction against the sideways part of the motion */
        float k = -(dot3(c->vel, c->right) * c->inv_speed * all);
        for (int i = 0; i < 3; i++) res[i] += c->right[i] * k;
        return;
    }
    /* 0x475570, per wheel: friction against the wheel's own motion - all of it when locked, else only across the
     * wheel - split into a push through the car's centre and a turning part */
    for (int n = 0; n < 4; n++) {
        float rx = c->wheel[n].x, rz = c->wheel[n].z;
        float wr[3], wf[3];   /* the wheel's right and forward axes in the world; the front pair steers */
        if (n < 2) {
            float a = c->steer * -0.785398f, sa = sinf(a), ca = cosf(a);
            for (int i = 0; i < 3; i++) {
                wr[i] = ca * c->right[i] - sa * c->fwd[i];
                wf[i] = sa * c->right[i] + ca * c->fwd[i];
            }
        } else {
            memcpy(wr, c->right, sizeof wr);
            memcpy(wf, c->fwd, sizeof wf);
        }
        float lx = -(rz * c->angvel[1]), ly = c->angvel[0] * rz - c->angvel[2] * rx, lz = c->angvel[1] * rx;
        float v[3], fr[3], arm[3], through[3], turning[3];
        for (int i = 0; i < 3; i++) v[i] = lz * wf[i] + ly * c->up[i] + lx * wr[i] + c->vel[i];
        if (v[0] * v[0] < 1e-8f && v[1] * v[1] < 1e-8f && v[2] * v[2] < 1e-8f) continue;
        float len = sqrtf(dot3(v, v));
        if (locked) {
            float k = -(c->wheel[n].grip * grip) / len;
            for (int i = 0; i < 3; i++) fr[i] = v[i] * k;
        } else {
            float k = -(dot3(v, wr) / len * c->wheel[n].grip * grip);
            for (int i = 0; i < 3; i++) fr[i] = wr[i] * k;
        }
        for (int i = 0; i < 3; i++) arm[i] = wf[i] * rz + wr[i] * rx;
        split(fr, arm, through, turning);
        for (int i = 0; i < 3; i++) res[i] += through[i];
        float t[3] = { fr[1] * arm[2] - fr[2] * arm[1], fr[2] * arm[0] - fr[0] * arm[2], fr[0] * arm[1] - fr[1] * arm[0] };
        torque[1] += dot3(c->up, t);   /* 0x45f830 into the wheel's frame; only the turn about the up axis is kept */
    }
}

/* 0x473600 */
static void core(dyn_car *c, const dyn_world *w, float dt, uint32_t *flags_out, float *speed_out, float acc_out[3])
{
    float thr = c->throttle;
    memset(acc_out, 0, 3 * sizeof(float));
    if (flight(c, w, dt, flags_out, speed_out)) return;
    uint32_t flags = c->flags;
    float fwd0[3], right0[3], vel0[3], v[3];
    double pos0[3], pos[3];
    memcpy(fwd0, c->fwd, sizeof fwd0);
    memcpy(right0, c->right, sizeof right0);
    memcpy(vel0, c->vel, sizeof vel0);
    memcpy(pos0, c->pos, sizeof pos0);
    memcpy(pos, c->pos, sizeof pos);

    int tilted = dot3(c->normal, c->up) < 0.1f;
    if (tilted || c->ebrake || !c->mode) thr = -1.0f;
    if (!(thr <= -0.0001f) && c->mode == DYN_MODE_NEUTRAL) thr = 0;
    if (thr < 0 && c->brake_boost) thr *= 2.0f;
    float speed = c->speed;
    if (dot3(fwd0, vel0) < 0) speed = -speed;
    float ease = 1.0f;
    int slide, spin;   /* spin: grip was broken this step (the original's one flag for every cause) */
    if (c->direction * speed < -1.0f && thr > 0.0001f) {
        slide = spin = 1;                     /* power against the way the car is rolling */
        flags |= DYN_SLIDING;
    } else if (c->ebrake && c->speed > 2.0f) {
        slide = spin = 1;
        if (!(flags & DYN_SLIDING)) ease = speed * 0.1f;
    } else {
        spin = 0;
        slide = (flags & DYN_SLIDING) != 0;
    }
    float push = drive(c, w, thr, tilted, fwd0, flags, &spin);
    if (spin) slide = 1;
    float fade = 1.0f, yaw = 0;
    flags &= ~(uint32_t)DYN_GRIP_FADE;
    if (!slide && !tilted) {
        yaw = steering(c, w, speed, &spin, &fade);
        if (spin) slide = 1;
    }
    float res[3], slope[3], torque[3], total[3];
    forces(c, w, tilted, slide, &spin, res, slope, torque);
    if (spin) slide = 1;

    if (slide) {
        flags |= DYN_SLIDING;
        memcpy(v, vel0, sizeof v);
        integrate(pos, v, res, dt);
        if (dot3(v, vel0) < 0) {             /* the resistances may stop the car, not reverse it */
            v[0] = v[1] = v[2] = 0;
            memcpy(pos, pos0, sizeof pos);
        }
        float t[3];
        for (int i = 0; i < 3; i++) {
            t[i] = fwd0[i] * push + slope[i];
            pos[i] = (double)(dt * dt * t[i]) * 0.5 + pos[i];
        }
        for (int i = 0; i < 3; i++) {
            v[i] = dt * t[i] + v[i];
            total[i] = res[i] + t[i];
        }
        if (c->flags & DYN_ARCADE) {
            float want = c->steer * c->direction * 3.14159274f, now;
            if (c->speed < 1.0f) want = c->speed * want;
            float k = c->yaw_gain * dt, d = want - c->angvel[1];
            if (k < 0 || k > 0.95f || fabsf(d) < 0.005f) now = want;
            else now = d * k + c->angvel[1];
            yaw = now * ease;
        } else {
            /* 0x4719f0 on the yaw torque */
            float turned = (c->angvel[1] + 0.5f * (dt * torque[1])) * dt;
            yaw = dt > 0.0001f ? turned / dt : turned * 1e30f;
        }
    } else {
        float side;
        if (fade < 1.0f) {
            memcpy(v, vel0, sizeof v);
            side = -(fade * yaw * speed);
            flags |= DYN_GRIP_FADE;
        } else {
            for (int i = 0; i < 3; i++) v[i] = fwd0[i] * speed;   /* gripping: the car goes where it points */
            side = -(yaw * speed);
        }
        float a[3];
        for (int i = 0; i < 3; i++) a[i] = side * right0[i] + res[i];
        if (thr < 0)
            for (int i = 0; i < 3; i++) a[i] = fwd0[i] * push + a[i];
        integrate(pos, v, a, dt);
        if (dot3(v, vel0) < 0) {
            v[0] = v[1] = v[2] = 0;
            memcpy(pos, pos0, sizeof pos);
        }
        float t[3];
        for (int i = 0; i < 3; i++) {
            t[i] = thr > 0 ? fwd0[i] * push + slope[i] : slope[i];
            pos[i] = (double)(dt * dt * t[i]) * 0.5 + pos[i];
        }
        for (int i = 0; i < 3; i++) {
            v[i] = dt * t[i] + v[i];
            total[i] = a[i] + t[i];
        }
    }

    /* turn about the rear axle: out to it along the old heading, back along the new */
    for (int i = 0; i < 3; i++) pos[i] += (double)(fwd0[i] * c->pivot);
    float ang = -(dt * yaw), sn = sinf(ang), cs = cosf(ang);
    const float ry[3][3] = { { cs, 0, -sn }, { 0, 1, 0 }, { sn, 0, cs } };
    rows_mul(ry, c->right, c->up, c->fwd);
    for (int i = 0; i < 3; i++) pos[i] += (double)(c->fwd[i] * -c->pivot);

    /* keep the velocity in the ground's plane: (n x v) x n */
    const float *n = c->normal;
    float a1[3] = { n[1] * v[2] - n[2] * v[1], n[2] * v[0] - n[0] * v[2], n[0] * v[1] - n[1] * v[0] };
    float b1[3] = { n[2] * a1[1] - n[1] * a1[2], n[0] * a1[2] - n[2] * a1[0], n[1] * a1[0] - n[0] * a1[1] };
    memcpy(v, b1, sizeof v);
    float sp = sqrtf(dot3(v, v));
    if (dot3(v, c->fwd) < 0) sp = -sp;
    if (thr < 0 && sp > -1.0f && sp < 1.0f) {      /* braked to a stop */
        sp = 0;
        v[0] = v[1] = v[2] = 0;
        slide = 0;
        flags &= 0xffffdffdu;
    }
    if (slide && !spin) {
        float lateral = dot3(c->right, v);
        if (lateral > -3.0f && lateral < 3.0f) flags &= 0xffffdffdu;   /* grip comes back */
    }
    memcpy(c->vel, v, sizeof v);
    memcpy(c->pos, pos, sizeof pos);
    c->angvel[1] = yaw;
    *speed_out = sp;
    *flags_out = flags;
    memcpy(acc_out, total, 3 * sizeof(float));
}

static void wheel_world(const dyn_car *c, int i, float p[3])
{
    float y = c->wheel[i].y + c->wheel[i].travel;   /* 0x42ffb0 moves the wheel in the car by its travel */
    for (int k = 0; k < 3; k++) p[k] = (float)c->pos[k] + c->right[k] * c->wheel[i].x + c->up[k] * y + c->fwd[k] * c->wheel[i].z;
}

/* 0x42ffb0: one wheel's travel. push: what moves it besides the ground - the weight transfer */
static void wheel_step(dyn_car *c, const dyn_world *w, int i, int airborne, float push)
{
    /* 0x453df0 (0.7, 15): a damped resonance, 15 steps to the cycle, unit gain at rest */
    static const double fa = -1.4 * 0.91354545764260087, fb = 0.49;   /* -2 x 0.7 x cos(2 pi / 15), 0.7^2 */
    const double gain = 1.0 + fa + fb;
    float p[3], g, lo = c->wheel[i].y * -0.25f, hi = c->wheel[i].y * 0.25f, in;
    wheel_world(c, i, p);
    w->ground(w->user, p[0], p[1], p[2], &g, NULL);
    c->wheel[i].ground = g;
    float step = g - c->wheel[i].last_ground;
    if (airborne) in = lo;
    else in = (step - c->wheel[i].last_step) * 5.0f + push;
    c->wheel[i].hanging = airborne;
    if (lo > in) c->wheel[i].hanging = 1;
    c->wheel[i].last_ground = g;
    c->wheel[i].last_step = step;
    double out = gain * (double)in - fb * c->wheel[i].f2 - fa * c->wheel[i].f1;
    c->wheel[i].f2 = c->wheel[i].f1;
    c->wheel[i].f1 = out;
    float r = (float)out;
    if (r < lo) r = lo;
    else if (hi < r) r = hi;
    c->wheel[i].travel = r;
}

/* 0x470030. sliding: the old flags' sliding or just-landed bits (the tipping is then never cut short); snap (its fourth
 * argument, 1 only from 0x475b40): stand on the wheels' plane at once, turned over if it faces down (0x470b38) */
static void attitude(dyn_car *c, const dyn_world *w, const float acc[3], int sliding, int snap, float dt)
{
    /* 0x470ca0: the acceleration along the car and across it, as wheel loads */
    float along[3], rest[3];
    split(acc, c->fwd, along, rest);
    float a = -0.008f * dot3(along, c->fwd), b = -0.008f * dot3(rest, c->right);
    wheel_step(c, w, 0, 0, a - b);
    wheel_step(c, w, 1, 0, a + b);
    wheel_step(c, w, 2, 0, -(a + b));
    wheel_step(c, w, 3, 0, b - a);

    float bottom[4], lift = -1e30f;
    for (int i = 0; i < 4; i++) {
        float p[3];
        wheel_world(c, i, p);
        bottom[i] = p[1] - c->wheel[i].y;        /* 0x430140: the wheel's centre less its radius */
        if (c->wheel[i].ground - bottom[i] > lift) lift = c->wheel[i].ground - bottom[i];
    }
    /* which wheels are off the ground once the car is lifted, and the turning that would put them down */
    float want[3] = { 0, 0, 0 };
    int up = 0;
    if (bottom[0] - c->wheel[0].ground + lift > 0.0001f) { want[2] -= 1.57079637f; want[0] = -3.14159274f; up = 8; }
    if (bottom[1] - c->wheel[1].ground + lift > 0.0001f) { want[0] -= 3.14159274f; want[2] += 1.57079637f; up |= 4; }
    if (bottom[2] - c->wheel[2].ground + lift > 0.0001f) { want[0] += 3.14159274f; want[2] -= 1.57079637f; up |= 2; }
    if (bottom[3] - c->wheel[3].ground + lift > 0.0001f) { want[0] += 3.14159274f; want[2] += 1.57079637f; up |= 1; }
    if (!(c->up[1] > 0.1f)) { want[0] = -want[0]; want[2] = -want[2]; }
    float k = dt * 2.0f;
    if (!(k < 0) && !(k > 0.95f)) {
        float d = want[0] - c->angvel[0];
        if (!(fabsf(d) < 0.005f)) want[0] = dt * d * 2.0f + c->angvel[0];
        d = want[2] - c->angvel[2];
        if (!(fabsf(d) < 0.005f)) want[2] = dt * d * 2.0f + c->angvel[2];
    }
    for (int i = 0; i < 3; i++) c->pos[i] += (double)(c->normal[i] * lift);

    /* the plane the wheels stand on: the front contacts and the middle of the rear ones, each less its travel */
    float q[4][3], mid[3], e1[3], e2[3], n[3];
    for (int i = 0; i < 4; i++) {
        wheel_world(c, i, q[i]);
        q[i][1] = c->wheel[i].ground - c->wheel[i].travel;
    }
    for (int i = 0; i < 3; i++) {
        mid[i] = (q[2][i] + q[3][i]) * 0.5f;
        e1[i] = q[1][i] - q[0][i];
        e2[i] = q[0][i] - mid[i];
    }
    n[0] = e2[1] * e1[2] - e2[2] * e1[1];
    n[1] = e2[2] * e1[0] - e2[0] * e1[2];
    n[2] = e2[0] * e1[1] - e2[1] * e1[0];
    float l = sqrtf(dot3(n, n));
    if (l > 1e-9f)
        for (int i = 0; i < 3; i++) n[i] /= l;
    else { n[0] = 0; n[1] = 1; n[2] = 0; }

    /* the tipped body: turned about the pivot for the wheels that are down (the table at +0x488) */
    static const float pivot_x[16] = { 0, 0, 0, 0, 0, -0.5f, 0, -0.5f, 0, 0, 0.5f, 0.5f, 0, -0.5f, 0.5f, 0 };
    static const float pivot_z[16] = { 0, 0, 0, 0.5f, 0, 0, 0, 0.5f, 0, 0, 0, 0.5f, -0.5f, -0.5f, -0.5f, 0 };
    dyn_car t = *c;
    if (!(want[0] * want[0] < 1e-8f && want[1] * want[1] < 1e-8f && want[2] * want[2] < 1e-8f)) {
        float px = pivot_x[up] * c->track, pz = pivot_z[up] * c->wheelbase;
        for (int i = 0; i < 3; i++) t.pos[i] += (double)(c->fwd[i] * pz + c->right[i] * px);
        rotate_by(&t, want, dt);
        for (int i = 0; i < 3; i++) t.pos[i] += (double)(t.fwd[i] * -pz + t.right[i] * -px);
    }
    if (!snap && (sliding || !(dot3(c->up, n) > dot3(c->up, t.up)))) {
        /* still tipping toward the plane */
        memcpy(c->right, t.right, sizeof t.right);
        memcpy(c->up, t.up, sizeof t.up);
        memcpy(c->fwd, t.fwd, sizeof t.fwd);
        memcpy(c->pos, t.pos, sizeof t.pos);
        c->angvel[0] = want[0];
        c->angvel[2] = want[2];
        return;
    }
    /* the plane is within this step's reach: stand on it, heading kept */
    if (snap && n[1] < 0)
        for (int i = 0; i < 3; i++) n[i] = -n[i];   /* 0x470b3c (far) */
    float f[3] = { c->fwd[0], c->fwd[1], c->fwd[2] };
    if (n[1] > 0.0001f) f[1] = -(n[2] * f[2] + n[0] * f[0]) / n[1];
    l = sqrtf(dot3(f, f));
    if (l > 1e-9f) {
        for (int i = 0; i < 3; i++) f[i] /= l;
        memcpy(c->up, n, sizeof n);
        memcpy(c->fwd, f, sizeof f);
        c->right[0] = n[1] * f[2] - n[2] * f[1];
        c->right[1] = n[2] * f[0] - n[0] * f[2];
        c->right[2] = n[0] * f[1] - n[1] * f[0];
    }
    c->angvel[0] = c->angvel[2] = 0;
}

void dyn_place(dyn_car *c, const dyn_world *w)
{
    for (int i = 0; i < 4; i++) {
        float p[3], g;
        wheel_world(c, i, p);
        w->ground(w->user, p[0], p[1], p[2], &g, NULL);
        c->wheel[i].ground = c->wheel[i].last_ground = g;
        c->wheel[i].last_step = 0;
    }
}

/* 0x42f4c0: the gear to be in, given the one wanted - downshifts and the selector's limits */
static int gearbox(float thr, float speed, int gear, int mode)
{
    float kmh = fabsf(speed * 3.6f);
    if (mode == DYN_MODE_HOLD2 && gear > 2) return 2;
    if (mode == DYN_MODE_HOLD3 && gear > 3) return 3;
    if (gear == 2) return thr < 0.002f && kmh < 0.5f ? 1 : 2;
    if (gear == 3) {
        int r;
        if (thr > 0.875f && kmh < 60.0f) return 2;
        if (thr >= 0.3125f && thr <= 0.875f && kmh >= 12.0f && kmh <= 60.0f) r = (kmh - 60.0f) * 0.5625f * 0.0208333f * 0.875f < thr ? 1 : 0;
        else r = -1;
        if (r == 1) return 2;
        return kmh >= 12.0f ? 3 : 2;
    }
    if (gear == 4) {
        int r;
        if (thr > 0.87f && kmh < 98.0f) return 3;
        if (thr >= 0.25f && thr <= 0.875f && kmh >= 31.0f && kmh <= 98.0f) r = (kmh - 98.0f) * 0.625f * 0.0149254f * 0.875f < thr ? 1 : 0;
        else r = -1;
        if (r == 1) return 3;
        return kmh >= 31.0f ? 4 : 3;
    }
    return gear;
}

/* 0x42f640 */
static void engine(dyn_car *c, float thr, float speed, uint32_t flags, int reverse, int mode, float frame_dt)
{
    static const float ratio[5] = { 3.0f, 0.0f, 1.67f, 0.96f, 0.67f };   /* 0x4d5cc0 */
    dyn_engine *e = &c->engine;
    float aspeed = fabsf(speed), x = aspeed * 0.597384f * 60.0f, rpm;
    int moving = (flags & 6) == 0, forward;
    if (reverse) {
        forward = 0;
    } else {
        if (!e->gear) e->gear = 1;
        forward = e->gear;
    }
    if (mode == DYN_MODE_NEUTRAL || mode == DYN_MODE_0) {
        forward = 1;
        e->gear = 1;
    }
    if ((flags & DYN_ENGINE_ON) && moving && mode != DYN_MODE_NEUTRAL && mode != DYN_MODE_0) {
        if (forward) {
            float kmh = fabsf(speed * 3.6f);
            int g = e->gear;
            if (g == 1) {
                if (thr > 0.002f) g = 2;
            } else if (g == 2) {
                if (mode != DYN_MODE_HOLD2) {
                    if (thr < 0.0625f && kmh > 25.0f) {
                        g = 3;
                    } else {
                        int r;
                        if (thr >= 0.0625f && thr <= 0.875f && kmh >= 25.0f && kmh <= 62.0f) r = (kmh - 62.0f) * 0.8125f * 0.027027f * 0.875f < thr ? 1 : 0;
                        else r = -1;
                        if (r == 0 || kmh > 62.0f) g = 3;
                    }
                }
            } else if (g == 3) {
                if (mode != DYN_MODE_HOLD2 && mode != DYN_MODE_HOLD3) {
                    if (thr < 0.0625f && kmh > 40.0f) {
                        g = 4;
                    } else {
                        int r;
                        if (thr >= 0.0625f && thr <= 0.875f && kmh >= 40.0f && kmh <= 106.0f) r = (kmh - 106.0f) * 0.8125f * 0.0151515f * 0.875f < thr ? 1 : 0;
                        else r = -1;
                        if (r == 0 || kmh > 106.0f) g = 4;
                    }
                }
            }
            e->gear = gearbox(thr, speed, g, mode);
        }
        if (e->gear == 1) rpm = 1050.0f;
        else rpm = ratio[e->gear >= 0 && e->gear < 5 ? e->gear : 1] * x * 3.538f + 850.0f;
        e->mph = x * 1.67397f * 0.0166667f * 2.23694f;
    } else {
        float k = frame_dt * 2.0f;
        int ok = !(k < 0) && !(k > 0.95f);
        if (!(flags & DYN_ENGINE_ON)) {
            float d = -e->rpm;
            rpm = !ok || fabsf(d) < 0.005f ? 0 : frame_dt * d * 2.0f + e->rpm;
        } else if (thr < 0.002f) {
            float d = 1050.0f - e->rpm;
            rpm = !ok || fabsf(d) < 0.005f ? 1050.0f : d * frame_dt * 2.0f + e->rpm;
        } else {
            float want = thr * 4950.0f, d = want - e->rpm + 1050.0f;
            rpm = !ok || fabsf(d) < 0.005f ? want + 1050.0f : d * frame_dt * 2.0f + e->rpm;
            if (rpm > 6000.0f) rpm = 6000.0f;
        }
        float d = aspeed - e->mph;
        if (ok && !(fabsf(d) < 0.005f)) e->mph += frame_dt * d * 2.0f;
        else e->mph = aspeed;
    }
    float off = rpm - 3500.0f;
    e->rpm = rpm;
    e->power = (e->peak - e->coef * off * off) * e->health;
}

/* 0x46fe20 */
static void settle(dyn_car *c)
{
    float d = dot3(c->normal, c->up);
    if (!(fabsf(c->angvel[0]) < 0.628319f) || !(fabsf(c->angvel[2]) < 0.628319f) || !(fabsf(d) > 0.8f)) return;
    if (!(c->flags & 0x24) && d < 0) {
        if ((c->flags & DYN_ASSIST)) {
            /* at rest on its roof with the assist on: set back on its wheels */
            for (int i = 0; i < 3; i++) {
                c->up[i] = -c->up[i];
                c->right[i] = -c->right[i];
            }
        } else {
            /* 0x46ffb3: 0x42b790 destroys the car (game.c does it: c->wrecked), and it stops turning. (An entity with
             * flag 0x20 only stops: no retail vehicle seen has it) */
            c->wrecked = 1;
            c->angvel[0] = c->angvel[1] = c->angvel[2] = 0;
        }
    }
    c->flags &= ~(uint32_t)DYN_LANDED;
}

void dyn_init(dyn_car *c, float mass, float peak_power, float suspension, float drag, const float fl[3], const float fr[3],
              const float rl[3], const float rr[3])
{
    memset(c, 0, sizeof *c);
    c->right[0] = c->up[1] = c->fwd[2] = 1.0f;
    c->height = 1.5f;
    c->mass = mass;                               /* 0x4716f0 */
    c->inv_mass = mass > 0.0001f ? 1.0f / mass : 0;
    c->inv_speed = 1e30f;
    c->direction = 1.0f;
    c->mode = DYN_MODE_DRIVE;
    c->drag = drag;
    c->power_scale = 1.0f;
    c->flags = DYN_ARCADE | DYN_ENGINE_ON;        /* 0x471df0: or 0x1001 */
    c->surface = 2;
    c->normal[1] = 1.0f;
    c->load = 9.8f;
    const float *wp[4] = { fl, fr, rl, rr };
    for (int i = 0; i < 4; i++) {
        c->wheel[i].grip = 1.0f;                  /* 0x42faf0 */
        c->wheel[i].rolling = 1.0f;
        c->wheel[i].x = wp[i][0];
        c->wheel[i].y = wp[i][1];   /* 0x42fbc0: also the wheel's radius - its centre's height in the car */
        c->wheel[i].z = wp[i][2];
    }
    float d[3] = { fl[0] - fr[0], fl[1] - fr[1], fl[2] - fr[2] }, e[3] = { fr[0] - rl[0], fr[1] - rl[1], fr[2] - rl[2] };
    c->track = sqrtf(dot3(d, d));                 /* 0x471df0: front pair apart; a front wheel to a rear */
    c->wheelbase = sqrtf(dot3(e, e));
    c->turn = 1.0f / (c->wheelbase * 2.0f);
    c->pivot = rl[2];
    c->yaw_gain = 2.65618f / c->wheelbase;
    c->engine.gear = 1;                           /* 0x42f330 */
    c->engine.peak = peak_power;
    c->engine.coef = peak_power * 8.16327e-08f;   /* 0x42f460 */
    c->engine.health = 1.0f;
    c->engine.rpm = 1050.0f;
    c->suspension = suspension;
    c->brake = c->inv_mass * 2300.0f;             /* 0x4304f0, outside multiplayer */
}

void dyn_keys(dyn_car *c, int up, int down, int right, int left, float dt)
{
    /* 0x481d00. The throttle steps are per frame in the original, whatever the frame's length */
    float *t = c->key_time;
    if (up) {
        t[0] += dt;
        if (t[0] > 3.0f) t[0] = 3.0f;
        c->throttle += (1.0f - t[0] * 0.333333f) * 0.4f;
    } else {
        t[0] = 0;
    }
    if (down) {
        t[1] += dt;
        if (t[1] > 3.0f) t[1] = 3.0f;
        c->throttle -= (1.0f - t[1] * 0.333333f) * 0.5f;
    } else {
        t[1] = 0;
    }
    if (right) {
        t[2] += dt;
        if (t[2] > 3.0f) t[2] = 3.0f;
        c->steer = -sqrtf(t[2] * 0.333333f);
    } else {
        t[2] = 0;
    }
    if (left) {
        t[3] += dt;
        if (t[3] > 3.0f) t[3] = 3.0f;
        c->steer = sqrtf(t[3] * 0.333333f);
    } else {
        t[3] = 0;
    }
    if (!up && !down) c->throttle = 0;
    if (!right && !left) c->steer = 0;
    if (c->throttle > 0.9999f) c->throttle = 0.9999f;
    if (c->throttle < -0.9999f) c->throttle = -0.9999f;
    if (c->steer > 0.9999f) c->steer = 0.9999f;
    if (c->steer < -0.9999f) c->steer = -0.9999f;
}

void dyn_step(dyn_car *c, const dyn_world *w, float dt, float frame_dt)
{
    uint32_t flags = c->flags, old;
    float speed = 0, acc[3];
    collide(c, w, dt);     /* 0x472890: its answer is not looked at; the step goes on */
    settle(c);
    if (c->flags & DYN_DEAD_MASK) c->throttle = -1.0f;
    core(c, w, dt, &flags, &speed, acc);
    memcpy(c->acc, acc, sizeof acc);
    c->speed = fabsf(speed);
    c->inv_speed = c->speed > 0.0001f ? 1.0f / c->speed : 1e30f;
    if (flags & DYN_AIRBORNE) {
        c->flags = flags;
        for (int i = 0; i < 4; i++) wheel_step(c, w, i, 1, 0);
        engine(c, c->throttle, c->speed, c->flags, c->direction < 0, c->mode, frame_dt);
        return;
    }
    old = c->flags;
    /* 0x472360 at 0x4725a6: landing more than 35 below the last ground stood on destroys the car (wreck.c) */
    if ((old & DYN_AIRBORNE) && !(old & DYN_DEAD_MASK) && (double)c->last_ground - c->pos[1] > 35.0) c->fell = 1;
    c->flags = flags;
    float q[3] = { (float)c->pos[0], (float)c->pos[1], (float)c->pos[2] }, ground;
    if (c->up[1] < 0)
        for (int i = 0; i < 3; i++) q[i] += c->up[i] * c->height;
    dyn_surface s;
    c->surface = w->surface(w->user, q[0], q[2], &s);
    w->ground(w->user, q[0], q[1], q[2], &ground, c->normal);
    c->load = c->normal[1] * c->normal[1] * c->normal[1] * 9.8f;
    if (!(c->flags & DYN_AIRBORNE)) c->last_ground = ground;
    attitude(c, w, acc, (old & 0x202) != 0, 0, dt);
    if ((flags & DYN_SLIDING) && !(old & DYN_DEAD_MASK)) c->flags |= DYN_SLIDING;   /* 0x475c10 */
    else c->flags &= ~(uint32_t)DYN_SLIDING;
    if (speed > 7.65f) c->wear[c->surface & 7] += dt;   /* 0x472814: forward above 7.65 - the surface's damage (wreck.c) */
    engine(c, c->throttle, speed, flags, c->direction < 0, c->mode, frame_dt);
}

/* ---- the body against the terrain (0x47a8d0, 0x472890) ---- */

void dyn_outline(dyn_car *c, const float f[12])
{
    /* 0x494720 turns COLP's three groups round (widths, heights, lengths, each least first) and 0x471df0 takes:
     * the outer widths, the outer lengths, the mean of the two inner heights - and the greatest height for +0x34 */
    float mid = (f[9] + f[10]) * 0.5f;
    const float p[4][3] = { { f[7], mid, f[3] }, { f[4], mid, f[3] }, { f[4], mid, f[0] }, { f[7], mid, f[0] } };
    memcpy(c->corner, p, sizeof p);
    c->height = f[8];
    c->box_lo[0] = f[7]; c->box_lo[1] = f[10]; c->box_lo[2] = f[3];     /* 0x47a810 */
    c->box_hi[0] = f[4]; c->box_hi[1] = f[8]; c->box_hi[2] = f[0];
}

static float under(const dyn_world *w, const float p[3])
{
    float ground;
    if (w->terrain) w->terrain(w->user, p[0], p[2], &ground, NULL);   /* 0x47a8d0 asks 0x491f00: the terrain only */
    else w->ground(w->user, p[0], p[1], p[2], &ground, NULL);
    return ground - p[1];
}

/* 0x47a8d0: the four points are carried along their own velocities through the step, in up to seven pieces; the
 * first to go under the ground is traced back to the surface (by halving, to within 0.01) and becomes the contact.
 * A point already under the ground at the start is walked back along its velocity first, and left out of the
 * frame if that does not bring it out */
static int terrain_contact(dyn_car *c, const dyn_world *w, float dt)
{
    float p[4][3], v[4][3], prev[4][3], lo[3], hi[3];
    int off[4] = { 0, 0, 0, 0 };
    for (int k = 0; k < 4; k++) {
        const float *r = c->corner[k];
        /* 0x452740, and 0x471bb0: the velocity of a point of the body, v + R (r x w) */
        float t[3] = { r[1] * c->angvel[2] - r[2] * c->angvel[1], r[2] * c->angvel[0] - r[0] * c->angvel[2], r[0] * c->angvel[1] - r[1] * c->angvel[0] };
        for (int i = 0; i < 3; i++) {
            p[k][i] = (float)c->pos[i] + c->right[i] * r[0] + c->up[i] * r[1] + c->fwd[i] * r[2];
            v[k][i] = c->right[i] * t[0] + c->up[i] * t[1] + c->fwd[i] * t[2] + c->vel[i];
            prev[k][i] = p[k][i];
        }
    }
    int pieces = (int)(c->speed * dt) + 1;
    if (pieces > 7) pieces = 7;
    float h = dt / (float)pieces;       /* the table at 0x4a6864: 1, 1/2 .. 1/7 */
    for (int step = 0; step < pieces + 1; step++) {
        for (int k = 0; k < 4; k++) {
            if (off[k]) continue;
            float d0 = under(w, p[k]), d;
            if (d0 < 0) {
                /* above the ground: remember where, and move on */
                memcpy(prev[k], p[k], sizeof prev[k]);
                for (int i = 0; i < 3; i++) p[k][i] += v[k][i] * h;
                continue;
            }
            memcpy(lo, p[k], sizeof lo);
            if (step == 0) {
                memcpy(hi, p[k], sizeof hi);
                d = d0;
                for (int n = 0; !(d < 0) && !(d0 < d); ) {
                    for (int i = 0; i < 3; i++) hi[i] -= v[k][i] * h;
                    d = under(w, hi);
                    if (++n >= 50) break;
                }
                if (d > 0) { off[k] = 1; continue; }
            } else {
                memcpy(hi, prev[k], sizeof hi);
                d = -1.0f;
            }
            if (d < -0.01f) {
                for (int n = 0; n < 50; n++) {
                    float mid[3] = { lo[0] * 0.5f + hi[0] * 0.5f, lo[1] * 0.5f + hi[1] * 0.5f, lo[2] * 0.5f + hi[2] * 0.5f };
                    d = under(w, mid);
                    memcpy(d <= 0 ? hi : lo, mid, sizeof mid);
                    if (d < 0 && d > -0.01f) break;
                }
            }
            c->contact.valid = 1;
            c->contact.other = 0;
            c->contact.time = (float)step * h;
            for (int i = 0; i < 3; i++) {
                c->contact.vel[i] = -v[k][i];
                c->contact.r[i] = c->corner[k][i];
            }
            float ground;
            if (w->terrain) w->terrain(w->user, hi[0], hi[2], &ground, c->contact.n);   /* 0x491bf0 */
            else w->ground(w->user, hi[0], hi[1], hi[2], &ground, c->contact.n);
            return 1;
        }
    }
    return 0;
}

static void spin_cap(float w[3], int axis, float most)
{
    float a = w[axis];
    if (a > most || a < -most) {
        float k = (a > 0 ? most : -most) / a;
        for (int i = 0; i < 3; i++) w[i] *= k;
    }
}

/* 0x472890. Against the ground, or something that does not move: the velocity is mirrored in the surface and loses
 * up to three quarters of itself, a gentle touch just pushes the car off at 4 units a second, and the hit twists
 * the car about the point that touched */
static void collide(dyn_car *c, const dyn_world *w, float dt)
{
    if (!c->contact.valid) {
        if (!terrain_contact(c, w, dt)) { c->flags &= ~(uint32_t)DYN_TOUCHING; return; }
        if (c->flags & DYN_TOUCHING) return;       /* (the contact stays and is answered next step) */
        c->flags |= DYN_TOUCHING;
    }
    const float *n = c->contact.n, *r = c->contact.r;
    float v[3], twist[3];
    if (c->contact.other == 1) {
        /* something that moves: the two share their momentum, and this car leaves the common velocity with half
         * of what it had across the face and half of what it had along it - or at 4 a second, if that is less */
        float m1 = c->mass, m2 = c->contact.other_mass, common[3], d[3], wv[3];
        for (int i = 0; i < 3; i++) {
            common[i] = (c->contact.other_vel[i] * m2 + c->vel[i] * m1) / (m1 + m2);
            d[i] = c->vel[i] - common[i];
        }
        float s = -dot3(d, n);
        for (int i = 0; i < 3; i++) wv[i] = n[i] * s + d[i] * 0.5f;
        if (dot3(wv, wv) < 16.0f)
            for (int i = 0; i < 3; i++) wv[i] = n[i] * 4.0f;
        for (int i = 0; i < 3; i++) v[i] = common[i] + wv[i];
        const float *q = c->contact.vel;
        float up_q = dot3(c->up, q), scale = 1.0f / (r[2] * r[2] + r[0] * r[0]);
        twist[0] = up_q * r[2] * scale;
        twist[1] = (dot3(c->fwd, q) * r[0] - dot3(c->right, q) * r[2]) * scale;
        twist[2] = -(up_q * r[0]) * scale;
    } else {
        float keep = 1.0f;
        if (c->speed > 0.0001f) {
            float along = dot3(n, c->vel) * c->inv_speed;
            keep = along * along * -0.75f + 1.0f;
            if (keep > 1.0f) keep = 1.0f;
            else if (keep < 0.25f) keep = 0.25f;
        }
        float twice = dot3(n, c->vel) * -2.0f;
        for (int i = 0; i < 3; i++) v[i] = (n[i] * twice + c->vel[i]) * keep;
        if (dot3(v, v) > 16.0f) {
            if (!c->contact.other) c->hit = 1;     /* "vtcoll.wav", and damage (0x45d7c0: not rebuilt) */
        } else if (c->contact.other || (!(c->flags & DYN_AIRBORNE) && c->up[1] > 0)) {
            for (int i = 0; i < 3; i++) v[i] = n[i] * 4.0f;
        }
        if (v[1] > 1.0f) v[1] *= 0.2f;
        float up_n = dot3(c->up, n), scale = c->speed * 0.1f;
        twist[0] = up_n * r[2] * scale;
        twist[1] = (dot3(c->fwd, n) * r[0] - dot3(c->right, n) * r[2]) * scale;
        twist[2] = -(up_n * r[0]) * scale;
    }
    if (!(c->flags & DYN_LANDED)) {
        float av[3];
        for (int i = 0; i < 3; i++) av[i] = twist[i] * c->yaw_gain + c->angvel[i];
        spin_cap(av, 0, 1.5707964f);
        spin_cap(av, 1, 3.1415927f);
        spin_cap(av, 2, 0.7853982f);
        memcpy(c->angvel, av, sizeof av);
    }
    memcpy(c->vel, v, sizeof v);
    c->speed = sqrtf(dot3(v, v));
    c->inv_speed = c->speed > 0.0001f ? 1.0f / c->speed : 1e30f;
    for (int i = 0; i < 3; i++) c->pos[i] = (double)(float)(dt * v[i] + c->pos[i]);
    if ((c->flags & DYN_AIRBORNE) && c->last_ground - (float)c->pos[1] > 35.0f) c->fell = 1;   /* 0x4733a7 (wreck.c) */
    rotate_by(c, c->angvel, dt);                   /* 0x471d40 */
    c->contact.valid = 0;                          /* 0x469b80 */
}

/* ---- what the computer's drivers ask of the car ---- */

static void coarse(dyn_car *c, const dyn_world *w, float dt);

void dyn_predict(dyn_car *c, const dyn_world *w, float dt)
{
    uint32_t flags;
    float speed, acc[3];
    if (c->far) { coarse(c, w, dt); return; }      /* 0x473590: 0x42b810 -> 0x474750 (far) */
    core(c, w, dt, &flags, &speed, acc);
}

float dyn_friction(const dyn_car *c, const dyn_world *w) { return friction(c, w); }
float dyn_grip_sum(const dyn_car *c) { return sum_grip(c); }

/* 0x474eb0: the largest throttle (dir = 1) or brake (dir = -1) that does not break the tyres loose, found by six
 * halvings against the drive force (0x474bf0). Skipped for a car far from the camera (0x42b810: c->far, far.c),
 * which gets dir itself */
float dyn_max_throttle(dyn_car *c, const dyn_world *w, float dir)
{
    if (c->heli) return dir;                       /* 0x474ecc: class 9 hands back its argument (heli.c) */
    if (c->far) return dir;                        /* 0x474ec6: 0x42b810, far from the camera (far.c) */
    float cur = dir * 0.5f, step = cur, best = 0;
    for (int i = 0; i < 6; i++) {
        int spin = 0;
        step *= 0.5f;
        drive(c, w, cur, 0, c->fwd, c->flags, &spin);
        if (spin) {
            cur -= step;
        } else {
            best = cur;
            cur += step;
        }
    }
    return best;
}

/* 0x474fb0: how far the wheel may be turned at this speed before the tyres let go, 0 .. 1 */
float dyn_max_steer(const dyn_car *c, const dyn_world *w)
{
    float sum = sum_grip(c), flat = sum * 7.84f;
    float hold = friction(c, w) * c->load * c->suspension * sum * 0.25f, r;
    if (c->heli) return 1.0f;                      /* 0x474fe5: class 9 (heli.c) */
    if (c->far) return 1.0f;                       /* 0x474fdf: 0x42b810, far from the camera (far.c) */
    if (c->speed < 0.0001f) return 1.0f;
    float turn = c->turn * c->speed * c->speed;
    r = turn > flat ? hold / flat : hold / turn;
    return r > 1.0f ? 1.0f : r;
}


/* ---- the coarse step for a car far from the camera (the "far" work; 0x429c70 -> 0x473440, far.c chooses) ---- */

/* 0x474750: one step of the whole frame with no wheels, no terrain and no collisions. The car goes where it points
 * at its speed, pushed along by 0x474bf0 and across by the yaw rate 0x4759b0 asks for (0x471730), then is laid level
 * on its normal (0x452170 - the coarse step keeps that at (0, 1, 0)) and turned about its middle by yaw x dt
 * (0x451820, 0x4527c0). Neither the grip flags 0x474bf0 / 0x4759b0 hand back nor the fade are looked at. Also the
 * drivers' look ahead for a far car (0x473590), on a copy */
static void coarse(dyn_car *c, const dyn_world *w, float dt)
{
    float thr = c->throttle;
    if (c->ebrake || !c->mode) thr = -1.0f;                  /* 0x474764 */
    if (thr < 0 && c->brake_boost) thr *= 2.0f;              /* 0x474788: strictly below 0 (bits above 0x80000000) */
    c->flags &= 0xfffffdf9u;                                 /* 0x4747b6: not sliding, not in the air, not landed */
    c->angvel[0] = c->angvel[1] = c->angvel[2] = 0;          /* 0x4747c3 */
    float s = c->speed;
    if (s == 0 && !(thr > 0)) {                              /* 0x4747ec: standing and not driven: nothing moves */
        c->vel[0] = c->vel[1] = c->vel[2] = 0;
        c->speed = 0;
        return;
    }
    float F[3] = { c->fwd[0], c->fwd[1], c->fwd[2] }, vel0[3] = { c->vel[0], c->vel[1], c->vel[2] };
    if (dot3(vel0, F) < 0) s = -s;                           /* 0x47489b */
    int spin = 0;
    float fade = 1.0f;
    /* 0x4748d5: the throttle as set (+0xe4), not the brake made of it above; not tilted; the flags as now */
    float push = drive(c, w, c->throttle, 0, F, c->flags, &spin);
    float yaw = steering(c, w, s, &spin, &fade);             /* 0x4748f4 */
    float P[3] = { (float)c->pos[0], (float)c->pos[1], (float)c->pos[2] }, Q[3], V[3], A[3];
    float k = -(yaw * s);                                    /* 0x47497b */
    for (int i = 0; i < 3; i++) {
        Q[i] = P[i];
        V[i] = F[i] * s;
        A[i] = c->right[i] * k + F[i] * push;
    }
    for (int i = 0; i < 3; i++) {                            /* 0x471730 */
        float da = A[i] * dt;
        Q[i] += (da * 0.5f + V[i]) * dt;
        V[i] += da;
    }
    if (thr < 0 && dot3(vel0, V) < 0) {                      /* 0x4749f7: braked through a stop */
        V[0] = V[1] = V[2] = 0;
        s = 0;
        memcpy(Q, P, sizeof Q);
    } else {
        s = sqrtf(dot3(V, V));                               /* 0x474ab0 */
        if (!(thr > 0) && !(s >= 1.0f)) {                    /* 0x474ab8: not driven and under 1: stopped */
            s = 0;
            V[0] = V[1] = V[2] = 0;
        } else if (dot3(V, F) < 0) {
            s = -s;                                          /* 0x474b16 */
        }
    }
    /* 0x452170(normal, F): right = unit(n x F), up = n, forward = right x n */
    const float *u = c->normal;
    float r[3] = { u[1] * F[2] - u[2] * F[1], u[2] * F[0] - u[0] * F[2], u[0] * F[1] - u[1] * F[0] };
    float l = (float)(1.0 / sqrt((double)dot3(r, r)));      /* 0x4529a0 */
    for (int i = 0; i < 3; i++) r[i] *= l;
    memcpy(c->right, r, sizeof r);
    memcpy(c->up, u, sizeof c->up);
    c->fwd[0] = r[1] * u[2] - r[2] * u[1];
    c->fwd[1] = r[2] * u[0] - r[0] * u[2];
    c->fwd[2] = r[0] * u[1] - r[1] * u[0];
    /* 0x451820(-(yaw x dt)) in front of it (0x4527c0) */
    float ang = -(yaw * dt), sn = sinf(ang), cs = cosf(ang);
    const float ry[3][3] = { { cs, 0, -sn }, { 0, 1, 0 }, { sn, 0, cs } };
    rows_mul(ry, c->right, c->up, c->fwd);
    for (int i = 0; i < 3; i++) c->pos[i] = (double)Q[i];
    memcpy(c->vel, V, sizeof V);
    c->angvel[1] = yaw;                                      /* 0x4748f1: 0x4759b0 wrote it to +0xcc */
    c->speed = s;                                            /* signed here; 0x473440 keeps its size */
}

void dyn_coarse(dyn_car *c, const dyn_world *w, float dt)
{
    /* 0x473440 */
    c->flags &= ~(uint32_t)DYN_SLIDING;                      /* 0x475c10(ent, flags, 0) (and the rear tyres' 0x4301f0) */
    if (!(c->flags & DYN_COARSE)) {
        c->normal[0] = c->normal[2] = 0;                     /* 0x473473: the first coarse step lays the car level */
        c->normal[1] = 1.0f;
        c->load = 9.8f;
    }
    coarse(c, w, dt);
    float s = c->speed;
    c->speed = fabsf(s);                                     /* 0x4734d9 */
    c->inv_speed = c->speed > 0.0001f ? 1.0f / c->speed : 1e30f;
    c->surface = 2;                                          /* 0x47350a */
    c->normal[0] = c->normal[2] = 0;
    c->normal[1] = 1.0f;
    c->flags |= DYN_COARSE;                                  /* 0x47353d */
    /* 0x42f640(engine, +0xe4, the signed speed, the flags, +0xe8 < 0, +0x104) with the frame's whole dt */
    engine(c, c->throttle, s, c->flags, c->direction < 0, c->mode, dt);
}

void dyn_uncoarse(dyn_car *c, const dyn_world *w, float frame_dt)
{
    /* 0x475b40: set down on the ground under its place with that ground's normal, then 0x470030(ent, 0, 0, 1, dt) */
    float ground, zero[3] = { 0, 0, 0 };
    w->ground(w->user, (float)c->pos[0], (float)c->pos[1], (float)c->pos[2], &ground, c->normal);
    c->pos[1] = ground;
    attitude(c, w, zero, 0, 1, frame_dt);
    c->flags &= ~(uint32_t)DYN_COARSE;                       /* 0x475bf1 */
}
