/*
 * scene.h - a mission as drawable things: the terrain, the roads, and every object's models placed in the world
 * (structures from their .SDF, vehicles from .VCF -> .VDF / .VTF / .WDF), with model and texture caches.
 *
 * What it draws is each object's first part group: full detail, intact (detail levels and damage states are not
 * implemented). Colours go through the mission's palette and LUM table as I76.EXE's span drawers do: the terrain as
 * 0x48e8d0's quadtree with its three detail textures, the roads with their .RTM textures, the sky square, the band
 * under it and the sun or moon (0x407b40), models lit per vertex (0x43aa90) with texel 255 transparent where the face
 * asks for it (ASSUMPTIONS.md lists what is still the port's own).
 */
#ifndef I76_SCENE_H
#define I76_SCENE_H
#include "i76fs.h"
#include "msn.h"
#include "swr.h"
#include "geo.h"

typedef struct scene scene;

/* m may be NULL (no terrain or roads: for looking at single objects). The mission must outlive the scene. */
scene *scene_new(i76fs *fs, const msn_mission *m);
void scene_free(scene *s);
/* add one object by definition name ("vppirna1", "bddonut1"); vehicle: a .VCF, else a .SDF. Returns the object's id
 * (0, 1, ...; scene_object_models gives how many models it placed), -1 if the definition could not be loaded */
int scene_add(scene *s, const char *name, int vehicle, const float right[3], const float up[3], const float fwd[3],
              const float pos[3]);
/* put an object somewhere else */
void scene_move(scene *s, int id, const float right[3], const float up[3], const float fwd[3], const float pos[3]);
int scene_object_models(const scene *s, int id);
/* an object's bounding centre (in its own space) and radius; -1 if it has no models */
/* one of an object's models as a box in its own space, with where that space is in the world; -1 if none */
int scene_object_part(scene *s, int id, int k, float lo[3], float hi[3], float *radius, float pos[3], float r[3], float u[3], float f[3]);
int scene_object_bounds(const scene *s, int id, float centre[3], float *radius);
/* which record of the definition's part table (group 0) the object's model k was placed from; -1 if none */
int scene_object_part_index(const scene *s, int id, int k);
/* one of an object's models with what collisions need of it. For a structure's part the sphere, box and flags are its
 * SDF record's (I76.EXE 0x494790: entity +0x84 centre, +0x90 radius, +0x94 box, +0x10 flags, +0x6c class); for a
 * vehicle's the box round its vertices. -1 if the object has no such model */
typedef struct {
    float pos[3], r[3], u[3], f[3];   /* the part's space in the world */
    float lo[3], hi[3], centre[3], radius;   /* in the part's space */
    uint32_t flags, cls;
    const geo_model *geo;             /* the drawn model: vertices and faces in the part's space */
} scene_part;
int scene_object_piece(scene *s, int id, int k, scene_part *out);
/* wreck.c: object id's model k takes the model of that name (NULL, "" or "null": none - neither drawn nor collided
 * with, as 0x47db20 leaves a part whose new state names no model); then its box, sphere and middle from the new
 * model's vertices (0x46b5a0). -1 if there is no such model */
int scene_part_model(scene *s, int id, int k, const char *name);
int scene_part_box_from_model(scene *s, int id, int k);
/* every object of the mission; returns how many could not be loaded */
int scene_add_mission_objects(scene *s);
int scene_set_palette(scene *s, const char *act);
void scene_bounds(const scene *s, float lo[3], float hi[3]);   /* of the placed models */
int scene_models(const scene *s);
/* the mean colour of the mission's sky texture, to clear the picture with before scene_draw; -1 if there is none */
int scene_sky_colour(const scene *s, uint8_t rgb[3]);
/* terrain and roads within radius of the camera, all models within radius */
void scene_draw(scene *s, swr_target *t, const swr_camera *c, float radius);
#endif
