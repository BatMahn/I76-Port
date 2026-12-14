/*
 * combat.c - hit points, damage and weapons (combat.h says what is rebuilt; docs/DECOMP.md "Damage and weapons" has
 * the addresses, ASSUMPTIONS.md the placeholders).
 */
#include "combat.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "defs.h"
#include "fx.h"
#include "debris.h"
#include "game.h"
#include "stab.h"
#include "handgun.h"
#include "proj.h"
#include "special.h"
#include "gunmodel.h"
#include "turret.h"
#include "heli.h"

#define MAX_WEAPONS 8
#define MAX_SHOTS   512
#define FLAG_DESTROYED 0x200u      /* entity +0x10 */

typedef struct {
    int      cls;                  /* part record +92 */
    uint32_t flags;                /* part record +96: entity flags (0xf000 the collision kind) */
    int      hp, hp_max;           /* 0x430e20: both from the part record's +100, for classes 2, 3, 4, 11, 12 */
    int      parent;               /* index of the parent part, -1: the object itself ("world") */
    int      has_record;           /* the class has a damage record (0x425700 with 0x42e5e0's classes) */
    uint32_t eflags;               /* the part entity's flags: FLAG_DESTROYED */
} cpart;

typedef struct {
    gdf_def  d;
    float    m[12];                /* the gun in the car: right, up, fwd, pos (hardpoint x GPOF record) */
    int      ammo;                 /* W+0x18 */
    float    reload, interval;     /* W+0x1c, W+0x20 */
    int      left, trigger, firing;/* W+0x24, W+0x44, W+0x48 */
    int      hard_type;            /* the hardpoint's type (VDF HLOC; 3 for a turret) */
    int      mount, hard_a;        /* WEPN's mount, the hardpoint's HLOC +0x14 (wgroup.c) */
    float    hm[12];               /* the hardpoint (combat_load_weapon) */
    uint32_t htype;
    turret  *tur;                  /* turret.c: a turret's parts (hardpoint type 3), NULL otherwise */
    int      hand;                 /* handgun.c: 1 / 2 a hand gun (0x433e40), 0 a .VCF's weapon */
    float    aim[2];               /* fixes: a hand gun's muzzle pitch, wanted / now (0x4333f0: its record +0x40 / +0x44) */
    int      hp, hp_max;           /* W+0xc, T+0x5c: GDFC +0x30 (0x457160); the .VCF's weapons are components 10 - 16 */
} weapon;

typedef struct {
    int      nparts;
    cpart   *part;
    /* vehicles: the record's +0x138 armour, +0x148 chassis, +0x158 / +0x168 their starting values, +0x178 / +0x18c
     * the copies the gauges read (a fifth, the top, starts at 100) */
    int      armour[4], chassis[4], armour_max[4], chassis_max[4], armour_shown[5], chassis_shown[5];
    long     penetrated;           /* what got past armour and chassis (0x42bf90, not rebuilt) */
    /* the driver record's +0xa6d4 shot, +0xa6d8 rammed, +0xa6dc attacked (frame numbers), +0xa6e4 .. +0xa6ec who,
     * +0xa6e0 Groove's fault */
    int      shot_frame, rammed_frame, attacked_frame, shot_by, rammed_by, attacked_by, grooves_fault;
    int      nweap;
    weapon   w[MAX_WEAPONS];
    char     sound[14];            /* structures: SDFC +0x39, played when one goes up (0x430900) */
    long     fired, hits, dealt;   /* the port's counters as a shooter */
} cent;

typedef struct {
    int      used, kind, shooter, n, damage;
    uint16_t types;
    float    life, travelled, pos[3], vel[3];
    int      hit, hit_class;       /* proj.c: what 0x46a9b0 ran into (its 4th and 5th arguments) */
    const gdf_def *gd;             /* fx: the gun's definition (its ORDF names for 0x45c950) */
} shot;

struct combat_sys {
    cent        *e;
    int          n;
    int          frame;            /* 0x505518 */
    int          trace;
    shot         s[MAX_SHOTS];
    combat_stats st;
    proj_sys    *proj;             /* proj.c: the other projectile kinds */
};

static void game_logf(game *g, const char *fmt, ...);
static int ftol(double x);

/* ---- set-up ---- */

static int is_structure_class(uint32_t c) { return c == 2 || c == 3 || c == 4 || c == 11 || c == 12; }   /* 0x42e5a0 */
static int is_vehicle_class(uint32_t c) { return c == 1 || c == 8 || c == 9; }                              /* 0x42e570 */

static void structure_setup(game *g, int i, cent *ce)
{
    char file[24];
    size_t len = 0;
    sdf_def sdf;
    snprintf(file, sizeof file, "%s.sdf", g->ent[i].def->name);
    uint8_t *d = i76fs_read(g->fs, file, &len);
    if (!d) return;
    if (!sdf_load(d, len, &sdf)) {
        /* SDFC +0x39: the sound 0x430900 plays when the object goes up */
        bwd2_chunk ch[16];
        int nc = bwd2_chunks(d, len, ch, 16);
        const bwd2_chunk *c = nc > 0 ? bwd2_find(ch, nc > 16 ? 16 : nc, "SDFC", 0) : NULL;
        if (c && c->size >= 0x39 + 13) bwd2_name(ce->sound, c->data + 0x39, 13);
        /* 0x493ed0: one entity per part of group 0 (detail 0, intact), the later groups only add models to them */
        ce->nparts = sdf.geo.nparts;
        ce->part = calloc((size_t)ce->nparts + 1, sizeof *ce->part);
        for (int k = 0; ce->part && k < ce->nparts; k++) {
            const def_part *p = &sdf.geo.part[k];
            cpart *cp = &ce->part[k];
            cp->cls = (int)p->cls;
            cp->flags = p->flags;
            cp->has_record = is_structure_class(p->cls);
            cp->hp = cp->hp_max = cp->has_record ? (int)p->hp : 0;
            cp->parent = -1;
            if (strcmp(p->parent, "world") && strcmp(p->parent, "null"))
                for (int q = 0; q < sdf.geo.nparts; q++)
                    if (!strcmp(sdf.geo.part[q].name, p->parent)) { cp->parent = q; break; }
        }
        sdf_free(&sdf);
    }
    free(d);
}

static void vehicle_setup(game *g, int i, cent *ce)
{
    char file[24];
    size_t len = 0, l2 = 0;
    vcf_def vcf;
    vdf_def vdf;
    snprintf(file, sizeof file, "%s.vcf", g->ent[i].def->name);
    uint8_t *d = i76fs_read(g->fs, file, &len), *d2 = NULL;
    int have_vdf = 0;
    if (!d || vcf_load(d, len, &vcf)) { free(d); return; }
    /* 0x4852a0: armour and chassis, current and starting; the gauges' copies with the top at 100 */
    for (int k = 0; k < 4; k++) {
        ce->armour[k] = ce->armour_max[k] = ce->armour_shown[k] = (int)vcf.armour[k];
        ce->chassis[k] = ce->chassis_max[k] = ce->chassis_shown[k] = (int)vcf.chassis[k];
    }
    ce->armour_shown[4] = ce->chassis_shown[4] = 100;
    if (i == g->player)   /* 0x4294e0: the player's car (single player) has twice the armour and chassis (wreck.h) */
        for (int k = 0; k < 5; k++) {
            if (k < 4) {
                ce->armour[k] = ce->armour_max[k] = ftol((float)ce->armour[k] * 2.0f);
                ce->chassis[k] = ce->chassis_max[k] = ftol((float)ce->chassis[k] * 2.0f);
            }
            ce->armour_shown[k] = ftol((float)ce->armour_shown[k] * 2.0f);
            ce->chassis_shown[k] = ftol((float)ce->chassis_shown[k] * 2.0f);
        }
    if ((d2 = i76fs_read(g->fs, vcf.vdf, &l2)) != NULL && !vdf_load(d2, l2, &vdf)) have_vdf = 1;
    for (int k = 0; k < vcf.nweapon && ce->nweap < MAX_WEAPONS; k++) {
        size_t l3 = 0;
        uint8_t *d3 = i76fs_read(g->fs, vcf.weapon[k].gdf, &l3);
        weapon *w = &ce->w[ce->nweap];
        memset(w, 0, sizeof *w);
        if (!d3 || gdf_load(d3, l3, &w->d)) { free(d3); continue; }
        free(d3);
        /* 0x4863d0 -> 0x487020: the hardpoint the WEPN chunk names; its type picks the GPOF record (1, 2, 3, 5 ->
         * records 0 .. 3, 4 -> none); a turret (index 10 and up) takes type 3 */
        float hm[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 }, gm[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };
        uint32_t type = 0;
        for (int h = 0; have_vdf && h < vdf.nhard; h++)
            if (vdf.hard[h].mount == vcf.weapon[k].mount) {
                memcpy(hm, vdf.hard[h].right, 12); memcpy(hm + 3, vdf.hard[h].up, 12);
                memcpy(hm + 6, vdf.hard[h].fwd, 12); memcpy(hm + 9, vdf.hard[h].pos, 12);
                type = vdf.hard[h].type;
                break;
            }
        if (w->d.index >= 10) type = 3;
        w->hard_type = (int)type;
        w->mount = (int)vcf.weapon[k].mount;
        for (int h = 0; have_vdf && h < vdf.nhard; h++)
            if (vdf.hard[h].mount == vcf.weapon[k].mount) { w->hard_a = (int)vdf.hard[h].w1; break; }
        int rec = type == 1 ? 0 : type == 2 ? 1 : type == 3 ? 2 : type == 5 ? 3 : -1;
        if (rec >= 0 && w->d.ngpof == 4) memcpy(gm, w->d.gpof[rec], sizeof gm);
        /* the gun in the car: the hardpoint's frame, then the GPOF record in it (ASSUMPTIONS.md: the order of
         * 0x4527c0's product and the muzzle point of 0x459e40 are not traced) */
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) w->m[r * 3 + c] = gm[r * 3] * hm[c] + gm[r * 3 + 1] * hm[3 + c] + gm[r * 3 + 2] * hm[6 + c];
        for (int c = 0; c < 3; c++) w->m[9 + c] = hm[9 + c] + gm[9] * hm[c] + gm[10] * hm[3 + c] + gm[11] * hm[6 + c];
        memcpy(w->hm, hm, sizeof hm);
        w->htype = type;
        /* 0x457160: the ammunition is GDFC +0x5e (two copies of it, the lesser kept) */
        w->ammo = (int)w->d.rounds;
        w->hp = w->hp_max = (int)w->d.hp;            /* W+0xc = T+0x5c (0x457160) */
        int gm0 = g->scn && g->ent[i].scene_id >= 0 ? scene_object_models(g->scn, g->ent[i].scene_id) : 0;   /* fidrender */
        if (type == 3) w->tur = turret_new(g, i, vcf.weapon[k].gdf, &w->d, hm);   /* 0x486db0, 0x457160 */
        else gunmodel_add(g, i, vcf.weapon[k].gdf, (int)type, hm);                /* glitch: 0x486db0, types 1, 2, 5 */
        gunmodel_note(g, i, ce->nweap, gm0, hm);   /* fidrender: the weapon's models, for a wreck to throw (debris.c) */
        ce->nweap++;
    }
    /* 0x433810 -> 0x433e40: the driver's hand guns, after the .VCF's weapons (the port: the player's car only -
     * handgun.h, ASSUMPTIONS.md) */
    for (int k = 1; k <= 2 && have_vdf && i == g->player && ce->nweap < MAX_WEAPONS; k++) {
        handgun_def hd;
        if (handgun_make(&vdf, k, &hd)) continue;
        weapon *w = &ce->w[ce->nweap++];
        memset(w, 0, sizeof *w);
        w->d = hd.d;
        memcpy(w->m, hd.m, sizeof w->m);
        memcpy(w->hm, hd.m, sizeof w->hm);
        w->ammo = (int)w->d.rounds;
        w->hp = w->hp_max = (int)w->d.hp;            /* the hand gun's type record +0x5c (0x454e20) */
        w->hard_type = hd.b;
        w->htype = (uint32_t)hd.b;
        w->mount = hd.mount;
        w->hard_a = hd.a;
        w->hand = k;
    }
    if (have_vdf) vdf_free(&vdf);
    free(d);
    free(d2);
}

combat_sys *combat_new(game *g)
{
    combat_sys *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->n = g->nent;
    c->e = calloc((size_t)g->nent + 1, sizeof *c->e);
    if (!c->e) { free(c); return NULL; }
    for (int i = 0; i < g->nent; i++) {
        cent *ce = &c->e[i];
        ce->shot_frame = ce->rammed_frame = ce->attacked_frame = -10;
        ce->shot_by = ce->rammed_by = ce->attacked_by = -1;
        if (g->ent[i].scene_id < 0) continue;
        if (g->ent[i].has_car) vehicle_setup(g, i, ce);
        else if (is_structure_class(g->ent[i].def->cls)) structure_setup(g, i, ce);
    }
    c->proj = proj_new(g);
    return c;
}

/* melee.c: the entity is made anew as a car (0x462b90 makes a new entity - the port reuses the slot) */
void combat_vehicle_reset(game *g, int ent)
{
    combat_sys *c = g->combat;
    if (!c || ent < 0 || ent >= c->n) return;
    cent *ce = &c->e[ent];
    free(ce->part);
    for (int k = 0; k < ce->nweap; k++) turret_free(ce->w[k].tur);
    memset(ce, 0, sizeof *ce);
    ce->shot_frame = ce->rammed_frame = ce->attacked_frame = -10;
    ce->shot_by = ce->rammed_by = ce->attacked_by = -1;
    if (g->ent[ent].scene_id >= 0 && g->ent[ent].has_car) vehicle_setup(g, ent, ce);
}

void combat_free(combat_sys *c)
{
    if (!c) return;
    for (int i = 0; i < c->n; i++) {
        free(c->e[i].part);
        for (int k = 0; k < c->e[i].nweap; k++) turret_free(c->e[i].w[k].tur);
    }
    proj_free(c->proj);
    free(c->e);
    free(c);
}

/* ---- damage ---- */

static int ftol(double x) { return (int)x; }   /* 0x496690: truncation */

/* 0x430e40: a part goes with its parent - and its own children with it */
static void part_destroy_children(game *g, int ent, cent *ce, int k)
{
    for (int q = 0; q < ce->nparts; q++)
        if (ce->part[q].parent == k && !(ce->part[q].eflags & FLAG_DESTROYED)) {
            ce->part[q].eflags |= FLAG_DESTROYED;
            wreck_part_destroyed(g, ent, q);       /* 0x430e40 -> 0x47db20(part, 1) */
            part_destroy_children(g, ent, ce, q);
            fx_structure_part(g, ent, q);          /* fx.c: 0x430e40's explosion for a flagged part */
        }
}

/* 0x430900: a structure part's damage function. Returns 1 when the part is destroyed */
static int structure_damage(game *g, int ent, int k, dmg_info *D)
{
    combat_sys *c = g->combat;
    cent *ce = &c->e[ent];
    cpart *p = &ce->part[k];
    if (p->eflags & FLAG_DESTROYED) return 0;
    if (p->cls == 0xc && (D->types & 4)) { D->amount[2] = 0; D->types &= (uint16_t)~4u; }
    for (int i = 0; i < 4; i++) {
        if (!(D->types & (1u << i))) continue;
        /* a collision's amount is quartered for class 2 - each time a counted type comes round, as the original's
         * loop does it */
        if ((D->types & 8) && p->cls == 2) D->amount[3] = (int32_t)((uint32_t)D->amount[3] >> 2);
        if (D->amount[i] > p->hp) goto destroyed;
        p->hp -= D->amount[i];
        c->st.damage_dealt += D->amount[i];
    }
    return 0;
destroyed:
    c->st.damage_dealt += p->hp;
    p->hp = 0;
    p->eflags |= FLAG_DESTROYED;                   /* 0x42e2d0(ent, 0x200) */
    c->st.parts_destroyed++;
    wreck_part_destroyed(g, ent, k);               /* 0x47db20(part, 1): the destroyed state's model */
    part_destroy_children(g, ent, ce, k);
    wreck_part_rebuild(g, ent, k);                 /* 0x46b280: its collision */
    /* 0x42e920: a part straight under the object takes the object with it */
    if (p->parent < 0 && !g->ent[ent].dead) {
        g->ent[ent].dead = 1;
        c->st.objects_destroyed++;
        /* the explosion (.XDF at the 0x1000000 child, 0x4540d0): fx.c. The sound, at the object: its own, or
         * for "null" the stock explosion (0x430900: 0x468580, else 0x4683c0 kind 7) */
        fx_structure_object(g, ent);
        if (strcmp(ce->sound, "null")) sfx_play(g, ce->sound, ent);
        else sfx_event(g, SFX_EXPLODE, ent);
        game_logf(g, "destroyed: %s (%s)", g->ent[ent].def->name, ce->sound);
    }
    fx_structure_part(g, ent, k);                  /* fx.c: 0x430900's explosion for a flagged part */
    return 1;
}

/* 0x42bac0: the side's armour and chassis take what they can; returns what is left of the counted amounts */
static int vehicle_armour(game *g, int ent, cent *ce, int side, dmg_info *D)
{
    /* multipliers: 2 for the chassis at the front and back with a Structo Bumper (class 5), + 0.1 with Mud Flaps
     * (7), 1.1 for the armour with Curb Feelers (6) - special.c */
    float mc = 1.0f, ma = 1.0f;
    if (side < 0 || side > 4) return 0;
    special_armour(g, ent, side, &mc, &ma);
    if (side == 4) {
        if (D->types & 8) {
            uint32_t have = (uint32_t)ftol((double)ce->chassis_shown[4] * mc), d = (uint32_t)D->amount[3];
            if (have < d) ce->chassis_shown[4] = 0;
            else ce->chassis_shown[4] -= ftol((double)d / mc);
        }
        for (int k = 0; k < 4; k++) {
            if (!(D->types & 3)) continue;
            uint32_t have = (uint32_t)ftol((double)ce->armour_shown[4] * ma), d = (uint32_t)D->amount[k];
            if (have < d) ce->armour_shown[4] = 0;
            else ce->armour_shown[4] -= ftol((double)d / ma);
        }
    } else {
        /* (option bits 0x10 and 8 of 0x5e14e4 make the player's car proof against collisions and shots: off) */
        if (D->types & 8) {
            uint32_t have = (uint32_t)ftol((double)ce->chassis[side] * mc), d = (uint32_t)D->amount[3];
            if (have < d) {
                D->amount[3] = (int32_t)(d - have);
                ce->chassis[side] = ce->chassis_shown[side] = 0;
            } else {
                int t = ftol((double)d / mc);
                ce->chassis[side] -= t;
                ce->chassis_shown[side] -= t;
                D->amount[3] = 0;
            }
        }
        for (int k = 0; k < 4; k++) {
            if (!(D->types & 3)) continue;
            uint32_t have = (uint32_t)ftol((double)ce->armour[side] * ma), d = (uint32_t)D->amount[k];
            if (have < d) {
                D->amount[k] = (int32_t)(d - have);
                ce->armour[side] = ce->armour_shown[side] = 0;
            } else {
                int t = ftol((double)d / ma);
                ce->armour[side] -= t;
                ce->armour_shown[side] -= t;
                D->amount[k] = 0;
            }
        }
    }
    int rest = 0;
    for (int k = 0; k < 4; k++)
        if (D->types & (1u << k)) rest += D->amount[k];
    return rest;
}

static double health(const game *g, int ent);

/* 0x429eb0, as far as rebuilt: which side the point is on, then 0x42bac0 */
static void vehicle_damage(game *g, int ent, dmg_info *D, const float point[3])
{
    cent *ce = &g->combat->e[ent];
    dyn_car *car = &g->ent[ent].car;
    if (g->ent[ent].def->cls == 9) { heli_damage(g, ent, D); return; }   /* class 9's 0x431c60, not 0x429eb0 (heli.c) */
    if (car->flags & 0x20) return;                 /* dead already */
    if (!point) return;
    float l = sqrtf(point[0] * point[0] + point[1] * point[1] + point[2] * point[2]);
    if (!(l > 0)) return;
    debris_hit(g, ent, point);                     /* 0x429eb0 -> 0x45c780: CHUNK4 from the point (debris.c) */
    float x = point[0] / l, y = point[1] / l, z = point[2] / l;
    int side, region;
    if (y > 0.8f) side = 4;
    else {
        float h = 1.0f / sqrtf(z * z + x * x), xh = x * h, zh = z * h;
        side = xh > 0.707f ? 2 : xh < -0.707f ? 1 : zh > 0.707f ? 0 : 3;
    }
    /* the region for the components (wreck.c): 6 top, 0 front, 5 back, 1 / 3 front left / right, 2 / 4 back */
    if (y > 0.8f) region = 6;
    else {
        float h = 1.0f / sqrtf(z * z + x * x), xh = x * h, zh = z * h;
        region = zh > 0.707f ? 0 : zh < -0.707f ? 5 : zh > 0 ? (xh > 0 ? 3 : 1) : (xh > 0 ? 4 : 2);
    }
    /* D+6 bit 0 (the hand gun, kind 18): against a car in good health (0x40aae0 above 33) it is five points of type 0 */
    if ((D->extra & 1) && health(g, ent) > 33.0) { D->types = 1; D->amount[0] = 5; }
    int before_a = side < 4 ? ce->armour[side] : ce->armour_shown[4], before_c = side < 4 ? ce->chassis[side] : ce->chassis_shown[4];
    int rest = vehicle_armour(g, ent, ce, side, D);
    if (g->combat->trace) {
        float mc, ma;
        special_armour(g, ent, side, &mc, &ma);
        printf("  [%6.2f]   %s side %d (multipliers chassis %.2f, armour %.2f): armour %d -> %d, chassis %d -> %d, %d passes on\n", g->time,
               g->ent[ent].def->name, side, (double)mc, (double)ma, before_a, side < 4 ? ce->armour[side] : ce->armour_shown[4], before_c,
               side < 4 ? ce->chassis[side] : ce->chassis_shown[4], rest);
    }
    debris_side(g, ent, side, combat_side_share(g, ent, side));   /* 0x42d010 -> 0x42c4b0: the side's skin (debris.c) */
    ce->penetrated += rest;
    g->combat->st.penetrated += rest;
    wreck_vehicle_damage(g, ent, region, D, rest);   /* 0x42bf90 while anything is left; death */
}

/* 0x40fc80: the target's driver learns who hurt it (kind: 1 rammed by a car, 0x10 / 0x18 shot) */
static void notify(game *g, int attacker, int kind, int target, int damage)
{
    combat_sys *c = g->combat;
    /* 0x40fd8d: a car hurt by the ground, a building (kind & 6) or nobody: its driver's +0x9d00 (ai.c hurt_time) */
    if (target >= 0 && g->ent[target].has_car && g->ent[target].ai && ((kind & 6) || attacker < 0)) g->ent[target].ai->hurt_time = (float)g->time;
    if (attacker < 0 || target < 0 || !g->ent[target].has_car) return;
    if (!is_vehicle_class(g->ent[attacker].def->cls)) return;
    if (kind & 6) return;                          /* (+0x9d00: set above) */
    cent *ce = &c->e[target];
    /* the source's record +0x44 is the projectile's damage: only a projectile doing none would leave the frame
     * numbers alone */
    if (damage) {
        if (kind & 0x18) { ce->shot_frame = c->frame; ce->shot_by = attacker; }
        else { ce->rammed_frame = c->frame; ce->rammed_by = attacker; }
    }
    ce->attacked_frame = c->frame;
    ce->attacked_by = attacker;
    if (g->ent[target].car.flags & 0x20) ce->grooves_fault = attacker == g->player;
}

static float vehicle_mass(const game *g, int ent) { return g->ent[ent].has_car ? g->ent[ent].car.mass : 0.0f; }   /* 0x42a780 / 0x471680 */

/* 0x45d7c0. source: an entity, -1 none; shot: the projectile's record when the source is one */
static void deliver(game *g, int target, int part, int source, const dmg_info *shot_info, int shooter, const float vel[3],
                    const float normal[3], const float point[3])
{
    dmg_info D;
    int kind;
    memset(&D, 0, sizeof D);
    D.attacker = -1;
    if (shot_info) D = *shot_info;
    else D.types = 8;
    if (D.types & 8) {
        /* the collision's amount */
        float dir[3] = { -normal[0], -normal[1], -normal[2] };
        double dot = (double)vel[1] * dir[1] + (double)vel[2] * dir[2] + (double)vel[0] * dir[0];
        if (source >= 0 && !shot_info && g->ent[source].has_car)       /* 0x42e640: classes 1, 7, 9 */
            D.amount[3] = ftol(dot * dot * vehicle_mass(g, source) * (double)6.67304e-05f);
        else
            D.amount[3] = ftol(dot * dot * vehicle_mass(g, target) * (double)1.00096e-04f);
    }
    D.attacker = -1;
    if (source < 0 && !shot_info) kind = 4;
    else if (shot_info) { kind = (D.types & 8) ? 0x18 : 0x10; D.attacker = shooter; }
    else if (is_vehicle_class(g->ent[source].def->cls)) { kind = 1; D.attacker = source; }
    else kind = 2;
    int damage = 0;
    for (int k = 0; k < 4; k++)
        if (D.types & (1u << k)) damage += D.amount[k];
    if (g->combat->trace) {
        printf("  [%6.2f] damage %s%s types %x amounts %d %d %d %d to %s", g->time, shot_info ? "shot by " : source >= 0 ? "collision with " : "ground hit",
               shot_info ? (shooter >= 0 ? g->ent[shooter].def->name : "(none)") : source >= 0 ? g->ent[source].def->name : "", D.types, D.amount[0], D.amount[1], D.amount[2],
               D.amount[3], g->ent[target].def->name);
        if (part >= 0 && part < g->combat->e[target].nparts) printf(" part %d (class %d, %d hp)", part, g->combat->e[target].part[part].cls, g->combat->e[target].part[part].hp);
        printf("\n");
    }
    if (shot_info && shooter >= 0) g->combat->e[shooter].dealt += damage;
    if (g->ent[target].has_car) { g->combat->st.damage_dealt += damage; vehicle_damage(g, target, &D, point); }
    else if (part >= 0 && part < g->combat->e[target].nparts && g->combat->e[target].part[part].has_record) {
        if (g->combat->e[target].part[part].cls == 4) wreck_sign_hit(g, target, &D);   /* 0x425df0: class 4 -> 0x434950 */
        else structure_damage(g, target, part, &D);
    }
    notify(g, D.attacker, kind, target, shot_info ? damage : 1);
}

void combat_ground_hit(game *g, int ent)
{
    /* 0x472890 -> 0x45d7c0(car, 0, contact velocity, normal, point) */
    if (!g->combat || ent < 0 || !g->ent[ent].has_car) return;
    const dyn_car *c = &g->ent[ent].car;
    float vel[3], n[3], r[3];
    memcpy(vel, c->contact.vel, sizeof vel);
    memcpy(n, c->contact.n, sizeof n);
    memcpy(r, c->contact.r, sizeof r);
    g->combat->st.ground_hits++;
    deliver(g, ent, -1, -1, NULL, -1, vel, n, r);
}

void combat_contact(game *g, int target, int part, int source, const float vel[3], const float normal[3], const float point[3])
{
    if (!g->combat) return;
    /* 0x42a7a0: a dead car, or a sign or a tree, does nothing (class 3 hurts no car) */
    if (g->ent[target].has_car) {
        if (g->ent[target].car.flags & 0x20) return;
        uint32_t sc = g->ent[source].def->cls;
        if (sc == 4 || sc == 3) return;
    }
    int k = -1;
    if (part >= 0 && g->ent[target].scene_id >= 0) k = scene_object_part_index(g->scn, g->ent[target].scene_id, part);
    deliver(g, target, k, source, NULL, -1, vel, normal, point);
}

/* ---- weapons ---- */

static void gun_world(const game_entity *e, const weapon *w, float pos[3], float fwd[3])
{
    const float *m = w->m;
    for (int i = 0; i < 3; i++) {
        pos[i] = e->pos[i] + e->right[i] * m[9] + e->up[i] * m[10] + e->fwd[i] * m[11];
        fwd[i] = e->right[i] * m[6] + e->up[i] * m[7] + e->fwd[i] * m[8];
    }
}

static void projectile_update(game *g, shot *s, float dt);

/* 0x458710 then 0x458f40: n shots leave the gun; t is the time left in the frame after they went */
static void fire(game *g, int ent, weapon *w, int n, float t)
{
    combat_sys *c = g->combat;
    game_entity *e = &g->ent[ent];
    debris_muzzle_flash(g, ent, (int)(w - c->e[ent].w), w->d.muzzle, w->m);   /* 0x458710 -> 0x454940 (debris.c) */
    if (w->d.family == 1) handgun_shot(g, (int)w->d.index);   /* 0x458710 -> 0x433b70: the arm's shot (handgun.c) */
    /* the sound (0x458710): a shared loop (0x4685d0) for flame (family 5) and for guns (family 2) of index other than
     * 3 - 6, else once (0x468580); at the gun - the port uses its car */
    if (w->d.family == 5 || (w->d.family == 2 && (w->d.index < 3 || w->d.index > 6))) sfx_play_shared(g, w->d.sound, ent);
    else sfx_play(g, w->d.sound, ent);
    w->ammo -= n;
    if (w->ammo < 0) w->ammo = 0;
    c->st.shots += n;
    c->e[ent].fired += n;
    /* kinds 1, 6, 18 have their update here (0x4609d0); proj.c takes the others */
    if (w->d.kind != 1 && w->d.kind != 6 && w->d.kind != 18) { proj_fire(g, ent, w->m, &w->d, n, t); return; }
    shot *s = NULL;
    for (int i = 0; i < MAX_SHOTS && !s; i++)
        if (!c->s[i].used) s = &c->s[i];
    if (!s) return;
    float pos[3], fwd[3], pm[9];
    gun_world(e, w, pos, fwd);
    /* 0x459e40 and 0x458f40: the spread, the muzzle and the car's motion over the rest of the frame (proj.c) */
    proj_muzzle(g, ent, w->m, &w->d, t, pm, pos);
    memcpy(fwd, pm + 6, sizeof fwd);
    memset(s, 0, sizeof *s);
    s->used = 1;
    s->kind = (int)w->d.kind;
    s->gd = &w->d;
    s->shooter = ent;
    s->n = n;                                       /* +0x3c: the shots this record stands for */
    s->damage = (int)w->d.damage;                   /* +0x44 */
    s->types = (uint16_t)w->d.ord_damage_types;     /* the type's +0x60 */
    s->life = w->d.life > 0 || w->d.life < 0 ? w->d.life : 5.0f;   /* +4: 0 -> 5 */
    for (int i = 0; i < 3; i++) {
        s->pos[i] = pos[i];
        s->vel[i] = fwd[i] * w->d.speed;            /* +0x14: (0, 0, speed) in the gun's frame */
    }
    c->st.projectiles++;
    /* the rest of the frame at once (0x458f40: life less t, then the update if anything is left) */
    if (t > 0) {
        s->life -= t;
        if (!(s->life < 0)) projectile_update(g, s, t);
        else s->used = 0;
    }
}

/* 0x458340, one weapon: the trigger, bursts, the gap between shots and the reload, within the frame's time */
static void weapon_frame(game *g, int ent, weapon *w, float dt)
{
    float t = dt, latest = 0;
    int n = 0;
    const float gap = 1.0f / w->d.rate;
    if (t > w->reload && w->interval < t) {
        while (t > 0) {
            if (!(w->reload < t) || !(w->interval < t)) break;
            if (w->reload > 0) {
                t -= w->reload;
                if (t < 0) { w->reload = -t; t = 0; } else w->reload = 0;
                if (!(t >= 0.01f)) t = 0;
                continue;
            }
            if (w->interval > 0) {
                t -= w->interval;
                if (t < 0) { w->interval = -t; t = 0; } else w->interval = 0;
                if (!(t >= 0.01f)) t = 0;
                continue;
            }
            if (w->left > 0) {
                n++;
                w->left--;
                w->interval = gap;
                if (w->left == 0 && w->interval < w->d.reload) { w->reload = w->d.reload; w->interval = 0; }
                if (w->d.kind != 1 && w->d.kind != 18) { fire(g, ent, w, n, t); n = 0; }
                if (latest < t) latest = t;
                continue;
            }
            if (w->trigger == 1) {
                if (w->ammo == 0) { w->trigger = 0; t = 0; break; }
                w->left = (int)w->d.burst;
                n++;
                w->firing = 1;
                w->left--;
                if (w->ammo < w->left) w->left = w->ammo;
                w->interval = gap;
                /* kinds 12 and 17 (droppers) space their drops by the car's speed (proj.c) */
                if (w->d.kind == 12 || w->d.kind == 17) w->interval = proj_drop_gap(g, ent, gap);
                if (w->left == 0) {
                    if (!(w->d.reload < w->interval)) { w->reload = w->d.reload; w->interval = 0; }
                    else if (w->d.reload == 0) { w->reload = w->interval; w->interval = 0; }
                }
                if (w->d.kind != 1 && w->d.kind != 18) { fire(g, ent, w, n, t); n = 0; }
                if (latest < t) latest = t;
                continue;
            }
            t = 0;
        }
        w->trigger = 0;
        if (w->reload > t) {
            if (t > 0) w->reload -= t;
            w->interval = 0;
            w->left = 0;
        }
        if (w->interval > t) {
            if (t > 0) w->interval -= t;
            w->reload = 0;
        }
        if (n > 0) {
            /* kinds 1 and 18: the frame's shots go as one record (0x458710 with n) */
            fire(g, ent, w, n, latest * (1.0f / 3.0f));
            if (w->left == 0 && w->interval < w->d.reload) { w->reload = w->d.reload; w->interval = 0; }
        }
    } else {
        if (w->trigger == 0 && w->firing == 1) w->firing = 0;
        if (w->trigger == 1 && w->firing == 0) w->firing = 1;   /* (0x4765d0 plays a click: not rebuilt) */
        w->trigger = 0;
        if (w->reload > 0) w->reload -= t;
        if (w->interval > 0) w->interval -= t;
    }
}

/* 0x476df0 / 0x4770f0 (the same as col.c's): when a moving point enters a box, and through which face */
static int slab(float p, float v, float lo, float hi, float *in, float *out)
{
    float t0, t1;
    if (v > -0.0001f && v < 0.0001f) {
        if (lo > p || hi < p) return 0;
        t0 = -1e30f;
        t1 = 1e30f;
    } else {
        t0 = (lo - p) / v;
        t1 = (hi - p) / v;
    }
    *in = t1 < t0 ? t1 : t0;
    *out = t1 < t0 ? t0 : t1;
    return !(*out < 0);
}

static int enters(const float p[3], const float v[3], const float lo[3], const float hi[3], float dt, float *when, float n[3])
{
    static const int order[3] = { 0, 2, 1 };
    float in = 0, out = 0, i1, o1;
    int axis = 0;
    for (int k = 0; k < 3; k++) {
        int a = order[k];
        if (!slab(p[a], v[a], lo[a], hi[a], &i1, &o1)) return 0;
        if (k == 0) { in = i1; out = o1; continue; }
        if (i1 > in) { in = i1; axis = a; }
        if (o1 < out) out = o1;
    }
    if (out < in || out < 0 || dt < in || in < 0) return 0;
    *when = in;
    n[0] = n[1] = n[2] = 0;
    n[axis] = v[axis] > 0 ? -1.0f : 1.0f;
    return 1;
}

/* 0x4766b0: a moving point against a box in a frame (pos, r, u, f); the hit's time, normal (world) and point
 * (in the box's frame) */
static int segment_box(const float p0[3], const float v[3], float dt, const float pos[3], const float r[3], const float u[3],
                       const float f[3], const float lo[3], const float hi[3], float *when, float n[3], float lp_hit[3])
{
    float d[3] = { p0[0] - pos[0], p0[1] - pos[1], p0[2] - pos[2] }, lp[3], lv[3], ln[3];
    lp[0] = d[0] * r[0] + d[1] * r[1] + d[2] * r[2];
    lp[1] = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
    lp[2] = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
    lv[0] = v[0] * r[0] + v[1] * r[1] + v[2] * r[2];
    lv[1] = v[0] * u[0] + v[1] * u[1] + v[2] * u[2];
    lv[2] = v[0] * f[0] + v[1] * f[1] + v[2] * f[2];
    if (!enters(lp, lv, lo, hi, dt, when, ln)) return 0;
    for (int i = 0; i < 3; i++) {
        n[i] = r[i] * ln[0] + u[i] * ln[1] + f[i] * ln[2];
        lp_hit[i] = lp[i] + lv[i] * *when;
    }
    return 1;
}

/* the fixed objects that are in the collision lists as kind 3 (0x46b480; col.c's set): classes 2, 7, 10 (boxes),
 * 3, 11, 12 (faces) and 4 (poles) - so the shots' paths (0x46a9b0) and the flame's meet ramps, bridges, trees and
 * signs too */
static int fixed_class(uint32_t cls) { return cls == 2 || cls == 3 || cls == 4 || cls == 7 || cls == 10 || cls == 11 || cls == 12; }

/* the point p + v t in a part's frame (0x452910 / 0x452740) */
static void part_point(const float p[3], const float v[3], float t, const float pos[3], const float r[3], const float u[3],
                       const float f[3], float out[3])
{
    float d[3];
    for (int k = 0; k < 3; k++) d[k] = p[k] + v[k] * t - pos[k];
    out[0] = d[0] * r[0] + d[1] * r[1] + d[2] * r[2];
    out[1] = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
    out[2] = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
}

/* 0x46a9b0: the first object (in list order) the shot's path this frame runs into; the damage goes to it */
static int projectile_hits(game *g, shot *s, const float end[3], float dt, int ignore)
{
    float v[3], lo[3], hi[3];
    for (int i = 0; i < 3; i++) {
        v[i] = (end[i] - s->pos[i]) / dt;
        lo[i] = s->pos[i] < end[i] ? s->pos[i] : end[i];
        hi[i] = s->pos[i] < end[i] ? end[i] : s->pos[i];
    }
    for (int i = 0; i < g->nent; i++) {
        game_entity *e = &g->ent[i];
        if (i == ignore || !e->solid || e->scene_id < 0) continue;
        /* 0x469f30: the path's box against the object's reach (here its bounding sphere) in x and z */
        float c[3];
        for (int k = 0; k < 3; k++) c[k] = e->pos[k] + e->right[k] * e->bound_centre[0] + e->up[k] * e->bound_centre[1] + e->fwd[k] * e->bound_centre[2];
        if (c[0] + e->bound_radius < lo[0] || c[0] - e->bound_radius > hi[0] || c[2] + e->bound_radius < lo[2] || c[2] - e->bound_radius > hi[2]) continue;
        float when, n[3], lp[3], tv[3] = { 0, 0, 0 };
        int part = -1, hit = 0;
        if (e->has_car) {
            /* kind 1: the car's box (0x4766b0) */
            if (e->car.flags & 0x20) continue;
            hit = segment_box(s->pos, v, dt, e->pos, e->right, e->up, e->fwd, e->car.box_lo, e->car.box_hi, &when, n, lp);
            memcpy(tv, e->car.vel, sizeof tv);
        } else {
            /* kind 3 (0x4768c0): the parts, all but those of collision kind 0x1000, each by its kind (col.c:
             * col_shot_part - faces, poles, else the box); the earliest wins */
            uint32_t cls = e->def->cls;
            if (!fixed_class(cls)) continue;
            const cent *ce = &g->combat->e[i];
            float best = 1e30f;
            int models = scene_object_models(g->scn, e->scene_id);
            for (int k = 0; k < models; k++) {
                float plo[3], phi[3], rad, pp[3], pr[3], pu[3], pf[3], w2, n2[3], l2[3];
                int pi = scene_object_part_index(g->scn, e->scene_id, k);
                if (pi >= 0 && pi < ce->nparts && (ce->part[pi].flags & 0xf000) == 0x1000) continue;
                if (pi >= 0 && pi < ce->nparts && ce->part[pi].cls == 81) continue;   /* a ground pad (wreck.h) */
                if (scene_object_part(g->scn, e->scene_id, k, plo, phi, &rad, pp, pr, pu, pf)) continue;
                int how = col_shot_part(g, i, k, s->pos, v, dt, &w2, n2);
                if (how <= 0) continue;
                if (how == 1) part_point(s->pos, v, w2, pp, pr, pu, pf, l2);
                else if (!segment_box(s->pos, v, dt, pp, pr, pu, pf, plo, phi, &w2, n2, l2)) continue;
                if (!(w2 < best)) continue;
                best = w2;
                when = w2;
                memcpy(n, n2, sizeof n);
                memcpy(lp, l2, sizeof lp);
                part = k;
                hit = 1;
            }
        }
        if (!hit) continue;
        /* the shot stops where it hit; the target gets 0x45ced0's record */
        for (int k = 0; k < 3; k++) s->pos[k] += v[k] * when;
        dmg_info D;
        memset(&D, 0, sizeof D);
        D.attacker = -1;
        D.types = s->types;
        int bits = 0;
        for (int k = 0; k < 4; k++) bits += (s->types >> k) & 1;
        uint32_t each = (uint32_t)s->damage;
        if (bits > 1) each /= (uint32_t)bits;
        for (int k = 0; k < 4; k++)
            if (s->types & (1u << k)) D.amount[k] = (int32_t)each;
        float rv[3];
        for (int k = 0; k < 3; k++) rv[k] = v[k] - tv[k];
        if (s->kind == 18) D.extra |= 1;
        int k2 = part >= 0 ? scene_object_part_index(g->scn, e->scene_id, part) : -1;
        s->hit = i;
        s->hit_class = k2 >= 0 && k2 < g->combat->e[i].nparts ? g->combat->e[i].part[k2].cls : (int)e->def->cls;
        deliver(g, i, k2, -1, &D, s->shooter, rv, n, lp);
        g->combat->st.hits++;
        g->combat->e[s->shooter].hits++;
        return 1;
    }
    return 0;
}

/* 0x4609d0 (kinds 1, 6, 18): straight on at the shot's velocity; each of the record's shots against the objects
 * on the way (the shooter is passed over until the shot has gone 70), then the ground. Returns with s->used
 * cleared when it hit something */
static void projectile_update(game *g, shot *s, float dt)
{
    float end[3];
    for (int i = 0; i < 3; i++) end[i] = s->pos[i] + s->vel[i] * dt;   /* 0x471730 with no pull (ORDF +8 is 0 for these) */
    int ignore = s->travelled > 70.0f ? -1 : s->shooter, hit = 0;
    float start[3];
    memcpy(start, s->pos, sizeof start);
    float at[3] = { end[0], end[1], end[2] };      /* fx: where it hit (0x46a9b0's / 0x45cfd0's point) */
    for (int k = 0; k < s->n; k++) {
        memcpy(s->pos, start, sizeof start);
        if (projectile_hits(g, s, end, dt, ignore)) { hit = 1; memcpy(at, s->pos, sizeof at); }
    }
    int cls = s->hit_class;
    if (!hit) {
        memcpy(s->pos, start, sizeof start);
        /* 0x45cfd0: the ground (the port: the end point under the terrain) */
        if (end[1] < msn_height(g->msn, end[0], end[2])) { hit = 1; cls = -1; at[1] = msn_height(g->msn, end[0], end[2]); }
    }
    if (hit && s->gd) proj_bullet_hit(g, s->gd, s->shooter, start, at, cls);   /* 0x45c950: the hit's effect */
    float d2 = 0;
    for (int i = 0; i < 3; i++) d2 += (end[i] - start[i]) * (end[i] - start[i]);
    s->travelled += sqrtf(d2);
    if (hit) { s->used = 0; return; }
    memcpy(s->pos, end, sizeof end);
}

/* 0x456830 / 0x455560: the weapon's hit points over its type's, as unsigned 64-bit integers divided on the x87
 * (stored as a float by 0x455560); a type with none gives 0 / 0 or x / 0 */
static float weapon_share(const weapon *w)
{
    if (!w->hp_max) return w->hp ? 3.4028235e38f : 0.0f;
    return (float)((double)(uint32_t)w->hp / (double)(uint32_t)w->hp_max);
}

void combat_tick(game *g, unsigned fire_mask, float dt)
{
    combat_sys *c = g->combat;
    if (!c || dt <= 0) return;
    c->frame++;
    proj_begin(g, dt);
    /* 0x455350 from the player's keys (the port's control: one bit per weapon) */
    if (g->player >= 0 && !g->cine && !(g->ent[g->player].car.flags & 0x20)) {
        cent *ce = &c->e[g->player];
        for (int k = 0; k < ce->nweap; k++)   /* (as 0x4577c0: not a weapon without hit points - wgroup.c clicks for it) */
            if ((fire_mask & (1u << k)) && ce->w[k].hp > 0) ce->w[k].trigger = 1;
    }
    /* 0x455d90 -> 0x455560: the turrets turn (turret.c), then 0x458340: every weapon */
    for (int i = 0; i < g->nent; i++)
        for (int k = 0; k < c->e[i].nweap; k++)
            if (c->e[i].w[k].tur) {
                turret_wear(c->e[i].w[k].tur, weapon_share(&c->e[i].w[k]));   /* 0x455560: W+0xc / T+0x5c */
                turret_frame(g, c->e[i].w[k].tur, dt, c->e[i].w[k].m);
            }
            else if (c->e[i].w[k].hand)   /* fixes: 0x455560's family-1 row: 0x4333f0 with 0x421d30(car, 8 / 0x10) */
                handgun_aim(g, i, c->e[i].w[k].hand, c->e[i].w[k].hm, c->e[i].w[k].m, c->e[i].w[k].aim, dt);
    for (int i = 0; i < g->nent; i++) {
        cent *ce = &c->e[i];
        for (int k = 0; k < ce->nweap; k++) weapon_frame(g, i, &ce->w[k], dt);
    }
    /* 0x4597a0 -> 0x459d40: every projectile lives dt less, then moves */
    for (int k = 0; k < MAX_SHOTS; k++) {
        shot *s = &c->s[k];
        if (!s->used) continue;
        s->life -= dt;
        if (s->life < 0) { s->used = 0; continue; }
        projectile_update(g, s, dt);
    }
    proj_tick(g, dt);
}

/* ---- proj.c's ways in ---- */

proj_sys *combat_proj(game *g) { return g->combat ? g->combat->proj : NULL; }

/* 0x46a9b0 for proj.c: the path from pos to end this frame against the objects; on a hit end becomes the point hit,
 * *hit the entity and *hit_class its class (a structure part's own), and the damage has been delivered */
int combat_probe(game *g, int kind, int shooter, int damage, unsigned types, const float pos[3], float end[3], float dt,
                 int ignore, int *hit, int *hit_class)
{
    shot s;
    memset(&s, 0, sizeof s);
    s.kind = kind;
    s.shooter = shooter;
    s.damage = damage;
    s.types = (uint16_t)types;
    s.hit = s.hit_class = -1;
    memcpy(s.pos, pos, sizeof s.pos);
    int r = g->combat && dt > 0 ? projectile_hits(g, &s, end, dt, ignore) : 0;
    if (r) memcpy(end, s.pos, sizeof s.pos);
    if (hit) *hit = r ? s.hit : -1;
    if (hit_class) *hit_class = r ? s.hit_class : -1;
    return r;
}

/* 0x45d7c0 with a damage record of proj.c's (an explosion's, 0x4543a0) */
void combat_damage(game *g, int target, const dmg_info *D, int attacker, const float vel[3], const float normal[3],
                   const float point[3])
{
    if (g->combat) deliver(g, target, -1, -1, D, attacker, vel, normal, point);
}

/* 0x476610 for proj.c's flame stream (0x46a6d0): the path p0 + v t, 0 <= t <= dt, against object i's shape as
 * projectile_hits tests it (a car's box; a structure's part boxes, the earliest). 1 with the time, the point in
 * the hit frame and the part's index (-1 for a car) */
int combat_sweep(game *g, int i, const float p0[3], const float v[3], float dt, float *when, float lp[3], int *part)
{
    game_entity *e = &g->ent[i];
    float n[3];
    *part = -1;
    if (!g->combat || !e->solid || e->scene_id < 0) return 0;
    if (e->has_car) {
        if (e->car.flags & 0x20) return 0;
        return segment_box(p0, v, dt, e->pos, e->right, e->up, e->fwd, e->car.box_lo, e->car.box_hi, when, n, lp);
    }
    uint32_t cls = e->def->cls;
    if (!fixed_class(cls)) return 0;
    const cent *ce = &g->combat->e[i];
    float best = 1e30f;
    int hit = 0, models = scene_object_models(g->scn, e->scene_id);
    for (int k = 0; k < models; k++) {
        float plo[3], phi[3], rad, pp[3], pr[3], pu[3], pf[3], w2, n2[3], l2[3];
        int pi = scene_object_part_index(g->scn, e->scene_id, k);
        if (pi >= 0 && pi < ce->nparts && (ce->part[pi].flags & 0xf000) == 0x1000) continue;
        if (scene_object_part(g->scn, e->scene_id, k, plo, phi, &rad, pp, pr, pu, pf)) continue;
        int how = col_shot_part(g, i, k, p0, v, dt, &w2, n2);   /* as projectile_hits */
        if (how <= 0) continue;
        if (how == 1) part_point(p0, v, w2, pp, pr, pu, pf, l2);
        else if (!segment_box(p0, v, dt, pp, pr, pu, pf, plo, phi, &w2, n2, l2)) continue;
        if (!(w2 < best)) continue;
        best = w2;
        *when = w2;
        memcpy(lp, l2, 3 * sizeof *lp);
        *part = pi;
        hit = 1;
    }
    return hit;
}

/* 0x45db40 for proj.c: the damage straight to the target's class handler (0x425df0) - no one is told (its notice,
 * 0x40fc80, needs the record's +0xc, which a flame's type-4 record leaves 0) */
void combat_hurt(game *g, int target, int part, const dmg_info *D, const float point[3])
{
    if (!g->combat) return;
    dmg_info d = *D;
    int damage = 0;
    for (int k = 0; k < 4; k++)
        if (d.types & (1u << k)) damage += d.amount[k];
    if (g->combat->trace)
        printf("  [%6.2f] damage (flame) by %s types %x amounts %d %d %d %d to %s part %d\n", g->time,
               d.attacker >= 0 ? g->ent[d.attacker].def->name : "-", d.types, d.amount[0], d.amount[1], d.amount[2], d.amount[3],
               g->ent[target].def->name, part);
    if (g->ent[target].has_car) { g->combat->st.damage_dealt += damage; vehicle_damage(g, target, &d, point); }
    else if (part >= 0 && part < g->combat->e[target].nparts && g->combat->e[target].part[part].has_record) structure_damage(g, target, part, &d);
}

/* ---- the script ---- */

/* 0x40aae0: health in percent */
static double health(const game *g, int ent)
{
    const game_entity *e = &g->ent[ent];
    const cent *ce = &g->combat->e[ent];
    uint32_t cls = e->def->cls;
    if (cls == 1 && e->has_car) {
        /* a damaged component decides (wreck.c); with every one whole, armour and chassis: 72 x the least share of
         * any side, + 28 */
        double hc;
        if (wreck_vehicle_health(g, ent, &hc)) return hc;
        float a = 3.4028235e38f, ch = 3.4028235e38f;
        for (int k = 0; k < 4; k++) {
            if (ce->armour_max[k] > 0) {
                float r = (float)ce->armour[k] / (float)ce->armour_max[k];
                if (r < 0) r = 0;
                if (r > 1) r = 1;
                if (a > r) a = r;
            }
            if (ce->chassis_max[k] > 0) {
                float r = (float)ce->chassis[k] / (float)ce->chassis_max[k];
                if (r < 0) r = 0;
                if (r > 1) r = 1;
                if (ch > r) ch = r;
            }
        }
        return (ch <= a ? ch : a) * 72.0 + 28.0;
    }
    if (cls == 2 || cls == 3 || cls == 11 || cls == 12) {
        /* the parts straight under the object, of a collision kind above 0x1000 and with hit points */
        double least = 3.4028234663852886e38;
        for (int k = 0; k < ce->nparts; k++) {
            const cpart *p = &ce->part[k];
            if (p->parent >= 0 || !p->has_record || (p->flags & 0xf000) <= 0x1000 || p->hp_max <= 0) continue;
            double r = (double)((float)p->hp / (float)p->hp_max);
            if (r < least) least = r;
        }
        return least * 100.0;
    }
    if (cls == 9) return heli_health(g, ent);      /* 0x40aea1 (heli.c) */
    return 100.0;   /* class 8 (+0x508's record) is not rebuilt */
}

int combat_action(game *g, int m, int id, int argc)
{
    combat_sys *c = g->combat;
    fsm_vm *vm = fsm_vm_of(g->script, m);
    if (!c) return -2;
    int32_t *a[4] = { 0 };
    int ent[4] = { -1, -1, -1, -1 };
    for (int i = 0; i < 4 && i < argc; i++) {
        a[i] = fsm_ref(g->script, m, vm->arg[i]);
        if (a[i] && *a[i] >= 0 && *a[i] < g->nscript) ent[i] = g->script_ent[*a[i]];
    }
    switch (id) {
    case FSM_HPLESSER:
        /* 0x40af00 (entity, -, value): health below the value. The dispatcher (0x40d840 .. 0x40d851) pushes the
         * call's three argument slots (+0x1000 as the entity, +0x1004, +0x1008) and 0x40af00 compares with the
         * third ([esp + 0xc] on entry); the scripts' second argument (0 or 1) is not read (t0913: was a[1]) */
        if (ent[0] < 0 || !a[2]) return 0;
        return (double)*a[2] > health(g, ent[0]);
    case FSM_ISSHOT: case FSM_ISATTACKED: case FSM_ISRAMMED: {
        /* 0x40aaa0, 0x40b0c0 (and 0x40d8b6): this frame or the last; asking clears it (isAttacked clears all three) */
        if (ent[0] < 0 || !g->ent[ent[0]].has_car) return 0;
        cent *ce = &c->e[ent[0]];
        int *f = id == FSM_ISSHOT ? &ce->shot_frame : id == FSM_ISATTACKED ? &ce->attacked_frame : &ce->rammed_frame;
        if (c->frame - *f != 1 && c->frame != *f) return 0;
        if (id == FSM_ISATTACKED) ce->shot_frame = ce->rammed_frame = ce->attacked_frame = -10;
        else *f = -10;
        return 1;
    }
    case FSM_WHOSHOT: case FSM_WHOATTACKED: case FSM_WHORAMMED: {
        /* 0x40a770, 0x40a870, 0x40a670 (entity, variable): the variable gets the script's number for whoever shot,
         * attacked or rammed it last (the driver record's +0xa6e8, +0xa6ec, +0xa6e4). Someone the script has no
         * number for is added to its entity table (0x40a7d1 .. 0x40a857: stab.h) - nobody too, after the error
         * print 0x4a8a64: a row for no entity */
        if (ent[0] < 0 || !g->ent[ent[0]].has_car || !a[1]) return -2;
        const cent *ce = &c->e[ent[0]];
        int who = id == FSM_WHOSHOT ? ce->shot_by : id == FSM_WHOATTACKED ? ce->attacked_by : ce->rammed_by;
        int k = stab_number(g, who < 0 ? -1 : who);
        if (k >= 0) *a[1] = k;
        return -1;
    }
    case FSM_ISGROOVESFAULT:
        /* 0x40af90: the driver record's +0xa6e0 */
        return ent[0] >= 0 && g->ent[ent[0]].has_car ? c->e[ent[0]].grooves_fault : 0;
    case FSM_ALLBLGDEAD:
        /* 0x40b2d0: every structure among the objects that collide is destroyed */
        for (int i = 0; i < g->nent; i++)
            if (g->ent[i].solid && !g->ent[i].has_car && is_structure_class(g->ent[i].def->cls) && !g->ent[i].dead) return 0;
        return 1;
    case FSM_ALLENEMYDEAD: {
        /* 0x409770: every car of every other team (1 .. 7, the object's +0x10 bits 16 - 18) is dead (vehicle flag
         * 0x20) */
        if (ent[0] < 0) return 1;
        int team = g->ent[ent[0]].def->team & 7;
        for (int i = 0; i < g->nent; i++) {
            int t = g->ent[i].def->team & 7;
            if (!g->ent[i].has_car || t == 0 || t == team) continue;
            if (!(g->ent[i].car.flags & 0x20)) return 0;
        }
        return 1;
    }
    case FSM_DESTROY:
        /* 0x40b110: a car: 0x42b790 sets 0x20 and runs 0x429eb0 without damage, which ends in 0x42c580 (0x80008000,
         * and the entity's 0x200); the driver's throttle to -1. Structures (0x430750) are not rebuilt */
        if (ent[0] < 0) return -1;
        if (g->ent[ent[0]].has_car) {
            wreck_destroy_vehicle(g, ent[0]);
            return -1;
        }
        return -2;
    default:
        return -2;
    }
}

/* sact.c (0x430750 -> 0x430900 on the object itself): the object goes - entity flag 0x200 (0x42e2d0) and 0x430e40 on
 * every part straight under it, their children with them. Its sound: the SDFC's (+0x39) */
void combat_object_destroyed(game *g, int ent)
{
    if (!g->combat || ent < 0 || ent >= g->combat->n) return;
    if (!g->ent[ent].dead) { g->ent[ent].dead = 1; g->combat->st.objects_destroyed++; }
    part_destroy_children(g, ent, &g->combat->e[ent], -1);
}

const char *combat_structure_sound(const game *g, int ent)
{
    return g->combat && ent >= 0 && ent < g->combat->n ? g->combat->e[ent].sound : "";
}

/* ---- for the harness ---- */

void combat_trace(game *g, int on) { if (g->combat) g->combat->trace = on; }

void combat_get_stats(const game *g, combat_stats *out)
{
    if (g->combat) *out = g->combat->st;
    else memset(out, 0, sizeof *out);
}

int combat_vehicle(const game *g, int ent, int armour[4], int chassis[4])
{
    if (!g->combat || ent < 0 || ent >= g->nent || !g->ent[ent].has_car) return -1;
    memcpy(armour, g->combat->e[ent].armour, sizeof g->combat->e[ent].armour);
    memcpy(chassis, g->combat->e[ent].chassis, sizeof g->combat->e[ent].chassis);
    return 0;
}

/* 0x456640 (heated seats, from 0x471df0): each weapon of the car's groups - the .VCF's weapons - gets 1.1 x its
 * ammunition (0x4551d0's +0x44 = W+0x18, x 1.1 on the x87, ftol; written back as 0x4552a0 does) */
void combat_more_ammo(game *g, int ent)
{
    if (!g->combat || ent < 0 || ent >= g->nent) return;
    cent *ce = &g->combat->e[ent];
    for (int k = 0; k < ce->nweap; k++)
        if (!ce->w[k].hand) ce->w[k].ammo = ftol((double)ce->w[k].ammo * (double)1.1f);
}

/* the .VCF's weapon j as component 10 + j (0x4863d0: the first free of slots 10 - 16, in WEPN order) */
static weapon *comp_weapon(const game *g, int ent, int j)
{
    if (!g->combat || ent < 0 || ent >= g->nent || j < 0 || j > 6) return NULL;
    cent *ce = &g->combat->e[ent];
    if (j >= ce->nweap || ce->w[j].hand) return NULL;
    return &ce->w[j];
}

int combat_weapon_comp(const game *g, int ent, int j, int *hp, int *hp_max, int *a, int *b, float *x)
{
    const weapon *w = comp_weapon(g, ent, j);
    if (!w) return 0;
    *hp = w->hp;                    /* 0x456890: W+0xc */
    *hp_max = w->hp_max;            /* 0x4568d0: T+0x5c */
    /* 0x455140: the group's +8 (HLOC +0x14), +0xc (its type, 3 for a turret gun) and the hardpoint's position x */
    *a = w->hard_a;
    *b = w->hard_type;
    *x = w->hm[9];
    return 1;
}

int combat_weapon_damage(game *g, int ent, int j, dmg_info *D)
{
    weapon *w = comp_weapon(g, ent, j);
    if (!w) return 0;
    /* 0x456110: each counted amount in turn (unsigned compares): above the hit points it keeps the excess, the hit
     * points go to 0 and the answer becomes 1 (the loop goes on); otherwise it comes off them and is used up */
    int gone = 0;
    for (int k = 0; k < 4; k++) {
        if (!(D->types & (1u << k))) continue;
        uint32_t a = (uint32_t)D->amount[k], hp = (uint32_t)w->hp;
        if (a > hp) {
            D->amount[k] = (int32_t)(a - hp);
            gone = 1;
            w->hp = 0;
        } else {
            w->hp = (int)(hp - a);
            D->amount[k] = 0;
        }
    }
    return gone;
}

int combat_weapon_hp(const game *g, int ent, int k, int *hp, int *hp_max)
{
    if (!g->combat || ent < 0 || ent >= g->nent || k < 0 || k >= g->combat->e[ent].nweap) return 0;
    *hp = g->combat->e[ent].w[k].hp;
    *hp_max = g->combat->e[ent].w[k].hp_max;
    return 1;
}

/* carry: 0x4552a0(car, mount, ammunition, hit points) from vehscn.vsf's WPST: the weapon on that mount gets the hit
 * points (W+0xc) and, unless -1, the ammunition (W+0x18); no weapon there: 0x4dc348's message */
int combat_weapon_set(game *g, int ent, int mount, int hp, int ammo)
{
    if (!g->combat || ent < 0 || ent >= g->nent) return 0;
    cent *ce = &g->combat->e[ent];
    for (int k = 0; k < ce->nweap; k++)
        if (!ce->w[k].hand && ce->w[k].mount == mount) {
            ce->w[k].hp = hp;
            if (ammo != -1) ce->w[k].ammo = ammo;
            return 1;
        }
    return 0;
}

int combat_weapons(const game *g, int ent, char names[][17], int ammo[], int max)
{
    if (!g->combat || ent < 0 || ent >= g->nent) return 0;
    const cent *ce = &g->combat->e[ent];
    int n = 0;
    for (; n < ce->nweap && n < max; n++) {
        memcpy(names[n], ce->w[n].d.name, 17);
        ammo[n] = ce->w[n].ammo;
    }
    return n;
}

/* the harness (tools/projtest.c): the car's weapon k becomes the .GDF named, on the same hardpoint, full of ammunition */
int combat_load_weapon(game *g, int ent, int k, const char *gdf)
{
    if (!g->combat || ent < 0 || ent >= g->nent || k < 0 || k >= g->combat->e[ent].nweap) return -1;
    weapon *w = &g->combat->e[ent].w[k];
    size_t len = 0;
    uint8_t *d = i76fs_read(g->fs, gdf, &len);
    gdf_def def;
    if (!d || gdf_load(d, len, &def)) { free(d); return -1; }
    free(d);
    w->d = def;
    w->ammo = (int)def.rounds;
    w->hp = w->hp_max = (int)def.hp;
    /* the gun on the hardpoint, as vehicle_setup puts it there */
    float gm[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 }, *hm = w->hm;
    uint32_t type = def.index >= 10 ? 3 : w->htype;
    int rec = type == 1 ? 0 : type == 2 ? 1 : type == 3 ? 2 : type == 5 ? 3 : -1;
    if (rec >= 0 && def.ngpof == 4) memcpy(gm, def.gpof[rec], sizeof gm);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) w->m[r * 3 + c] = gm[r * 3] * hm[c] + gm[r * 3 + 1] * hm[3 + c] + gm[r * 3 + 2] * hm[6 + c];
    for (int c = 0; c < 3; c++) w->m[9 + c] = hm[9 + c] + gm[9] * hm[c] + gm[10] * hm[3 + c] + gm[11] * hm[6 + c];
    w->hard_type = (int)type;
    turret_free(w->tur);
    w->tur = type == 3 ? turret_new(g, ent, gdf, &w->d, hm) : NULL;   /* (its models stay in the scene: harness only) */
    w->reload = w->interval = 0;
    w->left = w->trigger = w->firing = 0;
    return 0;
}

int combat_part_destroyed(const game *g, int ent, int k)
{
    if (!g->combat || ent < 0 || ent >= g->nent || k < 0 || k >= g->combat->e[ent].nparts) return 0;
    return (g->combat->e[ent].part[k].eflags & FLAG_DESTROYED) != 0;
}

int combat_part(const game *g, int ent, int k, int *hp, int *hp_max, int *cls)
{
    if (!g->combat || ent < 0 || ent >= g->nent) return -1;
    const cent *ce = &g->combat->e[ent];
    if (k < 0 || k >= ce->nparts) return -1;
    *hp = ce->part[k].hp;
    *hp_max = ce->part[k].hp_max;
    *cls = ce->part[k].cls;
    return 0;
}

/* ---- for the computer's drivers ---- */

int combat_guns(const game *g, int ent, combat_gun *out, int max)
{
    if (!g->combat || ent < 0 || ent >= g->nent) return 0;
    const cent *ce = &g->combat->e[ent];
    int n = 0;
    for (; n < ce->nweap && n < max; n++) {
        const weapon *w = &ce->w[n];
        if (w->hand) break;                        /* the hand guns (handgun.c) come last and are not the drivers' */
        out[n].family = (int)w->d.family;
        out[n].index = (int)w->d.index;
        out[n].kind = (int)w->d.kind;
        out[n].turret = w->hard_type == 3;
        out[n].ord_speed = w->d.ord_4;
        out[n].speed = w->d.speed;
        out[n].life = w->d.life > 0 || w->d.life < 0 ? w->d.life : 5.0f;
        gun_world(&g->ent[ent], w, out[n].pos, out[n].fwd);
    }
    return n;
}

int combat_weapon_place(const game *g, int ent, int k, int *mount, int *a, int *b, int *family, float *dot)
{
    if (!g->combat || ent < 0 || ent >= g->nent || k < 0 || k >= g->combat->e[ent].nweap) return -1;
    const weapon *w = &g->combat->e[ent].w[k];
    *mount = w->mount;
    *a = w->hard_a;
    *b = w->hard_type;
    *family = (int)w->d.family;
    *dot = w->m[8];   /* the gun's forward axis in the car's frame, against the car's (0, 0, 1) */
    return 0;
}

void combat_pull(game *g, int ent, int k)
{
    if (!g->combat || ent < 0 || ent >= g->nent || k < 0 || k >= g->combat->e[ent].nweap) return;
    g->combat->e[ent].w[k].trigger = 1;
}

static int line_blocked(const game *g, const float p0[3], const float p1[3], int ignore, int all)
{
    /* the parts of the solid structures as projectile_hits sees them (kind 0x1000 left out), the segment as one
     * step of time 1. (The drivers' clear line, 0x413570, is ai_combat.c's own since aiclear2: every object of the
     * collision lists with its sphere + 3 and 0x476610 grown by 3, faces off; combat_blocked is the harness's) */
    float v[3], lo[3], hi[3];
    if (!g->combat) return 0;
    for (int i = 0; i < 3; i++) {
        v[i] = p1[i] - p0[i];
        lo[i] = p0[i] < p1[i] ? p0[i] : p1[i];
        hi[i] = p0[i] < p1[i] ? p1[i] : p0[i];
    }
    for (int i = 0; i < g->nent; i++) {
        const game_entity *e = &g->ent[i];
        if (i == ignore || !e->solid || e->scene_id < 0 || e->has_car) continue;
        uint32_t cls = e->def->cls;
        if (all ? !fixed_class(cls) : !(cls == 2 || cls == 7 || cls == 10)) continue;
        float c[3], br = e->bound_radius;
        for (int k = 0; k < 3; k++) c[k] = e->pos[k] + e->right[k] * e->bound_centre[0] + e->up[k] * e->bound_centre[1] + e->fwd[k] * e->bound_centre[2];
        if (c[0] + br < lo[0] || c[0] - br > hi[0] || c[2] + br < lo[2] || c[2] - br > hi[2]) continue;
        const cent *ce = &g->combat->e[i];
        int models = scene_object_models(g->scn, e->scene_id);
        for (int k = 0; k < models; k++) {
            float plo[3], phi[3], rad, pp[3], pr[3], pu[3], pf[3], w2, n2[3], l2[3];
            int pi = scene_object_part_index(g->scn, e->scene_id, k);
            if (pi >= 0 && pi < ce->nparts && ((ce->part[pi].flags & 0xf000) == 0x1000 || (ce->part[pi].eflags & FLAG_DESTROYED))) continue;
            if (all) {
                /* t0913: as a shot meets the part (0x4768c0 without the faces): its sphere, then its box */
                int how = col_line_part(g, i, k, p0, v, 1.0f, 0.0f);
                if (how == 1) return 1;
                if (how != 2) continue;
            }
            if (scene_object_part(g->scn, e->scene_id, k, plo, phi, &rad, pp, pr, pu, pf)) continue;
            if (segment_box(p0, v, 1.0f, pp, pr, pu, pf, plo, phi, &w2, n2, l2)) return 1;
        }
    }
    return 0;
}

int combat_blocked(const game *g, const float p0[3], const float p1[3], int ignore)
{
    return line_blocked(g, p0, p1, ignore, 0);
}

int combat_shot_blocked(const game *g, const float p0[3], const float p1[3], int ignore)
{
    return line_blocked(g, p0, p1, ignore, 1);
}

int combat_rammed(const game *g, int ent)
{
    if (!g->combat || ent < 0 || ent >= g->nent) return 0;
    int f = g->combat->e[ent].rammed_frame;
    return g->combat->frame == f || g->combat->frame - f == 1;
}

void combat_shooter(const game *g, int ent, long *fired, long *hits, long *dealt)
{
    *fired = *hits = *dealt = 0;
    if (!g->combat || ent < 0 || ent >= g->nent) return;
    *fired = g->combat->e[ent].fired;
    *hits = g->combat->e[ent].hits;
    *dealt = g->combat->e[ent].dealt;
}

double combat_health(const game *g, int ent) { return g->combat ? health(g, ent) : 100.0; }

double combat_side_share(const game *g, int ent, int side)
{
    if (!g->combat || ent < 0 || ent >= g->nent || side < 0 || side > 4) return 1.0;
    const cent *ce = &g->combat->e[ent];
    /* 0x42d010: the gauges' copies (+0x178, +0x18c) over the starting values (+0x158, +0x168); the top, or a start of
     * 0, x 0.01; the lesser of the two */
    float a = side != 4 && ce->armour_max[side] ? (float)ce->armour_shown[side] / (float)ce->armour_max[side] : (float)ce->armour_shown[side] * 0.01f;
    float c = side != 4 && ce->chassis_max[side] ? (float)ce->chassis_shown[side] / (float)ce->chassis_max[side] : (float)ce->chassis_shown[side] * 0.01f;
    return c > a ? a : c;
}

int combat_vehicle_armour(game *g, int ent, int side, dmg_info *D)
{
    if (!g->combat || ent < 0 || ent >= g->nent || !g->ent[ent].has_car) return 0;
    return vehicle_armour(g, ent, &g->combat->e[ent], side, D);
}

static void game_logf(game *g, const char *fmt, ...)
{
    char line[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    game_log(g, line);
}

int combat_hand_gun(const game *g, int ent, int k)
{
    if (!g->combat || ent < 0 || ent >= g->nent) return 0;
    const cent *ce = &g->combat->e[ent];
    for (int j = 0; j < ce->nweap; j++)
        if (ce->w[j].hand == k) return 1;
    return 0;
}
