/*
 * i76shot - render a mission or a single object to a PNG with the reference software rasteriser.
 *   i76shot <gamedir> <mission> <out.png> [x y z yaw pitch]     (angles in degrees; default: behind the first vehicle)
 *   i76shot <gamedir> -vcf <name> <out.png> [palette.act [lights]]  one vehicle, three-quarter view ("lights": its
 *                                                                   head and brake light parts shown, as by night)
 *   i76shot <gamedir> -sdf <name> <out.png> [palette.act]       one structure
 *   i76shot <gamedir> -shell <out-prefix> ["script"] [-missionselect]  the menu shell (src/shell.h): its picture after
 *                                                               the script's events, one PNG per "p" and one at the end
 *   i76shot <gamedir> -shelldb <id> <out.png>                   DATABASE.MW2 picture entry <id> (from 1)
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/scene.h"
#include "../src/shell.h"

#define PI 3.14159265f

/* -shell: a PNG of the shell's picture */
typedef struct { const char *prefix; int n; } shell_shots;
static void shell_png(void *ctx, shell *sh)
{
    shell_shots *ss = ctx;
    char path[600];
    swr_target *t = swr_new(SHELL_W, SHELL_H);
    shell_rgb(sh, t->rgb);
    snprintf(path, sizeof path, "%.500s%02d.png", ss->prefix, ss->n++);
    printf("%s: screen %#x%s\n", path, (unsigned)shell_screen(sh), swr_write_png(t, path) ? " (not written)" : "");
    swr_free(t);
}

static int shell_main(i76fs *fs, int argc, char **argv)
{
    char err[300] = "";
    int dev = argc > 5 && !strcmp(argv[argc - 1], "-missionselect");
    shell *sh = shell_new(fs, dev, err, sizeof err);
    if (!sh) { fprintf(stderr, "%s\n", err); return 1; }
    if (!strcmp(argv[2], "-shelldb")) {
        size_t n = 0;
        uint8_t *d = shell_db_entry(sh, atoi(argv[3]), 1, &n), pal[768];
        swr_target *t = swr_new(SHELL_W, SHELL_H);
        uint8_t *pix = calloc(SHELL_W * SHELL_H, 1);
        int r = d && pix ? shell_pcx(d, n, pix, pal) : -1;
        if (!r) for (int i = 0; i < SHELL_W * SHELL_H; i++) memcpy(t->rgb + i * 3, pal + pix[i] * 3, 3);
        printf("entry %s: %zu bytes unpacked, %s\n", argv[3], n, r ? "not a picture" : swr_write_png(t, argv[4]) ? "not written" : argv[4]);
        free(d); free(pix); swr_free(t); shell_free(sh);
        return r != 0;
    }
    shell_shots ss = { argv[3], 0 };
    int r = shell_script(sh, argc > 4 && strcmp(argv[4], "-missionselect") ? argv[4] : "", shell_png, &ss);
    const char *note = shell_note(sh);
    if (note[0]) printf("note: %s\n", note);
    if (r == SHELL_LAUNCH) printf("launch: %s (car %s)\n", shell_mission(sh), shell_vehicle(sh));
    else if (r == SHELL_QUIT) printf("quit\n");
    shell_png(&ss, sh);
    shell_free(sh);
    return 0;
}

int main(int argc, char **argv)
{
    char err[300] = "";
    if (argc < 4) { fprintf(stderr, "usage: i76shot <gamedir> <mission> <out.png> [x y z yaw pitch]\n       i76shot <gamedir> -vcf|-sdf <name> <out.png> [palette.act]\n"); return 2; }
    i76fs *fs = i76fs_open(argv[1], err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 1; }
    if (!strcmp(argv[2], "-shell") || (!strcmp(argv[2], "-shelldb") && argc > 4)) return shell_main(fs, argc, argv);
    swr_target *t = swr_new(960, 600);
    swr_camera cam = { .focal = 1.2f, .znear = 0.2f };
    static const uint8_t sky_top[3] = { 96, 140, 200 }, sky_low[3] = { 214, 200, 170 };
    swr_clear(t, sky_top, sky_low);
    int single = argv[2][0] == '-';
    if (single) {
        if (argc < 5) return 2;
        scene *s = scene_new(fs, NULL);
        static const float r[3] = { 1, 0, 0 }, u[3] = { 0, 1, 0 }, f[3] = { 0, 0, 1 }, p[3] = { 0, 0, 0 };
        scene_set_palette(s, argc > 5 ? argv[5] : "t01.act");
        int id = scene_add(s, argv[3], !strcmp(argv[2], "-vcf"), r, u, f, p), n = scene_object_models(s, id);
        if (argc > 6 && !strcmp(argv[6], "lights")) scene_vehicle_lights(s, id, 1, 1);   /* head and brake lights on */
        if (n <= 0) { fprintf(stderr, "%s: nothing to draw (%d)\n", argv[3], n); return 1; }
        float lo[3], hi[3];
        scene_bounds(s, lo, hi);
        float size = fmaxf(hi[0] - lo[0], fmaxf(hi[1] - lo[1], hi[2] - lo[2]));
        float yaw = 215.0f * PI / 180, pitch = -18.0f * PI / 180, dist = size * 1.1f;
        float centre[3] = { (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2 }, pos[3];
        swr_look(&cam, centre, yaw, pitch);
        for (int k = 0; k < 3; k++) pos[k] = centre[k] - cam.fwd[k] * dist;
        swr_look(&cam, pos, yaw, pitch);
        scene_draw(s, t, &cam, 1e9f);
        printf("%s: %d models\n", argv[3], n);
        if (swr_write_png(t, argv[4])) { fprintf(stderr, "cannot write %s\n", argv[4]); return 1; }
        scene_free(s);
    } else {
        msn_mission *m = msn_load(fs, argv[2], err, sizeof err);
        if (!m) { fprintf(stderr, "%s\n", err); return 1; }
        scene *s = scene_new(fs, m);
        int failed = scene_add_mission_objects(s);
        float pos[3] = { 0, 0, 0 }, yaw = 0, pitch = -8.0f * PI / 180;
        if (argc >= 9) {
            for (int k = 0; k < 3; k++) pos[k] = (float)atof(argv[4 + k]);
            yaw = (float)atof(argv[7]) * PI / 180;
            pitch = (float)atof(argv[8]) * PI / 180;
        } else {
            const msn_object *o = NULL;
            for (int i = 0; i < m->nobject && !o; i++)
                if (msn_is_vehicle(m->object[i].cls) && strcmp(m->object[i].name, "spawn") && strcmp(m->object[i].name, "regen")) o = &m->object[i];
            if (!o && m->nobject) o = &m->object[0];
            if (o) {
                yaw = atan2f(o->fwd[0], o->fwd[2]);
                pos[0] = o->pos[0] - sinf(yaw) * 14;
                pos[2] = o->pos[2] - cosf(yaw) * 14;
                pos[1] = msn_height(m, pos[0], pos[2]) + 4.0f;
            }
        }
        swr_look(&cam, pos, yaw, pitch);
        { uint8_t haze[3]; if (!scene_sky_colour(s, haze)) swr_clear(t, haze, haze); }
        scene_draw(s, t, &cam, 900.0f);
        printf("%s: %d objects, %d models placed, %d definitions failed; camera %.1f %.1f %.1f yaw %.0f\n", m->name, m->nobject,
               scene_models(s), failed, pos[0], pos[1], pos[2], yaw * 180 / PI);
        if (swr_write_png(t, argv[3])) { fprintf(stderr, "cannot write %s\n", argv[3]); return 1; }
        scene_free(s);
        msn_free(m);
    }
    swr_free(t);
    i76fs_close(fs);
    return 0;
}
