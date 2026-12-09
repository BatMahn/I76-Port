/*
 * melee.c - single-player melee (melee.h has the original's shape; docs/DECOMP.md "Single-player melee" the
 * addresses).
 */
#include "melee.h"

#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ai.h"
#include "combat.h"
#include "debris.h"
#include "fx.h"
#include "game.h"
#include "vsnd.h"
#include "wreck.h"

typedef struct { float right[3], up[3], fwd[3], pos[3]; } spawn_pt;   /* 0x4626f0's 64-byte record */

#define MELEE_CARS (MELEE_OPPONENTS + 1)

struct melee {
    spawn_pt spawn[MELEE_SPAWNS], regen[MELEE_SPAWNS];
    int      nspawn, nregen;                 /* 0x4dc52c, 0x4dc530 */
    msn_object def[MELEE_CARS];              /* the cars' definitions: [0] the player's */
    int      ent[MELEE_CARS];                /* their entities */
    int      ncar;
    int      nopp;                           /* 0x4ed934: opponents in multicar.def */
    int      left;                           /* 0x4ed930: opponents of this wave not yet taken away */
    int      skill;                          /* 0x4ed9c8: 3 to begin with */
    int      attackers;                      /* 0x4ed9cc: 8 to begin with */
    int      started;
    int      end_set;                        /* 0x50548c: -1 until the player's car is dead, then 1 */
    double   end_at;                         /* 0x4ef438: FLT_MAX until then */
    double   dead_at[MELEE_CARS];            /* when the car died (its wreck goes 10 s later) */
    int      removed[MELEE_CARS];
    int      waves, regens;
    float    regen_time;                     /* 0x574984 */
    int      regen_away;                     /* 0x575994 */
    long     score;                          /* 0x4ed93c */
    int      kills;                          /* 0x4ed940 (a word) - shell3 */
};

/* ---- the shell's hand-over ---- */

static struct {
    int  set;
    char player[16];
    char opp[MELEE_OPPONENTS][16];
    int  nopp;
    unsigned seed;
} choice = { 0, "", { "" }, 0, 1 };

void melee_choose(const char *player_car, const char *const *opponents, int n, unsigned seed)
{
    choice.set = 1;
    snprintf(choice.player, sizeof choice.player, "%s", player_car ? player_car : "");
    char *dot = strchr(choice.player, '.');
    if (dot) *dot = 0;
    choice.nopp = 0;
    for (int i = 0; i < n && opponents && i < MELEE_OPPONENTS; i++) {
        snprintf(choice.opp[choice.nopp], sizeof choice.opp[0], "%s", opponents[i]);
        dot = strchr(choice.opp[choice.nopp], '.');
        if (dot) *dot = 0;
        choice.nopp++;
    }
    choice.seed = seed;
}

/* shell3: the local driver's name the shell hands over (block +0xe -> 0x4ed870, 0x403130) */
static char driver_name[32] = "";
void melee_driver(const char *name) { snprintf(driver_name, sizeof driver_name, "%s", name ? name : ""); }

/* the shell's rand() (0x10041500: Microsoft's, its own state, seeded by ShellMain with time() - 0x1002657d) */
static int shell_rand(unsigned *s)
{
    *s = *s * 214013u + 2531011u;
    return (int)((*s >> 16) & 0x7fff);
}

/* I76.EXE's rand() (0x496200): the port's drivers keep the one stream (ai.h) */
static int exe_rand(game *g)
{
    g->ai.rand_state = g->ai.rand_state * 214013u + 2531011u;
    return (int)((g->ai.rand_state >> 16) & 0x7fff);
}

/* 0x100160f0: the set-up's first opponent - a driver's name drawn (rand() % (names - 1)) and then a car,
 * rand() % the cars I76CAR.DEF lists (0x100256b0: u32 count, 28-byte records, the name at +0xc), variant 1
 * (0x10015520 / 0x10012d90: "%s1.vcf") */
static int default_opponent(game *g, unsigned *seed, char *out, size_t outn)
{
    size_t len = 0;
    uint8_t *d = i76fs_read(g->fs, "i76car.def", &len);
    if (!d || len < 4) { free(d); return -1; }
    uint32_t n = (uint32_t)d[0] | (uint32_t)d[1] << 8 | (uint32_t)d[2] << 16 | (uint32_t)d[3] << 24;
    if (!n || 4 + (size_t)n * 28 > len) { free(d); return -1; }
    (void)shell_rand(seed);                  /* the driver's name, from the 53 at 0x10060510 */
    int k = shell_rand(seed) % (int)n;
    char name[17];
    memcpy(name, d + 4 + (size_t)k * 28 + 12, 16);
    name[16] = 0;
    snprintf(out, outn, "%.14s1", name);
    free(d);
    return 0;
}

/* ---- spawn points ---- */

/* 0x462820: a spawn point from rand() % count on, the first that no car is within its own radius (rec +0x10, the
 * entity's bounding sphere - 0x423d30 -> 0x42e9f0) plus 20 of (3D); when every one is taken, the one it began
 * with */
static int pick_spawn(game *g, struct melee *m)
{
    if (!m->nspawn) { game_log(g, "SpawnLoc_GetLocation - no spawn points"); return -1; }   /* 0x402c80: fatal there */
    int k = exe_rand(g) % m->nspawn;
    for (int tries = 0; tries < m->nspawn; tries++) {
        const float *s = m->spawn[k].pos;
        int taken = 0;
        for (int i = 0; i < g->nent && !taken; i++) {
            const game_entity *e = &g->ent[i];
            if (!e->vehicle || e->scene_id < 0 || !e->def || e->def->cls != 1) continue;   /* 0x4631f0's list: class 1 */
            int mi = -1;
            for (int c = 0; c < m->ncar; c++) if (m->ent[c] == i) mi = c;
            if (mi >= 0 && m->removed[mi]) continue;
            double dx = (double)s[0] - e->pos[0], dy = (double)s[1] - e->pos[1], dz = (double)s[2] - e->pos[2];
            double r = (double)e->bound_radius + 20.0;
            if (dx * dx + dy * dy + dz * dz - r * r < 0) taken = 1;
        }
        if (!taken) return k;
        k = k + 1 == m->nspawn ? 0 : k + 1;
    }
    return k;
}

/* 0x462b90's placing: the spawn record's matrix and position onto the entity (+0x18 .. +0x58); flags 0x10 and team
 * 1 for the player's car, team 2 for the others */
static void place_def(msn_object *d, const spawn_pt *s, const char *name, int player)
{
    char car[sizeof d->name];
    snprintf(car, sizeof car, "%s", name);   /* (name may be d's own) */
    memset(d, 0, sizeof *d);
    snprintf(d->name, sizeof d->name, "%s", car);
    for (int i = 0; i < 8 && car[i]; i++) d->raw[i] = (uint8_t)car[i];
    memcpy(d->right, s->right, sizeof d->right);
    memcpy(d->up, s->up, sizeof d->up);
    memcpy(d->fwd, s->fwd, sizeof d->fwd);
    memcpy(d->pos, s->pos, sizeof d->pos);
    d->cls = 1;
    d->flags = player ? 0x10 : 0;
    d->team = player ? 1 : 2;
}

static int add_car(game *g, struct melee *m, const char *car, int player)
{
    int k = pick_spawn(g, m);
    if (k < 0 || m->ncar >= MELEE_CARS) return -1;
    msn_object *d = &m->def[m->ncar];
    place_def(d, &m->spawn[k], car, player);
    game_entity *e = &g->ent[g->nent];
    memset(e, 0, sizeof *e);
    e->def = d;
    e->vehicle = 1;
    memcpy(e->pos, d->pos, sizeof e->pos);
    memcpy(e->right, d->right, sizeof e->right);
    memcpy(e->up, d->up, sizeof e->up);
    memcpy(e->fwd, d->fwd, sizeof e->fwd);
    e->yaw = atan2f(d->fwd[0], d->fwd[2]);
    e->scene_id = scene_add(g->scn, d->name, 1, d->right, d->up, d->fwd, d->pos);
    if (e->scene_id < 0) {
        /* 0x462b90: "Interstate '76 cannot load vehicle %s" through 0x402c80 - a bare ret in the retail build, so the
         * original says nothing and goes on without the car (sweep: game.c refuses a melee whose player car fails) */
        char line[80];
        snprintf(line, sizeof line, "Interstate '76 cannot load vehicle %s", d->name);
        game_log(g, line);
        return -1;
    }
    scene_object_bounds(g->scn, e->scene_id, e->bound_centre, &e->bound_radius);
    m->ent[m->ncar] = g->nent;
    m->dead_at[m->ncar] = -1;
    m->ncar++;
    if (player) g->player = g->nent;
    g->nent++;
    return k;
}

/* 0x462b90 for a car made again (a new wave's, or the player's at a regen point): the original makes a new entity
 * (the player's old one goes first, 0x42b7d0); the port makes the car anew in the same slot - same definition, new
 * place, new scene object, and every system's record of it as made */
static void remake(game *g, struct melee *m, int c, const char *car, int player)
{
    int k = pick_spawn(g, m), i = m->ent[c];
    if (k < 0) return;
    game_entity *e = &g->ent[i];
    if (!m->removed[c]) scene_remove(g->scn, e->scene_id);
    ai_car *old_ai = e->ai;
    msn_object *d = &m->def[c];
    place_def(d, &m->spawn[k], car, player);
    memset(e, 0, sizeof *e);
    e->def = d;
    e->vehicle = 1;
    memcpy(e->pos, d->pos, sizeof e->pos);
    memcpy(e->right, d->right, sizeof e->right);
    memcpy(e->up, d->up, sizeof e->up);
    memcpy(e->fwd, d->fwd, sizeof e->fwd);
    e->yaw = atan2f(d->fwd[0], d->fwd[2]);
    e->scene_id = scene_add(g->scn, d->name, 1, d->right, d->up, d->fwd, d->pos);
    if (e->scene_id >= 0) e->solid = !scene_object_bounds(g->scn, e->scene_id, e->bound_centre, &e->bound_radius);
    if (e->scene_id >= 0) {
        game_car_setup(g, i);                 /* the dynamics (game.c's car_setup) */
        free(old_ai);
        e->ai = ai_car_new();                 /* 0x423d30 -> 0x408510: a new driver record */
        ai_car_ready(g, i);
    } else {
        e->ai = old_ai;
    }
    combat_vehicle_reset(g, i);
    wreck_vehicle_reset(g, i);
    debris_vehicle_reset(g, i);
    fx_car_reset(g, i);
    vsnd_car_reset(g, i);
    m->removed[c] = e->scene_id < 0;
    m->dead_at[c] = -1;
    char line[120];
    snprintf(line, sizeof line, "melee: %s made at spawn point %d (%.0f, %.0f)", d->name, k, d->pos[0], d->pos[2]);
    game_log(g, line);
    if (player) {
        /* 0x462b90's player tail: the regen timer from now (0x574984), 0x575994 = 0 */
        m->regen_time = (float)g->time;
        m->regen_away = 0;
    }
}

int melee_new(game *g)
{
    if (!g->msn || tolower((unsigned char)g->msn->name[0]) != 'm') return 0;   /* 0x484410: 'm' = mode 1 */
    struct melee *m = calloc(1, sizeof *m);
    if (!m) return 0;
    /* 0x494170 -> 0x4626f0: the "spawn" and "regen" objects, in the file's order, 64 of each at most */
    for (int i = 0; i < g->msn->nobject; i++) {
        const msn_object *o = &g->msn->object[i];
        int sp = !strcmp(o->name, "spawn"), rg = !strcmp(o->name, "regen");
        if (!sp && !rg) continue;
        spawn_pt *t = sp ? (m->nspawn < MELEE_SPAWNS ? &m->spawn[m->nspawn++] : NULL)
                         : (m->nregen < MELEE_SPAWNS ? &m->regen[m->nregen++] : NULL);
        if (!t) continue;
        memcpy(t->right, o->right, sizeof t->right);
        memcpy(t->up, o->up, sizeof t->up);
        memcpy(t->fwd, o->fwd, sizeof t->fwd);
        memcpy(t->pos, o->pos, sizeof t->pos);
    }
    /* the cars the shell chose (vehscn.vcf, multicar.def), or its set-up's defaults */
    unsigned seed = choice.set ? choice.seed : 1;
    char player[16], opp[MELEE_OPPONENTS][16];
    int nopp = 0;
    snprintf(player, sizeof player, "%s", choice.set && choice.player[0] ? choice.player : "valepre1");
    if (choice.set && choice.nopp > 0) {
        for (int i = 0; i < choice.nopp; i++) snprintf(opp[nopp++], sizeof opp[0], "%s", choice.opp[i]);
    } else if (!default_opponent(g, &seed, opp[0], sizeof opp[0])) {
        nopp = 1;
    }
    game_entity *grown = realloc(g->ent, ((size_t)g->nent + MELEE_CARS + 1) * sizeof *g->ent);
    if (!grown) { free(m); return 0; }
    g->ent = grown;
    g->melee = m;
    m->end_set = -1;
    m->end_at = 3.4028234663852886e38;   /* 0x4088a0: 0x7f7fffff */
    m->skill = 3;                         /* 0x407070: 0x4ed9c8 = 3, 0x4ed9cc = 8 */
    m->attackers = 8;
    /* 0x401290 (0x401bec ..): the player's car first, then 0x407070's opponents */
    if (add_car(g, m, player, 1) < 0) return 1;
    for (int i = 0; i < nopp; i++)
        if (add_car(g, m, opp[i], 0) >= 0) m->nopp++;
    if (!m->nopp) game_log(g, "Opponent vehicle file not found. This is going to be a boring game!");
    m->left = m->nopp;
    m->waves = 1;
    char line[200];
    int n = snprintf(line, sizeof line, "melee: %s", player);
    for (int c = 1; c < m->ncar && n < 180; c++) n += snprintf(line + n, sizeof line - (size_t)n, "%s%s", c == 1 ? " against " : ", ", m->def[c].name);
    game_log(g, line);
    return 1;
}

void melee_free(struct melee *m) { free(m); }

/* 0x408f70(level): every computer driver setSkill(level, level) (0x40b480) and aggression level - 1 (+0xa818) */
static void set_skill(game *g, int level)
{
    for (int i = 0; i < g->nent; i++)
        if (i != g->player && g->ent[i].ai && g->ent[i].has_car) {
            ai_set_skill(g->ent[i].ai, level, level);
            g->ent[i].ai->aggression = level - 1;
        }
}

/* 0x40b780: the player's car's room for attackers (+0xa948) */
static void set_attackers(game *g, int n)
{
    if (g->player >= 0 && g->ent[g->player].ai) g->ent[g->player].ai->max_attackers = n;
}

/* 0x423eb0 for a wreck whose tail is spent: the entity goes */
static void take_away(game *g, struct melee *m, int c)
{
    game_entity *e = &g->ent[m->ent[c]];
    m->removed[c] = 1;
    scene_remove(g->scn, e->scene_id);
    e->solid = 0;
    if (e->ai) e->ai->depth = -1;            /* no longer stepped (game_tick) */
    char line[80];
    snprintf(line, sizeof line, "melee: the wreck of %s is taken away", e->def->name);
    game_log(g, line);
    /* 0x4073a0: an opponent (not flag 0x10) counts down; none left: the next wave */
    if (c == 0 || !m->left) return;
    if (--m->left) return;
    /* none left: the same cars again, each at a spawn point (0x462820, 0x462b90); then 0x4ed930 = their count, one
     * skill level better (0x4ed9c8 - 1, at least 1; 0x408f70) and the player's car one attacker more (0x4ed9cc + 1;
     * 0x40b780) */
    for (int k = 1; k < m->ncar; k++) remake(g, m, k, m->def[k].name, 0);
    m->left = m->nopp;
    m->skill = m->skill - 1 < 1 ? 1 : m->skill - 1;
    set_skill(g, m->skill);
    m->attackers++;
    set_attackers(g, m->attackers);
    m->waves++;
    snprintf(line, sizeof line, "melee: wave %d, skill %d", m->waves, m->skill);
    game_log(g, line);
}

/* 0x462dd0: the regen points. On none (within 10, 3D): 0x575994 = 1. On one: while less than 30 s have gone since
 * 0x574984, that time is set to now unless 0x575994 is set; past 30 s: the time is now, 0x575994 = 0, the score word
 * 0x4ed93c + 400 (0x407340 / 0x407320) and the player's car made again at a spawn point (0x4030b0: its file name) */
static void regen(game *g, struct melee *m)
{
    if (g->player < 0 || !m->nregen) { m->regen_away = 1; return; }
    const game_entity *p = &g->ent[g->player];
    int on = 0;
    for (int k = 0; k < m->nregen && !on; k++) {
        double dx = (double)p->pos[0] - m->regen[k].pos[0], dy = (double)p->pos[1] - m->regen[k].pos[1], dz = (double)p->pos[2] - m->regen[k].pos[2];
        on = dx * dx + dy * dy + dz * dz - 100.0 < 0;
    }
    if (!on) { m->regen_away = 1; return; }
    if ((float)g->time - m->regen_time < 30.0f) {
        if (!m->regen_away) m->regen_time = (float)g->time;
        return;
    }
    m->regen_time = (float)g->time;
    m->regen_away = 0;
    m->score += 400;
    m->regens++;
    remake(g, m, 0, m->def[0].name, 1);
    game_log(g, "melee: the player's car is made new at a regen point");
}

void melee_frame(game *g)
{
    struct melee *m = g->melee;
    if (!m) return;
    if (!m->started) {
        /* 0x407070's end: 0x408f70(3), 0x40b780(player, 8) */
        m->started = 1;
        set_skill(g, m->skill);
        set_attackers(g, m->attackers);
    }
    regen(g, m);                              /* 0x462dd0, before the drivers' frame (0x401290) */
    /* the wrecks: 0x42b830 counts the dead car's +0x450 (10 s, 0x42c580) down and then takes it away */
    for (int c = 0; c < m->ncar; c++) {
        game_entity *e = &g->ent[m->ent[c]];
        if (m->removed[c] || !e->dead) continue;
        if (m->dead_at[c] < 0) m->dead_at[c] = g->time;
        else if (c != 0 && g->time >= m->dead_at[c] + 10.0) take_away(g, m, c);   /* the player's stays */
    }
    /* 0x408e20 */
    if (g->time > m->end_at && !g->ending) {
        /* 0x401280(0x50548c): the outcome (1) - the port's mission end, at once */
        g->ending = 1;
        g->end_success = m->end_set == 1;
        g->end_time = g->time;
        g->fail_reason = -2;
        game_log(g, "melee over");
    }
    if (g->player < 0) return;   /* (0x408e20 then brakes every car, 0x40a500: the port always has the player's) */
    game_entity *p = &g->ent[g->player];
    if (m->end_set == -1 && p->dead) {
        m->end_set = 1;
        m->end_at = g->time + 5.0;            /* 0x4a5174 */
        game_log(g, "melee: the player's car is destroyed - the game ends in 5 s");
    }
    for (int i = 0; i < g->nent; i++) {
        game_entity *e = &g->ent[i];
        if (i == g->player || !e->ai || !e->has_car || e->dead) continue;
        ai_order(g, i, g->player, AI_ATTACK);   /* 0x40cc10(car, player, 0, 0) */
    }
}

int melee_status(const game *g, int *wave, int *left, int *regens)
{
    const struct melee *m = g->melee;
    if (!m) return 0;
    if (wave) *wave = m->waves;
    if (left) *left = m->left;
    if (regens) *regens = m->regens;
    return 1;
}

/* ---- shell3: the score ---- */

/* 0x4072e0 (from 0x429eb0's end when the killer is the player's car, 0x42e620, in a melee): the kills word 0x4ed940
 * + 1; with a player entity (0x423fc0) the score 0x4ed93c + ftol(player vehicle +0xa8 (1 / mass) x the victim's
 * +0xa4 (mass) x 1000.0 (0x4a50f0)), then 0x463350 (the score text again) */
void melee_kill(game *g, int victim)
{
    struct melee *m = g->melee;
    if (!m) return;
    m->kills = (int)(uint16_t)(m->kills + 1);
    if (g->player < 0 || victim < 0 || victim >= g->nent) return;
    double v = (double)g->ent[g->player].car.inv_mass * (double)g->ent[victim].car.mass * 1000.0;
    m->score += (long)v;                     /* 0x496690: truncation */
    char line[96], msg[160];
    melee_score_text(g, line, sizeof line);
    snprintf(msg, sizeof msg, "melee: %s destroyed by the player - %s", g->ent[victim].def ? g->ent[victim].def->name : "?", line);
    game_log(g, msg);
}

int melee_score(const game *g, long *score, int *kills)
{
    const struct melee *m = g->melee;
    if (!m) return 0;
    if (score) *score = m->score;
    if (kills) *kills = m->kills;
    return 1;
}

/* 0x463350 in a single-player melee (0x407370): one record (0x5759a0, 0x24 bytes) - the name (0x403130: 0x4ed870),
 * the score and the kills (0x407340), +0x1a = 0 - each line sprintf'd "%s:\t%d\t%d\t%d" (0x4dc62c: name, score,
 * kills, 0) into the score window 0x5e29e8 (0x44ff70; made by 0x4632c0 at (50, 150), 540 x 180, tab stops 250, 330,
 * 410, font "courier" - not rebuilt) */
int melee_score_text(const game *g, char *out, size_t n)
{
    const struct melee *m = g->melee;
    if (!m) { if (n) out[0] = 0; return 0; }
    return snprintf(out, n, "%s:\t%d\t%d\t%d", driver_name, (int)m->score, m->kills & 0xffff, 0);
}
