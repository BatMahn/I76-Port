/*
 * missions.h - script actions rebuilt while playing the story missions through (the "missions" pass): cases of the
 * action switch 0x40d0d0 that fsm.c / game.c / combat.c / ai_combat.c did not have yet.
 *
 *   isWithinEnemy (case 44, 0x409810)
 */
#ifndef I76_MISSIONS_H
#define I76_MISSIONS_H

struct game;

/* the script's world action id with argc arguments: the result flag, -1 to leave it, -2 not one of these */
int missions_action(struct game *g, int machine, int id, int argc);
#endif
