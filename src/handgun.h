/*
 * handgun.h - the driver's hand guns, rebuilt from I76.EXE (docs/DECOMP.md "The hand guns").
 *
 * 0x433e40(k, part, car), called by 0x433810 for the car's class 0x20 (k = 1, hand 1, the right) and 0x21 (k = 2,
 * hand 2, the left) parts, makes the hand's weapon with no .GDF behind it - every value is in the code:
 *   - its place: the car's first child of class 0x2b (k = 1) / 0x2c (k = 2) (0x42e970; VDF group 0's `<xx>51GRPF` /
 *     `<xx>51GLPF` records - in every player VDF), hidden (0x42e2d0(part, 1)) and made the weapon's root (class 0x32);
 *     none: a new "handgn" entity under the car turned by R_y(1.53589) / R_y(-1.93732) then R_x(0.0872665) at
 *     (0.41, 1.14, 0.05) / (-0.81, 1.16, -0.12). Under it the muzzle (class 0x29, the identity)
 *   - its group (0x454c20 with a hardpoint record): mount 6 (k = 1) / 5 (k = 2), a = 3 / 4, b = 6 - so W+0x4c is 8 / 0x10
 *   - its type (0x454e20): ".45 Handgun", family 1, index k, damage 1, T+0x5c 45, life 2.5 s, reload 0, rate 3 a
 *     second, burst 1, speed 120, kind 18, T+0x74 0xfffffff, T+0x7c (spread) 0.2; the sound "h45ch.wav" (W+0x2c);
 *     rounds (W+0x18) min(0xfffffff, 0xfffffff)
 *   - its projectile type (0x458c50, keyed by kind 18): speed 120 (+0x34), pull 0 (+0x38), damage types 4 (+0x60),
 *     the effects by what is hit (0x45c950): the ground xbulg1.xdf / wmgr2.wav, a car xbulc1.xdf / wmgr1.wav, a
 *     building xbulb1.xdf / hssr1.wav, the rest hssr2.wav with an .XDF name that 0x433e40 never writes (its fourth
 *     0x493210 call writes the building's slot again) - taken as none (ASSUMPTIONS.md)
 * No muzzle-flash .XDF is made for it (0x433e40 never calls 0x4863d0's muzzle code): the flash is the arm's own
 * picture, row 1 of the hand's .TMT (zsr45101 .. 103), started by 0x433b70 from 0x458710.
 *
 * Firing (0x4577c0, the player's car each frame): unless both hands are put away (0x433c50), groups 0 - 4 are left
 * alone and, for hand 2 then hand 1, a hand held out (0x433cb0) whose shot is not playing (0x433c10 = 0) has its
 * group's (5 / 6) trigger set to weapon_fire while the weapon has rounds (W+0x18 > 0), else cleared.
 */
#ifndef I76_HANDGUN_H
#define I76_HANDGUN_H
#include "defs.h"

struct game;
struct hands;
typedef struct { int mount, a, b; float m[12]; gdf_def d; } handgun_def;

/* 0x433e40 for hand k (1 or 2) from the car's VDF: 0 and *out filled when the VDF has the hand's part (class 0x20 /
 * 0x21); m is the gun in the car (right, up, fwd, pos) */
int  handgun_make(const vdf_def *vdf, int k, handgun_def *out);
/* 0x4577c0's choice: 1 when the groups' path runs (both hands put away, or no hands - g->hands NULL) */
int  handgun_away(const struct game *g);
/* 0x4577c0's hand path: the trigger bits (the car's weapon index k -> bit k) of the hand guns; group5 / group6 the
 * car's weapon index in groups 5 / 6 (-1 none), rounds(k) its W+0x18 */
unsigned handgun_triggers(const struct game *g, int fire, int group5, int group6, int rounds5, int rounds6);
/* 0x458710 -> 0x433b70 for a family-1 weapon of index k */
void handgun_shot(struct game *g, int k);
/* fixes: 0x455560 -> 0x4333f0 for hand gun k of the car, each frame before the weapons fire: the muzzle (W+4, the
 * identity under the root) pitched toward the radar's hand pick (0x421d30(car, 8 / 0x10): radar.h hand[]) - the
 * wanted angle the target's elevation less the gun's (asin of each), held to +-0.174533 (10 degrees), the angle now
 * moved toward it by 4 x dt of the difference (at once under 0.005, or when 4 dt is over 0.95), and back to 0 with
 * no pick. rest is the root in the car (handgun_make's m), m gets R_x(now) x rest (0x451880, 0x4527c0); aim[2] is
 * the muzzle record's +0x40 / +0x44 */
void handgun_aim(struct game *g, int car, int k, const float rest[12], float m[12], float aim[2], float dt);
#endif
