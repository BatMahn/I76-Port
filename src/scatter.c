/* scatter.c - the ground scatter, I76.EXE 0x42ed80 / 0x42edc0 (scatter.h) */
#include "scatter.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "defs.h"
#include "geo.h"
#include "scene.h"

#define SC_MAX 64

struct scatter {
    const msn_mission *m;
    int   n;
    float pos[SC_MAX][3];       /* each child's place: the part's position through its parents (the backdrop is at the origin) */
    char  name[SC_MAX][3][9];   /* its names at levels 0 .. 2, state 0 (SGEO groups 0, 2, 4) */
    float gx, gz;               /* the grid corner 0x4d5c68 / 0x4d5c70 */
};

/* 0x4a5a90, by surface type (0x48e380): drawn, and the level 0x47dc70 is asked for */
static const struct { int on, level; } sc_type[8] = { { 1, 0 }, { 1, 1 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 1, 2 }, { 0, 0 }, { 0, 0 } };
/* 0x4d5c78: the nine offsets (x, z) */
static const float sc_off[9][2] = { { -100, -100 }, { 0, -100 }, { 100, -100 }, { -100, 0 }, { 0, 0 }, { 100, 0 }, { -100, 100 }, { 0, 100 }, { 100, 100 } };

scatter *scatter_new(i76fs *fs, const msn_mission *m)
{
    if (!m || !m->backdrop[0] || !strcmp(m->backdrop, "null")) return NULL;
    char file[24];
    size_t len = 0;
    snprintf(file, sizeof file, strchr(m->backdrop, '.') ? "%s" : "%s.sdf", m->backdrop);   /* WRLD +95 keeps the ".sdf" */
    uint8_t *d = i76fs_read(fs, file, &len);
    if (!d) return NULL;
    sdf_def sdf;
    scatter *sc = NULL;
    if (!sdf_load(d, len, &sdf)) {
        /* only class 5 has 0x42ed80 in the class table (0x4d3c20 row 5, slot 2) */
        if (sdf.cls == 5 && sdf.geo.ngroups >= 5 && (sc = calloc(1, sizeof *sc))) {
            sc->m = m;
            sc->gx = sc->gz = -1e-7f;
            const def_part *p = sdf.geo.part;
            /* the children in the list's order: the last part record first (0x41f320) */
            for (int i = sdf.geo.nparts - 1; i >= 0 && sc->n < SC_MAX; i--) {
                if (!p[i].name[0]) continue;
                float at[3] = { p[i].pos[0], p[i].pos[1], p[i].pos[2] };
                const char *parent = p[i].parent;
                for (int depth = 0; depth < 8 && parent[0] && strcmp(parent, "world") && strcmp(parent, "null"); depth++) {
                    int k = 0;
                    while (k < sdf.geo.nparts && strcmp(p[k].name, parent)) k++;
                    if (k == sdf.geo.nparts) break;
                    /* the parent's rows and place (as place_group does): at = parent.pos + at x rows */
                    float q[3];
                    for (int a = 0; a < 3; a++) q[a] = p[k].pos[a] + at[0] * p[k].right[a] + at[1] * p[k].up[a] + at[2] * p[k].fwd[a];
                    memcpy(at, q, sizeof at);
                    parent = p[k].parent;
                }
                memcpy(sc->pos[sc->n], at, sizeof at);
                for (int lv = 0; lv < 3; lv++) snprintf(sc->name[sc->n][lv], 9, "%s", p[(size_t)(2 * lv) * (size_t)sdf.geo.nparts + (size_t)i].name);
                sc->n++;
            }
        }
        sdf_free(&sdf);
    }
    free(d);
    return sc;
}

void scatter_free(scatter *sc) { free(sc); }

/* fprem1 by 100 (round to nearest, ties to even), with 100 added to a negative remainder (`cmp eax, 0x80000000; jbe`:
 * -0.0 is left as it is) */
static float grid_rem(float x)
{
    float r = remainderf(x, 100.0f);
    union { float f; uint32_t u; } b = { r };
    return b.u > 0x80000000u ? r + 100.0f : r;
}

void scatter_draw(scatter *sc, struct scene *s, swr_target *t, const swr_camera *c)
{
    if (!sc || !sc->m || !sc->n) return;
    float cx = c->pos[0], cz = c->pos[2];
    if (cx - sc->gx < 0 || cx - (sc->gx + 100.0f) > 0 || cz - sc->gz < 0 || cz - (sc->gz + 100.0f) > 0) {
        sc->gx = cx - grid_rem(cx);
        sc->gz = cz - grid_rem(cz);
    }
    double h0 = msn_height(sc->m, cx, cz);
    /* 0x58c4a0, built by 0x407550: the models turned to face the camera about the vertical */
    float a = -c->fwd[0], b = -c->fwd[2], l2 = a * a + b * b;
    if (l2 < 1e-5f) { a = 0; b = -1; }
    else { float k = 1.0f / sqrtf(l2); a *= k; b *= k; }
    float r[3] = { b, 0, -a }, u[3] = { 0, 1, 0 }, f[3] = { a, 0, b };
    for (int i = 0; i < sc->n; i++)
        for (int o = 0; o < 9; o++) {
            double px = (double)sc_off[o][0] + (double)sc->pos[i][0] + (double)sc->gx;
            double pz = (double)sc_off[o][1] + (double)sc->pos[i][2] + (double)sc->gz;
            int type = msn_surface(sc->m, (float)px, (float)pz) & 7;
            const char *nm = sc->name[i][sc_type[type].level];
            const geo_model *g = nm[0] && strcmp(nm, "null") ? scene_model(s, nm) : NULL;
            if (!g) return;   /* 0x47dc70 gave no model: the rest of the scatter is not drawn this frame */
            if (g->nvert < 3 || !sc_type[type].on) continue;
            double y = msn_height(sc->m, (float)px, (float)pz);
            if (!(y - h0 <= 5.0)) continue;
            float p[3] = { (float)px, (float)y, (float)pz };
            scene_draw_scatter(s, t, c, nm, r, u, f, p);
        }
}
