/*
 * fx.h - explosions and the other one-shot effects of .XDF files (fire, flame hits, bullet and missile hits), rebuilt
 * from I76.EXE (docs/DECOMP.md "Effects"; ASSUMPTIONS.md lists what is not traced).
 *
 * An .XDF (BWD2: XDFC, XGEO) is loaded by 0x493210: XDFC's ten words (+0 the frame count, +0x18 a time, +0x1c the
 * damage, +0x20 the radius) and XGEO's part records (100 bytes each, count x 3 detail levels; every retail effect has
 * one part, identity matrix, class 0x34). Without a parent (0x453f50) the effect goes into a 113-slot table keyed by
 * the 8-character name of its first model (X1_BLDX1 for xbldx1.xdf; the first file to bring a name keeps it). Three
 * are loaded at the start (0x453ed0: xcarx1, xbldx1, xcars1); a weapon's ORDF and a structure's SDFC load theirs
 * and keep the key.
 *
 * 0x4540d0(key, source, x, y, z, holder) starts one: an entity of class 0x34 with flags 0x40, the effect's model, at
 * (x, y, z) with the identity matrix, under the effects list; the model's first face texture that has a .TMT
 * (0x482ea0) is swapped (0x47bb20, 0x47c200) through the TMT's frames, one every 0.1 s (0x47eb50(ent, tex, 0.1, 0,
 * frames, 0x454510), stepped by 0x47ec60 from 0x47e9a0 each frame after the weapons): frame k shows from 0.1 k s after
 * the start, and once the last frame has had its 0.1 s 0x454510 takes the effect away. Flag 0x40 makes the drawing
 * (0x434a40) turn the model about the vertical to face the camera (the matrix 0x407550 builds at 0x58c4a0 from the
 * camera's forward axis: rows (b, 0, -a), (0, 1, 0), (a, 0, b) with (a, b) = -(fwd.x, fwd.z) normalised, (0, -1) if
 * shorter than 1e-5); otherwise it is drawn as any model (vertex shades 0x43aa90, the face's flags). With damage it
 * also hurts the cars about it (0x46a3e0: proj.c). By night it adds a point light of radius 20 (0x43a1f0) - the port
 * has no point lights.
 *
 * Who starts them: the projectiles' hits (0x45c950: ORDF names by what was hit) and the flame stream (0x46d3d0) in
 * proj.c, a car's wreck (0x42c580: x1_carx1 at the car), a destroyed structure (0x430900 / 0x430e40: the SDFC's
 * effect, or x1_bldx1 for "null", at the object's part flagged 0x1000000 when a part straight under the object goes;
 * and for each destroyed part flagged 0x400000 x1_bldx1, else 0x800000 x1_cars1, at the middle of the bottom of its
 * box).
 *
 * The cars' smoke (0x42d230, 0x46e170 .. 0x46e830): after damage a car under 75 % health (0x40aae0) gets an emitter -
 * white puffs above 60 %, grey above 40 %, black below - that puts out two particles a frame near its back (the VGEO
 * part of class 67); each lives 20 frames, starts with the car's velocity and 1.2 up, loses a quarter of its speed
 * along the car's way and wobbles by a fractal table (0x451510), and is drawn within 60 of the eye as a 0.8-wide screen
 * square of its level's and age's picture through the mission's TBL (kind 0x8c, 0x442d90). The wreck stops it.
 */
#ifndef I76_FX_H
#define I76_FX_H
#include "swr.h"

struct game;
typedef struct fx_sys fx_sys;

fx_sys *fx_new(struct game *g);
void fx_free(fx_sys *f);
/* 0x47e9a0 -> 0x47ec60: every effect's frames, once a frame after the weapons (game_tick) */
void fx_tick(struct game *g, float dt);
/* 0x4540d0's picture for the effect a .XDF file brings (loaded on first use, 0x493210); 1 if one was started */
int fx_spawn_xdf(struct game *g, const char *xdf, const float pos[3]);
/* the same by the table's key (the effect's first model, e.g. "x1_carx1"); 0 if no loaded effect has that key */
int fx_spawn_key(struct game *g, const char *key, const float pos[3]);

/* the hooks: 0x429eb0 / 0x42a5d0 -> 0x42d230 after car ent took damage: its smoke by its health */
void fx_car_damaged(struct game *g, int ent);
/* melee.c: the entity's slot holds a new car - no smoke */
void fx_car_reset(struct game *g, int ent);
/* 0x4540d0 with damage by the table's key (debris.c: a wreck's x1_cars1) */
void fx_explode_key(struct game *g, const char *key, const float pos[3]);
/* 0x42c580's explosion for car ent (picture and damage, at the car); its smoke stops */
void fx_car_wrecked(struct game *g, int ent);
/* 0x430900 / 0x430e40: structure ent's object went with its part (the SDFC's effect at the 0x1000000 part) */
void fx_structure_object(struct game *g, int ent);
/* ... and part k (group 0) of it was destroyed (x1_bldx1 / x1_cars1 by the part's flags) */
void fx_structure_part(struct game *g, int ent, int k);

/* the harness */
typedef struct { int started, live, ended, defs; } fx_stats;
void fx_get_stats(const struct game *g, fx_stats *out);
/* a live effect k (0 ..): its key, position and frame; -1 past the end */
int fx_get(const struct game *g, int k, char key[9], float pos[3], int *frame);
#endif
