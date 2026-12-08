/*
 * ground.h - the ground under a point: drivable structure surfaces (bridge decks, ramps), else the terrain.
 * Rebuilt from I76.EXE:
 *
 *   0x477290  ground(x, y, z, &height, normal or 0), called by the vehicle step (0x472360), the vehicle set-up
 *             (0x471df0), the wheels (0x42ffb0), flight (0x474400) and others. Each structure on the list at
 *             0x5773bc whose circle in x and z (its collision record's sphere: centre +4 turned into the world by
 *             0x424250, radius +0x10) holds (x, z) is asked for its surface there (0x477620). Of all the surfaces
 *             found, the highest within 3 above or below y wins; failing that, the highest below y (looked for
 *             only while none within 3 has been found); failing both, the terrain (0x491f00 height, 0x491bf0
 *             normal). The terrain is never compared with a structure's surface.
 *   0x477620  a structure's surface at (x, z): the first of its faces (list at record +0x18) whose outline in x
 *             and z holds the point (0x479340); its plane's height there (0x479140: -(a x + c z + d) / b) and its
 *             normal (a, b, c).
 *   0x477200  at an object's creation (0x469c10): an object of class 11 - 13 (0x477600) whose surface list
 *             comes out non-empty (0x4774e0) goes on the front of the list at 0x5773bc.
 *   0x4774e0 / 0x477510 / 0x477570  the surface list: every part (the object's entity tree, +0x64 children,
 *             +0x60 siblings) that has a world mesh (+0x80, built by 0x46b830 / 0x478e70 for parts of collision
 *             kind 0x3000) gives each of its faces whose world normal's y is over 0.4; for a class 12 object
 *             (bridges) only its parts of class 13 (the decks) count. Each face goes on the front of the list.
 *   0x477240 / 0x4775c0  an object's removal takes it off the list (not rebuilt: the port removes no structure).
 *   0x46b280  after a part's state changes (0x430900, 0x4289f0, 0x432ed0, 0x4346b0): 0x4775c0 frees the object's
 *             surface list and 0x4774e0 builds it again from the new models (ground_rebuild); the object stays on
 *             the list at 0x5773bc.
 */
#ifndef I76_GROUND_H
#define I76_GROUND_H

struct game;
typedef struct ground ground;

/* the list of drivable structure surfaces, from the game's entities (after scene_add); NULL if there are none */
ground *ground_new(struct game *g);
void ground_free(ground *gr);
/* 0x477290. gr may be NULL (terrain only) */
void ground_at(const ground *gr, const struct game *g, float x, float y, float z, float *height, float normal[3]);
/* 0x46b280's 0x4775c0 / 0x4774e0: a structure on the list whose parts changed (destroyed: wreck.c) gets its surfaces
 * from its parts' present models - T16's water tower falls into a ramp */
void ground_rebuild(ground *gr, struct game *g, int ent);
/* how many structures and faces are on the list (for tests) */
int ground_count(const ground *gr, int *faces);
#endif
