/*
 * dyn.h - vehicle dynamics, rebuilt from I76.EXE's per-step vehicle code. Field comments give the offset in the
 * original's 0x50c-byte vehicle record (allocated and defaulted at 0x429210, finished at 0x471df0).
 *
 * Rebuilt here, function for function (docs/DECOMP.md has the notes):
 *   0x472360  one step: the order of everything below, speed and its reciprocal, surface and ground normal, the
 *             normal load (9.8 x normal.y cubed)
 *   0x473600  the core: throttle and brake cases, grip loss, integration (0x471860), yaw about the rear axle,
 *             velocity kept in the ground plane, stopping, regaining grip
 *   0x474400  leaving the ground and landing: ballistic flight (0x4719a0), nose-down pitch rate, rotation (0x471d40)
 *   0x474bf0  drive and brake acceleration: engine power over speed, brake strength, both capped by tyre grip
 *   0x4759b0  steering: yaw rate from steering, speed and the turn limit; grip fade and loss in hard turns
 *   0x475100  rolling resistance and drag, gravity along the slope, sliding friction (0x4754a0 arcade model,
 *             0x475570 per-wheel model)
 *   0x46fe20  settling: clears the just-landed state; a car at rest on its roof
 *   0x42f640  engine and automatic gearbox (0x42f4c0 downshifts): rpm, the power curve, gear changes
 *   0x481d00  the keyboard's throttle and steering ramps
 *
 *   0x470030  ride height and body attitude: weight transfer from the car's acceleration (0x470ca0), each wheel's
 *             travel (0x42ffb0, through the spring filter 0x453df0 / 0x453ea0), the lift along the ground normal
 *             that keeps every wheel out of the ground, tipping toward the plane of the wheel contacts at up
 *             to pi rad/s in pitch and pi/2 in roll about the wheel or axle that stays down (the pivot table at
 *             +0x488), and the snap onto that plane once it is within reach. Not in: the roof corners used when
 *             the car is upside down, and the surface roughness bumps (the 8 x 8 table at 0x4a5ba8).
 *
 *   0x473440  the coarse step for a car far from the camera (0x474750; far.c chooses it), and 0x475b40, which sets
 *             the car back on the ground when it is near again
 *
 * NOT rebuilt: damage, tyre smoke and sounds.
 * The ground callback is 0x477290, structure surfaces included (ground.c).
 */
#ifndef I76_DYN_H
#define I76_DYN_H
#include <stdint.h>

/* vehicle flags (+0x454) */
#define DYN_ENGINE_ON  0x1
#define DYN_SLIDING    0x2
#define DYN_AIRBORNE   0x4
#define DYN_LANDED     0x200      /* just landed: cleared by dyn's settling test */
#define DYN_NITRO      0x800
#define DYN_ARCADE     0x1000     /* set on every vehicle at 0x471df0: the simpler sliding model */
#define DYN_GRIP_FADE  0x2000
#define DYN_DEAD_MASK  0x8020
#define DYN_TOUCHING   0x10       /* a body point is in the terrain (0x472890) */
#define DYN_ASSIST     0x10000    /* the player's car when option bit 0x5e14e4 & 1 is on */
#define DYN_COARSE     0x20000    /* stepped by the coarse step 0x473440 (far.c); 0x475b40 clears it */

/* gear selector (+0x104): 0x42d520 / 0x42d540 step it; 1 = reverse, 2 = neutral, 3 = drive, 4 and 5 hold lower gears */
enum { DYN_MODE_0, DYN_MODE_REVERSE, DYN_MODE_NEUTRAL, DYN_MODE_DRIVE, DYN_MODE_HOLD3, DYN_MODE_HOLD2 };

typedef struct { float friction, rolling; } dyn_surface;

/* what the dynamics ask of the world */
typedef struct {
    void *user;
    /* 0x477290: ground height and normal under a point (normal may be NULL) */
    void (*ground)(void *user, float x, float y, float z, float *height, float normal[3]);
    /* 0x48e380 + the surface table: the surface under a point */
    int  (*surface)(void *user, float x, float z, dyn_surface *out);
    /* 0x491f00 / 0x491bf0: the terrain alone (0x47a8d0's body points); NULL: the ground above is used */
    void (*terrain)(void *user, float x, float z, float *height, float normal[3]);
} dyn_world;

typedef struct {
    int   gear;          /* +0x08: 1 idle, 2..4 driving gears */
    float coef;          /* +0x0c: peak power / 3500^2 (0x42f460) */
    float power;         /* +0x10: power now, W */
    float peak;          /* +0x14: peak power, W (COMPNENT.CDF) */
    float health;        /* +0x18 */
    float rpm;           /* +0x1c */
    float mph;           /* +0x24: the speedometer */
} dyn_engine;

typedef struct {
    /* the entity's transform (+0x18): rows, then the position as doubles */
    float  right[3], up[3], fwd[3];
    double pos[3];
    int    player;
    /* the vehicle record */
    float  corner[4][3];      /* +0x04: the four points tried against the terrain (0x471df0, from COLP) */
    float  height;            /* +0x34 */
    /* +0x38: the contact waiting to be answered (0x472890). other: 0 the ground (0x47a8d0), 1 something that
     * moves (its mass and velocity as they were), 2 something that does not */
    struct { int valid, other; float other_mass, other_vel[3], time, r[3], vel[3], n[3]; } contact;
    float  box_lo[3], box_hi[3];   /* 0x47a810: the body's box, from COLP */
    int    hit;               /* the port: set when a hard hit should be heard ("vtcoll.wav"); the game clears it */
    int    wrecked;           /* the port: set when 0x46fe20 hands the car to 0x42b790 (at rest on its roof, no assist);
                               * the game destroys it (game.c) and clears this */
    float  mass, inv_mass;    /* +0xa4, +0xa8 */
    float  speed, inv_speed;  /* +0xac, +0xb0 */
    float  yaw_gain;          /* +0xb4: 2.65618 / wheelbase */
    float  vel[3];            /* +0xbc */
    float  angvel[3];         /* +0xc8 */
    float  acc[3];            /* +0xd4 */
    float  steer;             /* +0xe0: -1 .. 1, positive = left */
    float  throttle;          /* +0xe4: -1 (brake) .. 1 */
    float  direction;         /* +0xe8: 1 forward, -1 reverse */
    int    ebrake;            /* +0xf0 */
    int    brake_boost;       /* +0xf4 */
    int    mode;              /* +0x104 */
    float  turn;              /* +0x110: 1 / (2 x wheelbase) */
    float  track, wheelbase;  /* +0x114, +0x118 */
    float  pivot;             /* +0x11c: the rear axle's z in the car */
    float  drag;              /* +0x120 (VDFC +56) */
    float  power_scale;       /* +0x128 */
    uint32_t flags;           /* +0x454 */
    int    surface;           /* +0x45c */
    float  normal[3];         /* +0x460 */
    float  load;              /* +0x46c */
    float  clearance;         /* +0x470 */
    float  last_ground;       /* +0x474 */
    /* components */
    struct {
        float grip, rolling, x, y, z;
        float ground, last_ground, last_step;   /* +0x2c, +0x30, +0x34 of the wheel's own record */
        float travel;                           /* +0x24 */
        int   hanging;                          /* +0x40 */
        double f1, f2;                          /* the spring filter's two past outputs */
    } wheel[4];   /* front left (+0x3ac), front right (+0x3a8), rear (+0x3bc, +0x3b8) */
    dyn_engine engine;        /* +0x3c4 */
    float  suspension;        /* +0x3c8's +0x14: the suspension table's stiffness */
    float  brake;             /* +0x3cc's +0x10 */
    /* the keyboard ramps (0x4e9244 ..) */
    float  key_time[4];
    /* for wreck.c: a fall of more than 35 (0x4725a6, 0x4733a7), and the time spent going forward above 7.65 on
     * each surface type since it last looked (0x472360 -> 0x48e360, 0x42a5d0: the surface's damage per second) */
    int    fell;
    float  wear[8];
    int    heli;              /* the port: a class-9 vehicle (heli.c), which 0x474eb0 / 0x474fb0 answer at once */
    int    far;               /* the port: 0x42b810 - far from the camera (far.c sets it): 0x474eb0 / 0x474fb0 answer at
                               * once and the look ahead (0x473590) takes the coarse step 0x474750 */
} dyn_car;

/* a car at rest: mass in kg, engine peak power in W; wheel positions in the car's space, front pair first */
void dyn_init(dyn_car *c, float mass, float peak_power, float suspension, float drag, const float front_left[3],
              const float front_right[3], const float rear_left[3], const float rear_right[3]);
/* the keyboard, once per frame (0x481d00): which of throttle up / down, steer right / left are held */
void dyn_keys(dyn_car *c, int up, int down, int right, int left, float frame_dt);
/* call once the car has its position: the wheels' first ground heights (0x42fe30) */
void dyn_place(dyn_car *c, const dyn_world *w);
/* one step of at most 0.05 s (0x472360) */
void dyn_step(dyn_car *c, const dyn_world *w, float dt, float frame_dt);
/* COLP's twelve numbers into the car (0x494720, 0x471df0): the four corners of the body's plan at the mean of its
 * two inner heights, and its greatest height (+0x34) */
void dyn_outline(dyn_car *c, const float colp[12]);
/* for the computer's drivers (ai.c): 0x475d00, the four tyres' grip summed, 0x474eb0, 0x474fb0 */
float dyn_friction(const dyn_car *c, const dyn_world *w);
float dyn_grip_sum(const dyn_car *c);
float dyn_max_throttle(dyn_car *c, const dyn_world *w, float dir);
float dyn_max_steer(const dyn_car *c, const dyn_world *w);
/* 0x473590: the core (0x473600) alone - or for a car far from the camera (c->far) the coarse step 0x474750 - one step
 * of dt with the car's own controls, for the drivers' look ahead (ai.c, 0x416a80): moves the car it is handed and
 * does nothing else - call it on a copy */
void dyn_predict(dyn_car *c, const dyn_world *w, float dt);
/* 0x473440: the coarse step of a whole frame for a car far from the camera (0x429c70; far.c) */
void dyn_coarse(dyn_car *c, const dyn_world *w, float dt);
/* 0x475b40: a car the coarse step moved, back on the ground before its first full step (frame_dt: 0x450e50) */
void dyn_uncoarse(dyn_car *c, const dyn_world *w, float frame_dt);
#endif
