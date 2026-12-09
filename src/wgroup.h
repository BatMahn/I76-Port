/*
 * wgroup.h - the player's weapon groups: which keys fire which hardpoints, weapon_cycle and weapon_link, rebuilt
 * from I76.EXE (docs/DECOMP.md "Weapon groups"):
 *
 *   0x454c20  a car's weapon set (0x566950, 0x2c8 bytes, at most 50 cars): one group (0x58 bytes at +0x58) per
 *             hardpoint a weapon is put on - group +0 the mount number (VDF HLOC +0x10), +8 the HLOC's +0x14 ("a"),
 *             +0xc its type (+0x18, "b"; 3 for a turret gun: 0x4863d0 when GDFC +0x14 >= 10). Mounts 5 and 6 (the
 *             driver's hand guns, 0x433e40) keep slots 5 and 6; the others are added and the groups sorted
 *             (0x497960 = qsort with 0x457020) by a priority table on 5 x b + a - (a, b) = (1, 2) and (1, 5) first,
 *             then (1, 1) and (1, 3), then (2, 2) and (2, 5), then (2, 4), then the rest - and then by mount number.
 *             The weapons already in groups get their group index again (W+0x14)
 *   0x457160  the weapon: W+0x14 its group (the first whose mount is the weapon's), W+0x4c which way it points -
 *             4 a turret (b 3), 8 / 0x10 the hand guns (b 6), else 1 when the gun's forward axis is within 90
 *             degrees of the car's (dot >= 0), 2 when it points back; the set's selection (+4) cleared
 *   0x4561f0  (the dashboard's weapon panel, first time) the selection: the first group with a weapon
 *   0x455d90  each frame, for the player's car:
 *     0x4577c0  (both hand guns put away: 0x433c50) for groups 0 - 4: the group's weapon fires while weapon_fire is
 *               held and its group is in the selection (+4, the first 5 of its 7 entries), or while
 *               hardpoint<g+1>_fire is held; a weapon with no hit points left does not, and clicks (WMISS.WAV)
 *     0x4579b0  if no group 0 - 4 has a weapon with hit points, nothing below happens
 *               the selected group's weapon out of hit points: weapon_cycle is pressed for the player
 *     0x457a30  weapon_cycle: the next group after the selected one (0 - 4, round) that has a weapon with hit points
 *               and is not in the selection becomes the whole selection (the links are dropped), CAMMO.WAV,
 *               0x421480 (the radar camera off: radar.c)
 *               weapon_link toggles linking (0x4db478)
 *     0x458030  linked, and the selection only one group: every other group 0 - 5 whose weapon is of the same family
 *               (the weapon type's +0x54, GDFC +0x10) and points the same way (W+0x4c), with hit points, joins the
 *               selection, CAMMO.WAV each
 *     0x457df0  not linked: the selection back to its first group, CAMMO.WAV for each dropped
 *
 * The driver's hand guns (groups 5 and 6, handgun.h): while a hand is not put away 0x4577c0 leaves groups 0 - 4 and
 * pulls the hand guns' triggers instead (wgroup_tick sets hand_path / hand_bits from handgun.c).
 * The weapons' hit points (W+0xc) are combat.c's, lowered by wreck.c's 0x42bf90 (components 10 - 16): a weapon at 0
 * does not fire, clicks and is cycled away from. NOT rebuilt: 0x409b70's block on firing (a driver flag, 0x505494).
 */
#ifndef I76_WGROUP_H
#define I76_WGROUP_H

#define WG_GROUPS  7
#define WG_WEAPONS 16

typedef struct { int mount, a, b, weapon; } wgroup_group;   /* S+0x58 + 0x58 g: +0, +8, +0xc, +0x50 */
typedef struct {
    int built;                     /* the port: made from the player's weapons */
    int ngroups;                   /* S+0x50: groups 0 .. 4 that hold a hardpoint (5 and 6 are the hand guns') */
    wgroup_group g[WG_GROUPS];     /* weapon = the car's weapon index, -1 none */
    int sel[7];                    /* S+4: the selection, -1 = empty (sel[0] the selected group) */
    int lit[7];                    /* S+0x28: the dashboard's "on" labels */
    int linked;                    /* 0x4db478 */
    int group_of[WG_WEAPONS];      /* W+0x14 */
    int family[WG_WEAPONS];        /* the weapon type's +0x54 */
    int facing[WG_WEAPONS];        /* W+0x4c */
    int cycles, links;             /* the port's counters, for the harness */
    int hand_path;                 /* handgun.c: a hand is not put away (0x433c50) - 0x4577c0 takes the hands' path */
    unsigned hand_bits;            /* ... and these triggers (the hand guns', handgun_triggers) */
} wgroup_set;

enum { WG_SOUND_CAMMO = 1, WG_SOUND_WMISS = 2 };

/* 0x454c20's new set: no groups, nothing selected */
void wgroup_init(wgroup_set *s);
/* 0x454c20 + 0x457160 + 0x454e20: put weapon k (the car's index) on its hardpoint's group */
void wgroup_add(wgroup_set *s, int k, int mount, int a, int b, int family, int facing);
/* 0x4561f0: the first group with a weapon selected */
void wgroup_select_first(wgroup_set *s);
/* 0x457160's W+0x4c from b (the group's type) and the dot of the gun's forward axis with the car's */
int  wgroup_facing(int b, int a, float dot);
/* 0x455d90's part for the player: returns the weapons whose triggers are pulled this frame (bit k: weapon k);
 * hp[g] = hardpoint<g+1>_fire; usable(ctx, k): weapon k has hit points. *sounds gets WG_SOUND_* bits */
typedef int (*wgroup_usable)(void *ctx, int k);
unsigned wgroup_frame(wgroup_set *s, int fire, int cycle, int link, const int hp[5], wgroup_usable usable, void *ctx,
                      int *sounds);

/* the game's side (wgroup.c): the player's set made from combat.c's weapons the first time, then 0x455d90 with
 * the frame's functions; the sounds played at the player's car */
struct game;
struct game_input;
unsigned wgroup_tick(struct game *g, const struct game_input *in);
/* the player's set as wgroup_tick makes it the first time (hud.c lays the weapons panel out by it, 0x4561f0) */
void wgroup_build(const struct game *g, wgroup_set *s);
#endif
