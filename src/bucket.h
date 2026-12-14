/*
 * bucket.h - I76.EXE's depth buckets: the order the original paints a frame in (docs/DECOMP.md "Depth buckets").
 *
 * The original has no depth buffer. Everything 0x407550 draws - the terrain's polygons (0x48ffa0), the roads
 * (0x491180), the objects, the headlight masks (0x424b90 -> 0x4919e0), the effects and the smoke (0x46e650) - goes
 * as a record into one of 4096 buckets one unit of depth deep (0x48db50), and 0x48d820 paints the buckets far to
 * near. Within a bucket the record kinds keep the order of 0x48db50's insertion, and the roads leave "ranges" behind
 * them (0x48d0c0) that move the other records over a road to the road's own bucket (0x48d670), so that they are
 * painted after it. This module is that list and nothing else: a record is a type, a key and the caller's number,
 * and bucket_paint hands the numbers back in the original's order.
 *
 * Types (the bucket type, record +0xc, as the callers set it): 0 a terrain polygon, 1 a road polygon (and 0x491650's
 * flat ground objects), 2 0x46bdc0, 3 a vehicle's shadow, 4 0x42edc0, 5 / 7 an object of a list entity (7: one that
 * faces the eye, entity flag 0x40), 6 a world object (a structure or a vehicle with its parts), 8 0x46ebb0 /
 * 0x46c9b0 / 0x46c5e0 / 0x46d3d0, 9 a smoke particle, 10 a headlight mask, 11 a structure's shadow (it leaves ranges
 * as the roads do, 0x48d2a0).
 */
#ifndef I76_BUCKET_H
#define I76_BUCKET_H

typedef struct bucket_list bucket_list;

enum {
    BUCKET_TERRAIN = 0, BUCKET_ROAD = 1, BUCKET_OBJECT_LIST = 5, BUCKET_WORLD = 6, BUCKET_FACING = 7, BUCKET_SMOKE = 9,
    BUCKET_MASK = 10, BUCKET_SHADOW = 11
};

bucket_list *bucket_new(void);
void bucket_free(bucket_list *b);
/* the frame's depth range: keys below base are dropped, and bucket_paint starts at key base + last (0x5f31a4 and
 * 0x5f319c: 0x492090 sets -300 and the deepest terrain vertex + 300; 0x48e8d0 -300 and 900 with no terrain) */
void bucket_range(bucket_list *b, float base, float last);
/* 0x48db50 for a polygon of n corners: x[] is each corner's first coordinate as the caller stores it (view-space x for
 * the terrain and the roads, the picture's x for the smoke) and z[] its depth. Returns 0 if the record was taken, -1
 * if 0x48db50 drops it (key in front of the range or more than 4096 behind it, more than 16 corners, type 12) */
int bucket_add_poly(bucket_list *b, int type, float key, const float *x, const float *z, int n, int user);
/* the same for a record that is a sphere (n = 0: an object; record +0x20 x, +0x28 depth, +0x2c radius) */
int bucket_add_sphere(bucket_list *b, int type, float key, float x, float z, float r, int user);
/* fidrender: an object's sphere record (types 5 and 6) with its entity (any number >= 0): 0 filed, -1 dropped, 1 not
 * filed - the entity is a linked mover whose group is live (0x48d400), painted in the group's record instead */
int bucket_add_object(bucket_list *b, int type, float key, float x, float z, float r, int user, int ent);
/* fidrender: the links (0x48d530, 0x48d400; DECOMP.md "The bucket links"). bucket_link(fixed, mover) for a mover whose
 * reach overlaps a fixed object's in the broad phase (0x469db0): the mover joins the fixed entity's group (20 groups
 * of at most 8, 20 movers in the table; a mover linked already is left as it is). bucket_link_off: 0x424b90's
 * group of an entity it does not see loses its entity (the group's members are then filed on their own).
 * bucket_link_members: the movers in the group of a fixed entity, in order (0x4356f0 puts their faces into the fixed
 * entity's tree). bucket_links_clear: 0x48d820's clear */
void bucket_link(bucket_list *b, int fixed, int mover);
void bucket_link_off(bucket_list *b, int fixed);
int bucket_link_members(const bucket_list *b, int fixed, int *out, int most);
void bucket_links_clear(bucket_list *b);
/* 0x48d820: fn(ctx, user, type) for every record, far to near, then the list emptied (bucket_range must be given
 * again for the next frame); a type-6 record of a group's fixed entity is painted in the nearest of its own and its
 * members' buckets (0x48d8f6) */
void bucket_paint(bucket_list *b, void (*fn)(void *ctx, int user, int type), void *ctx);
#endif
