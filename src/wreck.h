/*
 * wreck.h - what happens when things are destroyed, rebuilt from I76.EXE (docs/DECOMP.md "Wrecks"; ASSUMPTIONS.md
 * lists every placeholder).
 *
 * Cars' insides (0x4294e0, 0x42bf90). Behind armour and chassis (combat.c, 0x42bac0) a vehicle has components in
 * the record's slots +0x3a8 + 4 x slot: 0 .. 5 wheels (class 30; 0 front right, 1 front left, 4 rear right, 5 rear
 * left, 2 / 3 the middle pair), 6 the driver (class 20, 400 hit points), 7 the engine (21), 8 the suspension (23),
 * 9 the brakes (22) - engine, suspension and brakes with COMPNENT.CDF's hit points (0x487e50: the row's first word),
 * wheels 100 (0x42faf0); 10 .. 16 the .VCF's weapons (combat.c: class 50, hit points W+0xc of T+0x5c, 0x456110)
 * and 17 .. 19 the add-ons (special.c: class 24, 10 hit points, 0x42d8a0). The player's car (single player) has four
 * times the hit points of classes 20 - 30 (not the weapons) and twice the armour and chassis (0x4294e0). Each of seven regions of the body (0 front, 1 front left,
 * 2 back left, 3 front right, 4 back right, 5 back, 6 top: 0x429eb0) lists the slots it reaches, padded with -1
 * ("missed"); weapons go in by their group (a, b and the hardpoint's x), add-ons 0 and 1 in a random region each.
 * With usable cup holders (special class 9) one blow in ten (rand() % 100 < 10) goes no further.
 * What gets past armour and chassis goes to a component picked at random from the region's list; a
 * component takes what its hit points can (and works worse for it: engine power, brakes, suspension, wheel grip);
 * once it is at 0 it soaks a quarter of its hit points from each further blow - or, with a roll of rand() % 100
 * times the car's remaining share of component hit points under the blow x 2.5 (x 0.1 for the player's car), the
 * car dies (vehicle flag 0x20; 0x4020 when it was the driver, by the hand gun).
 * Death (0x429eb0's tail, 0x42c580): +0x450 = 10, flags 0x80008000, the entity's 0x200 (isDead) and a hop and spin
 * (0x476170 -> 0x476020); a dead car brakes and takes no more damage (dyn.c, combat.c).
 * Falls (0x472360 at 0x4725a6, 0x472890 at 0x4733a7): a car that comes down more than 35 below the last ground it
 * stood on (+0x474) is destroyed (0x42b790). Surfaces (0x472360 -> 0x42a5d0): above 7.65 forward, a surface's damage
 * per second wears a random side's chassis and the components behind it (never killing).
 *
 * Structures. A destroyed part (0x430900 / 0x430e40: flag 0x200) takes its destroyed state's model (0x47db20: the
 * SDF's next part group - group 1 at full detail; a "null" or empty name: no model), then 0x46b280 rebuilds the
 * object's collision: boxes from the models (0x46b5a0, the part, its siblings before it and their children), part
 * kinds (0x46b830: none for a part without a model) and the object's reach (0x42eb90 / 0x42e9f0). Signs (part class
 * 4, 0x434950): a collision or type-1 damage knocks the whole object off - out of the collision lists (0x423eb0) and
 * into a flying piece (0x45b760, class 53: 0x45bc10 / 0x45bca0) that falls, bounces and goes after 15 s.
 */
#ifndef I76_WRECK_H
#define I76_WRECK_H
#include "combat.h"

struct game;
typedef struct wreck_sys wreck_sys;

wreck_sys *wreck_new(struct game *g);
void wreck_free(wreck_sys *w);
/* melee.c: the entity's slot holds a new car - its components as made */
void wreck_vehicle_reset(struct game *g, int ent);
/* once a frame, after the cars have moved: falls, surface wear, flying pieces */
void wreck_tick(struct game *g, float dt);

/* 0x429eb0's part after armour and chassis: rest > 0 goes to the components of region (0 .. 6) while anything is
 * left (0x42bf90), then the car dies if that killed it. health is called for 0x40aae0 */
void wreck_vehicle_damage(struct game *g, int ent, int region, dmg_info *D, int rest);
/* 0x40aae0 for a car: 1 and *out when a component is damaged (the branches that do not look at armour) */
int  wreck_vehicle_health(const struct game *g, int ent, double *out);
/* 0x42b790: destroy a car (the script's destroy, falls) */
void wreck_destroy_vehicle(struct game *g, int ent);

/* 0x47db20(part, 1) for structure ent's part k (its index in the definition's part group 0) */
void wreck_part_destroyed(struct game *g, int ent, int k);
/* 0x46b280 after part k of ent and its children were destroyed */
void wreck_part_rebuild(struct game *g, int ent, int k);
/* 0x434950: a sign's part is hit; returns 1 if that knocked it off */
int  wreck_sign_hit(struct game *g, int ent, const dmg_info *D);

/* for the harness: a car's component hit points (slot 0 .. 9), -1 for an empty slot; returns slots filled */
int  wreck_components(const struct game *g, int ent, int hp[10], int hp_max[10]);
/* carry: a fitted component's hit points (slot 0 .. 9) as vehscn.vsf has them (0x487570 / 0x487730) */
void wreck_component_set(struct game *g, int ent, int slot, int hp);
/* for the harness (i76sim -hurt): a type-1 blow of amount to component slot (0 - 19) of a car, through the slot's
 * damage function as 0x42bf90 calls it once it has picked the slot; returns 1 if that destroyed it */
int  wreck_component_hit(struct game *g, int ent, int slot, int amount);
void wreck_trace(struct game *g, int on);
#endif
