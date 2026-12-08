/*
 * light.h - night lights, as I76.EXE keeps them (0x43a0d0 .. 0x43aa90; docs/DECOMP.md "Night lights"):
 *
 *   0x43a1f0 adds a light to the list at 0x550ff4 (0x6c bytes a record, at most 0x200) - only when the time of day's
 *            entry is a night one (its first word not 1); 0x43a400 takes one away.
 *   0x43a4d0 (each frame) puts the lights that are on and near enough to the view in the visible list (0x550f94, at
 *            most 24).
 *   0x43a7c0 (each object drawn) picks up to four of those for the object (0x550f80) by their strength at its place.
 *   0x43aa90 (each model) adds them to its vertices' shade at night.
 *
 * Who adds lights in the original: explosions (0x4540d0, range 20), effects with a light (0x454940, 25),
 * projectiles whose type's +0x40 is set (0x458f40 -> 0x458c50: kinds 2, 3, 4, 5, 7, 8, 17; range 25), flame streams
 * (0x46d090, range count + 1) and a definition's LOBJ chunk (0x4934c0; no retail file has one). All of them make
 * point lights; the spot-light path (record +4 bit 0) is rebuilt but nothing in the retail game uses it.
 *
 * The port's lights live in world space: the original keeps each light on an entity (+0) at an offset (+0x20) and
 * works out its world (+0x54) and eye (+0x48) places every frame; the shading sums are the same in either space.
 */
#ifndef I76_LIGHT_H
#define I76_LIGHT_H
#include <stddef.h>
#include <stdint.h>

#include "swr.h"

#define LIGHT_MAX     512   /* 0x43a1f0: cmp 0x200 */
#define LIGHT_VISIBLE 24    /* 0x43a4d0: 0x550f94 .. 0x550ff4 */

typedef struct {
    int   spot;        /* +0x04 bit 0 (bit 3: on - every port light is on) */
    float exponent;    /* +0x08: floor(-0.69315 / ln((1 + cos angle) / 2)), the spot's falloff */
    float inv_r2;      /* +0x0c: 1 / range^2 */
    float range;       /* +0x10: at least 20 */
    float dir[3];      /* +0x14 / +0x30: the spot's direction in the world, negated as the original stores it */
    float pos[3];      /* +0x54: where it is in the world */
} light_rec;

typedef struct {
    int       day;              /* the time of day's first word (0x4d6858): 1 = no lights at all */
    int       n;                /* 0x550f74 */
    light_rec rec[LIGHT_MAX];
    int       nvis;             /* 0x550f78 */
    int       vis[LIGHT_VISIBLE];
    int       nsel;             /* 0x550f7c */
    int       sel[5];           /* 0x550f80 */
} light_set;

/* 0x43a0d0 / 0x43a1c0: an empty list for the time of day */
void  light_init(light_set *L, int day);
/* 0x43a1f0: spot 0 = a point light (dir unused); angle is the spot's half angle. -1 if not added (day, list full) */
int   light_add(light_set *L, int spot, float range, float angle, const float dir[3], const float pos[3]);
/* 0x43a4d0: the frame's visible lights for this camera (picture w x h, far distance) */
void  light_frame(light_set *L, const swr_camera *c, int w, int h, float far);
/* 0x43a7c0: the lights for an object at pos */
void  light_pick(light_set *L, const float pos[3]);
/* 0x43aa90's night half for one vertex: sun is the moon's share max(0, -(n . light) x strength), n the vertex
 * normal as the GEO stores it (pointing into the model), both in the world. Returns the shade, at most 1 */
float light_shade(const light_set *L, const float v[3], const float n[3], float sun, float ambient);

/* the VDF's VLOC records (0x4857d0: u32 type, float right[3], up[3], fwd[3], pos[3]): the first of a type, as rows
 * right, up, fwd, pos into m. -1 if there is none */
int   light_vloc(const uint8_t *vdf, size_t len, uint32_t type, float m[12]);

/* the game's side (light_game.c), once a frame after the weapons: 0x42d660 for every car (its light parts and its
 * headlight mask), and the frame's lights from the projectiles (0x458f40's) */
struct game;
void  light_tick(struct game *g);
#endif
