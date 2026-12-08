/*
 * vsnd.h - the vehicles' own sounds: tyres, horns, the starter and its ignition samples, the death sounds. Played
 * through sfx.c (placed sounds); sfx_frame runs vsnd_frame first every frame.
 *
 * Read from I76.EXE:
 *   0x475ee0(ent, flags, surface)  the tyres, from the vehicle frame 0x429c70 after the dynamics (and 0x42ac90 /
 *        0x464fc0 for the network's cars), with the record's +0x454 flags and +0x45c surface type. Only the player's
 *        car (entity flag 0x10, 0x42e620); nothing while airborne (4). The surface's row of the table at 0x4a66e8
 *        (three names a surface type, 0 - 7: skid, turn, rolling):
 *            0 tskid2 tturn2 vcddirt   1 tskid3 tturn3 vcdsand   2 tskid1 tturn1 -   3 tskid2 tturn2 vcddirt
 *            4 tskid2 tturn2 vcddirt   5 tskid4 tturn4 vcdgrav   6 tskid1 tturn1 -   7 tskid2 tturn2 vcddirt
 *        all asked for as shared loops (0x4685d0: they play while asked for every frame). Sliding (2): the skid. Then,
 *        above 7 (speed +0xac): if no skid, the turn sample while the grip fades (0x2000), else the rolling one; any
 *        of the four tyres flat (their record's +0x44, which 0x4301a0 sets with "tblow.wav" when a wheel's damage
 *        state passes 2 - not rebuilt, so never here): "tflat.wav"; braking harder than -0.5 with the brakes below
 *        half their strength (0x42d650: record +0x10 < +0xc x 0.5): "fdmg1.wav".
 *   0x476380  the horn's sample by vehicle kind (+0x47c, VDFC +24): table 0x4ddd6c = none, vhorn1 .. vhorn6, vhorn6
 *        for kinds 0 - 7 (8 and 9 - turrets, the Armadillo - read past the table: none here)
 *   0x476440(ent, loop)  the horn once (or looped, type 1): the drivers' look ahead (0x418ee0, one time in four on
 *        meeting a car - ai.c), a car whose driver is killed (0x429eb0, looped)
 *   0x476420(ent)  the player's honk_horn key (0x481d00, 0x4defee): a shared loop while it is held
 *   0x476480(ent)  the horn off (0x467770, 0x467480): 0x42b830 when a dead car's +0x450 timer (10 s) runs out - not
 *        for the player's car, which 0x42b830 leaves alone then
 *   0x42b830  the starter: the start_engine key (+0xec, 0x481d00 from 0x4defe6) turns a running engine off (event 2)
 *        or, when neither running nor starting (flags 1 | 8), starts it: +0x450 = 0x476510's time, flags |=
 *        0x80000008. Then each frame +0x450 counts down; at 0, with flags & 0x8c08 = 8: events 15 (no sound) and 1
 *        (the engine), flag 1, 0x476580 (the ignition sample off) and 8, 0x400, 0x800, 0x8000 cleared. A dead car
 *        (0x20): engine off, 1 and 8 cleared. 0x42d5a0 (the script's startCar, hide's end 0x40a620): the same start.
 *   0x476510 / 0x4764b0  the ignition: the player's car only; by the engine's health (record +0 / +4) above 0.66,
 *        above 0.33, else: tables 0x4ddb40 / 0x4ddbd0 / 0x4ddc60, 20 bytes a row (name, the starter's time), by the
 *        engine's row (+0x28): es{np,hp,shp}{1,2,3}, essv, estank, esmarx. The time is 0 when the sample did not
 *        start (and for every other car): the engine runs the next frame.
 *   0x42c580  a car blown up: events 2 and 7 ("vexplode.wav", loud: 0x468640)
 */
#ifndef I76_VSND_H
#define I76_VSND_H

struct game;
typedef struct vsnd vsnd;

vsnd *vsnd_new(void);
void vsnd_free(vsnd *v);
/* VDFC +24 of the car's definition (0x4856b0 -> +0x47c), -1 if it has none */
/* melee.c: the entity's slot holds a new car - its sound record as made */
void vsnd_car_reset(struct game *g, int ent);
int  vsnd_kind(struct game *g, int ent);
/* 0x476380: the horn's sample, NULL for none */
const char *vsnd_horn_name(struct game *g, int ent);
/* 0x476440 (loop 0 / 1) and 0x476480 */
int  vsnd_horn(struct game *g, int ent, int loop);
void vsnd_horn_off(struct game *g, int ent);
/* 0x481d00's keys for the player's car, once a frame: honk_horn held, start_engine pressed */
void vsnd_keys(struct game *g, int horn, int start_engine);
/* 0x42d5a0: the starter (the script's startCar) */
void vsnd_start_car(struct game *g, int ent);
/* the end of 0x429eb0: the driver killed (horn on, looped) or 0x42c580 (the explosion's sound) */
void vsnd_car_died(struct game *g, int ent, int driver_killed);
/* once a frame (sfx_frame): the starters (0x42b830), the player's tyres (0x475ee0), dead cars' horns */
void vsnd_frame(struct game *g, float dt);
#endif
