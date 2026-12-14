/*
 * radar.h - the player's radar as the game logic sees it: its contacts, its target and the player's radar keys,
 * rebuilt from I76.EXE (docs/DECOMP.md "The radar's target"). hud.c draws it (0x4208f0); this is what turrets
 * (turret.c, 0x455560 via 0x421ba0) and radar missiles (proj.c kind 8) aim at.
 *
 * The record (0x41ff50, 0xb0 bytes, hung off the car's radar entity: vehicle +0x434 -> its +0x70):
 *   +0     range index: 1 (600 units, the start), 0 (100) - 0x4d3a48
 *   +4     the contacts: a list kept nearest first (+0x14 the x-z distance), 0x24-byte records { +0 object, +0xc / +0x10
 *          across / ahead of the car (its heading turned out), +0x14 distance, +0x18 next fade time, +0x1c fade row
 *          (0 bright .. 0x69 faded; 0xff marks the target), +0x20 next }
 *   +0xc   flags: 1 on, 2 the radar camera (0x421430: toggled only while there is a target), 4 off, 8 jammed or off
 *          this frame (0x4202d0), 0x10 a target is held
 *   +0x10  a matrix and +0x50 a flag: the turret gun's world matrix (0x421df0, from 0x455560), what the radar camera
 *          (0x4210b0) looks through
 *   +0x54  the target: one of the contacts
 *   +0x68  what the car's nose points at (0x45d4d0 -> 0x46b050 each radar frame): frontal_target's pick
 *
 * Every frame (0x4202d0, the radar entity's class function, for the player's car): +0x68 refreshed; every object of
 * class 1, 8 or 9 other than the car that is alive (0x42d340: not removed, and a class-1 car's engine running)
 * and within 600 on x / z keeps or gets a contact (new ones faded, 0x69), placed in the list by distance (after
 * those as near or nearer); a contact that drops out is freed, and if it was the target the target is cleared; the
 * target's contact gets fade row 0xff; a target not met in the pass is cleared. Clearing (inlined at a dozen places):
 * the old target's row back to 0x69, flags 0x10 and 2 off, +0x54 = 0, the matrix the identity, +0x50 = 0.
 *
 * The keys (0x481d00, from 0x480870 every frame, INPUT.MAP's functions): first 0x482e50 runs the key timer 0x4e9358
 * down by the frame's time (to 0; it starts at 5), then
 *   radar_range_toggle   0x4213d0  range index 1 <-> 0 while the radar is on (flag 1)
 *   radar_range_reset    0x421400  range index 1
 *   radar_camera_toggle  0x421430  flag 2 flipped, only with a target
 *   target_nearest_enemy 0x4218a0(car, 0x409420(car)) - 0x409420: for the player's car the nearer (3D) of 0x409590's
 *                        nearest car of another team (x-z distance; team 0 left out in single player; vehicle +0x454
 *                        & 0x20 cars skipped) and 0x4290c0's nearest class-8 object (3D, the list 0x550640); 0x4218a0
 *                        makes that the target if it has a contact, else clears it
 *   next_target          timer at 0 (0x482e80): clear first; then 0x421540; the timer back to 5 (0x482e40)
 *   prev_target          the same with 0x421640
 *   frontal_target       0x421760(car, 1): the contact of +0x68 becomes the target, none: cleared
 *   reset_target         0x421840: cleared
 * 0x421540 (radar on, flag 4 clear; an empty list clears): from the contact after the target (round; with no target
 * from the nearest, which is then tried first) the first whose object is alive (0x42d340) and on a team that is not
 * 0 and not the car's (entity +0x10 bits 16 - 18) becomes the target (old row 0x69, new row 0, flag 0x10); back
 * at the start: nothing changes. 0x421640 walks the same round remembering the last such contact, but then makes
 * the contact it stopped at - the one it started from - the target: with a target it changes nothing, without one
 * it takes the nearest contact (whatever it is) when some other contact qualifies. That is the original's code.
 *
 * NOT rebuilt here: the radar of a car that is not the player's (0x420170: ai_aim.c), the dead car's path of 0x4202d0 / 0x4218a0
 * (vehicle +0x10 & 0x20), the radar jammers of cars other than the player's (0x421e30: special.c keeps the player's
 * add-ons only - the player's own jammer jams this radar), the radar's own damage (flag 4), the network's targets (0x42ac90, 0x466980) and 0x421ba0's test of the
 * target entity's word +8.
 */
#ifndef I76_RADAR_H
#define I76_RADAR_H

#define RADAR_CONTACTS 64

typedef struct {
    int   ent;            /* +0 */
    float x, z;           /* +0xc, +0x10 */
    float dist;           /* +0x14 */
    float next_age;       /* +0x18 */
    int   age;            /* +0x1c */
} radar_contact;

typedef struct radar_state {
    int      built;
    int      range;                    /* +0 */
    unsigned flags;                    /* +0xc */
    int      ncon;                     /* +4: nearest first */
    radar_contact con[RADAR_CONTACTS];
    int      target;                   /* +0x54: the target contact's object, -1 none */
    float    gun[12];                  /* +0x10 (right, up, fwd, position) */
    int      gun_set;                  /* +0x50 */
    int      front;                    /* +0x68: -1 none */
    int      hand[2];                  /* fixes: +0x70 / +0x74, the hand guns' picks (0x45d4d0): -1 none */
    float    key_timer;                /* 0x4e9358 */
    int      told;                     /* the port: the target proj.c was last given */
    int      picks;                    /* the port: target changes so far, for the harness */
} radar_state;

enum {
    RADAR_KEY_RANGE_TOGGLE = 1, RADAR_KEY_RANGE_RESET = 2, RADAR_KEY_CAMERA_TOGGLE = 4, RADAR_KEY_NEAREST = 8,
    RADAR_KEY_NEXT = 0x10, RADAR_KEY_PREV = 0x20, RADAR_KEY_FRONTAL = 0x40, RADAR_KEY_RESET = 0x80
};

struct game;
struct input;
/* 0x4202d0 (with 0x45d4d0's +0x68) for the player's car, once a game frame before the weapons (0x455d90). Hands a
 * changed target to proj.c (proj_set_radar_target), which turret.c and the radar missiles read */
void radar_tick(struct game *g, float dt);
/* 0x481d00's radar part: keys is RADAR_KEY_* bits of the functions on this frame, dt the frame's time */
void radar_keys(struct game *g, unsigned keys, float dt);
/* the RADAR_KEY_* bits from INPUT.MAP's functions this frame (input.h) */
unsigned radar_input(const struct input *in);
/* 0x421df0: the radar is given the turret gun's world matrix (from 0x455560, every turret of the car, every frame) */
void radar_gun(struct game *g, int car, const float m[12]);
/* 0x421480: the radar camera off (flag 2), the matrix the identity, +0x50 = 0 - 0x457a30 calls it when weapon_cycle
 * changes the player's selection */
void radar_camera_off(struct game *g);
/* game_free's */
void radar_free(radar_state *r);
/* the player's radar target (0x421ba0), -1 none */
int  radar_target(const struct game *g);
#endif
