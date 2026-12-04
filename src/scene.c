#include "scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "defs.h"
#include "geo.h"

typedef struct { float r[3], u[3], f[3], p[3]; } xf;   /* world = p + x r + y u + z f */

typedef struct cache_ent {
    char  name[24];
    void *ptr;
    struct cache_ent *next;
} cache_ent;

typedef struct {
    geo_model *geo;
    const uint8_t *fcol; /* each face's colour as a palette index (0x47d2d0 -> 0x43c050) */
    xf         local;    /* in the object's space */
    xf         m;        /* in the world */
    vtf_def   *vtf;      /* the vehicle's paint, NULL for structures */
    float      centre[3], radius;
    int        boxed;    /* box_lo .. box_r are worked out */
    float      box_lo[3], box_hi[3], box_r;
    int        has_rec;  /* an SDF part: what its record gives (0x494790) */
    float      rec_centre[3], rec_radius, rec_half[3];
    uint32_t   rec_flags, rec_cls;
    int        part;     /* its record in the definition's part table (group 0), -1 for wheels */
    int        decal;    /* wreck.c: a destroyed state, drawn winning depth ties like a road (ASSUMPTIONS.md) */
} inst;

typedef struct { int first, count; } scene_obj;

typedef struct { int x, z, level; } leaf;

typedef struct { const geo_model *g; uint8_t *col; } fcol_ent;

struct scene {
    i76fs *fs;
    const msn_mission *msn;
    uint8_t pal[768];
    uint8_t lum[65536];
    int     have_lum;
    cache_ent *geos, *texs, *fcols;
    tex_image *sky;
    tex_image *ground[3];      /* the terrain's textures by detail slot (0x48e6a0, 0x48e550) */
    tex_image *road[30];       /* the road textures (0x490de0) */
    tex_image *sun;            /* the sun or moon (0x43a0d0) */
    float   light[3];          /* towards the sun (0x5e0460) */
    float   strength, ambient; /* the time of day's sun strength (0x43a0c0) and ambient (0x43a0b0) */
    int     day;               /* the time of day's first word: 1 = the sun lights the models (0x43aa90) */
    float   far;               /* the camera's far distance (WRLD +298) */
    leaf   *leaves;
    int     nleaf, capleaf;
    int8_t *lvl;               /* the leaf level of every cell of the terrain pass's square */
    size_t  caplvl;
    double sky_u, sky_v;    /* the clouds' drift (0x4edc28, 0x4ed9d8) */
    inst *in;
    int   n, cap;
    vtf_def **vtfs;
    int   nvtf;
    scene_obj *obj;
    int   nobj;
};

static void xf_dir(const xf *m, const float v[3], float o[3])
{
    for (int i = 0; i < 3; i++) o[i] = v[0] * m->r[i] + v[1] * m->u[i] + v[2] * m->f[i];
}
static void xf_point(const xf *m, const float v[3], float o[3])
{
    xf_dir(m, v, o);
    for (int i = 0; i < 3; i++) o[i] += m->p[i];
}
/* child given in parent's space -> world */
static xf xf_mul(const xf *parent, const xf *child)
{
    xf o;
    xf_dir(parent, child->r, o.r);
    xf_dir(parent, child->u, o.u);
    xf_dir(parent, child->f, o.f);
    xf_point(parent, child->p, o.p);
    return o;
}
static xf xf_from(const float r[3], const float u[3], const float f[3], const float p[3])
{
    xf o;
    memcpy(o.r, r, sizeof o.r);
    memcpy(o.u, u, sizeof o.u);
    memcpy(o.f, f, sizeof o.f);
    memcpy(o.p, p, sizeof o.p);
    return o;
}

static void *cache_get(cache_ent *list, const char *name, int *found)
{
    for (cache_ent *e = list; e; e = e->next)
        if (!strcmp(e->name, name)) { *found = 1; return e->ptr; }
    *found = 0;
    return NULL;
}
static void cache_put(cache_ent **list, const char *name, void *ptr)
{
    cache_ent *e = calloc(1, sizeof *e);
    if (!e) return;
    snprintf(e->name, sizeof e->name, "%s", name);
    e->ptr = ptr;
    e->next = *list;
    *list = e;
}

static geo_model *get_geo(scene *s, const char *part)
{
    int found;
    geo_model *g = cache_get(s->geos, part, &found);
    if (found) return g;
    char file[24];
    size_t len = 0;
    snprintf(file, sizeof file, "%s.geo", part);
    uint8_t *d = i76fs_read(s->fs, file, &len);
    g = d ? geo_load(d, len) : NULL;
    free(d);
    cache_put(&s->geos, part, g);
    return g;
}

static tex_image *get_tex(scene *s, const char *name)
{
    int found;
    tex_image *t = cache_get(s->texs, name, &found);
    if (found) return t;
    t = tex_load(s->fs, name);
    cache_put(&s->texs, name, t);
    return t;
}

/* 0x43c050: the palette entry nearest to an RGB colour (squared distance over r, g, b / 255; the first of equals) */
static uint8_t nearest(const uint8_t *pal, const uint8_t rgb[3])
{
    float best = 1e6f;
    int bi = 0;
    for (int i = 0; i < 256; i++) {
        float d = 0;
        for (int k = 0; k < 3; k++) {
            float e = (float)rgb[k] / 255.0f - (float)pal[i * 3 + k] / 255.0f;
            d += e * e;
        }
        if (d < best) { best = d; bi = i; }
    }
    return (uint8_t)bi;
}

static void fcol_fill(const scene *s, fcol_ent *e)
{
    for (int f = 0; f < e->g->nface; f++) e->col[f] = nearest(s->pal, e->g->face[f].rgb);
}

static const uint8_t *get_fcol(scene *s, const char *part, const geo_model *g)
{
    int found;
    fcol_ent *e = cache_get(s->fcols, part, &found);
    if (found) return e ? e->col : NULL;
    e = malloc(sizeof *e);
    if (e) {
        e->g = g;
        e->col = malloc((size_t)g->nface + 1);
        if (e->col) fcol_fill(s, e);
        else { free(e); e = NULL; }
    }
    cache_put(&s->fcols, part, e);
    return e ? e->col : NULL;
}

/* the time-of-day table at 0x4d6858: 8 x { u32 day, char *sun, float angle, float strength, float ambient } */
static const struct { int day; const char *sun; float angle, strength, ambient; } tod[8] = {
    { 0, "nk_1mon1.map", 0.52359879f, 0.09375f, 0 }, { 0, "nk_1mon1.map", 1.22173047f, 0.03125f, 0 },
    { 1, "nk_1sun1.map", 1.30899692f, 0.625f, 0 },   { 1, "nk_1sun1.map", 0.95993108f, 1.0f, 0 },
    { 1, "nk_1sun1.map", 0.17453292f, 1.0f, 0 },     { 1, "nk_1sun1.map", 0.78539813f, 1.0f, 0 },
    { 1, "nk_1sun1.map", 1.22173047f, 1.0f, 0 },     { 1, "nk_1sun1.map", 1.30899692f, 1.0f, 0 },
};

/* the road textures 0x490de0 starts from (the table at 0x4eb3b8) before the mission's .RTM replaces them */
static const char *const road_default[30] = {
    "r2anr_11.map", "r2anr_21.map", "r2anr_31.map", "r2anr_41.map", "r2anr_51.map", "r2anr_61.map", "r2anr_71.map",
    "r2anr_81.map", "r2anr_91.map", "r2anr_01.map", "r2ayr_11.map", "r2ayr_21.map", "r2ayr_31.map", "r2ayr_41.map",
    "r2ayr_51.map", "r2ayr_61.map", "r2ayr_71.map", "r2ayr_81.map", "r2ayr_91.map", "r2ayr_01.map", "r2dnr_17.map",
    "r2dnr_27.map", "r2dnr_37.map", "r2dnr_47.map", "r2dnr_57.map", "r2wnr_19.map", "r2wnr_29.map", "r2wnr_39.map",
    "r2wnr_49.map", "r2wnr_59.map",
};

static void load_world(scene *s, const msn_mission *m)
{
    /* 0x437b40: the palette goes to the screen with entry 0 black; 0x43bcc0 copies the LUM to 0x5c0450 */
    s->pal[0] = s->pal[1] = s->pal[2] = 0;
    s->have_lum = !tex_table(s->fs, m->lum, s->lum);
    /* 0x48e6a0: a surface name whose fifth character is '1' gives three textures with '1', '3', '5' there (0x48e550
     * loads only those); anything else falls back to terr512 / terr128 / terr32 (0x4eb108) */
    static const char *const fallback[3] = { "terr512.map", "terr128.map", "terr32.map" };
    for (int i = 0; i < 3; i++) {
        char n[16];
        if (strlen(m->surface) >= 4 && m->surface[4] == '1') {
            snprintf(n, sizeof n, "%s", m->surface);
            n[4] = (char)('1' + 2 * i);
        } else snprintf(n, sizeof n, "%s", fallback[i]);
        s->ground[i] = tex_load(s->fs, n);
    }
    /* 0x490de0: thirty names, then up to thirty whitespace-separated words of <mission>.rtm over them (at most 15
     * characters each) */
    char names[30][16];
    for (int i = 0; i < 30; i++) snprintf(names[i], sizeof names[i], "%s", road_default[i]);
    char rtm[24];
    size_t len = 0;
    snprintf(rtm, sizeof rtm, "%s.rtm", m->name);
    uint8_t *d = i76fs_read(s->fs, rtm, &len);
    for (size_t at = 0, k = 0; d && k < 30; k++) {
        while (at < len && (d[at] == ' ' || (d[at] >= 9 && d[at] <= 13))) at++;
        if (at >= len) break;
        size_t n = 0;
        while (at < len && !(d[at] == ' ' || (d[at] >= 9 && d[at] <= 13))) {
            if (n < 15) names[k][n++] = (char)d[at];
            at++;
        }
        names[k][n] = 0;
    }
    free(d);
    for (int i = 0; i < 30; i++) s->road[i] = tex_load(s->fs, names[i]);
    /* 0x43a0d0: the hour picks an entry ((hour + 2) mod 24 * 8 / 24); the light is the second row of a rotation by
     * the entry's angle about z (0x451e40), i.e. (sin a, cos a, 0) */
    int h = (int)(m->hour % 24u), e = (h + 2) % 24 * 8 / 24;
    s->light[0] = sinf(tod[e].angle);
    s->light[1] = cosf(tod[e].angle);
    s->light[2] = 0;
    s->strength = tod[e].strength;
    s->ambient = tod[e].ambient;
    s->day = tod[e].day;
    s->sun = tex_load(s->fs, tod[e].sun);
    s->far = m->view ? (float)m->view : 600.0f;
}

scene *scene_new(i76fs *fs, const msn_mission *m)
{
    scene *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->fs = fs;
    s->msn = m;
    for (int i = 0; i < 256; i++) s->pal[i * 3] = s->pal[i * 3 + 1] = s->pal[i * 3 + 2] = (uint8_t)i;
    if (m) {
        tex_palette(fs, m->palette, s->pal);
        s->sky = m->sky[0] ? tex_load(fs, m->sky) : NULL;
        load_world(s, m);
    } else {
        /* no mission: the sun of the afternoon entry, for looking at single objects */
        s->light[0] = sinf(tod[5].angle);
        s->light[1] = cosf(tod[5].angle);
        s->strength = 1;
        s->day = 1;
        s->far = 600;
    }
    return s;
}

int scene_set_palette(scene *s, const char *act)
{
    if (tex_palette(s->fs, act, s->pal)) return -1;
    s->pal[0] = s->pal[1] = s->pal[2] = 0;
    /* the LUM of the same name, if there is one (the missions name theirs alike: t01.act, t01.lum) */
    char lum[24];
    snprintf(lum, sizeof lum, "%s", act);
    char *dot = strrchr(lum, '.');
    if (dot && strlen(dot) == 4) {
        strcpy(dot, ".lum");
        s->have_lum = !tex_table(s->fs, lum, s->lum);
    }
    for (cache_ent *e = s->fcols; e; e = e->next)
        if (e->ptr) fcol_fill(s, e->ptr);
    return 0;
}
int scene_models(const scene *s) { return s->n; }

void scene_free(scene *s)
{
    if (!s) return;
    for (cache_ent *e = s->geos, *n; e; e = n) { n = e->next; geo_free(e->ptr); free(e); }
    for (cache_ent *e = s->texs, *n; e; e = n) { n = e->next; tex_free(e->ptr); free(e); }
    for (cache_ent *e = s->fcols, *n; e; e = n) {
        n = e->next;
        if (e->ptr) free(((fcol_ent *)e->ptr)->col);
        free(e->ptr);
        free(e);
    }
    for (int i = 0; i < 3; i++) tex_free(s->ground[i]);
    for (int i = 0; i < 30; i++) tex_free(s->road[i]);
    tex_free(s->sun);
    free(s->leaves);
    free(s->lvl);
    for (int i = 0; i < s->nvtf; i++) free(s->vtfs[i]);
    free(s->vtfs);
    tex_free(s->sky);
    free(s->in);
    free(s->obj);
    free(s);
}

static void inst_bounds(inst *in)
{
    const geo_model *g = in->geo;
    in->boxed = 0;
    if (!g) { memcpy(in->centre, in->m.p, sizeof in->centre); in->radius = 0; return; }   /* wreck.c: a part with no model */
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    for (int i = 0; i < g->nvert; i++) {
        float w[3];
        xf_point(&in->m, g->pos + i * 3, w);
        for (int k = 0; k < 3; k++) {
            if (w[k] < lo[k]) lo[k] = w[k];
            if (w[k] > hi[k]) hi[k] = w[k];
        }
    }
    float r2 = 0;
    for (int k = 0; k < 3; k++) {
        in->centre[k] = g->nvert ? (lo[k] + hi[k]) * 0.5f : in->m.p[k];
        float d = g->nvert ? (hi[k] - lo[k]) * 0.5f : 0;
        r2 += d * d;
    }
    in->radius = sqrtf(r2);
}

static int place(scene *s, geo_model *g, const uint8_t *fcol, const xf *local, const xf *object, vtf_def *vtf, const def_part *rec)
{
    if (s->n == s->cap) {
        int cap = s->cap ? s->cap * 2 : 256;
        inst *p = realloc(s->in, (size_t)cap * sizeof *p);
        if (!p) return -1;
        s->in = p;
        s->cap = cap;
    }
    inst *in = &s->in[s->n++];
    in->geo = g;
    in->fcol = fcol;
    in->local = *local;
    in->m = xf_mul(object, local);
    in->vtf = vtf;
    in->part = -1;
    in->has_rec = rec != NULL;
    if (rec) {
        memcpy(in->rec_centre, rec->centre, sizeof in->rec_centre);
        memcpy(in->rec_half, rec->half, sizeof in->rec_half);
        in->rec_radius = rec->radius;
        in->rec_flags = rec->flags;
        in->rec_cls = rec->cls;
    }
    inst_bounds(in);
    return 0;
}

/* one group of a part table: each part's transform through its parent chain ("world" = the object) */
static int place_group(scene *s, const def_parts *tab, int group, const xf *base, const xf *object, vtf_def *vtf, int sdf)
{
    int placed = 0;
    if (group >= tab->ngroups) return 0;
    const def_part *p = tab->part + (size_t)group * (size_t)tab->nparts;
    for (int i = 0; i < tab->nparts; i++) {
        if (!p[i].name[0] || !strcmp(p[i].name, "null")) continue;
        xf m = xf_from(p[i].right, p[i].up, p[i].fwd, p[i].pos);
        const char *parent = p[i].parent;
        for (int depth = 0; depth < 16 && strcmp(parent, "world") && strcmp(parent, "null") && parent[0]; depth++) {
            int k = 0;
            for (; k < tab->nparts; k++)
                if (!strcmp(p[k].name, parent)) break;
            if (k == tab->nparts) break;
            xf pm = xf_from(p[k].right, p[k].up, p[k].fwd, p[k].pos);
            m = xf_mul(&pm, &m);
            parent = p[k].parent;
        }
        if (base) m = xf_mul(base, &m);
        geo_model *g = get_geo(s, p[i].name);
        if (g && !place(s, g, get_fcol(s, p[i].name, g), &m, object, vtf, sdf ? &p[i] : NULL)) { placed++; s->in[s->n - 1].part = group == 0 ? i : -1; }
    }
    return placed;
}

int scene_add(scene *s, const char *name, int vehicle, const float right[3], const float up[3], const float fwd[3],
              const float pos[3])
{
    char file[24];
    size_t len = 0;
    xf object = xf_from(right, up, fwd, pos);
    int placed = -1, first = s->n;
    snprintf(file, sizeof file, "%s%s", name, vehicle ? ".vcf" : ".sdf");
    uint8_t *d = i76fs_read(s->fs, file, &len);
    if (!d) return -1;
    if (!vehicle) {
        sdf_def sdf;
        if (!sdf_load(d, len, &sdf)) {
            placed = place_group(s, &sdf.geo, 0, NULL, &object, NULL, 1);
            sdf_free(&sdf);
        }
    } else {
        vcf_def vcf;
        if (!vcf_load(d, len, &vcf)) {
            size_t l2 = 0;
            uint8_t *d2 = i76fs_read(s->fs, vcf.vdf, &l2);
            vdf_def vdf;
            if (d2 && !vdf_load(d2, l2, &vdf)) {
                vtf_def *vtf = calloc(1, sizeof *vtf);
                size_t l3 = 0;
                uint8_t *d3 = i76fs_read(s->fs, vcf.vtf, &l3);
                if (vtf && d3 && !vtf_load(d3, l3, vtf)) {
                    vtf_def **v = realloc(s->vtfs, ((size_t)s->nvtf + 1) * sizeof *v);
                    if (v) { s->vtfs = v; s->vtfs[s->nvtf++] = vtf; }
                    else { free(vtf); vtf = NULL; }
                } else {
                    free(vtf);
                    vtf = NULL;
                }
                free(d3);
                placed = place_group(s, &vdf.geo, 0, NULL, &object, vtf, 0);
                /* wheels: locations 0,1 take the front definition, 2,3 the middle, 4,5 the rear; the first of each
                 * pair is on +x and takes the WDF's first (right) group, the second its ninth (left) */
                for (int w = 0; w < vdf.nwheel; w++) {
                    const char *wn = vcf.wdf[w / 2];
                    size_t l4 = 0;
                    if (!vdf.wheel[w].used || !wn[0] || !strcmp(wn, "null")) continue;
                    uint8_t *d4 = i76fs_read(s->fs, wn, &l4);
                    wdf_def wdf;
                    if (d4 && !wdf_load(d4, l4, &wdf)) {
                        xf wl = xf_from(vdf.wheel[w].right, vdf.wheel[w].up, vdf.wheel[w].fwd, vdf.wheel[w].pos);
                        placed += place_group(s, &wdf.geo, vdf.wheel[w].pos[0] < 0 ? 8 : 0, &wl, &object, vtf, 0);
                        wdf_free(&wdf);
                    }
                    free(d4);
                }
                vdf_free(&vdf);
            }
            free(d2);
        }
    }
    free(d);
    if (placed < 0) return -1;
    scene_obj *o = realloc(s->obj, ((size_t)s->nobj + 1) * sizeof *o);
    if (!o) return -1;
    s->obj = o;
    s->obj[s->nobj].first = first;
    s->obj[s->nobj].count = s->n - first;
    return s->nobj++;
}

void scene_move(scene *s, int id, const float right[3], const float up[3], const float fwd[3], const float pos[3])
{
    if (id < 0 || id >= s->nobj) return;
    xf object = xf_from(right, up, fwd, pos);
    for (int i = s->obj[id].first; i < s->obj[id].first + s->obj[id].count; i++) {
        s->in[i].m = xf_mul(&object, &s->in[i].local);
        inst_bounds(&s->in[i]);
    }
}

int scene_object_models(const scene *s, int id) { return id >= 0 && id < s->nobj ? s->obj[id].count : 0; }

int scene_add_mission_objects(scene *s)
{
    int failed = 0;
    if (!s->msn) return 0;
    for (int i = 0; i < s->msn->nobject; i++) {
        const msn_object *o = &s->msn->object[i];
        if (!strcmp(o->name, "spawn") || !strcmp(o->name, "regen")) continue;
        if (!msn_is_vehicle(o->cls) && !msn_is_structure(o->cls)) continue;
        if (scene_add(s, o->name, msn_is_vehicle(o->cls), o->right, o->up, o->fwd, o->pos) < 0) failed++;
    }
    return failed;
}

int scene_object_bounds(const scene *s, int id, float centre[3], float *radius)
{
    /* 0x42eb90 / 0x42e9f0: the box round every vertex of the object's models, its middle, and the farthest
     * vertex from that middle. Parts with flag bit 0 are left out (0x42ec00, 0x42ea90) */
    float lo[3] = { 1e7f, 1e7f, 1e7f }, hi[3] = { -1e7f, -1e7f, -1e7f }, far2 = 0;
    if (id < 0 || id >= s->nobj || s->obj[id].count < 1) return -1;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = s->obj[id].first; i < s->obj[id].first + s->obj[id].count; i++) {
            const inst *in = &s->in[i];
            if (!in->geo || (in->has_rec && (in->rec_flags & 1))) continue;
            for (int v = 0; v < in->geo->nvert; v++) {
                const float *q = in->geo->pos + v * 3;
                float w[3], d2 = 0;
                for (int k = 0; k < 3; k++) w[k] = in->local.p[k] + q[0] * in->local.r[k] + q[1] * in->local.u[k] + q[2] * in->local.f[k];
                if (pass == 0) {
                    for (int k = 0; k < 3; k++) { if (w[k] < lo[k]) lo[k] = w[k]; if (w[k] > hi[k]) hi[k] = w[k]; }
                } else {
                    for (int k = 0; k < 3; k++) d2 += (w[k] - centre[k]) * (w[k] - centre[k]);
                    if (d2 > far2) far2 = d2;
                }
            }
        }
        if (pass == 0) {
            if (lo[0] > hi[0]) return -1;
            for (int k = 0; k < 3; k++) centre[k] = (lo[k] + hi[k]) * 0.5f;
        }
    }
    *radius = sqrtf(far2);
    return 0;
}

int scene_object_piece(scene *s, int id, int k, scene_part *out)
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count) return -1;
    inst *in = &s->in[s->obj[id].first + k];
    if (!in->geo) return -1;
    memset(out, 0, sizeof *out);
    if (in->has_rec) {
        /* 0x494790: the part's entity takes its sphere and box from its record */
        for (int a = 0; a < 3; a++) {
            out->centre[a] = in->rec_centre[a];
            out->lo[a] = in->rec_centre[a] - in->rec_half[a];
            out->hi[a] = in->rec_centre[a] + in->rec_half[a];
        }
        out->radius = in->rec_radius;
        out->flags = in->rec_flags;
        out->cls = in->rec_cls;
    } else {
        /* not an SDF part: the box round its vertices and the farthest vertex from its origin */
        if (!in->boxed) {
            float far2 = 0;
            for (int a = 0; a < 3; a++) { in->box_lo[a] = 1e30f; in->box_hi[a] = -1e30f; }
            for (int v = 0; v < in->geo->nvert; v++) {
                const float *q = in->geo->pos + v * 3;
                float d2 = q[0] * q[0] + q[1] * q[1] + q[2] * q[2];
                for (int a = 0; a < 3; a++) { if (q[a] < in->box_lo[a]) in->box_lo[a] = q[a]; if (q[a] > in->box_hi[a]) in->box_hi[a] = q[a]; }
                if (d2 > far2) far2 = d2;
            }
            in->box_r = sqrtf(far2);
            in->boxed = 1;
        }
        memcpy(out->lo, in->box_lo, sizeof out->lo);
        memcpy(out->hi, in->box_hi, sizeof out->hi);
        out->radius = in->box_r;
        for (int a = 0; a < 3; a++) out->centre[a] = (in->box_lo[a] + in->box_hi[a]) * 0.5f;
    }
    memcpy(out->pos, in->m.p, sizeof out->pos);
    memcpy(out->r, in->m.r, sizeof out->r);
    memcpy(out->u, in->m.u, sizeof out->u);
    memcpy(out->f, in->m.f, sizeof out->f);
    out->geo = in->geo;
    return 0;
}

int scene_object_part(scene *s, int id, int k, float lo[3], float hi[3], float *radius, float pos[3], float r[3], float u[3], float f[3])
{
    scene_part p;
    if (scene_object_piece(s, id, k, &p) || p.geo->nvert < 3) return -1;
    memcpy(lo, p.lo, sizeof p.lo);
    memcpy(hi, p.hi, sizeof p.hi);
    *radius = p.radius;
    memcpy(pos, p.pos, sizeof p.pos);
    memcpy(r, p.r, sizeof p.r);
    memcpy(u, p.u, sizeof p.u);
    memcpy(f, p.f, sizeof p.f);
    return 0;
}

int scene_object_part_index(const scene *s, int id, int k)
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count) return -1;
    return s->in[s->obj[id].first + k].part;
}

void scene_bounds(const scene *s, float lo[3], float hi[3])
{
    for (int k = 0; k < 3; k++) { lo[k] = 1e30f; hi[k] = -1e30f; }
    for (int i = 0; i < s->n; i++)
        for (int k = 0; k < 3; k++) {
            if (s->in[i].centre[k] - s->in[i].radius < lo[k]) lo[k] = s->in[i].centre[k] - s->in[i].radius;
            if (s->in[i].centre[k] + s->in[i].radius > hi[k]) hi[k] = s->in[i].centre[k] + s->in[i].radius;
        }
}

static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float depth_of(const swr_camera *c, const float p[3])
{
    float d[3] = { p[0] - c->pos[0], p[1] - c->pos[1], p[2] - c->pos[2] };
    return dot3(d, c->fwd);
}

/* the haze factor of 0x48ff10 / 0x491180 / 0x43aa90: 0.749583 + 0.000417362 x the vertex's view depth (0x5e046c,
 * 0x5e0470, set in 0x43a0d0), kept within 0.75 .. 1 */
static float haze(float z)
{
    float k = 0.000417362f * z + 0.749583f;
    return k < 0.75f ? 0.75f : k > 1.0f ? 1.0f : k;
}

/* ---- terrain: 0x48e8d0 -> 0x48f090 (a quadtree over the cells), drawn by 0x48ffa0 ---- */

#define LOD_K 16.0f   /* 0x4eb0d0: 6.4 / 16 / 40 by the detail option 0x5e14d7; the middle one (ASSUMPTIONS.md) */

typedef struct {
    int x0, z0, w;      /* the square the leaves cover, in cells */
    float camx, camz;   /* the camera in cells (0x5e30f4, 0x5e30fc) */
    float k;            /* 0x5e30c8 */
} quad_pass;

/* 0x48f720: a tile of 2^level cells at (x, z) is split while its far corner (x + 2^level, z + 2^level) is within
 * sqrt(k) x 2^level cells of the camera; tiles over 32 cells always are */
static void subdivide(scene *s, const quad_pass *q, int x, int z, int level)
{
    int size = 1 << level;
    float dx = (float)(x + size) - q->camx, dz = (float)(z + size) - q->camz;
    if (level > 0 && (size > 32 || dx * dx + dz * dz - q->k * (float)size * (float)size <= 0)) {
        int h = size >> 1;
        subdivide(s, q, x + h, z + h, level - 1);
        subdivide(s, q, x, z + h, level - 1);
        subdivide(s, q, x + h, z, level - 1);
        subdivide(s, q, x, z, level - 1);
        return;
    }
    if (s->nleaf == s->capleaf) {
        int cap = s->capleaf ? s->capleaf * 2 : 1024;
        leaf *p = realloc(s->leaves, (size_t)cap * sizeof *p);
        if (!p) return;
        s->leaves = p;
        s->capleaf = cap;
    }
    s->leaves[s->nleaf++] = (leaf){ x, z, level };
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) s->lvl[(size_t)(z - q->z0 + j) * (size_t)q->w + (size_t)(x - q->x0 + i)] = (int8_t)level;
}

static int level_at(const scene *s, const quad_pass *q, int x, int z)
{
    if (x < q->x0 || z < q->z0 || x >= q->x0 + q->w || z >= q->z0 + q->w) return 99;
    return s->lvl[(size_t)(z - q->z0) * (size_t)q->w + (size_t)(x - q->x0)];
}

static void ground_point(const msn_mission *m, int x, int z, swr_vertex *v)
{
    v->p[0] = (float)x * MSN_CELL_SIZE;
    v->p[1] = (float)(msn_cell(m, x, z) & 0xfff) * MSN_HEIGHT_UNIT;   /* 0x491e90; outside the zones: height 0 */
    v->p[2] = (float)z * MSN_CELL_SIZE;
}

/* the normal of a ground triangle, pointing up */
static void up_normal(const swr_vertex *a, const swr_vertex *b, const swr_vertex *c, float n[3])
{
    float e[3] = { b->p[0] - a->p[0], b->p[1] - a->p[1], b->p[2] - a->p[2] };
    float f[3] = { c->p[0] - a->p[0], c->p[1] - a->p[1], c->p[2] - a->p[2] };
    n[0] = e[1] * f[2] - e[2] * f[1];
    n[1] = e[2] * f[0] - e[0] * f[2];
    n[2] = e[0] * f[1] - e[1] * f[0];
    float l = sqrtf(dot3(n, n));
    if (l < 1e-12f) { n[0] = n[2] = 0; n[1] = 1; return; }
    if (n[1] < 0) l = -l;
    for (int k = 0; k < 3; k++) n[k] /= l;
}

/* faces the camera: the original's plane test (0x452480: the plane's distance from the eye is negative) */
static int facing(const swr_camera *c, const swr_vertex *a, const float n[3])
{
    float d[3] = { c->pos[0] - a->p[0], c->pos[1] - a->p[1], c->pos[2] - a->p[2] };
    return dot3(d, n) > 0;
}

/* 0x48ff10: max(0, n.light) x haze(depth of the polygon's first corner) + ambient */
static float ground_shade(const scene *s, const float n[3], float z)
{
    float d = dot3(n, s->light);
    if (d < 0) d = 0;
    return d * haze(z) + s->ambient;
}

static void draw_terrain(scene *s, swr_target *t, const swr_camera *c, float radius, float *lowest)
{
    const msn_mission *m = s->msn;
    quad_pass q;
    /* the leaves start from 32-cell tiles: 0x48eaa0 lines the root up on 32 cells and 0x48f720 always splits tiles
     * over 32 cells, so every leaf sits on the same grid wherever the root is */
    q.x0 = (int)floorf((c->pos[0] - radius) / MSN_CELL_SIZE / 32.0f) * 32;
    q.z0 = (int)floorf((c->pos[2] - radius) / MSN_CELL_SIZE / 32.0f) * 32;
    int x1 = (int)ceilf((c->pos[0] + radius) / MSN_CELL_SIZE / 32.0f) * 32, z1 = (int)ceilf((c->pos[2] + radius) / MSN_CELL_SIZE / 32.0f) * 32;
    q.w = x1 - q.x0 > z1 - q.z0 ? x1 - q.x0 : z1 - q.z0;
    q.camx = c->pos[0] / MSN_CELL_SIZE;
    q.camz = c->pos[2] / MSN_CELL_SIZE;
    q.k = c->focal * LOD_K;    /* 0x48e8d0: |focal| / half the picture's width x 0x4eb0d0 */
    size_t need = (size_t)q.w * (size_t)q.w;
    if (need > s->caplvl) {
        int8_t *p = realloc(s->lvl, need);
        if (!p) return;
        s->lvl = p;
        s->caplvl = need;
    }
    s->nleaf = 0;
    for (int z = q.z0; z < q.z0 + q.w; z += 32)
        for (int x = q.x0; x < q.x0 + q.w; x += 32) subdivide(s, &q, x, z, 5);

    /* 0x48e550: slot L (a tile of 2^L cells) covers 2^L / 8 of its texture, from (x mod 8, z mod 8) / 8; slots 0, 1, 2
     * have the three surface textures, the bigger ones the third; up to a whole texture the drawer is 0x441480
     * (kind 0xf4: texel = u x (w - 1)), beyond it 0x441c90 (0xf6: repeating) */
    static const int ring_i[8] = { 0, 1, 2, 2, 2, 1, 0, 0 }, ring_j[8] = { 0, 0, 0, 1, 2, 2, 2, 1 };
    float r2 = radius * radius, low = 1e30f;
    swr_paint paint = { .pal = s->pal, .lum = s->have_lum ? s->lum : NULL, .key = -1 };
    for (int li = 0; li < s->nleaf; li++) {
        const leaf *f = &s->leaves[li];
        int size = 1 << f->level, h = size >> 1;
        float cxw = ((float)f->x + (float)h) * MSN_CELL_SIZE - c->pos[0], czw = ((float)f->z + (float)h) * MSN_CELL_SIZE - c->pos[2];
        float half = (float)size * MSN_CELL_SIZE * 0.7072f;
        if (sqrtf(cxw * cxw + czw * czw) - half > radius && cxw * cxw + czw * czw > r2) continue;
        int slot = f->level;
        float step = 0.0625f * (float)size;
        paint.tex = s->ground[slot < 2 ? slot : 2];
        paint.edge = 0.125f * (float)size <= 1.00001f;
        if (!paint.tex) continue;
        swr_vertex ring[8];
        int have[8];
        for (int k = 0; k < 8; k++) {
            ground_point(m, f->x + ring_i[k] * size / 2, f->z + ring_j[k] * size / 2, &ring[k]);
            ring[k].u = (float)(f->x & 7) * 0.125f + (float)ring_i[k] * step;
            ring[k].v = (float)(f->z & 7) * 0.125f + (float)ring_j[k] * step;
            have[k] = !(k & 1);
            if (ring[k].p[1] < low && !(k & 1)) low = ring[k].p[1];
        }
        /* 0x48f360: a middle point where the neighbour across that side is split finer */
        if (f->level > 0) {
            have[1] = level_at(s, &q, f->x + h, f->z - 1) < f->level;
            have[3] = level_at(s, &q, f->x + size, f->z + h) < f->level;
            have[5] = level_at(s, &q, f->x + h, f->z + size) < f->level;
            have[7] = level_at(s, &q, f->x - 1, f->z + h) < f->level;
        }
        int apex = -1;
        for (int k = 1; k < 8 && apex < 0; k += 2)
            if (have[k]) apex = k;
        if (apex < 0) {
            /* two triangles on the (x, z) - (x + s, z + s) diagonal, drawn as one quad when their normals agree
             * within 0.995, both shaded by the first's normal and the first corner's depth */
            swr_vertex a[3] = { ring[0], ring[2], ring[4] }, b[3] = { ring[0], ring[4], ring[6] };
            float na[3], nb[3];
            up_normal(&a[0], &a[1], &a[2], na);
            up_normal(&b[0], &b[1], &b[2], nb);
            float z0 = depth_of(c, ring[0].p);
            int fa = facing(c, &a[0], na), fb = facing(c, &b[0], nb);
            if (dot3(na, nb) > 0.995f && fa && fb) {
                swr_vertex quad[4] = { ring[0], ring[2], ring[4], ring[6] };
                quad[0].i = ground_shade(s, na, z0);
                swr_poly_paint(t, c, quad, 4, &paint);
                continue;
            }
            if (fa) { a[0].i = ground_shade(s, na, z0); swr_poly_paint(t, c, a, 3, &paint); }
            if (fb) { b[0].i = ground_shade(s, nb, z0); swr_poly_paint(t, c, b, 3, &paint); }
            continue;
        }
        /* a fan from a middle point round the ring, each triangle shaded by its own normal and the apex's depth */
        int idx[8], n = 0;
        for (int k = 0; k < 8; k++)
            if (have[(apex + k) & 7]) idx[n++] = (apex + k) & 7;
        float za = depth_of(c, ring[apex].p);
        for (int k = 1; k + 1 < n; k++) {
            swr_vertex tr[3] = { ring[idx[0]], ring[idx[k]], ring[idx[k + 1]] };
            float nn[3];
            up_normal(&tr[0], &tr[1], &tr[2], nn);
            if (!facing(c, &tr[0], nn)) continue;
            tr[0].i = ground_shade(s, nn, za);
            swr_poly_paint(t, c, tr, 3, &paint);
        }
    }
    *lowest = low < 1e29f ? low : 0;
}

/* ---- roads: 0x492d20 splits each RSEG into runs, 0x491180 draws them ---- */

/* 0x4eb430: per road type (mod 3) ten textures near the eye and ten beyond 60 units, by the section's place in its run */
static const unsigned char road_tex[3][20] = {
    { 0, 10, 1, 11, 2, 12, 3, 13, 4, 14, 5, 15, 6, 16, 7, 17, 8, 18, 9, 19 },
    { 20, 21, 22, 23, 24, 20, 21, 22, 23, 24, 20, 21, 22, 23, 24, 20, 21, 22, 23, 24 },
    { 25, 26, 27, 28, 29, 25, 26, 27, 28, 29, 25, 26, 27, 28, 29, 25, 26, 27, 28, 29 },
};

static void draw_run(scene *s, swr_target *t, const swr_camera *c, const msn_road *rd, int first, int segs)
{
    const msn_mission *m = s->msn;
    /* 0x491180: the light on a road is the sun's height alone: max(0, strength x light.y) x haze + ambient, at most 1 */
    float sun = s->strength * s->light[1];
    if (sun < 0) sun = 0;
    swr_paint paint = { .pal = s->pal, .lum = s->have_lum ? s->lum : NULL, .key = -1, .edge = 1 };
    for (int i = 0; i < segs; i++) {
        const float *p = rd->pts + (size_t)(first + i) * 6, *q = p + 6;
        swr_vertex lf0, rt0, lf1, rt1;
        /* 0x4909e0 puts every edge point on the ground (0x491f00) */
        const float *src[4] = { p + 3, p, q, q + 3 };
        swr_vertex *dst[4] = { &rt0, &lf0, &lf1, &rt1 };
        for (int k = 0; k < 4; k++) {
            dst[k]->p[0] = src[k][0];
            dst[k]->p[2] = src[k][2];
            dst[k]->p[1] = msn_height(m, src[k][0], src[k][2]);
        }
        /* the middle of the section's diagonal (right of this cross-section, left of the next): beyond 450 units deep
         * the section is not drawn, and it picks the near or far textures */
        float mid[3];
        for (int k = 0; k < 3; k++) mid[k] = (lf1.p[k] + rt0.p[k]) * 0.5f;
        float zm = depth_of(c, mid);
        if (zm > 450.0f || zm < -10.0f) continue;
        float e[3], g[3], n[3];
        for (int k = 0; k < 3; k++) { e[k] = lf1.p[k] - rt0.p[k]; g[k] = lf0.p[k] - rt0.p[k]; }
        n[0] = e[1] * g[2] - e[2] * g[1];
        n[1] = e[2] * g[0] - e[0] * g[2];
        n[2] = e[0] * g[1] - e[1] * g[0];
        if (n[1] < 0) for (int k = 0; k < 3; k++) n[k] = -n[k];
        if (!facing(c, &rt0, n)) continue;
        int ti = road_tex[rd->type % 3][(zm < 60.0f ? 0 : 10) + i % 10];
        paint.tex = s->road[ti];
        if (!paint.tex) continue;
        float shade = sun * haze(depth_of(c, rt0.p)) + s->ambient;
        rt0.u = 0; rt0.v = 0;   /* 0x4eb370 */
        lf0.u = 1; lf0.v = 0;
        lf1.u = 1; lf1.v = 1;
        rt1.u = 0; rt1.v = 1;
        rt0.i = shade > 1 ? 1 : shade;
        swr_vertex quad[4] = { rt0, lf0, lf1, rt1 };
        swr_poly_paint(t, c, quad, 4, &paint);
    }
}

static void draw_roads(scene *s, swr_target *t, const swr_camera *c, float radius)
{
    const msn_mission *m = s->msn;
    swr_decal(1);
    for (int r = 0; r < m->nroad; r++) {
        const msn_road *rd = &m->road[r];
        float near = 1e30f;
        for (int i = 0; i < rd->npoints; i++) {
            float dx = rd->pts[i * 6] - c->pos[0], dz = rd->pts[i * 6 + 2] - c->pos[2];
            if (dx * dx + dz * dz < near) near = dx * dx + dz * dz;
        }
        if (near > radius * radius) continue;
        /* 0x492d20: halve the section count until it is 24 or less; runs of that many while more than four sections
         * would remain after them, then one run of the rest if it has more than one */
        int segs = rd->npoints - 1, b = segs, done = 0;
        while (b > 24) b = (b >> 1) + (b & 1);
        while (segs - b - done > 4) {
            draw_run(s, t, c, rd, done, b);
            done += b;
        }
        if (segs - done > 1) draw_run(s, t, c, rd, done, segs - done);
    }
    swr_decal(0);
}

/* ---- the sky: 0x407b40 ---- */

/* the sky is one flat square of the mission's sky texture, 3,000 units on a side and 100 above the eye, laid on a
 * 1,000-unit grid so that it stays put as the camera moves under it; the texture repeats twelve times across and
 * drifts 1/1024 of itself each frame drawn; drawn as it is (kind 0x16, 0x448e00: no LUM). The port cuts the square
 * into smaller ones for its own rasteriser's sake */
static void draw_sky(scene *s, swr_target *t, const swr_camera *c)
{
    if (!s->sky) return;
    float ox = (float)(floor((double)c->pos[0] * 0.001 + 0.5) * 1000.0), oz = (float)(floor((double)c->pos[2] * 0.001 + 0.5) * 1000.0);
    float y = c->pos[1] + 50.0f + 50.0f;
    const int cut = 24;
    swr_paint paint = { .tex = s->sky, .pal = s->pal, .key = -1, .background = 1 };
    for (int i = 0; i < cut; i++)
        for (int j = 0; j < cut; j++) {
            swr_vertex v[4];
            for (int k = 0; k < 4; k++) {
                float a = (float)(i + (k == 1 || k == 2)) / (float)cut, b = (float)(j + (k >= 2)) / (float)cut;
                v[k].p[0] = ox - 1000.0f + a * 3000.0f;
                v[k].p[1] = y;
                v[k].p[2] = oz - 1000.0f + b * 3000.0f;
                v[k].u = a * 12.0f + (float)s->sky_u;
                v[k].v = b * 12.0f + (float)s->sky_v;
                v[k].i = 1;
            }
            swr_poly_paint(t, c, v, 4, &paint);
        }
    s->sky_u = fmod(s->sky_u - 0.0009765625, 1.0);
    s->sky_v = fmod(s->sky_v + 0.0009765625, 1.0);
}

/* 0x4080d0: the band under the sky square. The picture is cut by two lines: the points 600 units deep (the sky
 * camera's far distance, 0x407b40) above the eye + 130 (sky height + 80) are left out, and so are those the main
 * camera's far distance deep below the lowest ground drawn (0x5e30f0, from 0x492090). What is left is palette index
 * 0xef (the argument 0x407550 passes) through the LUM, its shade falling from 1 at the corner nearest the ground line
 * to 0 at the top line (kind 9, 0x43ecd0). It goes down first and everything else is painted over it */
static void draw_band(scene *s, swr_target *t, const swr_camera *c, float lowest)
{
    if (!s->have_lum) return;
    float half = (float)t->w * 0.5f, f = c->focal * half;
    /* the up component of the ray through pixel (x, y) at unit depth: ay x + by y + cy */
    float ax = c->right[1] / f, ay = -c->up[1] / f, a0 = c->fwd[1] - c->right[1] * half / f + c->up[1] * (float)t->h * 0.5f / f;
    float top = 130.0f / 600.0f, bottom = (lowest - c->pos[1]) / s->far;
    /* the corners of the clipped region: the lowest ray of the polygon (the rectangle cut by both lines) */
    float px[16], py[16], qx[16], qy[16];
    int n = 4, m;
    px[0] = 0; py[0] = 0; px[1] = (float)t->w; py[1] = 0; px[2] = (float)t->w; py[2] = (float)t->h; px[3] = 0; py[3] = (float)t->h;
    for (int pass = 0; pass < 2; pass++) {
        m = 0;
        for (int i = 0; i < n; i++) {
            int j = (i + 1) % n;
            float vi = ax * px[i] + ay * py[i] + a0, vj = ax * px[j] + ay * py[j] + a0;
            float di = pass ? top - vi : vi - bottom, dj = pass ? top - vj : vj - bottom;
            if (di > 0) { qx[m] = px[i]; qy[m] = py[i]; m++; }
            if ((di > 0) != (dj > 0)) {
                float k = di / (di - dj);
                qx[m] = px[i] + (px[j] - px[i]) * k;
                qy[m] = py[i] + (py[j] - py[i]) * k;
                m++;
            }
        }
        n = m;
        memcpy(px, qx, sizeof(float) * (size_t)n);
        memcpy(py, qy, sizeof(float) * (size_t)n);
        if (n < 3) return;
    }
    float vp = 1e30f;
    for (int i = 0; i < n; i++) {
        float v = ax * px[i] + ay * py[i] + a0;
        if (v < vp) vp = v;
    }
    float scale = vp - top;   /* the shade is (v - top) / (vp - top) */
    if (scale >= 0) return;
    for (int y = 0; y < t->h; y++)
        for (int x = 0; x < t->w; x++) {
            float v = ax * ((float)x + 0.5f) + ay * ((float)y + 0.5f) + a0;
            if (!(v > bottom && v < top)) continue;
            if (t->depth[(size_t)y * (size_t)t->w + (size_t)x] != 0) continue;
            float sh = (v - top) / scale;
            sh = sh > 1 ? 1 : sh < 0 ? 0 : sh;
            size_t at = (size_t)y * (size_t)t->w + (size_t)x;
            int idx = s->lum[(size_t)swr_lum_row(sh) << 8 | 0xef];
            memcpy(t->rgb + at * 3, s->pal + idx * 3, 3);
            t->index[at] = (uint8_t)idx;
        }
}

/* 0x407b40 with 0x407a10's set-up: the sun or moon texture as a sprite 300 units from the eye towards the light,
 * 40 units square, drawn by 0x43df60 in its third way with 0xef + 12 */
static void draw_sun(scene *s, swr_target *t, const swr_camera *c)
{
    if (!s->sun || !s->have_lum) return;
    float x = 300.0f * dot3(s->light, c->right), y = 300.0f * dot3(s->light, c->up), z = 300.0f * dot3(s->light, c->fwd);
    if (z < c->znear) return;
    float half = (float)t->w * 0.5f, f = c->focal * half / z;
    float sx = half + x * f, sy = (float)t->h * 0.5f - y * f;
    swr_sprite(t, sx - 20.0f * f, sy - 20.0f * f, sx + 20.0f * f, sy + 20.0f * f, s->sun, s->pal, s->lum, 0xef + 0xc);
}

int scene_sky_colour(const scene *s, uint8_t rgb[3])
{
    if (!s->sky || !s->sky->w || !s->sky->h) return -1;
    unsigned long sum[3] = { 0, 0, 0 }, n = (unsigned long)s->sky->w * (unsigned long)s->sky->h;
    for (unsigned long i = 0; i < n; i++)
        for (int k = 0; k < 3; k++) sum[k] += s->pal[s->sky->pix[i] * 3 + k];
    for (int k = 0; k < 3; k++) rgb[k] = (uint8_t)(sum[k] / n);
    return 0;
}

/* 0x43aa90: a model vertex's shade from its normal (the GEO's point inwards): max(0, -(n.light) x strength), by day
 * times the haze of its depth, plus the ambient, at most 1 (by night the original adds the point lights instead of
 * the haze - not rebuilt) */
static float model_shade(const scene *s, const float n[3], float z)
{
    float d = -dot3(n, s->light) * s->strength;
    if (d < 0) d = 0;
    float v = (s->day ? d * haze(z) : d) + s->ambient;
    return v > 1 ? 1 : v;
}

static void draw_model(scene *s, swr_target *t, const swr_camera *c, const inst *in)
{
    const geo_model *g = in->geo;
    for (int f = 0; f < g->nface; f++) {
        const geo_face *gf = &g->face[f];
        swr_vertex v[16];
        if (gf->corners > 16) continue;
        for (int k = 0; k < gf->corners; k++) {
            xf_point(&in->m, g->pos + gf->corner[k].vertex * 3, v[k].p);
            v[k].u = gf->corner[k].u;
            v[k].v = gf->corner[k].v;
            float n[3] = { 0, 0, 0 };
            if (gf->corner[k].normal < (uint32_t)g->nvert) xf_dir(&in->m, g->nrm + gf->corner[k].normal * 3, n);
            v[k].i = model_shade(s, n, depth_of(c, v[k].p));
        }
        const char *tn = in->vtf ? vtf_resolve(in->vtf, gf->texture) : gf->texture;
        tex_image *tex = tn[0] && !(tn[0] == 'v' && tn[2] == ' ') ? get_tex(s, tn) : NULL;
        /* 0x48cef0 / 0x434f10: the face's kind is the table at 0x4d6078 by its first two flag bytes; a face whose texture
         * does not load loses bits 0x14 (untextured). Flag 0 = 4: flat, 5 (and 0): shaded per vertex; flag 1 bit 2
         * (kind 0x40): texel 255 is transparent (0x446700, 0x447640 through the table built by 0x43c100); bit 1 (kind
         * 2): the texture repeats. Textured flat faces are drawn without the LUM (0x44a570, 0x44aaf0, 0x447640) */
        int f0 = gf->flags[0], f1 = gf->flags[1];
        swr_paint p = { .tex = tex, .pal = s->pal, .colour = in->fcol ? in->fcol[f] : 0, .key = tex && (f1 & 4) ? 255 : -1,
                        .edge = !(f1 & 2), .gouraud = f0 != 4 };
        p.lum = s->have_lum && !(tex && f0 == 4) ? s->lum : NULL;
        if (!tex) p.edge = 0;
        swr_poly_paint(t, c, v, gf->corners, &p);
    }
}

void scene_draw(scene *s, swr_target *t, const swr_camera *c, float radius)
{
    float lowest = 0;
    /* 0x407550's order: the terrain and the rest go into depth buckets; the sky, its band and the sun are drawn
     * straight away and the buckets painted over them. Here the terrain is drawn first for the lowest ground point
     * the band needs, then the sky, band and sun only where nothing has been drawn yet */
    if (s->msn && s->msn->ter) draw_terrain(s, t, c, radius, &lowest);
    if (s->msn) {
        draw_sky(s, t, c);
        draw_band(s, t, c, lowest);
        draw_sun(s, t, c);
    }
    if (s->msn && s->msn->nroad) draw_roads(s, t, c, radius);
    for (int i = 0; i < s->n; i++) {
        const inst *in = &s->in[i];
        if (!in->geo) continue;                    /* wreck.c: a destroyed part whose new state has no model */
        float d[3] = { in->centre[0] - c->pos[0], in->centre[1] - c->pos[1], in->centre[2] - c->pos[2] };
        float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dist - in->radius > radius) continue;
        if (d[0] * c->fwd[0] + d[1] * c->fwd[1] + d[2] * c->fwd[2] < -in->radius) continue;
        if (in->decal) swr_decal(1);
        draw_model(s, t, c, in);
        if (in->decal) swr_decal(0);
    }
}

/* ---- wreck.c's hooks: a part's model state (0x47db20) and its box from the model (0x46b5a0) ---- */

int scene_part_model(scene *s, int id, int k, const char *name)
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count) return -1;
    inst *in = &s->in[s->obj[id].first + k];
    geo_model *g = name && name[0] && strcmp(name, "null") ? get_geo(s, name) : NULL;
    in->geo = g;
    in->fcol = g ? get_fcol(s, name, g) : NULL;
    in->decal = 1;
    inst_bounds(in);
    return 0;
}

int scene_part_box_from_model(scene *s, int id, int k)
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count) return -1;
    inst *in = &s->in[s->obj[id].first + k];
    const geo_model *g = in->geo;
    if (!g || !in->has_rec) return -1;
    /* 0x46b5a0: the box round the model's vertices (+0x94 .. +0xa0), its middle (+0x84) and the farthest vertex
     * from that middle (+0x90), all in the part's own space; a model without vertices leaves the box at +-1e30 */
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, c[3], far2 = -1e30f;
    for (int v = 0; v < g->nvert; v++)
        for (int a = 0; a < 3; a++) {
            const float q = g->pos[v * 3 + a];
            if (lo[a] > q) lo[a] = q;
            if (hi[a] < q) hi[a] = q;
        }
    for (int a = 0; a < 3; a++) c[a] = hi[a] * 0.5f + lo[a] * 0.5f;
    for (int v = 0; v < g->nvert; v++) {
        const float *q = g->pos + v * 3;
        float d2 = (q[2] - c[2]) * (q[2] - c[2]) + (q[1] - c[1]) * (q[1] - c[1]) + (q[0] - c[0]) * (q[0] - c[0]);
        if (d2 > far2) far2 = d2;
    }
    for (int a = 0; a < 3; a++) {
        in->rec_centre[a] = c[a];
        in->rec_half[a] = (hi[a] - lo[a]) * 0.5f;
    }
    in->rec_radius = far2 > 0 ? sqrtf(far2) : 0;
    return 0;
}
