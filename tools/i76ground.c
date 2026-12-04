/*
 * i76ground - tests for the drivable structure surfaces (src/ground.c). Not built by "make"; build with
 *   cc -std=c99 -D_DEFAULT_SOURCE -O2 -Wall -Wextra -o build/i76ground tools/i76ground.c src/i76fs.c src/bwd2.c \
 *      src/geo.c src/tex.c src/defs.c src/msn.c src/fsm.c src/swr.c src/scene.c src/game.c src/ai.c src/col.c \
 *      src/dyn.c src/fnt.c src/snd.c src/combat.c src/ground.c -lm
 *
 *   i76ground <gamedir> <mission> list
 *       every object of class 11 - 13: its parts (class, flags, faces kept as surfaces) and whether it is on the list
 *   i76ground <gamedir> <mission> line x0 z0 x1 z1 y [steps]
 *       the ground (ground.c) and the terrain along a line, asked at height y
 *   i76ground <gamedir> <mission> drive x z heading-deg speed seconds [frames-prefix [every-s]] [-steer s]
 *       puts the player's car at (x, z) on the ground there, facing the heading (0 = +z, 90 = +x), moving at speed
 *       (units/s), with the accelerate key held; prints the car every 0.1 s: its height, the ground and the
 *       terrain under it, speed, flags (4 airborne). -side d: frames from d units to the right, level with the car
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/game.h"
#ifndef BASELINE
#include "../src/ground.h"
#else   /* built against a tree without ground.c (-DBASELINE -I<tree>/src): the terrain only */
#define ground_count(gr, f) (*(f) = 0)
#define ground_at(gr, g, x, y, z, h, n) do { *(h) = msn_height((g)->msn, x, z); if (n) msn_normal((g)->msn, x, z, n); } while (0)
#endif

#ifndef BASELINE
#define GR(g) ((g)->ground)
#else
#define GR(g) NULL
#endif

int main(int argc, char **argv)
{
    char err[256];
    if (argc < 4) { fprintf(stderr, "usage: see the source\n"); return 2; }
    i76fs *fs = i76fs_open(argv[1], err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 1; }
    game *g = game_new(fs, argv[2], err, sizeof err);
    if (!g) { fprintf(stderr, "%s\n", err); return 1; }
    int faces, n = ground_count(GR(g), &faces);
    printf("%s: %d structures with %d drivable faces\n", argv[2], n, faces);
    if (!strcmp(argv[3], "list")) {
        for (int i = 0; i < g->nent; i++) {
            const game_entity *e = &g->ent[i];
            if (e->def->cls < 11 || e->def->cls > 13 || e->scene_id < 0) continue;
            printf("  %3d %-12s class %u at %.1f %.1f %.1f, radius %.1f, parts:", i, e->def->name, e->def->cls, e->pos[0], e->pos[1], e->pos[2],
                   e->bound_radius);
            for (int k = 0; k < scene_object_models(g->scn, e->scene_id); k++) {
                scene_part pt;
                if (scene_object_piece(g->scn, e->scene_id, k, &pt)) continue;
                int up = 0;
                for (int f = 0; f < pt.geo->nface; f++) {
                    const geo_face *fc = &pt.geo->face[f];
                    float ny = -(pt.r[1] * fc->plane[0] + pt.u[1] * fc->plane[1] + pt.f[1] * fc->plane[2]);
                    up += fc->corners >= 3 && ny > 0.4f;
                }
                printf(" [%s cls %u fl %x up %d/%d y %.1f..%.1f]", pt.geo->name, pt.cls, pt.flags, up, pt.geo->nface, pt.pos[1] + pt.lo[1], pt.pos[1] + pt.hi[1]);
            }
            printf("\n");
        }
    } else if (!strcmp(argv[3], "line") && argc >= 9) {
        float x0 = (float)atof(argv[4]), z0 = (float)atof(argv[5]), x1 = (float)atof(argv[6]), z1 = (float)atof(argv[7]), y = (float)atof(argv[8]);
        int steps = argc > 9 ? atoi(argv[9]) : 20;
        for (int s = 0; s <= steps; s++) {
            float t = (float)s / (float)steps, x = x0 + (x1 - x0) * t, z = z0 + (z1 - z0) * t, h, nrm[3];
            ground_at(GR(g), g, x, y, z, &h, nrm);
            printf("  %8.1f %8.1f  ground %7.2f (normal %.2f %.2f %.2f)  terrain %7.2f\n", x, z, h, nrm[0], nrm[1], nrm[2], msn_height(g->msn, x, z));
        }
    } else if (!strcmp(argv[3], "drive") && argc >= 9 && g->player >= 0) {
        float x = (float)atof(argv[4]), z = (float)atof(argv[5]), yaw = (float)atof(argv[6]) * 0.017453293f, speed = (float)atof(argv[7]);
        float seconds = (float)atof(argv[8]), every = 0.5f, steer = 0, side = 0;
        const char *prefix = NULL;
        for (int i = 9; i < argc; i++) {
            if (!strcmp(argv[i], "-steer") && i + 1 < argc) steer = (float)atof(argv[++i]);
            else if (!strcmp(argv[i], "-side") && i + 1 < argc) side = (float)atof(argv[++i]);
            else if (!prefix) prefix = argv[i];
            else every = (float)atof(argv[i]);
        }
        game_entity *e = &g->ent[g->player];
        dyn_car *c = &e->car;
        {   /* the mission's opening (its script may move the player's car) first */
            game_input none = { 0 };
            for (int f = 0; f < 60 || (g->cine && f < 3000); f++) game_tick(g, &none, 1.0f / 30.0f);
            printf("  placed at game time %.1f\n", g->time);
        }
        dyn_world w;
        game_dyn_world(g, &w);
        float h;
        /* on the ground there, asked from high up: the highest surface below */
        ground_at(GR(g), g, x, 1e4f, z, &h, NULL);
        float fwd[3] = { sinf(yaw), 0, cosf(yaw) }, right[3] = { cosf(yaw), 0, -sinf(yaw) }, up[3] = { 0, 1, 0 };
        for (int i = 0; i < 3; i++) {
            c->pos[i] = i == 0 ? x : i == 1 ? h : z;
            c->right[i] = right[i]; c->up[i] = up[i]; c->fwd[i] = fwd[i];
            c->vel[i] = fwd[i] * speed;
            c->angvel[i] = 0;
            e->pos[i] = (float)c->pos[i];
            e->right[i] = right[i]; e->up[i] = up[i]; e->fwd[i] = fwd[i];
        }
        c->speed = speed;
        c->throttle = c->steer = 0;
        c->inv_speed = speed > 0.0001f ? 1.0f / speed : 3.4028235e38f;
        c->last_ground = h;
        dyn_place(c, &w);
        g->autopilot = -1;
        game_input in = { 0 };
        in.up = 1;
        in.right = steer > 0.5f;
        in.left = steer < -0.5f;
        swr_target *t = prefix ? swr_new(640, 400) : NULL;
        int shots = 0;
        unsigned seen = g->log_total;
        float next_shot = 0;
        const float fps = 30.0f;
        for (int f = 0; f < (int)(seconds * fps); f++) {
            float now = (float)f / fps;
            if (f % 3 == 0) {
                float gh, nrm[3];
                ground_at(GR(g), g, (float)c->pos[0], (float)c->pos[1], (float)c->pos[2], &gh, nrm);
                printf("  t %5.2f  pos %8.1f %6.2f %8.1f  ground %6.2f  terrain %6.2f  %5.1f mph  flags %05x  pitch %5.1f\n", now, c->pos[0], c->pos[1],
                       c->pos[2], gh, msn_height(g->msn, (float)c->pos[0], (float)c->pos[2]), c->speed * 2.23694f, (unsigned)c->flags,
                       asinf(c->fwd[1]) * 57.29578f);
            }
            if (t && now >= next_shot) {
                static const uint8_t sky_top[3] = { 96, 140, 200 }, sky_low[3] = { 214, 200, 170 };
                swr_camera cam = { .focal = 1.2f, .znear = 0.2f };
                char name[400];
                uint8_t haze[3];
                if (!scene_sky_colour(g->scn, haze)) swr_clear(t, haze, haze);
                else swr_clear(t, sky_top, sky_low);
                game_camera(g, &cam, 14.0f, 4.0f);
                if (side != 0) {   /* -side d: from d to the car's right of its starting line, level with the car */
                    float p[3] = { x + right[0] * side, (float)c->pos[1] + 2.0f, z + right[2] * side };
                    float along = ((float)c->pos[0] - x) * fwd[0] + ((float)c->pos[2] - z) * fwd[2];
                    p[0] += fwd[0] * along; p[2] += fwd[2] * along;
                    swr_look(&cam, p, atan2f((float)c->pos[0] - p[0], (float)c->pos[2] - p[2]), -0.05f);
                }
                scene_draw(g->scn, t, &cam, 700.0f);
                game_hud(g, t, 0);
                snprintf(name, sizeof name, "%s%02d.png", prefix, shots++);
                swr_write_png(t, name);
                next_shot += every;
            }
            int touched = g->collisions;
            game_tick(g, &in, 1.0f / fps);
            if (g->collisions != touched) printf("  [%5.2f] objects touched (%d so far), %.1f mph\n", now, g->collisions, c->speed * 2.23694f);
            for (; seen < g->log_total; seen++) {
                unsigned back = g->log_total - seen;
                if (back <= (unsigned)g->nlog) printf("  [%6.2f] %s\n", g->time, g->log[g->nlog - (int)back]);
            }
        }
        swr_free(t);
    }
    game_free(g);
    i76fs_close(fs);
    return 0;
}
