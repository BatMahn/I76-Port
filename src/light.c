/*
 * light.c - night lights (I76.EXE 0x43a1f0, 0x43a4d0, 0x43a7c0, 0x43aa90; light.h) and the VDF's VLOC records.
 */
#include "light.h"

#include <math.h>
#include <string.h>

#include "bwd2.h"

void light_init(light_set *L, int day)
{
    memset(L, 0, sizeof *L);
    L->day = day;
}

/* 0x43a1f0(entity, kind, range, angle, dir, offset) */
int light_add(light_set *L, int spot, float range, float angle, const float dir[3], const float pos[3])
{
    if (L->day == 1 || L->n >= LIGHT_MAX) return -1;
    light_rec *r = &L->rec[L->n];
    memset(r, 0, sizeof *r);
    /* the range at least 20, the angle within 10 .. 90 degrees (integer compares of the float bits) */
    if (!(range >= 20.0f)) range = 20.0f;
    if (!(angle >= 0.17453292f)) angle = 0.17453292f;
    if (angle > 1.5707964f) angle = 1.5707964f;
    /* fldln2, fyl2x: ln((cos a + 1) x 0.5); 0x4968d0 = floor (control word 0x173f: rounding down) */
    r->exponent = (float)floor(-0.69315 / log(((double)cosf(angle) + 1.0) * 0.5));
    r->spot = spot == 1;
    r->inv_r2 = 1.0f / (range * range);
    r->range = range;
    for (int k = 0; k < 3; k++) {
        r->pos[k] = pos[k];
        r->dir[k] = r->spot && dir ? -dir[k] : 0.0f;   /* kind 1 keeps the direction negated, kind 0 zeros */
    }
    return L->n++;
}

/* 0x43d180's question for a sphere in eye space: wholly outside the view? (the port's own planes: near, far and the
 * four sides of the picture; the original reads its camera's plane table, the side planes with the radius x 1.1) */
static int outside(const swr_camera *c, int w, int h, float far, const float e[3], float r)
{
    if (e[2] + r < c->znear || e[2] - r > far) return 1;
    float ax = 1.0f / c->focal, ay = ax * (float)h / (float)w;
    float nx = 1.0f / sqrtf(1.0f + ax * ax), ny = 1.0f / sqrtf(1.0f + ay * ay);
    float rr = r * 1.1f;
    if ((ax * e[2] - e[0]) * nx < -rr || (ax * e[2] + e[0]) * nx < -rr) return 1;
    if ((ay * e[2] - e[1]) * ny < -rr || (ay * e[2] + e[1]) * ny < -rr) return 1;
    return 0;
}

/* 0x43a4d0: every light that is on, in list order, whose sphere of three times its range is not wholly outside the
 * view, until 24 are found (the original also moves a light less than 25 above the ground up by 25 into +0x60 and
 * notes -25 at +0x2c - only 0x43b050, the shadows' light, reads those) */
void light_frame(light_set *L, const swr_camera *c, int w, int h, float far)
{
    if (L->day == 1) return;
    L->nvis = 0;
    for (int i = 0; i < L->n && L->nvis < LIGHT_VISIBLE; i++) {
        const light_rec *r = &L->rec[i];
        float d[3] = { r->pos[0] - c->pos[0], r->pos[1] - c->pos[1], r->pos[2] - c->pos[2] }, e[3];
        e[0] = d[0] * c->right[0] + d[1] * c->right[1] + d[2] * c->right[2];
        e[1] = d[0] * c->up[0] + d[1] * c->up[1] + d[2] * c->up[2];
        e[2] = d[0] * c->fwd[0] + d[1] * c->fwd[1] + d[2] * c->fwd[2];
        if (outside(c, w, h, far, e, r->range * 3.0f)) continue;
        L->vis[L->nvis++] = i;
    }
}

/* the spot's falloff ((1 - c) / 2)^exponent, 0 at or under 0.001 (x87 fyl2x / f2xm1 / fscale: a power) */
static double spot_falloff(double s, double exponent)
{
    return s > 0.001 ? pow(s, exponent) : 0.0;
}

/* 0x43a7c0: each visible light's strength at the object's place - 1 / (1 + d^2 / range^2), for a spot times its
 * falloff toward the object - and a list kept the way the original keeps it: up to min(visible, 4) + 1 entries,
 * the least moved to slot 0 after every insertion and the last slot dropped once the list is full (so a stronger
 * light arriving at a full list is the one dropped, as the code has it) */
void light_pick(light_set *L, const float pos[3])
{
    L->nsel = 0;
    if (L->day == 1) return;
    int max = (L->nvis < 4 ? L->nvis : 4) + 1, n = 0;
    double val[6];
    int who[6];
    val[0] = -1.0000000200408773e+20;
    for (int i = 0; i < L->nvis; i++) {
        const light_rec *r = &L->rec[L->vis[i]];
        float d[3] = { pos[0] - r->pos[0], pos[1] - r->pos[1], pos[2] - r->pos[2] };
        double d2 = (double)(d[1] * d[1] + d[2] * d[2] + d[0] * d[0]);
        double v = 1.0 / (d2 * r->inv_r2 + 1.0);
        if (r->spot) {
            double k = 1.0 / (sqrt(d2) + 0.5);
            double c = (double)((float)(d[0] * k) * r->dir[0] + (float)(d[1] * k) * r->dir[1] + (float)(d[2] * k) * r->dir[2]);
            v = spot_falloff((1.0 - c) * 0.5, r->exponent) * v;
        }
        if (!(max > n) && !(val[0] < v)) continue;
        val[n] = v;
        who[n] = L->vis[i];
        n++;
        int least = 0;
        for (int k = 1; k < n; k++)
            if (val[k] < val[least]) least = k;
        double tv = val[0];
        int tw = who[0];
        val[0] = val[least]; who[0] = who[least];
        val[least] = tv; who[least] = tw;
        if (max == n) n--;
    }
    L->nsel = n;
    for (int k = 0; k < n; k++) L->sel[k] = who[k];
}

/* 0x43aa90, night: the moon's share, then per picked light 1 / (1 + d^2 / range^2) times - for a point light - the
 * normal against the way from the light to the vertex (through 1 / (|d| + 0.5)) x 0.75, never below 0; for a spot
 * the normal against its direction (nothing if that is not positive) x the falloff x 1.25; plus the ambient, at
 * most 1. No haze by night */
float light_shade(const light_set *L, const float v[3], const float n[3], float sun, float ambient)
{
    float sum = sun;
    for (int k = 0; k < L->nsel; k++) {
        const light_rec *r = &L->rec[L->sel[k]];
        float d[3] = { v[0] - r->pos[0], v[1] - r->pos[1], v[2] - r->pos[2] };
        float d2 = d[1] * d[1] + d[2] * d[2] + d[0] * d[0];
        float att = 1.0f / (d2 * r->inv_r2 + 1.0f), term;
        float inv = 1.0f / (sqrtf(d2) + 0.5f);
        if (!r->spot) {
            term = (n[0] * d[0] * inv + n[1] * d[1] * inv + n[2] * d[2] * inv) * att * 0.75f;
            if (term < 0) term = 0;
        } else {
            float t0 = -(n[0] * r->dir[0] + n[1] * r->dir[1] + n[2] * r->dir[2]);
            if (t0 <= 0) term = 0;
            else {
                double c = (double)(d[0] * inv * r->dir[0] + d[1] * inv * r->dir[1] + d[2] * inv * r->dir[2]);
                att *= (float)spot_falloff((1.0 - c) * 0.5, r->exponent);
                term = t0 * att * 1.25f;
            }
        }
        sum += term;
    }
    float s = ambient + sum;
    return s < 1.0f ? s : 1.0f;
}

int light_vloc(const uint8_t *vdf, size_t len, uint32_t type, float m[12])
{
    bwd2_chunk ch[256];
    int n = bwd2_chunks(vdf, len, ch, 256);
    for (int i = 0; i < n && i < 256; i++) {
        if (strcmp(ch[i].tag, "VLOC")) continue;
        for (size_t at = 0; at + 52 <= ch[i].size; at += 52) {
            if (bwd2_u32(ch[i].data + at) != type) continue;
            for (int k = 0; k < 12; k++) m[k] = bwd2_f32(ch[i].data + at + 4 + 4 * (size_t)k);
            return 0;
        }
    }
    return -1;
}
