/*
 * shadow.c - the shadows of the world objects (I76.EXE 0x43b690, 0x43b050, 0x4a3870, 0x4a35c0, 0x452480, 0x451a30;
 * shadow.h). scene.c walks the objects and their parts (0x424b90, 0x4a3c20, 0x4a36f0 / 0x4a3a80) and draws the
 * polygons; this file has the arithmetic.
 */
#include "shadow.h"

#include <math.h>
#include <string.h>

/* ---- 0x43b690: the shadow colours ---- */

/* 0x43baf0(h, s, v, *r, *g, *b): h in degrees, -1 for no hue */
static void hsv_rgb(float h, float s, float v, float *r, float *g, float *b)
{
    if (fabsf(s) < 0.0001f) {
        if (h == -1.0f) *r = *g = *b = v;   /* cmp eax, 0xbf800000: otherwise nothing is written */
        return;
    }
    union { float f; int32_t i; } hb = { h };
    if (hb.i >= 0x43b3fffd) h = 0;          /* integer compare of the bits: at or over 360 */
    float hh = h * 0.0166666675f;           /* 0x4a5f38, stored as a float */
    int i = (int)floor((double)hh);         /* 0x4968d0 then ftol */
    double f = (double)hh - (double)i;
    float p = v * (1.0f - s), q = (float)((1.0 - s * f) * v), t = (float)((1.0 - s * (1.0 - f)) * v);
    switch (i) {
    case 0: *r = v; *g = t; *b = p; break;
    case 1: *r = q; *g = v; *b = p; break;
    case 2: *r = p; *g = v; *b = t; break;
    case 3: *r = p; *g = q; *b = v; break;
    case 4: *r = t; *g = p; *b = v; break;
    case 5: *r = v; *g = p; *b = q; break;
    default: break;                          /* ja 0x43bc9b: nothing written */
    }
}

void shadow_table(uint8_t dark[256], const uint8_t *pal)
{
    /* 0x43bcc0: the palette as floats at 0x5ae550 (each byte x 0.00392157) */
    float pf[256][3];
    for (int i = 0; i < 256; i++)
        for (int k = 0; k < 3; k++) pf[i][k] = (float)((double)pal[i * 3 + k] * (double)0.00392157f);
    int idx = 0;   /* [esp+0x34]: not reset between colours */
    for (int c = 0; c < 256; c++) {
        float r = pf[c][0], g = pf[c][1], b = pf[c][2];
        float mx = r, mn = r;
        if (g > r) mx = g;
        if (mx < b) mx = b;
        if (g < r) mn = g;
        if (mn > b) mn = b;
        float s = fabsf(mx) > 0.0001f ? (mx - mn) / mx : 0.0f, delta = mx - mn, h;
        if (fabsf(s) < 0.0001f) h = -1.0f;
        else {
            double hd;
            if (fabsf(r - mx) < 0.0001f) hd = ((double)g - b) / delta;
            else if (fabsf(g - mx) < 0.0001f) hd = ((double)b - r) / delta + 2.0;
            else hd = ((double)r - g) / delta + 4.0;
            h = (float)hd;
            h = h * 60.0f;
            if (h < 0) h += 360.0f;
        }
        /* the sixteen brightening steps (0x5af150's rows): value + 0.35 at most to 0.95, a sixteenth at a time; the
         * value after the last step, still in the FPU, less 0.6 and not below 0, is the shadow's */
        float step = 0.35f;
        if ((double)mx + (double)0.35f > (double)0.95f) step = 0.95f - mx;
        step = step * 0.0625f;
        float v = mx;
        for (int k = 0; k < 15; k++) v = (float)((double)step + v);
        double last = (double)step + v;
        float vs = (float)(last - (double)0.6f);
        if (vs < 0) vs = 0;
        float or_ = r, og = g, ob = b;
        hsv_rgb(h, s, vs, &or_, &og, &ob);
        /* the nearest palette entry by squared distance, the first of equals (best starts at 1e6) */
        float best = 1e6f;
        for (int i = 0; i < 256; i++) {
            double dr = (double)or_ - pf[i][0], dg = (double)og - pf[i][1], db = (double)ob - pf[i][2];
            double d2 = dr * dr + dg * dg + db * db;
            if (d2 < best) { best = (float)d2; idx = i; }
        }
        dark[c] = (uint8_t)idx;
    }
}

/* ---- 0x43b050: the light that casts the shadows ---- */

void shadow_light(float out[3], int day, const float sun[3], float strength, const light_set *L, const msn_mission *m,
                  const float p[3])
{
    memcpy(out, sun, 3 * sizeof *out);
    if (day == 1 || !L) return;
    float best = 0, bestw = 1, bp[3] = { 0, 0, 0 };
    int found = 0;
    float thr = strength * 1.5f;   /* 0x4d6864 x 1.5 (0x4a5ec8) */
    for (int i = 0; i < L->nvis; i++) {
        const light_rec *r = &L->rec[L->vis[i]];
        /* 0x43a4d0: +0x60 = the light's world place, raised by 25 (and +0x2c = -25) when less than 25 over the ground */
        float lp[3] = { r->pos[0], r->pos[1], r->pos[2] }, c2c = 0;
        if (m && lp[1] - msn_height(m, lp[0], lp[2]) < 25.0f) { lp[1] += 25.0f; c2c = -25.0f; }
        float d[3] = { lp[0] - p[0], lp[1] - p[1], lp[2] - p[2] };
        float d2 = d[1] * d[1] + d[2] * d[2] + d[0] * d[0];
        float v = (float)(1.0 / ((double)d2 * r->inv_r2 + 1.0)), w = 1.0f;
        if (r->spot) {
            /* the spot: ((1 + dir . d' / |d'|) / 2)^(exponent / 4), d' = d with y + (+0x2c); 0 at or under 0.001 */
            double dy = (double)c2c + d[1];
            double dd2 = (double)d2 + (2.0 * d[1] + c2c) * c2c;
            double cs = ((double)r->dir[0] * d[0] + (double)r->dir[1] * dy + (double)r->dir[2] * d[2]) / sqrt(dd2);
            cs = (cs + 1.0) * 0.5;
            w = cs > 0.001 ? (float)pow(cs, (double)r->exponent * 0.25) : 0.0f;
            v = v * w;
        }
        if (v > best) {
            best = v;
            bestw = w;
            memcpy(bp, lp, sizeof bp);
            found = 1;
        }
    }
    if (!found || !(thr < best)) return;
    float d[3] = { bp[0] - p[0], bp[1] - bestw * 15.0f - p[1], bp[2] - p[2] };
    double k = 1.0 / sqrt((double)d[1] * d[1] + (double)d[2] * d[2] + (double)d[0] * d[0]);   /* 0x4529a0 */
    for (int a = 0; a < 3; a++) out[a] = (float)(d[a] * k);
}

/* fidrender: 0x43b690's rows (0x43b8a7 .. 0x43b937): for each colour, v_0 = its HSV value and v_k = v_(k-1) + step stored
 * as a float, each through 0x43baf0 and the nearest palette entry (squared distance over the floats 0x5ae550, the
 * first of equals; the index register is not reset, but a search always finds one); then 0x43ba09 .. 0x43bad7 */
void shadow_bright(uint8_t rows[16 * 256], const uint8_t *pal)
{
    float pf[256][3];
    for (int i = 0; i < 256; i++)
        for (int k = 0; k < 3; k++) pf[i][k] = (float)((double)pal[i * 3 + k] * (double)0.00392157f);
    for (int c = 0; c < 256; c++) {
        float r = pf[c][0], g = pf[c][1], b = pf[c][2];
        float mx = r, mn = r;
        if (g > r) mx = g;
        if (mx < b) mx = b;
        if (g < r) mn = g;
        if (mn > b) mn = b;
        float s = fabsf(mx) > 0.0001f ? (mx - mn) / mx : 0.0f, delta = mx - mn, h;
        if (fabsf(s) < 0.0001f) h = -1.0f;
        else {
            double hd;
            if (fabsf(r - mx) < 0.0001f) hd = ((double)g - b) / delta;
            else if (fabsf(g - mx) < 0.0001f) hd = ((double)b - r) / delta + 2.0;
            else hd = ((double)r - g) / delta + 4.0;
            h = (float)hd;
            h = h * 60.0f;
            if (h < 0) h += 360.0f;
        }
        float step = 0.35f;
        if ((double)mx + (double)0.35f > (double)0.95f) step = 0.95f - mx;
        step = step * 0.0625f;
        float v = mx, or_ = r, og = g, ob = b;
        for (int k = 0; k < 16; k++) {
            hsv_rgb(h, s, v, &or_, &og, &ob);   /* the outputs are the colour's own variables (esp+0x18 ..) */
            float best = 1e6f;
            int idx = 0;
            for (int i = 0; i < 256; i++) {
                double dr = (double)or_ - pf[i][0], dg = (double)og - pf[i][1], db = (double)ob - pf[i][2];
                double d2 = dr * dr + dg * dg + db * db;
                if (d2 < best) { best = (float)d2; idx = i; }
            }
            rows[k * 256 + c] = (uint8_t)idx;
            v = (float)((double)step + v);
        }
    }
    for (int c = 0xe0; c < 0xf0; c++) {
        float best = 1e6f;
        int idx = 0;
        for (int i = 0; i < 256; i++) {
            double dr = (double)pf[c][0] - pf[i][0], dg = (double)pf[c][1] - pf[i][1], db = (double)pf[c][2] - pf[i][2];
            double d2 = dr * dr + dg * dg + db * db;
            if (d2 < best) { best = (float)d2; idx = i; }
        }
        for (int k = 0; k < 16; k++) rows[k * 256 + c] = (uint8_t)idx;
    }
}

/* ---- 0x4a3870: the ground plane under a part ---- */

/* 0x4a35c0(out, p, q): p over the ground and q under it, else none; then ten halvings, the first middle within 0.2
 * of the ground is the hit */
static int ray_ground(const msn_mission *m, float p[3], float q[3], float out[3])
{
    if (!(msn_height(m, p[0], p[2]) < p[1])) return -1;
    if (!(msn_height(m, q[0], q[2]) > q[1])) return -1;
    for (int i = 0; i < 10; i++) {
        for (int a = 0; a < 3; a++) out[a] = (q[a] + p[a]) * 0.5f;
        float h = msn_height(m, out[0], out[2]) - out[1];
        if (fabsf(h) < 0.2f) return 0;
        if (h < 0) memcpy(p, out, 3 * sizeof *p);   /* the middle is over the ground (the bits over 0x80000000) */
        else memcpy(q, out, 3 * sizeof *q);
    }
    return -1;
}

int shadow_setup(shadow_proj *sp, const msn_mission *m, const float l[3], const float p0[3])
{
    if (!m || !m->ter) return -1;
    float p[3] = { p0[0], p0[1], p0[2] }, q[3], h[3];
    for (int a = 0; a < 3; a++) q[a] = l[a] * -128.0f + p[a];   /* 0x4a7bd4 */
    if (ray_ground(m, p, q, h)) return -1;
    /* three points of the ground round the hit: (x, z - 2), (x - 2, z + 2), (x + 2, z + 2) */
    float A[3] = { h[0], 0, h[2] - 2.0f }, C[3] = { h[0] - 2.0f, 0, h[2] + 2.0f }, B[3] = { h[0] + 2.0f, 0, h[2] + 2.0f };
    A[1] = msn_height(m, A[0], A[2]);
    B[1] = msn_height(m, B[0], B[2]);
    C[1] = msn_height(m, C[0], C[2]);
    /* 0x452480(out, A, C, B): n = (C - A) x (B - A), made unit length, d = -(n . A) */
    float u[3] = { C[0] - A[0], C[1] - A[1], C[2] - A[2] }, v[3] = { B[0] - A[0], B[1] - A[1], B[2] - A[2] };
    float n[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
    double k = 1.0 / sqrt((double)n[1] * n[1] + (double)n[2] * n[2] + (double)n[0] * n[0]);
    for (int a = 0; a < 3; a++) sp->n[a] = (float)(n[a] * k);
    sp->d = (float)-(sp->n[2] * A[2] + sp->n[1] * A[1] + sp->n[0] * A[0]);
    /* 0x451a30: none when l . n is under 0.1; else x' = x + k (n . x + d) l with k = -1 / (l . n) */
    double dot = (double)l[1] * sp->n[1] + (double)l[2] * sp->n[2] + (double)l[0] * sp->n[0];
    if (dot < 0.1) return -1;
    sp->k = -1.0 / dot;
    for (int a = 0; a < 3; a++) sp->l[a] = l[a];
    return 0;
}

void shadow_point(const shadow_proj *sp, const float x[3], float out[3])
{
    double s = sp->k * (sp->n[0] * x[0] + sp->n[1] * x[1] + sp->n[2] * x[2] + sp->d);
    for (int a = 0; a < 3; a++) out[a] = (float)(x[a] + s * sp->l[a]);
}
