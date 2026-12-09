/*
 * turret.h - weapons on turrets (GDFC index 10 and up), rebuilt from I76.EXE (docs/DECOMP.md, "Turrets").
 *
 * The model. A weapon's .GDF builds, under a new entity at the hardpoint (0x486ac0 / 0x4863d0: W+8, its matrix the
 * VDF HLOC frame), the GGEO part group of the hardpoint's type - a turret's index >= 10 makes the type 3, so groups
 * 6 / 7 / 8 (detail levels; 0x486db0) - and the muzzle (W+4, class 0x29) as a child of the deepest part, placed so
 * that its frame is GPOF record 2 in the hardpoint's (0x486db0 -> 0x4527c0 with the inverse of the parts' chain).
 * Every turret GGEO on the disc has two class-63 parts: a base ("..T11TU", under WORLD) and a gun ("..T11GN", under
 * the base). 0x457160 then puts a new entity "wpns" between them (class and flags of the base): identity rotation,
 * the gun's x and z as its place; the gun keeps only its y. That new entity turns about its own up axis (yaw), the
 * gun about its own right axis (pitch); the base and the car never turn. The muzzle is the gun's child, so the
 * shots (0x459e40 takes the muzzle's world matrix, 0x42e6d0) leave along wherever the gun points.
 *
 * The turning (0x455560, from 0x455d90 every frame before the weapons fire): for each weapon on a hardpoint of
 * type 3 whose car's weapon set has a row selected (set +4 >= 0) and whose chain from W+8 down the first children
 * holds three class-63 entities (base, yaw, gun):
 *   - the aim, a unit vector in the gun's frame: with a radar target (0x421ba0), the target's bounding-sphere centre
 *     (0x424060's record +4) in the target's frame placed where the target will be (0x413810) after t = when a shot
 *     from the gun (velocity: the gun's forward axis x GDF speed + the car's velocity) passes closest to it
 *     (0x4139f0), t kept within 0 .. 5; without one, back to rest: (-yaw.fwd.x, -gun.fwd.y, yaw.fwd.z) of the two
 *     local matrices (not normalised);
 *   - the step: dt x (W+0xc / T+0x5c, the weapon's hit points left over its full; 1 in multiplayer) x 1.5 a frame
 *     (x 6 for a class-9 car), the frame's time 0x450f30;
 *   - yaw: a = atan2(x, z) when x^2 + z^2 > 0.001 (else a = x^2 + z^2 itself); turned by +-step towards it, no
 *     overshoot; the yaw entity's matrix becomes R(c, -s; s, c in x-z) x it; its right and forward x and z are
 *     rescaled by 1 / sqrt(right.x^2 + right.z^2) when that is over 1.001;
 *   - pitch (not for family 3 index 13 - the howitzer - and only while |a| < pi / 2): p = asin(y), stepped the same
 *     way about the gun's right axis; refused when the result's up.z is 0.95 or more in size (about 71.8 degrees);
 *     up and forward y and z rescaled by 1 / sqrt(fwd.y^2 + fwd.z^2) when over 1.001;
 *   - on target (W+0x3c = W+0x40 = 1; 0x4551d0 hands it on as its +0x48): |a| and |p| under 0.0349066 (2 degrees)
 *     - nothing the port rebuilds reads it;
 *   - 0x421df0 gives the radar the gun's world matrix (radar.c's radar_gun; the radar camera that looks through it,
 *     0x4210b0, is not rebuilt).
 *
 * Whose turrets turn. The player's: the weapon set's selected row comes from the weapon groups (0x457df0 /
 * 0x458030, not rebuilt) - the port takes it as always selected. The computer's drivers: 0x408ac0 (every frame,
 * from 0x401290) -> 0x4089d0 sets it (0x456810) for every turret of a car that is not the player's. The radar
 * target of a car is set only by the player's keys (0x481d00 -> 0x4218a0 / 0x421760 / 0x421540 / 0x421640) and by
 * the network (0x42ac90, 0x466980) - and (aimtests) every frame by 0x420170 for every other car: its driver's
 * order target, the player's car for a class-8 object (ai_aim.h). The port holds 0x420170 back (i76sim -radars), so
 * there a driver's turrets go back to rest and stay there, and its aim test (0x413b10) sees the gun at rest - a turret
 * car fights like one with a gun that points ahead. The port's radar target is proj.c's: radar.c sets the player's
 * from the radar keys (radar.h), ai_aim.c the other cars' (held back), the harnesses any car's
 * (proj_set_radar_target).
 */
#ifndef I76_TURRET_H
#define I76_TURRET_H
#include "defs.h"

struct game;
typedef struct turret turret;

/* the turret of entity ent's weapon (its .GDF file gdf, already loaded as d) on a hardpoint whose frame in the car is
 * hard[12] (right, up, fwd, pos); its base and gun models are added to the entity's scene object. NULL if the GDF
 * has no turret parts (the original then never turns it) */
turret *turret_new(struct game *g, int ent, const char *gdf, const gdf_def *d, const float hard[12]);
void    turret_free(turret *t);
/* 0x455560's factor: the weapon's hit points over its type's (W+0xc / T+0x5c; 1 until set) */
void    turret_wear(turret *t, float share);
/* 0x455560 for one weapon, this frame: turn the gun (dt the frame's time); gun[12] gets the muzzle's frame in the
 * car (what combat.c fires from). Returns 1 when on target */
int     turret_frame(struct game *g, turret *t, float dt, float gun[12]);
/* the muzzle's frame in the car now (right, up, fwd, pos) */
void    turret_gun(const turret *t, float gun[12]);
/* for the harness: the yaw (radians, + to the right) and pitch (+ up) of the gun in the hardpoint's frame */
void    turret_angles(const turret *t, float *yaw, float *pitch);
#endif
