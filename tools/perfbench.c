/*
 * perfbench - where the time goes per game tick and per drawn frame. Not built by "all":
 *
 *   make build/perfbench
 *   build/perfbench <i76sim's arguments, with a frames prefix and every-seconds 0.0333>
 *   sh scripts/perfbench.sh <gamedir> [scene ...]       (the heavy scenes the "perf" work timed)
 *
 * It is tools/i76sim.c itself, compiled with its calls to game_tick, scene_draw, dash_draw, hud_draw, swr_clear and
 * swr_write_png routed through timers (no edit to i76sim.c): the frames are drawn exactly as i76sim draws them, but a
 * frame is only written as a PNG when PERFBENCH_PNG is set (so the timings leave the file writing out). Every drawn
 * frame's pixels go into a hash printed at the end - the same hash before and after a change proves the pictures
 * unchanged. At the end it prints, to stderr, the mean and worst CPU milliseconds per tick and per drawn frame.
 *   PERFBENCH_FROM=t     the frames before t seconds are not drawn (to time a fight late in a mission)
 *   PERFBENCH_PARTS=n    scene_draw's batch (swr.h) drawn in n parts one after another
 *   PERFBENCH_THREADS=n  ... by n threads (pthreads; the times are then wall-clock)
 *   PERFBENCH_LOG=file   each drawn frame's game time and milliseconds
 * For the split inside scene_draw run it under valgrind --tool=callgrind --toggle-collect='perf_*'.
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>

#include "../src/ai.h"
#include "../src/dash.h"
#include "../src/debris.h"
#include "../src/fx.h"
#include "../src/game.h"
#include "../src/hud.h"
#include "../src/melee.h"
#include "../src/input.h"
#include "../src/proj.h"
#include "../src/shell.h"
#include "../src/radar.h"
#include "../src/hands.h"
#include "../src/radarcam.h"
#include "../src/special.h"
#include "../src/scene.h"
#include "../src/swr.h"

static clockid_t clk = CLOCK_THREAD_CPUTIME_ID;   /* CPU time: steady on a shared machine; with PERFBENCH_THREADS the wall clock */
static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(clk, &ts);
    return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec / 1e6;
}

enum { T_TICK, T_CLEAR, T_SCENE, T_DASH, T_HUD, T_PNG, T_N };
static const char *const tname[T_N] = { "game_tick", "swr_clear", "scene_draw", "dash_draw", "hud_draw", "png" };
static double tsum[T_N], tmax[T_N];
static long tcount[T_N];
static double frame_t0, frame_sum, frame_max;
static long frames;
static float sim_time, from_time = -1e30f;   /* PERFBENCH_FROM=t: frames before t seconds are not drawn (or counted) */
static int skipping;
static unsigned long long pic_hash = 0xcbf29ce484222325ull;

/* the timed calls stay calls (so callgrind --toggle-collect='perf_*' can measure inside them) */
#if defined(__GNUC__)
#define TIMED static __attribute__((noinline))
#else
#define TIMED static
#endif

static void acc(int k, double ms)
{
    tsum[k] += ms;
    if (ms > tmax[k]) tmax[k] = ms;
    tcount[k]++;
}

TIMED void perf_game_tick(game *g, const game_input *in, float dt)
{
    double t0 = now_ms();
    game_tick(g, in, dt);
    acc(T_TICK, now_ms() - t0);
    sim_time = g->time;
}
TIMED void perf_swr_clear(swr_target *t, const uint8_t top[3], const uint8_t bottom[3])
{
    skipping = sim_time < from_time;
    if (skipping) return;
    double t0 = now_ms();
    frame_t0 = t0;
    swr_clear(t, top, bottom);
    acc(T_CLEAR, now_ms() - t0);
}
TIMED void perf_scene_draw(scene *s, swr_target *t, const swr_camera *c, float radius)
{
    if (skipping) return;
    double t0 = now_ms();
    scene_draw(s, t, c, radius);
    acc(T_SCENE, now_ms() - t0);
}
TIMED void perf_dash_draw(dash *d, game *g, swr_target *t, const swr_camera *c, const hud *h)
{
    if (skipping) return;
    double t0 = now_ms();
    dash_draw(d, g, t, c, h);
    acc(T_DASH, now_ms() - t0);
}
TIMED void perf_hud_draw(hud *h, const game *g, swr_target *t, int screen)
{
    if (skipping) return;
    double t0 = now_ms();
    hud_draw(h, g, t, screen);
    double t1 = now_ms();
    acc(T_HUD, t1 - t0);
    double f = t1 - frame_t0;   /* swr_clear .. hud_draw: one drawn frame */
    frame_sum += f;
    if (f > frame_max) frame_max = f;
    {   /* PERFBENCH_LOG=file: each drawn frame's game time and milliseconds */
        static FILE *log;
        static int tried;
        if (!tried) { tried = 1; if (getenv("PERFBENCH_LOG")) log = fopen(getenv("PERFBENCH_LOG"), "w"); }
        if (log) fprintf(log, "%.3f %.3f\n", (double)sim_time, f);
    }
    frames++;
    /* every drawn frame's pixels into one FNV-1a hash (printed at the end): the proof that a change left the picture as it was */
    for (size_t i = 0, n = (size_t)t->w * (size_t)t->h * 3; i < n; i++) pic_hash = (pic_hash ^ t->rgb[i]) * 0x100000001b3ull;
}
TIMED int perf_swr_write_png(const swr_target *t, const char *path)
{
    if (skipping || !getenv("PERFBENCH_PNG")) return 0;
    double t0 = now_ms();
    int r = swr_write_png(t, path);
    acc(T_PNG, now_ms() - t0);
    return r;
}

/* PERFBENCH_PARTS=n: scene_draw's batch (swr.h) drawn in n parts one after another in this thread;
 * PERFBENCH_THREADS=n: in n threads (the parts dealt out as the game's runner does) - the pictures' hash must not change */
static void seq_run(void *ctx, swr_job job, void *arg, int parts)
{
    (void)ctx;
    for (int k = 0; k < parts; k++) job(arg, k, parts);
}
static struct {
    pthread_t th[16];
    pthread_mutex_t mu;
    pthread_cond_t go, done;
    int n, gen, busy, next, parts, quit;
    swr_job job;
    void *arg;
} pool;
static void pool_parts(void)
{
    for (;;) {
        pthread_mutex_lock(&pool.mu);
        int k = pool.next < pool.parts ? pool.next++ : -1;
        pthread_mutex_unlock(&pool.mu);
        if (k < 0) return;
        pool.job(pool.arg, k, pool.parts);
    }
}
static void *pool_main(void *unused)
{
    (void)unused;
    int seen = 0;
    for (;;) {
        pthread_mutex_lock(&pool.mu);
        while (pool.gen == seen && !pool.quit) pthread_cond_wait(&pool.go, &pool.mu);
        if (pool.quit) { pthread_mutex_unlock(&pool.mu); return NULL; }
        seen = pool.gen;
        pthread_mutex_unlock(&pool.mu);
        pool_parts();
        pthread_mutex_lock(&pool.mu);
        if (--pool.busy == 0) pthread_cond_signal(&pool.done);
        pthread_mutex_unlock(&pool.mu);
    }
}
static void pool_run(void *ctx, swr_job job, void *arg, int parts)
{
    (void)ctx;
    pthread_mutex_lock(&pool.mu);
    pool.job = job; pool.arg = arg; pool.parts = parts; pool.next = 0; pool.busy = pool.n; pool.gen++;
    pthread_cond_broadcast(&pool.go);
    pthread_mutex_unlock(&pool.mu);
    pool_parts();
    pthread_mutex_lock(&pool.mu);
    while (pool.busy) pthread_cond_wait(&pool.done, &pool.mu);
    pthread_mutex_unlock(&pool.mu);
}

#define game_tick perf_game_tick
#define swr_clear perf_swr_clear
#define scene_draw perf_scene_draw
#define dash_draw perf_dash_draw
#define hud_draw perf_hud_draw
#define swr_write_png perf_swr_write_png
#define main i76sim_main
#include "i76sim.c"
#undef main

int main(int argc, char **argv)
{
    if (getenv("PERFBENCH_FROM")) from_time = (float)atof(getenv("PERFBENCH_FROM"));
    if (getenv("PERFBENCH_PARTS")) swr_set_runner(seq_run, NULL, atoi(getenv("PERFBENCH_PARTS")));
    if (getenv("PERFBENCH_THREADS")) {
        pthread_mutex_init(&pool.mu, NULL);
        pthread_cond_init(&pool.go, NULL);
        pthread_cond_init(&pool.done, NULL);
        int n = atoi(getenv("PERFBENCH_THREADS"));
        clk = CLOCK_MONOTONIC;
        pool.n = n < 1 ? 0 : n > 16 ? 15 : n - 1;   /* the calling thread is one of them */
        for (int i = 0; i < pool.n; i++) pthread_create(&pool.th[i], NULL, pool_main, NULL);
        swr_set_runner(pool_run, NULL, 16);
    }
    double t0 = now_ms();
    int r = i76sim_main(argc, argv);
    double total = now_ms() - t0;
    fprintf(stderr, "perfbench: %.0f ms in all; %ld drawn frames: %.3f ms a frame (worst %.3f)\n", total, frames,
            frames ? frame_sum / (double)frames : 0.0, frame_max);
    fprintf(stderr, "  pictures' hash %016llx\n", pic_hash);
    for (int k = 0; k < T_N; k++)
        if (tcount[k])
            fprintf(stderr, "  %-10s %7ld calls  %8.3f ms mean  %8.3f ms worst  %9.1f ms in all\n", tname[k], tcount[k],
                    tsum[k] / (double)tcount[k], tmax[k], tsum[k]);
    if (pool.n) {
        pthread_mutex_lock(&pool.mu);
        pool.quit = 1;
        pthread_cond_broadcast(&pool.go);
        pthread_mutex_unlock(&pool.mu);
        for (int i = 0; i < pool.n; i++) pthread_join(pool.th[i], NULL);
    }
    return r;
}
