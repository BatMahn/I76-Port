/*
 * far.h - cars far from the camera (the "far" work), read from I76.EXE:
 *
 *   0x43cf00   the camera record's (0x4a8488) place +0x160 (0x4a85e8, three doubles) is the camera matrix's place
 *   0x43ca60   record +0x18 = 600 x zoom x sqrt(1 + c^2), c = record +0x2c = tan(fov / 2) (0x43c8a0 stores
 *              0x452a70's sin / cos of fov x 0.5 there); the zoom held within 0.5 .. 8. 848.5 at zoom 1 and pi / 2
 *   0x4042c0   (ent, d) 2 when the entity's place (+0x40 .. +0x50) is more than d + record +0x18 from +0x160; 1
 *              beyond d + record +0x14 (far plane +0x10 x zoom x sqrt(1 + c^2)); else 0
 *   0x42b810   (ent) 0x4042c0(ent, 25) == 2. Read by 0x429c70 (the car's frame: the coarse step 0x473440 with the
 *              whole dt instead of the full steps; dyn.c), 0x474eb0 / 0x474fb0 (the tyres' limits answer at once) and
 *              0x473590 (the look ahead takes the coarse step 0x474750) - dyn_car.far
 *
 * The original moves the camera once a frame after the cars' steps and the drivers (0x401290: 0x425a20 at
 * 0x402333, 0x409020 at 0x402359, call [0x4a8478] at 0x402387), so a frame's tests use the camera of the frame
 * before. The front ends (tools/i76sim.c, tools/i76.c) hand the camera they drew from to far_camera after each
 * game_tick; with none handed in (other tools) no car is far.
 */
#ifndef I76_FAR_H
#define I76_FAR_H
#include "game.h"

/* the camera record's place and 0x43ca60's +0x18 from the field of view across (radians) and the zoom */
void far_camera(game *g, const float pos[3], float fov, float zoom);
/* 0x4042c0's grade 2 (the port has no far plane in the game logic, so grade 1 is not asked for): 1 when the place
 * is more than more + record +0x18 from the camera */
int far_beyond(const game *g, const double pos[3], float more);
/* 0x42b810 */
int far_car(const game *g, const game_entity *e);
/* every car's dyn_car.far as 0x42b810 answers now - after the steps, for the drivers (0x409020) */
void far_mark(game *g);
#endif
