/*
 * gunmodel.h - the models of the weapons fixed on a car (hardpoints of type 1, 2 and 5), rebuilt from I76.EXE 0x486db0
 * (docs/DECOMP.md "Turrets", "glitch").
 *
 * 0x4863d0 (a VCF's WEPN) makes every weapon's root entity W+8 under the car (0x486ac0, class 0x32) with the
 * hardpoint's HLOC frame as its matrix; 0x486db0 (the GDF's GGEO chunk: u32 parts, then 12 groups of 100-byte part
 * records split by 0x493c10) then builds, through the jump table 0x486f68 on the hardpoint's type, the type's three
 * detail groups under W+8 with 0x493c90: type 1 groups 0 - 2 (0x486e3e; "..p11gn"), type 2 groups 3 - 5 (0x486e44;
 * "..s11gn"), type 3 (a turret, turret.h) groups 6 - 8, type 5 groups 9 - 11 (0x486e50; "..i11mz"); type 4 builds
 * nothing (0x486e5a). Every GDF on the disc has these parts, so in the original every car shows its guns. Turrets
 * were already drawn (turret.c); the other guns were not. Like the turrets, the port draws the full-detail group only.
 */
#ifndef I76_GUNMODEL_H
#define I76_GUNMODEL_H

struct game;

/* the GGEO models of weapon .GDF gdf on a hardpoint of the given type (1, 2 or 5; others: nothing) whose frame in the car
 * is hard[12] (right, up, fwd, pos), added to entity ent's scene object. Returns how many models were placed */
int gunmodel_add(struct game *g, int ent, const char *gdf, int type, const float hard[12]);
/* fidrender: weapon j of entity ent (component 10 + j) added the car's models first .. its count now (turret.c's or
 * gunmodel_add's: the class-0x3f children of its root W+8, 0x486db0), on hardpoint frame hard; gunmodel_get gives
 * them back (the count, 0 none) - debris.c throws them off a wreck (0x42c580's case 1) */
void gunmodel_note(struct game *g, int ent, int j, int first, const float hard[12]);
int gunmodel_get(const struct game *g, int ent, int j, int *first, float hard[12]);
#endif
