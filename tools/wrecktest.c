/*
 * wrecktest - a test harness for wreck.c: T01 is played with the test autopilot following Taurus until he stops
 * at Seagraves (about 170 s); then the player's car is put a given distance behind him, facing him, on the brake,
 * and every weapon's trigger is held until he dies (or the time runs out). Prints every blow to his components,
 * his death and what the script says.
 *
 *   cc -std=c99 -D_DEFAULT_SOURCE -O2 -o build/wrecktest tools/wrecktest.c (src/ *.c but smk.c) -lm
 *   build/wrecktest <gamedir> [distance [seconds [side]]]      side: 0 behind (default), 1 his left, 2 his right, 3 ahead
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/game.h"

int main(int argc, char **argv)
{
    char err[300] = "";
    if (argc < 2) { fprintf(stderr, "usage: wrecktest <gamedir> [distance [seconds [side]]]\n"); return 2; }
    float dist = argc > 2 ? (float)atof(argv[2]) : 12.0f, limit = argc > 3 ? (float)atof(argv[3]) : 600.0f;
    int side = argc > 4 ? atoi(argv[4]) : 0;
    i76fs *fs = i76fs_open(argv[1], err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 1; }
    game *g = game_new(fs, "t01", err, sizeof err);
    if (!g) { fprintf(stderr, "%s\n", err); return 1; }
    int taurus = -1;
    for (int i = 0; i < g->msn->fsm.nentity; i++)
        if (!strcmp(g->msn->fsm.entity[i].name, "taurus")) taurus = g->script_ent[i];
    if (taurus < 0 || g->player < 0) return 1;
    g->autopilot = taurus;
    combat_trace(g, 0);
    wreck_trace(g, 1);
    game_input in = { 0 };
    unsigned seen = 0;
    int placed = 0, frame = 0;
    combat_stats before = { 0 };
    double died = -1;
    for (; g->time < limit && !g->ended; frame++) {
        game_entity *t = &g->ent[taurus], *p = &g->ent[g->player];
        if (!placed && g->time > 172.0 && t->car.speed < 0.1f) {
            /* the player's car a distance from him, facing him */
            const float *dir = side == 0 || side == 3 ? t->fwd : t->right;
            float sgn = side == 2 || side == 3 ? 1.0f : -1.0f;
            dyn_car *c = &p->car;
            g->autopilot = -1;
            for (int k = 0; k < 3; k++) {
                c->pos[k] = t->pos[k] + sgn * dir[k] * dist;
                c->vel[k] = c->angvel[k] = 0;
            }
            float h0 = msn_height(g->msn, t->pos[0], t->pos[2]), h1 = msn_height(g->msn, (float)c->pos[0], (float)c->pos[2]);
            c->pos[1] = t->pos[1] + (h1 - h0);
            float f[3] = { t->pos[0] - (float)c->pos[0], 0, t->pos[2] - (float)c->pos[2] }, l = sqrtf(f[0] * f[0] + f[2] * f[2]);
            f[0] /= l; f[2] /= l;
            float r[3] = { f[2], 0, -f[0] }, u[3] = { 0, 1, 0 };
            memcpy(c->fwd, f, sizeof f); memcpy(c->right, r, sizeof r); memcpy(c->up, u, sizeof u);
            c->speed = 0;
            c->last_ground = (float)c->pos[1];
            placed = 1;
            combat_get_stats(g, &before);
            printf("[%6.2f] the player's car %.0f from taurus (at %.1f %.1f %.1f), facing him\n", g->time, (double)dist, t->pos[0], t->pos[1], t->pos[2]);
        }
        in.up = !placed;           /* as i76sim: the accelerate key until then */
        in.down = placed;
        in.fire = placed && died < 0 ? 0xffu : 0;
        game_tick(g, &in, 1.0f / 30.0f);
        { int16_t pcm[2 * 735]; snd_mix(g->sound, pcm, 735); }   /* as i76sim: the radio's clips play out (audioqa: 2 x 735 - stereo) */
        for (; seen < g->log_total; seen++) {
            unsigned back = g->log_total - seen;
            if (back <= (unsigned)g->nlog) printf("  [%6.2f] %s\n", g->time, g->log[g->nlog - (int)back]);
        }
        if (died < 0 && t->dead) {
            died = g->time;
            printf("[%6.2f] taurus is dead (vehicle flags %08x)\n", g->time, (unsigned)t->car.flags);
        }
        if (died >= 0 && g->time > died + 20) break;
    }
    combat_stats cs;
    int arm[4], ch[4], hp[10], hm[10];
    combat_get_stats(g, &cs);
    combat_vehicle(g, taurus, arm, ch);
    wreck_components(g, taurus, hp, hm);
    printf("after %.1f s: %d shots fired at him, %d hits, %ld damage counted, %ld past armour and chassis\n", g->time, cs.shots - before.shots,
           cs.hits - before.hits, cs.damage_dealt - before.damage_dealt, cs.penetrated - before.penetrated);
    printf("taurus: armour %d %d %d %d, chassis %d %d %d %d, health %.1f%%%s\n", arm[0], arm[1], arm[2], arm[3], ch[0], ch[1], ch[2], ch[3],
           combat_health(g, taurus), g->ent[taurus].dead ? ", dead" : "");
    static const char *const sn[10] = { "FR", "FL", "MR", "ML", "RR", "RL", "driver", "engine", "susp", "brakes" };
    printf("components:");
    for (int s = 0; s < 10; s++) if (hm[s] >= 0) printf(" %s %d/%d", sn[s], hp[s], hm[s]);
    printf("\n");
    for (int i = 0; i < g->nobjective; i++) printf("  objective %d: state %d\n", i + 1, g->objective_state[i]);
    game_free(g);
    i76fs_close(fs);
    return 0;
}
