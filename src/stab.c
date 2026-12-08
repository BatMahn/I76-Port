/*
 * stab.c - the script's entity table grows (stab.h).
 */
#include "stab.h"

#include <stdlib.h>

#include "game.h"

int stab_number(game *g, int ent)
{
    /* the rows from the first: the entity's own row if it has one (0x40b227 .. 0x40b246, 0x4096b0 .. 0x4096d5,
     * 0x40a7a6 .. 0x40a7cf) */
    for (int k = 0; k < g->nscript; k++)
        if (g->script_ent[k] == ent) return k;
    /* else a new row at the count (0x40b248 .. 0x40b2b6 and the same in the others): the variable gets the count,
     * the count goes up. No limit on the rows was found in the original (ASSUMPTIONS.md) */
    if (g->nscript >= g->script_cap) {
        int cap = g->script_cap ? g->script_cap * 2 : 16;
        int *n = realloc(g->script_ent, (size_t)cap * sizeof *n);
        if (!n) return -1;
        g->script_ent = n;
        g->script_cap = cap;
    }
    g->script_ent[g->nscript] = ent;
    return g->nscript++;
}
