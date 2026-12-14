/*
 * sact.h - the mission script's remaining world actions (cases of the action switch 0x40d0d0, docs/DECOMP.md
 * "Mission script"), rebuilt in the "missions3" pass, with the per-frame code behind them:
 *
 *   destroy on a structure (case 50 -> 0x40b110 -> 0x430750): the object's own record - hit points 400 from the
 *     class's allocator 0x4306a0, never the part records' - takes a collision (type 8) of its hit points + 1 through
 *     the class's damage function 0x430900, which quarters a collision for class 2: so a class-2 object (a building)
 *     comes off 100 points a call and stands; classes 3, 11, 12 go (entity flag 0x200, every part with it, 0x430e40);
 *     class 4 (signs) has its own damage function, 0x434950 - not followed. Either way 0x430750 then sets off the object's explosion (the SDFC's effect at its part flagged
 *     0x1000000, not for class 3) and its sound (the SDFC's, else event 7).
 *   triggerGate (case 63 -> 0x40b600): the first class-7 entity in the object's tree (0x42e970) is set moving
 *     (record +0x90 = 0, 0x433130). A class-7 part (0x494790 -> 0x4330e0) keeps its SDF record's +104 offset and
 *     +116 time; its set-up (0x432b90) turns the offset into the far end in its parent's space (0x452740) and the
 *     time into a rate (1 / time). Every frame (0x432c70, class 7's slot +0xc) a moving gate goes the fraction
 *     f = frame time (0x450f30) x rate of the way there, axis by axis (to the end at once when f < 0 or f > 0.95 or
 *     the axis is within 0.005); within 0.2 on all three it stops, at the end, and the ends swap - the next trigger
 *     takes it back. A class-7 object (T12's bcaikgat) takes over its class-7 child's record and moves whole.
 *   setHeliHeight (case 68 -> 0x40b340 -> 0x4328f0): class 9 only; the vehicle's +0x508 record +0x14 = height,
 *     and a positive height clears vehicle flag 0x80 - heli.c's record (heli_set_height), read by the flight 0x431de0.
 *   setArtillery / setArtilleryRate (cases 93 / 94 -> 0x429080 / 0x4290a0): the +0x508 record's +0x4c (on, 1 at
 *     creation by 0x4288c0) and +0x50 (rate, 5). The class-8 guns' firing at the player that reads them
 *     (0x428e80) is rebuilt here: each live class-8 object with +0x4c on asks its first weapon's aim test at the
 *     player's car (0x413b10 with both skills 1) every frame at rate 1, else 1 in 2 x rate - 2 frames.
 *   camPosDir / camTransDir (cases 57 / 60 -> 0x453440) and camF12 (case 59 -> 0x4537a0): the script's cameras.
 *   control / controlAll / driveControl / controlDone (cases 71 - 74 -> 0x41aaa0, 0x41a900, 0x41ab50, 0x41abf0): a
 *     queue of control settings in the driver's record, taken one a frame.
 *   nearestBlg (case 24 -> 0x40b190): the nearest live structure.
 *   playMovie (case 51 -> 0x44e6e0): the movie's name is kept (sact_movie) for a front end to play (tools/i76.c's
 *     script_movie; i76sim goes on, which is what the original's game sees: its clock stands while a movie plays).
 */
#ifndef I76_SACT_H
#define I76_SACT_H
#include "swr.h"

struct game;
typedef struct sact_sys sact_sys;

sact_sys *sact_new(struct game *g);
void sact_free(sact_sys *s);
/* the script's world action id with argc arguments: the result flag, -1 to leave it, -2 not one of these */
int  sact_action(struct game *g, int machine, int id, int argc);
/* once a frame: the moving gates (0x432c70) */
void sact_tick(struct game *g, float dt);
/* the script cameras of this file (game.h cam_mode 4: camF12, 5: camPosDir / camTransDir): 1 if it set cam */
int  sact_camera(const struct game *g, swr_camera *cam);
/* driveControl drove the car this frame (0x409bc0 / 0x505494): the keys leave the player's car alone, and the port
 * steps a computer car the driveControl drives even without a driver's order */
int  sact_driven(const struct game *g, int ent);
/* the movie playMovie last asked for ("" none), and forget it */
const char *sact_movie(struct game *g);
/* for the harness: gate k's object, its state (1 at rest, 0 moving) and its place; -1 past the last */
int  sact_gate(const struct game *g, int k, int *ent, int *moving, float pos[3]);
#endif
