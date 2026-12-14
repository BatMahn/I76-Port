/*
 * ai.h - the computer's drivers, rebuilt from I76.EXE.
 *
 * How the original is put together (all of it in 0x408000 - 0x41e000):
 *
 *   - Every order the mission script gives a car (attack, sit, goto, follow, evade, hide, race ...) ends in one call,
 *     0x40cc10(car, target, behaviour). The script repeats its orders every frame; that call IS the driver's frame.
 *   - Behaviours are rows of a table at 0x4a9400 (34 rows of 4,948 bytes, static data): a function run every
 *     frame, one run on entry and one on leaving, a list of conditions that PUSH another behaviour on top
 *     (avoiding a collision, backing out of a jam ...) and a list of named conditions that end the behaviour
 *     ("termSrch", "termFllw", "clsnTime", "timeUp" ...). Each car keeps a stack of up to 50 behaviours.
 *   - What a behaviour finally does is write the car's own controls: the wheel (through the steering controller,
 *     0x40a130, which is handed a heading), the throttle (through the speed controller, 0x409cc0, which is handed
 *     a speed), the gear selector and the handbrake. The car then runs on the same dynamics as the player's.
 *
 * Rebuilt here: the dispatcher; the two controllers and what they lean on (0x474eb0, 0x474fb0, 0x409be0); the skill
 * tables (0x40b380) and setSkill; and the behaviours
 *     22 / 23  goto: search a route, then follow it       (0x41d1c0, 0x41d4a0, 0x41d620, 0x41d650)
 *     30       follow: hold a place beside another car    (0x41a070, 0x41a0a0)
 *     31, 32   sit, guard: brake to a stop                (0x40a580)
 *     33       hide: the same, with the engine off        (0x40a600, 0x40a580, 0x40a620)
 * with the route search (0x412db0: A* over a 10-unit grid of the terrain's surface types, 100 nodes a frame, one
 * car searching at a time, 1,000 nodes in all), the way a route is walked (0x40f4d0) and the look-ahead heading
 * (0x40f6d0).
 *
 *     16       rolling backwards in a forward gear: brake     (0x4183a0, 0x418460, 0x4184b0, 0x418400)
 *     18       no traction for four frames: back out and swing round (0x4189c0, 0x418500, 0x418660, 0x418850, 0x418ad0)
 *     24 / 25  evade: goto, weaving when its target is near   (0x41d1c0, 0x41d4a0, 0x41d730, 0x41d760)
 *     26 / 27  race: goto from the nearest point of the path  (0x41d240, 0x41d0a0, 0x41d620, 0x41d2e0)
 * and what turns a found chain of cells into a route: the corner points (0x411850), straight legs over open
 * ground (0x412030), runs along one road reduced to their ends (0x410e40) and then replaced by that road's own
 * lane points, 2.45 units in from its right-hand edge (0x4116a0, 0x411310, 0x410b20).
 *
 *     17       a collision coming: swerve or pick other controls by trying them on the look ahead
 *              (0x418df0 / 0x418e70 / 0x418ee0 push it from every row the table 0x4a9400 has them on, combat rows
 *              included; 0x419070, 0x419210, 0x419410; 0x416ef0 picks; 0x418a50 -> 18)
 *     19       backing out is blocked too: the other way at full throttle for 1.5 s (0x418b60 -> 19; 0x418ce0,
 *              0x418d70, 0x418d80)
 * with the look ahead 0x416a80: the car's own dynamics core one frame on with the controls tried (0x473590), then
 * the ground along its way (0x415080: the terrain alone, 0x491f00 and 0x48e280, as the original), the cars near it
 * (0x415da0) and the buildings in front (0x4158c0); and the check that the car is stuck against something (0x415690).
 *
 * Combat - attack (row 6) and what it pushes (7, 20, 21, 28, 29), firing (0x40f410) and nearestEnemy - is in
 * ai_combat.c (ai_combat.h). The roads' pieces, the nearest road point (0x490f80), the walk along one road with
 * roads that close on themselves (0x411310, 0x4110f0), the search's shortcut along one road (0x412a00) and its
 * ninth neighbour, links across bridges (0x4100a0, 0x4126b0, 0x411a20), are in route.c (route.h). NOT rebuilt yet
 * (ASSUMPTIONS.md has the list): the look ahead's projectile part (0x4163d0).
 */
#ifndef I76_AI_H
#define I76_AI_H
#include "msn.h"

struct game;

#define AI_STACK 50
#define AI_ROUTE 2000

/* the behaviours the script hands out (0x40d0d0) */
#define AI_OWN_PATH (-3)          /* a->path: the driver's own one-point path (row 20, 0x4194f0) */
enum { AI_ATTACK = 0, AI_GOTO = 22, AI_GOTO_FOLLOW = 23, AI_EVADE = 24, AI_RACE = 26, AI_FOLLOW = 30, AI_SIT = 31,
       AI_GUARD = 32, AI_HIDE = 33, AI_BEHAVIOURS = 34 };

typedef struct { float x, z; int road, link; } ai_node;

/* one car's driver: the fields of the original's record (vehicle +0x108) that are in use */
typedef struct ai_car {
    int   stack[AI_STACK];        /* +0xa874 */
    int   depth;                  /* +0xa93c: -1 before the first order */
    int   target;                 /* +0xa944: entity index, -1 none */
    float steer_skill;            /* +0xa820 */
    float throttle_skill;         /* +0xa81c */
    float skill_a824, skill_a828; /* the other two skill numbers (weapons; unused so far) */
    float cruise;                 /* +0xa994: the speed at which full lock just holds (0x409be0) */
    int   avoid;                  /* +0x9d14: the search keeps out of blocked cells */
    int   aggression;             /* +0xa818: setAgg's number less one; 4 to begin with */
    int   max_attackers;          /* +0xa948 */
    /* goto */
    float speed;                  /* +0x80: the script's speed */
    int   state;                  /* +0x84: 0 route found, 1 searching, 2 not started */
    int   path, want_path;        /* +0x88, +0x8c: script path indices */
    int   reached;                /* +0x94: a path point was reached, the route is used up */
    int   done;                   /* +0x98: at the route's last node */
    int   complete;               /* +0x9c: the path's last point was reached (isArrived reads and clears it) */
    int   point, npoints;         /* +0xa0, +0xa4 */
    int   node, nnodes;           /* +0xa8, +0xac */
    ai_node route[AI_ROUTE];      /* +0xb0 */
    /* follow */
    float off_x, off_z;           /* +0xa980, +0xa984 */
    int   at_follow;              /* +0xa988 (isAtFollow reads and clears it) */
    int   fire, leader;           /* +0xa98c, +0xa990 */
    float weave_until;            /* +0x9cf8: evade / race swap sides at this time */
    int   weave_side;             /* +0x9cfc */
    /* backing out (behaviour 18) */
    float traction[4];            /* +0x9d58: the last four frames' largest throttle the tyres would take */
    float back_steer;             /* +0x9d20: the wheel when it began */
    float back_until;             /* +0x9d34: when 16 / 17 / 18 / 19 end ("clsnTime"); the look ahead also leaves
                                   * a duration here (0x416a80), which 17's enter turns into a time */
    float back_heading;           /* +0x9d38 */
    float back_height;            /* +0x9d3c */
    /* seeing a collision coming (behaviours 17, 19: 0x416a80 and what it calls) */
    float hurt_time;              /* +0x9d00: when the car was last hurt (0x40fc80, from the damage code: combat.c
                                   * notify); goto's search frame sets it to -10 (0x41d4a0) */
    int   avoid_wait;             /* +0x9d18: 17's run skips one frame after it chose */
    float avoid_speed;            /* +0x9d1c: the speed when 17 began (written, not read) */
    float avoid_since;            /* +0x9d24: when 17 began */
    float ttc;                    /* +0x9d28: the look ahead's time to the hit (closest approach) */
    int   hit;                    /* +0x9d2c: what it would hit: entity index, -1 nothing or the ground */
    float hit_kind;               /* +0x9d30: 1 a car or a building was seen, 0 not */
    float reach_lo[3], reach_hi[3]; /* +0x9d40, +0x9d4c: this frame's reach in x and z (0x409020; y not written) */
    int   searching;              /* this car has nodes in the shared search */
    /* combat (ai_combat.c) */
    float until;                  /* +0xa82c: the combat row's time limit (timeUp) and row 28's next change */
    int   attacking;              /* +0xa998: whom row 6 is after (0x4098f0 counts these), -1 none */
    float seen;                   /* +0xa94c: when the target was last in sight (0x419930) */
    int   slide_first;            /* +0xa97c: row 7's first frame (the handbrake held one frame) */
    int   deck_side;              /* +0xa9a0: row 28's way of waiting */
    float own_pt[3];              /* +0x60's point: where row 20 searches to */
    fsm_path own;                 /* +0xc: the path record holding it */
    long  entered[AI_BEHAVIOURS]; /* the port's counters: rows entered */
    long  pulls;                  /* the port's counters: triggers pulled (0x455350) */
} ai_car;

struct ai_search;

/* one mission's shared state: the route search and who holds it (0x505440, 0x4a88c8, 0x4eec30) */
struct route_net;

typedef struct {
    struct ai_search *search;
    struct route_net *net;        /* road pieces and bridge links (route.c); made by game_new, freed here */
    int owner, refused, touched;
    float dt;
    unsigned rand_state;          /* the C runtime's rand (0x496200) */
    int frame;                    /* 0x505518 */
} ai_world;

void ai_world_init(ai_world *w);
void ai_world_free(ai_world *w);
ai_car *ai_car_new(void);                       /* 0x40fb20 */
/* 0x409be0: once the car has its tyres */
void ai_car_ready(struct game *g, int ent);
/* 0x40b480: setSkill's two numbers, 1 (best) .. 5 */
void ai_set_skill(ai_car *a, int driving, int shooting);
/* 0x40cc10. target: entity index or -1 */
void ai_order(struct game *g, int ent, int target, int behaviour);
/* the start of the drivers' frame (0x409020, before the script runs): every car's reach (+0x9d40) */
void ai_frame_begin(struct game *g);
/* the end of the drivers' frame (0x409020's tail): drops a search nobody asked for this frame */
void ai_frame_end(struct game *g);
/* aiclear2: 0x413570's test of one object (sphere + grow, then 0x476610 grown, faces off): 1 in the way, 0 not,
 * -1 not on the collision lists */
int ai_line_object(struct game *g, int oi, const float p[3], const float v[3], float dt, float grow);
#endif
