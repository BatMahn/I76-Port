/*
 * ai_combat.h - the computer's drivers in a fight, rebuilt from I76.EXE (docs/DECOMP.md, "The drivers' combat").
 *
 * The script's `attack` is 0x40cc10(car, target, 0). Behaviour 0 is one of the "combat" kinds (0 - 15 except 7,
 * the byte tables at 0x40d030 / 0x40d04c / 0x40d068); for those the dispatcher takes its row from 0x40cc00, which
 * in the retail game is `return 6`. So an attacking car always runs row 6, and rows 1 - 5, 8 - 15 are reached by
 * nothing (the table still has them). What row 6 pushes:
 *     28  0x4198c0  the target is the player and it already has as many attackers as its +0xa948 allows: wait
 *                   your turn (0x4195f0 / 0x419730 / 0x419910, ending termOndk 0x4198f0)
 *     29  0x419930  the target has been out of sight for 5 s while the player's car jams (vehicle flag 0x40000):
 *                   circle (0x418220, ending termJam 0x4199a0)
 *     20  0x419450  the target is far (over 180, or 30 above / below): search a route to where it is (0x4194f0
 *                   then goto's search 0x41d4a0 and, pushed when found, 21 = goto's route following 0x41d650);
 *                   both end within 180 (termTF 0x4195a0)
 *     16, 17, 18    as every driving row (17 is not rebuilt)
 *     7   0x41a580  now and then, at speed and in a hard turn: a handbrake slide (0x41a6f0, 0x41a760; clsnTime)
 * and its own run (0x417c00 -> 0x41e0d0 with mode 1) and endings: clsnDmg (0x417ad0: rammed this frame), timeUp
 * (0x418260: 20 - 34 s after the row began) and termRW (0x41a7b0: within reach of a target that is not a car).
 *
 * 0x41e0d0 (car, target, mode) is the fighting itself: a byte table at 0x4d2f20 [mode][distance band][where the
 * target is from my nose, in eighths][where I am from its nose, in eighths] picks one of fifteen moves - swerve
 * 45 degrees either way at cruising or full speed, pursue with lead (0x41d900), charge (0x41ddf0), come alongside
 * (0x41df40 with 0x414db0), break away by the side it is not looking at, straight on, brake.
 *
 * Firing (0x40f410, from the dispatcher's tail whenever the car has a target that is not itself): every weapon
 * whose aim test (0x413b10) says yes has its trigger pulled (0x455350). The test by the weapon's family: hand guns,
 * guns and cannons and unguided rockets - where the shot will be when it passes closest to where the target will
 * be, jittered by the shooting skill, within 3 / 6 / 10 of it (by range; 20 for a building) with a clear line
 * (0x413570) and no friend near the line of fire; droppers - the target will be on this spot within 7 s while it
 * is behind. Mortars (0x413b64), guided rockets (0x413fd7) and flame (0x414288): ai_aim.c (ai_aim.h).
 *
 * Also nearestEnemy (0x409590), which the T01 script feeds to attack.
 */
#ifndef I76_AI_COMBAT_H
#define I76_AI_COMBAT_H

#include "game.h"

/* the rows (0x4a9400) */
enum { AIC_ATTACK_ROW = 6, AIC_SLIDE_ROW = 7, AIC_FAR_ROW = 20, AIC_FAR_FOLLOW_ROW = 21, AIC_ONDECK_ROW = 28,
       AIC_JAM_ROW = 29 };

/* row 6 */
void aic_attack_enter(game *g, int ent, int target);     /* 0x417b00 */
void aic_attack_run(game *g, int ent, int target);       /* 0x417c00 */
int  aic_too_many(game *g, int ent, int target);         /* 0x4198c0 -> 28 */
int  aic_jammed(game *g, int ent, int target);           /* 0x419930 -> 29 */
int  aic_far(game *g, int ent, int target);              /* 0x419450 -> 20 */
int  aic_slide_test(game *g, int ent, int target);       /* 0x41a580 -> 7 */
int  aic_rammed(game *g, int ent, int target);           /* 0x417ad0 "clsnDmg" */
int  aic_time_up(game *g, int ent, int target);          /* 0x418260 "timeUp" */
int  aic_term_rw(game *g, int ent, int target);          /* 0x41a7b0 "termRW" */
/* row 7 (ends with clsnTime, 0x418290) */
void aic_slide_enter(game *g, int ent, int target);      /* 0x41a6f0 */
void aic_slide_run(game *g, int ent, int target);        /* 0x41a760 */
/* rows 20 / 21 (runs: goto's 0x41d4a0, 0x41d650) */
void aic_far_enter(game *g, int ent, int target);        /* 0x4194f0 */
int  aic_term_tf(game *g, int ent, int target);          /* 0x4195a0 "termTF" */
/* row 28 */
void aic_ondeck_enter(game *g, int ent, int target);     /* 0x4195f0 */
void aic_ondeck_run(game *g, int ent, int target);       /* 0x419730 */
void aic_ondeck_leave(game *g, int ent, int target);     /* 0x419910 */
int  aic_ondeck_over(game *g, int ent, int target);      /* 0x4198f0 "termOndk" */
/* row 29 */
void aic_jam_run(game *g, int ent, int target);          /* 0x418220 */
int  aic_term_jam(game *g, int ent, int target);         /* 0x4199a0 "termJam" */

/* turret.c: 0x4139f0 (when two moving points are closest) and 0x413810 (where an object will be in t s) */
float aic_closest(const float p1[3], const float v1[3], const float p2[3], const float v2[3]);
void  aic_predict(const game *g, int ent, float t, float out[3]);
/* 0x40f410: pull the trigger of every weapon whose aim test passes */
void aic_fire(game *g, int ent, int target);
/* sact.c: 0x413b10 with given skills (the class-8 guns, 0x428e80) */
int  aic_aim_skilled(game *g, int ent, int target, float skill_d, float skill_c, const combat_gun *gun);
/* 0x413570 for ai_aim.c: a clear line from the car to the target */
int  aic_line_clear(game *g, int ent, int target);
/* aiclear2, for the harness: the fire tests' clear lines asked and refused (shots held back by 0x413570) */
extern long aic_line_asked, aic_line_refused;
/* script actions of the drivers' fight (nearestEnemy); -2 if id is not one of them */
int  aic_action(game *g, int machine, int id, int argc);

/* the port's counters for the harness: frames each road branch of row 28 was wanted (0x41c250 said "same road";
 * 0x41c6b0 / 0x41c3a0 are not rebuilt) */
extern long aic_road_branch_frames;

/* ---- from ai.c (its static helpers, exported for this file) ---- */
void  aic_speed(game *g, game_entity *e, float speed);    /* 0x409cc0 */
void  aic_steer(game *g, game_entity *e, float heading);  /* 0x40a130 */
void  aic_stop(game *g, game_entity *e);                  /* 0x40a500 */
float aic_heading(const game_entity *e);                         /* 0x422020 */
float aic_angle_diff(float a, float b);                                 /* 0x4137c0 */
void  aic_motion(const game_entity *e, float vel[3], float *speed); /* 0x425be0 */
int   aic_rand(game *g);                                          /* 0x496200 */
int   aic_road_of(const game *g, float x, float z);              /* 0x490f80: the nearest road, -1 none */
#endif
