/*
 * melee.h - single-player melee (the shell's INSTANT MELEE): the player's car and computer opponents on a melee map,
 * rebuilt from I76.EXE and I76SHELL.DLL (docs/DECOMP.md "Single-player melee").
 *
 * How the original does it:
 *   - The shell's melee set-up (0x10013040 with state 0, posted as 0xc021 by INSTANT MELEE) starts with one opponent
 *     (0x100160f0: 0x1008a524 = 2 slots, the player and one more) whose car is a random I76CAR.DEF entry, variant 1
 *     ("%s1.vcf"), the map "The Crater" (m01.msn; 0x1006cbe4 = 0) and the player's car I76CAR.DEF entry
 *     [block +0x38] (0 = valepre), variant 1. Its START (0x100136c7, 0x10013ce0) writes multicar.def (0x10025b30: u32
 *     count, then one 235-byte car record per opponent), the player's car as vehscn.vcf, and hands mode 3 (block
 *     +0x20), the car file (+0x29) and the map's .msn (+0x5d) to I76.EXE.
 *   - I76.EXE: mode 3 sets 0x4a8760 (0x401000 -> 0x4072d0(1)), the melee flag 0x407370 reads. The map's "spawn" and
 *     "regen" objects are not made into entities: 0x4626f0 keeps them in two tables (0x574988 / 0x5738b0, 64 each:
 *     the object's matrix and position). After loading, 0x401290 makes the player's car at a spawn point
 *     (0x462820 picks it, 0x462b90 makes the car); 0x407070 reads multicar.def and makes each opponent the same way
 *     (team 2), gives every computer driver setSkill(3, 3) and aggression 2 (0x408f70(3)) and the player's car room
 *     for 8 attackers (0x40b780).
 *   - Every frame there is no script: 0x409020 runs 0x408e20 instead, which sends every live car at the player
 *     (0x40cc10 behaviour 0, attack) and, once the player's car is dead, ends the game 5 s later (outcome 1).
 *   - A wreck is taken away when its 10 s tail is spent (0x42b830 -> 0x423eb0 with 0x407370); the removal callback
 *     0x4073a0 counts the opponents down and, when none is left, makes the same cars again at new spawn points (a
 *     new wave), one skill level better (0x4ed9c8, down to 1) and with one more attacker allowed on the player.
 *   - 0x462dd0 (each frame): back on a regen point 30 s after the timer was last set, the player's car is made anew
 *     at a spawn point (a full repair), and 400 is added to the score word 0x4ed93c.
 *
 * The port: game_new calls melee_new for an "m" mission (the original only with the shell's mode 3 - a melee map
 * on the command line has no car there; the port plays it as an instant melee: ASSUMPTIONS.md); melee_frame runs
 * where the script would (game_tick).
 */
#ifndef I76_MELEE_H
#define I76_MELEE_H
#include <stddef.h>

struct game;
struct melee;

#define MELEE_SPAWNS    64      /* 0x4626f0: at most 0x40 of each */
#define MELEE_OPPONENTS 7       /* the set-up allows 8 slots (0x1001453b: 0x1008a524 < 8), the player's included */

/* the shell's hand-over (vehscn.vcf and multicar.def): the player's car and the opponents' cars (definition names,
 * no ".vcf"); NULL / n = 0 for the set-up's defaults. seed: the set-up's rand() (the shell seeds it with time()) */
void melee_choose(const char *player_car, const char *const *opponents, int n, unsigned seed);
/* after the mission's objects are entities (game_new): in a melee map, the spawn / regen tables and the cars.
 * Returns 1 when the mission is a melee */
int  melee_new(struct game *g);
void melee_free(struct melee *m);
/* the drivers' frame in a melee (0x408e20, 0x462dd0, 0x4073a0) */
void melee_frame(struct game *g);
/* for tools: waves made so far (1 = the first), opponents left in this wave, regenerations */
int  melee_status(const struct game *g, int *wave, int *left, int *regens);
/* shell3: the score (0x4ed93c) and kills (0x4ed940). melee_kill: a car the player's destroyed (0x4072e0, from
 * 0x429eb0's end); melee_score_text: the score window's line (0x463350: "%s:\t%d\t%d\t%d" - name, score, kills, 0);
 * melee_driver: the local driver's name the shell hands over (block +0xe) */
void melee_kill(struct game *g, int victim);
int  melee_score(const struct game *g, long *score, int *kills);
int  melee_score_text(const struct game *g, char *out, size_t n);
void melee_driver(const char *name);
#endif
