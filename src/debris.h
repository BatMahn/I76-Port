/*
 * debris.h - the rest of the damage pictures, rebuilt from I76.EXE (docs/DECOMP.md "Damage skins, debris and muzzle
 * flashes"; ASSUMPTIONS.md lists what is not traced).
 *
 * Damage skins (0x429eb0 -> 0x42d010, 0x42c4b0, 0x482f20, 0x47db20, 0x47c200). After a car's side (0 front, 1 left,
 * 2 right, 3 back, 4 top) took a blow, h = the lesser of its armour and chassis shares (0x42d010) gives a level: 0
 * above 0.75, 1 above 0.5, 2 above 0.25, else 3; the wreck (0x42c580) gives every side level 4. The side's body part
 * (0x4d5428: front the VGEO part of class 65, left and right 66, back 67, top 68 - vehicle +0x408 .. +0x414 by
 * 0x485ac0) and everything under it takes model state 0, 0, 1, 2, 3 for levels 0 .. 4 (VGEO group = detail x 4 +
 * state; state 3 is the burnt hulk, its other parts "null"), and the side's paint slots on that part (0x4d5470: front
 * "V1 FT FT/LF/RT/TP/UN", "V5 FT TP"; left "V1 MD LF"; right "V1 MD RT"; back "V1 BK BK/LF/RT/TP/UN"; top "V1 TP TP")
 * show frame 0, 1, 1, 2, 3 of the slot's .TMT (the VTF's table: e.g. pp11ftf1, pp12ftf1, pp13ftf1, pp11bdy1).
 * Wheels (0x42bf90 -> 0x42c4b0(slot + 5)): a wheel at a quarter of its hit points or less, and every wheel of a
 * wreck, takes its WDF's destroyed state (and plays tblow.wav, 0x4301a0).
 *
 * Debris. Every blow with a point on a car that is not dead throws CHUNK4.GEO from the point (0x429eb0 -> 0x45c780:
 * up 5, life 2.5 s). A wrecked car (vehicle flags 0x8000 without 0x4000) runs 0x42c580's tail once per control step
 * (0x42b830) until its +0x450 (10 s from the wreck) runs out: rand() & 15 picks 0 a wheel off (slots 0 - 4: 0x45b760,
 * 8 outwards and 2 up in the car), 1 a weapon off (not drawn by the port: nothing), 2 / 3 each part straight under
 * the car with a chance of one half throws one of its VCHK pieces (0x45b3f0: up 10, the piece's "VC C<n> TP" /
 * "V1 BO DY" face textured with the VTF's .MAP n / 12), 4 / 5 CHUNK1 or CHUNK2 from the car (up 15, life 15 s), 6 / 7
 * x1_cars1 at a random point under the car's middle (0x4540d0, with its damage); 8 - 15 nothing. A destroyed
 * structure part throws all its SCHK pieces at once (0x430900 / 0x430e40 -> 0x45b0a0). Every piece is a class-53
 * flying piece (0x4617e0: velocity + 10 x and spin 20 x entries of 0x461750's table; 0x45bca0: gravity 9.8, bounces
 * quartered, gone after its life - 15 s unless given - or on a bounce that goes up), at most 150 (0x45ada0).
 *
 * Muzzle flashes (0x4863d0 -> 0x493300 -> 0x454860; 0x458710 -> 0x454940, 0x454a60). A gun whose GDF names an .XDF
 * (xmuzz1) has the effect's detail-0 parts hidden under its muzzle; each firing shows them and steps the first
 * child's .TMT one frame every 0.1 s (0x47eb50) through XDFC +0's count, then hides them again.
 */
#ifndef I76_DEBRIS_H
#define I76_DEBRIS_H
#include "swr.h"

struct game;
typedef struct debris_sys debris_sys;

debris_sys *debris_new(struct game *g);
void debris_free(debris_sys *d);
/* melee.c: the entity's slot holds a new car - its skins and tail as made */
void debris_vehicle_reset(struct game *g, int ent);
/* once a tick after the effects: the wrecks' tails (0x42b830 -> 0x42c580(ent, 0)), the flying pieces (0x45bca0), the
 * flashes' frames */
void debris_tick(struct game *g, float dt);
/* fx.c's overlay: the flying pieces and the muzzle flashes */
void debris_draw(struct game *g, swr_target *t, const swr_camera *c, float radius);

/* hooks. combat.c 0x429eb0: a blow at point (in the car) - CHUNK4; and side's skin by its share h (0x42d010) */
void debris_hit(struct game *g, int ent, const float point[3]);
void debris_side(struct game *g, int ent, int side, double h);
/* wreck.c 0x42bf90: wheel slot (0 .. 5) took damage, hp of hp_max left */
void debris_wheel(struct game *g, int ent, int slot, int hp, int hp_max);
/* wreck.c 0x42c580(ent, 1): the wreck - every side level 4, and the tail for 10 s */
void debris_car_wrecked(struct game *g, int ent);
/* heli.c: 0x45c780(name, at, v, life) - a CHUNK piece */
void debris_chunk(struct game *g, const char *name, const float at[3], const float v[3], float life);
/* fx.c 0x430900 / 0x430e40 -> 0x45b0a0: structure ent's part k (its index in the SDF's group 0) was destroyed */
void debris_structure_part(struct game *g, int ent, int k);
/* combat.c 0x458710 -> 0x454940: weapon w (0 ..) of ent fires; xdf the GDF's muzzle flash, m the muzzle in the car */
void debris_muzzle_flash(struct game *g, int ent, int w, const char *xdf, const float m[12]);
/* fidrender: flash k's world place while shown (0 shown, 1 not, -1 past the last) - its night light (light_game.c) */
int debris_flash_get(const struct game *g, int k, float pos[3]);

/* the harness */
typedef struct { int pieces, live, chunks, wheels_off, thrown, structure_thrown, flashes, skins, wheel_states, tails; } debris_stats;
void debris_get_stats(const struct game *g, debris_stats *out);
/* a car's skin levels per side (-1: never set) and wheels' states; 0 if ent is no car */
int debris_skin(const struct game *g, int ent, int level[5], int wheel[6]);
#endif
