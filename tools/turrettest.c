/*
 * turrettest - a test bench for turret.c: a car with a turret (the player's, or any car of the mission by name) stands
 * where the mission put it, a target car is parked beside it, the target is made the shooter's radar target, and the
 * turret's trigger is held. Every 0.5 s: the gun's heading and pitch in the world against the bearing and elevation
 * of the target, and the shots and hits so far; at the end the target's armour and chassis.
 *
 *   turrettest <gamedir> <mission> [-shooter name] [-gdf file] [-slot k] [-target name] [-dist d] [-side x]
 *              [-fire t0 t1] [-time t] [-no-radar] [-turn deg-per-s] [-every s] [-combat] [-png prefix]
 *              [-tspeed v]
 *
 * -shooter: the first car of that definition name (default: the player's car); -gdf: put that weapon in its slot k
 * (default 0; the bench finds the shooter's first turret otherwise); -dist / -side: where the target is parked,
 * ahead and to the right of the shooter (default 0, 25: beside it); -no-radar: no radar target (the turret goes
 * back to rest); -turn: the shooter spins on the spot at that rate (degrees a second) - the turret must keep up;
 * -tspeed v: the target starts at v (m/s) the shooter's way and is left to its own dynamics and driver (it is no
 *   longer held in place);
 * -png: a picture from behind and over the shooter at each report (prefix00.png ...).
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
        c->pos[k] = e->pos[k] = pos[k];
        c->right[k] = e->right[k] = right[k];
        c->up[k] = e->up[k] = up[k];
        c->fwd[k] = e->fwd[k] = fwd[k];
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
    if (argc < 3) {
        fprintf(stderr, "usage: turrettest <gamedir> <mission> [-shooter name] [-gdf file] [-slot k] [-target name] [-dist d] [-side x] [-fire t0 t1] [-time t] [-no-radar] [-turn deg] [-every s] [-combat]\n");
        return 2;
    }
    const char *sname = NULL, *tname = NULL, *gdf = NULL, *png = NULL;
    int pngs = 0;
    int slot = -1, radar = 1, ctrace = 0;
    float tspeed = 0, dist = 0, side = 25, t0 = 3, t1 = 9, total = 10, turn = 0, every = 0.5f;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "-shooter") && i + 1 < argc) sname = argv[++i];
        else if (!strcmp(argv[i], "-gdf") && i + 1 < argc) gdf = argv[++i];
        else if (!strcmp(argv[i], "-slot") && i + 1 < argc) slot = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-target") && i + 1 < argc) tname = argv[++i];
        else if (!strcmp(argv[i], "-dist") && i + 1 < argc) dist = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-side") && i + 1 < argc) side = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-time") && i + 1 < argc) total = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-turn") && i + 1 < argc) turn = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-every") && i + 1 < argc) every = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-fire") && i + 2 < argc) { t0 = (float)atof(argv[i + 1]); t1 = (float)atof(argv[i + 2]); i += 2; }
        else if (!strcmp(argv[i], "-no-radar")) radar = 0;
        else if (!strcmp(argv[i], "-tspeed") && i + 1 < argc) tspeed = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-combat")) ctrace = 1;
        else if (!strcmp(argv[i], "-png") && i + 1 < argc) png = argv[++i];
    }
    i76fs *fs = i76fs_open(argv[1], err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 1; }
    game *g = game_new(fs, argv[2], err, sizeof err);
    if (!g) { fprintf(stderr, "%s\n", err); return 1; }
    int p = g->player;
    if (sname) {
        p = -1;
        for (int i = 0; i < g->nent && p < 0; i++)
            if (g->ent[i].has_car && !strcmp(g->ent[i].def->name, sname)) p = i;
    }
    if (p < 0) { fprintf(stderr, "no shooter\n"); return 1; }
    if (gdf && combat_load_weapon(g, p, slot < 0 ? 0 : slot, gdf)) { fprintf(stderr, "cannot fit %s\n", gdf); return 1; }
    combat_gun gun[8];
    int ng = combat_guns(g, p, gun, 8);
    if (slot < 0)
        for (int k = 0; k < ng && slot < 0; k++)
            if (gun[k].turret) slot = k;
    if (slot < 0 || slot >= ng || !gun[slot].turret) { fprintf(stderr, "the shooter has no turret\n"); return 1; }
    char names[8][17];
    int ammo[8];
    combat_weapons(g, p, names, ammo, 8);
    printf("shooter %s (class %u%s), turret: slot %d %s\n", g->ent[p].def->name, g->ent[p].def->cls, p == g->player ? ", the player" : "",
           slot, names[slot]);
    float sp[3], sr[3], su[3], sf[3];
    game_entity *pe = &g->ent[p];
    memcpy(sp, pe->pos, sizeof sp); memcpy(sr, pe->right, sizeof sr); memcpy(su, pe->up, sizeof su); memcpy(sf, pe->fwd, sizeof sf);
    int tg = -1;
    for (int i = 0; i < g->nent; i++)
        if (i != p && g->ent[i].has_car && g->ent[i].solid && g->ent[i].scene_id >= 0 && g->ent[i].def->cls == 1 &&
            (!tname || !strcmp(g->ent[i].def->name, tname))) { tg = i; break; }
    if (tg < 0) { fprintf(stderr, "no target\n"); return 1; }
    float tp[3], tu[3] = { 0, 1, 0 }, tr[3], tf[3];
    for (int k = 0; k < 3; k++) {
        tp[k] = sp[k] + sf[k] * dist + sr[k] * side;
        tf[k] = sf[k];
        tr[k] = sr[k];
    }
    float tride = g->ent[tg].pos[1] - msn_height(g->msn, g->ent[tg].pos[0], g->ent[tg].pos[2]);
    tp[1] = msn_height(g->msn, tp[0], tp[2]) + tride;
    place(g, tg, tp, tr, tu, tf, tspeed);
    if (radar) proj_set_radar_target(g, p, tg);
    printf("target %s parked %.1f ahead, %.1f right%s\n", g->ent[tg].def->name, dist, side, radar ? "; it is the shooter's radar target" : "; no radar target");
    combat_trace(g, ctrace);
    const float dt = 1.0f / 30.0f;
    float next = 0, yaw0 = atan2f(sf[0], sf[2]);
    int frames = (int)(total / dt + 0.5f);
    long fired0 = 0, hits0 = 0, dealt0 = 0;
    for (int f = 0; f < frames; f++) {
        float now = f * dt;
        if (turn != 0) {
            float a = yaw0 + turn * 0.0174533f * now, c = cosf(a), s = sinf(a);
            sf[0] = s; sf[1] = 0; sf[2] = c;
            sr[0] = c; sr[1] = 0; sr[2] = -s;
            su[0] = 0; su[1] = 1; su[2] = 0;
        }
        place(g, p, sp, sr, su, sf, 0);
        if (tspeed == 0) place(g, tg, tp, tr, tu, tf, 0);
        game_input in;
        memset(&in, 0, sizeof in);
        if (now >= t0 && now < t1) {
            if (p == g->player) in.fire = 1u << slot;
            else combat_pull(g, p, slot);
        }
        g->cine = 0;
        game_tick(g, &in, dt);
        place(g, p, sp, sr, su, sf, 0);
        if (now + 1e-4f >= next) {
            next += every;
            ng = combat_guns(g, p, gun, 8);
            const combat_gun *k = &gun[slot];
            float d[3], c[3];
            const game_entity *te = &g->ent[tg];
            for (int i = 0; i < 3; i++) c[i] = te->pos[i] + te->right[i] * te->bound_centre[0] + te->up[i] * te->bound_centre[1] + te->fwd[i] * te->bound_centre[2];
            for (int i = 0; i < 3; i++) d[i] = c[i] - k->pos[i];
            float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            float cosang = (d[0] * k->fwd[0] + d[1] * k->fwd[1] + d[2] * k->fwd[2]) / (dl > 0 ? dl : 1);
            float gh = atan2f(k->fwd[0], k->fwd[2]) * 57.29578f, gp = asinf(k->fwd[1]) * 57.29578f;
            float th = atan2f(d[0], d[2]) * 57.29578f, tpch = asinf(d[1] / dl) * 57.29578f;
            float ch = atan2f(sf[0], sf[2]) * 57.29578f;
            long fired, hits, dealt;
            combat_shooter(g, p, &fired, &hits, &dealt);
            printf("  t %5.2f  car heading %7.1f  gun heading %7.1f pitch %5.1f  target bearing %7.1f elevation %5.1f  off by %5.2f deg  shots %ld hits %ld (+%ld / +%ld)\n",
                   now + dt, ch, gh, gp, th, tpch, acosf(cosang > 1 ? 1 : cosang < -1 ? -1 : cosang) * 57.29578f, fired, hits, fired - fired0, hits - hits0);
            if (png) {
                static swr_target *pic;
                static const uint8_t sky[3] = { 120, 150, 200 };
                char name[300];
                if (!pic) pic = swr_new(640, 480);
                swr_camera cam = { .focal = 1.2f, .znear = 0.2f };
                float eye[3] = { sp[0] - sf[0] * 3, sp[1] + 9, sp[2] - sf[2] * 3 };
                swr_look(&cam, eye, atan2f(sf[0], sf[2]), -1.2f);
                swr_clear(pic, sky, sky);
                scene_draw(g->scn, pic, &cam, 500.0f);
                snprintf(name, sizeof name, "%s%02d.png", png, pngs++);
                swr_write_png(pic, name);
            }
            fired0 = fired;
            hits0 = hits;
            dealt0 = dealt;
        }
    }
    (void)dealt0;
    long fired, hits, dealt;
    combat_shooter(g, p, &fired, &hits, &dealt);
    int arm[4], chs[4];
    combat_vehicle(g, tg, arm, chs);
    combat_stats cs;
    combat_get_stats(g, &cs);
    printf("all shots %d, hits %d, on the ground %d\n", cs.shots, cs.hits, cs.ground_hits);
    printf("shots %ld, hits %ld, damage dealt %ld; target armour %d %d %d %d chassis %d %d %d %d\n", fired, hits, dealt, arm[0], arm[1], arm[2],
           arm[3], chs[0], chs[1], chs[2], chs[3]);
    game_free(g);
    i76fs_close(fs);
    return 0;
}
