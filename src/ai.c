/* ai.c - the computer's drivers (see ai.h). Addresses are I76.EXE's. */
#include "ai.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ai_combat.h"
#include "game.h"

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
            ai_speed(g, e, a->cruise);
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
        ai_speed(g, e, r > 0 ? t_speed - 5.0f : a->cruise);
        return;
    }
    ai_speed(g, e, a->cruise);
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

/* 0x4126b0: the eight cells around one. The ninth - a link out of this cell, from the table 0x4100a0 builds - is
 * not rebuilt */
static int expand(struct ai_search *s, node *n)
{
    static const int dx[8] = { -10, 0, 10, -10, 10, -10, 0, 10 }, dz[8] = { -10, -10, -10, 0, 0, 10, 10, 10 };
    double g = n->step + n->g;
    for (int i = 0; i < 8; i++) {
        n->child[i] = node_new(s, n->x + dx[i], n->z + dz[i], g, n);
        if (!n->child[i]) return 0;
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

typedef struct { float x, z, flag; } rpt;      /* flag: 0 open ground, 1 road, 2 link - as the original keeps them */

/* 0x490f80: the road cross-section whose right-hand edge point is nearest. (The original first picks the few road
 * pieces with the nearest centres and looks only in those; the port looks at every road) */
static int road_nearest(const msn_mission *m, float x, float z, int *index)
{
    int best = -1;
    double least = 1e30;
    for (int r = 0; r < m->nroad; r++) {
        const msn_road *road = &m->road[r];
        for (int i = 0; i < road->npoints; i++) {
            double dx = road->pts[i * 6 + 3] - x, dz = road->pts[i * 6 + 5] - z, d = dx * dx + dz * dz;
            if (d <= least) { least = d; best = r; *index = i; }
        }
    }
    return best;
}

/* 0x410b20: where a car drives at a cross-section - 2.45 in from the right-hand edge going up the road's points,
 * 2.45 in from the left-hand edge going down them */
static void road_lane(const msn_road *road, int i, int up, float *x, float *z)
{
    const float *p = road->pts + i * 6 + (up ? 3 : 0);
    float dx, dz, a, b;
    int flip;
    if (up) { flip = !(i < road->npoints - 1); dx = p[flip ? -6 : 6] - p[0]; dz = p[flip ? -4 : 8] - p[2]; }
    else { flip = !(i > 0); dx = p[flip ? 6 : -6] - p[0]; dz = p[flip ? 8 : -4] - p[2]; }
    float l2 = dx * dx + dz * dz;
    if (l2 < 0.0001f) {
        a = 1.0f; b = 0;
    } else {
        float inv = 1.0f / sqrtf(l2);
        a = flip ? -(dx * inv) : dx * inv;
        b = flip ? inv * dz : -(inv * dz);
    }
    *x = b * 2.45f + p[0];
    *z = a * 2.45f + p[2];
}

/* 0x411310 for a road that is not a loop: the lane points from one cross-section to another (0x41ac40 steps over
 * cross-sections that repeat a position). The original also weighs going round a closed road the other way
 * (0x4110f0, 0x4111a0, 0x411220): not rebuilt */
static void road_walk(const msn_road *road, int from, int to, rpt *out, int *n)
{
    int dir = to > from ? 1 : -1, i = from;
    for (;;) {
        if (*n >= AI_ROUTE - 1) return;
        road_lane(road, i, dir == 1, &out[*n].x, &out[*n].z);
        out[(*n)++].flag = 1.0f;
        if (i == to) return;
        const float *here = road->pts + i * 6 + 3, *end = road->pts + to * 6 + 3;
        if ((here[0] - end[0]) * (here[0] - end[0]) + (here[1] - end[1]) * (here[1] - end[1]) + (here[2] - end[2]) * (here[2] - end[2]) < 0.001f) return;
        int k = i;
        do {
            k += dir;
            if (k < 0 || k >= road->npoints) return;
        } while ((road->pts[k * 6 + 3] - here[0]) * (road->pts[k * 6 + 3] - here[0]) + (road->pts[k * 6 + 4] - here[1]) * (road->pts[k * 6 + 4] - here[1]) +
                 (road->pts[k * 6 + 5] - here[2]) * (road->pts[k * 6 + 5] - here[2]) <= 0.001f);
        i = k;
    }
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
#define ROAD_OF(k) (road_of[k] != -2 ? road_of[k] : (road_of[k] = road_nearest(g->msn, in[k].x, in[k].z, &idx)))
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
            int ia = 0, ib = 0, a = road_nearest(g->msn, in[i].x, in[i].z, &ia), b = road_nearest(g->msn, in[i + 1].x, in[i + 1].z, &ib);
            if (a < 0 || a != b) {
                out[nout] = in[i];
                out[nout++].flag = 1.0f;
            } else {
                i++;
                road_walk(&g->msn->road[a], ia, ib, out, &nout);
            }
        }
        if (nout >= AI_ROUTE - 2) break;
    }
    out[nout++] = in[n - 1];
    return nout;
}

/* 0x412420: the found chain, goal back to start (0x411850: a point wherever the direction or the road flag
 * changes), turned round, tidied by the passes above, and stored as the car's route (0x411fb0). The original's
 * last pass (0x411a20) only works on links, which the port's search does not produce */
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
    if (n > 2) {
        n = tidy_open(g, p, n, q);
        n = tidy_roads(g, q, n, p);
        n = tidy_lanes(g, p, n, q);
        memcpy(p, q, sizeof p[0] * (size_t)n);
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
        /* (0x412a00, the shortcut taken when the car and the goal sit on the same road, is not rebuilt) */
        search_reset(s);
        s->started = 1;
        a->searching = 1;
        cur = node_new(s, round10(e->car.pos[0]), round10(e->car.pos[2]), 0, NULL);
        int surf = msn_surface(g->msn, (float)cur->x, (float)cur->z);
        cur->road = surf >= 2 && surf <= 4;
        expand(s, cur);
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
        if (!expand(s, cur)) { failed = 1; break; }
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
    if (!HAS_PATH(a) || a->npoints < 1) return;
    if (w->owner < 0 ? w->refused < 1 : w->owner == ei) {
        a->reached = 0;
        if (w->owner != ei) search_drop(g, -1);
        a->state = route_search(g, e);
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
    ai_speed(g, e, fabsf(e->car.steer) > 0.45f ? a->cruise : a->speed);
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
    ai_speed(g, e, fabsf(e->car.steer) > (near_target ? near_lock : far_lock) ? a->cruise : a->speed);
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
    else ai_speed(g, e, a->cruise);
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
        ai_speed(g, e, a->cruise);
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

/* the rows not listed do nothing. Of the pushes that sit on every row - 16 (rolling backwards), 17 (a collision
 * coming) and 18 (no traction: back out) - 17 is not in, nor is 19, which 18 pushes */
static const behaviour table[AI_BEHAVIOURS] = {
    /* combat (ai_combat.c): row 6 is what attack runs; 7, 20, 21, 28, 29 are what it pushes */
    [6] = { aic_attack_run, aic_attack_enter, NULL, 6, { { aic_too_many, 28 }, { aic_jammed, 29 }, { aic_far, 20 }, { rolling_back, 16 },
            { no_traction, 18 }, { aic_slide_test, 7 } }, 3, { aic_rammed, aic_time_up, aic_term_rw } },
    [7] = { aic_slide_run, aic_slide_enter, NULL, 0, { { NULL, 0 } }, 1, { back_timeout } },
    [20] = { goto_run, aic_far_enter, NULL, 3, { { goto_found, 21 }, { rolling_back, 16 }, { no_traction, 18 } }, 2, { aic_term_tf, goto_changed } },
    [21] = { goto_follow_run, NULL, NULL, 3, { { aic_jammed, 29 }, { rolling_back, 16 }, { no_traction, 18 } }, 2, { aic_term_tf, goto_follow_over } },
    [28] = { aic_ondeck_run, aic_ondeck_enter, aic_ondeck_leave, 2, { { rolling_back, 16 }, { no_traction, 18 } }, 1, { aic_ondeck_over } },
    [29] = { aic_jam_run, NULL, NULL, 2, { { rolling_back, 16 }, { no_traction, 18 } }, 1, { aic_term_jam } },
    [16] = { reverse_run, reverse_enter, NULL, 0, { { NULL, 0 } }, 1, { reverse_over } },
    [18] = { back_run, back_enter, back_leave, 0, { { NULL, 0 } }, 2, { back_over, back_timeout } },
    [22] = { goto_run, goto_enter, NULL, 3, { { goto_found, 23 }, { rolling_back, 16 }, { no_traction, 18 } }, 1, { goto_changed } },
    [23] = { goto_follow_run, forward_enter, NULL, 2, { { rolling_back, 16 }, { no_traction, 18 } }, 2, { goto_follow_over, goto_changed } },
    [24] = { goto_run, goto_enter, NULL, 3, { { goto_found, 25 }, { rolling_back, 16 }, { no_traction, 18 } }, 1, { goto_changed } },
    [25] = { evade_run, forward_enter, NULL, 2, { { rolling_back, 16 }, { no_traction, 18 } }, 2, { goto_follow_over, goto_changed } },
    [26] = { goto_run, race_enter, NULL, 3, { { goto_found, 27 }, { rolling_back, 16 }, { no_traction, 18 } }, 1, { goto_changed } },
    [27] = { race_run, forward_enter, NULL, 2, { { rolling_back, 16 }, { no_traction, 18 } }, 2, { goto_follow_over, goto_changed } },
    [30] = { follow_run, forward_enter, NULL, 2, { { rolling_back, 16 }, { no_traction, 18 } }, 0, { NULL } },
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
int   aic_road_of(const game *g, float x, float z) { int i = 0; return road_nearest(g->msn, x, z, &i); }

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
