/*
 * i76tool - look inside an Interstate '76 game folder.
 *   i76tool <gamedir> list                 every archived file (ZFS files, then PAK members)
 *   i76tool <gamedir> extract <name> [out] one file, by name
 *   i76tool <gamedir> msn <mission>        a mission's world, zones, roads, objects and script tables
 *   i76tool <gamedir> fsm <mission>        the mission script's code listing
 *   i76tool <gamedir> check                load everything the port has a loader for and count what fails
 */
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "../src/bwd2.h"
#include "../src/defs.h"
#include "../src/fsm.h"
#include "../src/geo.h"
#include "../src/i76fs.h"
#include "../src/msn.h"
#include "../src/tex.h"

static int ends(const char *s, const char *ext)
{
    size_t l = strlen(s), e = strlen(ext);
    return l >= e && !strcmp(s + l - e, ext);
}

static int cmd_msn(i76fs *fs, const char *name)
{
    char err[200] = "";
    msn_mission *m = msn_load(fs, name, err, sizeof err);
    if (!m) { fprintf(stderr, "%s\n", err); return 1; }
    printf("mission %s  (revisions: world %u terrain %u roads %u objects %u script %u)\n", m->name, m->rev_w, m->rev_t,
           m->rev_r, m->rev_o, m->rev_a);
    printf("  intro %s  outro %s  palette %s  lum %s  tbl %s\n", m->intro, m->outro, m->palette, m->lum, m->tbl);
    printf("  notepad %s  sky %s  backdrop %s  surface %s  overview %s\n", m->notepad, m->sky, m->backdrop, m->surface,
           m->overview);
    int x0 = MSN_ZMAP, x1 = -1, z0 = MSN_ZMAP, z1 = -1;
    for (int z = 0; z < MSN_ZMAP; z++)
        for (int x = 0; x < MSN_ZMAP; x++)
            if (m->zmap[z][x] != 0xff) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (z < z0) z0 = z;
                if (z > z1) z1 = z;
            }
    printf("  terrain %s: %d zones%s, zone map x %d..%d z %d..%d\n", m->terfile, m->nzone, m->ter ? "" : " (file missing)",
           x0, x1, z0, z1);
    int pts = 0;
    for (int i = 0; i < m->nroad; i++) pts += m->road[i].npoints;
    printf("  roads: %d segments, %d cross-sections\n", m->nroad, pts);
    printf("  objects: %d\n", m->nobject);
    for (int i = 0; i < m->nobject; i++) {
        const msn_object *o = &m->object[i];
        printf("    %-8s class %2u  %9.1f %7.1f %9.1f  ground %7.1f  %04x %04x\n", o->name, o->cls, o->pos[0], o->pos[1],
               o->pos[2], msn_height(m, o->pos[0], o->pos[2]), o->flags, o->team);
    }
    const msn_fsm *f = &m->fsm;
    printf("  script: %d actions, %d entities, %d sounds, %d paths, %d machines, %d constants, %d instructions\n",
           f->naction, f->nentity, f->nsound, f->npath, f->nmachine, f->nconst, f->ncode);
    for (int i = 0; i < f->nentity; i++) { char id[9]; bwd2_objname(id, (const uint8_t *)f->entity[i].id); printf("    entity %-24s object %s\n", f->entity[i].name, id); }
    for (int i = 0; i < f->nsound; i++) printf("    sound  %s\n", f->sound[i]);
    for (int i = 0; i < f->npath; i++)
        printf("    path   %-24s %d points, from %.0f %.0f\n", f->path[i].name, f->path[i].npoints, f->path[i].npoints ? f->path[i].pts[0] : 0, f->path[i].npoints ? f->path[i].pts[2] : 0);
    if (getenv("I76_PATHS"))                     /* every point (x z) of every path */
        for (int i = 0; i < f->npath; i++) {
            printf("    path %d %s:", i, f->path[i].name);
            for (int k = 0; k < f->path[i].npoints; k++) printf(" %.0f:%.0f", f->path[i].pts[3 * k], f->path[i].pts[3 * k + 2]);
            printf("\n");
        }
    if (getenv("I76_ROADS"))                     /* every road: its type and the middle of every 10th cross-section */
        for (int i = 0; i < m->nroad; i++) {
            const msn_road *r = &m->road[i];
            printf("    road %d type %u, %d points:", i, r->type, r->npoints);
            for (int k = 0; k < r->npoints; k = k + 10 < r->npoints || k == r->npoints - 1 ? k + 10 : r->npoints - 1) {
                const float *q = r->pts + 6 * k;
                printf(" %.0f:%.0f", (q[0] + q[3]) * 0.5f, (q[2] + q[5]) * 0.5f);
            }
            printf("\n");
        }
    msn_free(m);
    return 0;
}

static int cmd_fsm(i76fs *fs, const char *name)
{
    char err[200] = "";
    msn_mission *m = msn_load(fs, name, err, sizeof err);
    if (!m) { fprintf(stderr, "%s\n", err); return 1; }
    const msn_fsm *f = &m->fsm;
    for (int i = 0; i < f->nmachine; i++) {
        printf("machine %d: start %u, %u arguments:", i, f->machine[i].start, f->machine[i].nargs);
        for (uint32_t k = 0; k < f->machine[i].nargs && k < 40; k++) printf(" %u", f->machine[i].arg[k]);
        printf("\n");
    }
    for (int i = 0; i < f->nconst; i++) printf("var %d = %d\n", i, (int)f->constant[i]);
    for (int i = 0; i < f->ncode; i++) {
        printf("%5d: %-8s %d", i, fsm_op_name(f->code[i].op), f->code[i].arg);
        if (f->code[i].op == 13 && f->code[i].arg >= 0 && f->code[i].arg < f->naction) printf("   ; %s", f->action[f->code[i].arg]);
        printf("\n");
    }
    msn_free(m);
    return 0;
}

static int g_calls[FSM_ACTION_COUNT + 1];
static int count_action(void *user, fsm_run *run, int machine, int id, int argc)
{
    (void)user; (void)run; (void)machine; (void)argc;
    g_calls[id >= 0 && id < FSM_ACTION_COUNT ? id : FSM_ACTION_COUNT]++;
    return -1;
}

static int cmd_check(i76fs *fs)
{
    int scripts = 0, machines = 0, vm_errors = 0, unknown_actions = 0, dangling = 0;
    int n = i76fs_count(fs), bad = 0;
    int geo = 0, tex = 0, sdf = 0, vdf = 0, vcf = 0, vtf = 0, wdf = 0, msn = 0, miss_geo = 0, miss_tex = 0, texrefs = 0;
    int gdf = 0, weapons = 0, weapons_bad = 0, armoured = 0;
    for (int i = 0; i < n; i++) {
        size_t len = 0;
        const char *name = i76fs_name(fs, i, NULL, NULL);
        int kind = ends(name, ".geo") ? 1 : ends(name, ".vqm") || ends(name, ".map") || ends(name, ".tmt") ? 2
                 : ends(name, ".sdf") ? 3 : ends(name, ".vdf") ? 4 : ends(name, ".vcf") ? 5 : ends(name, ".vtf") ? 6
                 : ends(name, ".wdf") ? 7 : ends(name, ".gdf") ? 8 : 0;
        if (!kind) continue;
        uint8_t *d = i76fs_read(fs, name, &len);
        int ok = 0;
        if (kind == 1) {
            geo_model *g = geo_load(d, len);
            ok = g != NULL;
            geo++;
            for (int f = 0; g && f < g->nface; f++) {
                const char *t = g->face[f].texture;
                if (!t[0] || (t[0] == 'v' && t[2] == ' ')) continue;   /* untextured, or a vehicle paint slot */
                char n2[32];
                int found = 0;
                static const char *const ext[] = { ".tmt", ".vqm", ".map" };
                for (int e = 0; e < 3 && !found; e++) {
                    snprintf(n2, sizeof n2, "%s%s", t, ext[e]);
                    found = i76fs_exists(fs, n2);
                }
                texrefs++;
                miss_tex += !found;
            }
            geo_free(g);
        } else if (kind == 2) {
            tex_image *t = tex_load(fs, name);
            char first[1][9];
            ok = t != NULL;
            /* a table that parses but names a texture the disc does not have: the disc's own loose end */
            if (!ok && ends(name, ".tmt") && tex_tmt(d, len, first, 1) > 0) { ok = 1; dangling++; printf("note: %s names %s, which is not on the disc\n", name, first[0]); }
            tex++;
            tex_free(t);
        } else if (kind == 3) {
            sdf_def s;
            ok = !sdf_load(d, len, &s);
            sdf++;
            for (int k = 0; ok && k < s.geo.nparts * s.geo.ngroups; k++) {
                char g[16];
                if (!strcmp(s.geo.part[k].name, "null") || !s.geo.part[k].name[0]) continue;
                snprintf(g, sizeof g, "%s.geo", s.geo.part[k].name);
                miss_geo += !i76fs_exists(fs, g);
            }
            sdf_free(&s);
        } else if (kind == 4) {
            vdf_def v;
            ok = !vdf_load(d, len, &v);
            vdf++;
            for (int k = 0; ok && k < v.geo.nparts * v.geo.ngroups; k++) {
                char g[16];
                if (!strcmp(v.geo.part[k].name, "null") || !v.geo.part[k].name[0]) continue;
                snprintf(g, sizeof g, "%s.geo", v.geo.part[k].name);
                miss_geo += !i76fs_exists(fs, g);
            }
            vdf_free(&v);
        } else if (kind == 5) {
            vcf_def v;
            ok = !vcf_load(d, len, &v);
            if (ok && !(i76fs_exists(fs, v.vdf) && i76fs_exists(fs, v.vtf))) { dangling++; printf("note: %s names %s / %s, not both on the disc\n", name, v.vdf, v.vtf); }
            vcf++;
            armoured += ok && v.armour[0] > 0 && v.chassis[0] > 0;
            /* every weapon: its GDF loads, and the body has the hardpoint its WEPN names (0x4863d0 -> 0x487020) */
            size_t l2 = 0, l3 = 0;
            uint8_t *dv = ok ? i76fs_read(fs, v.vdf, &l2) : NULL;
            vdf_def body;
            int have_body = dv && !vdf_load(dv, l2, &body);
            for (int k = 0; ok && k < v.nweapon; k++) {
                char gn[24];
                gdf_def gd;
                snprintf(gn, sizeof gn, "%s", v.weapon[k].gdf);
                uint8_t *dg = i76fs_read(fs, gn, &l3);
                int wok = dg && !gdf_load(dg, l3, &gd), hard = 0;
                for (int h = 0; have_body && h < body.nhard; h++) hard |= body.hard[h].mount == v.weapon[k].mount;
                weapons++;
                if (!wok || !hard) { weapons_bad++; printf("FAILED %s weapon %d: %s%s\n", name, k, gn, !wok ? " does not load" : " has no hardpoint"); }
                free(dg);
            }
            if (have_body) vdf_free(&body);
            free(dv);
        } else if (kind == 6) {
            vtf_def v;
            ok = !vtf_load(d, len, &v);
            vtf++;
        } else if (kind == 8) {
            gdf_def g;
            /* the fields the port uses must make sense: a kind, a positive speed or a dropper, a rate */
            ok = !gdf_load(d, len, &g) && g.ngpof == 4 && g.kind >= 1 && g.kind <= 19 && g.ord_kind == g.kind && g.rate > 0 && g.burst >= 1;
            gdf++;
        } else {
            wdf_def w;
            ok = !wdf_load(d, len, &w);
            wdf++;
            wdf_free(&w);
        }
        if (!ok) { bad++; printf("FAILED %s\n", name); }
        free(d);
    }
    /* missions: the Missions folder next to the archive */
    char dir[1200];
    static const char *const sub[] = { "MISSIONS", "missions", "Missions" };
    int objs = 0, nodef = 0, offground = 0;
    for (int s = 0; s < 3; s++) {
        snprintf(dir, sizeof dir, "%s/%s", i76fs_dir(fs), sub[s]);
        DIR *dp = opendir(dir);
        if (!dp) continue;
        struct dirent *e;
        while ((e = readdir(dp)) != NULL) {
            char low[64], err[200] = "";
            size_t l = strlen(e->d_name);
            if (l < 5 || l > 60) continue;
            for (size_t k = 0; k <= l; k++) low[k] = (char)tolower((unsigned char)e->d_name[k]);
            if (!ends(low, ".msn")) continue;
            msn_mission *m = msn_load(fs, low, err, sizeof err);
            msn++;
            if (!m || !m->ter) { bad++; printf("FAILED %s %s\n", low, m ? "(terrain missing)" : err); msn_free(m); continue; }
            for (int i = 0; i < m->fsm.naction; i++) unknown_actions += fsm_action_id(m->fsm.action[i]) < 0;
            if (m->fsm.nmachine) {
                /* every machine for 100 ticks with no world behind it: the interpreter must stay inside its stack and code */
                fsm_run *run = fsm_start(&m->fsm, count_action, NULL);
                scripts++;
                for (int tick = 0; run && tick < 100; tick++)
                    for (int k = 0; k < fsm_machines(run); k++) fsm_run_machine(run, k);
                for (int k = 0; run && k < fsm_machines(run); k++) {
                    machines++;
                    if (fsm_vm_of(run, k)->error) { vm_errors++; printf("FAILED %s machine %d: interpreter error %d\n", low, k, fsm_vm_of(run, k)->error); }
                }
                fsm_free(run);
            }
            for (int i = 0; i < m->nobject; i++) {
                const msn_object *o = &m->object[i];
                char f[20];
                if (!strcmp(o->name, "spawn") || !strcmp(o->name, "regen")) continue;
                snprintf(f, sizeof f, "%s%s", o->name, msn_is_vehicle(o->cls) ? ".vcf" : ".sdf");
                objs++;
                if (!i76fs_exists(fs, f)) nodef++;
                if (fabsf(o->pos[1] - msn_height(m, o->pos[0], o->pos[2])) > 3.0f) offground++;
            }
            msn_free(m);
        }
        closedir(dp);
        break;
    }
    printf("models %d, textures %d, structures %d, vehicles %d (+%d configurations, %d paint sets), wheels %d, missions %d\n",
           geo, tex, sdf, vdf, vcf, vtf, wdf, msn);
    printf("part models missing: %d; face textures missing: %d of %d\n", miss_geo, miss_tex, texrefs);
    printf("weapons: %d definitions; %d weapons fitted by the configurations, %d not loadable or without a hardpoint; %d configurations with armour\n",
           gdf, weapons, weapons_bad, armoured);
    printf("mission objects: %d, without a definition file: %d, more than 3 units off the terrain: %d\n", objs, nodef, offground);
    printf("scripts: %d missions, %d machines run for 100 ticks, %d interpreter errors, %d action names outside the original's table\n",
           scripts, machines, vm_errors, unknown_actions);
    printf("%d files with references the disc cannot satisfy (listed above)\n", dangling);
    printf("%d files failed\n", bad);
    return bad != 0 || vm_errors != 0 || weapons_bad != 0;
}

int main(int argc, char **argv)
{
    char err[300] = "";
    if (argc < 3) {
        fprintf(stderr, "usage: i76tool <gamedir> list | extract <name> [out] | msn <mission> | fsm <mission> | check\n");
        return 2;
    }
    i76fs *fs = i76fs_open(argv[1], err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 1; }
    int rc = 2;
    if (!strcmp(argv[2], "list")) {
        for (int i = 0; i < i76fs_count(fs); i++) {
            size_t size;
            int where;
            const char *n = i76fs_name(fs, i, &size, &where);
            printf("%-16s %9zu %s\n", n, size, where ? "pak" : "zfs");
        }
        rc = 0;
    } else if (!strcmp(argv[2], "extract") && argc >= 4) {
        size_t len = 0;
        uint8_t *d = i76fs_read(fs, argv[3], &len);
        FILE *f = d ? fopen(argc > 4 ? argv[4] : argv[3], "wb") : NULL;
        if (f) { fwrite(d, 1, len, f); fclose(f); rc = 0; }
        else { fprintf(stderr, "%s: not found or cannot write\n", argv[3]); rc = 1; }
        free(d);
    } else if (!strcmp(argv[2], "msn") && argc >= 4) rc = cmd_msn(fs, argv[3]);
    else if (!strcmp(argv[2], "fsm") && argc >= 4) rc = cmd_fsm(fs, argv[3]);
    else if (!strcmp(argv[2], "check")) rc = cmd_check(fs);
    else fprintf(stderr, "unknown command\n");
    i76fs_close(fs);
    return rc;
}
