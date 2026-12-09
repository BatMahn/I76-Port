/* special.c - the specials and the special1 - 3 keys (special.h; I76.EXE 0x4821e0, 0x421f30, 0x475d50, 0x421e30,
 * 0x42d410, 0x42d850, 0x42d8f0, 0x42d460, 0x42d940, 0x42d970, 0x42d980; the passive ones 0x471df0, 0x456640,
 * 0x42bac0, 0x42bf90; their damage 0x42d8a0) */
#include "special.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "game.h"
#include "input.h"
#include "proj.h"
#include "sfx.h"

#define VEH_JAMMER 0x40000u   /* vehicle +0x454 */

struct special_store {
    int          n;            /* entities */
    special_set *set;          /* one per entity */
};

/* 0x485670 / 0x485620: each SPEC chunk of the car's .VCF takes the next of three slots; 0x42d410 makes the add-on
 * (0x42d850's record: hit points 10 and 10) and 0x42d8f0 sets its class and uses */
static void read_addons(game *g, special_set *s, int ent)
{
    memset(s, 0, sizeof *s);
    s->built = 1;
    s->car = ent;
    char file[32];
    size_t len = 0;
    snprintf(file, sizeof file, "%s.vcf", g->ent[ent].def->name);
    uint8_t *d = i76fs_read(g->fs, file, &len);
    if (!d) return;
    bwd2_chunk ch[64];
    int nch = bwd2_chunks(d, len, ch, 64);
    for (int i = 0; i < nch && i < 64 && s->n < SPECIAL_SLOTS; i++) {
        if (strcmp(ch[i].tag, "SPEC") || ch[i].size < 4) continue;
        int k = s->n++, c = (int)bwd2_u32(ch[i].data);
        s->cls[k] = c;
        s->uses[k] = c == 2 ? 3 : c == 1 ? 5 : 1;
        s->hp[k] = s->hp_max[k] = 10;
    }
    free(d);
}

/* the entity's set, read the first time; NULL for anything that is not a car */
static special_set *set_for(game *g, int ent)
{
    if (ent < 0 || ent >= g->nent || !g->ent[ent].has_car || g->ent[ent].scene_id < 0) return NULL;
    if (!g->special) {
        struct special_store *st = calloc(1, sizeof *st);
        if (!st) return NULL;
        st->set = calloc((size_t)g->nent + 1, sizeof *st->set);
        if (!st->set) { free(st); return NULL; }
        st->n = g->nent;
        g->special = st;
    }
    if (ent >= g->special->n) return NULL;
    special_set *s = &g->special->set[ent];
    if (!s->built || s->car != ent) read_addons(g, s, ent);
    return s;
}

static special_set *set_of(game *g) { return g->player < 0 ? NULL : set_for(g, g->player); }

const special_set *special_get(game *g) { return set_of(g); }

const special_set *special_of(game *g, int ent) { return set_for(g, ent); }

const special_set *special_peek(const game *g, int ent)
{
    if (!g->special || ent < 0 || ent >= g->special->n || !g->special->set[ent].built || g->special->set[ent].car != ent) return NULL;
    return &g->special->set[ent];
}

void special_free(struct special_store *s)
{
    if (!s) return;
    free(s->set);
    free(s);
}

unsigned special_input(const input *in)
{
    if (!in) return 0;
    unsigned k = 0;
    for (int i = 0; i < SPECIAL_SLOTS; i++)
        if (input_on(in, IN_SPECIAL1 + i)) k |= 1u << i;   /* 0x4defe3 .. 0x4defe5 */
    return k;
}

/* 0x42d940: uses left, or running */
static int usable(const special_set *s, int k) { return s->uses[k] > 0 || s->running[k]; }

/* 0x42d460(vehicle, class): the first add-on of the class that 0x42d940 allows, -1 none */
static int find(const special_set *s, int cls)
{
    for (int k = 0; k < s->n; k++)
        if (s->cls[k] == cls && usable(s, k)) return k;
    return -1;
}

/* 0x42d980: running flips while there are uses (on: the game time kept), off without */
static void toggle(game *g, special_set *s, int k)
{
    if (s->uses[k] > 0) {
        if (s->running[k]) s->running[k] = 0;
        else {
            s->running[k] = 1;
            s->start[k] = (float)g->time;   /* 0x450e70 */
        }
    } else s->running[k] = 0;
}

void special_keys(game *g, unsigned keys)
{
    special_set *s = keys ? set_of(g) : NULL;
    if (!s) return;
    dyn_car *car = &g->ent[g->player].car;
    for (int k = 0; k < SPECIAL_SLOTS; k++) {
        if (!(keys & (1u << k)) || k >= s->n) continue;
        switch (s->cls[k]) {
        case 1:
            /* 0x421f30 */
            if (s->uses[k] < 1 || s->hp[k] < 1) break;
            sfx_stop(g, "clockon.wav", g->player);   /* 0x467770("clockon.wav", 0) -> 0x467480 */
            sfx_play(g, "cjamm.wav", g->player);     /* 0x4765d0 (the dashboard's entity: the port plays it at the car) */
            if (!s->running[k]) toggle(g, s, k);
            s->uses[k]--;                            /* 0x42d970 */
            car->flags |= VEH_JAMMER;
            s->pressed[k]++;
            break;
        case 2: {
            /* 0x475d50: the first usable nitro, whichever key */
            int n = find(s, 2);
            if (n < 0) break;
            proj_car_timer(g, g->player, 0x800u, 15.0f);   /* 0x42d3b0(vehicle, 0x800, 15.0) */
            sfx_play(g, "bnitro.wav", g->player);           /* 0x468580 at the car */
            s->uses[n]--;
            s->pressed[k]++;
            break;
        }
        case 4:
            car->brake_boost = 1;                    /* +0xf4 = 1 */
            s->pressed[k]++;
            break;
        default:
            break;
        }
    }
}

int special_jammed(game *g, int ent)
{
    if (ent < 0 || ent >= g->nent || !g->ent[ent].has_car) return 0;   /* 0x42e570 */
    dyn_car *car = &g->ent[ent].car;
    if (!(car->flags & VEH_JAMMER)) return 0;
    special_set *s = set_for(g, ent);
    int k = s ? find(s, 1) : -1;
    if (k < 0) return 0;                     /* (0x461900: 1 in multiplayer) */
    if (!s->running[k]) { car->flags &= ~VEH_JAMMER; return 0; }
    /* entity flag 0x200 (destroyed): the port's car flag 0x20; until the start + 8 (fcompp: off once it is below now) */
    if (!(car->flags & 0x20) && s->hp[k] >= 1 && !(s->start[k] + 8.0f < (float)g->time))
        return 1;
    car->flags &= ~VEH_JAMMER;
    toggle(g, s, k);
    return 0;
}

void special_car_made(game *g, int ent)
{
    if (g->special && ent >= 0 && ent < g->special->n) g->special->set[ent].built = 0;   /* 0x42d410: new add-ons */
    special_set *s = set_for(g, ent);
    if (!s) return;
    /* 0x4294e0, the player's car in single player: every component of classes 20 - 30 gets four times its hit points
     * and maximum (ftol(x x 4.0)) - an add-on (class 24, the jump table 0x429c64) its +8 and +0xc */
    if (ent == g->player)
        for (int k = 0; k < s->n; k++) { s->hp[k] *= 4; s->hp_max[k] *= 4; }
    /* 0x471df0: each add-on slot in turn (0x42d920; an empty slot is class 0) */
    for (int k = 0; k < s->n; k++) {
        if (s->cls[k] == 3) g->ent[ent].car.power_scale = 1.25f;   /* +0x128 = 1.25 */
        else if (s->cls[k] == 8) combat_more_ammo(g, ent);         /* 0x456640 */
    }
}

void special_armour(game *g, int ent, int side, float *chassis, float *armour)
{
    *chassis = *armour = 1.0f;
    special_set *s = set_for(g, ent);
    if (!s) return;
    /* 0x42bac0: the first add-on of the class in +0x3ec, +0x3f0, +0x3f4 that 0x42d940 allows */
    if (side == 0 || side == 3) *chassis = find(s, 5) >= 0 ? 2.0f : 1.0f;   /* 0x4a59ac / 0x4a59a4 */
    if (find(s, 7) >= 0) *chassis = *chassis + 0.1f;                      /* fadd 0x4a59cc */
    if (find(s, 6) >= 0) *armour = 1.1f;                                  /* 0x3f8ccccd */
}

int special_cup_holders(game *g, int ent)
{
    special_set *s = set_for(g, ent);
    return s && find(s, 9) >= 0;
}

void special_turned(game *g, int ent)
{
    special_set *s = set_for(g, ent);
    if (s) s->turned++;
}

int special_slot(game *g, int ent, int k, int *hp, int *hp_max)
{
    special_set *s = set_for(g, ent);
    if (!s || k < 0 || k >= s->n) return 0;
    *hp = s->hp[k];
    *hp_max = s->hp_max[k];
    return 1;
}

int special_damage(game *g, int ent, int k, const dmg_info *D)
{
    special_set *s = set_for(g, ent);
    if (!s || k < 0 || k >= s->n) return 0;
    /* 0x42d8a0: signed compare (jg); the blow's amounts are left as they are */
    for (int i = 0; i < 4; i++) {
        if (!(D->types & (1u << i))) continue;
        if (D->amount[i] > s->hp[k]) {
            s->hp[k] = s->uses[k] = s->running[k] = 0;
            return 1;
        }
        s->hp[k] -= D->amount[i];
    }
    return 0;
}
