/*
 * stab.h - the script's entity table grows (I76.EXE's add path in 0x40b190 nearestBlg, 0x409590 nearestEnemy,
 * 0x40a770 / 0x40a870 / 0x40a670 whoShot / whoAttacked / whoRammed).
 *
 * The mission's script names its entities in a table (game.h `script_ent`, the msn's FSM entity list); an action that
 * finds an object the table lacks - the nearest building, the nearest enemy, whoever shot - adds it: the next row
 * (0x60 bytes in the original: a name made with "%d" from the row's number, 0x4a898c, and the entity at +0x58,
 * 0x41f440 holding it), the variable gets the row's number and the count goes up. The port keeps the rows past the
 * mission's own in the same array (g->nscript rows); the made-up names are not kept.
 */
#ifndef I76_STAB_H
#define I76_STAB_H

struct game;

/* the script's number for entity `ent` (an index into g->ent, -1 for none): its row, else a new row for it */
int stab_number(struct game *g, int ent);

#endif
