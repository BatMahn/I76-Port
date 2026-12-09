/*
 * sact.c - the mission script's remaining world actions and the per-frame code behind them (sact.h).
 */
#include "sact.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "fsm.h"
#include "fx.h"
#include "game.h"
#include "stab.h"
#include "ai_combat.h"
#include "heli.h"

/* a class-7 entity's record (0x432ad0: 0xa0 bytes) as far as the gate code reads it */
typedef struct {
    int   ent;            /* the object */
    int   model;          /* the scene model that moves; -1: the object itself moves (a class-7 object) */
    float a[3];           /* +0x6c the end it started from (after each arrival: the end it is at) */
    float tgt[3];         /* +0x78 the end it is going to */
    float cur[3];         /* +0x84 where it is (+0x40 of the entity: in its parent's space) */
    int   rest;           /* +0x90: 1 at rest (0x432ad0, 0x4330e0), 0 moving (0x433130) */
    float rate;           /* +0x94: 1 / the SDF record's time (0x432b90) */
    float m[12];          /* the parent's space in the object's: right, up, fwd, pos (identity for WORLD) */
    float axes[9];        /* the part's own axes in its parent's space (the SDF record's) */
} gate;

typedef struct { float height; int has_height, artillery, rate; } veh_rec;   /* vehicle +0x508's +0x14, +0x4c, +0x50 */

/* the driver record's control queue (0x41a900 / 0x41a820): 100 entries of 24 bytes from +0x9d68, read index +0xa6c8,
 * write index +0xa6cc, +0xa6d0 "all driven" */
#define SACT_QUEUE 100
typedef struct { float throttle, steer, direction; int ebrake, e, f; } control_rec;   /* +0, +4, +8, +0xc, +0x10, +0x14 */
typedef struct { control_rec q[SACT_QUEUE]; int head, tail, done, driven; } control_queue;

struct sact_sys {
    gate    *gate;
    int      ngate;
    int     *obj_hp;      /* structures: the object's own record +0 (0x4306a0: 400) */
    veh_rec *veh;
    control_queue **ctl; /* per entity, made at its first control */
    /* the script cameras: 0x453440's statics 0x4db348 .. 0x4db390, 0x4537a0's arguments */
    int      cam_fn, cam_path, cam_seg;   /* 0x4db350 (0: none), 0x4db34c, 0x4db354 */
    double   cam_t, cam_inv_len;          /* 0x4db358, 0x4db360 */
    double   cam_x, cam_z;                /* 0x4db368, 0x4db370: where the camera is */
    double   curve_x, curve_z, curve_dx, curve_dz;   /* 0x4db378 .. 0x4db390 */
    float    cam_y, cam_pitch, cam_yaw;
    int      f12_from, f12_at;
    float    f12_dist, f12_height;
    char     movie[16];
    int      nent;
};

static void slog(game *g, const char *fmt, ...)
{
    char line[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    game_log(g, line);
}

/* ---- set-up: the gates (0x494790 -> 0x4330e0, 0x432b90) ---- */

static void mat_identity(float m[12]) { memset(m, 0, 12 * sizeof *m); m[0] = m[4] = m[8] = 1; }

/* world -> the object's space (its axes are orthonormal) */
static void to_object(const game_entity *e, const float w[3], float out[3], int point)
{
    float d[3];
    for (int k = 0; k < 3; k++) d[k] = w[k] - (point ? e->pos[k] : 0);
    out[0] = d[0] * e->right[0] + d[1] * e->right[1] + d[2] * e->right[2];
    out[1] = d[0] * e->up[0] + d[1] * e->up[1] + d[2] * e->up[2];
    out[2] = d[0] * e->fwd[0] + d[1] * e->fwd[1] + d[2] * e->fwd[2];
}

/* 0x452740 for one point: p in the frame (rows right, up, fwd at m, position at m + 9) */
static void xform(const float m[12], const float p[3], float out[3])
{
    for (int k = 0; k < 3; k++) out[k] = m[9 + k] + p[0] * m[k] + p[1] * m[3 + k] + p[2] * m[6 + k];
}

static void gates_setup(game *g, sact_sys *s)
{
    for (int i = 0; i < g->nent; i++) {
        game_entity *e = &g->ent[i];
        if (e->vehicle || e->scene_id < 0) continue;
        char file[24];
        size_t len = 0;
        snprintf(file, sizeof file, "%s.sdf", e->def->name);
        uint8_t *d = i76fs_read(g->fs, file, &len);
        if (!d) continue;
        bwd2_chunk ch[24];
        int nc = bwd2_chunks(d, len, ch, 24);
        const bwd2_chunk *c = nc > 0 ? bwd2_find(ch, nc > 24 ? 24 : nc, "SGEO", 0) : NULL;
        uint32_t n = c && c->size >= 4 ? bwd2_u32(c->data) : 0;
        if (!c || n > 4096 || 4 + (size_t)n * 120 > c->size) { free(d); continue; }
        int object_gate = e->def->cls == 7;   /* 0x432b90: a class-7 object takes its class-7 child's record */
        int models = scene_object_models(g->scn, e->scene_id);
        for (int k = 0; k < models; k++) {
            int pi = scene_object_part_index(g->scn, e->scene_id, k);
            if (pi < 0 || (uint32_t)pi >= n) continue;
            const uint8_t *r = c->data + 4 + (size_t)pi * 120;
            if (bwd2_u32(r + 92) != 7) continue;
            gate *gt = realloc(s->gate, (size_t)(s->ngate + 1) * sizeof *gt);
            if (!gt) break;
            s->gate = gt;
            gt = &s->gate[s->ngate++];
            memset(gt, 0, sizeof *gt);
            gt->ent = i;
            gt->rest = 1;
            float off[3] = { bwd2_f32(r + 104), bwd2_f32(r + 108), bwd2_f32(r + 112) }, time = bwd2_f32(r + 116);
            gt->rate = 1.0f / time;   /* 0x432c57: 1 / +0x94 (the record's +116) */
            float rec[12];
            for (int q = 0; q < 12; q++) rec[q] = bwd2_f32(r + 8 + 4 * q);   /* right, up, fwd, pos */
            if (object_gate) {
                /* the whole object moves, in the world */
                gt->model = -1;
                mat_identity(gt->m);
                for (int q = 0; q < 3; q++) {
                    rec[q] = e->right[q]; rec[3 + q] = e->up[q]; rec[6 + q] = e->fwd[q]; rec[9 + q] = e->pos[q];
                }
            } else {
                /* the part moves in its parent's space: the object's for WORLD, else the parent part's (taken from
                 * where the scene has the parent model, in the object's space) */
                gt->model = k;
                mat_identity(gt->m);
                char parent[9];
                bwd2_objname(parent, r + 56);
                for (int q = 0; q < (int)n && strcmp(parent, "WORLD") && strcmp(parent, "world"); q++) {
                    char nm[9];
                    bwd2_objname(nm, c->data + 4 + (size_t)q * 120);
                    if (strcmp(nm, parent)) continue;
                    for (int kk = 0; kk < models; kk++) {
                        scene_part pt;
                        if (scene_object_part_index(g->scn, e->scene_id, kk) != q || scene_object_piece(g->scn, e->scene_id, kk, &pt)) continue;
                        to_object(e, pt.r, gt->m, 0);
                        to_object(e, pt.u, gt->m + 3, 0);
                        to_object(e, pt.f, gt->m + 6, 0);
                        to_object(e, pt.pos, gt->m + 9, 1);
                        break;
                    }
                    break;
                }
            }
            memcpy(gt->axes, rec, sizeof gt->axes);
            /* 0x432b90: +0x84 and +0x6c the place, +0x78 the offset through the entity's matrix (0x452740) */
            memcpy(gt->cur, rec + 9, sizeof gt->cur);
            memcpy(gt->a, rec + 9, sizeof gt->a);
            xform(rec, off, gt->tgt);
            if (object_gate) break;   /* the first class-7 child only (0x42e970 from the object's children) */
        }
        free(d);
    }
}

sact_sys *sact_new(game *g)
{
    sact_sys *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->obj_hp = calloc((size_t)g->nent + 1, sizeof *s->obj_hp);
    s->veh = calloc((size_t)g->nent + 1, sizeof *s->veh);
    s->ctl = calloc((size_t)g->nent + 1, sizeof *s->ctl);
    s->nent = g->nent;
    if (!s->obj_hp || !s->veh || !s->ctl) { sact_free(s); return NULL; }
    for (int i = 0; i < g->nent; i++) {
        s->obj_hp[i] = 400;           /* 0x4306a0: the structure classes' record, +0 = +4 = 400 */
        s->veh[i].artillery = 1;      /* 0x4288c0: +0x4c = 1, +0x50 = 5 */
        s->veh[i].rate = 5;
    }
    gates_setup(g, s);
    return s;
}

void sact_free(sact_sys *s)
{
    if (!s) return;
    free(s->gate);
    free(s->obj_hp);
    free(s->veh);
    if (s->ctl) for (int i = 0; i < s->nent; i++) free(s->ctl[i]);
    free(s->ctl);
    free(s);
}

/* ---- per frame: 0x432c70 ---- */

static void gate_place(game *g, const gate *gt)
{
    game_entity *e = &g->ent[gt->ent];
    if (gt->model < 0) {
        memcpy(e->pos, gt->cur, sizeof e->pos);
        if (e->scene_id >= 0) scene_move(g->scn, e->scene_id, e->right, e->up, e->fwd, e->pos);
        return;
    }
    /* the part's place and axes in the object's space */
    float p[3], ax[9];
    xform(gt->m, gt->cur, p);
    for (int a = 0; a < 3; a++)
        for (int k = 0; k < 3; k++)
            ax[a * 3 + k] = gt->axes[a * 3] * gt->m[k] + gt->axes[a * 3 + 1] * gt->m[3 + k] + gt->axes[a * 3 + 2] * gt->m[6 + k];
    scene_object_model_local(g->scn, e->scene_id, gt->model, ax, ax + 3, ax + 6, p);
}

/* 0x428e80 (from 0x401290, once a frame): every class-8 object (the list 0x550640, 0x428cc0) not destroyed (0x200)
 * whose +0x508 record has +0x4c on asks its first weapon's aim test (0x413b10 with both skills 1, at the player's
 * car, 0x423fc0) - every frame at rate 1, else when rand() % (2 x rate - 2) is 0 - and on a yes pulls the trigger
 * (0x455350(weapon, 1)). The gun's turning (0x455560) needs a radar target, which none of them has (turret.h) */
static void artillery_frame(game *g, sact_sys *s)
{
    if (g->player < 0) return;
    for (int i = 0; i < g->nent; i++) {
        const game_entity *e = &g->ent[i];
        if (e->def->cls != 8 || !e->has_car || !e->ai || e->dead || !s->veh[i].artillery) continue;
        combat_gun gun[1];
        if (combat_guns(g, i, gun, 1) < 1) continue;
        int rate = s->veh[i].rate;
        if (rate != 1 && (rate * 2 - 2 == 0 || aic_rand(g) % (rate * 2 - 2) != 0)) continue;
        if (aic_aim_skilled(g, i, g->player, 1.0f, 1.0f, &gun[0])) combat_pull(g, i, 0);
    }
}

void sact_tick(game *g, float dt)
{
    sact_sys *s = g->sact;
    if (!s) return;
    artillery_frame(g, s);
    /* 0x409b50 (from 0x409020): the "driven by the script" mark is for one frame */
    for (int i = 0; i < s->nent; i++) if (s->ctl[i]) s->ctl[i]->driven = 0;
    for (int i = 0; i < s->ngate; i++) {
        gate *gt = &s->gate[i];
        if (gt->rest) continue;
        float f = dt * gt->rate, next[3], left[3];
        for (int k = 0; k < 3; k++) {
            /* x: to the end when f < 0 (0x432cc8), y and z when f is negative (the sign bit); all when f > 0.95 */
            float d = gt->tgt[k] - gt->cur[k];
            if (f < 0 || f > 0.95f || fabsf(d) < 0.005f) next[k] = gt->tgt[k];
            else next[k] = f * d + gt->cur[k];
        }
        memcpy(gt->cur, next, sizeof next);
        for (int k = 0; k < 3; k++) left[k] = gt->tgt[k] - next[k];
        if (left[0] > -0.2f && left[0] < 0.2f && left[1] > -0.2f && left[1] < 0.2f && left[2] > -0.2f && left[2] < 0.2f) {
            /* 0x432e3e: there - at the end exactly, and the ends swap */
            float start[3];
            memcpy(start, gt->a, sizeof start);
            memcpy(gt->cur, gt->tgt, sizeof gt->cur);
            memcpy(gt->a, gt->cur, sizeof gt->a);
            memcpy(gt->tgt, start, sizeof gt->tgt);
            gt->rest = 1;
            slog(g, "gate stopped: %s", g->ent[gt->ent].def->name);
        }
        gate_place(g, gt);
    }
}

/* ---- the actions ---- */

static int script_ent(game *g, int m, int k)
{
    fsm_vm *vm = fsm_vm_of(g->script, m);
    int32_t *v = vm ? fsm_ref(g->script, m, vm->arg[k]) : NULL;
    if (!v || *v < 0 || *v >= g->nscript) return -1;
    return g->script_ent[*v];
}

static int32_t *arg(game *g, int m, int k)
{
    fsm_vm *vm = fsm_vm_of(g->script, m);
    return vm ? fsm_ref(g->script, m, vm->arg[k]) : NULL;
}

static int is_structure(uint32_t c) { return c == 2 || c == 3 || c == 4 || c == 11 || c == 12; }   /* 0x42e5a0 */

/* 0x430750: a structure object destroyed by the script */
static void destroy_structure(game *g, int ent)
{
    sact_sys *s = g->sact;
    game_entity *e = &g->ent[ent];
    uint32_t cls = e->def->cls;
    /* 0x425df0 -> 0x430900 (the class table's slot +0x28 for every structure class but 4, which has 0x434950 -
     * the signs: not followed): a collision of the record's hit points + 1. Class 2 quarters it (0x430973) */
    int amount = s->obj_hp[ent] + 1;
    if (cls == 2) amount = (int)((uint32_t)amount >> 2);
    if (cls == 4) {
        slog(g, "destroy: %s is a sign (0x434950 not followed): only its explosion", e->def->name);
    } else if (amount > s->obj_hp[ent]) {
        s->obj_hp[ent] = 0;
        combat_object_destroyed(g, ent);
    } else {
        s->obj_hp[ent] -= amount;
    }
    /* then (0x4307c3 ..): the explosion at the part flagged 0x1000000 (0x42e9b0) and the sound, not for class 3 */
    int flagged = -1, models = scene_object_models(g->scn, e->scene_id);
    for (int k = 0; k < models && flagged < 0; k++) {
        scene_part pt;
        if (!scene_object_piece(g->scn, e->scene_id, k, &pt) && (pt.flags & 0x1000000u)) flagged = k;
    }
    slog(g, "destroy: %s (class %u)%s, hit points %d", e->def->name, cls, e->dead ? " destroyed" : " stands", s->obj_hp[ent]);
    if (flagged < 0 || cls == 3) return;
    fx_structure_object(g, ent);
    const char *snd = combat_structure_sound(g, ent);
    if (snd[0] && strcmp(snd, "null")) sfx_play(g, snd, ent);   /* 0x468580(name, part, 0) */
    else sfx_event(g, SFX_EXPLODE, ent);                         /* 0x4683c0(7, part, 0) */
}

/* 0x453440 (camPosDir / camTransDir): path, height and speed in hundredths, three angles in hundredths of a degree */
static void cam_path(game *g, int m, int with_speed)
{
    sact_sys *s = g->sact;
    int32_t *p = arg(g, m, 0), *h = arg(g, m, 1), *sp = with_speed ? arg(g, m, 2) : NULL;
    int32_t *a0 = arg(g, m, with_speed ? 3 : 2), *a2 = arg(g, m, with_speed ? 5 : 4);
    if (!p || !h || *p < 0 || *p >= g->msn->fsm.npath || g->msn->fsm.path[*p].npoints < 2) return;
    const fsm_path *path = &g->msn->fsm.path[*p];
    if (s->cam_fn != 1 || s->cam_path != *p) {
        /* a new path: 0x4533b0(0, 0, path) - the curve at the first segment's start, the camera there */
        s->cam_seg = 0;
        s->cam_t = 0;
        s->curve_x = path->pts[0];
        s->curve_z = path->pts[2];
        s->curve_dx = path->pts[3] - path->pts[0];
        s->curve_dz = path->pts[5] - path->pts[2];
        s->cam_inv_len = 1.0 / sqrt(s->curve_dx * s->curve_dx + s->curve_dz * s->curve_dz);
        s->cam_x = s->curve_x;
        s->cam_z = s->curve_z;
    }
    float speed = sp ? (float)*sp * 0.01f : 0;
    double step = (double)(g->ai.dt * speed) * s->cam_inv_len;
    if (1.0 < s->cam_t) {
        if (path->npoints <= s->cam_seg + 2) {
            /* the end: arrived (0x4db348), and the next call starts over; no camera this frame */
            s->cam_fn = 0;
            s->cam_path = 0;
            g->cam_arrived = 1;
            return;
        }
        double t = fmod(s->cam_t, 1.0);
        int seg = ++s->cam_seg;
        const float *q0 = path->pts + seg * 3, *q1 = q0 + 3;
        s->cam_t = t;
        s->curve_dx = q1[0] - q0[0];
        s->curve_dz = q1[2] - q0[2];
        s->curve_x = q0[0] + t * s->curve_dx;
        s->curve_z = q0[2] + t * s->curve_dz;
        s->cam_inv_len = 1.0 / sqrt(s->curve_dx * s->curve_dx + s->curve_dz * s->curve_dz);
    }
    s->cam_fn = 1;
    s->cam_path = *p;
    g->cam_arrived = 0;
    /* the height over the ground, never under 0.5 above it */
    float ground = msn_height(g->msn, (float)s->cam_x, (float)s->cam_z);
    float y = (float)*h * 0.01f + ground;
    s->cam_y = y > ground + 0.5f ? y : ground + 0.5f;
    /* the angles: 0x4518e0's matrix - read as camObjDir's in game.c (ASSUMPTIONS.md) */
    s->cam_pitch = a0 ? -(float)(*a0 % 36000) * 0.000174533f : 0;
    s->cam_yaw = a2 ? -(float)(*a2 % 36000) * 0.000174533f : 0;
    g->cam_mode = 5;
    /* the camera follows the curve 0.3 of the way a frame (to it within 0.005), then the curve moves on */
    double dx = s->curve_x - s->cam_x, dz = s->curve_z - s->cam_z;
    s->cam_x = fabs(dx) < 0.005 ? s->curve_x : s->cam_x + dx * 0.3;
    s->cam_z = fabs(dz) < 0.005 ? s->curve_z : s->cam_z + dz * 0.3;
    s->cam_t += step;
    s->curve_x += s->curve_dx * step;
    s->curve_z += s->curve_dz * step;
}

int sact_action(game *g, int m, int id, int argc)
{
    sact_sys *s = g->sact;
    if (!s) return -2;
    switch (id) {
    case FSM_DESTROY: {
        /* 0x40b110: cars are combat.c's; a structure (0x42e5a0) already destroyed is an error message only */
        int e = argc > 0 ? script_ent(g, m, 0) : -1;
        if (e < 0 || g->ent[e].has_car) return -1;
        if (!is_structure(g->ent[e].def->cls)) return -1;
        if (g->ent[e].dead) { slog(g, "destroy: %s already destroyed", g->ent[e].def->name); return -1; }
        destroy_structure(g, e);
        return -1;
    }
    case FSM_TRIGGERGATE: {
        /* 0x40b600: the first class-7 entity in the tree (0x42e970 - the object itself when it is one) moves */
        int e = argc > 0 ? script_ent(g, m, 0) : -1;
        if (e < 0) return -1;
        for (int i = 0; i < s->ngate; i++)
            if (s->gate[i].ent == e) {
                s->gate[i].rest = 0;
                slog(g, "gate triggered: %s", g->ent[e].def->name);
                return -1;
            }
        return -1;
    }
    case FSM_SETHELIHEIGHT: {
        /* 0x40b340: class 9 only (else the message 0x4a8bdc); 0x4328f0 */
        int e = argc > 0 ? script_ent(g, m, 0) : -1;
        int32_t *h = argc > 1 ? arg(g, m, 1) : NULL;
        if (e < 0 || !h) return -1;
        if (g->ent[e].def->cls != 9) { slog(g, "setHeliHeight: %s is not a helicopter", g->ent[e].def->name); return -1; }
        s->veh[e].height = (float)*h;
        s->veh[e].has_height = 1;
        heli_set_height(g, e, (float)*h);          /* heli.c: 0x4328f0 (+0x14, flag 0x80) */
        return -1;
    }
    case FSM_SETARTILLERY: case FSM_SETARTILLERYRATE: {
        /* 0x429080 / 0x4290a0: the vehicle's +0x508 record (made only by class 8's 0x4288c0) +0x4c / +0x50 */
        int e = argc > 0 ? script_ent(g, m, 0) : -1;
        int32_t *v = argc > 1 ? arg(g, m, 1) : NULL;
        if (e < 0 || !v) return -1;
        if (id == FSM_SETARTILLERY) s->veh[e].artillery = *v;
        else s->veh[e].rate = *v;
        return -1;
    }
    case FSM_CAMPOSDIR: cam_path(g, m, 0); return -1;
    case FSM_CAMTRANSDIR: cam_path(g, m, 1); return -1;
    case FSM_CAMF12: {
        /* 0x4537a0 (from, at, distance, height in hundredths) */
        int from = argc > 1 ? script_ent(g, m, 0) : -1, at = argc > 1 ? script_ent(g, m, 1) : -1;
        int32_t *dist = argc > 3 ? arg(g, m, 2) : NULL, *h = argc > 3 ? arg(g, m, 3) : NULL;
        if (from < 0 || at < 0 || !dist || !h) return -1;
        s->f12_from = from;
        s->f12_at = at;
        s->f12_dist = (float)*dist * 0.01f;
        s->f12_height = (float)*h * 0.01f;
        s->cam_fn = 2;          /* 0x4db350 = 0x4537a0 */
        g->cam_mode = 4;
        return -1;
    }
    case FSM_CONTROL: case FSM_CONTROLALL: {
        /* 0x41aaa0 (entity, throttle, steer in hundredths): direction and handbrake as the last entry queued left
         * them (or as the car has them, with nothing queued), the last two values 0; 0x41a900 (entity, throttle,
         * steer, handbrake 0 / 1, direction -1 / 1, e, f 0 .. 10) queues it - out of range: 0 (direction 1), e and f
         * left as they were - and clears "all driven" */
        int e = argc > 2 ? script_ent(g, m, 0) : -1;
        int32_t *thr = arg(g, m, 1), *st = arg(g, m, 2);
        if (e < 0 || !thr || !st || !g->ent[e].has_car) return -1;
        if (!s->ctl[e] && !(s->ctl[e] = calloc(1, sizeof *s->ctl[e]))) return -1;
        control_queue *q = s->ctl[e];
        int ebrake, dir, ev = 0, fv = 0;
        if (id == FSM_CONTROL) {
            if (q->head == q->tail) { dir = (int)g->ent[e].car.direction; ebrake = g->ent[e].car.ebrake; }
            else { const control_rec *p = &q->q[q->tail - 1 < 0 ? SACT_QUEUE - 1 : q->tail - 1]; dir = (int)p->direction; ebrake = p->ebrake; }
        } else {
            int32_t *v3 = argc > 3 ? arg(g, m, 3) : NULL, *v4 = argc > 4 ? arg(g, m, 4) : NULL;
            int32_t *v5 = argc > 5 ? arg(g, m, 5) : NULL, *v6 = argc > 6 ? arg(g, m, 6) : NULL;
            ebrake = v3 ? *v3 : 0;
            dir = v4 ? *v4 : 1;
            ev = v5 ? *v5 : -1;
            fv = v6 ? *v6 : -1;
        }
        control_rec *r = &q->q[q->tail];
        r->throttle = *thr >= -100 && *thr <= 100 ? (float)*thr * 0.01f : 0;
        r->steer = *st >= -100 && *st <= 100 ? (float)*st * 0.01f : 0;
        r->ebrake = ebrake == 0 || ebrake == 1 ? ebrake : 0;
        r->direction = dir == -1 || dir == 1 ? (float)dir : 1.0f;
        if (ev >= 0 && ev <= 10) r->e = ev;
        if (fv >= 0 && fv <= 10) r->f = fv;
        if (++q->tail == SACT_QUEUE) q->tail = 0;
        if (q->tail == q->head) slog(g, "control: the queue of %s is full", g->ent[e].def->name);   /* 0x4d2510 */
        q->done = 0;
        return -1;
    }
    case FSM_DRIVECONTROL: {
        /* 0x41ab50: a live car takes the next entry - throttle, steer, handbrake, direction - and is marked driven by
         * the script this frame (0x409bc0); with none left (0x41a820 sets "all driven" on taking the last) it lets go:
         * throttle, steer and handbrake 0, direction 1, mode 3 (0x42d500) */
        int e = argc > 0 ? script_ent(g, m, 0) : -1;
        if (e < 0 || !g->ent[e].has_car) return -1;
        dyn_car *c = &g->ent[e].car;
        control_queue *q = s->ctl[e];
        if (c->flags & 0x20) { if (q) q->driven = 1; return -1; }
        if (q && q->head != q->tail) {
            const control_rec *r = &q->q[q->head];
            c->throttle = r->throttle;
            c->steer = r->steer;
            c->ebrake = r->ebrake;
            c->direction = r->direction;
            if (++q->head == SACT_QUEUE) q->head = 0;
            if (q->head == q->tail) q->done = 1;
            q->driven = 1;
        } else {
            c->throttle = c->steer = 0;
            c->ebrake = 0;
            c->direction = 1.0f;
            c->mode = 3;
        }
        return -1;
    }
    case FSM_CONTROLDONE: {
        int e = argc > 0 ? script_ent(g, m, 0) : -1;   /* 0x41abf0: the driver record's +0xa6d0 */
        return e >= 0 && s->ctl[e] ? s->ctl[e]->done : 0;
    }
    case FSM_NEARESTBLG: {
        /* 0x40b190 (entity, variable): the nearest live structure (0x42e5a0) in x and z among the objects that
         * collide (0x46b1e0 / 0x46b230), else the last destroyed one; its number in the script's entity table. One
         * the table lacks the original adds to it (0x40b248 .. 0x40b2b6: stab.h) */
        int e = argc > 0 ? script_ent(g, m, 0) : -1;
        int32_t *out = argc > 1 ? arg(g, m, 1) : NULL;
        if (e < 0 || !out) return -1;
        float best = 3.4028235e38f;
        int pick = -1, dead = -1;
        for (int i = 0; i < g->nent; i++) {
            const game_entity *o = &g->ent[i];
            if (!o->solid || o->has_car || !is_structure(o->def->cls)) continue;
            if (o->dead) { dead = i; continue; }
            float dx = o->pos[0] - g->ent[e].pos[0], dz = o->pos[2] - g->ent[e].pos[2], d2 = dx * dx + dz * dz;
            if (d2 < best) { best = d2; pick = i; }
        }
        if (pick < 0) pick = dead;
        if (pick < 0) { slog(g, "nearestBlg: no structure"); return -1; }   /* 0x4a8bac */
        int k = stab_number(g, pick);
        if (k >= 0) *out = k;
        return -1;
    }
    case FSM_PLAYMOVIE: {
        /* 0x44e6e0(game + 0xb4, the sound table's name), only when the entry is set */
        int32_t *k = argc > 0 ? arg(g, m, 0) : NULL;
        if (k && *k >= 0 && *k < g->msn->fsm.nsound && g->msn->fsm.sound[*k][0]) {
            snprintf(s->movie, sizeof s->movie, "%s", g->msn->fsm.sound[*k]);
            slog(g, "movie: %s", s->movie);
        }
        return -1;
    }
    default:
        return -2;
    }
}

/* ---- the cameras ---- */

int sact_camera(const game *g, swr_camera *cam)
{
    const sact_sys *s = g->sact;
    if (!s || !g->cine) return 0;
    if (g->cam_mode == 5) {
        const float p[3] = { (float)s->cam_x, s->cam_y, (float)s->cam_z };
        swr_look(cam, p, s->cam_yaw, s->cam_pitch);
        return 1;
    }
    if (g->cam_mode == 4) {
        /* 0x4537a0: the line from the second object to the first (2 below it) goes on past the first for the
         * distance; the camera is there, the height above, looking along the line */
        const game_entity *f = &g->ent[s->f12_from], *a = &g->ent[s->f12_at];
        float d[3] = { a->pos[0] - f->pos[0], a->pos[1] - (f->pos[1] - 2.0f), a->pos[2] - f->pos[2] };
        float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len > 0) for (int k = 0; k < 3; k++) d[k] /= len;
        else { d[0] = d[1] = 0; d[2] = 1; }
        float p[3] = { f->pos[0] - s->f12_dist * d[0], f->pos[1] + s->f12_height - s->f12_dist * d[1], f->pos[2] - s->f12_dist * d[2] };
        /* (when the line climbs more than 0.03 the original tilts the view down by up to 30 degrees about the
         * first object - 0x4538d6 .. 0x4539f7, not rebuilt) */
        float ground = msn_height(g->msn, p[0], p[2]) + 0.5f;
        if (p[1] < ground) p[1] = ground;
        swr_look(cam, p, atan2f(d[0], d[2]), asinf(d[1] > 1 ? 1 : d[1] < -1 ? -1 : d[1]));
        return 1;
    }
    return 0;
}

int sact_driven(const game *g, int ent)
{
    const sact_sys *s = g->sact;
    return s && ent >= 0 && ent < s->nent && s->ctl[ent] && s->ctl[ent]->driven;
}

const char *sact_movie(game *g)
{
    static char out[16];
    sact_sys *s = g->sact;
    if (!s || !s->movie[0]) return "";
    memcpy(out, s->movie, sizeof out);
    s->movie[0] = 0;
    return out;
}

int sact_gate(const game *g, int k, int *ent, int *moving, float pos[3])
{
    const sact_sys *s = g->sact;
    if (!s || k < 0 || k >= s->ngate) return -1;
    *ent = s->gate[k].ent;
    *moving = !s->gate[k].rest;
    memcpy(pos, s->gate[k].cur, 3 * sizeof *pos);
    return 0;
}
