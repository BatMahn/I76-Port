/* ai.c - the computer's drivers (see ai.h). Addresses are I76.EXE's. */
#include "ai.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ai_combat.h"
#include "game.h"
#include "heli.h"
#include "route.h"

#define PI_F  3.14159265f
#define TAU_F 6.28318531f

/* ---- the route search's nodes (0x58dcf0: 1,000 of 0x80 bytes) ---- */

#define POOL    1000
#define VISITED 4096
#define EXPAND_PER_FRAME 100

typedef struct node {
    int    x, z;                 /* +0, +4 */
    int    count;                /* +8: children once expanded, -1 before */
    int    key;                  /* +0xc: z * 100000 + x */
    int    road, link;           /* +0x10, +0x14 */
    double f, g, step, h;        /* +0x18, +0x20, +0x28, +0x30 */
    struct node *parent;         /* +0x38 */
    struct node *child[9];       /* +0x3c */
    struct node *next_free;      /* +0x60 */
    int    open;
} node;

struct ai_search {
    node  pool[POOL];
    node *free_list;
    node *visited[VISITED];
    int   started, nopen;
};

static void search_reset(struct ai_search *s)
{
    for (int i = 0; i < POOL; i++) {
        s->pool[i].next_free = i + 1 < POOL ? &s->pool[i + 1] : NULL;
        s->pool[i].open = 0;
    }
    s->free_list = &s->pool[0];
    memset(s->visited, 0, sizeof s->visited);
    s->started = 0;
    s->nopen = 0;
}

void ai_world_init(ai_world *w)
{
    memset(w, 0, sizeof *w);
    w->owner = -1;
    w->dt = 0.06f;                      /* 0x4db12c's initial value */
    w->search = malloc(sizeof *w->search);
    if (w->search) search_reset(w->search);
}

void ai_world_free(ai_world *w)
{
    route_net_free(w->net);
    w->net = NULL;
    free(w->search);
    w->search = NULL;
}

/* 0x40b380: the four skill tables, best first */
static const float skill_steer[5] = { 1.0f, 0.8f, 0.6f, 0.5f, 0.4f };      /* 0x5ad0f0 -> +0xa820 */
static const float skill_throttle[5] = { 1.0f, 0.8f, 0.6f, 0.5f, 0.4f };   /* 0x5ad110 -> +0xa81c */
static const float skill_c[5] = { 1.0f, 0.8f, 0.6f, 0.4f, 0.2f };          /* 0x5ad150 -> +0xa824 */
static const float skill_d[5] = { 1.0f, 0.9f, 0.8f, 0.7f, 0.6f };          /* 0x5ad130 -> +0xa828 */

void ai_set_skill(ai_car *a, int driving, int shooting)
{
    if (driving < 1 || driving > 5 || shooting < 1 || shooting > 5) return;   /* the original does not check */
    a->steer_skill = skill_steer[driving - 1];
    a->throttle_skill = skill_throttle[driving - 1];
    a->skill_a824 = skill_c[shooting - 1];
    a->skill_a828 = skill_d[shooting - 1];
}

ai_car *ai_car_new(void)
{
    /* 0x40fb20: a new record starts with the worst skills (0x40b430 with index 4) and avoiding on */
    ai_car *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->depth = -1;
    a->target = -1;
    a->leader = -1;
    a->hit = -1;
    a->state = 2;
    a->path = a->want_path = -1;
    a->avoid = 1;
    a->aggression = 4;
    a->max_attackers = 1;         /* 0x40cbb0, from the car's set-up (0x408510) */
    a->attacking = -1;
    for (int i = 0; i < 4; i++) a->traction[i] = 1.0f;
    a->cruise = 1.0f;
    ai_set_skill(a, 5, 5);
    return a;
}

void ai_car_ready(game *g, int ent)
{
    /* 0x409be0: the speed at which speed^2 x turn reaches the tyres' flat-ground hold (grip x 7.84) */
    game_entity *e = &g->ent[ent];
    if (!e->ai || !e->has_car) return;
    if (e->def->cls == 9) { e->ai->avoid = 0; return; }   /* 0x4085b2: no look ahead, no 0x409be0 (heli.c) */
    float hold = dyn_grip_sum(&e->car) * 7.84f;
    e->ai->cruise = hold < 0 || e->car.turn <= 0 ? 1.0f : sqrtf(hold / e->car.turn);
}

/* ---- the controls ---- */

/* 0x4137c0: b - a, wrapped once into -pi .. pi */
static float angle_diff(float a, float b)
{
    float d = b - a;
    if (d > PI_F) return d - TAU_F;
    if (d < -PI_F) return d + TAU_F;
    return d;
}

/* 0x422020: the way the car is pointing, turned round when it is in reverse */
static float heading_of(const game_entity *e)
{
    float dir = e->has_car ? e->car.direction : 1.0f;
    if (e->fwd[0] == 0 && e->fwd[2] == 0) return 0;
    return atan2f(e->fwd[0] * dir, e->fwd[2] * dir);
}

/* 0x425be0: an object's velocity and speed. The original goes through a per-class function table (0x4d3c20) that
 * has not been read; for cars the port takes the vehicle record's own velocity and speed */
static void motion_of(const game_entity *e, float vel[3], float *speed)
{
    for (int i = 0; i < 3; i++) vel[i] = e->has_car ? e->car.vel[i] : 0;
    *speed = e->has_car ? e->car.speed : 0;
}

/* 0x40a500: brake as hard as the tyres hold */
static void ai_stop(game *g, game_entity *e)
{
    dyn_world w;
    game_dyn_world(g, &w);
    e->car.throttle = dyn_max_throttle(&e->car, &w, -1.0f) * 0.9999f;
}

/* 0x409cc0: the throttle (or brake) that would bring the car to this speed within the frame, held to what the
 * engine, the brakes and the tyres can do and to the driver's skill */
static void ai_speed(game *g, game_entity *e, float want)
{
    dyn_car *c = &e->car;
    const ai_car *a = e->ai;
    dyn_world w;
    dyn_surface s = { 1.9f, 0.03f };
    if (e->def->cls == 9) { heli_speed(g, (int)(e - g->ent), want); return; }   /* 0x409cdf (heli.c) */
    game_dyn_world(g, &w);
    float acc = (1.0f / g->ai.dt) * (want - c->speed), res = 0, thr;
    if (acc >= 0) acc *= a->throttle_skill;
    if (c->speed >= 1.0f) {
        float quarter = c->load * 0.25f;
        res = c->drag * c->speed * c->speed * -0.1f;
        w.surface(w.user, (float)c->pos[0], (float)c->pos[2], &s);
        res -= (c->wheel[1].rolling + c->wheel[0].rolling + c->wheel[2].rolling + c->wheel[3].rolling) * s.rolling * quarter;
    }
    float need = acc - res;
    if (need <= 0) {
        thr = fabsf(c->brake) < 0.0001f ? 1.0f : need / (c->brake * 8.0f);
    } else {
        float p = c->engine.power * c->inv_mass * c->power_scale;
        if (c->flags & DYN_NITRO) p *= 5.0f;
        if (c->speed > 1.0f) p *= c->inv_speed;
        if (p < 0.0001f) p = 0.0001f;
        thr = need / p;
    }
    if (thr < 0) {
        float m = dyn_max_throttle(c, &w, -1.0f) * 0.9999f;
        if (m > thr) thr = m;
    } else {
        float cap = a->throttle_skill * 0.25f + 0.75f;
        if (cap < thr) thr = cap;
        float m = dyn_max_throttle(c, &w, 1.0f) * 0.9999f;
        if (m < thr) thr = m;
    }
    c->throttle = thr;
}

/* 0x40a130: the wheel that turns the car onto a heading within the frame, held to what the tyres allow at this speed
 * (0x474fb0) and scaled by the driver's skill */
static void ai_steer(game *g, game_entity *e, float heading)
{
    dyn_car *c = &e->car;
    dyn_world w;
    if (e->def->cls == 9) { heli_steer(g, (int)(e - g->ent), heading); return; }   /* 0x40a13d -> 0x409fe0 (heli.c) */
    game_dyn_world(g, &w);
    float dt = g->ai.dt;
    if (c->flags & DYN_AIRBORNE) { c->steer = 0; return; }
    if (dt < 0.01f) c->steer = 0;
    if (fabsf(c->speed) < 0.0001f) { c->steer = 0; return; }
    float err = -angle_diff(heading_of(e), heading) * e->ai->steer_skill;
    float sum = dyn_grip_sum(c), hold;
    if (c->flags & DYN_ASSIST) hold = dyn_friction(c, &w) * c->load * c->suspension * sum * 0.25f;
    else hold = sum * 7.84f;
    if (hold < 0.001f) { c->steer = 0; return; }
    float s;
    if (c->speed * c->speed * c->turn > hold) s = err * c->speed / (hold * dt);
    else s = err / (c->speed * dt * c->turn);
    float most = dyn_max_steer(c, &w);
    if (s < 0) {
        if (-most > s) s = -most;
        if (s < -0.9999f) s = -0.9999f;
    } else {
        if (most < s) s = most;
        if (s > 0.9999f) s = 0.9999f;
    }
    c->steer = c->direction * s;
}

/* 0x42d500: the gear selector (cars only) */
static void ai_selector(game_entity *e, int mode) { e->car.mode = mode; }

/* ---- behaviour 31 / 32: sit, guard (0x40a580) ---- */

static void sit_run(game *g, int ei, int ti)
{
    game_entity *e = &g->ent[ei];
    (void)ti;
    e->car.steer = 0;
    e->car.throttle = -1.0f;
}

/* ---- behaviour 33: hide (0x40a600 / 0x40a620 around the same run) ---- */

static void hide_enter(game *g, int ei, int ti)
{
    (void)ti;
    g->ent[ei].car.flags &= ~(uint32_t)DYN_ENGINE_ON;   /* 0x42d560 */
    ai_selector(&g->ent[ei], 0);
}

static void hide_leave(game *g, int ei, int ti)
{
    (void)ti;
    g->ent[ei].car.flags |= DYN_ENGINE_ON;              /* 0x42d5a0 */
    ai_selector(&g->ent[ei], DYN_MODE_DRIVE);
}

/* ---- behaviour 30: follow (0x41a070, 0x41a0a0) ---- */

static void forward_enter(game *g, int ei, int ti)
{
    /* 0x41a070, 0x41d620, 0x41d730 are the same three lines: handbrake off, forwards, selector to drive */
    game_entity *e = &g->ent[ei];
    (void)ti;
    e->car.ebrake = 0;
    e->car.direction = 1.0f;
    ai_selector(e, DYN_MODE_DRIVE);
}

static float cruise_of(const game_entity *e);

static void follow_run(game *g, int ei, int ti)
{
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    if (ti < 0) return;
    const game_entity *t = &g->ent[ti];
    float my_vel[3], t_vel[3], my_speed, t_speed, goal[3], d[3];
    float my_heading = heading_of(e);
    motion_of(e, my_vel, &my_speed);
    motion_of(t, t_vel, &t_speed);
    /* the place to hold: the offset (x to the target's right, z ahead of it) in the target's frame (0x452740) */
    for (int i = 0; i < 3; i++) {
        goal[i] = t->pos[i] + t->right[i] * a->off_x + t->fwd[i] * a->off_z;
        d[i] = goal[i] - e->pos[i];
    }
    float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    a->at_follow = dist < 2.5f;
    float heading = dist < 1e-6f ? my_heading : atan2f(d[0], d[2]);
    ai_steer(g, e, heading);
    float steer = e->car.steer;
    if (t_speed < 1.0f) {
        /* the target is standing: creep up to the place and stop there */
        if (steer < 0.4f) {
            if (dist < 4.0f) { ai_stop(g, e); return; }
            float v = (dist - 1.0f) * 0.3f;
            ai_speed(g, e, v > 0 ? v : 0);
        } else {
            ai_speed(g, e, cruise_of(e));     /* 0x409c90 (10 for class 9) */
        }
        return;
    }
    if (fabsf(steer) < 0.4f) {
        /* pointing at it: the target's speed plus something for the gap */
        if (dist > 150.0f) {
            ai_speed(g, e, 1000.0f);
        } else if (dist > 50.0f) {
            float v = (dist - 2.0f) * 0.7f;
            ai_speed(g, e, (v > 0 ? v : 0) + t_speed);
        } else {
            float v = dist - 1.0f;
            ai_speed(g, e, (v > 0 ? v : 0) * 0.4f + t_speed);
        }
        return;
    }
    if (dist < 100.0f && t_speed > 5.0f) {
        float along = d[0] * e->fwd[0] + d[1] * e->fwd[1] + d[2] * e->fwd[2];
        float same = t->fwd[0] * e->fwd[0] + t->fwd[1] * e->fwd[1] + t->fwd[2] * e->fwd[2];
        if (same > 0.7f && along < 0) {
            /* the place is behind and both are going the same way: aim far ahead of it and let it catch up */
            float v[3];
            for (int i = 0; i < 3; i++) v[i] = t->fwd[i] * dist * 4.0f + goal[i] - e->pos[i];
            ai_steer(g, e, atan2f(v[0], v[2]));
            ai_speed(g, e, t_speed * 0.75f);
            return;
        }
        /* 0x4139f0: is the gap closing? (position gap . velocity gap) / |velocity gap|^2 */
        float dv[3], gap[3], len2 = 0, dotp = 0, r;
        for (int i = 0; i < 3; i++) {
            dv[i] = t_vel[i] - my_vel[i];
            gap[i] = e->pos[i] - goal[i];
            len2 += dv[i] * dv[i];
            dotp += dv[i] * gap[i];
        }
        r = fabsf(len2) < 0.01f ? 1e7f : dotp / len2;
        ai_speed(g, e, r > 0 ? t_speed - 5.0f : cruise_of(e));   /* 0x41a540: 0x409c90 */
        return;
    }
    ai_speed(g, e, cruise_of(e));     /* 0x409c90 (10 for class 9) */
}

/* the path being driven: the script's, or the driver's own one-point path (row 20) */
static const fsm_path *path_of(const game *g, const ai_car *a)
{
    return a->path == AI_OWN_PATH ? &a->own : &g->msn->fsm.path[a->path];
}
#define HAS_PATH(a) ((a)->path >= 0 || (a)->path == AI_OWN_PATH)

/* ---- the route search (0x412db0) ---- */

static node *node_new(struct ai_search *s, int x, int z, double g, node *parent)
{
    /* 0x4125c0 / 0x412670 */
    node *n = s->free_list;
    if (!n) return NULL;
    s->free_list = n->next_free;
    memset(n, 0, sizeof *n);
    n->x = x;
    n->z = z;
    n->key = (int)((unsigned)z * 100000u + (unsigned)x);   /* wraps, as the original's multiply does */
    n->count = -1;
    n->g = g;
    n->f = g;
    n->parent = parent;
    return n;
}

static void node_free(struct ai_search *s, node *n)
{
    n->open = 0;
    n->next_free = s->free_list;
    s->free_list = n;
}

static node **visited_slot(struct ai_search *s, int key)
{
    unsigned h = ((unsigned)key * 2654435761u) >> 20;
    for (;;) {
        node **p = &s->visited[h & (VISITED - 1)];
        if (!*p || (*p)->key == key) return p;
        h++;
    }
}

/* 0x41d010: the open node with the least total, ties to the smaller key */
static node *open_pop(struct ai_search *s)
{
    node *best = NULL;
    for (int i = 0; i < POOL; i++) {
        node *n = &s->pool[i];
        if (!n->open) continue;
        if (!best || n->f < best->f || (n->f == best->f && n->key < best->key)) best = n;
    }
    if (best) { best->open = 0; s->nopen--; }
    return best;
}

static void open_add(struct ai_search *s, node *n)
{
    if (!n->open) { n->open = 1; s->nopen++; }
}

/* 0x4126b0: the eight cells around one, and a ninth when a link (route.c, 0x4100a0's table) leaves this cell */
static int expand(const game *gm, struct ai_search *s, node *n)
{
    static const int dx[8] = { -10, 0, 10, -10, 10, -10, 0, 10 }, dz[8] = { -10, -10, -10, 0, 0, 10, 10, 10 };
    double g = n->step + n->g;
    for (int i = 0; i < 8; i++) {
        n->child[i] = node_new(s, n->x + dx[i], n->z + dz[i], g, n);
        if (!n->child[i]) return 0;
    }
    int x2, z2;
    if (route_link(gm, n->x, n->z, &x2, &z2)) {
        n->link = 1;
        n->child[8] = node_new(s, x2, z2, g, n);
        if (!n->child[8]) return 0;
        n->count = 9;
        return 1;
    }
    n->link = 0;
    n->count = 8;
    return 1;
}

/* what a step onto this cell costs: roads (surfaces 2 - 4) and surfaces 6, 7 half a point, anything else 15 - and a
 * million more if the cell is marked blocked and the driver is avoiding. Diagonal steps cost 1.41421 times as much */
static void cost(const game *g, const ai_car *a, node *n, const node *from)
{
    double extra = 0, base;
    switch (msn_surface(g->msn, (float)n->x, (float)n->z)) {
    case 2: case 3: case 4: base = 0.5; n->road = 1; break;
    case 6: case 7: base = 0.5; n->road = 0; break;
    default:
        base = 15.0;
        n->road = 0;
        if (a->avoid && msn_blocked(g->msn, (float)n->x, (float)n->z)) extra = 1000000.0;
        break;
    }
    n->step = (extra + base) * (from->x != n->x && from->z != n->z ? 1.4142135381698608 : 1.0);
    n->f = n->step + n->h + n->g;
}

static void estimate(node *n, float gx, float gz)
{
    float az = fabsf(gz - (float)n->z), ax = fabsf(gx - (float)n->x);
    double lo = az < ax ? az : ax, hi = az < ax ? ax : az;
    n->h = hi - lo + lo * 1.414;
    n->f = n->h + n->step + n->g;
}

/* 0x412c50: a cheaper way into a node that is already known: take it, and pass the saving down to its children */
static void improve(struct ai_search *s, node *e, node *p, int depth)
{
    int better = 0;
    if (!e->parent || depth > POOL) return;
    if (e->parent != p) {
        double step = e->step, g2 = p->step + p->g;
        int old_diag = e->parent->x != e->x && e->parent->z != e->z, new_diag = p->x != e->x && p->z != e->z;
        if (old_diag && !new_diag) step *= 0.7071067932881648;
        else if (!old_diag && new_diag) step *= 1.4142135381698608;
        double f2 = e->h + step + g2;
        if (f2 < e->f) {
            e->parent = p;
            e->g = g2;
            e->step = step;
            e->f = f2;
            better = 1;
        }
    }
    if (e->parent != p) return;
    if (!better) {
        e->g = p->step + p->g;
        e->f = e->step + e->h + e->g;
    }
    if (e->count == -1) {
        open_add(s, e);      /* taken out of the open tree and put back under its new total */
    } else {
        for (int i = 0; i < e->count; i++)
            if (e->child[i]) improve(s, e->child[i], e, depth + 1);
    }
}

/* ---- a found route, tidied (0x412420) ---- */

typedef route_pt rpt;      /* flag: 0 open ground, 1 road, 2 link - as the original keeps them */

/* 0x490f80 (route.c): the RSEG of the nearest road point, -1 none. index: the point's place in its piece */
static int road_nearest(const game *g, float x, float z, int *index)
{
    return route_piece_road(g, route_nearest(g, x, z, index));
}

/* the eight directions as 0x412030 numbers them, and which may follow which (0x410a00 - row 2 is the original's) */
static int dir8(const rpt *a, const rpt *b)
{
    int ax = (int)a->x, az = (int)a->z, bx = (int)b->x, bz = (int)b->z;
    if (ax < bx) return az < bz ? 1 : az <= bz ? 6 : 4;
    if (ax > bx) return az < bz ? 2 : az <= bz ? 7 : 5;
    return az < bz ? 0 : 3;
}

static int dir_ok(int first, int next)
{
    static const signed char ok[8][3] = { { 0, 1, 2 }, { 0, 1, 6 }, { 2, 3, 7 }, { 3, 4, 5 }, { 3, 4, 6 }, { 3, 5, 7 }, { 1, 4, 6 }, { 2, 5, 7 } };
    return next == ok[first][0] || next == ok[first][1] || next == ok[first][2];
}

/* 0x412030: across open ground, runs of steps that keep within 45 degrees become one straight leg - as long a
 * leg as crosses no blocked cell (sampled every five units). The port's reading of a function the decompiler
 * left tangled (ASSUMPTIONS.md) */
static int tidy_open(const game *g, const rpt *in, int n, rpt *out)
{
    int nout = 1, i = 0;
    out[0] = in[0];
    while (i < n - 1) {
        int node = i + 1, first = dir8(&in[i], &in[node]);
        while (in[node].flag == 0 && node + 1 < n && dir_ok(first, dir8(&in[node], &in[node + 1]))) node++;
        for (; node > i + 1; node--) {
            if (in[node].flag != 0) break;
            float dx = in[node].x - in[i].x, dz = in[node].z - in[i].z, len = sqrtf(dx * dx + dz * dz);
            int blocked = 0;
            for (float t = 5.0f; t < len + 1.0f && !blocked; t += 5.0f)
                blocked = msn_blocked(g->msn, in[i].x + dx / len * t, in[i].z + dz / len * t);
            if (!blocked) break;
        }
        out[nout++] = in[node];
        i = node;
    }
    return nout;
}

/* 0x410e40: a run of road points that stays on one road becomes its two ends */
static int tidy_roads(const game *g, const rpt *in, int n, rpt *out)
{
    static int road_of[AI_ROUTE];
    int nout = 0, i = 0, idx;
    for (int k = 0; k < n; k++) road_of[k] = -2;
#define ROAD_OF(k) (road_of[k] != -2 ? road_of[k] : (road_of[k] = road_nearest(g, in[k].x, in[k].z, &idx)))
    while (i < n) {
        out[nout++] = in[i];
        if (!(in[i].flag == 1.0f && i < n - 1) || in[i + 1].flag != 1.0f) { i++; continue; }
        int j = i + 1;
        while (j < n - 1 && in[j + 1].flag == 1.0f) j++;
        int mine = ROAD_OF(i);
        if ((mine >= 0 && mine == ROAD_OF(j)) || j == i + 1) {
            out[nout++] = in[j];
            i = j + 1;
        } else {
            int k = j - 1;
            for (; k != i; k--)
                if (mine >= 0 && mine == ROAD_OF(k)) break;
            if (k != i) out[nout++] = in[k];
            i = k + 1;
        }
    }
#undef ROAD_OF
    return nout;
}

/* 0x4116a0: two road points in a row on the same road become that road's lane points between them */
static int tidy_lanes(const game *g, const rpt *in, int n, rpt *out)
{
    int nout = 0;
    for (int i = 0; i < n - 1; i++) {
        if (in[i].flag != 1.0f) {
            out[nout++] = in[i];
        } else if (in[i + 1].flag != 1.0f) {
            out[nout] = in[i];
            out[nout++].flag = 1.0f;
        } else {
            int ia = 0, ib = 0, pa = route_nearest(g, in[i].x, in[i].z, &ia), pb = route_nearest(g, in[i + 1].x, in[i + 1].z, &ib);
            int a = route_piece_road(g, pa), b = route_piece_road(g, pb);
            if (a < 0 || a != b) {
                out[nout] = in[i];
                out[nout++].flag = 1.0f;
            } else {
                i++;
                route_walk(g, pa, ia, pb, ib, out, &nout, AI_ROUTE - 1);   /* 0x411310 */
            }
        }
        if (nout >= AI_ROUTE - 2) break;
    }
    out[nout++] = in[n - 1];
    return nout;
}

/* 0x412420: the found chain, goal back to start (0x411850: a point wherever the direction or the road flag
 * changes), turned round, tidied by the passes above and the links' (0x411a20, route.c), and stored as the car's
 * route (0x411fb0). 0x412420 runs the passes on every chain of three cells or more */
static void route_build(const game *g, ai_car *a, const node *last)
{
    static rpt p[AI_ROUTE], q[AI_ROUTE];
    int n = 0, pdir = -1, proad = -1, plink = -1;
    const node *it = last;
    while (it->parent && n < AI_ROUTE - 1) {
        const node *up = it->parent;
        int dir;
        if (up->x > it->x) dir = up->z > it->z ? 1 : up->z >= it->z ? 6 : 4;
        else if (up->x >= it->x) dir = up->z > it->z ? 0 : 3;
        else dir = up->z > it->z ? 2 : up->z >= it->z ? 7 : 5;
        if (dir != pdir || it->road != proad || up->road != it->road || it->link != plink || it->link != up->link) {
            q[n].x = (float)it->x;
            q[n].z = (float)it->z;
            q[n++].flag = it->link ? 2.0f : it->road ? 1.0f : 0;
        }
        proad = it->road;
        plink = it->link;
        pdir = dir;
        it = up;
    }
    q[n].x = (float)it->x;
    q[n].z = (float)it->z;
    q[n++].flag = it->link ? 2.0f : it->road ? 1.0f : 0;
    for (int i = 0; i < n; i++) p[i] = q[n - 1 - i];
    if (last->parent && last->parent->parent) {
        n = tidy_open(g, p, n, q);
        n = tidy_roads(g, q, n, p);
        n = tidy_lanes(g, p, n, q);
        n = route_links_pass(g, q, n, p, AI_ROUTE);
    }
    for (int i = 0; i < n; i++) {
        a->route[i].x = p[i].x;
        a->route[i].z = p[i].z;
        a->route[i].road = p[i].flag == 1.0f;
        a->route[i].link = p[i].flag == 2.0f;
    }
    a->nnodes = n;
    a->node = 0;
}

/* 0x412a00: the start cell and the goal on the same road - the road's lane points between them (0x4116a0) are the
 * route (0x411fb0) and nothing is searched */
static int road_shortcut(const game *g, ai_car *a, float x, float z, float gx, float gz)
{
    static rpt out[AI_ROUTE];
    const rpt in[2] = { { x, z, 1.0f }, { gx, gz, 1.0f } };
    if (!route_shortcut(g, x, z, gx, gz)) return 0;
    int n = tidy_lanes(g, in, 2, out);
    for (int i = 0; i < n; i++) {
        a->route[i].x = out[i].x;
        a->route[i].z = out[i].z;
        a->route[i].road = out[i].flag == 1.0f;
        a->route[i].link = out[i].flag == 2.0f;
    }
    a->nnodes = n;
    a->node = 0;
    return 1;
}

static int round10(double v)
{
    /* 0x412e04: truncate, divide by ten, and go one cell up when the remainder is over five */
    int t = (int)v, q = t / 10, r = t % 10;
    return q * 10 + (r > 5 ? 10 : 0);
}

/* 0x412db0. Returns 0 when the car has its route, 1 when the search goes on next frame */
static int route_search(game *g, game_entity *e)
{
    ai_car *a = e->ai;
    struct ai_search *s = g->ai.search;
    const fsm_path *path = path_of(g, a);
    float gx = path->pts[a->point * 3], gz = path->pts[a->point * 3 + 2];
    node *cur;
    int count = 0, failed = 0;
    if (!s) return 0;
    if (!s->started) {
        if (road_shortcut(g, a, (float)round10(e->car.pos[0]), (float)round10(e->car.pos[2]), gx, gz)) return 0;
        search_reset(s);
        s->started = 1;
        a->searching = 1;
        cur = node_new(s, round10(e->car.pos[0]), round10(e->car.pos[2]), 0, NULL);
        int surf = msn_surface(g->msn, (float)cur->x, (float)cur->z);
        cur->road = surf >= 2 && surf <= 4;
        expand(g, s, cur);
        for (int i = 0; i < cur->count; i++) {
            node *n = cur->child[i];
            n->g = cur->step + cur->g;
            cost(g, a, n, cur);
            estimate(n, gx, gz);
            open_add(s, n);
            *visited_slot(s, n->key) = n;
        }
    }
    cur = open_pop(s);
    if (!cur) return 0;
    while (s->nopen > 0) {
        double ddx = (double)cur->x - gx, ddz = (double)cur->z - gz;
        if (ddx * ddx + ddz * ddz < 121.0 || count >= EXPAND_PER_FRAME) break;
        if (!expand(g, s, cur)) { failed = 1; break; }
        for (int i = 0; i < cur->count; i++) {
            node *n = cur->child[i], **slot;
            n->g = cur->step + cur->g;
            cost(g, a, n, cur);
            slot = visited_slot(s, n->key);
            if (*slot) {
                node *known = *slot;
                if (n->step + n->g < known->step + known->g) {
                    known->parent = cur;
                    improve(s, known, cur, 0);
                }
                cur->child[i] = known;
                node_free(s, n);
            } else {
                estimate(n, gx, gz);
                open_add(s, n);
                *slot = n;
            }
        }
        count++;
        cur = open_pop(s);
        if (!cur) return 0;
    }
    double ddx = (double)cur->x - gx, ddz = (double)cur->z - gz;
    if (ddx * ddx + ddz * ddz >= 121.0 && !failed && s->nopen > 0) return 1;
    route_build(g, a, cur);
    search_reset(s);
    a->searching = 0;
    return 0;
}

/* 0x40fdf0: give the search up */
static void search_drop(game *g, int ei)
{
    if (ei >= 0 && g->ent[ei].ai) g->ent[ei].ai->searching = 0;
    if (g->ai.search) search_reset(g->ai.search);
}

/* ---- behaviours 22 / 23: goto ---- */

static void goto_enter(game *g, int ei, int ti)
{
    /* 0x41d1c0 (0x40f6a0 takes the path up from its first point) */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    (void)ti;
    a->path = a->want_path;
    a->point = 0;
    a->npoints = HAS_PATH(a) ? path_of(g, a)->npoints : 0;
    a->node = 0;
    a->state = 2;
    a->complete = 0;
    e->car.direction = 1.0f;
    e->car.ebrake = 0;
    ai_selector(e, DYN_MODE_DRIVE);
}

static void goto_run(game *g, int ei, int ti)
{
    /* 0x41d4a0: one car searches at a time (0x409a30); while it has no route it rolls on at a quarter of its
     * cruising speed with the wheel straight */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    ai_world *w = &g->ai;
    (void)ti;
    a->hurt_time = -10.0f;                      /* 0x41d4c7 */
    if (!HAS_PATH(a) || a->npoints < 1) return;
    if (w->owner < 0 ? w->refused < 1 : w->owner == ei) {
        a->reached = 0;
        if (w->owner != ei) search_drop(g, -1);
        a->state = e->def->cls == 9 ? heli_route(g, ei, path_of(g, a)) : route_search(g, e);   /* 0x41d4ec (heli.c) */
        w->touched = 1;
        w->owner = a->state == 1 ? ei : -1;
    } else {
        w->refused = 1;
    }
    if (a->state) {
        ai_speed(g, e, a->cruise * 0.25f);
        e->car.steer = 0;
    } else {
        a->done = 0;
    }
}

static int goto_found(game *g, int ei, int ti) { (void)ti; return g->ent[ei].ai->state < 1; }             /* 0x41d5d0 */

static int goto_changed(game *g, int ei, int ti)
{
    /* 0x41d5f0 "termSrch": the path was driven to its end, or the script named another */
    const ai_car *a = g->ent[ei].ai;
    (void)ti;
    return a->complete || a->path != a->want_path;
}

/* 0x40f2d0: the cosine between a -> b and a -> p, 1 when either is too short to say */
static float past(float ax, float az, float bx, float bz, float px, float pz)
{
    float ux = bx - ax, uz = bz - az, vx = px - ax, vz = pz - az;
    float ul = ux * ux + uz * uz, vl = vx * vx + vz * vz;
    if (ul < 0.0001f || vl < 0.0001f) return 1.0f;
    return (ux * vx + uz * vz) / sqrtf(ul * vl);
}

/* 0x40f4d0: step along the route as its nodes go by, and along the script's path as its points are reached */
static void route_advance(const game *g, game_entity *e)
{
    ai_car *a = e->ai;
    float px = (float)e->car.pos[0], pz = (float)e->car.pos[2];
    if (a->done) return;
    for (;;) {
        const ai_node *n = &a->route[a->node];
        float dx = n->x - px, dz = n->z - pz;
        if (a->nnodes - a->node == 1) {
            if (dx * dx + dz * dz < 100.0f) a->done = a->reached = 1;
            break;
        }
        if (a->node == 0) {
            if (!(dx * dx + dz * dz < 725.0f)) break;
        } else {
            if (!(past(n->x, n->z, n[1].x, n[1].z, px, pz) > -0.1f)) break;
        }
        a->node++;
    }
    if (a->state == 1) return;
    const fsm_path *path = path_of(g, a);
    float dx = px - path->pts[a->point * 3], dz = pz - path->pts[a->point * 3 + 2];
    if (dx * dx + dz * dz < 1600.0f) {
        a->point++;
        a->reached = 1;
        if (a->point == a->npoints) {
            a->point = 0;
            a->complete = 1;
        }
    }
}

/* 0x40f6d0's sideways shift: five units to the left of the way the route runs at this node */
static void node_point(const ai_car *a, int i, int shift, float *x, float *z)
{
    const ai_node *n = &a->route[i];
    *x = n->x;
    *z = n->z;
    if (!shift) return;
    float dx, dz;
    if (i < 1) { dx = n[1].x - n->x; dz = n[1].z - n->z; }
    else { dx = n->x - n[-1].x; dz = n->z - n[-1].z; }
    float l2 = dx * dx + dz * dz, inv = l2 < 0.0001f ? 0.2f : 1.0f / sqrtf(l2);
    *x += inv * dz * -5.0f;
    *z += inv * dx * 5.0f;
}

/* 0x40f6d0: the heading to a point `look` units along the route from here */
static float route_heading(const game_entity *e, int shift, float look)
{
    const ai_car *a = e->ai;
    float px = (float)e->car.pos[0], pz = (float)e->car.pos[2], fx, fz;
    if (e->def->cls == 9) look = 24.0f;            /* 0x40f6e3 */
    node_point(a, a->node, shift && a->nnodes > 1, &fx, &fz);
    float dx = fx - px, dz = fz - pz, d2 = dx * dx + dz * dz;
    if (look * look < d2 || a->nnodes - a->node == 1) return atan2f(dx, dz);
    float left = look - sqrtf(d2);
    for (int i = a->node + 1; i < a->nnodes; i++) {
        float nx, nz;
        node_point(a, i, shift, &nx, &nz);
        float sx = nx - fx, sz = nz - fz, len = sqrtf(sx * sx + sz * sz);
        if (len > left) return atan2f(fx + sx / len * left - px, fz + sz / len * left - pz);
        left -= len;
        fx = nx;
        fz = nz;
    }
    return atan2f(a->route[a->node].x - e->pos[0], a->route[a->node].z - e->pos[2]);
}

static void goto_follow_run(game *g, int ei, int ti)
{
    /* 0x41d650: steer eleven units down the route; the script's speed, or the cruising speed while the wheel is
     * turned more than 0.45 */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    (void)ti;
    route_advance(g, e);
    ai_steer(g, e, route_heading(e, 0, 11.0f));
    e->car.direction = 1.0f;
    ai_selector(e, DYN_MODE_DRIVE);
    ai_speed(g, e, e->def->cls != 9 && fabsf(e->car.steer) > 0.45f ? a->cruise : a->speed);   /* 0x41d6aa: class 9 */
}

static int goto_follow_over(game *g, int ei, int ti)
{
    /* 0x41d6f0 "termFllw" */
    const ai_car *a = g->ent[ei].ai;
    (void)ti;
    return a->done || a->reached || a->nnodes <= a->node;
}

/* ---- behaviours 24 / 25 (evade) and 26 / 27 (race): goto with a weave ---- */

static int ai_rand(ai_world *w)
{
    w->rand_state = w->rand_state * 214013u + 2531011u;
    return (int)((w->rand_state >> 16) & 0x7fff);
}

static void weave_run(game *g, int ei, int ti, float far_lock, float near_lock, int race)
{
    /* 0x41d760 / 0x41d2e0: every two to five seconds the side swaps; while the target is within 90 units the car
     * runs five units to one side of its route, looks 22 units ahead instead of 11, and puts up with more lock
     * before it slows to its cruising speed. (0x409aa0, also asked, compares a product of positions with 6400
     * and so always says yes. Race further asks that the car was hit in the last 20 s - +0xa6f0, a time the port
     * does not keep yet and leaves at 0) */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    float now = (float)g->time, d2 = 1e30f;
    int near_target;
    route_advance(g, e);
    if (now > a->weave_until) {
        a->weave_until = (float)(ai_rand(&g->ai) & 3) + now + 2.0f;
        a->weave_side = !a->weave_side;
    }
    if (ti >= 0) {
        const game_entity *t = &g->ent[ti];
        d2 = 0;
        for (int i = 0; i < 3; i++) d2 += (t->pos[i] - e->pos[i]) * (t->pos[i] - e->pos[i]);
    }
    near_target = d2 < 8100.0f && (!race || 0.0f + 20.0f > now);
    ai_steer(g, e, route_heading(e, near_target ? a->weave_side : 0, near_target ? 22.0f : 11.0f));
    ai_speed(g, e, e->def->cls != 9 && fabsf(e->car.steer) > (near_target ? near_lock : far_lock) ? a->cruise : a->speed);   /* 0x41d8a2 / 0x41d43b: class 9 */
}

static void evade_run(game *g, int ei, int ti) { weave_run(g, ei, ti, 0.4f, 0.6f, 0); }
static void race_run(game *g, int ei, int ti) { weave_run(g, ei, ti, 0.5f, 0.6f, 1); }

static void race_enter(game *g, int ei, int ti)
{
    /* 0x41d240: as goto, but unless the path has just been finished it is taken up at its nearest point - or the
     * one after, while the car is already level with it (0x41d0a0) */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    int finished = a->complete;
    goto_enter(g, ei, ti);
    if (finished || !HAS_PATH(a) || a->npoints < 1) return;
    const fsm_path *path = path_of(g, a);
    float px = (float)e->car.pos[0], pz = (float)e->car.pos[2], least = 3.4028235e38f;
    int at = 0;
    for (int i = 0; i < a->npoints; i++) {
        float dx = px - path->pts[i * 3], dz = pz - path->pts[i * 3 + 2], d = dx * dx + dz * dz;
        if (d < least) { least = d; at = i; }
    }
    for (int first = at;;) {
        const float *p = path->pts + at * 3, *q = path->pts + (at < a->npoints - 1 ? at + 1 : 0) * 3;
        if (!(past(p[0], p[2], q[0], q[2], px, pz) > -0.1f)) break;
        if (++at >= a->npoints) at = 0;
        if (at == first) break;
    }
    a->point = at;
}

/* ---- behaviour 16: rolling backwards while in a forward gear (0x4183a0, 0x418460, 0x4184b0, 0x418400) ---- */

static int rolling_back(game *g, int ei, int ti)
{
    const game_entity *e = &g->ent[ei];
    const dyn_car *c = &e->car;
    (void)ti;
    if (!(c->direction > 0)) return 0;
    return (double)(c->vel[2] * e->fwd[2] + c->vel[0] * e->fwd[0] + c->vel[1] * e->fwd[1]) + 0.05 < 0;
}

static void reverse_enter(game *g, int ei, int ti)
{
    /* handbrake off and the wheel thrown to the other lock, as far as the tyres allow (0x474fb0) */
    game_entity *e = &g->ent[ei];
    dyn_world w;
    (void)ti;
    game_dyn_world(g, &w);
    e->car.ebrake = 0;
    float most = dyn_max_steer(&e->car, &w);
    e->car.steer = e->car.steer < 0 ? most : -most;
}

static void reverse_run(game *g, int ei, int ti)
{
    game_entity *e = &g->ent[ei];
    dyn_world w;
    (void)ti;
    game_dyn_world(g, &w);
    ai_stop(g, e);
    float most = dyn_max_steer(&e->car, &w);
    e->car.steer = e->car.steer > 0 ? most : -most;
}

static int reverse_over(game *g, int ei, int ti)
{
    /* "termRev" */
    if (!(g->ent[ei].car.direction > 0)) return 1;
    return !rolling_back(g, ei, ti);
}

/* ---- behaviour 18: no traction - back out and swing the nose round ---- */

static int no_traction(game *g, int ei, int ti)
{
    /* 0x4189c0: the largest throttle the tyres would take, kept for four frames; all four under 0.1 */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    dyn_world w;
    (void)ti;
    game_dyn_world(g, &w);
    a->traction[g->ai.frame & 3] = dyn_max_throttle(&e->car, &w, 1.0f);
    return a->traction[0] < 0.1f && a->traction[1] < 0.1f && a->traction[2] < 0.1f && a->traction[3] < 0.1f;
}

static void back_enter(game *g, int ei, int ti)
{
    /* 0x418500, with 0x417910: the wheel to 0.95 of what the tyres allow (the other way when going forwards),
     * brake above 5 or else make for the cruising speed, and the direction turned round */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    dyn_car *c = &e->car;
    dyn_world w;
    (void)ti;
    game_dyn_world(g, &w);
    c->ebrake = 0;
    a->back_steer = c->steer;
    a->back_height = msn_height(g->msn, e->pos[0], e->pos[2]);
    float most = dyn_max_steer(c, &w);
    if (c->direction < 0) c->steer = c->steer < 0 ? most * -0.95f : most * 0.95f;
    else c->steer = c->steer < 0 ? most * 0.95f : most * -0.95f;
    if (c->speed > 5.0f) ai_stop(g, e);
    else ai_speed(g, e, cruise_of(e));                                /* 0x417987: 0x409c90 (10 for class 9) */
    if (fabsf(c->direction - 1.0f) < 0.0001f) { c->direction = -1.0f; ai_selector(e, DYN_MODE_REVERSE); }
    else { c->direction = 1.0f; ai_selector(e, DYN_MODE_DRIVE); }
    a->back_until = (float)g->time + 4.0f;
    a->back_heading = heading_of(e);
}

static void back_run(game *g, int ei, int ti)
{
    /* 0x418660: straight back under full throttle to 8 units a second, then the wheel over at the cruising speed
     * until the car has swung 1.5 radians */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    dyn_car *c = &e->car;
    dyn_world w;
    (void)ti;
    game_dyn_world(g, &w);
    float along = c->vel[1] * e->fwd[1] + c->vel[2] * e->fwd[2] + c->vel[0] * e->fwd[0];
    if (!(fabsf(angle_diff(heading_of(e), a->back_heading)) < 1.5f)) {
        ai_stop(g, e);
    } else if (along > 0.1f) {
        ai_stop(g, e);
        c->steer = 0;
    } else if (!(along <= -8.0f)) {
        c->throttle = dyn_max_throttle(c, &w, 1.0f) * 0.9999f;      /* 0x40a4b0 */
        c->steer = 0;
    } else {
        c->steer = fabsf(dyn_max_steer(c, &w)) * (a->back_steer > 0 ? -0.95f : 0.95f);
        ai_speed(g, e, cruise_of(e));                                 /* 0x418830: 0x409c90 */
    }
}

static int back_over(game *g, int ei, int ti)
{
    /* 0x418850 "termBK": the ground is 3 units higher or lower than where it began, or the car has swung round
     * and all but stopped */
    const game_entity *e = &g->ent[ei];
    const ai_car *a = e->ai;
    (void)ti;
    if (fabsf(a->back_height - msn_height(g->msn, e->pos[0], e->pos[2])) > 3.0f) return 1;
    if (fabsf(angle_diff(heading_of(e), a->back_heading)) < 1.5f) return 0;
    return e->car.speed < 1.0f;
}

static int back_timeout(game *g, int ei, int ti) { (void)ti; return (float)g->time > g->ent[ei].ai->back_until; }   /* 0x418290 "clsnTime" */

static void back_leave(game *g, int ei, int ti)
{
    /* 0x418ad0: the four traction readings start again at 1, brake, and the direction turned back */
    game_entity *e = &g->ent[ei];
    (void)ti;
    for (int i = 0; i < 4; i++) e->ai->traction[i] = 1.0f;
    ai_stop(g, e);
    if (fabsf(e->car.direction - 1.0f) < 0.0001f) { e->car.direction = -1.0f; ai_selector(e, DYN_MODE_REVERSE); }
    else { e->car.direction = 1.0f; ai_selector(e, DYN_MODE_DRIVE); }
}

/* ---- seeing a collision coming: the look ahead (0x416a80) and what it calls ---- */

static float dot3f(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

/* 0x409c90: the speed for hard turns - the cruising speed, 10 for class 9 */
static float cruise_of(const game_entity *e) { return e->def->cls == 9 ? 10.0f : e->ai->cruise; }

/* 0x42e570 */
static int is_vehicle(const game_entity *e) { return msn_is_vehicle(e->def->cls); }

/* time to cover dist at speed (0x415080's tails) */
static float time_to(float dist, float speed) { return speed > -0.0001f && speed < 0.0001f ? 3.4028235e38f : dist / speed; }

/* 0x415080: the ground along the way. close == 0 (the look ahead): two points 2.5 to either side of the car, stepped
 * 2.5 at a time along where it is going (its nose x its direction, in x and z) from 2.5 to the larger of 20 and 1.5 x
 * speed; a hit where the left point lands in a blocked cell, where either side's ground rises more than 1.5 or falls
 * more than 1 from one step to the next, or where the two sides differ by more than 1.5. close == 1: one point at 2,
 * 4.5 and 7 units; a hit at a blocked cell (looked for only going forwards) or a step of more than 3.4 up or 3 down. *ttc gets the distance over the
 * speed (0 for a blocked cell when close), *dur 0.5 at most - neither on the blocked cell of the first kind */
static int terrain_ahead(const game *g, const float right[3], const float fwd[3], const float pos[3], float speed, float dir,
                         int close, float *dur, float *ttc)
{
    const msn_mission *m = g->msn;
    float fx = fwd[0] * dir, fz = fwd[2] * dir, dist;
    if (close) {
        float h0 = msn_height(m, pos[0], pos[2]), ox = fx * 2.0f, oz = fz * 2.0f;
        dist = 2.0f;
        do {
            float x = ox + pos[0], z = oz + pos[2];
            if (dir > 0 && msn_blocked(m, x, z)) { *ttc = 0; return 1; }
            float h = msn_height(m, x, z), d = h - h0;
            if (d < -3.0f || d > 3.4f) { *dur = dist < 0.5f ? dist : 0.5f; return 1; }
            oz += fz * 2.5f;
            ox += fx * 2.5f;
            dist += 2.5f;
            h0 = h;
        } while (dist <= 7.5f);
        return 0;
    }
    float lx = right[0] * -2.5f + pos[0], lz = right[2] * -2.5f + pos[2];
    float rx = right[0] * 2.5f + pos[0], rz = right[2] * 2.5f + pos[2];
    float hl = msn_height(m, lx, lz), hr = msn_height(m, rx, rz);
    float limit = speed * 1.5f;
    if (!(20.0f < limit)) limit = 20.0f;
    float sx = fx * 2.5f, sz = fz * 2.5f;
    lx += sx; lz += sz; rx += sx; rz += sz;
    dist = 2.5f;
    for (;;) {
        if (msn_blocked(m, lx, lz)) { *ttc = time_to(dist, speed); return 1; }
        float h = msn_height(m, lx, lz), d = h - hl;
        if (d < -1.0f || d > 1.5f) break;
        hl = h;
        h = msn_height(m, rx, rz);
        d = h - hr;
        if (d < -1.0f || d > 1.5f) break;
        hr = h;
        d = hl - hr;
        if (d < -1.5f || d > 1.5f) break;
        lx += sx; lz += sz; rx += sx; rz += sz;
        dist += 2.5f;
        if (!(dist <= limit)) return 0;
    }
    *ttc = time_to(dist, speed);
    *dur = dist < 0.5f ? dist : 0.5f;
    return 1;
}

/* 0x46a1d0 (as col.c has it): do two moving points come within reach of each other in the next `most` seconds? */
static int meet(const float ap[3], const float av[3], const float bp[3], const float bv[3], float reach, float most)
{
    float d[3], rv[3], l2 = 0, dot = 0;
    int still = 1;
    for (int i = 0; i < 3; i++) {
        if (!(av[i] * av[i] < 1e-8f) || !(bv[i] * bv[i] < 1e-8f)) still = 0;
        d[i] = bp[i] - ap[i];
        rv[i] = av[i] - bv[i];
        l2 += rv[i] * rv[i];
        dot += d[i] * rv[i];
    }
    if (still) return 0;
    float t = most;
    if (!(l2 < 0.0001f) && !(dot / l2 > most)) t = dot / l2;
    if (t > 0)
        for (int i = 0; i < 3; i++) d[i] -= t * rv[i];
    return reach * reach >= d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
}

/* 0x476df0 (as col.c has it, no padding): does a point moving at v from p enter the box within dt? */
static int point_enters(const float p[3], const float v[3], const float lo[3], const float hi[3], float dt)
{
    static const int order[3] = { 0, 2, 1 };
    float in = 0, out = 0;
    for (int k = 0; k < 3; k++) {
        int a = order[k];
        float t0, t1, i1, o1;
        if (v[a] > -0.0001f && v[a] < 0.0001f) {
            if (lo[a] > p[a] || hi[a] < p[a]) return 0;
            t0 = -1e30f;
            t1 = 1e30f;
        } else {
            t0 = (lo[a] - p[a]) / v[a];
            t1 = (hi[a] - p[a]) / v[a];
        }
        i1 = t1 < t0 ? t1 : t0;
        o1 = t1 < t0 ? t0 : t1;
        if (o1 < 0) return 0;
        if (k == 0) { in = i1; out = o1; continue; }
        if (i1 > in) in = i1;
        if (o1 < out) out = o1;
    }
    return !(out < in || out < 0 || dt < in || in < 0);
}

/* p and v as an object sees them (the inverse of its frame: 0x452910, 0x452740) */
static void into_frame(const float org[3], const float r[3], const float u[3], const float f[3], const float p[3], const float v[3],
                       float lp[3], float lv[3])
{
    float w[3] = { p[0] - org[0], p[1] - org[1], p[2] - org[2] };
    lp[0] = dot3f(w, r); lp[1] = dot3f(w, u); lp[2] = dot3f(w, f);
    lv[0] = dot3f(v, r); lv[1] = dot3f(v, u); lv[2] = dot3f(v, f);
}

/* an object's bounding sphere in the world (0x471b30) */
static void sphere_of(const game_entity *o, float c[3], float *radius)
{
    for (int k = 0; k < 3; k++)
        c[k] = o->pos[k] + o->right[k] * o->bound_centre[0] + o->up[k] * o->bound_centre[1] + o->fwd[k] * o->bound_centre[2];
    *radius = o->bound_radius;
}

/* the objects the original keeps collision records for (0x46b480), as col.c has them: cars, and structures of
 * classes 2, 3, 4, 7, 10, 11, 12 */
static int solid_car(const game_entity *o) { return o->has_car && o->solid; }
static int solid_building(const game_entity *o)
{
    uint32_t cls = o->def->cls;
    return o->solid && !o->has_car && (cls == 2 || cls == 3 || cls == 4 || cls == 7 || cls == 10 || cls == 11 || cls == 12);
}

/* 0x46b830 (as col.c's part_kind): a part's kind - its own flags', else its object's class's (0x46b480: 2, 7, 8, 10
 * boxes; 3, 11, 12 faces; 4 poles); none (0x1000) for class 55 parts, parts with flag bit 0, and parts without a model */
static uint32_t piece_kind(uint32_t cls, const scene_part *p)
{
    uint32_t k = p->flags & 0xf000;
    if (!k) {
        if (cls == 2 || cls == 7 || cls == 8 || cls == 10) k = 0x2000;
        else if (cls == 3 || cls == 11 || cls == 12) k = 0x3000;
        else if (cls == 4) k = 0x5000;
    }
    if (k == 0x1000 || p->cls == 55 || (p->flags & 1)) return 0x1000;
    return k;
}

/* 0x476610: a point moving at v from p for dt against an object's shape, by the object's record kind. 1, a car:
 * 0x4766b0, COLP's box (0x47a810) with no padding. 3, a structure: 0x476870 -> 0x4768c0 over its parts (and their
 * children): each part's sphere - round its SDF centre (+0x84), its radius (+0x90) x 0.75 for kind 0x5000 - grown by
 * `grow` against the point (0x46a1d0); then by the part's kind: 0x4000 / 0x5000 (poles, signs) are hit on the sphere
 * alone (and the box is tried as well, which can only find the same); 0x3000 (faces) goes through the faces
 * (0x479070) only when the caller asks for it and the part has them - both the drivers' callers (0x4158c0, 0x415690)
 * pass 0, so a 0x3000 part is tried as its box; 0x2000 and the rest: the part's box (+0x94) padded by `grow` on every
 * side (0x476df0's last argument), with the point's velocity less the part's (0 for a structure). 0x1000 parts are
 * passed over (their children are not). (Kind 2, always a hit, is not made by 0x46b480 for any class) */
static int point_hits(game *g, int oi, const float p[3], const float v[3], float dt, float grow)
{
    const game_entity *o = &g->ent[oi];
    float lp[3], lv[3];
    if (o->has_car) {
        into_frame(o->pos, o->right, o->up, o->fwd, p, v, lp, lv);
        return point_enters(lp, lv, o->car.box_lo, o->car.box_hi, dt);
    }
    static const float still[3] = { 0, 0, 0 };
    int parts = scene_object_models(g->scn, o->scene_id);
    for (int k = 0; k < parts; k++) {
        scene_part pt;
        float c[3], radius, lo[3], hi[3];
        if (scene_object_piece(g->scn, o->scene_id, k, &pt)) continue;
        uint32_t kind = piece_kind(o->def->cls, &pt);
        /* a class 81 part (a ground pad: every one in the retail SDFs has the parent "world") is loaded without a
         * parent and put on the ground list 0x5e3018 instead (0x493ed0 at 0x494004 / 0x49402a, 0x48e120): it is not
         * in the object's tree that 0x4768c0 walks */
        if (kind == 0x1000 || pt.cls == 81) continue;
        for (int i = 0; i < 3; i++) c[i] = pt.pos[i] + pt.r[i] * pt.centre[0] + pt.u[i] * pt.centre[1] + pt.f[i] * pt.centre[2];
        radius = kind == 0x5000 ? pt.radius * 0.75f : pt.radius;
        if (!meet(p, v, c, still, radius + grow, dt)) continue;
        if (kind == 0x4000 || kind == 0x5000) return 1;
        for (int i = 0; i < 3; i++) { lo[i] = pt.lo[i] - grow; hi[i] = pt.hi[i] + grow; }
        into_frame(pt.pos, pt.r, pt.u, pt.f, p, v, lp, lv);
        if (point_enters(lp, lv, lo, hi, dt)) return 1;
    }
    return 0;
}

/* 0x415da0: the cars near this one. Each car (class 1, or 8 too unless cars_only) whose reach overlaps this car's,
 * within 100 in x and z, one frame on (and, unless wide, within 60 degrees of where this car is going): when the
 * two come closest (clamped to 0 .. 3 s), is any of ten points of the other's plan (+-5, +-2.5 and 0 along it,
 * +-1.3 across) inside 2.5 x 1.3 of this car's middle? */
static int cars_ahead(game *g, int ei, const float P[3], const float V[3], int *hit, float *kind, float *dur, int wide, float *ttc, int cars_only)
{
    static const signed char plan[10][2] = { { 2, 1 }, { 2, -1 }, { 1, 1 }, { 1, -1 }, { 0, 1 }, { 0, -1 }, { -1, 1 }, { -1, -1 }, { -2, 1 }, { -2, -1 } };
    static const float none[3] = { 0, 0, 0 };
    const game_entity *e = &g->ent[ei];
    const ai_car *a = e->ai;
    float dt = g->ai.dt;
    for (int oi = 0; oi < g->nent; oi++) {
        const game_entity *o = &g->ent[oi];
        uint32_t cls = o->def->cls;
        if (oi == ei || !solid_car(o)) continue;
        if (cars_only ? cls != 1 : cls != 1 && cls != 8) continue;
        const float *olo = o->ai ? o->ai->reach_lo : none, *ohi = o->ai ? o->ai->reach_hi : none;
        if (a->reach_hi[0] < olo[0] || ohi[0] < a->reach_lo[0] || a->reach_hi[2] < olo[2] || ohi[2] < a->reach_lo[2]) continue;
        float hx = o->pos[0] - e->pos[0], hz = o->pos[2] - e->pos[2];
        if (!(sqrtf(hx * hx + hz * hz) < 100.0f)) continue;              /* 0x42e4c0 */
        float ov[3], osp, Po[3], r[3], rv[3], l2 = 0, t;
        motion_of(o, ov, &osp);
        for (int k = 0; k < 3; k++) Po[k] = dt * ov[k] + o->pos[k];
        if (!wide) {
            float d[3] = { Po[0] - P[0], Po[1] - P[1], Po[2] - P[2] }, dot = dot3f(V, d);
            if (dot < 0) continue;
            if (dot * dot < dot3f(V, V) * dot3f(d, d) * 0.25f) continue;
        }
        for (int k = 0; k < 3; k++) {
            r[k] = P[k] - Po[k];
            rv[k] = ov[k] - V[k];
            l2 += rv[k] * rv[k];
        }
        t = fabsf(l2) < 0.01f ? 1e7f : dot3f(rv, r) / l2;
        *ttc = t;
        if (t < 0) t = 0;
        else if (t > 3.0f) t = 3.0f;
        /* this car then: its own turn and height, where the look ahead put it plus its velocity x t */
        float me[3] = { V[0] * t + P[0], e->pos[1], V[2] * t + P[2] };
        for (int k = 0; k < 10; k++) {
            float pt[3], lp[3], lv[3];
            for (int i = 0; i < 3; i++)
                pt[i] = o->right[i] * (plan[k][1] * 1.3f) + o->fwd[i] * (plan[k][0] * 2.5f) + (ov[i] * t + Po[i]);
            into_frame(me, e->right, e->up, e->fwd, pt, none, lp, lv);
            if (fabsf(lp[2]) < 2.5f && fabsf(lp[0]) < 1.3f) {
                *kind = 1.0f;
                *dur = osp >= 5.0f ? 0.3f : t < 0.5f ? t : 0.5f;
                *hit = oi;
                return 1;
            }
        }
    }
    return 0;
}

/* 0x4158c0: the buildings in front: this car's point p swept along w for one frame (w: 50 units of its nose a frame)
 * against each building whose reach overlaps this car's: its sphere grown by 3 first, then its shape (0x476610).
 * (Classes 11 and 12 get a test of their facing too; neither is solid in the port) */
static int buildings_ahead(game *g, int ei, float *kind, float *dur, int *hit, const float p[3], const float w[3], float *ttc)
{
    static const float still[3] = { 0, 0, 0 };
    const game_entity *e = &g->ent[ei];
    const ai_car *a = e->ai;
    float dt = g->ai.dt;
    for (int oi = 0; oi < g->nent; oi++) {
        const game_entity *o = &g->ent[oi];
        if (!solid_building(o) || o->def->cls == 4) continue;      /* 0x42e570, class 4 */
        float c[3], radius;
        sphere_of(o, c, &radius);
        /* 0x469f30: this car's reach against the object's (its sphere, which does not move) */
        if (c[0] + radius < a->reach_lo[0] || c[0] - radius > a->reach_hi[0] || a->reach_lo[2] > c[2] + radius || c[2] - radius > a->reach_hi[2]) continue;
        if (!meet(c, still, p, w, radius + 3.0f, dt)) continue;
        /* a class 11 object only when it does not face the way the car does (noses' dot <= 0.8), class 12 only when
         * it lies across the car's way (|dot| <= 0.9) */
        float facing = dot3f(o->fwd, e->fwd);
        if (o->def->cls == 11 && facing > 0.8f) continue;
        if (o->def->cls == 12 && fabsf(facing) > 0.9f) continue;
        if (!point_hits(g, oi, p, w, dt, 3.0f)) continue;
        *hit = oi;
        *kind = 1.0f;
        /* when the car as it is now comes closest to the object */
        float mv[3], msp, dp[3], dv[3];
        motion_of(e, mv, &msp);
        for (int k = 0; k < 3; k++) {
            dp[k] = e->pos[k] - o->pos[k];
            dv[k] = 0 - mv[k];
        }
        float l2 = dot3f(dv, dv);
        *ttc = fabsf(l2) < 0.01f ? 1e7f : dot3f(dv, dp) / l2;
        *dur = 1.25f;
        return 1;
    }
    *kind = 0;
    return 0;
}

/* 0x416a80: would the car hit something if it drove on with these controls? Its dynamics core is run one frame on
 * (0x473590); then the ground along its way (unless cars_only), the cars (0x415da0) and the buildings ahead. On a
 * hit: *hit is what (-1 the ground), *ttc when, *dur how long to keep clear of it, *kind 1 for a car or a building.
 * wide: look at cars all round, not only those ahead */
static int predict(game *g, int ei, float steer, float thr, int *hit, float *kind, float *dur, int cars_only, int wide, float *ttc)
{
    game_entity *e = &g->ent[ei];
    dyn_world w;
    dyn_car p = e->car;
    game_dyn_world(g, &w);
    p.steer = steer;
    p.throttle = thr;
    dyn_predict(&p, &w, g->ai.dt);
    float P[3] = { (float)p.pos[0], (float)p.pos[1], (float)p.pos[2] }, *V = p.vel;
    if (!cars_only && terrain_ahead(g, p.right, p.fwd, P, sqrtf(dot3f(V, V)), e->car.direction, 0, dur, ttc)) {
        *hit = -1;
        return 1;
    }
    if (cars_ahead(g, ei, P, V, hit, kind, dur, wide, ttc, cars_only)) return 1;
    if (!cars_only) {
        /* from 0.3 below the predicted place along the predicted up row (0x416c25: the matrix 0x473590 hands back at
         * local +0x60, its second row at +0x6c, x -0.3, plus the position): the nose laid on the ground there
         * (n x (f x n)), 50 units a frame */
        float q[3], n[3], f[3] = { p.fwd[0], p.fwd[1], p.fwd[2] }, b[3], c[3], sweep[3];
        for (int k = 0; k < 3; k++) q[k] = p.up[k] * -0.3f + P[k];
        msn_normal(g->msn, q[0], q[2], n);
        b[0] = -(n[1] * f[2] - n[2] * f[1]);
        b[1] = -(n[2] * f[0] - n[0] * f[2]);
        b[2] = -(n[0] * f[1] - n[1] * f[0]);
        c[0] = n[1] * b[2] - n[2] * b[1];
        c[1] = n[2] * b[0] - n[0] * b[2];
        c[2] = n[0] * b[1] - n[1] * b[0];
        float inv = g->ai.dt > 0.0001f ? 1.0f / g->ai.dt : 1e30f;
        if (inv > 10000.0f) inv = 10000.0f;
        float k50 = inv * 50.0f * e->car.direction;
        for (int k = 0; k < 3; k++) sweep[k] = c[k] * k50;
        if (buildings_ahead(g, ei, kind, dur, hit, q, sweep, ttc)) return 1;
    }
    /* then, now and again - more often the better the driver - the projectiles in the air (0x4163d0: the weapon
     * table at 0x5e1a40). Not rebuilt: proj.c's projectiles are not looked at; only the random number is drawn */
    (void)(ai_rand(&g->ai) % 1000);
    *kind = 0;
    *dur = 0.5f;
    return 0;
}

/* ---- behaviour 17: a collision coming ---- */

static int avoid_soon(game *g, int ei, int ti)
{
    /* 0x418df0 (follow, 29): a hit coming with something other than the target */
    ai_car *a = g->ent[ei].ai;
    dyn_car *c = &g->ent[ei].car;
    if (!a->avoid) return 0;
    int r = predict(g, ei, c->steer, c->throttle, &a->hit, &a->hit_kind, &a->back_until, 0, 1, &a->ttc);
    return r && a->hit != ti;
}

static int avoid_soon_any(game *g, int ei, int ti)
{
    /* 0x418e70 (evade's search, 28) */
    ai_car *a = g->ent[ei].ai;
    dyn_car *c = &g->ent[ei].car;
    float kind;
    (void)ti;
    if (!a->avoid) return 0;
    return predict(g, ei, c->steer, c->throttle, &a->hit, &kind, &a->back_until, 0, 1, &a->ttc);
}

static int avoid_soon_route(game *g, int ei, int ti)
{
    /* 0x418ee0 (goto, race, evade's run): the look ahead with wide 0 (only the cars within 60 degrees ahead) and
     * cars_only set - the ground and the buildings are not looked at - when the car was not hurt in the last second
     * and is on a link (route node +0xbc), on a road (vehicle +0x45c: surfaces 2 - 4, 7; jump table 0x419050), or on
     * surface 6 heading within a radian of its route's leg. The flag is 0x416a80's seventh argument (cars_only,
     * pushed at 0x418ff4), and its eighth (wide) is the constant 0 pushed at 0x418fec */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    dyn_car *c = &e->car;
    float now = (float)g->time, kind;
    int cars_only = 0;
    (void)ti;
    if (!a->avoid) return 0;
    if (!(now < a->hurt_time + 1.0f)) {
        if (a->route[a->node].link) cars_only = 1;
        else switch (c->surface) {
        case 2: case 3: case 4: case 7: cars_only = 1; break;
        case 6:
            if (a->node > 0) {
                const ai_node *n = &a->route[a->node];
                cars_only = fabsf(angle_diff(heading_of(e), atan2f(n->x - n[-1].x, n->z - n[-1].z))) < 1.0f;
            }
            break;
        default: break;
        }
    }
    int r = predict(g, ei, c->steer, c->throttle, &a->hit, &kind, &a->back_until, cars_only, 0, &a->ttc);
    /* about to hit a car: one time in four, its horn (0x419027: 0x476440(car, 0), sfx.c's vehicle event 3, which
     * plays nothing yet: the horn table 0x4ddd6c is not read) */
    if (r && a->hit >= 0 && is_vehicle(&g->ent[a->hit]) && ai_rand(&g->ai) % 4 == 0) sfx_event(g, SFX_HORN, ei);
    return r;
}

/* 0x40a410: open the throttle by the driver's skill towards what the tyres take */
static void ai_push_on(game *g, game_entity *e)
{
    dyn_world w;
    game_dyn_world(g, &w);
    float s = e->ai->throttle_skill, thr = e->car.throttle;
    float want = (dyn_max_throttle(&e->car, &w, 1.0f) - thr) * s + thr, cap = s * 0.25f + 0.75f;
    e->car.throttle = cap < want ? cap : want;
}

/* 0x42e500: which eighth of a turn `to` lies from `from` - 0 straight on, 1 the next on the positive side .. 7 */
static int octant(float from, float to)
{
    float d = to - from;
    if (to < from) d += TAU_F;
    d = d > 5.89048624f ? d - 5.89048624f : d + 0.39269909f;
    return (int)floorf(d * 1.27323954f);
}

/* the part of 0x419070 / 0x419210 for a hit less than a second off: the wheel thrown to the other lock, and against a
 * car: the throttle opened, after the cruising speed when the car is ahead (or, over 35, just that speed) */
static void avoid_swerve(game *g, int ei)
{
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    dyn_car *c = &e->car;
    dyn_world w;
    game_dyn_world(g, &w);
    float most = dyn_max_steer(c, &w) * 0.9999f;          /* 0x40a390 / 0x40a3c0 */
    c->steer = c->steer < 0 ? most : -most;
    if (a->hit < 0 || g->ent[a->hit].def->cls != 1) return;
    if (c->speed >= 10.0f) {
        if (c->speed > 35.0f) { ai_speed(g, e, cruise_of(e)); return; }
        const game_entity *t = &g->ent[a->hit];
        int o = octant(heading_of(e), atan2f(t->pos[0] - e->pos[0], t->pos[2] - e->pos[2]));   /* 0x42e4a0 */
        if (o >= 0 && (o <= 1 || o == 7)) ai_speed(g, e, cruise_of(e));
    }
    ai_push_on(g, e);
}

/* 0x416ef0: try other controls on the look ahead and keep the first that hits nothing. With the wheel straight
 * (|steer| < 0.05, local +0x40): quarters of lock alternately left and right. Otherwise, against a moving car that is
 * not going the same way: the throttle first (0 up in fifths, then braking), the wheel where it is; else a speed
 * between the present and the cruising one. Then the wheel in quarters from where it is, first to the side it is
 * already turned (still within the last avoidance) or the other side (a new one), then the rest; failing all, full
 * lock to the first side. *dur: how long to keep at it, from the best of the tries that hit */
static void avoid_pick(game *g, int ei, int hit, float *dur_out, int cars_only, int wide)
{
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    dyn_car *c = &e->car;
    dyn_world w;
    game_dyn_world(g, &w);
    float steer0 = c->steer, best = 3.4028235e38f, best_steer = steer0, best_dur = 0.5f, thr = c->throttle;
    float most = dyn_max_steer(c, &w), vel[3], speed, now = (float)g->time;
    /* score (local +0x14) and d (local +0x20) are not set by the original before the first try, and a try that hits a
     * blocked cell leaves d as it was (0x415080 writes no duration then): the port starts both at 0 (ASSUMPTIONS.md) */
    float score = 0, d = 0, ttc = 0, s, t;
    int h = -1, same, side;
    motion_of(e, vel, &speed);
    if (hit >= 0 && is_vehicle(&g->ent[hit])) same = (double)dot3f(g->ent[hit].fwd, e->fwd) > 0.7;
    else same = speed > 15.0f;
    side = now < a->back_until ? steer0 > 0 : steer0 < 0;
#define TRY(st, th) predict(g, ei, (st), (th), &h, &score, &d, cars_only, wide, &ttc)
#define TAKE(st, th) do { c->steer = (st); c->throttle = (th); *dur_out = best_dur; return; } while (0)
    if (fabs((double)steer0) < 0.05) {
        /* the wheel (all but) straight: a speed just under the present, then a quarter of lock either way, a half
         * either way .. - the first that hits nothing, else the one with the longest duration (score 100 - the try's
         * duration output, lowest or equal wins: 0x417060 / 0x4170d0 subtract local +0x20, the look ahead's *dur) */
        ai_speed(g, e, c->speed * 0.9f + cruise_of(e) * 0.1f);
        float thr0 = c->throttle;
        for (s = 0.25f; s <= most; s += 0.25f) {
            int r = TRY(s, thr0);
            score = 100.0f - d;
            if (!r) TAKE(s, thr0);
            if (!(best < score)) { best = score; best_steer = s; best_dur = d; }
            r = TRY(-s, thr0);
            score = 100.0f - d;
            if (!r) TAKE(-s, thr0);
            if (!(best < score)) { best = score; best_steer = -s; best_dur = d; }
        }
        *dur_out = best_dur;
        c->steer = best_steer;
        return;
    }
    float hs = 0, hv[3];
    if (hit >= 0 && is_vehicle(&g->ent[hit])) motion_of(&g->ent[hit], hv, &hs);
    float full = dyn_max_throttle(c, &w, 1.0f);
    if (hs > 2.0f && !same) {
        float top = side ? 1.0f : full;
        if (side || !(full < 0)) {
            for (t = 0;;) {
                if (!TRY(steer0, t)) TAKE(steer0, t);
                if (best > score) { best = score; thr = t; best_dur = d; }
                t += 0.2f;
                if (!(t <= top)) break;
            }
        }
        float brake = dyn_max_throttle(c, &w, -1.0f);
        if (!(brake > -0.2f)) {
            for (t = -0.2f;;) {
                if (!TRY(steer0, t)) TAKE(steer0, t);
                if (best > score) { best = score; thr = t; best_dur = d; }
                t -= 0.2f;
                if (!(t >= brake)) break;
            }
        }
    } else {
        float v = cruise_of(e);
        ai_speed(g, e, v < c->speed ? c->speed * 0.9f + v * 0.1f : c->speed * 0.1f + v * 0.9f);
        thr = c->throttle;
    }
    for (int pass = 0; pass < 2; pass++) {
        int up = side ? pass == 0 : pass == 1;
        if (up) {
            for (s = steer0 + 0.25f; s <= most; s += 0.25f) {
                if (!TRY(s, thr)) TAKE(s, thr);
                if (!(best < score)) { best = score; best_dur = d; }
            }
        } else {
            for (s = steer0 - 0.25f; s >= -most; s -= 0.25f) {
                if (!TRY(s, thr)) TAKE(s, thr);
                if (!(best < score)) { best = score; best_dur = d; }
            }
        }
    }
    TAKE(side ? most : -most, thr);
#undef TRY
#undef TAKE
}

static void avoid_enter(game *g, int ei, int ti)
{
    /* 0x419070: forwards, in drive, handbrake off; a hit under a second off: swerve, and keep at it 0.5 s plus up to
     * 2 s for a poor driver; otherwise pick other controls (0x416ef0) for as long as it says plus the same */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    dyn_car *c = &e->car;
    float now = (float)g->time;
    (void)ti;
    c->ebrake = 0;
    ai_selector(e, DYN_MODE_DRIVE);
    c->direction = 1.0f;
    if (a->ttc < 1.0f) {
        avoid_swerve(g, ei);
        a->back_until = (1.0f - a->steer_skill) * 2.0f + now + 0.5f;
    } else {
        avoid_pick(g, ei, a->hit, &a->back_until, 0, 1);
        a->back_until = (1.0f - a->steer_skill) * 2.0f + now + a->back_until;
    }
    a->avoid_wait = 1;
    a->avoid_speed = c->speed;
    a->avoid_since = now;
}

static void avoid_run(game *g, int ei, int ti)
{
    /* 0x419210: a frame after choosing, look again with the controls as they are: clear - the wheel straight at the
     * script's speed; still a hit - choose again as on entry (then make for the cruising speed) */
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    dyn_car *c = &e->car;
    float now = (float)g->time, kind = 0, dur = 0;
    (void)ti;
    if (a->avoid_wait) { a->avoid_wait = 0; return; }
    if (!predict(g, ei, c->steer, c->throttle, &a->hit, &kind, &dur, 0, 1, &a->ttc)) {
        c->steer = 0;                                       /* 0x40a3f0 */
        ai_speed(g, e, a->speed);
        return;
    }
    if (a->ttc < 1.0f) {
        avoid_swerve(g, ei);
        a->back_until = (1.0f - a->steer_skill) * 2.0f + now + 0.5f;
        a->avoid_wait = 1;
        return;
    }
    avoid_pick(g, ei, a->hit, &dur, 0, 1);
    a->back_until = (1.0f - a->steer_skill) * 2.0f + now + dur;
    a->avoid_wait = 0;
    ai_speed(g, e, cruise_of(e));
}

static void avoid_leave(game *g, int ei, int ti)
{
    /* 0x419410: kept at it more than 3 s - the route is given up as done, so goto searches again */
    ai_car *a = g->ent[ei].ai;
    (void)ti;
    if (a->avoid_since + 3.0f < (float)g->time) a->done = 1;
}

/* 0x415690: blocked straight ahead - the ground within 7 units along the way (0x415080, close), or a point 7 units
 * along it crossing anything solid in one frame (its sphere first, then its shape) */
static int stuck_ahead(game *g, int ei)
{
    game_entity *e = &g->ent[ei];
    dyn_car *c = &e->car;
    float dt = g->ai.dt, inv = dt > 0.0001f ? 1.0f / dt : 1e30f, k = c->direction * 7.0f * inv, dur;
    float v[3] = { e->fwd[0] * k, e->fwd[1] * k, e->fwd[2] * k }, P[3] = { e->pos[0], e->pos[1], e->pos[2] };
    if (terrain_ahead(g, e->right, e->fwd, P, c->speed, c->direction, 1, &dur, &e->ai->ttc)) return 1;
    for (int oi = 0; oi < g->nent; oi++) {
        const game_entity *o = &g->ent[oi];
        float centre[3], radius, ov[3] = { 0, 0, 0 }, osp;
        if (oi == ei || !(solid_car(o) || solid_building(o))) continue;
        sphere_of(o, centre, &radius);
        if (o->has_car) motion_of(o, ov, &osp);
        if (!meet(centre, ov, P, v, radius + 3.0f, dt)) continue;
        if (point_hits(g, oi, P, v, dt, 0)) return 1;
    }
    return 0;
}

/* aiclear2: one object of the collision lists against 0x413570's line - its bounding sphere (0x471b30) + grow
 * against the point p moving at v for dt (0x46a1d0), then its shape (0x476610) grown by grow, faces off. -1: the
 * object is not on the lists (not solid, not a car nor a class 0x46b480 gives a kind) */
int ai_line_object(game *g, int oi, const float p[3], const float v[3], float dt, float grow)
{
    const game_entity *o = &g->ent[oi];
    float centre[3], radius, ov[3] = { 0, 0, 0 }, osp;
    if (!(solid_car(o) || solid_building(o))) return -1;
    sphere_of(o, centre, &radius);
    if (o->has_car) motion_of(o, ov, &osp);
    if (!meet(p, v, centre, ov, radius + grow, dt)) return 0;
    return point_hits(g, oi, p, v, dt, grow);
}

static int avoid_stuck(game *g, int ei, int ti)
{
    /* 0x418a50: 17 -> 18 when rolling backwards in a forward direction, or blocked */
    const game_entity *e = &g->ent[ei];
    const dyn_car *c = &e->car;
    (void)ti;
    if (e->def->cls == 9) return 0;
    if (c->direction > 0 && (double)(c->vel[1] * e->fwd[1] + c->vel[2] * e->fwd[2] + c->vel[0] * e->fwd[0]) + 0.05 < 0) return 1;
    return stuck_ahead(g, ei);
}

/* ---- behaviour 19: backing out is blocked as well ---- */

static int back_blocked(game *g, int ei, int ti)
{
    /* 0x418b60: the ground within 7 units along the way stops it (0x415080, close), and 5 units in front of the nose
     * the ground is not 0.1 higher than here */
    const game_entity *e = &g->ent[ei];
    float P[3] = { e->pos[0], e->pos[1], e->pos[2] }, dur, ttc;
    (void)ti;
    if (!terrain_ahead(g, e->right, e->fwd, P, e->car.speed, e->car.direction, 1, &dur, &ttc)) return 0;
    float h0 = msn_height(g->msn, P[0], P[2]), fx = e->fwd[0] * 5.0f, fz = e->fwd[2] * 5.0f, ox = fx, oz = fz, dist = 5.0f;
    do {
        float h = msn_height(g->msn, ox + P[0], oz + P[2]);
        if (h - h0 < 0.1f) return 1;
        oz += fz;
        ox += fx;
        dist += 5.0f;
        h0 = h;
    } while (dist <= 5.1f);
    return 0;
}

/* the direction turned round, and the selector with it (0x418ce0, 0x418d80) */
static void turn_round(game_entity *e)
{
    float d = e->car.direction - 1.0f;
    if (d > -0.0001f && d < 0.0001f) { e->car.direction = -1.0f; ai_selector(e, DYN_MODE_REVERSE); }
    else { e->car.direction = 1.0f; ai_selector(e, DYN_MODE_DRIVE); }
}

static void unstick_enter(game *g, int ei, int ti)
{
    /* 0x418ce0: the other way, the wheel straight, for 1.5 s */
    game_entity *e = &g->ent[ei];
    (void)ti;
    turn_round(e);
    e->car.steer = 0;
    e->ai->back_until = (float)g->time + 1.5f;
}

static void unstick_run(game *g, int ei, int ti)
{
    /* 0x418d70 -> 0x40a4b0: full throttle, as much as the tyres take */
    game_entity *e = &g->ent[ei];
    dyn_world w;
    (void)ti;
    game_dyn_world(g, &w);
    e->car.throttle = dyn_max_throttle(&e->car, &w, 1.0f) * 0.9999f;
}

static void unstick_leave(game *g, int ei, int ti) { (void)ti; turn_round(&g->ent[ei]); }   /* 0x418d80 */

/* ---- the behaviour table (0x4a9400) and its dispatcher (0x40cc10) ---- */

typedef void (*act_fn)(game *g, int ent, int target);
typedef int (*test_fn)(game *g, int ent, int target);
typedef struct {
    act_fn  run, enter, leave;
    int     npush;
    struct { test_fn test; int to; } push[8];
    int     npop;
    test_fn pop[4];
} behaviour;

/* the rows not listed do nothing. The pushes that sit on every driving row: 16 (rolling backwards), 17 (a collision
 * coming) and 18 (no traction: back out); 17 pushes 18 and 18 pushes 19 (rows 16 - 19 re-read against 0x4183a0 -
 * 0x418d80 for routes2) */
static const behaviour table[AI_BEHAVIOURS] = {
    /* combat (ai_combat.c): row 6 is what attack runs; 7, 20, 21, 28, 29 are what it pushes */
    [6] = { aic_attack_run, aic_attack_enter, NULL, 7, { { aic_too_many, 28 }, { aic_jammed, 29 }, { aic_far, 20 }, { rolling_back, 16 },
            { avoid_soon_any, 17 }, { no_traction, 18 }, { aic_slide_test, 7 } }, 3, { aic_rammed, aic_time_up, aic_term_rw } },
    [7] = { aic_slide_run, aic_slide_enter, NULL, 0, { { NULL, 0 } }, 1, { back_timeout } },
    [20] = { goto_run, aic_far_enter, NULL, 4, { { goto_found, 21 }, { rolling_back, 16 }, { avoid_soon_route, 17 }, { no_traction, 18 } }, 2, { aic_term_tf, goto_changed } },
    [21] = { goto_follow_run, NULL, NULL, 4, { { aic_jammed, 29 }, { rolling_back, 16 }, { avoid_soon_route, 17 }, { no_traction, 18 } }, 2, { aic_term_tf, goto_follow_over } },
    [28] = { aic_ondeck_run, aic_ondeck_enter, aic_ondeck_leave, 3, { { rolling_back, 16 }, { avoid_soon_any, 17 }, { no_traction, 18 } }, 1, { aic_ondeck_over } },
    [29] = { aic_jam_run, NULL, NULL, 3, { { rolling_back, 16 }, { avoid_soon, 17 }, { no_traction, 18 } }, 1, { aic_term_jam } },
    [16] = { reverse_run, reverse_enter, NULL, 0, { { NULL, 0 } }, 1, { reverse_over } },
    [17] = { avoid_run, avoid_enter, avoid_leave, 1, { { avoid_stuck, 18 } }, 1, { back_timeout } },
    [18] = { back_run, back_enter, back_leave, 1, { { back_blocked, 19 } }, 2, { back_over, back_timeout } },
    [19] = { unstick_run, unstick_enter, unstick_leave, 0, { { NULL, 0 } }, 1, { back_timeout } },
    [22] = { goto_run, goto_enter, NULL, 4, { { goto_found, 23 }, { rolling_back, 16 }, { avoid_soon_route, 17 }, { no_traction, 18 } }, 1, { goto_changed } },
    [23] = { goto_follow_run, forward_enter, NULL, 3, { { rolling_back, 16 }, { avoid_soon_route, 17 }, { no_traction, 18 } }, 2, { goto_follow_over, goto_changed } },
    [24] = { goto_run, goto_enter, NULL, 4, { { goto_found, 25 }, { rolling_back, 16 }, { avoid_soon_any, 17 }, { no_traction, 18 } }, 1, { goto_changed } },
    [25] = { evade_run, forward_enter, NULL, 3, { { rolling_back, 16 }, { avoid_soon_route, 17 }, { no_traction, 18 } }, 2, { goto_follow_over, goto_changed } },
    [26] = { goto_run, race_enter, NULL, 4, { { goto_found, 27 }, { rolling_back, 16 }, { avoid_soon_route, 17 }, { no_traction, 18 } }, 1, { goto_changed } },
    [27] = { race_run, forward_enter, NULL, 3, { { rolling_back, 16 }, { avoid_soon_route, 17 }, { no_traction, 18 } }, 2, { goto_follow_over, goto_changed } },
    [30] = { follow_run, forward_enter, NULL, 3, { { rolling_back, 16 }, { avoid_soon, 17 }, { no_traction, 18 } }, 0, { NULL } },
    [31] = { sit_run, NULL, NULL, 0, { { NULL, 0 } }, 0, { NULL } },
    [32] = { sit_run, NULL, NULL, 0, { { NULL, 0 } }, 0, { NULL } },
    [33] = { sit_run, hide_enter, hide_leave, 0, { { NULL, 0 } }, 0, { NULL } },
};

static int combat(int b) { return b >= 0 && b <= 15 && b != 7; }   /* the classes of 0x40d030's byte table */

/* a row's enter, counted for the harness */
static void enter_row(game *g, int ei, int ti, int idx)
{
    g->ent[ei].ai->entered[idx]++;
    if (table[idx].enter) table[idx].enter(g, ei, ti);
}

void ai_order(game *g, int ei, int ti, int want)
{
    game_entity *e = &g->ent[ei];
    ai_car *a = e->ai;
    int restart, idx;
    if (!a || !e->has_car || want < 0 || want >= AI_BEHAVIOURS) return;
    /* a combat behaviour runs the row 0x40cc00 picks: always 6 */
    if (!table[combat(want) ? AIC_ATTACK_ROW : want].run) return;
    if (combat(want) && ti < 0) { ai_stop(g, e); return; }   /* the port: attack with no target brakes */
    if (a->depth == -1) restart = 1;
    else if (combat(want)) restart = !combat(a->stack[0]);
    else if (combat(a->stack[0])) restart = 1;
    else restart = want != a->stack[0];
    if (!restart && a->target == ti) {
        /* carry on: leave every behaviour whose ending condition has come true */
        for (;;) {
            const behaviour *b;
            int k;
            idx = a->stack[a->depth];
            b = &table[idx];
            for (k = 0; k < b->npop; k++)
                if (b->pop[k](g, ei, ti)) break;
            if (k == b->npop) break;
            if (b->leave) b->leave(g, ei, ti);
            if (a->depth > 0) {
                a->depth--;
            } else {
                idx = combat(a->stack[0]) ? AIC_ATTACK_ROW : want;
                a->stack[0] = idx;
                enter_row(g, ei, ti, idx);
                break;
            }
        }
    } else {
        a->target = ti;
        idx = combat(want) ? AIC_ATTACK_ROW : want;
        a->depth = 0;
        a->stack[0] = idx;
        enter_row(g, ei, ti, idx);
    }
    table[idx].run(g, ei, ti);
    /* then whatever wants to go on top */
    for (;;) {
        const behaviour *b = &table[idx];
        int k;
        for (k = 0; k < b->npush; k++)
            if (b->push[k].test(g, ei, ti)) break;
        if (k == b->npush) break;
        if (a->depth >= AI_STACK - 1) break;        /* "Ptable stack overflow" */
        idx = b->push[k].to;
        a->stack[++a->depth] = idx;
        enter_row(g, ei, ti, idx);
        table[idx].run(g, ei, ti);
    }
    /* 0x40f410: firing - at the leader when following with the fire flag, else at the target */
    if (ti == ei) return;
    if (want == AI_FOLLOW) { if (a->fire && a->leader >= 0 && a->leader != ei) aic_fire(g, ei, a->leader); }
    else if (ti >= 0) aic_fire(g, ei, ti);
}

/* ---- the helpers ai_combat.c shares (ai_combat.h) ---- */

void  aic_speed(game *g, game_entity *e, float speed) { ai_speed(g, e, speed); }
void  aic_steer(game *g, game_entity *e, float heading) { ai_steer(g, e, heading); }
void  aic_stop(game *g, game_entity *e) { ai_stop(g, e); }
float aic_heading(const game_entity *e) { return heading_of(e); }
float aic_angle_diff(float a, float b) { return angle_diff(a, b); }
void  aic_motion(const game_entity *e, float vel[3], float *speed) { motion_of(e, vel, speed); }
int   aic_rand(game *g) { return ai_rand(&g->ai); }
int   aic_road_of(const game *g, float x, float z) { int i = 0; return road_nearest(g, x, z, &i); }

void ai_frame_begin(game *g)
{
    /* 0x409020, for every car in the drivers' lists (0x408510: vehicles, not class 8): from where it is to 50 frames'
     * worth of a unit a frame along its nose laid on the ground (n x (f x n)) x its direction - 50 / dt - widened
     * by 3, in x and z */
    float inv = g->ai.dt > 0.0001f ? 1.0f / g->ai.dt : 1e30f;
    if (inv > 10000.0f) inv = 10000.0f;
    for (int i = 0; i < g->nent; i++) {
        game_entity *e = &g->ent[i];
        ai_car *a = e->ai;
        if (!a || !e->has_car || e->def->cls == 8) continue;
        float n[3], f[3] = { e->fwd[0], e->fwd[1], e->fwd[2] }, b[3], c[3];
        msn_normal(g->msn, e->pos[0], e->pos[2], n);
        b[0] = -(n[1] * f[2] - n[2] * f[1]);
        b[1] = -(n[2] * f[0] - n[0] * f[2]);
        b[2] = -(n[0] * f[1] - n[1] * f[0]);
        c[0] = n[1] * b[2] - n[2] * b[1];
        c[2] = n[0] * b[1] - n[1] * b[0];
        float k = inv * 50.0f * e->car.direction, ex = c[0] * k + e->pos[0], ez = c[2] * k + e->pos[2];
        if (e->pos[0] < ex) { a->reach_lo[0] = e->pos[0] - 3.0f; a->reach_hi[0] = ex + 3.0f; }
        else { a->reach_lo[0] = ex - 3.0f; a->reach_hi[0] = e->pos[0] + 3.0f; }
        if (e->pos[2] < ez) { a->reach_lo[2] = e->pos[2] - 3.0f; a->reach_hi[2] = ez + 3.0f; }
        else { a->reach_lo[2] = ez - 3.0f; a->reach_hi[2] = e->pos[2] + 3.0f; }
    }
}

void ai_frame_end(game *g)
{
    ai_world *w = &g->ai;
    w->frame++;
    w->refused = 0;
    if (!w->touched && w->owner >= 0) {
        search_drop(g, w->owner);
        w->owner = -1;
    }
    w->touched = 0;
}
