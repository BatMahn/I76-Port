/*
 * projtest - a test bench for proj.c: the player's car stands (or drives straight at a set speed) where the mission
 * put it, another car is parked at a set distance in front of it, and one weapon is fired for a while. Prints every
 * shot, hit and explosion, the first projectile's path every 0.1 s, and the target's armour and chassis after.
 *
 *   projtest <gamedir> <mission> <gdf|-> [-slot k] [-dist d] [-side x] [-face deg] [-lift h] [-speed v] [-fire t0 t1]
 *            [-time t] [-radar] [-no-target] [-every s] [-combat] [-fps n] [-target name]
 *
 * -combat: every delivery of damage. -fps: frames a second (default 30; the flame stream depends on it).
 * -target: the target is the first car of that name (vxktrac1 in T01 is tall enough for the Piranha's roof guns:
 * a car settles lower than the harness puts it, and those guns then shoot over a low car on flat ground).
 * -lift: the target that much over the ground (the car's own dynamics drop it again in the frame).
 * gdf: the weapon put in the player's slot k (default 0; "-": keep the car's own); -face: the target's heading
 * relative to the shooter's (0: the same way); -radar: the target is the shooter's radar target (kind 8).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/game.h"
#include "../src/proj.h"

static void place(game *g, int i, const float pos[3], const float right[3], const float up[3], const float fwd[3], float v)
{
    game_entity *e = &g->ent[i];
    dyn_car *c = &e->car;
    for (int k = 0; k < 3; k++) {
        c->pos[k] = pos[k];
        c->right[k] = e->right[k] = right[k];
        c->up[k] = e->up[k] = up[k];
        c->fwd[k] = e->fwd[k] = fwd[k];
        e->pos[k] = pos[k];
        c->vel[k] = fwd[k] * v;
        c->angvel[k] = 0;
    }
    c->speed = fabsf(v);
    c->inv_speed = v != 0 ? 1.0f / fabsf(v) : 1e30f;
    if (e->scene_id >= 0) scene_move(g->scn, e->scene_id, e->right, e->up, e->fwd, e->pos);
}

int main(int argc, char **argv)
{
    char err[256];
    if (argc < 4) {
        fprintf(stderr, "usage: projtest <gamedir> <mission> <gdf|-> [-slot k] [-dist d] [-side x] [-face deg] [-lift h] [-speed v] [-fire t0 t1] [-time t] [-radar] [-no-target] [-every s]\n");
        return 2;
    }
    int slot = 0, radar = 0, notarget = 0, ctrace = 0;
    const char *tname = NULL;
    float fps = 30, dist = 60, side = 0, lift = 0, face = 0, speed = 0, t0 = 1, t1 = 1.05f, total = 8, every = 0.1f;
    for (int i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "-slot") && i + 1 < argc) slot = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-dist") && i + 1 < argc) dist = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-side") && i + 1 < argc) side = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-lift") && i + 1 < argc) lift = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-face") && i + 1 < argc) face = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-speed") && i + 1 < argc) speed = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-time") && i + 1 < argc) total = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-every") && i + 1 < argc) every = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-fire") && i + 2 < argc) { t0 = (float)atof(argv[i + 1]); t1 = (float)atof(argv[i + 2]); i += 2; }
        else if (!strcmp(argv[i], "-target") && i + 1 < argc) tname = argv[++i];
        else if (!strcmp(argv[i], "-fps") && i + 1 < argc) fps = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-radar")) radar = 1;
        else if (!strcmp(argv[i], "-combat")) ctrace = 1;
        else if (!strcmp(argv[i], "-no-target")) notarget = 1;
    }
    i76fs *fs = i76fs_open(argv[1], err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 1; }
    game *g = game_new(fs, argv[2], err, sizeof err);
    if (!g) { fprintf(stderr, "%s\n", err); return 1; }
    int p = g->player;
    if (p < 0) { fprintf(stderr, "no player\n"); return 1; }
    if (strcmp(argv[3], "-") && combat_load_weapon(g, p, slot, argv[3])) { fprintf(stderr, "cannot fit %s in slot %d\n", argv[3], slot); return 1; }
    char names[8][17];
    int ammo[8], nw = combat_weapons(g, p, names, ammo, 8);
    printf("shooter %s, weapons:", g->ent[p].def->name);
    for (int k = 0; k < nw; k++) printf(" %d:%s(%d)", k, names[k], ammo[k]);
    printf("\n");
    /* the shooter where the mission put it; the target: the first other car, parked d ahead */
    float sp[3], sr[3], su[3], sf[3];
    game_entity *pe = &g->ent[p];
    memcpy(sp, pe->pos, sizeof sp); memcpy(sr, pe->right, sizeof sr); memcpy(su, pe->up, sizeof su); memcpy(sf, pe->fwd, sizeof sf);
    float ride = sp[1] - msn_height(g->msn, sp[0], sp[2]);
    int tg = -1;
    for (int i = 0; i < g->nent && !notarget; i++)
        if (i != p && g->ent[i].has_car && g->ent[i].solid && g->ent[i].scene_id >= 0 && g->ent[i].def->cls == 1 &&
            (!tname || !strcmp(g->ent[i].def->name, tname))) { tg = i; break; }
    float tp[3], tr[3], tu[3] = { 0, 1, 0 }, tf[3];
    if (tg >= 0) {
        float a = face * 0.0174533f, c = cosf(a), s = sinf(a);
        for (int k = 0; k < 3; k++) {
            tp[k] = sp[k] + sf[k] * dist + sr[k] * side;
            tf[k] = sf[k] * c + sr[k] * s;
            tr[k] = sr[k] * c - sf[k] * s;
        }
        float tride = g->ent[tg].pos[1] - msn_height(g->msn, g->ent[tg].pos[0], g->ent[tg].pos[2]);
        tp[1] = msn_height(g->msn, tp[0], tp[2]) + tride + lift;
        place(g, tg, tp, tr, tu, tf, 0);
        if (radar) proj_set_radar_target(g, p, tg);
        int arm[4], ch[4];
        combat_vehicle(g, tg, arm, ch);
        printf("target box y %.2f .. %.2f, z %.2f .. %.2f over its origin; ", g->ent[tg].car.box_lo[1], g->ent[tg].car.box_hi[1], g->ent[tg].car.box_lo[2], g->ent[tg].car.box_hi[2]);
        printf("target %s at %.1f %.1f %.1f (%.1f ahead, %.1f right, ground %.2f; shooter at %.1f %.1f %.1f ground %.2f); armour %d %d %d %d chassis %d %d %d %d\n",
               g->ent[tg].def->name, tp[0], tp[1], tp[2], dist, side, msn_height(g->msn, tp[0], tp[2]), sp[0], sp[1], sp[2],
               msn_height(g->msn, sp[0], sp[2]), arm[0], arm[1], arm[2], arm[3], ch[0], ch[1], ch[2], ch[3]);
    }
    proj_trace(g, 1);
    combat_trace(g, ctrace);
    const float dt = 1.0f / fps;
    float next = 0;
    int frames = (int)(total / dt + 0.5f), thrown = 0;
    for (int f = 0; f < frames; f++) {
        float now = f * dt;
        /* the shooter stands, or runs straight at the set speed over the ground */
        for (int k = 0; k < 3; k++) sp[k] += sf[k] * speed * dt;
        sp[1] = msn_height(g->msn, sp[0], sp[2]) + ride;
        place(g, p, sp, sr, su, sf, speed);
        if (tg >= 0) {
            /* the target stays parked unless something threw it */
            if (!thrown) place(g, tg, tp, tr, tu, tf, 0);
        }
        game_input in;
        memset(&in, 0, sizeof in);
        if (now >= t0 && now < t1) in.fire = 1u << slot;
        g->cine = 0;                               /* the bench fires through the opening camera work */
        game_tick(g, &in, dt);
        if (tg >= 0 && !thrown && g->ent[tg].car.vel[1] > 1.0f) {
            thrown = 1;
            printf("  t %6.2f  target thrown: vel %.2f %.2f %.2f spin %.3f %.3f %.3f\n", now + dt, g->ent[tg].car.vel[0], g->ent[tg].car.vel[1],
                   g->ent[tg].car.vel[2], g->ent[tg].car.angvel[0], g->ent[tg].car.angvel[1], g->ent[tg].car.angvel[2]);
        }
        if (now + 1e-4f >= next) {
            next += every;
            int kind;
            float pos[3], tr2, age;
            if (!proj_get(g, 0, &kind, pos, &tr2, &age))
                printf("  t %6.2f  first live projectile: kind %d at %.2f %.2f %.2f, %.2f flown, %.2f s old, %.2f over the ground\n", now + dt,
                       kind, pos[0], pos[1], pos[2], tr2, age, pos[1] - msn_height(g->msn, pos[0], pos[2]));
            if (tg >= 0 && (g->ent[tg].car.flags & 0x400)) printf("  t %6.2f  target on oil (flag 0x400)\n", now + dt);
            proj_stats q;
            proj_get_stats(g, &q);
            if (q.flames) printf("  t %6.2f  flame streams %d, %d points, burns so far %d (%ld)\n", now + dt, q.flames, q.flame_segments, q.flame_hits, q.flame_damage);
        }
    }
    proj_stats ps;
    combat_stats cs;
    proj_get_stats(g, &ps);
    combat_get_stats(g, &cs);
    nw = combat_weapons(g, p, names, ammo, 8);
    printf("fired %d (combat shots %d), hits %d, ground %d, expired %d, explosions %d, area hits %d (%ld), damage dealt %ld; ammunition left %d\n",
           ps.fired, cs.shots, ps.hits, ps.ground, ps.expired, ps.explosions, ps.area_hits, ps.area_damage, cs.damage_dealt, ammo[slot]);
    if (ps.flame_hits) printf("flame: %d burns, %ld damage\n", ps.flame_hits, ps.flame_damage);
    if (tg >= 0) {
        int arm[4], ch[4];
        combat_vehicle(g, tg, arm, ch);
        printf("target after: armour %d %d %d %d chassis %d %d %d %d\n", arm[0], arm[1], arm[2], arm[3], ch[0], ch[1], ch[2], ch[3]);
    }
    game_free(g);
    i76fs_close(fs);
    return 0;
}
