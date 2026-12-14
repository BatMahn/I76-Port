/*
 * light_game.c - the game's side of light.h: each car's light parts (I76.EXE 0x42d660, run every frame for a car
 * that is not dead by its frame function 0x42b830 <- 0x429c70; 0x42c580 turns them off at its death) and the frame's
 * point lights from the projectiles (0x458f40).
 */
#include "light.h"

#include <stdlib.h>

#include "combat.h"
#include "debris.h"
#include "dyn.h"
#include "fx.h"
#include "game.h"
#include "proj.h"

/* the armour and chassis each car started with (vehicle +0x158 / +0x168): what combat_vehicle gives the first time
 * light_tick sees the game, before anything can have been hurt */
static struct { const game *g; int n; int (*start)[8]; } first;

static float share(int now, int start)
{
    return start ? (float)now / (float)start : (float)now * 0.01f;   /* 0x42d660: no starting value: x 0.01 */
}

void light_tick(game *g)
{
    if (!g->scn) return;
    if (first.g != g || first.n != g->nent) {
        free(first.start);
        first.g = g;
        first.n = g->nent;
        first.start = calloc((size_t)(g->nent > 0 ? g->nent : 1), sizeof *first.start);
        for (int i = 0; first.start && i < g->nent; i++) {
            int a[4], c[4];
            if (!combat_vehicle(g, i, a, c))
                for (int k = 0; k < 4; k++) { first.start[i][k] = a[k]; first.start[i][4 + k] = c[k]; }
        }
    }
    int night = scene_night(g->scn);
    for (int i = 0; i < g->nent; i++) {
        const game_entity *e = &g->ent[i];
        if (!e->vehicle || !e->has_car || e->scene_id < 0) continue;
        const dyn_car *car = &e->car;
        int a[4], c[4], head = 0, brake = 0;
        /* 0x42c580: a dead car's lights are off and its brake lights hidden; 0x42b830 leaves them so */
        if (!e->dead && !(car->flags & 0x20) && first.start && !combat_vehicle(g, i, a, c)) {
            const int *st = first.start[i];
            /* +0x454 bit 0x40: on by night from the start (0x429210); the port has no light switch (+0x100) */
            int lights = night;
            /* the front (side 0): the lesser of the armour's and the chassis's shares under 0.5 puts them out */
            float f = share(a[0], st[0]), fc = share(c[0], st[4]);
            head = lights && !((fc > f ? f : fc) < 0.5f);
            /* the brake lights: the lights bit, 2 while +0xe4 (throttle) is under -0.2, 0 when the back (side 3)
             * is under 0.5; shown only at 2 */
            int state = lights;
            if (car->throttle < -0.2f) state = 2;
            float b = share(a[3], st[3]), bc = share(c[3], st[7]);
            if ((bc > b ? b : bc) < 0.5f) state = 0;
            brake = state == 2;
        }
        scene_vehicle_lights(g->scn, e->scene_id, head, brake);
    }
    /* 0x458f40: a projectile whose type has +0x40 set (0x458c50: kinds 2, 3, 4, 5, 7, 8, 17) carries a point light
     * of range 25 (0x43a1f0(entity, 0, 25, 0, 0, 0)) until it is gone (0x459d40 -> 0x43a400) */
    scene_lights_clear(g->scn);
    if (!night) return;
    int kind;
    float pos[3], flown, age;
    for (int k = 0; proj_get(g, k, &kind, pos, &flown, &age) == 0; k++)
        if ((kind >= 2 && kind <= 5) || kind == 7 || kind == 8 || kind == 17) scene_light_point(g->scn, pos, 25.0f);
    /* fidrender: 0x4540d0 gives every effect it makes (fx.c's explosions, hits, fire) a point light of range 20 at the
     * effect's entity (0x4542c1: 0x43a1f0(entity, 0, 20, 0, 0, 0)) for as long as the effect lives */
    char key[9];
    int frame;
    for (int k = 0; fx_get(g, k, key, pos, &frame) == 0; k++) scene_light_point(g->scn, pos, 20.0f);
    /* fidrender: 0x454940 one of 25 at a muzzle flash's entity while its frames run (0x454a25; 0x454a60 removes it) */
    for (int k = 0, got; (got = debris_flash_get(g, k, pos)) >= 0; k++)
        if (got == 0) scene_light_point(g->scn, pos, 25.0f);
}
