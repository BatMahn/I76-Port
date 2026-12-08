/*
 * special.h - the specials (a car's add-ons, vehicle +0x3ec .. +0x3f4) and the player's special1 - 3 keys, rebuilt
 * from I76.EXE (docs/DECOMP.md "The specials").
 *
 * A .VCF's SPEC chunks (u32 class; 0x485670 / 0x485620, at most three, in order) each make an add-on (0x42d410 ->
 * 0x41f320 "addon" entity of class 0x18 under nothing, slot +0x3ec + 4 k): the record (0x42d850, 0x18 bytes) +0 the
 * class, +4 the uses (0x42d8f0: 3 for class 2, 5 for class 1, else 1), +8 / +0xc hit points 10 / 10, +0x10 running,
 * +0x14 when it was started. The classes are the shell's names (0x4eac44): 1 Radar Jammer, 2 NitrousOxide, 3 Blower,
 * 4 X-Aust Brake, 5 Structo Bmpr, 6 Curb Feelers, 7 Mud Flaps, 8 Heated Seats, 9 Cup Holders.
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
 *   3, 5 - 9  nothing here (5 - 7 change 0x42bac0's armour, 9 0x42bf90's blows: not rebuilt)
 * 0x421e30(object), the jammer's test - the player's radar every frame (0x4202d0) and a radar missile's target
 * (0x45fce0): a vehicle with +0x454 & 0x40000 (in multiplayer any car but the camera's jams); its first class-1
 * add-on with uses or running (0x42d460(+0x70, 1); none: 0 in single player): running, the car not destroyed (entity
 * 0x200), hit points >= 1 and started less than 8 s ago: 1 (jammed). Otherwise the bit is cleared and, if it was
 * running, 0x42d980 stops it (0).
 *
 * The port keeps the player's add-ons only (the computer's drivers never press a special); their hit points are not
 * damaged (0x42d8a0 through 0x42bf90's slots 17 - 19 is not rebuilt).
 */
#ifndef I76_SPECIAL_H
#define I76_SPECIAL_H

struct game;
struct input;

#define SPECIAL_SLOTS 3

typedef struct special_set {
    int   built, car;                    /* the player's car the add-ons were read for */
    int   n;                             /* slots filled */
    int   cls[SPECIAL_SLOTS], uses[SPECIAL_SLOTS], hp[SPECIAL_SLOTS], hp_max[SPECIAL_SLOTS], running[SPECIAL_SLOTS];
    float start[SPECIAL_SLOTS];          /* +0x14 */
    int   pressed[SPECIAL_SLOTS];        /* the port's counters, for the harness: keys that did something */
} special_set;

/* the special1 - 3 bits (1, 2, 4) of INPUT.MAP's functions this frame */
unsigned special_input(const struct input *in);
/* 0x4821e0 for the player's car */
void special_keys(struct game *g, unsigned keys);
/* 0x421e30: 1 while that car's jammer runs (an expired one is stopped here) */
int  special_jammed(struct game *g, int ent);
/* the player's add-ons (read from the car's .VCF on first use); NULL without a player car */
const special_set *special_get(struct game *g);
void special_free(special_set *s);
#endif
