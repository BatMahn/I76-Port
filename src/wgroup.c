/*
 * wgroup.c - the player's weapon groups (wgroup.h), rebuilt from I76.EXE 0x454c20, 0x457020, 0x457160, 0x4561f0,
 * 0x455d90, 0x4577c0, 0x4579b0, 0x457a30, 0x457df0, 0x458030.
 */
#include "wgroup.h"
#include "game.h"
#include "handgun.h"
#include "radar.h"

#include <string.h>

/* 0x457020's table (built on its stack): the group's priority at 5 x b + a; lower sorts first */
static int priority(int a, int b)
{
    static const int t[35] = { 9, 9, 9, 9, 9, 9, 2, 9, 9, 9, 9, 1, 3, 9, 9, 9, 2, 9, 9, 9, 9, 9, 4, 9, 9, 9, 1, 3,
                               9, 9, 9, 9, 9, 9, 9 };
    int i = 5 * b + a;
    return i >= 0 && i < 35 ? t[i] : 9;   /* (outside the table the original reads its own stack) */
}
/* 0x457020: -1 when x goes before y */
static int order(int xa, int xb, int xm, int ya, int yb, int ym)
{
    int px = priority(xa, xb), py = priority(ya, yb);
    if (py > px) return -1;
    if (py < px) return 1;
    return ym > xm ? -1 : ym < xm ? 1 : 0;
}

void wgroup_init(wgroup_set *s)
{
    /* 0x454c20 makes the set: every group and selection entry empty */
    memset(s, 0, sizeof *s);
    for (int i = 0; i < WG_GROUPS; i++) { s->g[i].mount = -1; s->g[i].weapon = -1; s->sel[i] = -1; }
    for (int i = 0; i < WG_WEAPONS; i++) s->group_of[i] = -1;
    s->built = 1;
}

void wgroup_add(wgroup_set *s, int k, int mount, int a, int b, int family, int facing)
{
    if (k < 0 || k >= WG_WEAPONS) return;
    if (s->ngroups < WG_GROUPS) {
        if (mount >= 5) {
            if (mount < WG_GROUPS) { s->g[mount].mount = mount; s->g[mount].a = a; s->g[mount].b = b; s->g[mount].weapon = -1; }
        } else {
            int n = s->ngroups;
            s->g[n].mount = mount; s->g[n].a = a; s->g[n].b = b; s->g[n].weapon = -1;
            /* qsort(groups, n + 1) - an insertion sort gives the same order whenever the keys differ */
            for (int i = 1; i <= n; i++)
                for (int j = i; j > 0 && order(s->g[j].a, s->g[j].b, s->g[j].mount, s->g[j - 1].a, s->g[j - 1].b, s->g[j - 1].mount) < 0; j--) {
                    wgroup_group t = s->g[j];
                    s->g[j] = s->g[j - 1];
                    s->g[j - 1] = t;
                }
            for (int i = 0; i <= n; i++)
                if (s->g[i].weapon >= 0) s->group_of[s->g[i].weapon] = i;
            s->ngroups++;
        }
    }
    /* 0x457160: the first of the 7 groups on the weapon's mount (none: the original makes no weapon) */
    int gi = -1;
    for (int i = 0; i < WG_GROUPS && gi < 0; i++)
        if (s->g[i].mount == mount) gi = i;
    if (gi < 0) return;
    s->group_of[k] = gi;
    s->family[k] = family;
    s->facing[k] = facing;
    s->sel[0] = -1;
    s->g[gi].weapon = k;                         /* 0x454e20 */
}

int wgroup_facing(int b, int a, float dot)
{
    if (b == 3) return 4;
    if (b == 6) return a == 3 ? 8 : 0x10;
    return dot < 0.0f ? 2 : 1;                   /* 0x457759: fcomp 0, "below" -> 2 */
}

void wgroup_select_first(wgroup_set *s)          /* 0x4561f0 (0x4dc2b8 == 0) */
{
    int found = 0;
    for (int i = 0; i < s->ngroups; i++) {
        s->lit[i] = 0;
        if (s->g[i].weapon >= 0 && !found) { found = 1; s->sel[0] = i; s->lit[i] = 1; }
    }
}

static int ok(const wgroup_set *s, int gi, wgroup_usable usable, void *ctx)
{
    (void)s;
    return gi >= 0 && gi < WG_GROUPS && s->g[gi].weapon >= 0 && usable(ctx, s->g[gi].weapon);
}

/* 0x457a30 */
static void cycle(wgroup_set *s, wgroup_usable usable, void *ctx, int *sounds)
{
    int cur = s->sel[0], i = cur;
    if (cur == -1) return;
    for (;;) {
        int insel = 0, cand = -1;
        i++;
        if (i == 5) i = -1;
        else if (i == cur) cand = s->g[i].weapon;
        else {
            for (int k = 0; k < 5; k++)
                if (s->sel[k] == i) insel = 1;
            if (!insel && ok(s, i, usable, ctx)) cand = s->g[i].weapon;
        }
        if (cand != -1) break;
        if (i != cur || insel) continue;
        break;
    }
    if (i == cur) return;
    for (int k = 0; k < 7; k++) {
        if (s->sel[k] != -1) s->lit[k] = 0;      /* (the slot's flag, not the group's) */
        s->sel[k] = -1;
    }
    s->sel[0] = i;
    *sounds |= WG_SOUND_CAMMO;
    s->lit[i] = 1;
    s->cycles++;
}

/* 0x458030 */
static void link_up(wgroup_set *s, wgroup_usable usable, void *ctx, int *sounds)
{
    int cur = s->sel[0];
    if (cur == -1 || s->g[cur].weapon == -1 || s->sel[1] != -1) return;
    int w0 = s->g[cur].weapon, n = 1, i = cur;
    do {
        i++;
        int w = i < WG_GROUPS ? s->g[i].weapon : -1;
        if (w != -1 && i != cur && s->facing[w] == s->facing[w0] && s->family[w] == s->family[w0] && usable(ctx, w)) {
            if (n < 7) s->sel[n++] = i;
            *sounds |= WG_SOUND_CAMMO;
            s->lit[i] = 1;
            s->links++;
        }
        if (i == 5) i = -1;
    } while (i != cur);
    s->sel[0] = cur;
}

/* 0x457df0 */
static void unlink_all(wgroup_set *s, int *sounds)
{
    if (s->sel[0] == -1 || s->g[s->sel[0]].weapon == -1 || s->sel[1] == -1) return;
    for (int k = 1; k < 7; k++) {
        if (s->sel[k] == -1) continue;
        *sounds |= WG_SOUND_CAMMO;
        s->lit[k] = 0;
        s->sel[k] = -1;
    }
}

unsigned wgroup_frame(wgroup_set *s, int fire, int cyc, int link, const int hp[5], wgroup_usable usable, void *ctx,
                      int *sounds)
{
    unsigned mask = 0;
    *sounds = 0;
    if (!s->built) return 0;
    /* 0x4577c0 (a hand out: the hand guns' triggers, handgun.c) */
    if (s->hand_path) mask = s->hand_bits;
    else for (int gi = 0; gi < 5; gi++) {
        int w = s->g[gi].weapon;
        if (w < 0) continue;
        int in_sel = 0;
        for (int k = 0; k < 5; k++)
            if (s->sel[k] == s->group_of[w]) in_sel = 1;
        if ((in_sel && fire) || hp[gi]) {
            if (usable(ctx, w)) mask |= 1u << w;
            else *sounds |= WG_SOUND_WMISS;
        }
    }
    /* 0x4579b0 */
    int any = 0;
    for (int gi = 0; gi < 5; gi++) any |= ok(s, gi, usable, ctx);
    if (!any) return mask;
    /* a selected weapon with no hit points left: cycle */
    if (s->sel[0] != -1 && s->g[s->sel[0]].weapon != -1 && !usable(ctx, s->g[s->sel[0]].weapon)) cyc = 1;
    if (cyc) cycle(s, usable, ctx, sounds);
    if (link) s->linked = !s->linked;
    if (s->linked == 1) link_up(s, usable, ctx, sounds);
    else unlink_all(s, sounds);
    return mask;
}

/* ---- the game's side ---- */

static int usable(void *ctx, int k)
{
    /* the weapon's hit points (W+0xc) over its type's (+0x5c) above 0 (0x456830 on the x87: fcomp 0, "not equal";
     * 0 / 0 is unordered and counts as 0) - wreck.c's 0x42bf90 lowers them through combat.c */
    const game *g = ctx;
    int hp = 0, hp_max = 0;
    if (!combat_weapon_hp(g, g->player, k, &hp, &hp_max)) return 1;
    return hp > 0;
}

void wgroup_build(const game *g, wgroup_set *s)
{
    int mount, a, b, family;
    float dot;
    wgroup_init(s);
    for (int k = 0; k < WG_WEAPONS && combat_weapon_place(g, g->player, k, &mount, &a, &b, &family, &dot) == 0; k++)
        wgroup_add(s, k, mount, a, b, family, wgroup_facing(b, a, dot));
    wgroup_select_first(s);
}

unsigned wgroup_tick(game *g, const game_input *in)
{
    wgroup_set *s = &g->wgroup;
    if (g->player < 0) return 0;
    if (!s->built) wgroup_build(g, s);
    int sounds = 0, cycles = s->cycles;
    /* 0x4577c0's choice and the hand path (handgun.c): groups 5 / 6, their rounds (W+0x18) */
    s->hand_path = !handgun_away(g);
    s->hand_bits = 0;
    if (s->hand_path) {
        int ammo[WG_WEAPONS] = { 0 }, w5 = s->g[5].weapon, w6 = s->g[6].weapon;
        char names[WG_WEAPONS][17];
        int n = combat_weapons(g, g->player, names, ammo, WG_WEAPONS);
        s->hand_bits = handgun_triggers(g, in->weapon_fire, w5 < n ? w5 : -1, w6 < n ? w6 : -1, w5 >= 0 && w5 < n ? ammo[w5] : 0,
                                        w6 >= 0 && w6 < n ? ammo[w6] : 0);
    }
    unsigned mask = wgroup_frame(s, in->weapon_fire, in->weapon_cycle, in->weapon_link, in->hardpoint_fire, usable, g, &sounds);
    if (s->cycles != cycles) radar_camera_off(g);   /* 0x457a30 -> 0x421480 (radar.c) */
    /* 0x4765d0 plays at the dashboard's entity (0x4db470), part of the player's car: here at the car */
    if (sounds & WG_SOUND_CAMMO) sfx_play(g, "cammo.wav", g->player);
    if (sounds & WG_SOUND_WMISS) sfx_play(g, "wmiss.wav", g->player);
    return mask;
}
