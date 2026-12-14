/* resamp.c - the port's windowed-sinc sample-rate converter (resamp.h) */
#include "resamp.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define HALF_TAPS   40      /* taps either side, at the lower of the two rates */
#define PASS_EDGE   0.42    /* of the lower rate */
#define STOP_EDGE   0.50
#define KAISER_BETA 10.06   /* 0.1102 x (100 - 8.7): about 100 dB in the stop band */
#define RS_PI       3.14159265358979323846

struct resamp {
    int      in, out;
    int      half;          /* W: the filter's half width in input frames (0: equal rates, passed through) */
    float   *h;             /* h(t) for t = k / RESAMP_PHASES, k = 0 .. half x RESAMP_PHASES + 1 */
    float   *buf;           /* the input frames held, a ring of cap frames (two floats each) */
    int      cap;           /* a power of two, at least 2 W + 2 */
    int64_t  have;          /* input frames read so far: frame i is buf[i & (cap - 1)] */
    int64_t  end;           /* the input's end (frames), -1 while it goes on */
    int64_t  ip;            /* the output's place in the input: ip + rem / out */
    int64_t  rem;
};

static double bessel_i0(double x)
{
    double s = 1, t = 1;
    for (int k = 1; k < 64; k++) {
        t *= (x / (2.0 * k)) * (x / (2.0 * k));
        s += t;
        if (t < s * 1e-17) break;
    }
    return s;
}

resamp *resamp_new(int in, int out)
{
    if (in < 1 || out < 1 || in > 768000 || out > 768000) return NULL;
    resamp *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->in = in;
    r->out = out;
    if (in != out) {
        /* in input frames: the cut-off c (cycles a frame) and the half width W */
        double lower = in < out ? in : out, c = 0.5 * (PASS_EDGE + STOP_EDGE) * lower / in;
        double w = HALF_TAPS * (double)in / lower;
        r->half = (int)ceil(w);
        size_t n = (size_t)r->half * RESAMP_PHASES + 2;
        r->h = malloc(n * sizeof *r->h);
        if (!r->h) { free(r); return NULL; }
        double i0b = bessel_i0(KAISER_BETA);
        for (size_t k = 0; k < n; k++) {
            double t = (double)k / RESAMP_PHASES, u = t / w;
            double x = 2.0 * c * t, s = x == 0 ? 1.0 : sin(RS_PI * x) / (RS_PI * x);
            r->h[k] = u >= 1.0 ? 0.0f : (float)(2.0 * c * s * bessel_i0(KAISER_BETA * sqrt(1.0 - u * u)) / i0b);
        }
        r->cap = 1;
        while (r->cap < 2 * r->half + 2) r->cap <<= 1;
        r->buf = malloc((size_t)r->cap * 2 * sizeof *r->buf);
        if (!r->buf) { free(r->h); free(r); return NULL; }
    }
    resamp_reset(r);
    return r;
}

void resamp_free(resamp *r)
{
    if (!r) return;
    free(r->h);
    free(r->buf);
    free(r);
}

void resamp_reset(resamp *r)
{
    if (r->buf) memset(r->buf, 0, (size_t)r->cap * 2 * sizeof *r->buf);   /* the frames before the first are silence */
    r->have = 0;
    r->end = -1;
    r->ip = 0;
    r->rem = 0;
}

int resamp_rate_in(const resamp *r) { return r ? r->in : 0; }
int resamp_rate_out(const resamp *r) { return r ? r->out : 0; }

/* input frames up to index upto (inclusive) read in; past the end, zeros */
static void fill(resamp *r, int64_t upto, resamp_pull pull, void *user)
{
    while (r->have <= upto) {
        float *p = r->buf + (size_t)(r->have & (r->cap - 1)) * 2;
        if (r->end >= 0 || !pull(user, p)) {
            if (r->end < 0) r->end = r->have;
            p[0] = p[1] = 0;
        }
        r->have++;
    }
}

int resamp_run(resamp *r, float *acc, int frames, resamp_pull pull, void *user)
{
    if (!r->half) {
        /* equal rates: the input as it is */
        for (int i = 0; i < frames; i++) {
            float lr[2];
            if (r->end >= 0 || !pull(user, lr)) { r->end = r->have; return i; }
            r->have++;
            acc[2 * i] += lr[0];
            acc[2 * i + 1] += lr[1];
        }
        return frames;
    }
    const int W = r->half, mask = r->cap - 1;
    for (int i = 0; i < frames; i++) {
        if (r->end >= 0 && r->ip >= r->end + W) return i;   /* the tail is out */
        fill(r, r->ip + W, pull, user);
        /* output at input time ip + f: taps j = ip - W + 1 .. ip + W at distance |ip + f - j| */
        double f = (double)r->rem / (double)r->out;
        double sl = 0, sr = 0;
        for (int j = -W + 1; j <= W; j++) {
            double t = fabs(f - (double)j) * RESAMP_PHASES;
            int k = (int)t;
            if (k >= W * RESAMP_PHASES) continue;
            float a = (float)(t - k), hk = r->h[k] + (r->h[k + 1] - r->h[k]) * a;
            const float *p = r->buf + (size_t)((r->ip + j) & mask) * 2;
            sl += hk * p[0];
            sr += hk * p[1];
        }
        acc[2 * i] += (float)sl;
        acc[2 * i + 1] += (float)sr;
        r->rem += r->in;
        r->ip += r->rem / r->out;
        r->rem %= r->out;
    }
    return frames;
}
