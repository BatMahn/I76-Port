/*
 * wreck.c - cars dying of damage and falls, destroyed structure parts changing shape, signs knocked flying
 * (wreck.h says what is rebuilt; docs/DECOMP.md "Wrecks" has the addresses, ASSUMPTIONS.md the placeholders).
 */
#include "wreck.h"
#include "melee.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "defs.h"
#include "fx.h"
#include "debris.h"
#include "game.h"
#include "ground.h"
#include "special.h"
#include "vsf.h"

#define NSLOT    10          /* the slots kept here: wheels 0 .. 5, driver 6, engine 7, suspension 8, brakes 9 */
#define NALL     20          /* +0x3a8's slots: also weapons 10 .. 16 (combat.c) and add-ons 17 .. 19 (special.c) */
#define TABLE    251         /* 0x573490 .. 0x57387c */
#define FLAG_DEAD 0x20u

enum { C_DRIVER = 20, C_ENGINE = 21, C_BRAKES = 22, C_SUSPENSION = 23, C_WHEEL = 30 };

typedef struct {
    int   cls;               /* 0: the slot is empty */
    int   hp, hp_max;        /* the component's record: engine, driver, suspension +0 / +4; brakes, wheels +4 / +8 */
    float base;              /* brakes +0xc (strength), suspension +0x18 (stiffness), wheels +0x10 (grip) */
    float roll;              /* wheels +0x18 (rolling) */
    float hit;               /* suspension +0x1c: (100 - SUSP percentage) / 100, a collision's share (0x487e50) */
    float s0c;               /* suspension +0xc (0x430580 keeps it up to date; what reads it is not traced) */
    int   wheel;             /* wheels: which of dyn_car's four, -1 none */
} wcomp;

typedef struct {
    int   car;
    wcomp c[NSLOT];
    int   count[7], list[7][17];   /* +0x1a0, +0x1bc (0x4294e0) */
    float wear;              /* +0x458: surface damage not yet taken (0x42a5d0) */
    float timer;             /* +0x450: 10 at death (what counts it down is not traced) */
} wcar;

typedef struct {
    int    parts;
    char  (*cur)[17];        /* the model each part has now (0x47db20 compares names) */
    char  (*dest)[17];       /* its destroyed state at full detail: SGEO group 1 */
    int   *parent;           /* part index, -1 the object, -2 a ground pad (class 81 under "world": not in the tree) */
    int   *model;            /* the scene's model index for the part, -1 none */
    uint32_t *flags, *cls;
    /* a sign knocked off (0x434950 -> 0x45b760): the object as a flying piece (class 53) */
    int    flying, gone;
    float  m[9], vel[3], spin[3], centre[3];
    double pos[3], end;
} wobj;

struct wreck_sys {
    int     n;
    wcar   *car;
    wobj   *obj;
    uint32_t seed;           /* rand() (0x496200) - the port's own sequence */
    float   table[TABLE];    /* 0x461750: srand(0), then each 0.2 x the sum of ten rand() / 32767 - 1 */
    int     next;            /* 0x573488 */
    int     trace;
};

static int wrand(wreck_sys *w)
{
    w->seed = w->seed * 214013u + 2531011u;
    return (int)((w->seed >> 16) & 0x7fff);
}

static void game_logf(game *g, const char *fmt, const char *a)
{
    char line[200];
    snprintf(line, sizeof line, fmt, a);
    game_log(g, line);
}

/* ---- set-up ---- */

static void car_setup(game *g, wreck_sys *w, int i)
{
    wcar *wc = &w->car[i];
    dyn_car *c = &g->ent[i].car;
    char file[24];
    size_t len = 0, l2 = 0, l3 = 0;
    vcf_def vcf;
    vdf_def vdf;
    cdf_def cdf;
    int have_vdf = 0, have_cdf = 0, player = i == g->player;
    special_car_made(g, i);   /* 0x4294e0 -> 0x471df0: the blower and the heated seats (special.c) */
    wc->car = 1;
    snprintf(file, sizeof file, "%s.vcf", g->ent[i].def->name);
    uint8_t *d = i76fs_read(g->fs, file, &len), *d2 = NULL, *d3 = NULL;
    if (!d || vcf_load(d, len, &vcf)) { free(d); wc->car = 0; return; }
    if ((d2 = i76fs_read(g->fs, vcf.vdf, &l2)) != NULL && !vdf_load(d2, l2, &vdf)) have_vdf = 1;
    if ((d3 = i76fs_read(g->fs, "compnent.cdf", &l3)) != NULL && !cdf_load(d3, l3, &cdf)) have_cdf = 1;
    /* 0x429170: the engine (+0x3c4, class 21: 300 / 300 by 0x42f330), brakes (+0x3cc, 22: 150, 0x4303b0), suspension
     * (+0x3c8, 23: 200, 0x430530), the driver (+0x3c0, 20: 400, 0x434510); 0x487e50 puts each COMPNENT.CDF row's
     * first word in as hit points (and maximum) */
    wc->c[6].cls = C_DRIVER;     wc->c[6].hp = 400;
    wc->c[7].cls = C_ENGINE;     wc->c[7].hp = 300;
    wc->c[8].cls = C_SUSPENSION; wc->c[8].hp = 200;
    wc->c[9].cls = C_BRAKES;     wc->c[9].hp = 150;
    wc->c[8].hit = 1.0f;
    if (have_cdf) {
        if (vcf.engine < (uint32_t)cdf.nengine) wc->c[7].hp = (int)cdf.engine[vcf.engine].w0;
        if (vcf.suspension < (uint32_t)cdf.nsuspension) {
            wc->c[8].hp = (int)cdf.suspension[vcf.suspension].w0;
            wc->c[8].hit = (100.0f - cdf.suspension[vcf.suspension].percent) * 0.01f;
        }
        if (vcf.brakes < (uint32_t)cdf.nbrakes) wc->c[9].hp = (int)cdf.brakes[vcf.brakes].w0;
    }
    wc->c[8].base = c->suspension;   /* +0x18: the SUSP row's stiffness (dyn_init has it) */
    wc->c[8].s0c = 1.0f;
    wc->c[9].base = c->brake;        /* +0xc: 0x4304f0's strength */
    /* the wheels (class 30, 0x42faf0: 100 / 100, grip and rolling 1): WLOC's fitted slots with a wheel definition */
    for (int s = 0; have_vdf && s < 6 && s < vdf.nwheel; s++) {
        const char *wn = vcf.wdf[s / 2];
        if (!vdf.wheel[s].used || !wn[0] || !strcmp(wn, "null")) continue;
        wc->c[s].cls = C_WHEEL;
        wc->c[s].hp = 100;
        wc->c[s].base = wc->c[s].roll = 1.0f;
        wc->c[s].wheel = s == 2 || s == 3 ? -1 : (s < 2 ? 0 : 2) + (vdf.wheel[s].pos[0] < 0 ? 0 : 1);
    }
    for (int s = 0; s < NSLOT; s++) {
        if (!wc->c[s].cls) continue;
        if (player) wc->c[s].hp *= 4;    /* 0x4294e0: the player's car (single player) x 4 */
        wc->c[s].hp_max = wc->c[s].hp;
    }
    /* 0x4294e0: the regions' lists, in this order; slots 0, 1, 4, 5 and 6 .. 9 go in whether fitted or not (an
     * empty pick is drawn again); 2 and 3 only when slot 3 is fitted. Then the weapons (10 .. 15, by their group:
     * 0x455140) and the add-ons (17, 18: a random region each); then -1 in every region, and twice more at the top */
    static const struct { int slot, mask; } order[] = { { 0, 9 }, { 1, 3 }, { 4, 0x30 }, { 5, 0x24 }, { 2, 0x10 }, { 3, 4 },
                                                         { 6, 0x40 }, { 7, 0xb }, { 8, 0x3f }, { 9, 0x3f } };
    for (size_t k = 0; k < sizeof order / sizeof order[0]; k++) {
        if ((order[k].slot == 2 || order[k].slot == 3) && !wc->c[3].cls) continue;
        for (int r = 0; r < 7; r++)
            if (order[k].mask & (1 << r)) wc->list[r][wc->count[r]++] = order[k].slot;
    }
    for (int s = 10; s < 16; s++) {
        int hp, hp_max, a, b, mask = 0;
        float x;
        if (!combat_weapon_comp(g, i, s - 10, &hp, &hp_max, &a, &b, &x)) continue;   /* an empty slot (0x455140: 3) */
        /* the group's +0xc (b) 3: every region; b 1: by the hardpoint's x (0x67 left, 0x79 right, else 0x7f);
         * otherwise by its +8 (a, the table 0x429c38): 1 front 3 / 9 / 1, 2 back 0x24 / 0x30 / 0x20 (0x20 always for
         * b 4), 3 0x10, 4 4, others none ("fldz; fcomp x": x < 0 the first, x > 0 the second) */
        if (b == 3) mask = 0x7f;
        else if (b == 1) mask = x < 0 ? 0x67 : x > 0 ? 0x79 : 0x7f;
        else if (a == 1) mask = x < 0 ? 3 : x > 0 ? 9 : 1;
        else if (a == 2) mask = b == 4 ? 0x20 : x < 0 ? 0x24 : x > 0 ? 0x30 : 0x20;
        else if (a == 3) mask = 0x10;
        else if (a == 4) mask = 4;
        for (int r = 0; r < 7; r++)
            if (mask & (1 << r)) wc->list[r][wc->count[r]++] = s;
    }
    for (int s = 17; s < 19; s++) {
        int hp, hp_max;
        if (!special_slot(g, i, s - 17, &hp, &hp_max)) continue;
        int r = wrand(w) % 7;                    /* rand() % 7: one region */
        wc->list[r][wc->count[r]++] = s;
    }
    for (int r = 0; r < 7; r++) wc->list[r][wc->count[r]++] = -1;
    for (int r = 0; r < 2; r++) wc->list[6][wc->count[6]++] = -1;
    if (have_vdf) vdf_free(&vdf);
    free(d);
    free(d2);
    free(d3);
}

static void obj_setup(game *g, wobj *o, int i)
{
    char file[24];
    size_t len = 0;
    sdf_def sdf;
    snprintf(file, sizeof file, "%s.sdf", g->ent[i].def->name);
    uint8_t *d = i76fs_read(g->fs, file, &len);
    if (!d) return;
    if (!sdf_load(d, len, &sdf)) {
        int n = sdf.geo.nparts;
        o->cur = calloc((size_t)n + 1, sizeof *o->cur);
        o->dest = calloc((size_t)n + 1, sizeof *o->dest);
        o->parent = calloc((size_t)n + 1, sizeof *o->parent);
        o->model = calloc((size_t)n + 1, sizeof *o->model);
        o->flags = calloc((size_t)n + 1, sizeof *o->flags);
        o->cls = calloc((size_t)n + 1, sizeof *o->cls);
        if (o->cur && o->dest && o->parent && o->model && o->flags && o->cls) {
            o->parts = n;
            for (int k = 0; k < n; k++) {
                const def_part *p = &sdf.geo.part[k];
                /* 0x493ed0 -> 0x47d700: group 1 (destroyed, detail 0) is level 1 of the part's model states; 0x492c50
                 * gives no name for "null" or an empty one, which leaves the state empty */
                snprintf(o->cur[k], sizeof o->cur[k], "%s", p->name);
                if (sdf.geo.ngroups > 1) snprintf(o->dest[k], sizeof o->dest[k], "%s", sdf.geo.part[n + k].name);
                if (!strcmp(o->dest[k], "null")) o->dest[k][0] = 0;
                o->flags[k] = p->flags;
                o->cls[k] = p->cls;
                o->model[k] = -1;
                o->parent[k] = -1;
                if (strcmp(p->parent, "world") && strcmp(p->parent, "null")) {
                    for (int q = 0; q < n; q++)
                        if (!strcmp(sdf.geo.part[q].name, p->parent)) { o->parent[k] = q; break; }
                } else if (p->cls == 81) {
                    o->parent[k] = -2;    /* 0x493ed0: a class-81 part under "world" goes to the ground list (0x48e120) */
                }
            }
            int models = scene_object_models(g->scn, g->ent[i].scene_id);
            for (int m = 0; m < models; m++) {
                int k = scene_object_part_index(g->scn, g->ent[i].scene_id, m);
                if (k >= 0 && k < n) o->model[k] = m;
            }
        }
        sdf_free(&sdf);
    }
    free(d);
}

static int is_structure(uint32_t c) { return c == 2 || c == 3 || c == 4 || c == 11 || c == 12; }   /* 0x42e5a0 */

wreck_sys *wreck_new(game *g)
{
    wreck_sys *w = calloc(1, sizeof *w);
    if (!w) return NULL;
    w->n = g->nent;
    w->car = calloc((size_t)g->nent + 1, sizeof *w->car);
    w->obj = calloc((size_t)g->nent + 1, sizeof *w->obj);
    if (!w->car || !w->obj) { wreck_free(w); return NULL; }
    w->seed = 1;
    /* 0x461750: the table 0x4617e0 draws from, after srand(0) */
    {
        uint32_t s = 0;
        for (int k = 0; k < TABLE; k++) {
            float sum = 0;
            for (int j = 0; j < 10; j++) {
                s = s * 214013u + 2531011u;
                sum = (float)((s >> 16) & 0x7fff) * 3.0518509e-05f + sum;
            }
            w->table[k] = sum * 0.2f - 1.0f;
        }
    }
    for (int i = 0; i < g->nent; i++) {
        if (g->ent[i].scene_id < 0) continue;
        if (g->ent[i].has_car) car_setup(g, w, i);
        else if (is_structure(g->ent[i].def->cls)) obj_setup(g, &w->obj[i], i);
    }
    return w;
}

/* melee.c: the entity's slot holds a new car (0x462b90): its components as made */
void wreck_vehicle_reset(game *g, int ent)
{
    wreck_sys *w = g->wreck;
    if (!w || ent < 0 || ent >= w->n) return;
    memset(&w->car[ent], 0, sizeof w->car[ent]);
    if (g->ent[ent].scene_id >= 0 && g->ent[ent].has_car) car_setup(g, w, ent);
}

void wreck_free(wreck_sys *w)
{
    if (!w) return;
    for (int i = 0; w->obj && i < w->n; i++) {
        wobj *o = &w->obj[i];
        free(o->cur); free(o->dest); free(o->parent); free(o->model); free(o->flags); free(o->cls);
    }
    free(w->obj);
    free(w->car);
    free(w);
}

void wreck_trace(game *g, int on) { if (g->wreck) g->wreck->trace = on; }

/* carry: vehscn.vsf's conditions (0x487570 / 0x487730): a fitted component's hit points only */
void wreck_component_set(game *g, int ent, int slot, int hp)
{
    wreck_sys *w = g->wreck;
    if (!w || ent < 0 || ent >= w->n || !w->car[ent].car || slot < 0 || slot >= NSLOT || !w->car[ent].c[slot].cls) return;
    w->car[ent].c[slot].hp = hp;
}

int wreck_components(const game *g, int ent, int hp[10], int hp_max[10])
{
    const wreck_sys *w = g->wreck;
    if (!w || ent < 0 || ent >= w->n || !w->car[ent].car) return 0;
    int n = 0;
    for (int s = 0; s < NSLOT; s++) {
        const wcomp *c = &w->car[ent].c[s];
        hp[s] = c->cls ? c->hp : -1;
        hp_max[s] = c->cls ? c->hp_max : -1;
        n += c->cls != 0;
    }
    return n;
}

/* ---- cars ---- */

static int counted(const dmg_info *D)
{
    int sum = 0;
    for (int k = 0; k < 4; k++)
        if (D->types & (1u << k)) sum += D->amount[k];
    return sum;
}

/* what a component's state does to the car (the tails of 0x42f380, 0x4303f0, 0x430580, 0x42fca0) */
static void comp_effect(game *g, int ent, wcomp *c, int destroyed)
{
    dyn_car *car = &g->ent[ent].car;
    float share = c->hp_max ? (float)c->hp / (float)c->hp_max : 0;
    switch (c->cls) {
    case C_ENGINE: {
        /* +0x18, which the engine's power is multiplied by: at least 0.4 for the player's car, 0.275 for others */
        float least = ent == g->player ? 0.4f : 0.275f;
        car->engine.health = destroyed || share < least ? least : share;
        break;
    }
    case C_BRAKES: {
        float least = c->base * 0.2f, b = share * c->base;
        car->brake = destroyed || b < least ? least : b;
        break;
    }
    case C_SUSPENSION:
        if (destroyed) { c->s0c = 5.0f; car->suspension = 0.5f; break; }
        c->s0c = 5.0f - (5.0f - 1.0f) * share;
        car->suspension = (c->base - 0.5f) * share + 0.5f;
        break;
    case C_WHEEL:
        if (c->wheel < 0) break;
        if (destroyed) { car->wheel[c->wheel].grip = 0.5f; car->wheel[c->wheel].rolling = 2.0f; break; }
        {
            float grip = share * c->base;
            car->wheel[c->wheel].grip = grip < 0.5f ? 0.5f : grip;
            car->wheel[c->wheel].rolling = (2.0f - c->roll) * ((float)(c->hp_max - c->hp) / (float)c->hp_max) + c->roll;
        }
        break;
    }
}

/* the components' damage functions (0x42f380 engine, 0x434540 driver, 0x4303f0 brakes, 0x430580 suspension,
 * 0x42fca0 wheels): each counted amount in turn comes off the hit points; one larger than what is left destroys the
 * component, keeps the excess and stops there (1) */
static int comp_damage(game *g, int ent, wcomp *c, dmg_info *D)
{
    for (int k = 0; k < 4; k++) {
        if (!(D->types & (1u << k))) continue;
        int a = D->amount[k], cmp = a;
        if (c->cls == C_SUSPENSION && (D->types & 8)) cmp = (int)((float)a * c->hit + 0.5f);   /* a collision, scaled */
        if (cmp > c->hp) {
            D->amount[k] = cmp - c->hp;
            c->hp = 0;
            comp_effect(g, ent, c, 1);
            return 1;
        }
        c->hp -= a;
        D->amount[k] = 0;
    }
    comp_effect(g, ent, c, 0);
    return 0;
}

/* a slot of +0x3a8 as 0x42bf90 / 0x42d0a0 see it: filled or not, its hit points and maximum (the tables 0x42c434 /
 * 0x42c474 by class: 20, 21, 23 +0 / +4; 22, 30 +4 / +8; 24 (add-on) +8 / +0xc; 50 (weapon) 0x456890 / 0x4568d0) */
static int slot_get(game *g, int ent, const wcar *wc, int s, int *hp, int *hp_max)
{
    *hp = *hp_max = 0;
    if (s < 0) return 0;
    if (s < NSLOT) {
        if (!wc->c[s].cls) return 0;
        *hp = wc->c[s].hp;
        *hp_max = wc->c[s].hp_max;
        return 1;
    }
    if (s < 17) {
        int a, b;
        float x;
        return combat_weapon_comp(g, ent, s - 10, hp, hp_max, &a, &b, &x);
    }
    if (s < NALL) return special_slot(g, ent, s - 17, hp, hp_max);
    return 0;
}

/* 0x42d0a0: the share of all component hit points left (slots 0 - 19) */
static double comp_share(game *g, int ent, const wcar *wc)
{
    long have = 0, most = 0;
    for (int s = 0; s < NALL; s++) {
        int hp, hp_max;
        if (!slot_get(g, ent, wc, s, &hp, &hp_max)) continue;
        have += hp;
        most += hp_max;
    }
    /* (fild / fild / fdivp: 0 / 0 would be a NaN; every car has its driver) */
    return most ? (double)have / (double)most : 0;
}

static const char *slot_name(int s)
{
    static const char *const n[NALL] = { "wheel FR", "wheel FL", "wheel MR", "wheel ML", "wheel RR", "wheel RL", "driver", "engine", "suspension", "brakes",
                                         "weapon 1", "weapon 2", "weapon 3", "weapon 4", "weapon 5", "weapon 6", "weapon 7", "add-on 1", "add-on 2", "add-on 3" };
    return s >= 0 && s < NALL ? n[s] : "?";
}

/* 0x42bf90: one blow to the components of a region. Returns what is left of it (0: nothing goes on) */
static int comp_hit(game *g, int ent, int region, dmg_info *D, int may_kill, float health)
{
    wreck_sys *w = g->wreck;
    wcar *wc = &w->car[ent];
    int slot, hp, hp_max;
    /* add-ons of class 9 (cup holders) that 0x42d940 allows: rand() % 100 < 10 turns the blow aside (special.c) */
    if (special_cup_holders(g, ent) && wrand(w) % 100 < 10) {
        D->types = 0;
        special_turned(g, ent);
        if (w->trace) printf("  [%6.2f] %s: region %d, the cup holders turn the blow aside\n", g->time, g->ent[ent].def->name, region);
        return 0;
    }
    if ((D->extra & 1) && health < 33.0f) {
        /* the hand gun against a car in poor health: at the driver */
        slot = 6;
        D->amount[2] = (wrand(w) & 0x32) + 0x4b;
    } else {
        for (;;) {
            slot = wc->list[region][wrand(w) % wc->count[region]];
            if (slot == -1) { D->types = 0; return 0; }
            if (slot_get(g, ent, wc, slot, &hp, &hp_max) && slot != 6) break;
        }
    }
    int filled = slot_get(g, ent, wc, slot, &hp, &hp_max);
    if (filled && hp) {
        /* 0x425df0: the class's damage function - 0x42f380 ... for the car's own parts, 0x456110 for a weapon,
         * 0x42d8a0 for an add-on */
        int before = hp, sum0 = counted(D), gone;
        if (slot < NSLOT) {
            wcomp *c = &wc->c[slot];
            gone = comp_damage(g, ent, c, D);
            if (c->cls == C_WHEEL) debris_wheel(g, ent, slot, c->hp, c->hp_max);   /* 0x42bf90 -> 0x42c4b0 (debris.c) */
        } else if (slot < 17) gone = combat_weapon_damage(g, ent, slot - 10, D);
        else gone = special_damage(g, ent, slot - 17, D);
        slot_get(g, ent, wc, slot, &hp, &hp_max);
        if (w->trace)
            printf("  [%6.2f] %s: region %d, %s takes %d: %d -> %d of %d%s\n", g->time, g->ent[ent].def->name, region, slot_name(slot),
                   slot >= 17 ? before - hp : sum0 - counted(D), before, hp, hp_max, gone ? " (destroyed)" : "");
        return gone ? counted(D) : 0;
    }
    if (may_kill) {
        /* a component already destroyed: the roll that kills the car */
        float most = ent == g->player ? 0.1f : 2.5f;
        int sum = counted(D), r = wrand(w) % 100;
        double share = comp_share(g, ent, wc);
        if (w->trace)
            printf("  [%6.2f] %s: region %d, %s is gone: %d x %.1f against roll %d x share %.3f\n", g->time, g->ent[ent].def->name, region,
                   slot_name(slot), sum, (double)most, r, share);
        if ((double)((float)sum * most) > (double)(float)r * share) {
            g->ent[ent].car.flags |= slot == 6 ? 0x4020u : FLAG_DEAD;
            return 0;
        }
    }
    /* it soaks a quarter of its hit points from the blow (sar: the maximum >> 2) */
    unsigned v = filled ? (unsigned)(hp_max >> 2) : 0;
    for (int k = 0; k < 4; k++) {
        if (!(D->types & (1u << k))) continue;
        if (v < (unsigned)D->amount[k]) { D->amount[k] -= (int32_t)v; return 0; }
        v -= (unsigned)D->amount[k];
        D->amount[k] = 0;
    }
    return counted(D);
}

int wreck_component_hit(game *g, int ent, int slot, int amount)
{
    wreck_sys *w = g->wreck;
    int hp, hp_max, gone = 0;
    if (!w || ent < 0 || ent >= w->n || !w->car[ent].car || !slot_get(g, ent, &w->car[ent], slot, &hp, &hp_max) || !hp) return 0;
    dmg_info D;
    memset(&D, 0, sizeof D);
    D.attacker = -1;
    D.types = 1;
    D.amount[0] = amount;
    if (slot < NSLOT) gone = comp_damage(g, ent, &w->car[ent].c[slot], &D);
    else if (slot < 17) gone = combat_weapon_damage(g, ent, slot - 10, &D);
    else gone = special_damage(g, ent, slot - 17, &D);
    int now, most;
    slot_get(g, ent, &w->car[ent], slot, &now, &most);
    if (w->trace) printf("  [%6.2f] %s: (harness) %s takes %d: %d -> %d of %d%s\n", g->time, g->ent[ent].def->name, slot_name(slot), amount, hp, now, most,
                         gone ? " (destroyed)" : "");
    return gone;
}

static const float spin_table[4][3] = {   /* 0x4a66b8 */
    { 0.39269909f, 0, 0.19634955f }, { 0.39269909f, 0, -0.19634955f }, { -0.39269909f, 0, 0.19634955f }, { -0.39269909f, 0, -0.19634955f } };

/* the end of 0x429eb0 once the car is dead */
static void car_died(game *g, int ent)
{
    wreck_sys *w = g->wreck;
    game_entity *e = &g->ent[ent];
    dyn_car *c = &e->car;
    if (e->dead) return;
    w->car[ent].timer = 10.0f;
    c->flags |= 0x80008000u;
    if (!(c->flags & 0x4000)) {
        /* 0x42c580: the wreck. (The explosion is fx.c's; the damaged look on every side, 0x42c4b0
         * level 4, the wheels coming off and the sounds are not rebuilt) */
        c->flags &= ~0x40u;
        fx_car_wrecked(g, ent);                   /* fx.c: the explosion (0x4540d0, x1_carx1) */
        debris_car_wrecked(g, ent);               /* debris.c: skins at level 4 (0x42c4b0), the tail (0x42b830) */
        vsnd_car_died(g, ent, 0);                 /* vsnd.c: 0x4683c0(7), "vexplode.wav" */
        float a = (float)wrand(w) * 3.0518509e-05f * 2.0f + 2.0f;
        float b = (float)wrand(w) * 3.0518509e-05f + 1.0f;
        /* 0x476170 -> 0x476020(car, rand() % 4, a, b x 6, 1): a spin, and a hop of b x 6 (at most 20 up) */
        int k = wrand(w) & 3;
        for (int i = 0; i < 3; i++) c->angvel[i] = spin_table[k][i] * a;
        c->vel[1] += b * 6.0f;
        if (c->vel[1] > 20.0f) c->vel[1] = 20.0f;
        c->speed = sqrtf(c->vel[0] * c->vel[0] + c->vel[1] * c->vel[1] + c->vel[2] * c->vel[2]);
        c->inv_speed = c->speed > 0.0001f ? 1.0f / c->speed : 1e30f;
        c->flags |= DYN_AIRBORNE;
    }
    if (c->flags & 0x4000) vsnd_car_died(g, ent, 1);   /* vsnd.c: 0x429eb0's 0x476440(ent, 1), the horn held down */
    e->dead = 1;                                  /* the entity's 0x200 */
    if (!(e->def->flags & 0x10)) vsf_car_died(g, ent);   /* carry: 0x488950 unless 0x42e620 (the player's flag) */
    game_logf(g, c->flags & 0x4000 ? "destroyed: %s (the driver is dead)" : "destroyed: %s", e->def->name);
}

void wreck_vehicle_damage(game *g, int ent, int region, dmg_info *D, int rest)
{
    wreck_sys *w = g->wreck;
    if (!w || ent < 0 || ent >= w->n || !w->car[ent].car || region < 0 || region > 6) return;
    while (rest) rest = comp_hit(g, ent, region, D, 1, (float)combat_health(g, ent));
    fx_car_damaged(g, ent);                       /* fx.c: 0x42d230, the smoke */
    if (g->ent[ent].car.flags & FLAG_DEAD) {
        int was = g->ent[ent].dead;
        car_died(g, ent);
        /* shell3: 0x429eb0's end - in a melee, a car the player's destroyed counts (0x4072e0) */
        if (!was && g->melee && D && D->attacker >= 0 && D->attacker == g->player) melee_kill(g, ent);
    }
}

int wreck_vehicle_health(const game *g, int ent, double *out)
{
    const wreck_sys *w = g->wreck;
    if (!w || ent < 0 || ent >= w->n || !w->car[ent].car) return 0;
    const wcar *wc = &w->car[ent];
    /* 0x40aae0: engine, suspension, brakes, then the wheels at +0x3b8, +0x3bc, +0x3a8, +0x3ac (300 / 300 for one
     * that is not fitted) */
    static const int slots[7] = { 7, 8, 9, 4, 5, 0, 1 };
    float least = 3.4028235e38f;
    int broken = 0;
    for (int i = 0; i < 7; i++) {
        const wcomp *c = &wc->c[slots[i]];
        float v = c->cls ? (float)c->hp / (float)c->hp_max : 1.0f;
        if (v < 0.02f) { broken++; continue; }
        if (v > 1.0f) v = 1.0f;
        if (v < least) least = v;
    }
    if (least >= 0.9999f && !broken) return 0;   /* every component whole: armour and chassis decide */
    *out = broken == 0 ? least * 13.0 + 15.0 : broken == 1 ? least * 8.0 + 5.0 : broken == 2 ? least * 5.0 : least * 0.1;
    return 1;
}

void wreck_destroy_vehicle(game *g, int ent)
{
    if (!g->wreck || ent < 0 || ent >= g->nent || !g->ent[ent].has_car) return;
    dyn_car *c = &g->ent[ent].car;
    if (g->ent[ent].def->cls == 9) { c->throttle = -1.0f; return; }   /* 0x42b790 is class 1's only; 0x40b110's throttle -1 */
    if (c->flags & 0x8020) return;               /* 0x42b790 */
    c->flags |= FLAG_DEAD;
    car_died(g, ent);                             /* 0x429eb0 without damage */
}

/* 0x42a5d0: surface damage (amount accumulated over the frame's steps) */
static void surface_wear(game *g, int ent, float amount)
{
    wreck_sys *w = g->wreck;
    wcar *wc = &w->car[ent];
    if (g->ent[ent].car.flags & FLAG_DEAD) return;
    wc->wear += amount;
    dmg_info D;
    memset(&D, 0, sizeof D);
    D.attacker = -1;
    D.types = 8;
    D.amount[3] = (int32_t)wc->wear;
    wc->wear -= (float)D.amount[3];
    if (w->trace && D.amount[3]) printf("  [%6.2f] %s: surface wear %d\n", g->time, g->ent[ent].def->name, D.amount[3]);
    int region = wrand(w) % 6;
    static const int side[6] = { 0, 1, 1, 2, 2, 3 };   /* the jump table at 0x42a720 */
    int rest = combat_vehicle_armour(g, ent, side[region], &D);
    while (rest) rest = comp_hit(g, ent, region, &D, 0, 100.0f);
    fx_car_damaged(g, ent);                       /* fx.c: 0x42d230, the smoke */
}

/* ---- structures ---- */

void wreck_part_destroyed(game *g, int ent, int k)
{
    wreck_sys *w = g->wreck;
    if (!w || ent < 0 || ent >= w->n) return;
    wobj *o = &w->obj[ent];
    if (k < 0 || k >= o->parts) return;
    /* 0x47db20(part, 1): the destroyed state's name; the same name changes nothing */
    if (!strcmp(o->cur[k], o->dest[k])) return;
    memcpy(o->cur[k], o->dest[k], sizeof o->cur[k]);
    if (o->model[k] >= 0) scene_part_model(g->scn, g->ent[ent].scene_id, o->model[k], o->dest[k]);
    if (w->trace) printf("  [%6.2f] %s: part %d now %s\n", g->time, g->ent[ent].def->name, k, o->dest[k][0] ? o->dest[k] : "(no model)");
}

/* 0x46b5a0: a part (flag bit 0 left out) and all its children get boxes from their models */
static void box_tree(game *g, int ent, const wobj *o, int q)
{
    if (!(o->flags[q] & 1) && o->model[q] >= 0) scene_part_box_from_model(g->scn, g->ent[ent].scene_id, o->model[q]);
    for (int c = 0; c < o->parts; c++)
        if (o->parent[c] == q) box_tree(g, ent, o, c);
}

void wreck_part_rebuild(game *g, int ent, int k)
{
    wreck_sys *w = g->wreck;
    if (!w || ent < 0 || ent >= w->n) return;
    wobj *o = &w->obj[ent];
    if (k < 0 || k >= o->parts || o->parent[k] == -2) return;
    /* 0x46b280: boxes (0x46b5a0); the part kinds (0x46b480 / 0x46b830: a part without a model has none - col.c and
     * combat.c pass over a model the scene no longer has); the object's reach (0x42eb90 / 0x42e9f0) */
    /* 0x46b5a0 from part k walks it and the parts after it among its parent's children - 0x41f320 puts each new
     * part first, so those made before it */
    for (int q = 0; q <= k; q++)
        if (o->parent[q] == o->parent[k]) box_tree(g, ent, o, q);
    game_entity *e = &g->ent[ent];
    float c[3], r;
    if (!scene_object_bounds(g->scn, e->scene_id, c, &r)) {
        memcpy(e->bound_centre, c, sizeof c);
        e->bound_radius = r;
    }
    ground_rebuild(g->ground, g, ent);             /* 0x46b280 -> 0x4775c0 / 0x4774e0: the drivable surfaces again */
}

/* the object's parts out of sight: a flying piece's end (0x4257c0 / 0x41f4b0) */
static void hide(game *g, int ent)
{
    if (g->wreck->trace) printf("  [%6.2f] %s's flying piece is gone\n", g->time, g->ent[ent].def->name);
    int models = scene_object_models(g->scn, g->ent[ent].scene_id);
    for (int m = 0; m < models; m++) scene_part_model(g->scn, g->ent[ent].scene_id, m, NULL);
}

int wreck_sign_hit(game *g, int ent, const dmg_info *D)
{
    wreck_sys *w = g->wreck;
    if (!w || ent < 0 || ent >= w->n) return 0;
    wobj *o = &w->obj[ent];
    game_entity *e = &g->ent[ent];
    /* 0x434950: a collision or damage of type 1 */
    if (!(D->types & 0xa) || o->flying || o->gone) return 0;
    float v[3];
    v[0] = ((float)wrand(w) * 3.0518509e-05f - 0.5f) * 10.0f;
    v[1] = (float)wrand(w) * 3.0518509e-05f * 20.0f;
    v[2] = ((float)wrand(w) * 3.0518509e-05f - 0.5f) * 10.0f;
    /* 0x423eb0: out of the collision lists (cars and shots pass through, allBlgDead no longer counts it) */
    e->solid = 0;
    /* 0x45b760(object, v, 1, its collision record) -> class 53: the object's place and its reach's middle, a life of
     * 15 s (0x45bc10); 0x4617e0 adds 10 x and sets the spin to 20 x entries of 0x461750's table */
    o->flying = 1;
    o->end = g->time + 15.0;
    memcpy(o->m, e->right, sizeof e->right);
    memcpy(o->m + 3, e->up, sizeof e->up);
    memcpy(o->m + 6, e->fwd, sizeof e->fwd);
    for (int i = 0; i < 3; i++) o->pos[i] = e->pos[i];
    memcpy(o->centre, e->bound_centre, sizeof o->centre);
    for (int i = 0; i < 3; i++) { o->vel[i] = w->table[w->next] * 10.0f + v[i]; w->next = (w->next + 1) % TABLE; }
    for (int i = 0; i < 3; i++) { o->spin[i] = w->table[w->next] * 20.0f; w->next = (w->next + 1) % TABLE; }
    if (w->trace) printf("  [%6.2f] %s knocked off: %.1f %.1f %.1f\n", g->time, e->def->name, (double)o->vel[0], (double)o->vel[1], (double)o->vel[2]);
    return 1;
}

/* 0x471d40 (as dyn.c's): turn rows by w x dt - rotZ(c) x (rotX(a) x rotY(b)), each angle -rate x dt */
static void turn(float m[9], const float w[3], float dt)
{
    float a = -(w[0] * dt), b = -(w[1] * dt), gm = -(w[2] * dt);
    float sa = sinf(a), ca = cosf(a), sb = sinf(b), cb = cosf(b), sg = sinf(gm), cg = cosf(gm);
    const float ry[3][3] = { { cb, 0, -sb }, { 0, 1, 0 }, { sb, 0, cb } };
    const float rx[3][3] = { { 1, 0, 0 }, { 0, ca, sa }, { 0, -sa, ca } };
    const float rz[3][3] = { { cg, sg, 0 }, { -sg, cg, 0 }, { 0, 0, 1 } };
    float t[3][3], r[3][3], o[9];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) t[i][k] = rx[i][0] * ry[0][k] + rx[i][1] * ry[1][k] + rx[i][2] * ry[2][k];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) r[i][k] = rz[i][0] * t[0][k] + rz[i][1] * t[1][k] + rz[i][2] * t[2][k];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) o[i * 3 + k] = r[i][0] * m[k] + r[i][1] * m[3 + k] + r[i][2] * m[6 + k];
    memcpy(m, o, sizeof o);
}

/* 0x45bca0: a flying piece's frame */
static void fly(game *g, int ent, float dt)
{
    wobj *o = &g->wreck->obj[ent];
    game_entity *e = &g->ent[ent];
    if (g->time > o->end) { o->flying = 0; o->gone = 1; hide(g, ent); return; }
    float c[3], *m = o->m;
    for (int i = 0; i < 3; i++) c[i] = (float)o->pos[i] + m[i] * o->centre[0] + m[3 + i] * o->centre[1] + m[6 + i] * o->centre[2];
    float vy0 = o->vel[1];
    /* 0x4719a0: gravity -9.8 */
    c[0] += o->vel[0] * dt;
    c[2] += o->vel[2] * dt;
    c[1] += (o->vel[1] + 0.5f * (-9.8f * dt)) * dt;
    o->vel[1] += -9.8f * dt;
    /* (0x48e210: a piece leaving the map goes - the port keeps it) */
    turn(m, o->spin, dt);
    dyn_world w;
    game_dyn_world(g, &w);
    float h, n[3];
    w.ground(w.user, c[0], c[1], c[2], &h, n);
    if (!(c[1] > h)) {
        float vy = (vy0 + o->vel[1]) * 0.5f;
        o->vel[1] = vy;
        if (vy > 0) { o->flying = 0; o->gone = 1; hide(g, ent); return; }
        float k = (n[1] * o->vel[1] + n[2] * o->vel[2] + n[0] * o->vel[0]) * -2.0f;
        c[1] = h;
        for (int i = 0; i < 3; i++) o->vel[i] = (k * n[i] + o->vel[i]) * 0.25f;
        if (fabsf(o->vel[1]) < 0.1f) {
            o->vel[0] = o->vel[1] = o->vel[2] = 0;
            o->spin[0] = o->spin[1] = o->spin[2] = 0;
        }
    }
    for (int i = 0; i < 3; i++) {
        o->pos[i] = c[i] - (m[i] * o->centre[0] + m[3 + i] * o->centre[1] + m[6 + i] * o->centre[2]);
        e->pos[i] = (float)o->pos[i];
    }
    memcpy(e->right, m, sizeof e->right);
    memcpy(e->up, m + 3, sizeof e->up);
    memcpy(e->fwd, m + 6, sizeof e->fwd);
    scene_move(g->scn, e->scene_id, e->right, e->up, e->fwd, e->pos);
}

void wreck_tick(game *g, float dt)
{
    wreck_sys *w = g->wreck;
    if (!w || dt <= 0) return;
    for (int i = 0; i < w->n; i++) {
        game_entity *e = &g->ent[i];
        if (w->car[i].car) {
            dyn_car *c = &e->car;
            /* 0x472360 / 0x472890: a fall of more than 35 (dyn.c marks it) */
            if (c->fell) {
                c->fell = 0;
                if (!(c->flags & 0x8020)) {
                    if (w->trace) printf("  [%6.2f] %s fell more than 35\n", g->time, e->def->name);
                    wreck_destroy_vehicle(g, i);
                }
            }
            float a = 0;
            for (int s = 0; s < 8; s++) {
                a += c->wear[s] * (float)g->msn->surface_row[s].damage;   /* 0x48e360 x the step's time */
                c->wear[s] = 0;
            }
            if (a > 0) surface_wear(g, i, a);
        }
        if (w->obj[i].flying) fly(g, i, dt);
    }
}
