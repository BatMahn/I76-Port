/*
 * proj.h - the projectile kinds 0.8.0 fired into nothing: rockets, missiles, mortars, the cluster bomb, droppers (oil
 * slick, fire, mines, blox) and the explosions they end in, rebuilt from I76.EXE (docs/DECOMP.md "Projectiles";
 * ASSUMPTIONS.md lists what is not traced). combat.c keeps the weapons (0x458340), the shot request (0x458710) and the
 * bullets (kinds 1, 6, 18: 0x4609d0) and calls in here.
 *
 * A projectile (0x458f40) is a record of the shooter (+0xc), the target (+0x10), its velocity in its own frame
 * (+0x14: (0, 0, speed) at launch; 5 for kinds 14 - 16 and 19), the type's ORDF +4 (+0x38, the speed it tends to),
 * the shots it stands for (+0x3c), the distance flown (+0x40) and its damage (+0x44), and an entity whose matrix is
 * its frame. It starts at the muzzle (0x459e40: the gun's matrix, a random turn of up to the GDF's spread, GDFC
 * +0x62, degrees, and a nudge along its axis), moved back by the car's velocity times the part of the frame still
 * to come; the car's velocity is NOT added to the projectile's. Every frame it lives dt less and runs its kind's
 * update (0x459b50):
 *   2       0x45f8b0  rocket: the speed goes toward ORDF +4 (by (ORDF4 - v) x dt / 2), the pull of ORDF +8 x 9.8
 *   4, 7    0x460f40  mortar: the same with (ORDF4 - v) x dt, pull 4 x 9.8 = 39.2 down
 *   5       0x461340  cluster bomb: a mortar; where it lands 8 - 11 bomblets (0x45e4e0) go off around it over 1.8 s
 *                     (0x45e620)
 *   3       0x460480  heat seeker: aimed straight at its target every frame while the lock holds (0x46add0: the
 *                     missile's and the target's headings within acos 0.84 of each other, or of opposite ones), else
 *                     a new one is sought (0x46ae70: the nearest car within 650 and 20 degrees of its heading that
 *                     the lock would hold for)
 *   8       0x45fce0  radar missile: turns toward the shooter's radar target by at most 0.75 x the sine of the error
 *                     (capped at 0.052, 0.259, 0.342 rad a frame below 15, 150 and beyond flown), keeps 0.5 over the
 *                     ground
 *   12, 17  0x45f100 / 0x45f260  oil slick / fire on the ground: a 1-unit probe upwards every frame for its life; a car
 *                     on oil loses its grip (vehicle flag 0x400 for 2 s, 0x42d3e0 / 0x42b830)
 *   14-16, 19  0x45e720  dropped mines and blox: fall, lie still, and go off under a car (0x475db0 throws it)
 * Hits go through 0x46a9b0 (combat_probe: the damage of the GDF on the first thing in the path, the shooter passed over
 * for the first 70 flown / 2 s lying) and the ground (0x45cfd0); a hit spawns the ORDF's effect for what was hit
 * (0x45c950) and an effect whose .XDF has damage (XDFC +0x1c) hurts every car whose bounding circle reaches within its
 * radius (XDFC +0x20) in x and z by that much, of damage type 2, no falloff (0x4540d0 -> 0x46a3e0 -> 0x4543a0).
 *   9 - 11  the flame stream (flamethrower, gas launcher, napalm / Pyro-Tomic): no projectile but a record per gun
 *           (0x46d090 / 0x46d160, 16 of them) that grows a segment for each shot, to 19, and loses 2 a frame when
 *           the gun is not firing (0x46d300). Each frame (0x46d3d0) its points are laid from the gun's muzzle along
 *           the gun's forward axis, 1 apart, dropping 0.65 x 9.8 x t^2 (t: up to one frame's time) and drawn toward
 *           last frame's tip by (l / (n + 1))^2 x dt x 0.85; from the second point on each is tested (0x46a6d0:
 *           every object whose bounding sphere comes within 1 of it and whose shape the path from it, away from the
 *           muzzle, by its distance from the muzzle, enters) and burns what it meets for max(1, ftol(GDF damage x
 *           frame time)) of damage type 4 (0x45db40); once something is met the points after it bunch up (1/8 step)
 *           and each puts the ORDF's car effect (xflht1.xdf: no damage) there.
 *           The stream's picture (0x46d3d0's second half) is flame.c's (flame.h).
 * NOT rebuilt: the dropped objects' bouncing (0x45f390).
 */
#ifndef I76_PROJ_H
#define I76_PROJ_H
#include "combat.h"
#include "defs.h"
#include "swr.h"

typedef struct proj_sys proj_sys;

proj_sys *proj_new(struct game *g);
void proj_free(proj_sys *p);
/* combat_tick's hooks: the frame's time first, then (after the weapons) every projectile of proj.c's */
void proj_begin(struct game *g, float dt);
void proj_tick(struct game *g, float dt);
/* 0x458710 -> 0x458f40 for kinds other than 1, 6, 18: n shots from the gun gm (in the car: right, up, fwd, pos) of
 * car ent; t: the part of the frame after they went */
void proj_fire(struct game *g, int ent, const float gm[12], const gdf_def *d, int n, float t);
/* 0x459e40 + 0x458f40's start for combat.c's bullets: the projectile's frame m (rows right, up, fwd) and position */
void proj_muzzle(struct game *g, int ent, const float gm[12], const gdf_def *d, float t, float m[9], float pos[3]);
/* 0x458340: the gap between drops of kinds 12 and 17 at the car's speed (gap: 1 / rate) */
float proj_drop_gap(struct game *g, int ent, float gap);
/* 0x42d3b0(vehicle, flags, t): the vehicle record's +0x450 timer = t and +0x454 |= flags | 0x80000000 (special.c's
 * nitro) - 0x42b830 (proj_begin) clears them when it runs out */
void  proj_car_timer(struct game *g, int ent, unsigned flags, float t);
/* the radar's target of a car (0x421ba0), which kind 8 flies at: radar.c sets the player's (the radar keys), the
 * harnesses any car's */
void proj_set_radar_target(struct game *g, int ent, int target);
/* turret.c: that target, -1 none */
int  proj_radar_target(const struct game *g, int ent);

/* 0x4540d0 (with 0x46a3e0's damage) for an effect started elsewhere (fx.c): the .XDF file, the attacker (-1 none) */
void proj_explode(struct game *g, const char *xdf, int attacker, const float at[3]);
/* 0x4609d0 -> 0x45c950 for combat.c's bullets: the type's effect for class cls (-1 the ground) two units back from
 * where the step from `from` hit, at `at` */
void proj_bullet_hit(struct game *g, const gdf_def *d, int attacker, const float from[3], const float at[3], int cls);
/* fx.c's overlay: the flame streams' pictures as last laid (flame.c: 0x46d3d0's second half) */
void proj_flame_draw(struct game *g, swr_target *t, const swr_camera *c);

/* the harness */
typedef struct {
    int fired, live, hits, ground, expired, explosions, area_hits;
    long area_damage;
    int flames, flame_segments, flame_hits;   /* flame streams alive, their segments, objects burnt (a frame each) */
    long flame_damage;
} proj_stats;
void proj_get_stats(const struct game *g, proj_stats *out);
/* every projectile's start, end and hits on stdout */
void proj_trace(struct game *g, int on);
/* dash.c's PRESET_VIEW_5 (0x406d40): the player's last shot of kinds 2 - 5, 7, 8 while it flies (0x45c910), as a
 * handle, -1 none; and a shot's frame by handle (rows right, up, fwd, then the position), -1 once it is gone */
int proj_camera_shot(const struct game *g);
int proj_shot_frame(const struct game *g, int shot, float m[12]);
/* a live projectile k (0 .. ): its kind, position and distance flown; -1 past the end */
int proj_get(const struct game *g, int k, int *kind, float pos[3], float *travelled, float *age);

/* combat.c's ways in (combat.c) */
proj_sys *combat_proj(struct game *g);
int  combat_probe(struct game *g, int kind, int shooter, int damage, unsigned types, const float pos[3], float end[3],
                  float dt, int ignore, int *hit, int *hit_class);
int  combat_load_weapon(struct game *g, int ent, int k, const char *gdf);
void combat_damage(struct game *g, int target, const dmg_info *D, int attacker, const float vel[3], const float normal[3],
                   const float point[3]);
int  combat_sweep(struct game *g, int i, const float p0[3], const float v[3], float dt, float *when, float lp[3], int *part);
void combat_hurt(struct game *g, int target, int part, const dmg_info *D, const float point[3]);
#endif
