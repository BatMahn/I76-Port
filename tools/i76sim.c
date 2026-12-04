/*
 * i76sim - play a mission without a window: fixed 30 frames a second (-fps n for another rate), scripted controls, the script's messages on
 * stdout and PNG frames from the chase camera. The port's regression harness for the game runtime.
 *
 *   i76sim <gamedir> <mission> <seconds> [frames-prefix [every-seconds]] [-drive "t:throttle:steer ..."]
 *
 * -drive: key changes at times t (seconds), e.g. "0:1:0 6:1:1 9:1:0 20:-1:0": throttle 1 = the accelerate key,
 * -1 = the brake key, -2 = the emergency brake; steer 1 = the right key, -1 = the left key. Default: accelerate.
 * -trace: one line of the car's state every half second.
 * -chase name: the player's car follows the script entity of that name (a driver told to follow), to play a
 *   mission through without a person.
 * -wav file: the sound mix (22,050 Hz, 16-bit stereo) as a WAV.
 * -ram: with -chase, the player's car makes for the target itself instead of a place behind it.
 * -script: every script action call, the first time and whenever its arguments change.
 * -watch name: one line of that script entity's car and driver every two seconds ("player" for the player's).
 * -fire "t0-t1:mask ...": hold the triggers of the player's weapons in mask (bit k: its k-th weapon, the order of
 *   its .VCF's WEPN chunks) from t0 to t1 seconds.
 * -release t0 t1: with -chase, hand the car to the keys from t0 to t1 seconds (then the chase goes on).
 * -combat: every delivery of damage.
 * -wreck: every blow to a car's components, deaths, falls, destroyed parts and knocked signs (wreck.c), and each
 *   car's component hit points at the end.
 * -aim x z d: once released, the keys drive the car to within d of the point (x, z), turn it to face the point and
 *   hold it still there - a scripted gunner for testing weapons.
 * -screen n: what the frames show over the picture - 0 the original's gauges (hud.h; the default), 1 the notepad,
 *   2 the map; each frame's line on stdout gives what the gauges were showing.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/game.h"
#include "../src/hud.h"

int main(int argc, char **argv)
{
    char err[300] = "";
    if (argc < 4) { fprintf(stderr, "usage: i76sim <gamedir> <mission> <seconds> [frames-prefix [every-seconds]] [-drive \"t:throttle:steer ...\"]\n"); return 2; }
    const char *drive = "0:1:0", *prefix = NULL;
    float every = 5;
    int trace = 0, script = 0, watch_ent = -1, ram = 0;
    float fps = 30.0f;
    const char *watch = NULL;
    const char *chase = NULL, *fire = NULL;
    float release = -1, release_end = 1e30f, aim_x = 0, aim_z = 0, aim_d = 0;
    int chase_ent = -1, ctrace = 0, wtrace = 0;
    int aim = 0, screen = 0;
    FILE *wav = NULL;
    long wav_frames = 0, loud = 0;
    for (int i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "-drive") && i + 1 < argc) drive = argv[++i];
        else if (!strcmp(argv[i], "-trace")) trace = 1;
        else if (!strcmp(argv[i], "-script")) script = 1;
        else if (!strcmp(argv[i], "-ram")) ram = 1;
        else if (!strcmp(argv[i], "-fps") && i + 1 < argc) fps = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-watch") && i + 1 < argc) watch = argv[++i];
        else if (!strcmp(argv[i], "-chase") && i + 1 < argc) chase = argv[++i];
        else if (!strcmp(argv[i], "-wav") && i + 1 < argc) wav = fopen(argv[++i], "wb");
        else if (!strcmp(argv[i], "-fire") && i + 1 < argc) fire = argv[++i];
        else if (!strcmp(argv[i], "-release") && i + 2 < argc) { release = (float)atof(argv[i + 1]); release_end = (float)atof(argv[i + 2]); i += 2; }
        else if (!strcmp(argv[i], "-combat")) ctrace = 1;
        else if (!strcmp(argv[i], "-wreck")) wtrace = 1;
        else if (!strcmp(argv[i], "-screen") && i + 1 < argc) screen = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-aim") && i + 3 < argc) {
            aim = 1; aim_x = (float)atof(argv[i + 1]); aim_z = (float)atof(argv[i + 2]); aim_d = (float)atof(argv[i + 3]); i += 3;
        }
        else if (!prefix) prefix = argv[i];
        else every = (float)atof(argv[i]);
    }
    i76fs *fs = i76fs_open(argv[1], err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 1; }
    game *g = game_new(fs, argv[2], err, sizeof err);
    if (!g) { fprintf(stderr, "%s\n", err); return 1; }
    int resolved = 0;
    for (int i = 0; i < g->msn->fsm.nentity; i++) resolved += g->script_ent[i] >= 0;
    printf("%s: %d entities, player %s, script entities resolved %d of %d, %d objectives, %d machines\n", g->msn->name, g->nent,
           g->player >= 0 ? g->ent[g->player].def->name : "(none)", resolved, g->msn->fsm.nentity, g->nobjective,
           g->msn->fsm.nmachine);
    if (g->player >= 0) {
        const dyn_car *c = &g->ent[g->player].car;
        printf("  car: %.0f kg, %s %.0f kW, wheelbase %.2f m, track %.2f m, rear axle at %.2f\n", c->mass, g->ent[g->player].engine_name,
               c->engine.peak / 1000, c->wheelbase, c->track, c->pivot);
    }
    for (int i = 0; i < g->nobjective; i++) printf("  objective %d%s: %s\n", i + 1, g->objective_state[i] & OBJ_HIDDEN ? " (hidden)" : "", g->objective[i]);
    if (g->player >= 0) {
        char names[8][17];
        int ammo[8], n = combat_weapons(g, g->player, names, ammo, 8), arm[4], ch[4];
        printf("  weapons:");
        for (int k = 0; k < n; k++) printf(" [%d] %s (%d)", k, names[k], ammo[k]);
        if (!combat_vehicle(g, g->player, arm, ch)) printf("; armour %d %d %d %d, chassis %d %d %d %d", arm[0], arm[1], arm[2], arm[3], ch[0], ch[1], ch[2], ch[3]);
        printf("\n");
    }
    for (int i = 0; chase && i < g->msn->fsm.nentity; i++)
        if (!strcmp(g->msn->fsm.entity[i].name, chase)) g->autopilot = g->script_ent[i];
    g->script_trace = script;
    combat_trace(g, ctrace);
    wreck_trace(g, wtrace);
    if (ram) g->autopilot_gap = 0;
    for (int i = 0; watch && i < g->msn->fsm.nentity; i++)
        if (!strcmp(g->msn->fsm.entity[i].name, watch)) watch_ent = g->script_ent[i];
    if (watch && !strcmp(watch, "player")) watch_ent = g->player;
    if (chase && g->autopilot < 0) fprintf(stderr, "no script entity named %s\n", chase);
    swr_target *t = prefix ? swr_new(640, 480) : NULL;   /* the original's 640 x 480 layout (hud.c) */
    hud *hd = prefix ? hud_new(g) : NULL;
    float seconds = (float)atof(argv[3]), next_shot = 0;
    unsigned seen = 0;
    int shots = 0;
    game_input in = { 0 };
    const char *dp = drive;
    float dnext = 0;
    for (int frame = 0; (float)frame / fps < seconds && !g->ended; frame++) {
        float now = (float)frame / fps;
        while (dp && *dp && now >= dnext) {
            float tt = 0, th = 0, st = 0;
            int used = 0;
            if (sscanf(dp, " %f:%f:%f%n", &tt, &th, &st, &used) != 3) { dp = NULL; break; }
            if (now < tt) { dnext = tt; break; }
            in.up = th > 0.5f;
            in.down = th < -0.5f;
            in.right = st > 0.5f;
            in.left = st < -0.5f;
            in.ebrake = th < -1.5f;
            dp += used;
            dnext = 0;
        }
        if (chase_ent < 0) chase_ent = g->autopilot;
        if (release >= 0 && now >= release && now < release_end && g->autopilot >= 0) { g->autopilot = -1; in.up = in.down = in.left = in.right = 0; dp = NULL; }
        if (release >= 0 && now >= release_end && g->autopilot < 0 && chase_ent >= 0) { g->autopilot = chase_ent; in.up = in.down = in.left = in.right = 0; }
        if (aim && release >= 0 && now >= release && now < release_end && g->player >= 0) {
            /* the scripted gunner: turn toward the point at a crawl, then stand on the brake */
            const game_entity *e = &g->ent[g->player];
            float dx = aim_x - e->pos[0], dz = aim_z - e->pos[2], want = atan2f(dx, dz), err = want - e->yaw;
            while (err > 3.14159265f) err -= 6.2831853f;
            while (err < -3.14159265f) err += 6.2831853f;
            int far = dx * dx + dz * dz > aim_d * aim_d, turning = fabsf(err) > 0.01f;
            in.right = turning && err > 0;
            in.left = turning && err < 0;
            in.up = (far || turning) && e->car.speed < (far ? 8.0f : 3.0f);
            in.down = (!far && !turning) || e->car.speed > (far ? 10.0f : 4.0f);
        }
        in.fire = 0;
        for (const char *fp = fire; fp && *fp;) {
            float t0 = 0, t1 = 0;
            unsigned mask = 0;
            int used = 0;
            if (sscanf(fp, " %f-%f:%u%n", &t0, &t1, &mask, &used) != 3) break;
            if (now >= t0 && now < t1) in.fire |= mask;
            fp += used;
        }
        int touched = g->collisions;
        float before = g->player >= 0 ? g->ent[g->player].car.speed : 0;
        game_tick(g, &in, 1.0f / fps);
        hud_tick(hd, g);
        if (g->collisions != touched && g->player >= 0 && trace)
            printf("  [%6.2f] objects touched (%d so far): the player's car %.1f -> %.1f mph\n", g->time, g->collisions, before * 2.23694f,
                   g->ent[g->player].car.speed * 2.23694f);
        {
            int16_t pcm[2205 * 2];
            int ns = (int)(22050.0f / fps);
            if (ns > 2205) ns = 2205;
            snd_mix(g->sound, pcm, ns);
            for (int i = 0; i < ns; i++) loud += pcm[2 * i] > 200 || pcm[2 * i] < -200 || pcm[2 * i + 1] > 200 || pcm[2 * i + 1] < -200;
            if (wav) {
                if (!wav_frames) { unsigned char h[44] = { 0 }; fwrite(h, 1, 44, wav); }
                fwrite(pcm, 4, (size_t)ns, wav);
            }
            wav_frames += ns;
        }
        if (trace && g->player >= 0 && frame % 15 == 14) {
            const dyn_car *c = &g->ent[g->player].car;
            printf("  t %5.1f  %6.1f mph  gear %d  %4.0f rpm  %3.0f kW  flags %05x  surface %d  pos %.1f %.1f %.1f  heading %.0f\n", g->time,
                   c->speed * 2.23694f, c->engine.gear, c->engine.rpm, c->engine.power / 1000, (unsigned)c->flags, c->surface, c->pos[0],
                   c->pos[1], c->pos[2], g->ent[g->player].yaw * 57.29578f);
        }
        if (watch_ent >= 0 && frame % (int)(fps * 2) == (int)(fps * 2) - 1) {
            const game_entity *e = &g->ent[watch_ent];
            const dyn_car *c = &e->car;
            printf("  t %5.1f  %s at %.0f %.0f  %5.1f mph  throttle %5.2f steer %5.2f  gear %d  flags %05x  surface %d", g->time, watch, c->pos[0], c->pos[2],
                   c->speed * 2.23694f, c->throttle, c->steer, c->engine.gear, (unsigned)c->flags, c->surface);
            if (e->ai && e->ai->depth >= 0)
                printf("  behaviour %d  state %d  point %d/%d  node %d/%d", e->ai->stack[e->ai->depth], e->ai->state, e->ai->point, e->ai->npoints, e->ai->node, e->ai->nnodes);
            printf("\n");
        }
        for (; seen < g->log_total; seen++) {
            unsigned back = g->log_total - seen;
            if (back <= (unsigned)g->nlog) printf("  [%6.2f] %s\n", g->time, g->log[g->nlog - (int)back]);
        }
        if (t && now >= next_shot) {
            static const uint8_t sky_top[3] = { 96, 140, 200 }, sky_low[3] = { 214, 200, 170 };
            swr_camera cam = { .focal = 1.2f, .znear = 0.2f };
            char name[400];
            {
                uint8_t haze[3];
                if (!scene_sky_colour(g->scn, haze)) swr_clear(t, haze, haze);
                else swr_clear(t, sky_top, sky_low);
            }
            game_camera(g, &cam, 11.0f, 3.5f);
            scene_draw(g->scn, t, &cam, 700.0f);
            hud_draw(hd, g, t, screen);
            if (hd && g->player >= 0) {
                hud_state hs;
                hud_get_state(hd, &hs);
                const dyn_car *c = &g->ent[g->player].car;
                printf("  frame %02d at %.2f s: %.2f mph (speedometer frame %d), %.0f rpm (tachometer frame %d), selector %d, gear %d, "
                       "heading %.1f (compass strip x %d), radar step %d range %d: %d blips\n", shots, g->time, c->engine.mph, hs.speed_frame,
                       c->engine.rpm, hs.rpm_frame, c->mode, c->engine.gear, hs.heading_deg, hs.compass_x, hs.radar_frame, hs.radar_range,
                       hs.radar_drawn);
                for (int k = 0; k < hs.ncontact; k++) {
                    int e = hs.contact_ent[k];
                    const char *who = g->ent[e].def->name;
                    for (int i = 0; i < g->msn->fsm.nentity; i++)
                        if (g->script_ent[i] == e) who = g->msn->fsm.entity[i].name;
                    const game_entity *p = &g->ent[g->player];
                    printf("    radar: %-10s %6.1f across %6.1f ahead -> pixel (%d, %d), fade %d\n", who,
                           p->right[0] * (g->ent[e].pos[0] - p->pos[0]) + p->right[2] * (g->ent[e].pos[2] - p->pos[2]),
                           p->fwd[0] * (g->ent[e].pos[0] - p->pos[0]) + p->fwd[2] * (g->ent[e].pos[2] - p->pos[2]),
                           hs.contact_px[k], hs.contact_py[k], hs.contact_age[k]);
                }
            }
            snprintf(name, sizeof name, "%s%02d.png", prefix, shots++);
            swr_write_png(t, name);
            next_shot += every;
        }
    }
    if (g->player >= 0) {
        const game_entity *e = &g->ent[g->player];
        printf("after %.1f s: player at %.1f %.1f %.1f, %.1f mph, heading %.0f\n", g->time, e->pos[0], e->pos[1], e->pos[2],
               e->car.speed * 2.23694f, e->yaw * 57.29578f);
    }
    for (int i = 0; i < g->nobjective; i++) printf("  objective %d: state %d\n", i + 1, g->objective_state[i]);
    for (int i = 0; i < g->msn->fsm.nentity; i++) {
        int k = g->script_ent[i];
        if (k >= 0 && g->ent[k].has_car && k != g->player) {
            const ai_car *a = g->ent[k].ai;
            printf("  %-10s at %.0f %.0f, %.0f mph", g->msn->fsm.entity[i].name, g->ent[k].pos[0], g->ent[k].pos[2], g->ent[k].car.speed * 2.23694f);
            if (a && a->depth >= 0) {
                printf(", behaviour");
                for (int d = 0; d <= a->depth; d++) printf(" %d", a->stack[d]);
                if (a->stack[0] >= 22 && a->stack[0] <= 27) printf(" (path %d point %d/%d, route node %d/%d)", a->path, a->point, a->npoints, a->node, a->nnodes);
            }
            printf("\n");
            if (a && a->entered[6]) {
                /* the drivers' fight (ai_combat.c): rows entered, triggers pulled, and as a shooter */
                long fired, hits, dealt;
                combat_shooter(g, k, &fired, &hits, &dealt);
                printf("    fight: rows entered 6 x%ld, 7 x%ld, 20 x%ld, 21 x%ld, 28 x%ld, 29 x%ld, 16 x%ld, 18 x%ld; %ld trigger pulls, %ld shots, %ld hits, %ld damage dealt\n",
                       a->entered[6], a->entered[7], a->entered[20], a->entered[21], a->entered[28], a->entered[29], a->entered[16], a->entered[18],
                       a->pulls, fired, hits, dealt);
            }
        }
    }
    {
        combat_stats cs;
        combat_get_stats(g, &cs);
        printf("combat: %d shots in %d projectiles, %d hits, %ld damage counted, %ld past armour and chassis, %d parts and %d objects destroyed, %d hard ground hits\n",
               cs.shots, cs.projectiles, cs.hits, cs.damage_dealt, cs.penetrated, cs.parts_destroyed, cs.objects_destroyed, cs.ground_hits);
        for (int i = 0; i < g->msn->fsm.nentity; i++) {
            int k = g->script_ent[i], arm[4], ch[4], hp, hpm, cls;
            if (k < 0) continue;
            if (!combat_vehicle(g, k, arm, ch)) {
                printf("  %-10s armour %d %d %d %d, chassis %d %d %d %d%s\n", g->msn->fsm.entity[i].name, arm[0], arm[1], arm[2], arm[3], ch[0], ch[1], ch[2], ch[3],
                       g->ent[k].dead ? ", dead" : "");
                int whp[10], wmax[10];
                if (wtrace && wreck_components(g, k, whp, wmax)) {
                    static const char *const sn[10] = { "FR", "FL", "MR", "ML", "RR", "RL", "driver", "engine", "susp", "brakes" };
                    printf("  %-10s components:", "");
                    for (int s = 0; s < 10; s++) if (wmax[s] >= 0) printf(" %s %d/%d", sn[s], whp[s], wmax[s]);
                    printf("; health %.1f%%\n", combat_health(g, k));
                }
            }
            else if (!combat_part(g, k, 0, &hp, &hpm, &cls)) {
                printf("  %-10s parts:", g->msn->fsm.entity[i].name);
                for (int p = 0; !combat_part(g, k, p, &hp, &hpm, &cls); p++) if (hpm > 0) printf(" %d: %d/%d", p, hp, hpm);
                printf("%s\n", g->ent[k].dead ? ", destroyed" : "");
            }
        }
    }
    printf("script actions not implemented yet, by calls:");
    for (int i = 0; i <= FSM_ACTION_COUNT; i++)
        if (g->unhandled[i]) printf(" %s x%d", i < FSM_ACTION_COUNT ? fsm_action_name(i) : "(unknown)", g->unhandled[i]);
    printf("\n");
    if (g->collisions) printf("collisions between objects: %d\n", g->collisions);
    printf("sound: %.1f s mixed, %.1f s of it audible\n", (double)wav_frames / 22050.0, (double)loud / 22050.0);
    if (wav) {
        unsigned char h[44] = { 'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,2,0,0x22,0x56,0,0,0x88,0x58,1,0,4,0,16,0,'d','a','t','a',0,0,0,0 };
        unsigned long bytes = (unsigned long)wav_frames * 4, riff = bytes + 36;
        for (int i = 0; i < 4; i++) { h[4 + i] = (unsigned char)(riff >> (8 * i)); h[40 + i] = (unsigned char)(bytes >> (8 * i)); }
        rewind(wav);
        fwrite(h, 1, 44, wav);
        fclose(wav);
    }
    int errors = 0;
    for (int m = 0; m < fsm_machines(g->script); m++) errors += fsm_vm_of(g->script, m)->error != 0;
    printf("interpreter errors: %d\n", errors);
    swr_free(t);
    hud_free(hd);
    game_free(g);
    i76fs_close(fs);
    return errors != 0;
}
