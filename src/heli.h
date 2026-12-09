/*
 * heli.h - helicopters (object class 9), rebuilt from I76.EXE (docs/DECOMP.md "Helicopters"; ASSUMPTIONS.md lists
 * what had to be assumed).
 *
 * A helicopter is a vehicle (the class-1 record of 0x429170, +0x70) with a class-9 record of its own at +0x508
 * (0x431390, 0x18 bytes): +0 hit points, +4 the most, +8 1 / 600, +0xc the throttle and +0x10 the steering as the
 * rotors follow them, +0x14 the height to keep over the ground (setHeliHeight). Its row of the class table 0x4d3c20:
 * create 0x431390 (flags 0x81: engine on, landed), set-up 0x4313f0 (hit points = +0x138, the front armour; put no
 * lower than the terrain), frame 0x4314a0, physical record 0x431d90 (the vehicle's), collisions 0x431dc0 (the car's
 * 0x42a7a0: a contact is kept at +0x38), damage 0x431c60, free 0x431c30. It never runs the car dynamics (0x472360).
 *
 * The frame (0x4314a0): a kept contact (anything ran into it) or a blow bigger than the hit points left (0x431c60)
 * sets it dying - hit points 0, flag 0x10, a spin (0.2, 0, -0.5) and "x1_bldx1" at it. Landed (0x80) with the
 * throttle above 0.0001 it takes off for 20 over the ground. Then 0x431de0 moves it:
 *   - flying: under y 10 (the world's, not over the ground) the rotors stop (+0xc, +0x10 = 0); else they follow the
 *     driver's throttle and steering by dt a frame (at once within 0.005, or when dt is outside 0 .. 0.95). Thrust
 *     = throttle x 20.2 along the nose laid level, plus steering x -20.2 along the right axis laid level (a sideways
 *     push: steering + is to the left). A computer's helicopter braking (thrust 0 or less): with -thrust under the
 *     speed, -thrust along its own way plus the sideways push; else above speed 1 it pushes back with its whole
 *     velocity, above 0 it cancels it, else it stands. Drag 0.00155 x speed^2 above speed 1. The velocity is
 *     integrated (0x471730: x += (v + a dt / 2) dt, v += a dt); a braking one that has turned back stops. Under
 *     the ground there it is dead (0x20). The height: the greater of the ground under it and 2 s ahead, plus +0x14,
 *     approached by dt / 2 of the gap a frame (0x477290, structures included). The body: up along thrust + (0, 19.6,
 *     0), the nose along the velocity (at speed 1 or more and going forward) else the level nose (0x452170).
 *   - dying (0x10): it falls with its velocity under gravity 9.8 (0x4719a0), turning at its spin (0x471d40); on the
 *     ground (within 0.5) it stops there and is dead (0x20).
 *   - landed (0x80): it stays; the body is set upright.
 * Dead (0x20, the frame it happens): out of the collisions (0x4286c0), "x1_bldx1" twice at it (0x4540d0), the body
 * hidden and the entity dead (0x42e2d0 0x201), ten CHUNK1 / CHUNK2 pieces from it (0x45c780, still, 15 s), the
 * explosion sound (0x4683c0 7), the engine off (0x42b7d0 -> 0x4763b0) and the entity taken away (0x41f4b0).
 *
 * The drivers (ai.c hooks): 0x408510 leaves a helicopter's look ahead off (+0x9d14 = 0) and skips 0x409be0; its
 * speed (0x409cc0) is thrust for (want - speed) / dt x 0.15 plus the drag, over 20.2, within +-0.999; its heading
 * (0x40a130 -> 0x409fe0) the sideways push that turns its velocity 0.15 of the way (the short way round) within the
 * frame; goto (0x41d4a0) flies straight at the path's point instead of searching the roads, routes are looked 24
 * ahead (0x40f6d0), and goto / evade / race keep the script's speed however hard it turns (0x41d650, 0x41d760,
 * 0x41d2e0). 0x474eb0 / 0x474fb0 (the tyres' limits) hand back their argument and 1 (dyn.c).
 *
 * The rotors: the discs' faces (ucNNprob / prof: blade101, blade201) are textured with .TMTs whose flags have bits
 * 0 and 1, so the texture loader (0x47bb20) starts them cycling (0x47eac0, mode 0: wraps) through their frames at
 * the TMT's rate (+0x28: 10 a second), from when the model was loaded (0x47ec60).
 */
#ifndef I76_HELI_H
#define I76_HELI_H

#include "combat.h"
#include "fsm.h"

struct game;
typedef struct heli_sys heli_sys;

/* after combat_new: the class-9 records (0x431390, 0x4313f0) and the rotors' animations */
heli_sys *heli_new(struct game *g);
void heli_free(heli_sys *h);
/* once a frame, after the cars' steps: every helicopter's frame (0x4314a0) */
void heli_tick(struct game *g, float dt);
/* sact.c, setHeliHeight (0x4328f0): +0x14 = height; a positive one clears flag 0x80 */
void heli_set_height(struct game *g, int ent, float height);
/* combat.c: the class's damage function (0x431c60) for a blow with types / amounts D (a dmg_info) */
void heli_damage(struct game *g, int ent, const dmg_info *D);
/* combat.c: 0x40aae0 for class 9: hit points x +8 (1 / 600) x 100, 100 when the most is under 1 */
double heli_health(const struct game *g, int ent);
/* ai.c hooks: 0x409cc0 (speed), 0x409fe0 (heading), 0x41d4a0's class-9 route (returns the search state, 0) */
void heli_speed(struct game *g, int ent, float want);
void heli_steer(struct game *g, int ent, float heading);
int  heli_route(struct game *g, int ent, const fsm_path *path);
/* for the harness: 1 if ent is a helicopter, with its hit points, kept height and the ground under it */
int  heli_info(const struct game *g, int ent, int *hp, float *height, float *ground);
#endif
