/*
 * missions.c - script actions rebuilt while playing the story missions through (missions.h).
 */
#include "missions.h"

#include "fsm.h"
#include "game.h"

int missions_action(game *g, int m, int id, int argc)
{
    fsm_vm *vm = fsm_vm_of(g->script, m);
    if (id != FSM_ISWITHINENEMY) return -2;
    if (!vm || argc < 2) return 0;
    int32_t *me = fsm_ref(g->script, m, vm->arg[0]), *dist = fsm_ref(g->script, m, vm->arg[1]);
    if (!me || !dist || *me < 0 || *me >= g->nscript || g->script_ent[*me] < 0) return 0;
    /* case 44 of 0x40d0d0: the result is 0x409810(entity, &distance). The entity's team is its +0x10 bits 16 - 18;
     * then for teams 1 .. 7 other than that one (team 0 is never looked at), every member of the team's list
     * (0x4edd30 + 0x100 per team, counts at 0x505464 - the lists allEnemyDead, 0x409770, walks: the teams' cars)
     * whose entity flag 0x200 (dead) is clear: true at once if its squared distance in x and z is below the
     * distance squared (an integer product, compared as a float) */
    const game_entity *e = &g->ent[g->script_ent[*me]];
    int team = e->def->team & 7;
    float r2 = (float)(*dist * *dist);
    for (int i = 0; i < g->nent; i++) {
        const game_entity *o = &g->ent[i];
        int t = o->def->team & 7;
        if (!o->has_car || t == 0 || t == team || o->dead) continue;
        double dx = o->pos[0] - e->pos[0], dz = o->pos[2] - e->pos[2];
        if (dx * dx + dz * dz < r2) return 1;
    }
    return 0;
}
