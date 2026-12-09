/*
 * special.h - the specials (a car's add-ons, vehicle +0x3ec .. +0x3f4) and the player's special1 - 3 keys, rebuilt
 * from I76.EXE (docs/DECOMP.md "The specials").
 *
 * A .VCF's SPEC chunks (u32 class; 0x485670 / 0x485620, at most three, in order) each make an add-on (0x42d410 ->
 * 0x41f320 "addon" entity of class 0x18 under nothing, slot +0x3ec + 4 k): the record (0x42d850, 0x18 bytes) +0 the
 * class, +4 the uses (0x42d8f0: 3 for class 2, 5 for class 1, else 1), +8 / +0xc hit points 10 / 10, +0x10 running,
 * +0x14 when it was started. The classes are the shell's names (0x4eac44): 1 Radar Jammer, 2 NitrousOxide, 3 Blower,
 * 4 X-Aust Brake, 5 Structo Bmpr, 6 Curb Feelers, 7 Mud Flaps, 8 Heated Seats, 9 Cup Holders. Every car has them
 * (the port keeps a set per entity); "usable" below is 0x42d940: uses left, or running.
 *
 * 0x4821e0(vehicle) (from 0x481d00, the player's keys; special1 - 3 are INPUT.MAP functions of type 2, pressed):
 * for each pressed key k with an add-on in slot k, by its class (0x42d920, the jump table 0x4822a8):
 *   1  0x421f30(the camera's car, add-on): with uses >= 1 and hit points >= 1 - the "clockon.wav" sound stopped
 *      (0x467770 / 0x467480), "cjamm.wav" (0x4765d0, the dashboard's), the add-on started if it was not running
 *      (0x42d980: +0x10 = 1, +0x14 = the game time, while uses > 0), uses - 1 (0x42d970), vehicle +0x454 |= 0x40000
 *   2  0x475d50: the camera's car's first add-on of class 2 with uses > 0 or running (0x42d460 / 0x42d940): +0x450 =
 *      15 s and +0x454 |= 0x80000800 (0x42d3b0) - nitro: 0x474bf0 drives with five times the engine's force (dyn.c
 *      DYN_NITRO) until 0x42b830's timer clears it -, "bnitro.wav" at the car (0x468580), uses - 1
 *   4  vehicle +0xf4 = 1: 0x473600 / 0x474750 brake twice as hard from then on (dyn.c brake_boost; nothing clears it,
 *      no use is counted)
 *   3, 5 - 9  nothing here (they are passive, below)
 * 0x421e30(object), the jammer's test - the player's radar every frame (0x4202d0) and a radar missile's target
 * (0x45fce0): a vehicle with +0x454 & 0x40000 (in multiplayer any car but the camera's jams); its first class-1
 * add-on with uses or running (0x42d460(+0x70, 1); none: 0 in single player): running, the car not destroyed (entity
 * 0x200), hit points >= 1 and started less than 8 s ago: 1 (jammed). Otherwise the bit is cleared and, if it was
 * running, 0x42d980 stops it (0).
 *
 * The passive classes:
 *   3  Blower: 0x471df0 (the car made: 0x4294e0's first call) sets vehicle +0x128 = 1.25 (dyn.c power_scale: the
 *      engine's force, 0x474bf0; the computer's drivers' 0x409cc0) - whatever the add-on's state
 *   8  Heated Seats: 0x471df0 -> 0x456640(car): each weapon of the car's weapon groups (0 .. set +0x50) gets its
 *      ammunition W+0x18 = ftol(W+0x18 x 1.1) (0x4551d0 reads it, 0x4552a0's copy writes it back) - once per seat
 *   5  Structo Bmpr, 0x42bac0: the chassis multiplier 2 (else 1) for the front and back (sides 0 and 3)
 *   7  Mud Flaps, 0x42bac0: the chassis multiplier + 0.1, any side
 *   6  Curb Feelers, 0x42bac0: the armour multiplier 1.1
 *      (each the first add-on of its class in slots 0 - 2 that 0x42d940 allows; a value holds ftol(value x m), a
 *      blow takes ftol(amount / m) off it)
 *   9  Cup Holders, 0x42bf90: with one usable, a blow to the components is turned aside (its types cleared) when
 *      rand() % 100 < 10
 * Add-ons as components (0x4294e0, 0x42bf90 slots 17 - 19): add-ons 0 and 1 each go into one random region (rand()
 * % 7; the third is never in a region); their class (24)'s damage function 0x42d8a0: for each counted amount, one
 * above the hit points (+8) destroys the add-on - hit points, uses and running 0 - and returns 1, the amounts
 * untouched; otherwise the hit points lose it (the amount stays too). Hit points +8, maximum +0xc (0x42bf90's and
 * 0x42d0a0's tables at 0x42c434 / 0x42c474).
 */
#ifndef I76_SPECIAL_H
#define I76_SPECIAL_H

#include "combat.h"

struct game;
struct input;
struct special_store;

#define SPECIAL_SLOTS 3

typedef struct special_set {
    int   built, car;                    /* the car (entity) the add-ons were read for */
    int   n;                             /* slots filled */
    int   cls[SPECIAL_SLOTS], uses[SPECIAL_SLOTS], hp[SPECIAL_SLOTS], hp_max[SPECIAL_SLOTS], running[SPECIAL_SLOTS];
    float start[SPECIAL_SLOTS];          /* +0x14 */
    int   pressed[SPECIAL_SLOTS];        /* the port's counters, for the harness: keys that did something */
    int   turned;                        /* the port's counter: blows the cup holders turned aside */
} special_set;

/* the special1 - 3 bits (1, 2, 4) of INPUT.MAP's functions this frame */
unsigned special_input(const struct input *in);
/* 0x4821e0 for the player's car */
void special_keys(struct game *g, unsigned keys);
/* 0x421e30: 1 while that car's jammer runs (an expired one is stopped here) */
int  special_jammed(struct game *g, int ent);
/* the player's add-ons (read from the car's .VCF on first use); NULL without a player car */
const special_set *special_get(struct game *g);
/* any car's add-ons (NULL: not a car) */
const special_set *special_of(struct game *g, int ent);
/* the same without reading them: NULL until they have been read (hud.c; wreck.c reads every car's at the start) */
const special_set *special_peek(const struct game *g, int ent);
/* wreck.c's 0x4294e0 (the car made, and made again in a melee): the add-ons read again (0x42d410), then 0x471df0's
 * loop over them - class 3 (blower) and class 8 (heated seats; combat.c's weapons must exist) */
void special_car_made(struct game *g, int ent);
/* 0x42bac0's multipliers for a side (0 front, 1 left, 2 right, 3 back, 4 top) */
void special_armour(struct game *g, int ent, int side, float *chassis, float *armour);
/* 0x42bf90's first test: 1 when the car has a usable class-9 add-on (cup holders) */
int  special_cup_holders(struct game *g, int ent);
/* add-on k (0 - 2) as a component: 1 when there is one, with its hit points (+8) and maximum (+0xc) */
int  special_slot(struct game *g, int ent, int k, int *hp, int *hp_max);
/* 0x42d8a0: the add-on's damage function; 1 when the blow destroyed it */
int  special_damage(struct game *g, int ent, int k, const dmg_info *D);
/* the port's counter (harness): a blow turned aside by the cup holders */
void special_turned(struct game *g, int ent);
void special_free(struct special_store *s);
#endif
