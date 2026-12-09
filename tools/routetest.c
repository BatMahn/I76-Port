/*
 * routetest - route.c's test bench (not built by "all"): the player's car is put at (x, z) facing yaw degrees
 * (0 = +z, 90 = +x) some seconds into the mission and handed to the drivers' goto on a script path; its position, driver row and route are
 * printed every two seconds, and every route it is given.
 *
 *   build/routetest <gamedir> <mission> <x> <z> <yaw> <path> <speed> <seconds> [fps [start]]
 * start: how far into the mission (default 2 s) - after the script has stopped driving the player's car itself
 *   e.g. build/routetest ../../iso t05 9500 44060 -90 closecal 30 120   (T05: road 7, over the bridge to road 3)
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/game.h"

int main(int argc, char **argv)
{
    char err[256];
    if (argc < 9) {
        fprintf(stderr, "usage: routetest <gamedir> <mission> <x> <z> <yaw> <path> <speed> <seconds> [fps [start]]\n");
        return 2;
    }
    i76fs *fs = i76fs_open(argv[1], err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 1; }
    game *g = game_new(fs, argv[2], err, sizeof err);
    if (!g || g->player < 0) { fprintf(stderr, "%s\n", g ? "no player car" : err); return 1; }
    float x = (float)atof(argv[3]), z = (float)atof(argv[4]), yaw = (float)atof(argv[5]) * 3.14159265f / 180.0f;
    float speed = (float)atof(argv[7]), seconds = (float)atof(argv[8]), fps = argc > 9 ? (float)atof(argv[9]) : 30.0f;
    double start = argc > 10 ? atof(argv[10]) : 2.0;
    int path = -1;
    for (int i = 0; i < g->msn->fsm.npath; i++)
        if (!strcmp(g->msn->fsm.path[i].name, argv[6])) { path = i; break; }
    if (path < 0) { fprintf(stderr, "no path %s\n", argv[6]); return 1; }
    game_entity *e = &g->ent[g->player];
    dyn_car *c = &e->car;
    game_input in;
    memset(&in, 0, sizeof in);
    /* the mission's opening first (scripts place and drive the player's car as they start) */
    while (g->time < start) game_tick(g, &in, 1.0f / fps);
    float f[3] = { sinf(yaw), 0, cosf(yaw) }, r[3] = { cosf(yaw), 0, -sinf(yaw) }, u[3] = { 0, 1, 0 };
    memcpy(c->fwd, f, sizeof f);
    memcpy(c->right, r, sizeof r);
    memcpy(c->up, u, sizeof u);
    c->pos[0] = x;
    c->pos[2] = z;
    c->pos[1] = msn_height(g->msn, x, z) + 1.0f;
    memset(c->vel, 0, sizeof c->vel);
    memset(c->angvel, 0, sizeof c->angvel);
    memcpy(e->fwd, f, sizeof f);
    memcpy(e->right, r, sizeof r);
    memcpy(e->up, u, sizeof u);
    for (int k = 0; k < 3; k++) e->pos[k] = (float)c->pos[k];
    g->autopilot_path = path;
    g->autopilot_speed = speed;
    int lastn = -1, steps = (int)(seconds * fps);
    float lastx = 0, lastz = 0;
    for (int s = 0; s <= steps; s++) {
        game_tick(g, &in, 1.0f / fps);
        const ai_car *a = e->ai;
        if (a->state == 0 && a->nnodes > 0 && (a->nnodes != lastn || a->route[0].x != lastx || a->route[0].z != lastz)) {
            int links = 0;
            lastn = a->nnodes;
            lastx = a->route[0].x;
            lastz = a->route[0].z;
            for (int i = 0; i < a->nnodes; i++) links += a->route[i].link;
            printf("t %6.1f  route: %d nodes from %.1f %.1f to %.1f %.1f, %d on links", g->time, a->nnodes, a->route[0].x, a->route[0].z,
                   a->route[a->nnodes - 1].x, a->route[a->nnodes - 1].z, links);
            for (int i = 0; i < a->nnodes; i++)
                if (a->route[i].link) printf(" (%.1f %.1f)", a->route[i].x, a->route[i].z);
            printf("\n");
        }
        if (s % (int)(2 * fps) == 0)
            printf("t %6.1f  at %7.1f %6.1f %8.1f  %5.1f u/s  row %2d  state %d  point %d/%d  node %d/%d%s\n", g->time,
                   c->pos[0], c->pos[1], c->pos[2], c->speed, a->depth >= 0 ? a->stack[a->depth] : -1, a->state,
                   a->point, a->npoints, a->node, a->nnodes, a->nnodes > a->node && a->route[a->node].link ? "  (link)" : "");
        if (e->dead || c->wrecked) { printf("t %6.1f  the car is wrecked\n", g->time); break; }
    }
    game_free(g);
    i76fs_close(fs);
    return 0;
}
