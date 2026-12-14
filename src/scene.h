/*
 * scene.h - a mission as drawable things: the terrain, the roads, and every object's models placed in the world
 * (structures from their .SDF, vehicles from .VCF -> .VDF / .VTF / .WDF), with model and texture caches.
 *
 * What it draws is each object's parts at the detail level 0x424b90 picks for it each frame (the "detail" work:
 * scene_set_detail's options, the SDFC / VDFC ranges, each part's names by level and state, 0x47dc70) - damage states
 * come from wreck.c / debris.c. Colours go through the mission's palette and LUM table as I76.EXE's span drawers do: the terrain as
 * 0x48e8d0's quadtree with its three detail textures, the roads with their .RTM textures, the sky square, the band
 * under it and the sun or moon (0x407b40), models lit per vertex (0x43aa90; by night with light.c's lights) with
 * texel 255 transparent where the face asks for it, translucent faces through the mission's .TBL (0x434a40 ->
 * 0x443910), the cars' light parts and headlight masks (0x42d660, 0x4857d0) (ASSUMPTIONS.md lists what is still the
 * port's own).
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
/* turret.c: add a model (a .GEO by name) to object id, placed in the object's space; returns its index among the
 * object's models, -1 if it does not load. And move object id's model k within the object's space */
int scene_object_add_model(scene *s, int id, const char *name, const float right[3], const float up[3], const float fwd[3],
                           const float pos[3]);
int scene_object_model_local(scene *s, int id, int k, const float right[3], const float up[3], const float fwd[3],
                             const float pos[3]);
/* gunmodel.c: object id's model k is drawn only - scene_object_piece / scene_object_part skip it and the bounds leave
 * it out, so what the game collides with stays as it was */
int scene_object_model_visual(scene *s, int id, int k);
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
/* debris.c: the same for a car part (0x47db20 / 0x482f20); and object id's model k drawing its faces
 * textured `from` (as the model names it, "v1 ft ft") with texture `to` (0x47bb20 / 0x47c200: the part entity's
 * texture-swap record; NULL or "": the paint again). -1 if there is no such model or no room (6 a model) */
int scene_part_state(scene *s, int id, int k, const char *name);
int scene_part_swap(scene *s, int id, int k, const char *from, const char *to);
/* every object of the mission; returns how many could not be loaded */
int scene_add_mission_objects(scene *s);
int scene_set_palette(scene *s, const char *act);
void scene_bounds(const scene *s, float lo[3], float hi[3]);   /* of the placed models */
int scene_models(const scene *s);
/* the mean colour of the mission's sky texture, to clear the picture with before scene_draw; -1 if there is none */
int scene_sky_colour(const scene *s, uint8_t rgb[3]);
/* terrain and roads within radius of the camera, all models within radius - everything into I76.EXE's depth buckets
 * (bucket.h) and painted far to near over the sky (0x407550) */
void scene_draw(scene *s, swr_target *t, const swr_camera *c, float radius);
/* cockpit: the rear-view mirror's cheaper view (0x471390 with option 0x5e14dd = 1): scene_draw without the terrain,
 * the roads, the ground scatter, the shadows and the sky - the objects, effects, smoke and flames only, into depth
 * buckets ranged -10 .. 500 (0x5f31a4 / 0x5f319c), over whatever the picture holds */
void scene_draw_objects(scene *s, swr_target *t, const swr_camera *c, float radius);
/* light.c's hooks: is the mission's time of day a night one (0x43a090 not 1); a car's light parts (0x42d660: class 71
 * parts and the headlight mask shown while head, class 72 parts while brake); the frame's point lights (0x43a1f0
 * kind 0; ignored by day), cleared and added again each frame */
int  scene_night(const scene *s);
void scene_vehicle_lights(scene *s, int id, int head, int brake);
void scene_lights_clear(scene *s);
void scene_light_point(scene *s, const float pos[3], float range);
/* shadow.h: the object's class (the mission's OBJ class: 1, 8, 9 vehicles ...): 0x424b90 puts classes 1, 7 and 9 in
 * list A (type-3 shadows), and a class-9 object's shadow is drawn by 0x4a3a80. 0 (unset): list A if a vehicle */
void scene_object_class(scene *s, int id, int cls);
/* dash.c: leave an object out of scene_draw (I76.EXE 0x424550 skips the object a cockpit camera follows) */
void scene_hide(scene *s, int id, int hidden);
/* glitch: the object scene_hide left out (-1 none) - debris.c leaves out the muzzle flashes under it as well */
int scene_hidden_object(const scene *s);
/* melee.c: the object is taken away for good (0x423eb0) - nothing of it is drawn again */
void scene_remove(scene *s, int id);
/* dash.c: one model at a place in the world, lit and coloured as scene_draw's models are, with the paint of object id
 * (-1: none); hook, if given, may replace a face's texture by name (the dashboard's live panels). Returns the model's
 * face count, -1 if it does not load */
int scene_draw_model(scene *s, swr_target *t, const swr_camera *c, int id, const char *model, const float right[3], const float up[3],
                     const float fwd[3], const float pos[3], tex_image *(*hook)(void *ctx, const char *name), void *ctx);
/* fx.c: a function scene_draw calls after the objects (the effects; what it draws through scene_draw_effect,
 * scene_draw_model and scene_draw_smoke goes into the depth buckets with the rest); and one model drawn with the given rows and position, its
 * faces textured `from` shown with `to` instead (NULL: as they are); -1 if the model does not load */
typedef void (*scene_overlay_fn)(void *ctx, swr_target *t, const swr_camera *c, float radius);
void scene_set_overlay(scene *s, scene_overlay_fn fn, void *ctx);
const geo_model *scene_model(scene *s, const char *name);
const uint8_t *scene_palette(const scene *s);
int scene_draw_effect(scene *s, swr_target *t, const swr_camera *c, const char *model, const float r[3], const float u[3],
                      const float f[3], const float p[3], const char *from, const char *to);
/* detail: the options as I76.EXE keeps them at 0x5e14d0 (I76PLYR.DEF +0x40, bookmark.h): +1 clouds (0x407a10 / 0x407b40), +2
 * the ground scatter (scatter.h), +6 shadows (0 off, 1 at detail 3, 2 at the object's level), +7 terrain resolution
 * (0x48e300: the quadtree's 6.4 / 16 / 40), +9 object detail (0x424b90's levels), +0xa visibility range (0x403360:
 * the camera's far distance 150 when 0, else WRLD +298), +0xb terrain textures (0x48f7b0 when 0: flat colour 180).
 * Without a call the scene has preset row 3 of 0x4daf38 (0x44e260 on any machine the port runs on). They take effect
 * from the next scene_draw, as the in-game menu's handlers (0x44c7a0 ..) make them take effect at once */
void scene_set_detail(scene *s, const uint8_t detail[14]);
/* Monitor Brightness (+0xc): the display's table for a level (0x43c1e0; 0 or over 10 is level 3, the identity) - every
 * colour the screen shows goes through it (0x43c2d0) */
void scene_brightness(int level, uint8_t lut[256]);
/* the level (0 .. 3) object id was drawn at in the last scene_draw */
int  scene_object_detail(const scene *s, int id);
/* scatter.c: one model at a place, each of its faces its own depth-bucket polygon of type 4 by its deepest corner
 * (0x42edc0); only while scene_draw collects. -1 when the place is more than 120 deep or out of view (radius 2) */
int  scene_draw_scatter(scene *s, swr_target *t, const swr_camera *c, const char *model, const float r[3], const float u[3],
                        const float f[3], const float p[3]);
/* fx.c: a smoke particle as swr_sprite_tbl draws it; from the overlay it goes into scene_draw's depth buckets */
void scene_draw_smoke(scene *s, swr_target *t, float x0, float y0, float x1, float y1, float iz, const tex_image *tex,
                      const uint8_t *pal, const uint8_t *tbl);
/* fidrender: the depth buckets' links (I76.EXE 0x48d530 / 0x48d400 / 0x48d820, bucket.h): scene_links_clear empties
 * them (the broad phase makes them anew every frame), scene_link(fixed, mover) for a mover whose reach overlaps a
 * fixed object's in 0x469db0 (object ids); in scene_draw the mover's faces are then painted in the fixed object's
 * face tree, in the nearer of the two's buckets */
void scene_links_clear(scene *s);
void scene_link(scene *s, int fixed, int mover);
/* fidrender: fx.c's effects as the type-7 bucket drawer 0x48cef0 draws them (level 0, shade 0.9 at every corner, the
 * faces in order); and one polygon filed by its nearest corner's depth as a record of the given type (the flame
 * streams: 8), painted at once outside scene_draw */
int scene_draw_facing(scene *s, swr_target *t, const swr_camera *c, const char *model, const float r[3], const float u[3],
                      const float f[3], const float p[3], const char *from, const char *to);
void scene_draw_poly(scene *s, swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p, int type);
/* fidrender: the mirror's (0x471390) and the radar camera's (0x4210b0) view - the objects as 0x424550 files them (no
 * shadows, headlight masks or ground scatter); objects_only: no terrain, roads, pads or sky either, the buckets ranged
 * -10 .. 500 (the mirror's option 1 and the radar camera) */
void scene_draw_side(scene *s, swr_target *t, const swr_camera *c, float radius, int objects_only);
/* fidrender: model k of object id at detail levels 1 .. 3 (names[1 .. 3]; level 0 stays the model as added) - the
 * fixed guns' GGEO groups (gunmodel.c, 0x493c90) */
int scene_object_model_levels(scene *s, int id, int k, const char *const names[4]);
/* fidrender: a model under object id (debris.c's muzzle flashes): in scene_draw its faces join the object's face tree */
int scene_draw_attached(scene *s, swr_target *t, const swr_camera *c, int id, const char *model, const float r[3],
                        const float u[3], const float f[3], const float p[3], const char *from, const char *to);
/* fidrender: model k of object id - its model's name and frame in the object's space (right, up, fwd, pos; 1 when it
 * is hidden, -1 none); and hiding it (not drawn, no shadow) - a gun thrown off a wreck (debris.c) */
int scene_object_model_info(const scene *s, int id, int k, char name[17], float local[12]);
int scene_object_model_hide(scene *s, int id, int k, int hidden);
/* fidrender: the 3D dashboard's one face tree (0x435be0) - scene_draw_model's models between these two (outside
 * scene_draw) painted at scene_tree_end in the tree's order with no depth test */
void scene_tree_begin(scene *s);
void scene_tree_end(scene *s, swr_target *t, const swr_camera *c);
#endif
