/*
 * combat.h - hit points, damage and weapons, rebuilt from I76.EXE as far as traced (docs/DECOMP.md, "Damage and
 * weapons"; ASSUMPTIONS.md lists every placeholder).
 *
 * Damage (dmg.c). Everything that hurts goes through one function, 0x45d7c0 (target, source, velocity, normal,
 * point), which fills a 28-byte record and hands it to the target class's damage function (the class table at
 * 0x4d3c20, slot +0x28 via 0x425df0):
 *   +0 the attacking vehicle   +4 u16 damage types: bit k says amount[k] counts; bit 3 (8) is a collision
 *   +6 u16 (bit 0: a hand-gun shot, 0x429eb0)   +8 i32 amount[4]
 * A collision's amount is ftol(mass x (velocity . -normal)^2 x k): with a vehicle as the source, the source's mass
 * and k = 6.67304e-05; otherwise the target's own mass (0 for anything that is not a vehicle: 0x471680) and
 * k = 1.00096e-04. A projectile's record comes from its type (0x45ced0): its damage shared equally over the bits
 * of the type's damage-type word (ORDF +0xc).
 *   Structures (0x430900; classes 2, 3, 4, 11, 12): every part of an .SDF is an entity of its own with its own
 *     class (part record +92) and, for those classes, hit points from the part record (+100; 0x494790 ->
 *     0x430e20). Each counted amount comes off in turn; a collision's is quartered first for class 2. An amount
 *     larger than what is left destroys the part (entity flag 0x200), its children with it (0x430e40); a part
 *     straight under the object destroys the object itself (0x42e920) - which is what isDead asks (0x40af70).
 *   Vehicles (0x429eb0 -> 0x42bac0): the side hit (the point in the car's frame: above 0.8 of the way up the top
 *     (4); else x beyond +-0.707 the right (2) or left (1) side, z beyond 0.707 the front (0), the back (3)).
 *     A collision wears the side's chassis value (VCFC +0x6d), other damage its armour (+0x5d); what a value
 *     cannot hold passes on (the add-ons' multipliers: special.c). What passes on goes to the car's internal
 *     components (wreck.c, 0x42bf90: engine, brakes, suspension, wheels, weapons, add-ons, picked at random by
 *     region, and a random roll against what is left of them that kills the car).
 * Weapons (wpn.c). A car's WEPN chunks name .GDF files and hardpoints (VDF HLOC). Each weapon runs the original's
 *   trigger / burst / reload machine (0x458340) on the frame's time and fires through 0x458710 (ammunition,
 *   sound) and 0x458f40 (the projectile). Rebuilt projectile updates: kinds 1, 6 and 18 (machine guns, cannons,
 *   the hand gun: 0x4609d0) - a straight line at the weapon's speed, tested against cars' boxes and structures'
 *   part boxes (0x46a9b0 -> 0x4766b0 / 0x4768c0 -> 0x476df0) and the terrain, for the weapon's life. The other
 *   kinds (rockets, missiles, mortars, droppers, the flame stream) are proj.c's (proj.h).
 */
#ifndef I76_COMBAT_H
#define I76_COMBAT_H
#include <stdint.h>

struct game;
struct game_input;

typedef struct {
    int      attacker;        /* +0: the attacking vehicle (entity index), -1 none */
    uint16_t types, extra;    /* +4, +6 */
    int32_t  amount[4];       /* +8 */
} dmg_info;

typedef struct combat_sys combat_sys;

combat_sys *combat_new(struct game *g);
void    combat_free(combat_sys *c);
/* melee.c: the entity's slot holds a new car - its hit points, armour and weapons as made */
void    combat_vehicle_reset(struct game *g, int ent);
/* once a frame, after the cars have moved: the weapons and their projectiles. fire: bit k pulls the trigger of
 * the player's k-th weapon (the order of its WEPN chunks) this frame */
void    combat_tick(struct game *g, unsigned fire, float dt);
/* 0x472890's hard hit against the ground: the car's contact (dyn.c leaves it in car.contact) as damage */
void    combat_ground_hit(struct game *g, int ent);
/* 0x425d20's halves of a contact between two objects (col.c): target and source are entity indices; part is the
 * structure part's model index (scene) when the target is a structure, else -1. vel: the velocity that counts
 * (0x42a7a0: the two cars' difference; 0x4306f0: the source's own), normal and point as the target's half has
 * them (point in the target's frame) */
void    combat_contact(struct game *g, int target, int part, int source, const float vel[3], const float normal[3],
                       const float point[3]);
/* the script's combat actions (0x40d0d0's cases); -2 if id is not one of them */
int     combat_action(struct game *g, int machine, int id, int argc);
/* sact.c: a structure object destroyed whole (0x430750 -> 0x430900 on the object), and its SDFC sound */
void    combat_object_destroyed(struct game *g, int ent);
const char *combat_structure_sound(const struct game *g, int ent);
/* measurements for the test harness */
typedef struct {
    int shots, hits, ground_hits, projectiles, parts_destroyed, objects_destroyed;
    long damage_dealt, penetrated;
} combat_stats;
void combat_get_stats(const struct game *g, combat_stats *out);
/* debugging: print every delivery of damage (target, part, amounts, what is left) on stdout */
void combat_trace(struct game *g, int on);
/* a vehicle's state for the harness: armour and chassis left per side (front, left, right, back), and the
 * weapons (name, ammunition) */
int  combat_vehicle(const struct game *g, int ent, int armour[4], int chassis[4]);
int  combat_weapons(const struct game *g, int ent, char names[][17], int ammo[], int max);
/* a structure's parts: hit points left and at the start, of its part k (in the definition's group 0); -1 past the end */
int  combat_part(const struct game *g, int ent, int k, int *hp, int *hp_max, int *cls);
/* part k (its SDF record's index) of a structure has been destroyed (entity flag 0x200) */
int  combat_part_destroyed(const struct game *g, int ent, int k);
/* for the computer's drivers (ai_combat.c): a car's weapons in WEPN order - family and index (GDFC +0x10, +0x14),
 * projectile kind, ORDF +4 (the projectile type's +0x34: 0x458f10, the speed the aim test leads with), on a turret
 * (hardpoint type 3), and the gun's place and pointing in the world now (0x4551d0) */
typedef struct { int family, index, kind, turret; float ord_speed, pos[3], fwd[3]; float speed, life; } combat_gun;   /* speed, life: the GDF's (t0913, the harness) */
int  combat_guns(const struct game *g, int ent, combat_gun *out, int max);
/* fixes: 1 when the car has hand gun k (1 / 2: 0x433e40's weapon, group bit W+0x4c 8 / 0x10) */
int  combat_hand_gun(const struct game *g, int ent, int k);
/* wgroup.c: the car's weapon k - its hardpoint's mount (WEPN +0), HLOC +0x14 (a) and type (b: 3 for a turret gun),
 * GDFC family, and the dot of the gun's forward axis with the car's; -1 past the last */
int  combat_weapon_place(const struct game *g, int ent, int k, int *mount, int *a, int *b, int *family, float *dot);
/* 0x455350(weapon, 1): pull the k-th weapon's trigger; the next combat_tick fires it */
void combat_pull(struct game *g, int ent, int k);
/* does a structure part of classes 2, 7, 10 (as the shots see them) lie on the line p0 -> p1? ignore: an entity left
 * out. (Was the drivers' clear line; since aiclear2 0x413570 is ai_combat.c's own - kept for the harnesses) */
int  combat_blocked(const struct game *g, const float p0[3], const float p1[3], int ignore);
/* t0913, the harness: the same line against what a shot meets (every structure class, no growth) */
int  combat_shot_blocked(const struct game *g, const float p0[3], const float p1[3], int ignore);
/* the driver record's +0xa6d8 against the frame (0x417ad0): rammed this frame or the last (as isRammed reads it) */
int  combat_rammed(const struct game *g, int ent);
/* the harness: shots fired, hits made and damage dealt by one shooter */
void combat_shooter(const struct game *g, int ent, long *fired, long *hits, long *dealt);
/* for wreck.c: 0x40aae0 (health in percent), and 0x42bac0 (a side's armour and chassis take what they can; returns
 * what is left) */
double combat_health(const struct game *g, int ent);
int  combat_vehicle_armour(struct game *g, int ent, int side, dmg_info *D);
/* 0x42d010 for debris.c: the lesser of side's armour and chassis shares */
double combat_side_share(const struct game *g, int ent, int side);
/* specials2: the weapons' hit points (W+0xc, T+0x5c). combat_weapon_hp: the car's weapon k (combat_weapons' order);
 * combat_weapon_comp / _damage: the .VCF's weapon j as component 10 + j (wreck.c, 0x42bf90) - its hit points, its
 * group's a and b and its hardpoint's x (0x455140, for 0x4294e0's regions), and 0x456110 (1: destroyed);
 * combat_more_ammo: 0x456640 (the heated seats) */
int  combat_weapon_hp(const struct game *g, int ent, int k, int *hp, int *hp_max);
/* carry: 0x4552a0 - the weapon on mount gets hit points hp and (unless -1) ammunition ammo; 1 if there was one */
int  combat_weapon_set(struct game *g, int ent, int mount, int hp, int ammo);
int  combat_weapon_comp(const struct game *g, int ent, int j, int *hp, int *hp_max, int *a, int *b, float *x);
int  combat_weapon_damage(struct game *g, int ent, int j, dmg_info *D);
void combat_more_ammo(struct game *g, int ent);
#endif
