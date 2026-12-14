/*
 * ai_aim.h - the aim tests of 0x413b10 that 0.13.0 left out, and the computer's radar targets, rebuilt from I76.EXE
 * (docs/DECOMP.md "The aim tests by family"). ai_combat.c's aim switch (0x413b10's table at 0x414d0c) calls in here.
 *
 * 0x413b10 (shooter, target, skill +0xa828, skill +0xa824, slot, list, slot record {+0 GDFC index, +4 family,
 * +0x14 speed}, the gun's world matrix from 0x4551d0 {fwd +0x18, position doubles +0x28}):
 *   family 3, mortars (0x413b64):
 *     index 3 (ezk mortar): rand % 1000 + rand % 1000 must not be over skill +0xa828 x 3500; the shot taken as 500 a
 *       second along the car's nose (its tail when the gun's forward axis points backwards, dot <= 0), without the
 *       car's own motion; the time it passes closest to the target (0x4139f0 inlined) must be 0 .. 0.2 s, and the
 *       target where it will be then (0x413810) within 20 of the shot then, in x and z
 *     index 0 / 1 / 2 (HE / WP mortar, cluster bomb): the target where it will be in k = 0.3 / 0.25 / 0.4 s (0x413810)
 *       within sqrt(400 / 400 / 150) in x and z of the car's place + 80 x the gun's forward axis + the car's velocity
 *       x k. No skill roll, no line of sight
 *     any other index (the howitzer, 13): "Unknown mortar type" (0x4a9380) and the test goes on with values never set
 *       - the port says no
 *   family 4, indices 1 - 3 and 11 - 13 (0x413fd7; the byte table 0x414d34 sends 4 - 10 to the guns' test):
 *     rand % 5000 must not be over skill +0xa828 squared x 1000; the target's bounding-sphere centre (0x4223e0 ->
 *     0x424130) within 250 of the muzzle and not on it (distance^2 0.0001 or more); the line to it within acos 0.85
 *     of the gun's forward axis (acos 0.95 within 25); a heat seeker (index 1 or 11) also wants the target's nose
 *     along the gun's axis or against it (|dot| over 0.75, over 0.7 within 25); then a clear line (0x413570)
 *   family 5, flame (0x414288): the target's place within 20 of the car's (3D), and the line from the muzzle to the
 *     target's bounding-sphere centre, divided by that distance (not its own length), over 0.6 along the gun's
 *     forward axis; on the same spot (distance^2 under 0.0001): yes
 * 0x420170 (from 0x4202d0, the radar entity's class function - class 34, row 15 of 0x4d3c20, slot +0x10, run every
 *   frame by 0x425b00 for each - for a car other than the player's in a single-player game): the radar's target
 *   (+0x54, which 0x421ba0 reads: turrets 0x455560, radar missiles 0x458710) is, while the player's car does not
 *   jam (0x421e30) - for a class-8 object not destroyed (entity flag 0x200), the player's car (the record 0x5ad1a0
 *   that its set-up 0x428910 points at the player); for any other car, its driver's order target (+0xa9b4, which
 *   0x40cc10 sets on every order) - and none otherwise.
 */
#ifndef I76_AI_AIM_H
#define I76_AI_AIM_H

#include "game.h"

int aia_mortar(game *g, int ei, int ti, float skill_d, const combat_gun *gun);   /* 0x413b64 */
int aia_guided(game *g, int ei, int ti, float skill_d, const combat_gun *gun);   /* 0x413fd7 */
int aia_flame(game *g, int ei, int ti, const combat_gun *gun);                   /* 0x414288 */
/* 0x4223e0: the target's bounding-sphere centre in the world (0x424130's point) */
void aia_centre(const game *g, int ti, float out[3]);
/* once a frame (after the player's radar, before the weapons): 0x420170 for every car but the player's.
 * aiclear2: it runs as the original's does - aia_radars is set from the start (i76sim -noradars clears it, for the
 * harness only). The computer's turrets track their targets (turret.c turns any car's turret toward its radar
 * target) and their radar missiles home; see docs/DECOMP.md */
extern int aia_radars;
void aia_radar_tick(game *g);
/* for the harness: trigger pulls the aim tests of this file have said yes to, by family (3 mortar, 4 guided, 5 flame) */
long aia_yes(int family);

#endif
