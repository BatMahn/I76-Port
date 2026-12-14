#include "game.h"
#include "route.h"
#include "missions.h"
#include "light.h"
#include "ai_combat.h"
#include "ai_aim.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "defs.h"
#include "fx.h"
#include "debris.h"
#include "ground.h"
#include "radar.h"
#include "sact.h"
#include "special.h"
#include "melee.h"
#include "heli.h"
#include "far.h"
#include "vsf.h"

static void logf_(game *g, const char *fmt, ...)
{
    va_list ap;
    if (g->nlog == GAME_LOG) {
        memmove(g->log[0], g->log[1], sizeof g->log[0] * (GAME_LOG - 1));
        memmove(g->log_time, g->log_time + 1, sizeof g->log_time[0] * (GAME_LOG - 1));
        g->nlog--;
    }
    g->log_time[g->nlog] = g->time;
    va_start(ap, fmt);
    vsnprintf(g->log[g->nlog++], sizeof g->log[0], fmt, ap);
    va_end(ap);
    g->log_total++;
}

void game_log(game *g, const char *line) { logf_(g, "%s", line); }

/* ---- the player's car: dyn.c's world ---- */

static void world_ground(void *user, float x, float y, float z, float *height, float normal[3])
{
    const game *g = user;
    ground_at(g->ground, g, x, y, z, height, normal);   /* 0x477290: structure surfaces, else the terrain (ground.c) */
}

static void world_terrain(void *user, float x, float z, float *height, float normal[3])
{
    const game *g = user;
    *height = msn_height(g->msn, x, z);
    if (normal) msn_normal(g->msn, x, z, normal);
}

static int world_surface(void *user, float x, float z, dyn_surface *out)
{
    const game *g = user;
    int type = msn_surface(g->msn, x, z) & 7;
    out->friction = g->msn->surface_row[type].friction;
    out->rolling = g->msn->surface_row[type].rolling;
    return type;
}

static void car_sync(game_entity *e)
{
    const dyn_car *c = &e->car;
    for (int i = 0; i < 3; i++) {
        e->pos[i] = (float)c->pos[i];
        e->right[i] = c->right[i];
        e->up[i] = c->up[i];
        e->fwd[i] = c->fwd[i];
    }
    e->yaw = atan2f(c->fwd[0], c->fwd[2]);
}

void game_dyn_world(game *g, dyn_world *w)
{
    w->user = g;
    w->ground = world_ground;
    w->surface = world_surface;
    w->terrain = world_terrain;
}

/* 0x429c70's steps (routes3): 0x451210(+0x444, 0.05) at the car's set-up (0x4294e0) keeps 1 / 0.05 = 20; each frame
 * 0x451250 makes n = ftol(20 x dt) + 1 steps (at most 20) of dt x (1 / n) (0x55f748: 1 / n, filled by 0x450e90), and
 * 0x4512d0 hands them out. So a frame of 1/30 s is one step and a frame of 0.05 s is two of 0.025 - not one piece of
 * at most 0.05 and the rest */
static int game_steps(float dt)
{
    int n = (int)(20.0f * dt) + 1;                 /* 0x45125d: ftol truncates */
    return n > 20 ? 20 : n;
}

static float game_step_len(float dt, int n) { return (1.0f / (float)n) * dt; }

/* 0x429c70's choice (far.c): a car far from the camera (0x4042c0(car, 25) == 2) gets the coarse step 0x473440 with the
 * whole dt; else, after 0x475b40 if the coarse step moved it last, the full steps */
static void car_steps(game *g, game_entity *e, const dyn_world *w, float dt)
{
    dyn_car *c = &e->car;
    if (far_car(g, e)) { dyn_coarse(c, w, dt); return; }
    if (c->flags & DYN_COARSE) dyn_uncoarse(c, w, dt);
    for (int n = game_steps(dt), k = 0; k < n; k++) dyn_step(c, w, game_step_len(dt, n), dt);
}

/* testing: the player's car's driver (the harness's -chase / -goto). The original runs every driver from the script
 * in 0x409020, after all the cars' steps (0x425a20 at 0x402333, 0x409020 at 0x402359); the port ran this one before
 * its own step until routes3 */
static void pilot_order(game *g)
{
    game_entity *e = &g->ent[g->player];
    if (!e->ai) return;
    e->ai->off_x = 0;
    e->ai->off_z = g->autopilot_gap;
    if (g->autopilot_path >= 0) {
        /* testing: or told to drive a path, as the script's goto does (case 4 of 0x40d0d0) */
        e->ai->want_path = g->autopilot_path;
        e->ai->speed = g->autopilot_speed;
        ai_order(g, g->player, -1, AI_GOTO);
    } else {
        ai_order(g, g->player, g->autopilot, g->autopilot_attack ? AI_ATTACK : AI_FOLLOW);
    }
}

/* a computer-driven car's frame: its driver has already set the controls (ai.c, from the script's orders) */
static void car_step(game *g, game_entity *e, float dt)
{
    dyn_car *c = &e->car;
    dyn_world w = { g, world_ground, world_surface, world_terrain };
    car_steps(g, e, &w, dt);   /* 0x429c70 */
    car_sync(e);
    if (c->hit) sfx_play(g, "vtcoll.wav", (int)(e - g->ent));   /* 0x472890 */
    if (c->hit) combat_ground_hit(g, (int)(e - g->ent));   /* 0x472890 -> 0x45d7c0 */
    c->hit = 0;
    if (c->wrecked && !e->dead) { logf_(g, "destroyed on its roof: %s", e->def->name); wreck_destroy_vehicle(g, (int)(e - g->ent)); }   /* 0x46fe20 -> 0x42b790 */
    c->wrecked = 0;
    if (e->scene_id >= 0) scene_move(g->scn, e->scene_id, e->right, e->up, e->fwd, e->pos);
}

/* ---- the script's world actions (I76.EXE 0x40d0d0) ---- */

static game_entity *script_entity(game *g, int machine, uint32_t ref)
{
    int32_t *v = fsm_ref(g->script, machine, ref);
    if (!v || *v < 0 || *v >= g->nscript) return NULL;
    int i = g->script_ent[*v];
    return i < 0 ? NULL : &g->ent[i];
}

static void objective_set(game *g, int number, int bit)
{
    /* 0x41f130 / 0x41f1e0: numbers are 1-based; a decided objective stays as it is; hidden ones are decided anyway */
    int i = number - 1;
    if (i < 0 || i >= g->nobjective) { logf_(g, "objective %d does not exist", number); return; }
    if (g->objective_state[i] & (OBJ_SUCCEEDED | OBJ_FAILED)) return;
    g->objective_state[i] |= bit;
    if (bit == OBJ_SUCCEEDED) snd_play(g->sound, "cnote.wav");   /* 0x41f130 */
    logf_(g, "objective %d %s: %s", number, bit == OBJ_SUCCEEDED ? "done" : "FAILED", g->objective[i]);
}

static int world_action(void *user, fsm_run *run, int m, int id, int argc)
{
    game *g = user;
    fsm_vm *vm = fsm_vm_of(run, m);
    int32_t *a[4] = { 0 };
    for (int i = 0; i < 4 && i < argc; i++) a[i] = fsm_ref(run, m, vm->arg[i]);
    int now = (int)g->time;   /* 0x496690: the clock, truncated to whole seconds */
    if (g->script_trace && id != FSM_TIMEGREATER && id != FSM_TIMELESSER) {
        /* debugging aid: each call site's first use, and again whenever its arguments change */
        uint32_t key = (uint32_t)m * 65536u + (uint32_t)vm->ip, sum = (uint32_t)id;
        for (int i = 0; i < argc && i < 8; i++) { int32_t *v = fsm_ref(run, m, vm->arg[i]); sum = sum * 31u + (v ? (uint32_t)*v : 7u); }
        uint32_t slot = ((uint32_t)m * 2053u + (uint32_t)vm->ip) % GAME_TRACE_SLOTS;
        if (g->trace_key[slot] != key || g->trace_sum[slot] != sum) {
            char line[200]; int n = snprintf(line, sizeof line, "m%d@%d %s(", m, vm->ip, fsm_action_name(id));
            for (int i = 0; i < argc && i < 8 && n < 180; i++) {
                int32_t *v = fsm_ref(run, m, vm->arg[i]);
                n += snprintf(line + n, sizeof line - (size_t)n, "%s%d", i ? ", " : "", v ? *v : -999);
            }
            printf("  [%6.2f] %s)\n", g->time, line);
            g->trace_key[slot] = key; g->trace_sum[slot] = sum;
        }
    }
    switch (id) {
    case FSM_NULL: return -1;
    case FSM_STARTTIMER: if (a[0]) *a[0] = now; return -1;
    /* case 38 / 39: (start + seconds) against now + 0.5 */
    case FSM_TIMEGREATER: return a[0] && a[1] ? (double)(*a[0] + *a[1]) < (double)now + 0.5 : -1;
    case FSM_TIMELESSER: return a[0] && a[1] ? (double)(*a[0] + *a[1]) > (double)now + 0.5 : -1;
    case FSM_SUCCESS: if (a[0]) objective_set(g, *a[0], OBJ_SUCCEEDED); return -1;
    case FSM_FAIL: if (a[0]) objective_set(g, *a[0], OBJ_FAILED); return -1;
    case FSM_SUCCESSALL: case FSM_FAILALL: case FSM_FAILALLOBJ:
        /* cases 15, 17, 18: the mission ends argument seconds from now */
        if (a[0] && !g->ending) {
            g->ending = 1;
            g->end_success = id == FSM_SUCCESSALL;
            g->end_time = g->time + *a[0];
            /* 0x41f280: failAllObj's second argument, less one, is kept at 0x5ad258 (the others leave -2). The
             * port reads it as the number of the notepad file's failure line - what the scripts' numbers match;
             * the code that uses 0x5ad258 is not traced (ASSUMPTIONS.md) */
            g->fail_reason = id == FSM_FAILALLOBJ && a[1] ? *a[1] - 1 : -2;
            if (g->fail_reason >= 0 && g->fail_reason < g->nfailure)
                logf_(g, "mission FAILED in %d s: %s", *a[0], g->failure[g->fail_reason]);
            else
                logf_(g, "mission %s in %d s", g->end_success ? "complete" : "FAILED", *a[0]);
        }
        return -1;
    case FSM_CB: case FSM_CBPRIOR: case FSM_CBFROM: case FSM_CBFROMPRIOR:
        /* the radio: argument 0 indexes the script's sound table. cb queues at priority 3 (case 19); cbPrior's
         * second argument is the priority (0x40b6c0); the "from" forms also name the speaker, which only matters
         * once speakers can be dead */
        if (a[0] && *a[0] >= 0 && *a[0] < g->msn->fsm.nsound) {
            const char *clip = g->msn->fsm.sound[*a[0]];
            int prio = 3;
            if (id == FSM_CBPRIOR && a[1]) prio = *a[1];
            if (id == FSM_CBFROMPRIOR && a[2]) prio = *a[2];
            if (!clip[0]) return -1;
            snd_radio(g->sound, clip, prio);
            logf_(g, "radio: %s", clip);
        }
        return -1;
    /* the script's cameras (cases 52 - 62) */
    case FSM_PUSHCAM: g->cine = 1; g->cam_mode = 0; return -1;     /* 0x452d00: the view is saved and handed to the script */
    case FSM_POPCAM: g->cine = 0; g->cam_mode = 0; return -1;      /* 0x452d60 */
    case FSM_CAMOBJOBJ: {
        /* 0x452f10 (from, x, y, z, at): the camera sits at the first object's position less the offset - in
         * hundredths of a unit, turned by that object's axes - and looks at the second; never under the ground */
        game_entity *from = script_entity(g, m, vm->arg[0]), *at = argc > 4 ? script_entity(g, m, vm->arg[4]) : NULL;
        if (from && at && a[1] && a[2] && a[3]) {
            g->cam_mode = 1;
            g->cam_from = (int)(from - g->ent);
            g->cam_at = (int)(at - g->ent);
            for (int i = 0; i < 3; i++) g->cam_offset[i] = (float)*a[1 + i] * 0.01f;
        }
        return -1;
    }
    case FSM_CAMOBJDIR: {
        /* 0x452d90 (from, x, y, z, three angles in hundredths of a degree): a view matrix built by 0x4518e0 from
         * the angles and the offset, in the object's frame. The port's reading of it - the camera at the object
         * plus the offset, looking along minus the third angle (yaw) and minus the first (pitch) - is NOT traced
         * instruction by instruction (ASSUMPTIONS.md); the second angle (roll) is ignored */
        game_entity *from = script_entity(g, m, vm->arg[0]);
        if (from && a[1] && a[2] && a[3] && argc > 6) {
            int32_t *p4 = fsm_ref(run, m, vm->arg[4]), *p6 = fsm_ref(run, m, vm->arg[6]);
            g->cam_mode = 3;
            g->cam_from = (int)(from - g->ent);
            for (int i = 0; i < 3; i++) g->cam_offset[i] = (float)*a[1 + i] * 0.01f;
            g->cam_pitch = p4 ? -(float)(*p4 % 36000) * 0.000174533f : 0;
            g->cam_yaw = p6 ? -(float)(*p6 % 36000) * 0.000174533f : 0;
        }
        return -1;
    }
    case FSM_CAMPOSOBJ: case FSM_CAMTRANSOBJ: {
        /* 0x453060 (path, height, [speed,] at): from the path - standing at its start, or travelling along it at
         * speed (both in hundredths) - looking at the object. The original moves along a curve through the
         * points (0x4533b0); the port goes straight from point to point */
        int32_t *sp = id == FSM_CAMTRANSOBJ ? a[2] : NULL;
        game_entity *at = script_entity(g, m, vm->arg[id == FSM_CAMTRANSOBJ ? 3 : 2]);
        if (at && a[0] && a[1] && *a[0] >= 0 && *a[0] < g->msn->fsm.npath && g->msn->fsm.path[*a[0]].npoints > 0) {
            if (!(g->cam_mode == 2 && g->cam_path == *a[0])) { g->cam_along = 0; g->cam_arrived = 0; }
            g->cam_mode = 2;
            g->cam_path = *a[0];
            g->cam_at = (int)(at - g->ent);
            g->cam_height = (float)*a[1] * 0.01f;
            g->cam_speed = sp ? (float)*sp * 0.01f : 0;
        }
        return -1;
    }
    case FSM_CAMISARRIVED: return g->cam_arrived;
    case FSM_ISKEYPRESS:
        /* fixes: 0x480720 - marks the poll (0x4df014); the waiting key sets the answer when 0x4806a0 makes it 0x20
         * (MAIN_MENU: GAMEKEY.MAP's Esc) and is taken; the answer (0x4df010) stays until 0x480870 clears it */
        g->key_polled = 1;
        if (g->key_waiting) { g->key_waiting = 0; g->key_pressed = 1; }
        return g->key_pressed;
    case FSM_ISCBEMPTY: return snd_radio_empty(g->sound);   /* case 76 */
    case FSM_KILLCB: snd_radio_clear(g->sound); return -1;  /* case 80: 0x46fd20 */
    case FSM_STOPCB: snd_radio_stop(g->sound); return -1;   /* case 95 */
    case FSM_SETSIREN: {                                    /* case 82: 0x40b740 -> 0x4763e0 */
        game_entity *e = script_entity(g, m, vm->arg[0]);
        if (e && a[1]) sfx_siren(g, (int)(e - g->ent), *a[1]);
        return -1;
    }
    case FSM_ISWITHINNAV: case FSM_ISWITHINSQNAV: {
        /* 0x40b010 / 0x40b060 (path, entity, distance): x and z only, against the path record's own position -
         * read here as its first point; a circle, or a square */
        game_entity *e = argc > 1 ? script_entity(g, m, vm->arg[1]) : NULL;
        if (!e || !a[0] || !a[2] || *a[0] < 0 || *a[0] >= g->msn->fsm.npath || g->msn->fsm.path[*a[0]].npoints < 1) return 0;
        const float *p = g->msn->fsm.path[*a[0]].pts;
        float dx = e->pos[0] - p[0], dz = e->pos[2] - p[2], dist = (float)*a[2];
        return id == FSM_ISWITHINNAV ? dist * dist > dx * dx + dz * dz : fabsf(dx) < dist && fabsf(dz) < dist;
    }
    case FSM_ISWITHIN: {
        /* 0x40a9e0 (entity, entity, distance): in three dimensions */
        game_entity *e0 = script_entity(g, m, vm->arg[0]), *e1 = argc > 1 ? script_entity(g, m, vm->arg[1]) : NULL;
        if (!e0 || !e1 || !a[2]) return 0;
        float d2 = 0;
        for (int k = 0; k < 3; k++) d2 += (e0->pos[k] - e1->pos[k]) * (e0->pos[k] - e1->pos[k]);
        return (float)*a[2] * (float)*a[2] > d2;
    }
    case FSM_ISDEAD: {
        game_entity *e = script_entity(g, m, vm->arg[0]);   /* 0x40af70: a missing entity is not dead */
        return e ? e->dead : 0;
    }
    case FSM_ISEQUALID: {
        game_entity *e0 = script_entity(g, m, vm->arg[0]), *e1 = argc > 1 ? script_entity(g, m, vm->arg[1]) : NULL;
        return e0 == e1;
    }
    case FSM_SETID: if (a[0] && a[1]) *a[0] = *a[1]; return -1;   /* case 47 */
    /* the driving orders (cases 3, 4, 5, 48, 64, 89, 92): each ends in the drivers' one entry point, 0x40cc10 */
    case FSM_GOTO: case FSM_EVADE: case FSM_RACE: {
        /* (entity, path, speed[, entity]): the path and the speed go into the driver's record first */
        game_entity *e = script_entity(g, m, vm->arg[0]);
        game_entity *t = id != FSM_GOTO && argc > 3 ? script_entity(g, m, vm->arg[3]) : NULL;
        if (e && e->ai && a[1] && a[2] && *a[1] >= 0 && *a[1] < g->msn->fsm.npath) {
            e->ai->want_path = *a[1];
            e->ai->speed = (float)*a[2];
            ai_order(g, (int)(e - g->ent), t ? (int)(t - g->ent) : -1, id == FSM_GOTO ? AI_GOTO : id == FSM_EVADE ? AI_EVADE : AI_RACE);
        }
        return -1;
    }
    case FSM_FOLLOW: {
        /* (entity, target, leader, fire, x, z): hold the place x to the right of and z ahead of the target */
        game_entity *e = script_entity(g, m, vm->arg[0]), *t = argc > 1 ? script_entity(g, m, vm->arg[1]) : NULL;
        if (e && e->ai && t && argc > 5) {
            game_entity *lead = script_entity(g, m, vm->arg[2]);
            int32_t *x = fsm_ref(run, m, vm->arg[4]), *z = fsm_ref(run, m, vm->arg[5]);
            e->ai->leader = lead ? (int)(lead - g->ent) : -1;
            e->ai->fire = a[3] ? *a[3] : 0;
            e->ai->off_x = x ? (float)*x : 0;
            e->ai->off_z = z ? (float)*z : 0;
            ai_order(g, (int)(e - g->ent), (int)(t - g->ent), AI_FOLLOW);
        }
        return -1;
    }
    case FSM_SIT: case FSM_HIDE: {
        game_entity *e = script_entity(g, m, vm->arg[0]);
        if (e) ai_order(g, (int)(e - g->ent), -1, id == FSM_SIT ? AI_SIT : AI_HIDE);
        return -1;
    }
    case FSM_GUARD: {
        game_entity *e = script_entity(g, m, vm->arg[0]), *t = argc > 1 ? script_entity(g, m, vm->arg[1]) : NULL;
        if (e) ai_order(g, (int)(e - g->ent), t ? (int)(t - g->ent) : -1, AI_GUARD);
        return -1;
    }
    case FSM_ISARRIVED: {
        /* 0x40a9a0: the driver's "path driven to its end" flag, cleared by the asking */
        game_entity *e = script_entity(g, m, vm->arg[0]);
        if (!e || !e->ai || e->ai->complete != 1) return 0;
        e->ai->complete = 0;
        return 1;
    }
    case FSM_ISATFOLLOW: {
        /* 0x40b4e0: within 2.5 of the place follow holds, cleared by the asking */
        game_entity *e = script_entity(g, m, vm->arg[0]);
        if (!e || !e->ai || !e->ai->at_follow) return 0;
        e->ai->at_follow = 0;
        return 1;
    }
    case FSM_TOGGLEAVOID: {
        game_entity *e = script_entity(g, m, vm->arg[0]);   /* 0x40b310 */
        if (e && e->ai) e->ai->avoid = !e->ai->avoid;
        return -1;
    }
    case FSM_SETAVOID: {
        game_entity *e = script_entity(g, m, vm->arg[0]);   /* 0x40b760: the route search keeps out of blocked cells */
        if (e && e->ai && a[1]) e->ai->avoid = *a[1];
        return -1;
    }
    case FSM_SETMAXATTACKERS: {
        game_entity *e = script_entity(g, m, vm->arg[0]);   /* 0x40b780: kept for the combat behaviours */
        if (e && e->ai && a[1]) e->ai->max_attackers = *a[1];
        return -1;
    }
    case FSM_SETAGG: {
        /* 0x40b640: aggression 1 .. 5, kept one lower; and the driver's behaviours start over (0x40cbb0) */
        game_entity *e = script_entity(g, m, vm->arg[0]);
        if (e && e->ai && a[1]) { e->ai->aggression = *a[1] - 1; e->ai->depth = -1; e->ai->max_attackers = 1; }
        return -1;
    }
    case FSM_ISAIRBORNE: {
        game_entity *e = script_entity(g, m, vm->arg[0]);   /* 0x40b7a0 */
        return e && e->has_car ? (e->car.flags & DYN_AIRBORNE) != 0 : 0;
    }
    case FSM_STARTCAR: {
        /* 0x42d5a0 sets the starter going (flag 8, and a time): vsnd.c */
        game_entity *e = script_entity(g, m, vm->arg[0]);
        if (e && e->has_car) vsnd_start_car(g, (int)(e - g->ent));
        return -1;
    }
    case FSM_SETLIGHTS: {
        game_entity *e = script_entity(g, m, vm->arg[0]);   /* 0x40b7c0: vehicle flag 0x40 is the headlights */
        if (e && e->has_car && a[1] && (int)((e->car.flags >> 6) & 1) != *a[1]) e->car.flags ^= 0x40;
        return -1;
    }
    case FSM_SETSKILL: {
        game_entity *e = script_entity(g, m, vm->arg[0]);   /* 0x40b480 */
        if (e && e->ai && a[1] && a[2]) ai_set_skill(e->ai, *a[1], *a[2]);
        return -1;
    }
    case FSM_TELEPORT: case FSM_TELEPORTOFFSET: {
        /* 0x40f0d0 (entity, path, speed, angle[, x, z]): to the path's first point - plus x, z in hundredths - on
         * the ground there, facing the compass angle in degrees (0 = +z, 90 = +x; the original's degree is
         * 0.017445918 radians), already moving at the speed, wheel and throttle let go */
        game_entity *e = script_entity(g, m, vm->arg[0]);
        if (e && a[1] && a[2] && a[3] && *a[1] >= 0 && *a[1] < g->msn->fsm.npath && g->msn->fsm.path[*a[1]].npoints > 0) {
            const fsm_path *p = &g->msn->fsm.path[*a[1]];
            int32_t *ox = id == FSM_TELEPORTOFFSET && argc > 5 ? fsm_ref(run, m, vm->arg[4]) : NULL;
            int32_t *oz = id == FSM_TELEPORTOFFSET && argc > 5 ? fsm_ref(run, m, vm->arg[5]) : NULL;
            float yaw = (float)((double)(*a[3] < 180 ? *a[3] : *a[3] - 360) * 0.017445918172597885), speed = (float)*a[2];
            if (*a[3] < 0 || *a[3] > 360) logf_(g, "teleport angle out of bounds %d", *a[3]);
            e->pos[1] = msn_height(g->msn, p->pts[0], p->pts[2]);
            e->pos[0] = p->pts[0] + (ox ? (float)*ox * 0.01f : 0);
            e->pos[2] = p->pts[2] + (oz ? (float)*oz * 0.01f : 0);
            e->fwd[0] = sinf(yaw); e->fwd[1] = 0; e->fwd[2] = cosf(yaw);
            e->right[0] = cosf(yaw); e->right[1] = 0; e->right[2] = -sinf(yaw);
            e->up[0] = 0; e->up[1] = 1; e->up[2] = 0;
            e->yaw = yaw;
            if (e->has_car) {
                dyn_car *c = &e->car;
                dyn_world w = { g, world_ground, world_surface, world_terrain };
                for (int i = 0; i < 3; i++) {
                    c->pos[i] = e->pos[i];
                    c->right[i] = e->right[i]; c->up[i] = e->up[i]; c->fwd[i] = e->fwd[i];
                    c->vel[i] = e->fwd[i] * speed;
                    c->angvel[i] = 0;
                }
                c->throttle = c->steer = 0;
                c->speed = speed;
                c->inv_speed = fabsf(speed) < 0.0001f ? 3.4028235e38f : 1.0f / speed;
                c->flags &= ~(uint32_t)(DYN_AIRBORNE | DYN_SLIDING | DYN_LANDED);
                dyn_place(c, &w);     /* the port: the wheels' ground heights start afresh at the new place */
            }
            if (e->scene_id >= 0) scene_move(g->scn, e->scene_id, e->right, e->up, e->fwd, e->pos);
        }
        return -1;
    }
    case FSM_REVEAL:
        /* 0x41f0b0: show a hidden objective */
        if (a[0] && *a[0] >= 1 && *a[0] <= g->nobjective && (g->objective_state[*a[0] - 1] & OBJ_HIDDEN)) {
            g->objective_state[*a[0] - 1] &= ~OBJ_HIDDEN;
            snd_play(g->sound, "cnote.wav");
            logf_(g, "new objective %d: %s", *a[0], g->objective[*a[0] - 1]);
        }
        return -1;
    default: {
        int r = combat_action(g, m, id, argc);    /* combat.c: hpLesser, isShot, destroy, allBlgDead ... */
        if (r == -2) r = aic_action(g, m, id, argc);   /* ai_combat.c: attack, nearestEnemy */
        if (r == -2) r = missions_action(g, m, id, argc);   /* missions.c: isWithinEnemy */
        if (r == -2) r = sact_action(g, m, id, argc);       /* sact.c: triggerGate, setHeliHeight, cameras ... */
        if (r != -2) return r;
        g->unhandled[id >= 0 && id < FSM_ACTION_COUNT ? id : FSM_ACTION_COUNT]++;
        return -1;
    }
    }
}

/* ---- setting a mission up ---- */

static int same_raw(const uint8_t *a, const uint8_t *b)
{
    for (int i = 0; i < 8; i++) {
        uint8_t x = (uint8_t)((a[i] & 128) | tolower(a[i] & 127)), y = (uint8_t)((b[i] & 128) | tolower(b[i] & 127));
        if (x != y) return 0;   /* all eight bytes: the instance bits carry on past the name's end */
    }
    return 1;
}

/* 0x453a70: one line of the notepad file into buf (at most n - 1 characters): one CR or LF at the start is passed
 * over, the line runs to the next CR or LF, and the white space after it (blank lines included) is passed over */
static int npt_line(const char **p, size_t *left, char *buf, int n)
{
    if (!*left) return 0;
    if (**p == '\n' || **p == '\r') { (*p)++; (*left)--; }
    int k = 0;
    while (*left && k < n - 1 && **p != '\n' && **p != '\r') { buf[k++] = *(*p)++; (*left)--; }
    buf[k] = 0;
    while (*left && k < n - 1 && isspace((unsigned char)**p)) { (*p)++; (*left)--; k++; }
    return 1;
}

static void load_objectives(game *g)
{
    size_t len = 0;
    char *t = (char *)i76fs_read(g->fs, g->msn->notepad, &len);
    if (!t) return;
    /* 0x41e5e0: the notepad file, line by line (0x453a70, 256 bytes): at most 6 lines of objectives - "(hidden)"
     * (any case, 0x496140 is strnicmp) in front of one not shown at the start, the white space after it passed
     * over; a "(failure)" line (any case, it counts among the 6) starts at most 16 failure texts, which failAllObj
     * picks by number */
    const char *p = t;
    char line[256];
    int budget = 6, failures = 0;
    while (npt_line(&p, &len, line, (int)sizeof line)) {
        if (budget-- == 0) break;
        const char *q = line;
        int hidden = 0;
        if (!failures) {
            if (!strncasecmp(line, "(hidden)", 8)) { hidden = 1; q = line + 8; while (isspace((unsigned char)*q)) q++; }
            else if (!strncasecmp(line, "(failure)", 9)) { failures = 1; budget = 16; continue; }
        }
        if (failures) {
            if (g->nfailure < GAME_FAILURES) snprintf(g->failure[g->nfailure++], sizeof g->failure[0], "%.*s", (int)sizeof g->failure[0] - 1, q);
        } else if (g->nobjective < GAME_OBJECTIVES) {
            snprintf(g->objective[g->nobjective], sizeof g->objective[0], "%.*s", (int)sizeof g->objective[0] - 1, q);
            g->objective_state[g->nobjective++] = hidden ? OBJ_HIDDEN : 0;
        }
    }
    free(t);
}

static void car_setup(game *g, game_entity *e, int player)
{
    /* the car's numbers from its files: mass (VDFC) plus the fitted engine, brakes and suspension's weights
     * (0x4856b0, 0x487e50), the engine's peak power, the suspension's stiffness, the wheel positions (WLOC) */
    char file[24];
    size_t len = 0, l2 = 0, l3 = 0;
    vcf_def vcf;
    vdf_def vdf;
    cdf_def cdf;
    float mass = 1000.0f, power = 150000.0f, susp = 1.0f, drag = 0.0002f, colp[12];
    int have_colp = 0;
    float fl[3] = { -0.8f, 0.3f, 1.4f }, fr[3] = { 0.8f, 0.3f, 1.4f }, rl[3] = { -0.8f, 0.3f, -1.4f }, rr[3] = { 0.8f, 0.3f, -1.4f };
    snprintf(file, sizeof file, "%s.vcf", e->def->name);
    uint8_t *d = i76fs_read(g->fs, file, &len), *d2 = NULL;
    if (d && !vcf_load(d, len, &vcf) && (d2 = i76fs_read(g->fs, vcf.vdf, &l2)) != NULL && !vdf_load(d2, l2, &vdf)) {
        /* the front pair is WLOC's slots 0 and 1, the rear pair 4 and 5; left is -x */
        int sane = 1;   /* sweep: a damaged WLOC / COLP / VDFC (NaN or absurd numbers) is not used: the physics would go NaN */
        for (int i = 0; i < 6; i++) for (int k = 0; k < 3; k++) sane &= fabsf(vdf.wheel[i].pos[k]) < 100.0f;
        for (int k = 0; k < 12; k++) if (vdf.has_colp && !(fabsf(vdf.colp[k]) < 1000.0f)) vdf.has_colp = 0;
        if (!(vdf.drag < 1.0f)) vdf.drag = 0;
        if (!(vdf.mass < 1e6f)) vdf.mass = 0;
        if (sane && vdf.nwheel >= 6 && vdf.wheel[0].used && vdf.wheel[1].used && vdf.wheel[4].used && vdf.wheel[5].used) {
            for (int i = 0; i < 2; i++) {
                memcpy(vdf.wheel[i].pos[0] < 0 ? fl : fr, vdf.wheel[i].pos, sizeof fl);
                memcpy(vdf.wheel[4 + i].pos[0] < 0 ? rl : rr, vdf.wheel[4 + i].pos, sizeof rl);
            }
        }
        if (vdf.drag > 0) drag = vdf.drag;
        if (vdf.has_colp) { have_colp = 1; memcpy(colp, vdf.colp, sizeof colp); }
        /* aiclear2: a part of class 34 (0x22) becomes the radar entity (0x494790 -> 0x425700 with the part's +0x5c;
         * row 15 of 0x4d3c20, set-up 0x41fff0 hangs it on the vehicle's +0x434); without one 0x421ba0 answers 0 and
         * 0x4202d0 / 0x420170 never run for the car. Group 0, the intact car (every VDF on the disc has the part
         * there or in no group) */
        e->has_radar = 0;
        for (int k = 0; k < vdf.geo.nparts && vdf.geo.ngroups > 0; k++)
            if (vdf.geo.part[k].cls == 34) e->has_radar = 1;
        uint8_t *d3 = i76fs_read(g->fs, "compnent.cdf", &l3);
        if (d3 && !cdf_load(d3, l3, &cdf) && vcf.engine < (uint32_t)cdf.nengine && vcf.brakes < (uint32_t)cdf.nbrakes &&
            vcf.suspension < (uint32_t)cdf.nsuspension && vdf.mass > 0) {
            mass = vdf.mass + cdf.engine[vcf.engine].weight + cdf.brakes[vcf.brakes].weight + cdf.suspension[vcf.suspension].weight;
            power = cdf.engine[vcf.engine].value;
            susp = cdf.suspension[vcf.suspension].value;
            snprintf(e->engine_name, sizeof e->engine_name, "%s", cdf.engine[vcf.engine].name);
            e->engine_row = (int)vcf.engine;
        }
        free(d3);
        vdf_free(&vdf);
    }
    free(d);
    free(d2);
    if (!(mass > 0 && mass < 1e6f)) mass = 1000.0f;      /* sweep: a damaged COMPNENT.CDF's weights or values (NaN, inf) */
    if (!(fabsf(power) < 1e9f)) power = 150000.0f;
    if (!(fabsf(susp) < 1e9f)) susp = 1.0f;
    dyn_init(&e->car, mass, power, susp, drag, fl, fr, rl, rr);
    if (have_colp) dyn_outline(&e->car, colp);
    dyn_car *c = &e->car;
    c->player = player;
    e->has_car = 1;
    for (int i = 0; i < 3; i++) {
        c->pos[i] = e->pos[i];
        c->right[i] = e->right[i];
        c->up[i] = e->up[i];
        c->fwd[i] = e->fwd[i];
    }
    c->last_ground = e->pos[1];
    dyn_world w = { g, world_ground, world_surface, world_terrain };
    dyn_place(c, &w);
}

void game_car_setup(game *g, int ent) { car_setup(g, &g->ent[ent], ent == g->player); }   /* melee.c */

game *game_new(i76fs *fs, const char *mission, char *err, size_t errn) { return game_new_car(fs, mission, NULL, err, errn); }

/* I76.EXE 0x485030 (OBJ classes 1, 8, 9): an object with the player's flag (0x42e620: 0x10) is loaded from the car
 * file the shell handed over (0x58dcd0: its name without folder and extension, ".vcf" added - 0x495fe0) */
static void player_car_name(msn_object *o, const char *car)
{
    const char *b = car, *p;
    for (p = car; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') b = p + 1;
    const char *dot = strrchr(b, '.');
    size_t n = dot ? (size_t)(dot - b) : strlen(b);
    if (n >= sizeof o->name) n = sizeof o->name - 1;
    memcpy(o->name, b, n);
    o->name[n] = 0;
}

game *game_new_car(i76fs *fs, const char *mission, const char *car, char *err, size_t errn)
{
    game *g = calloc(1, sizeof *g);
    if (!g) return NULL;
    g->fs = fs;
    g->player = -1;
    g->autopilot = -1;
    g->autopilot_gap = -12.0f;
    g->autopilot_path = -1;
    ai_world_init(&g->ai);
    g->msn = msn_load(fs, mission, err, errn);
    if (!g->msn) { ai_world_free(&g->ai); free(g); return NULL; }
    g->scn = scene_new(fs, g->msn);
    g->ent = calloc((size_t)g->msn->nobject + 1, sizeof *g->ent);
    g->script_cap = g->msn->fsm.nentity + 1;
    g->nscript = g->msn->fsm.nentity;
    g->script_ent = calloc((size_t)g->script_cap, sizeof *g->script_ent);
    if (!g->scn || !g->ent || !g->script_ent) { snprintf(err, errn, "out of memory"); game_free(g); return NULL; }
    for (int i = 0; i < g->msn->nobject; i++) {
        const msn_object *o = &g->msn->object[i];
        game_entity *e = &g->ent[g->nent++];
        e->def = o;
        e->vehicle = msn_is_vehicle(o->cls);
        memcpy(e->pos, o->pos, sizeof e->pos);
        memcpy(e->right, o->right, sizeof e->right);
        memcpy(e->up, o->up, sizeof e->up);
        memcpy(e->fwd, o->fwd, sizeof e->fwd);
        e->yaw = atan2f(o->fwd[0], o->fwd[2]);
        e->scene_id = -1;
        if (!strcmp(o->name, "spawn") || !strcmp(o->name, "regen")) continue;
        if (car && car[0] && e->vehicle && (o->flags & 0x10)) player_car_name(&g->msn->object[i], car);   /* the shell's car */
        if (e->vehicle || msn_is_structure(o->cls)) e->scene_id = scene_add(g->scn, o->name, e->vehicle, o->right, o->up, o->fwd, o->pos);
        scene_object_class(g->scn, e->scene_id, (int)o->cls);   /* shadow.h: list A / B, class 9 */
        if (e->vehicle && (o->flags & 0x10) && g->player < 0) g->player = g->nent - 1;
    }
    melee_new(g);                /* melee.c: a melee map's cars at its spawn points (0x401290, 0x407070) */
    if (g->melee && g->player < 0) {
        /* sweep: the player's melee car not made (0x462b90's "cannot load vehicle" goes to 0x402c80, an empty
         * function: the original plays on without it) - the port refuses the mission with the message instead */
        snprintf(err, errn, "%s: %s", mission, g->nlog ? g->log[g->nlog - 1] : "the player's car cannot be made");
        game_free(g);
        return NULL;
    }
    g->ground = ground_new(g);   /* 0x469c10 -> 0x477200: the drivable structure surfaces, before any car is placed */
    g->ai.net = route_net_new(g);   /* route.c: road pieces (0x4909e0) and bridge links (0x408cf0 -> 0x4109b0) */
    for (int i = 0; i < g->nent; i++)
    {
        if (g->ent[i].scene_id >= 0)
            g->ent[i].solid = !scene_object_bounds(g->scn, g->ent[i].scene_id, g->ent[i].bound_centre, &g->ent[i].bound_radius);
        if (g->ent[i].vehicle && g->ent[i].scene_id >= 0) {
            car_setup(g, &g->ent[i], i == g->player);
            g->ent[i].ai = ai_car_new();
            ai_car_ready(g, i);
        }
    }
    if (g->player >= 0 && !g->ent[g->player].has_car) {
        /* sweep: the player's car whose model would not load (a damaged or missing .VCF / .VDF / .GEO) has no car
         * record - the mission is refused with a message rather than played with an empty one (its NaN place) */
        snprintf(err, errn, "%s: the player's car (%s.vcf) cannot be loaded - its files are missing or damaged", mission,
                 g->ent[g->player].def->name);
        game_free(g);
        return NULL;
    }
    for (int i = 0; i < g->msn->fsm.nentity; i++) {
        g->script_ent[i] = -1;
        for (int k = 0; k < g->nent; k++)
            if (same_raw((const uint8_t *)g->msn->fsm.entity[i].id, g->ent[k].def->raw)) { g->script_ent[i] = k; break; }
    }
    load_objectives(g);
    g->font = fnt_load(fs, "base6x7.fnt");
    g->sound = snd_new(fs, 22050);
    if (!g->sound) { snprintf(err, errn, "out of memory"); game_free(g); return NULL; }
    g->combat = combat_new(g);
    g->wreck = wreck_new(g);
    fx_new(g);                                     /* fx.c: sets g->fx */
    g->debris = debris_new(g);                     /* debris.c */
    g->sfx = sfx_new();
    g->sact = sact_new(g);                         /* sact.c: the gates (0x4330e0, 0x432b90) */
    heli_new(g);                                   /* heli.c: sets g->heli (class 9: 0x431390, 0x4313f0) */
    vsf_load(g, mission);                          /* carry: 0x485030's vehscn.vsf in a T.R.I.P. mission */
    g->script = fsm_start(&g->msn->fsm, world_action, g);
    if (!g->script) { snprintf(err, errn, "out of memory"); game_free(g); return NULL; }
    return g;
}

void game_free(game *g)
{
    if (!g) return;
    fsm_free(g->script);
    combat_free(g->combat);
    wreck_free(g->wreck);
    fx_free(g->fx);
    debris_free(g->debris);
    g->fx = NULL;
    radar_free(g->radar);
    special_free(g->special);
    sact_free(g->sact);
    heli_free(g->heli);
    melee_free(g->melee);
    vsf_free(g);                                   /* carry */
    for (int i = 0; i < g->nent; i++) free(g->ent[i].ai);
    ai_world_free(&g->ai);
    fnt_free(g->font);
    sfx_free(g->sfx);
    snd_free(g->sound);
    ground_free(g->ground);
    scene_free(g->scn);
    msn_free(g->msn);
    free(g->ent);
    free(g->script_ent);
    free(g);
}

int game_poll_freeze;   /* fixes: game.h */

void game_tick(game *g, const game_input *in, float dt)
{
    if (g->ended) return;
    {
        /* fixes: 0x480870 after 0x480290, before the scripts. Asked last frame: the poll mark is cleared, the frame's
         * key is left for isKeypress and the player's keys are not read (0x481d00 skipped; 0x480290 read no controls).
         * Otherwise the keys are handled (the front end's) and the answer is cleared (0x480906) - also not while a
         * driveControl holds the player's car (0x409b70). A left click in the game sets the answer (0x403029) */
        int polled = g->key_polled;
        g->key_polled = 0;
        g->key_waiting = polled && in->any_key;
        g->key_pressed |= in->click;
        if (!polled && (g->player < 0 || !sact_driven(g, g->player))) g->key_pressed = 0;
        g->keys_off = polled && game_poll_freeze;   /* held back (game.h) */
    }
    if (g->cam_mode == 2) {
        /* the travelling camera reaches its path's end */
        const fsm_path *path = &g->msn->fsm.path[g->cam_path];
        float total = 0;
        for (int k = 0; k + 1 < path->npoints; k++) {
            const float *q0 = path->pts + k * 3, *q1 = q0 + 3;
            total += sqrtf((q1[0] - q0[0]) * (q1[0] - q0[0]) + (q1[2] - q0[2]) * (q1[2] - q0[2]));
        }
        g->cam_along += g->cam_speed * dt;
        if (g->cam_speed > 0 && g->cam_along >= total) g->cam_arrived = 1;
    }
    if (dt > 0.25f) dt = 0.25f;
    g->ai.dt = dt;
    g->collisions += game_collide(g, dt);      /* 0x469db0: first in the frame (0x401290), before the keys and the steps */
    int pilot = g->player >= 0 && (g->autopilot >= 0 || g->autopilot_path >= 0) && !g->cine && g->time > 1.0;
    if (pilot) {
        /* testing: the player's car is handed to a driver told to follow, twelve units behind; its driver runs with
         * the others after the steps (pilot_order, routes3) */
        game_entity *e = &g->ent[g->player];
        if (e->ai) {
            e->car.flags |= DYN_ENGINE_ON;
            car_step(g, e, dt);
        }
    } else if (g->player >= 0) {
        game_entity *e = &g->ent[g->player];
        dyn_car *c = &e->car;
        dyn_world w = { g, world_ground, world_surface, world_terrain };
        /* While the script holds the camera (pushCam .. popCam) it also drives the player's car - T01 opens with
         * `goto` on it - and the keys are left alone. That the original shuts the keys out exactly then is the
         * port's reading (ASSUMPTIONS.md) */
        if (!g->cine && !sact_driven(g, g->player) && !g->keys_off) {   /* sact.c: 0x505494, a driveControl on the player's car */
            /* 0x481d00, once a frame: the keys' ramps, the handbrake, the gear selector */
            dyn_keys(c, in->up, in->down, in->right, in->left, dt);
            if (!in->up && !in->down && !in->right && !in->left) {
                /* 0x481d77: no key held - the analog throttle and steer (input.h; 0 with none bound), x 1/65536 */
                c->throttle = (float)in->throttle_axis * 1.52587890625e-05f;
                c->steer = (float)in->steer_axis * 1.52587890625e-05f;
                if (c->throttle > 0.9999f) c->throttle = 0.9999f;
                if (c->throttle < -0.9999f) c->throttle = -0.9999f;
                if (c->steer > 0.9999f) c->steer = 0.9999f;
                if (c->steer < -0.9999f) c->steer = -0.9999f;
            }
            c->ebrake = in->ebrake;
            vsnd_keys(g, in->horn, in->start_engine);   /* 0x481d00 -> 0x476420, +0xec (vsnd.c) */
            if (in->shift_up && c->mode < 5) c->mode++;        /* 0x42d520 */
            if (in->shift_down && c->mode > 0) c->mode--;      /* 0x42d540 */
            c->direction = c->mode == DYN_MODE_REVERSE ? -1.0f : 1.0f;
            if (in->reverse) {
                c->direction = -c->direction;
                c->mode = c->direction < 0 ? DYN_MODE_REVERSE : DYN_MODE_DRIVE;   /* 0x42d500 */
            }
        }
        /* 0x429c70: the frame's time in equal pieces of under 0.05 s */
        car_steps(g, e, &w, dt);
        car_sync(e);
        /* 0x472890 plays "vtcoll.wav" at the car that hit the ground hard */
        if (c->hit) { sfx_play(g, "vtcoll.wav", g->player); combat_ground_hit(g, g->player); c->hit = 0; logf_(g, "hit the terrain"); }
        if (e->scene_id >= 0) scene_move(g->scn, e->scene_id, e->right, e->up, e->fwd, e->pos);
    }
    for (int i = 0; i < g->nent; i++)
        if (i != g->player && g->ent[i].has_car && g->ent[i].ai && g->ent[i].def->cls != 9 && (g->ent[i].ai->depth >= 0 || sact_driven(g, i))) car_step(g, &g->ent[i], dt);
    heli_tick(g, dt);                              /* heli.c: class 9's frame (0x4314a0), not the car's */
    wreck_tick(g, dt);                             /* wreck.c: falls, surface wear, flying signs */
    sact_tick(g, dt);                              /* sact.c: the moving gates (0x432c70) */
    radar_tick(g, dt);                             /* radar.c: 0x4202d0, the contacts and the target the turrets turn to */
    aia_radar_tick(g);                             /* ai_aim.c: 0x420170, the other cars' radar targets */
    combat_tick(g, in->fire | wgroup_tick(g, in), dt);   /* 0x455d90 (wgroup.c: the groups), 0x4597a0: weapons and projectiles */
    fx_tick(g, dt);                                /* 0x47e9a0: the effects' frames; 0x46e360: the smoke */
    debris_tick(g, dt);                            /* debris.c: wrecks' tails (0x42b830), flying pieces, flashes */
    light_tick(g);                                 /* light.c: 0x42d660's light parts, the projectiles' lights */
    g->time += dt;
    far_mark(g);                               /* far.c: 0x42b810 as the drivers will ask it, after the steps */
    ai_frame_begin(g);                         /* 0x409020: the cars' reach, before the script's orders */
    /* the script: every machine once per frame (how often the original runs them is not traced yet) */
    for (int m = 0; m < fsm_machines(g->script); m++) fsm_run_machine(g->script, m);
    if (pilot) pilot_order(g);                 /* testing: the player's car's driver, where 0x409020 runs the drivers */
    melee_frame(g);                            /* melee.c: 0x409020 runs 0x408e20 instead of the script in a melee */
    ai_frame_end(g);
    sfx_frame(g, dt);                              /* 0x466b70: the placed sounds, engines among them */
    if (g->ending && g->time >= g->end_time) {
        g->ended = 1;
        logf_(g, "mission over: %s", g->end_success ? "success" : "failure");
    }
}

void game_camera(const game *g, swr_camera *cam, float distance, float height)
{
    if (sact_camera(g, cam)) return;               /* sact.c: camF12, camPosDir / camTransDir */
    if (g->cine && g->cam_mode) {
        /* the script's camera */
        float p[3], d[3];
        const game_entity *at = &g->ent[g->cam_at];
        if (g->cam_mode == 3) {
            const game_entity *f = &g->ent[g->cam_from];
            for (int i = 0; i < 3; i++)
                p[i] = f->pos[i] + g->cam_offset[0] * f->right[i] + g->cam_offset[1] * f->up[i] + g->cam_offset[2] * f->fwd[i];
            float ground = msn_height(g->msn, p[0], p[2]) + 0.5f;
            if (p[1] < ground) p[1] = ground;
            swr_look(cam, p, f->yaw + g->cam_yaw, g->cam_pitch);
            return;
        }
        if (g->cam_mode == 1) {
            const game_entity *f = &g->ent[g->cam_from];
            for (int i = 0; i < 3; i++)
                p[i] = f->pos[i] - (g->cam_offset[0] * f->right[i] + g->cam_offset[1] * f->up[i] + g->cam_offset[2] * f->fwd[i]);
        } else {
            const fsm_path *path = &g->msn->fsm.path[g->cam_path];
            float left = g->cam_along;
            int k = 0;
            memcpy(p, path->pts, sizeof p);
            for (; k + 1 < path->npoints; k++) {
                const float *q0 = path->pts + k * 3, *q1 = q0 + 3;
                float seg = sqrtf((q1[0] - q0[0]) * (q1[0] - q0[0]) + (q1[2] - q0[2]) * (q1[2] - q0[2]));
                if (left <= seg || seg < 1e-3f) {
                    float f = seg < 1e-3f ? 0 : left / seg;
                    for (int i = 0; i < 3; i++) p[i] = q0[i] + (q1[i] - q0[i]) * f;
                    break;
                }
                left -= seg;
                memcpy(p, q1, sizeof p);
            }
            p[1] = msn_height(g->msn, p[0], p[2]) + g->cam_height;
        }
        float ground = msn_height(g->msn, p[0], p[2]) + 0.5f;
        if (p[1] < ground) p[1] = ground;
        for (int i = 0; i < 3; i++) d[i] = at->pos[i] - p[i];
        d[1] += 0.8f;   /* at the body, not the ground under it (the port's nudge) */
        swr_look(cam, p, atan2f(d[0], d[2]), atan2f(d[1], sqrtf(d[0] * d[0] + d[2] * d[2])));
        return;
    }
    float pos[3] = { 0, 0, 0 }, yaw = 0;
    const game_entity *e = g->player >= 0 ? &g->ent[g->player] : g->nent ? &g->ent[0] : NULL;
    if (e) {
        yaw = e->yaw;
        pos[0] = e->pos[0] - sinf(yaw) * distance;
        pos[2] = e->pos[2] - cosf(yaw) * distance;
        pos[1] = e->pos[1] + height;
        float ground = msn_height(g->msn, pos[0], pos[2]) + 0.6f;
        if (pos[1] < ground) pos[1] = ground;
    }
    swr_look(cam, pos, yaw, -atan2f(height * 0.6f, distance));
}

void game_hud(const game *g, swr_target *t, int notepad)
{
    static const uint8_t white[3] = { 255, 255, 255 }, shade[3] = { 0, 0, 0 }, amber[3] = { 255, 200, 60 }, red[3] = { 255, 90, 70 },
                         green[3] = { 120, 230, 120 };
    const fnt_font *f = g->font;
    char line[200];
    if (!f) return;
    int s = t->w >= 600 ? 2 : 1, lh = (f->height + 2) * s, y = t->h - lh - 4;
#define TEXT(x, yy, str, col) (fnt_draw(f, t, (x) + s, (yy) + s, (str), shade, s), fnt_draw(f, t, (x), (yy), (str), (col), s))
    if (g->player >= 0) {
        const dyn_car *c = &g->ent[g->player].car;
        static const char *const mode[6] = { "0", "R", "N", "D", "3", "2" };
        snprintf(line, sizeof line, "%3.0f MPH  %s%d  %4.0f RPM%s%s", c->engine.mph, mode[c->mode >= 0 && c->mode < 6 ? c->mode : 0], c->engine.gear,
                 c->engine.rpm, c->flags & DYN_AIRBORNE ? "  AIR" : "", c->flags & DYN_SLIDING ? "  SLIDE" : "");
        TEXT(6, y, line, white);
    }
    /* the script's messages of the last eight seconds, newest lowest */
    int row = 0;
    for (int i = g->nlog - 1; i >= 0 && row < 4; i--) {
        if (g->time - g->log_time[i] > 8.0) break;
        row++;
    }
    for (int i = g->nlog - row, k = 0; i < g->nlog; i++, k++) TEXT(6, 6 + k * lh, g->log[i], strstr(g->log[i], "FAILED") ? red : amber);
    if (notepad) {
        int yy = t->h / 4;
        TEXT(t->w / 8, yy, "NOTEPAD", white);
        for (int i = 0; i < g->nobjective; i++) {
            int st = g->objective_state[i];
            if (st & OBJ_HIDDEN) continue;
            yy += lh;
            snprintf(line, sizeof line, "%s %s", st & OBJ_SUCCEEDED ? "[X]" : st & OBJ_FAILED ? "[!]" : "[ ]", g->objective[i]);
            TEXT(t->w / 8, yy, line, st & OBJ_SUCCEEDED ? green : st & OBJ_FAILED ? red : white);
        }
    }
    if (g->ended) {
        const char *m = g->end_success ? "MISSION COMPLETE" : "MISSION FAILED";
        TEXT((t->w - fnt_width(f, m, s * 2)) / 2, t->h / 2, m, g->end_success ? green : red);
    }
#undef TEXT
}
