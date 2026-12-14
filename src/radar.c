/*
 * radar.c - the player's radar contacts, its target and the radar keys (radar.h), rebuilt from I76.EXE 0x4202d0,
 * 0x45d4d0 / 0x46b050 (the frontal pick), 0x481d00's radar part, 0x482e50 / 0x482e80 / 0x482e40 (the key timer),
 * 0x4213d0, 0x421400, 0x421430, 0x409420 / 0x409590 / 0x4290c0, 0x4218a0, 0x421540, 0x421640, 0x421760, 0x421840,
 * 0x421df0 and 0x421ba0.
 */
#include "radar.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "combat.h"
#include "game.h"
#include "hands.h"
#include "input.h"
#include "proj.h"
#include "special.h"

static radar_state *state(game *g)
{
    if (!g->radar) {
        g->radar = calloc(1, sizeof *g->radar);
        if (!g->radar) return NULL;
    }
    radar_state *r = g->radar;
    if (!r->built) {
        /* 0x41ff50: range index 1, flags 1 (on; 2, 4, 0x10 clear), no target, the matrix the identity */
        r->built = 1;
        r->range = 1;
        r->flags = 1;
        r->target = -1;
        r->front = -1;
        r->told = -1;
        memset(r->gun, 0, sizeof r->gun);
        r->gun[0] = r->gun[4] = r->gun[8] = 1;
        r->key_timer = 5.0f;   /* 0x4e9358's initial value */
    }
    return r;
}

void radar_free(radar_state *r) { free(r); }

static int find(const radar_state *r, int ent)
{
    for (int k = 0; k < r->ncon; k++)
        if (r->con[k].ent == ent) return k;
    return -1;
}

/* the clearing inlined at 0x420606, 0x42065d, 0x421869, 0x4215a0 ...: the old target's row back to 0x69, flags 0x10
 * and 2 off, no target, the matrix the identity, +0x50 = 0 */
static void clear(radar_state *r)
{
    int k = r->target >= 0 ? find(r, r->target) : -1;
    if (k >= 0) r->con[k].age = 0x69;
    if (r->target >= 0) r->picks++;
    r->flags &= ~0x12u;
    r->target = -1;
    memset(r->gun, 0, sizeof r->gun);
    r->gun[0] = r->gun[4] = r->gun[8] = 1;
    r->gun_set = 0;
}

static void pick(radar_state *r, int k)
{
    if (r->con[k].ent != r->target) r->picks++;
    r->target = r->con[k].ent;
    r->flags |= 0x10;
}

/* 0x42e570: classes 1, 8 and 9 are vehicles */
static int is_vehicle(const game *g, int i)
{
    const game_entity *e = &g->ent[i];
    return e->def && e->has_car && (e->def->cls == 1 || e->def->cls == 8 || e->def->cls == 9);
}

/* 0x42d340: a vehicle not removed (+0x10 & 0x200: the port's dead) whose engine runs if it is a class-1 car
 * (vehicle +0x454 bit 0); classes 8 and 9 always */
static int alive(const game *g, int i)
{
    const game_entity *e = &g->ent[i];
    if (!is_vehicle(g, i) || e->dead) return 0;
    return e->def->cls != 1 || (e->car.flags & DYN_ENGINE_ON);
}

static int team(const game *g, int i) { return (int)(g->ent[i].def->team & 7); }   /* entity +0x10 bits 16 - 18 */

/* 0x4240e0's sphere: the bounding sphere's centre in the world */
static void centre(const game_entity *e, float c[3])
{
    for (int k = 0; k < 3; k++)
        c[k] = e->pos[k] + e->right[k] * e->bound_centre[0] + e->up[k] * e->bound_centre[1] + e->fwd[k] * e->bound_centre[2];
}

/* 0x46b050(car's position, car, car's forward axis): over the moving objects (0x57717c) of class 1 other than the car,
 * the nearest whose sphere centre is ahead (d . fwd >= 0) within acos(sqrt(0.9330127)) = 15 degrees of the axis
 * (|d|^2 x 0.9330127 < (d . fwd)^2) and nearer than 650 (|d|^2 < 422500, kept as a double) */
static int pick_along(const game *g, int car, const float dir[3])
{
    const game_entity *e = &g->ent[car];
    double best = 422500.0;
    int found = -1;
    for (int i = 0; i < g->nent; i++) {
        const game_entity *o = &g->ent[i];
        if (i == car || !o->def || o->def->cls != 1 || !o->has_car || !o->solid || o->scene_id < 0) continue;
        float c[3], d[3];
        centre(o, c);
        for (int k = 0; k < 3; k++) d[k] = c[k] - e->pos[k];
        float dot = d[2] * dir[2] + d[1] * dir[1] + d[0] * dir[0];
        if (dot < 0) continue;
        double dd = (double)d[1] * d[1] + (double)d[2] * d[2] + (double)d[0] * d[0];
        if (!(dd * 0.9330127239227295 < (double)dot * dot)) continue;
        if (!(dd < best)) continue;
        best = dd;
        found = i;
    }
    return found;
}
static int frontal(const game *g, int car) { return pick_along(g, car, g->ent[car].fwd); }

/* fixes: 0x45d4d0's hand-gun picks. With the car's hand gun k (its weapon set +0x2c0 & 8 / 0x10: the group bit W+0x4c
 * of 0x433e40's weapons) held out or not put away (0x433c50(car, k) = 0) - or the car dead (entity flag 0x20) -
 * 0x46b050 along the car's right row (+0x18: hand 1) or its negation (hand 2, the left); else none. 0x421ca0(car,
 * pick, 8 / 0x10) stores them at +0x70 / +0x74 */
static int hand_pick(const game *g, int car, int k)
{
    if (!combat_hand_gun(g, car, k) || (hands_away(g->hands, k) && !(g->ent[car].car.flags & 0x20))) return -1;
    const float *r = g->ent[car].right;
    const float dir[3] = { k == 1 ? r[0] : -r[0], k == 1 ? r[1] : -r[1], k == 1 ? r[2] : -r[2] };
    return pick_along(g, car, dir);
}

/* 0x4202d0's insertion: after every contact as near or nearer */
static void insert(radar_state *r, const radar_contact *c)
{
    if (r->ncon >= RADAR_CONTACTS) return;
    int at = 0;
    while (at < r->ncon && !(r->con[at].dist > c->dist)) at++;
    memmove(&r->con[at + 1], &r->con[at], (size_t)(r->ncon - at) * sizeof *c);
    r->con[at] = *c;
    r->ncon++;
}

/* 0x42e400 / 0x42e440 / 0x452a70 / 0x42e4c0 (and 0x4212a0 for a new one): where the object is across and ahead of
 * the car, by the car's heading (atan2 of its forward row's x and z, 0 .. 2 pi), and how far on x / z */
static void place(const game *g, int car, int i, radar_contact *c)
{
    const game_entity *pl = &g->ent[car], *e = &g->ent[i];
    float hd = atan2f(pl->fwd[0], pl->fwd[2]);
    if (hd < 0) hd += 6.2831853f;
    float sn = sinf(hd), cs = cosf(hd), dx = e->pos[0] - pl->pos[0], dz = e->pos[2] - pl->pos[2];
    c->x = cs * dx - sn * dz;
    c->z = sn * dx + cs * dz;
    c->dist = sqrtf(dx * dx + dz * dz);
}

/* 0x4204bd: the fade, 3 rows a second up to 0x69 */
static void fade(radar_contact *c, double now)
{
    if (now < c->next_age) return;
    while (c->next_age < now) {
        c->next_age += 1.0f;
        if (c->age < 0x69) c->age += 3;
    }
}

static void tell(game *g, radar_state *r)
{
    /* the port's: proj.c holds every car's radar target (0x421ba0) for turret.c and the radar missiles; only a
     * change is passed on, so a target the harness gave (i76sim -radar) stays until the radar picks another */
    if (r->target != r->told) {
        proj_set_radar_target(g, g->player, r->target);
        r->told = r->target;
    }
}

void radar_tick(game *g, float dt)
{
    (void)dt;
    if (g->player < 0) return;
    radar_state *r = state(g);
    if (!r) return;
    const int car = g->player;
    const double now = g->time;
    r->flags &= ~8u;
    /* 0x45d4d0: +0x68 the object ahead of the car's nose (+0x6c / +0x70 / +0x74, the rear and hand-gun picks, are
     * read by nothing the player's keys reach) */
    r->front = frontal(g, car);
    r->hand[0] = hand_pick(g, car, 1);   /* fixes: +0x70 */
    r->hand[1] = hand_pick(g, car, 2);   /* fixes: +0x74 */
    /* 0x421e30(car): a radar jammer running (special.c). Off (flag 1 clear, or 4) or jammed: no contacts, no target */
    int jammed = special_jammed(g, car);
    if (!(r->flags & 1) || (r->flags & 4) || jammed) {
        r->ncon = 0;
        clear(r);
        r->flags |= 8;
        tell(g, r);
        return;
    }
    radar_contact old[RADAR_CONTACTS];
    int nold = r->ncon, seen = 0;
    memcpy(old, r->con, (size_t)nold * sizeof *old);
    r->ncon = 0;
    /* the objects of 0x4d3a90 (every vehicle, 0x42e660), the car itself left out */
    for (int i = 0; i < g->nent; i++) {
        if (i == car || !is_vehicle(g, i)) continue;
        const game_entity *pl = &g->ent[car], *e = &g->ent[i];
        float dx = pl->pos[0] - e->pos[0], dz = pl->pos[2] - e->pos[2];
        int in = alive(g, i) && !(360000.0f < dx * dx + dz * dz);   /* 600 x 600 (0x4d3a4c) */
        int k = -1;
        for (int j = 0; j < nold; j++)
            if (old[j].ent == i) { k = j; break; }
        radar_contact c;
        if (k >= 0) {
            c = old[k];
            place(g, car, i, &c);
            fade(&c, now);
            if (!in) {
                /* 0x42063d: dropped; the target if it was this one */
                if (r->target == i) clear(r);   /* (its row is freed: the original's 0x69 goes to a dead record) */
                continue;
            }
        } else {
            if (!in) continue;
            /* 0x420766: a new contact (0x4212a0), faded */
            memset(&c, 0, sizeof c);
            c.ent = i;
            place(g, car, i, &c);
            fade(&c, now);
            c.age = 0x69;
        }
        if (r->target == i) { c.age = 0xff; seen = 1; }   /* 0x42059e: the target's mark */
        insert(r, &c);
    }
    /* 0x4205ef: a target that no contact holds is cleared */
    if (!seen && r->target >= 0) clear(r);
    tell(g, r);
}

/* 0x421540's and 0x421640's test: alive, on a team, not the car's */
static int enemy(const game *g, int car, int i)
{
    int t = team(g, i);
    return alive(g, i) && t != 0 && t != team(g, car);
}

/* 0x421540 */
static void next_target(game *g, radar_state *r)
{
    if (!(r->flags & 1) || (r->flags & 4)) return;
    if (r->ncon == 0) { clear(r); return; }
    int start, at;
    int cur = r->target >= 0 ? find(r, r->target) : -1;
    if (cur >= 0) {
        start = cur;
        at = cur + 1 < r->ncon ? cur + 1 : 0;
    } else {
        start = at = 0;   /* no target: from the nearest, which is tried first */
    }
    do {
        if (enemy(g, g->player, r->con[at].ent)) {
            r->con[start].age = 0x69;   /* (the nearest's row, when there was no target) */
            r->con[at].age = 0;
            pick(r, at);
            return;
        }
        at = at + 1 < r->ncon ? at + 1 : 0;
    } while (at != start);
}

/* 0x421640: the walk remembers the last qualifying contact, but what it then makes the target is the contact it
 * stopped at (edi at 0x42173f), which is where it started */
static void prev_target(game *g, radar_state *r)
{
    if (!(r->flags & 1) || (r->flags & 4)) return;
    if (r->ncon == 0) { clear(r); return; }
    int start, at, found = -1;
    int cur = r->target >= 0 ? find(r, r->target) : -1;
    if (cur >= 0) {
        start = cur;
        at = cur + 1 < r->ncon ? cur + 1 : 0;
    } else {
        start = at = 0;
    }
    do {
        if (enemy(g, g->player, r->con[at].ent)) found = at;
        at = at + 1 < r->ncon ? at + 1 : 0;
    } while (at != start);
    if (found < 0 || found == start) return;
    r->con[start].age = 0x69;
    r->con[at].age = 0;
    pick(r, at);
}

/* 0x421760(car, 1): the contact of the frontal pick (+0x68) */
static void frontal_target(radar_state *r)
{
    if (!(r->flags & 1) || (r->flags & 4)) return;
    int k = r->front >= 0 ? find(r, r->front) : -1;
    if (k < 0) { clear(r); return; }
    int cur = r->target >= 0 ? find(r, r->target) : -1;
    if (cur >= 0) r->con[cur].age = 0x69;
    r->con[k].age = 0;
    pick(r, k);
}

/* 0x409420(car) for the player's car: 0x409590's nearest enemy car and 0x4290c0's nearest class-8 object, the
 * nearer of the two in 3D */
static int nearest_enemy(const game *g, int car)
{
    const game_entity *e = &g->ent[car];
    if (!is_vehicle(g, car)) return -1;
    /* 0x409590: teams 1 .. 7 but the car's (team 0's list is left out in a single-player game), every car in the
     * team's list not flagged +0x454 & 0x20; least x-z distance (the first of equals) */
    int my = team(g, car), a = -1;
    float least = 3.4028235e38f;
    for (int i = 0; i < g->nent; i++) {
        const game_entity *o = &g->ent[i];
        if (!o->def || !o->has_car) continue;
        int t = team(g, i);
        if (t == 0 || t == my || (o->car.flags & 0x20)) continue;
        float dx = o->pos[0] - e->pos[0], dz = o->pos[2] - e->pos[2], d2 = dx * dx + dz * dz;
        if (d2 < least) { least = d2; a = i; }
    }
    /* 0x4290c0: the class-8 objects (0x550640: added at their creation by 0x428cc0, taken out when deleted by
     * 0x428d00), least 3D distance */
    int b = -1;
    least = 3.4028235e38f;
    for (int i = 0; i < g->nent; i++) {
        const game_entity *o = &g->ent[i];
        if (!o->def || !o->has_car || o->def->cls != 8) continue;
        float dx = o->pos[0] - e->pos[0], dy = o->pos[1] - e->pos[1], dz = o->pos[2] - e->pos[2], d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < least) { least = d2; b = i; }
    }
    if (a < 0) return b;
    if (b < 0) return a;
    const game_entity *pa = &g->ent[a], *pb = &g->ent[b];
    float da = (pa->pos[0] - e->pos[0]) * (pa->pos[0] - e->pos[0]) + (pa->pos[1] - e->pos[1]) * (pa->pos[1] - e->pos[1]) +
               (pa->pos[2] - e->pos[2]) * (pa->pos[2] - e->pos[2]);
    float db = (pb->pos[0] - e->pos[0]) * (pb->pos[0] - e->pos[0]) + (pb->pos[1] - e->pos[1]) * (pb->pos[1] - e->pos[1]) +
               (pb->pos[2] - e->pos[2]) * (pb->pos[2] - e->pos[2]);
    return da < db ? a : b;
}

/* 0x4218a0(car, object), the car alive: the object's contact becomes the target (its row is marked by the next
 * 0x4202d0); none: cleared */
static void set_target(radar_state *r, int obj)
{
    int k = obj >= 0 ? find(r, obj) : -1;
    if (k < 0) { clear(r); return; }
    clear(r);
    pick(r, k);
}

void radar_keys(game *g, unsigned keys, float dt)
{
    if (g->player < 0) return;
    radar_state *r = state(g);
    if (!r) return;
    /* 0x482e50 */
    r->key_timer -= dt;
    if (!(r->key_timer > 0)) r->key_timer = 0;
    if ((keys & RADAR_KEY_RANGE_TOGGLE) && (r->flags & 1)) r->range = r->range < 1 ? 1 : 0;   /* 0x4213d0 */
    if (keys & RADAR_KEY_RANGE_RESET) r->range = 1;                                           /* 0x421400 */
    if ((keys & RADAR_KEY_CAMERA_TOGGLE) && r->target >= 0) r->flags ^= 2;                    /* 0x421430 */
    if (keys & RADAR_KEY_NEAREST) set_target(r, nearest_enemy(g, g->player));                /* 0x4218a0(0x409420) */
    if (keys & RADAR_KEY_NEXT) {
        if (r->key_timer == 0) clear(r);                                                      /* 0x482e80 -> 0x421840 */
        next_target(g, r);
        r->key_timer = 5.0f;                                                                  /* 0x482e40 */
    }
    if (keys & RADAR_KEY_PREV) {
        if (r->key_timer == 0) clear(r);
        prev_target(g, r);
        r->key_timer = 5.0f;
    }
    if (keys & RADAR_KEY_FRONTAL) frontal_target(r);                                          /* 0x421760(car, 1) */
    if (keys & RADAR_KEY_RESET) clear(r);                                                     /* 0x421840 */
    tell(g, r);
}

unsigned radar_input(const input *in)
{
    if (!in) return 0;
    static const struct { int fn; unsigned bit; } map[8] = {
        { IN_RADAR_RANGE_TOGGLE, RADAR_KEY_RANGE_TOGGLE }, { IN_RADAR_RANGE_RESET, RADAR_KEY_RANGE_RESET },
        { IN_RADAR_CAMERA_TOGGLE, RADAR_KEY_CAMERA_TOGGLE }, { IN_TARGET_NEAREST_ENEMY, RADAR_KEY_NEAREST },
        { IN_NEXT_TARGET, RADAR_KEY_NEXT }, { IN_PREV_TARGET, RADAR_KEY_PREV }, { IN_FRONTAL_TARGET, RADAR_KEY_FRONTAL },
        { IN_RESET_TARGET, RADAR_KEY_RESET },
    };
    unsigned k = 0;
    for (int i = 0; i < 8; i++)
        if (input_on(in, map[i].fn)) k |= map[i].bit;
    return k;
}

void radar_gun(game *g, int car, const float m[12])
{
    if (car != g->player || !g->radar || !g->radar->built) return;
    memcpy(g->radar->gun, m, sizeof g->radar->gun);   /* 0x421df0 */
    g->radar->gun_set = 1;
}

void radar_camera_off(game *g)
{
    radar_state *r = g->player >= 0 ? state(g) : NULL;
    if (!r) return;
    r->flags &= ~2u;
    memset(r->gun, 0, sizeof r->gun);
    r->gun[0] = r->gun[4] = r->gun[8] = 1;
    r->gun_set = 0;
}

int radar_target(const game *g)
{
    return g->radar && g->radar->built ? g->radar->target : -1;
}
