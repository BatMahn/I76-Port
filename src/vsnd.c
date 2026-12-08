/* vsnd.c - the vehicles' own sounds (vsnd.h says what was read from where) */
#include "vsnd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "defs.h"
#include "game.h"

#define DEAD_HORN 10.0f      /* 0x429eb0: +0x450 = 10 (0x41200000) at the death */
#define TYRE_SPEED 7.0f      /* 0x475f47: speed +0xac above 0x40e00000 */

typedef struct {
    int   kind;              /* VDFC +24; -2 not looked up yet */
    int   starting;          /* the starter's +0x450 is counting (the port keeps it apart from the oil's, proj.c) */
    float timer;
    int   dead_horn;         /* the driver-killed horn is on */
    float dead_timer;
    float brake_base;        /* the brakes' +0xc: their strength as the car was made (0x4304f0) */
    int   started;           /* the record is set up */
} vcar;

struct vsnd {
    int   n;
    vcar *car;
    int   horn_held;         /* the player's horn key was held last frame (for the trace only) */
};

vsnd *vsnd_new(void) { return calloc(1, sizeof(vsnd)); }

void vsnd_free(vsnd *v)
{
    if (!v) return;
    free(v->car);
    free(v);
}

static vcar *car_of(game *g, int ent)
{
    vsnd *v = sfx_vehicles(g);
    if (!v || ent < 0 || ent >= g->nent) return NULL;
    if (v->n != g->nent) {
        vcar *c = realloc(v->car, (size_t)g->nent * sizeof *c);
        if (!c) return NULL;
        for (int i = v->n; i < g->nent; i++) { memset(&c[i], 0, sizeof c[i]); c[i].kind = -2; }
        v->car = c;
        v->n = g->nent;
    }
    vcar *c = &v->car[ent];
    if (!c->started && g->ent[ent].has_car) {
        c->started = 1;
        c->brake_base = g->ent[ent].car.brake;
    }
    return c;
}

/* melee.c: the entity's slot holds a new car - its sound record as made */
void vsnd_car_reset(game *g, int ent)
{
    vsnd *v = sfx_vehicles(g);
    if (!v || ent < 0 || ent >= v->n) return;
    memset(&v->car[ent], 0, sizeof v->car[ent]);
    v->car[ent].kind = -2;
}

int vsnd_kind(game *g, int ent)
{
    vcar *c = car_of(g, ent);
    if (!c) return -1;
    if (c->kind == -2) {
        /* the car's .VCF names its .VDF; VDFC +24 (0x4856b0 -> vehicle +0x47c) */
        c->kind = -1;
        const game_entity *e = &g->ent[ent];
        char file[24];
        size_t len = 0, l2 = 0;
        vcf_def vcf;
        vdf_def vdf;
        if (!e->def) return -1;
        snprintf(file, sizeof file, "%s.vcf", e->def->name);
        uint8_t *d = i76fs_read(g->fs, file, &len), *d2 = NULL;
        if (d && !vcf_load(d, len, &vcf) && (d2 = i76fs_read(g->fs, vcf.vdf, &l2)) != NULL && !vdf_load(d2, l2, &vdf)) {
            c->kind = (int)vdf.kind;
            vdf_free(&vdf);
        }
        free(d);
        free(d2);
    }
    return c->kind;
}

const char *vsnd_horn_name(game *g, int ent)
{
    /* 0x476380: 0x4ddd6c[kind]; the entries past 7 are not pointers */
    static const char *const horn[8] = { NULL, "vhorn1.wav", "vhorn2.wav", "vhorn3.wav", "vhorn4.wav", "vhorn5.wav", "vhorn6.wav", "vhorn6.wav" };
    int k = vsnd_kind(g, ent);
    return k >= 0 && k < 8 ? horn[k] : NULL;
}

int vsnd_horn(game *g, int ent, int loop)
{
    /* 0x476440: the parameters unset (0x467f40) but the type, 1 when looped; no descriptor */
    const char *name = vsnd_horn_name(g, ent);
    if (!name) return 0;
    return loop ? sfx_play_loop(g, name, ent) : sfx_play(g, name, ent);
}

void vsnd_horn_off(game *g, int ent)
{
    const char *name = vsnd_horn_name(g, ent);
    if (name) sfx_stop(g, name, ent);   /* 0x476480: 0x467770 (the active one at the car), 0x467480 */
}

/* 0x4764b0: the ignition row by the engine's health and row; NULL for none */
static const char *ignition(game *g, int ent, float *seconds)
{
    static const struct { const char *name; float t; } row[3][7] = {
        { { "esnp1.wav", 0.4f }, { "eshp1.wav", 1.4f }, { "esshp1.wav", 1.0f }, { "essv.wav", 1.0f }, { "estank.wav", 1.6f },
          { "esmarx.wav", 2.0f }, { "esnp1.wav", 0.4f } },                                                    /* 0x4ddb40 */
        { { "esnp2.wav", 1.2f }, { "eshp2.wav", 3.0f }, { "esshp2.wav", 1.2f }, { "essv.wav", 2.0f }, { "estank.wav", 1.6f },
          { "esmarx.wav", 2.0f }, { "esnp2.wav", 1.2f } },                                                    /* 0x4ddbd0 */
        { { "esnp3.wav", 4.0f }, { "eshp3.wav", 6.0f }, { "esshp3.wav", 2.4f }, { "essv.wav", 3.0f }, { "estank.wav", 1.6f },
          { "esmarx.wav", 2.0f }, { "esnp3.wav", 4.0f } },                                                    /* 0x4ddc60 */
    };
    const game_entity *e = &g->ent[ent];
    if (e->engine_row < 0 || e->engine_row > 6) return NULL;
    int hp[10], hp_max[10];
    float share = 1.0f;
    if (wreck_components(g, ent, hp, hp_max) > 7 && hp_max[7] > 0) share = (float)hp[7] / (float)hp_max[7];   /* fild / fidiv */
    int t = share > 0.66f ? 0 : share > 0.33f ? 1 : 2;
    *seconds = row[t][e->engine_row].t;
    return row[t][e->engine_row].name;
}

/* 0x476510: the ignition sample for the player's car; returns the starter's time (0 if it did not start) */
static float ignition_start(game *g, int ent)
{
    float t = 0;
    if (ent != g->player) return 0;
    const char *name = ignition(g, ent, &t);
    return name && sfx_play(g, name, ent) ? t : 0.0f;
}

/* 0x476580 */
static void ignition_stop(game *g, int ent)
{
    float t;
    if (ent != g->player) return;
    const char *name = ignition(g, ent, &t);
    if (name) sfx_stop(g, name, ent);
}

void vsnd_start_car(game *g, int ent)
{
    /* 0x42d5a0 (and 0x42b830 with +0xec for an engine that is off): not when running or starting (flags 1 | 8) */
    vcar *c = car_of(g, ent);
    if (!c || !g->ent[ent].has_car) return;
    dyn_car *car = &g->ent[ent].car;
    if (car->flags & (DYN_ENGINE_ON | 8u)) return;
    c->timer = ignition_start(g, ent);
    c->starting = 1;
    car->flags |= 8u;
    if (sfx_trace(g)) printf("  [%6.2f] starter: %s, %.1f s\n", g->time, g->ent[ent].def->name, c->timer);
}

void vsnd_keys(game *g, int horn, int start_engine)
{
    vsnd *v = sfx_vehicles(g);
    if (!v || g->player < 0) return;
    int p = g->player;
    game_entity *e = &g->ent[p];
    if (start_engine && e->has_car && !(e->car.flags & 0x20u) && !e->dead) {
        /* 0x42b830 with +0xec: a running engine off (event 2 - sfx.c hears the flag go), else the starter */
        if (e->car.flags & DYN_ENGINE_ON) e->car.flags &= ~(uint32_t)DYN_ENGINE_ON;
        else vsnd_start_car(g, p);
    }
    if (horn) {
        /* 0x476420: a shared loop, asked for every frame the key is held */
        const char *name = vsnd_horn_name(g, p);
        if (name) sfx_play_shared(g, name, p);
    }
    v->horn_held = horn;
}

void vsnd_car_died(game *g, int ent, int driver_killed)
{
    vcar *c = car_of(g, ent);
    if (!c) return;
    if (driver_killed) {
        vsnd_horn(g, ent, 1);         /* 0x429eb0: 0x476440(ent, 1) */
        c->dead_horn = 1;
        c->dead_timer = DEAD_HORN;
    } else {
        sfx_event(g, SFX_EXPLODE, ent);   /* 0x42c580: 0x4683c0(7) after (2) */
    }
}

/* 0x475ee0 for the player's car */
static void tyres(game *g, int ent)
{
    /* 0x4a66e8: skid, turn, rolling by surface type */
    static const char *const row[8][3] = {
        { "tskid2.wav", "tturn2.wav", "vcddirt.wav" }, { "tskid3.wav", "tturn3.wav", "vcdsand.wav" }, { "tskid1.wav", "tturn1.wav", NULL },
        { "tskid2.wav", "tturn2.wav", "vcddirt.wav" }, { "tskid2.wav", "tturn2.wav", "vcddirt.wav" }, { "tskid4.wav", "tturn4.wav", "vcdgrav.wav" },
        { "tskid1.wav", "tturn1.wav", NULL }, { "tskid2.wav", "tturn2.wav", "vcddirt.wav" } };
    vcar *vc = car_of(g, ent);
    const dyn_car *c = &g->ent[ent].car;
    uint32_t f = c->flags;
    const char *const *r = row[c->surface & 7];
    if (f & DYN_AIRBORNE) return;
    int skid = 0;
    if ((f & DYN_SLIDING) && r[0]) { skid = 1; sfx_play_shared(g, r[0], ent); }
    if (!(c->speed > TYRE_SPEED)) return;
    if (!skid) {
        const char *s = (f & DYN_GRIP_FADE) && r[1] ? r[1] : r[2];
        if (s) sfx_play_shared(g, s, ent);
    }
    /* the four tyres' +0x44 (flat): never set in the port (0x4301a0 is not rebuilt), so no "tflat.wav" */
    if (c->throttle < -0.5f && vc && vc->brake_base * 0.5f > c->brake) sfx_play_shared(g, "fdmg1.wav", ent);
}

void vsnd_frame(game *g, float dt)
{
    vsnd *v = sfx_vehicles(g);
    if (!v) return;
    for (int i = 0; i < g->nent; i++) {
        game_entity *e = &g->ent[i];
        if (!e->has_car) continue;
        vcar *c = car_of(g, i);
        if (!c) return;
        dyn_car *car = &e->car;
        if ((car->flags & 0x20u) || e->dead) {
            /* 0x42b830: a dead car's engine stops and its starter with it (flags 1 and 8 cleared). The port clears 8
             * only: sfx.c already silences a dead car's engine, and the engine flag is left to the dynamics */
            car->flags &= ~8u;
        }
        if (c->starting) {
            c->timer -= dt;
            if (c->timer <= 0) {
                c->timer = 0;
                c->starting = 0;
                if ((car->flags & 0x8c08u) == 8u) {
                    car->flags |= DYN_ENGINE_ON;    /* event 1: sfx.c starts the engine's loop from the flag */
                    ignition_stop(g, i);
                }
                car->flags &= ~8u;                  /* (the original clears 0x400, 0x800, 0x8000 too; proj.c owns those) */
            }
        }
        if (c->dead_horn) {
            c->dead_timer -= dt;
            if (c->dead_timer <= 0) {
                c->dead_horn = 0;
                if (i != g->player) vsnd_horn_off(g, i);   /* 0x42b830 at 0x42ba33 / 0x42ba7e; the player's is left */
            }
        }
    }
    if (g->player >= 0 && g->ent[g->player].has_car) tyres(g, g->player);
}
