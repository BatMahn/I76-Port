#include "scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bucket.h"
#include "defs.h"
#include "facetree.h"
#include "geo.h"
#include "light.h"
#include "shadow.h"
#include "scatter.h"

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
    uint8_t    light_cls;   /* a vehicle part of class 71 (headlights, +0x3a0) or 72 (brake lights, +0x3a4), or under one */
    uint8_t    hidden;      /* entity flag bit 0: not drawn (0x42e2d0 / 0x42e320, light.c) */
    uint8_t    nswap;       /* debris.c: the part entity's texture-swap records (0x47bb20 / 0x47c200) */
    struct { char from[9], to[9]; } swap[6];
    /* detail: the part's models by detail level (0x47dc70: the entity's names for its state, 16 bytes a level), from its
     * column of the definition's part groups - group = gbase + level x nst + state (VGEO 4 states, SGEO 2, WGEO 2 by
     * side); a level the definition has no group for, or names "NULL", has no model (nothing drawn) */
    geo_model *dgeo[4];
    const uint8_t *dfcol[4];
    char     (*col)[9];  /* the part's name in every group of its table (NULL: no table - one model at every level) */
    uint8_t  ngroups, nst, ndet, gbase, state;
    /* perf: what scene_object_bounds last worked this model in with (bk_set: it did) */
    const geo_model *bk_geo;
    xf         bk_local;
    uint8_t    bk_set, bk_out;
    uint8_t    visual;   /* glitch (gunmodel.c): drawn only - left out of the pieces and the bounds the game collides with */
    uint8_t    ground_obj;   /* fidrender: the first part of an OBJ of class 80, 82 or 83 - on the ground list (0x494316) */
} inst;

typedef struct { int first, count; float pos[3]; xf at; int cls;   /* at: the object's place (turret.c's models); cls: scene_object_class */
                 float lod[5]; int has_lod, det;   /* detail: lod the SDFC / VDFC ranges, det this frame's level */
                 int bk_ok, bk_first, bk_count, bk_ret; float bk_centre[3], bk_radius; } scene_obj;   /* perf: scene_object_bounds' last answer */

/* the headlight mask (VLOC 0x26, 0x4857d0): a child entity of the car at night, not one of the object's models */
typedef struct { int obj; inst in; int on; } light_mask;

/* the frame's depth buckets (bucket.h): each record is a run of primitives - a ground polygon, an object's faces, a
 * smoke particle - painted when 0x48d820 reaches its bucket. late: a translucent face of a model, painted after the
 * record's other faces, farthest corner first */
typedef struct {
    uint8_t sprite, late;
    int v, n;                       /* the polygon's corners in scene.bv */
    float key;
    swr_paint p;
    float x0, y0, x1, y1, iz;       /* sprite: swr_sprite_tbl's */
    const tex_image *tex;
    const uint8_t *pal, *tbl;
    float tplane[4], tmid[3];       /* facetree.h: the face's plane and middle in eye space */
} bk_prim;
typedef struct { int first, count, tree, culled, extra; } bk_rec;   /* fidrender: extra - a record of attached faces (scene_draw_attached), -1 none */   /* tree: painted in the face tree's order (facetree.h); culled: perf's object_outside */
typedef struct { float key; int i; } bk_late;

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
    scene_overlay_fn overlay;  /* fx.c: drawn after everything else (scene_set_overlay) */
    void *overlay_ctx;
    uint8_t tbl[65536];        /* the mission's .TBL (0x492fd0 -> 0x5b0150), row 255 the identity (0x43c100) */
    int     have_tbl;
    light_set lights;          /* light.c */
    light_mask *mask;
    int     nmask;
    bucket_list *bk;           /* the frame's depth buckets */
    int     collect;           /* scene_draw is filling them: draw_model and fx.c's calls add records */
    bk_prim *bp;
    int     nbp, capbp;
    swr_vertex *bv;
    int     nbv, capbv;
    bk_rec *br;
    int     nbr, capbr;
    bk_late *bl;
    int     capbl;
    float   bmax;              /* the deepest terrain corner drawn (0x492090) */
    float  *okey;              /* each object's key this frame (1e30: none), for its mask */
    int    *orec;              /* fidrender: the record each object's faces went into this frame (-1 none) */
    int     caporec;
    int     capokey;
    int     cur;               /* the record draw_model fills while collecting */
    swr_target *pt;            /* what the records are painted on */
    const swr_camera *pc;
    const char *swap_from, *swap_to;   /* fx.c: a face texture shown as another (0x47c200), while drawing an effect */
    int   hidden;    /* dash.c: the object left out of scene_draw (0x424550: the cockpit's own car), -1 none */
    int   objects_only;   /* cockpit: scene_draw_objects (the mirror's option 1) */
    int   rec_ent;        /* fidrender: the entity (object id) of the sphere record sphere_add files, -1 none */
    int   facing;         /* fidrender: an effect drawn as 0x48cef0 draws it (scene_draw_facing) */
    int   side_view;      /* fidrender: 0x424550's views (the mirror, the radar camera) - no shadows, masks or scatter */
    int   one_rec;        /* fidrender: scene_tree_begin's record (-1 none): scene_draw_model's faces go into it */
    uint8_t shadow_dark[256];  /* shadow.h: 0x5c0350 (0x43b690) */
    uint8_t mask_tbl[65536];   /* fidrender: 0x5af150 - shadow_bright's sixteen rows, then the TBL's rows 0 .. 239 */
    int     mask_mode;         /* fidrender: model_faces for a headlight mask (0x48cd80) */
    uint8_t *once;             /* 0x442a70's bitmap: a pixel a shadow has darkened this frame (0x439390 clears it) */
    size_t  caponce;
    facetree_face *tf;         /* facetree.h: a tree record's faces */
    int    *tord, captf;
    int     tag;               /* the last swr_paint.tag handed out */
    uint8_t opt[14];           /* detail: the options 0x5e14d0 (I76PLYR.DEF +0x40; scene_set_detail) */
    scatter *scat;             /* detail: the ground scatter (0x42edc0) of the mission's backdrop */
    const tex_image *skyc_of;  /* perf: scene_sky_colour's last answer, for this sky and palette */
    float   cull_ay;           /* perf: focal x width / height, the picture's top and bottom sides (object_outside) */
    uint8_t skyc_pal[768], skyc[3];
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

/* 0x492fd0: the TBL to 0x5b0150, then 0x43c100(.., 0xff) makes its row 255 the identity - the transparent texel
 * leaves what is under it */
static void load_tbl(scene *s, const char *name)
{
    s->have_tbl = !tex_table(s->fs, name, s->tbl);
    if (s->have_tbl)
        for (int i = 0; i < 256; i++) s->tbl[255 << 8 | i] = (uint8_t)i;
}

/* fidrender: 0x5af150 as 0x4424e0 reads it (kind 0xc4: out = 0x5af150[texel << 8 | the pixel]): 0x43b690's sixteen
 * rows, then - a texel of 16 or more - the TBL that follows them at 0x5b0150 (identity rows without one, 0x43b5a0) */
static void mask_table(scene *s)
{
    shadow_bright(s->mask_tbl, s->pal);
    for (int r = 16; r < 256; r++)
        for (int c = 0; c < 256; c++) s->mask_tbl[r << 8 | c] = s->have_tbl ? s->tbl[(r - 16) << 8 | c] : (uint8_t)c;
}

static void load_world(scene *s, const msn_mission *m)
{
    /* 0x437b40: the palette goes to the screen with entry 0 black; 0x43bcc0 copies the LUM to 0x5c0450 */
    s->pal[0] = s->pal[1] = s->pal[2] = 0;
    s->have_lum = !tex_table(s->fs, m->lum, s->lum);
    load_tbl(s, m->tbl);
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
    s->hidden = -1;
    s->rec_ent = -1;
    s->one_rec = -1;
    for (int i = 0; i < 256; i++) s->pal[i * 3] = s->pal[i * 3 + 1] = s->pal[i * 3 + 2] = (uint8_t)i;
    if (m) {
        tex_palette(fs, m->palette, s->pal);
        s->sky = m->sky[0] ? tex_load(fs, m->sky) : NULL;
        load_world(s, m);
        shadow_table(s->shadow_dark, s->pal);   /* 0x401290 -> 0x43b690, after the mission's palette */
        mask_table(s);
    } else {
        /* no mission: the sun of the afternoon entry, for looking at single objects */
        s->light[0] = sinf(tod[5].angle);
        s->light[1] = cosf(tod[5].angle);
        s->strength = 1;
        s->day = 1;
        s->far = 600;
    }
    light_init(&s->lights, s->day);
    /* detail: preset row 3 of 0x4daf38 until scene_set_detail (I76PLYR.DEF) says otherwise */
    static const uint8_t preset3[14] = { 5, 1, 1, 1, 1, 1, 2, 2, 1, 1, 1, 1, 3, 1 };
    scene_set_detail(s, preset3);
    if (m) s->scat = scatter_new(fs, m);
    return s;
}

void scene_set_detail(scene *s, const uint8_t detail[14])
{
    memcpy(s->opt, detail, sizeof s->opt);
    /* 0x403360: the camera's far distance, WRLD +298 (0x4a8470) with the option on, else 150 */
    s->far = !s->opt[10] ? 150.0f : s->msn && s->msn->view ? (float)s->msn->view : 600.0f;
}

int scene_object_detail(const scene *s, int id) { return id >= 0 && id < s->nobj ? s->obj[id].det : -1; }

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
        strcpy(dot, ".tbl");
        load_tbl(s, lum);
    }
    for (cache_ent *e = s->fcols; e; e = e->next)
        if (e->ptr) fcol_fill(s, e->ptr);
    shadow_table(s->shadow_dark, s->pal);
    mask_table(s);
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
    for (int i = 0; i < s->n; i++) free(s->in[i].col);   /* detail */
    scatter_free(s->scat);
    free(s->in);
    free(s->obj);
    free(s->mask);
    bucket_free(s->bk);
    free(s->bp);
    free(s->bv);
    free(s->br);
    free(s->bl);
    free(s->okey);
    free(s->once);
    free(s->tf);
    free(s->tord);
    free(s->orec);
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
    memset(in, 0, sizeof *in);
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
    for (int d = 0; d < 4; d++) { in->dgeo[d] = g; in->dfcol[d] = fcol; }   /* detail: until inst_column gives the levels */
    return 0;
}

/* ---- detail: a part's models by detail level ---- */
static int no_model(const char *n) { return !n || !n[0] || ((n[0] | 32) == 'n' && (n[1] | 32) == 'u' && (n[2] | 32) == 'l' && (n[3] | 32) == 'l' && !n[4]); }
/* 0x47dc70's names for the part's state: level d is group gbase + d x nst + state */
static void inst_levels(scene *s, inst *in)
{
    for (int d = 0; d < 4; d++) {
        int g = in->gbase + d * in->nst + in->state;
        const char *n = d < in->ndet && g < in->ngroups ? in->col[g] : NULL;
        in->dgeo[d] = no_model(n) ? NULL : get_geo(s, n);
        in->dfcol[d] = in->dgeo[d] ? get_fcol(s, n, in->dgeo[d]) : NULL;
    }
    in->dgeo[0] = in->geo;   /* level 0 is what the part's state set (place, scene_part_model / state) */
    in->dfcol[0] = in->fcol;
}
/* the part's column of its table: VGEO (7, 4) - nst 4, levels 0 .. 3 (level 4, group 16, is the cockpit's, dash.c);
 * SGEO (3, 2) - nst 2, levels 0 .. 2 (level 3 has no names: 0x47d700 leaves them empty); WGEO - nst 2, levels 0 .. 3
 * from the side's first group */
static void inst_column(scene *s, inst *in, const def_parts *tab, int i, int nst, int ndet, int gbase)
{
    in->col = malloc((size_t)tab->ngroups * sizeof *in->col);
    if (!in->col) return;
    for (int g = 0; g < tab->ngroups; g++) snprintf(in->col[g], sizeof in->col[g], "%s", tab->part[(size_t)g * (size_t)tab->nparts + (size_t)i].name);
    in->ngroups = (uint8_t)(tab->ngroups < 255 ? tab->ngroups : 255);
    in->nst = (uint8_t)nst;
    in->ndet = (uint8_t)ndet;
    in->gbase = (uint8_t)gbase;
    in->state = 0;
    inst_levels(s, in);
}
/* scene_part_model / scene_part_state named the part's new model: the state is the group (at level 0) that names it;
 * a name the column does not have (or none) is taken at every level */
static void inst_state(scene *s, inst *in, const char *name)
{
    if (in->col && !no_model(name))
        for (int st = 0; st < in->nst; st++)
            if (in->gbase + st < in->ngroups && !strcmp(in->col[in->gbase + st], name)) { in->state = (uint8_t)st; inst_levels(s, in); return; }
    for (int d = 0; d < 4; d++) { in->dgeo[d] = in->geo; in->dfcol[d] = in->fcol; }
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
        uint32_t lc = p[i].cls == 71 || p[i].cls == 72 ? p[i].cls : 0;
        for (int depth = 0; depth < 16 && strcmp(parent, "world") && strcmp(parent, "null") && parent[0]; depth++) {
            int k = 0;
            for (; k < tab->nparts; k++)
                if (!strcmp(p[k].name, parent)) break;
            if (k == tab->nparts) break;
            xf pm = xf_from(p[k].right, p[k].up, p[k].fwd, p[k].pos);
            m = xf_mul(&pm, &m);
            parent = p[k].parent;
            if (!lc && (p[k].cls == 71 || p[k].cls == 72)) lc = p[k].cls;
        }
        if (base) m = xf_mul(base, &m);
        geo_model *g = get_geo(s, p[i].name);
        if (g && !place(s, g, get_fcol(s, p[i].name, g), &m, object, vtf, sdf ? &p[i] : NULL)) {
            placed++;
            /* detail: SGEO groups (3, 2), VGEO (7, 4), a wheel's WGEO from its side's group */
            if (sdf) inst_column(s, &s->in[s->n - 1], tab, i, 2, 3, 0);
            else if (!base) inst_column(s, &s->in[s->n - 1], tab, i, 4, 4, 0);
            else inst_column(s, &s->in[s->n - 1], tab, i, 2, 4, group);
            s->in[s->n - 1].part = group == 0 ? i : -1;
            /* light.c: a VDF body part of class 71 / 72 (0x485ac0 -> vehicle +0x3a0 / +0x3a4) and what hangs under it */
            if (vtf && !base) s->in[s->n - 1].light_cls = (uint8_t)lc;
        }
    }
    return placed;
}

/* 0x4857d0, VLOC type 0x26: by night (0x43a090 not 1) the car gets a child entity at the record's place with
 * hdlt_msk.geo (and hdlv_msk.geo as its fourth detail level, 0x47d700 - detail levels are not implemented); it is
 * kept at vehicle +0x440. The port keeps the masks apart from the objects' models, so that they stay out of their
 * bounds and collisions */
static void add_mask(scene *s, const uint8_t *vdf, size_t len, const xf *object)
{
    float m[12];
    if (s->day == 1 || light_vloc(vdf, len, 0x26, m)) return;
    geo_model *g = get_geo(s, "hdlt_msk");
    if (!g) return;
    light_mask *p = realloc(s->mask, ((size_t)s->nmask + 1) * sizeof *p);
    if (!p) return;
    s->mask = p;
    light_mask *k = &s->mask[s->nmask++];
    memset(k, 0, sizeof *k);
    k->obj = s->nobj;
    k->in.geo = g;
    k->in.fcol = get_fcol(s, "hdlt_msk", g);
    k->in.local = xf_from(m, m + 3, m + 6, m + 9);
    k->in.m = xf_mul(object, &k->in.local);
    k->in.part = -1;
    k->in.light_cls = 38;
    inst_bounds(&k->in);
}

int scene_add(scene *s, const char *name, int vehicle, const float right[3], const float up[3], const float fwd[3],
              const float pos[3])
{
    char file[24];
    size_t len = 0;
    xf object = xf_from(right, up, fwd, pos);
    int placed = -1, first = s->n;
    float lod[5] = { 0, 0, 0, 0, 0 };   /* detail: the definition's ranges */
    snprintf(file, sizeof file, "%s%s", name, vehicle ? ".vcf" : ".sdf");
    uint8_t *d = i76fs_read(s->fs, file, &len);
    if (!d) return -1;
    if (!vehicle) {
        sdf_def sdf;
        if (!sdf_load(d, len, &sdf)) {
            placed = place_group(s, &sdf.geo, 0, NULL, &object, NULL, 1);
            memcpy(lod, sdf.lod, sizeof lod);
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
                memcpy(lod, vdf.lod, sizeof lod);
                add_mask(s, d2, l2, &object);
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
    if (!o) {
        while (s->nmask && s->mask[s->nmask - 1].obj == s->nobj) s->nmask--;
        return -1;
    }
    s->obj = o;
    s->obj[s->nobj].first = first;
    s->obj[s->nobj].count = s->n - first;
    memcpy(s->obj[s->nobj].pos, pos, sizeof s->obj[s->nobj].pos);
    s->obj[s->nobj].at = object;
    s->obj[s->nobj].cls = 0;
    /* detail: 0x423d30 keeps the five ranges at world-list +0x1c and sets +0x30 when the loader had them (0x4944e0 /
     * 0x4856b0 always do) */
    memcpy(s->obj[s->nobj].lod, lod, sizeof lod);
    s->obj[s->nobj].has_lod = 1;
    s->obj[s->nobj].det = 0;
    s->obj[s->nobj].bk_ok = 0;
    /* 0x429210: a car starts with its lights on (+0x454 bit 0x40) by night; 0x42d660 (every frame, light.c) shows
     * the class 71 parts and the mask while they are on, the class 72 parts only under braking */
    int id = s->nobj++;
    if (vehicle) scene_vehicle_lights(s, id, !s->day, 0);
    return id;
}

void scene_move(scene *s, int id, const float right[3], const float up[3], const float fwd[3], const float pos[3])
{
    if (id < 0 || id >= s->nobj) return;
    xf object = xf_from(right, up, fwd, pos);
    s->obj[id].at = object;
    for (int i = s->obj[id].first; i < s->obj[id].first + s->obj[id].count; i++) {
        s->in[i].m = xf_mul(&object, &s->in[i].local);
        inst_bounds(&s->in[i]);
    }
    memcpy(s->obj[id].pos, pos, sizeof s->obj[id].pos);
    for (int i = 0; i < s->nmask; i++)
        if (s->mask[i].obj == id) {
            s->mask[i].in.m = xf_mul(&object, &s->mask[i].in.local);
            inst_bounds(&s->mask[i].in);
        }
}

/* turret.c: one more model for object id, after its others (the objects after it move up one) */
int scene_object_add_model(scene *s, int id, const char *name, const float right[3], const float up[3], const float fwd[3],
                           const float pos[3])
{
    if (id < 0 || id >= s->nobj) return -1;
    geo_model *g = get_geo(s, name);
    if (!g) return -1;
    xf local = xf_from(right, up, fwd, pos);
    vtf_def *vtf = s->obj[id].count ? s->in[s->obj[id].first].vtf : NULL;
    if (place(s, g, get_fcol(s, name, g), &local, &s->obj[id].at, vtf, NULL)) return -1;
    int at = s->obj[id].first + s->obj[id].count;
    if (at != s->n - 1) {
        inst t = s->in[s->n - 1];
        memmove(&s->in[at + 1], &s->in[at], (size_t)(s->n - 1 - at) * sizeof *s->in);
        s->in[at] = t;
        for (int o = 0; o < s->nobj; o++)
            if (o != id && s->obj[o].first >= at) s->obj[o].first++;
    }
    return s->obj[id].count++;
}

int scene_object_model_local(scene *s, int id, int k, const float right[3], const float up[3], const float fwd[3],
                             const float pos[3])
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count) return -1;
    inst *in = &s->in[s->obj[id].first + k];
    in->local = xf_from(right, up, fwd, pos);
    in->m = xf_mul(&s->obj[id].at, &in->local);
    inst_bounds(in);
    return 0;
}

int scene_object_model_visual(scene *s, int id, int k)
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count) return -1;
    s->in[s->obj[id].first + k].visual = 1;
    return 0;
}

/* fidrender: a model's names for detail levels 1 .. 3 (level 0 is the model as added); "null" or empty: nothing at that
 * level (0x47dc70 finds no model) */
int scene_object_model_levels(scene *s, int id, int k, const char *const names[4])
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count) return -1;
    inst *in = &s->in[s->obj[id].first + k];
    for (int d = 1; d < 4; d++) {
        in->dgeo[d] = no_model(names[d]) ? NULL : get_geo(s, names[d]);
        in->dfcol[d] = in->dgeo[d] ? get_fcol(s, names[d], in->dgeo[d]) : NULL;
    }
    return 0;
}

/* fidrender: model k's name (its level-0 model) and frame in the object's space (right, up, fwd, pos); and hiding it
 * (entity flag bit 0: not drawn, no shadow - debris.c's gun thrown off a wreck, 0x42c580 case 1) */
int scene_object_model_info(const scene *s, int id, int k, char name[17], float local[12])
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count) return -1;
    const inst *in = &s->in[s->obj[id].first + k];
    if (!in->geo) return -1;
    name[0] = 0;
    for (const cache_ent *e = s->geos; e; e = e->next)   /* the name it was loaded by (get_geo's key) */
        if (e->ptr == in->geo) { snprintf(name, 17, "%.16s", e->name); break; }
    if (!name[0]) return -1;
    memcpy(local, in->local.r, 3 * sizeof *local);
    memcpy(local + 3, in->local.u, 3 * sizeof *local);
    memcpy(local + 6, in->local.f, 3 * sizeof *local);
    memcpy(local + 9, in->local.p, 3 * sizeof *local);
    return in->hidden ? 1 : 0;
}

int scene_object_model_hide(scene *s, int id, int k, int hidden)
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count) return -1;
    s->in[s->obj[id].first + k].hidden = (uint8_t)(hidden != 0);
    return 0;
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
        int id = scene_add(s, o->name, msn_is_vehicle(o->cls), o->right, o->up, o->fwd, o->pos);
        if (id < 0) failed++;
        else scene_object_class(s, id, (int)o->cls);
    }
    return failed;
}

static int object_bounds(const scene *s, int id, float centre[3], float *radius);

/* perf: the bounds depend only on the object's models - each one's model, place in the object and flag bit 0 - so
 * the last answer is given again while those are as they were (the box was worked out from every vertex each time,
 * twice a frame for every object drawn, and by the collisions) */
int scene_object_bounds(const scene *s, int id, float centre[3], float *radius)
{
    if (id < 0 || id >= s->nobj || s->obj[id].count < 1) return -1;
    scene_obj *o = &((scene *)s)->obj[id];
    int same = o->bk_ok && o->bk_first == o->first && o->bk_count == o->count;
    for (int i = o->first; same && i < o->first + o->count; i++) {
        const inst *in = &s->in[i];
        same = in->bk_set && in->bk_geo == in->geo && in->bk_out == (in->has_rec && (in->rec_flags & 1)) &&
               !memcmp(&in->bk_local, &in->local, sizeof in->local);
    }
    if (!same) {
        o->bk_ret = object_bounds(s, id, o->bk_centre, &o->bk_radius);
        o->bk_ok = 1;
        o->bk_first = o->first;
        o->bk_count = o->count;
        for (int i = o->first; i < o->first + o->count; i++) {
            inst *in = &((scene *)s)->in[i];
            in->bk_set = 1;
            in->bk_geo = in->geo;
            in->bk_out = in->has_rec && (in->rec_flags & 1);
            in->bk_local = in->local;
        }
    }
    if (o->bk_ret) return o->bk_ret;
    memcpy(centre, o->bk_centre, sizeof o->bk_centre);
    *radius = o->bk_radius;
    return 0;
}

static int object_bounds(const scene *s, int id, float centre[3], float *radius)
{
    /* 0x42eb90 / 0x42e9f0: the box round every vertex of the object's models, its middle, and the farthest
     * vertex from that middle. Parts with flag bit 0 are left out (0x42ec00, 0x42ea90) */
    float lo[3] = { 1e7f, 1e7f, 1e7f }, hi[3] = { -1e7f, -1e7f, -1e7f }, far2 = 0;
    if (id < 0 || id >= s->nobj || s->obj[id].count < 1) return -1;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = s->obj[id].first; i < s->obj[id].first + s->obj[id].count; i++) {
            const inst *in = &s->in[i];
            if (!in->geo || (in->has_rec && (in->rec_flags & 1)) || in->visual) continue;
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
    if (!in->geo || in->visual) return -1;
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

static void ground_poly(scene *s, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p, int type);

/* ---- terrain: 0x48e8d0 -> 0x48f090 (a quadtree over the cells), drawn by 0x48ffa0 ---- */

/* 0x4eb0d0: 6.4 / 16 / 40 by the terrain detail option 0x5e14d7 (0x48e300). With no I76PLYR.DEF the options come
 * from 0x44e260's presets (0x4daf38, 14 bytes each) by the processor 0x44e1c0 measured: under 133 MHz preset 0
 * (detail 1), under 166 MHz preset 1 or 2 by the memory (detail 0 or 1), at 166 MHz or more - and on a processor
 * 0x44e000 cannot time, taken as 200 - preset 3, detail 2: 40 */
#define LOD_K 40.0f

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
    for (int j = 0; j < size; j++)   /* perf: a row of the leaf at once */
        memset(s->lvl + (size_t)(z - q->z0 + j) * (size_t)q->w + (size_t)(x - q->x0), level, (size_t)size);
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
    (void)t;   /* the polygons go into the depth buckets (ground_poly) */
    quad_pass q;
    /* the leaves start from 32-cell tiles: 0x48eaa0 lines the root up on 32 cells and 0x48f720 always splits tiles
     * over 32 cells, so every leaf sits on the same grid wherever the root is */
    q.x0 = (int)floorf((c->pos[0] - radius) / MSN_CELL_SIZE / 32.0f) * 32;
    q.z0 = (int)floorf((c->pos[2] - radius) / MSN_CELL_SIZE / 32.0f) * 32;
    int x1 = (int)ceilf((c->pos[0] + radius) / MSN_CELL_SIZE / 32.0f) * 32, z1 = (int)ceilf((c->pos[2] + radius) / MSN_CELL_SIZE / 32.0f) * 32;
    q.w = x1 - q.x0 > z1 - q.z0 ? x1 - q.x0 : z1 - q.z0;
    q.camx = c->pos[0] / MSN_CELL_SIZE;
    q.camz = c->pos[2] / MSN_CELL_SIZE;
    /* 0x48e8d0: |focal| / half the picture's width x 0x4eb0d0 (detail: 0x48e300 by Terrain Resolution 0x5e14d7) */
    q.k = c->focal * (s->opt[7] == 0 ? 6.4f : s->opt[7] == 2 ? LOD_K : 16.0f);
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
        if (!s->opt[0xb]) { paint.tex = NULL; paint.colour = 180; }   /* detail: 0x48f7b0, flat colour 180 (kind 0xe8: 0x43ea00) */
        else if (!paint.tex) continue;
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
                ground_poly(s, c, quad, 4, &paint, BUCKET_TERRAIN);
                continue;
            }
            if (fa) { a[0].i = ground_shade(s, na, z0); ground_poly(s, c, a, 3, &paint, BUCKET_TERRAIN); }
            if (fb) { b[0].i = ground_shade(s, nb, z0); ground_poly(s, c, b, 3, &paint, BUCKET_TERRAIN); }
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
            ground_poly(s, c, tr, 3, &paint, BUCKET_TERRAIN);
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
    (void)t;   /* the polygons go into the depth buckets (ground_poly) */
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
        ground_poly(s, c, quad, 4, &paint, BUCKET_ROAD);   /* by its nearest corner (0x491180) */
    }
}

/* glitch: a ground pad - a structure's part of SDF class 81. 0x493ed0 makes it with no parent (0x494004 / 0x49402a)
 * and puts it on the ground list 0x5e3018 (0x48e120), not in its object's tree: it is neither drawn with the object
 * (0x424b90) nor shadowed (0x4a3c20), but by 0x491650 as the roads are */
/* fidrender: and the first (only) part of an object whose OBJ class is 80, 82 or 83 (the junction plates): 0x494170
 * (0x494316) puts no such object in the world list (0x423d30) but its first child, its matrix made the child's times
 * the object's, on the ground list (0x48e120 - which, for a part not of class 81 or 5, sets +0x84 to the middle of
 * the box round its model, 0x42eb90, and +0x90 to 0x42e9f0's radius) and drops the object (0x41f4b0); every retail
 * SDF of those classes has one part, under "world" */
static int is_pad(const inst *in) { return (in->has_rec && in->rec_cls == 81) || in->ground_obj; }

/* glitch: 0x491650 (the end of 0x491180) - each entity of the ground list 0x5e3018 without a link (+0x68) and not of
 * class 5, whose sphere (+0x84 / +0x90) 0x43d180 sees and that has a model at level 0 (0x47dc70(e, 0) == 1), face by
 * face into the depth buckets as road polygons (type 1, so leaving ranges: what stands on it, the shadows too, moves
 * to its bucket and is painted after it, 0x48d670): kind 0xf4 with the roads option, the face's texture (0x47c320) or
 * without it its colour (face +8, kind & ~0x14); each corner's u, v and shade min(1, max(0, strength x light.y) x
 * haze(its depth) + ambient), the key the nearest corner's depth (0x48db50). The faces that 0x452890 turns away are
 * skipped - the port tests the face's plane against the eye as draw_run does */
static void draw_pads(scene *s, const swr_camera *c, float radius)
{
    float sun = s->strength * s->light[1];
    if (sun < 0) sun = 0;
    for (int i = 0; i < s->n; i++) {
        const inst *in = &s->in[i];
        if (!is_pad(in) || in->hidden || !in->dgeo[0]) continue;
        int o = -1;
        for (int k = 0; k < s->nobj && o < 0; k++)
            if (i >= s->obj[k].first && i < s->obj[k].first + s->obj[k].count) o = k;
        if (o < 0 || o == s->hidden) continue;
        const geo_model *g = in->dgeo[0];
        if (g->nvert < 3) continue;
        float mid[3], d[3], rad = in->rec_radius;
        if (in->ground_obj) { memcpy(mid, in->centre, sizeof mid); rad = in->radius; }   /* fidrender: 0x48e120's sphere */
        else xf_point(&in->m, in->rec_centre, mid);
        for (int k = 0; k < 3; k++) d[k] = mid[k] - c->pos[0 + k];
        float e[3] = { dot3(d, c->right), dot3(d, c->up), dot3(d, c->fwd) };
        if (sqrtf(dot3(d, d)) - rad > radius || e[2] + rad < c->znear) continue;
        for (int f = 0; f < g->nface; f++) {
            const geo_face *gf = &g->face[f];
            if (gf->corners < 3 || gf->corners > 16) continue;
            swr_vertex v[16];
            for (int k = 0; k < gf->corners; k++) {
                xf_point(&in->m, g->pos + gf->corner[k].vertex * 3, v[k].p);
                v[k].u = gf->corner[k].u;
                v[k].v = gf->corner[k].v;
                float sh = sun * haze(depth_of(c, v[k].p)) + s->ambient;
                v[k].i = sh > 1 ? 1 : sh;
            }
            float n[3];
            xf_dir(&in->m, gf->plane, n);
            if (facing(c, &v[0], n)) continue;   /* a .GEO's planes point into the model (light.h) */
            tex_image *tex = gf->texture[0] ? get_tex(s, gf->texture) : NULL;
            swr_paint paint = { .pal = s->pal, .lum = s->have_lum ? s->lum : NULL, .key = -1, .edge = 1, .tex = tex,
                                .colour = in->dfcol[0] ? in->dfcol[0][f] : 0 };
            if (!tex) paint.edge = 0;
            ground_poly(s, c, v, gf->corners, &paint, BUCKET_ROAD);
        }
    }
}

static void draw_roads(scene *s, swr_target *t, const swr_camera *c, float radius)
{
    const msn_mission *m = s->msn;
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
static void draw_band(scene *s, swr_target *t, const swr_camera *c, float lowest, float above)
{
    if (!s->have_lum) return;
    float half = (float)t->w * 0.5f, f = c->focal * half;
    /* the up component of the ray through pixel (x, y) at unit depth: ay x + by y + cy */
    float ax = c->right[1] / f, ay = -c->up[1] / f, a0 = c->fwd[1] - c->right[1] * half / f + c->up[1] * (float)t->h * 0.5f / f;
    float top = above / 600.0f, bottom = (lowest - c->pos[1]) / s->far;   /* detail: above the eye 130, or 80 with the clouds off */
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
    swr_band(t, ax, ay, a0, bottom, top, scale, 0xef, s->lum, s->pal);   /* perf: swr.c's, so it can go in the batch */
}

/* detail: 0x407b40's way 1 (the clouds off): 0x407780 cuts the picture by the trace of the level plane 50 over the
 * eye at the sky camera's far distance (600) and keeps what is above it, drawn with kind 8 (0x43ea00: flat) in
 * palette index 0xef at shade 0 through the LUM; the band (0x4080d0) then goes from 80 over the eye. Only where
 * nothing has been drawn, as the sky square */
static void draw_sky_flat(scene *s, swr_target *t, const swr_camera *c)
{
    if (!s->have_lum) return;
    float half = (float)t->w * 0.5f, f = c->focal * half;
    float ax = c->right[1] / f, ay = -c->up[1] / f, a0 = c->fwd[1] - c->right[1] * half / f + c->up[1] * (float)t->h * 0.5f / f;
    float line = 50.0f / 600.0f;
    int idx = s->lum[(size_t)swr_lum_row(0.0f) << 8 | 0xef];
    for (int y = 0; y < t->h; y++)
        for (int x = 0; x < t->w; x++) {
            float v = ax * ((float)x + 0.5f) + ay * ((float)y + 0.5f) + a0;
            size_t at = (size_t)y * (size_t)t->w + (size_t)x;
            if (!(v > line) || t->depth[at] != 0) continue;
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
    /* perf: the average is kept until the sky or the palette changes (it was worked out every frame) */
    scene *w = (scene *)s;
    if (w->skyc_of == s->sky && !memcmp(w->skyc_pal, s->pal, sizeof s->pal)) { memcpy(rgb, w->skyc, 3); return 0; }
    unsigned long sum[3] = { 0, 0, 0 }, n = (unsigned long)s->sky->w * (unsigned long)s->sky->h;
    for (unsigned long i = 0; i < n; i++)
        for (int k = 0; k < 3; k++) sum[k] += s->pal[s->sky->pix[i] * 3 + k];
    for (int k = 0; k < 3; k++) rgb[k] = (uint8_t)(sum[k] / n);
    w->skyc_of = s->sky;
    memcpy(w->skyc_pal, s->pal, sizeof s->pal);
    memcpy(w->skyc, rgb, 3);
    return 0;
}

/* 0x43aa90: a model vertex's shade from its normal (the GEO's point inwards): max(0, -(n.light) x strength), by day
 * times the haze of its depth, plus the ambient, at most 1; by night no haze, and the lights 0x43a7c0 picked for the
 * object are added (light.c) */
static float model_shade(const scene *s, const float p[3], const float n[3], float z)
{
    float d = -dot3(n, s->light) * s->strength;
    if (d < 0) d = 0;
    if (!s->day) return light_shade(&s->lights, p, n, d, s->ambient);
    float v = d * haze(z) + s->ambient;
    return v > 1 ? 1 : v;
}

/* ---- the depth buckets' records (bucket.h) ---- */

static int grow(void **p, int *cap, int need, size_t size)
{
    if (need <= *cap) return 0;
    int cap2 = *cap ? *cap : 1024;
    while (cap2 < need) cap2 *= 2;
    void *q = realloc(*p, (size_t)cap2 * size);
    if (!q) return -1;
    *p = q;
    *cap = cap2;
    return 0;
}

static int rec_begin(scene *s)
{
    if (grow((void **)&s->br, &s->capbr, s->nbr + 1, sizeof *s->br)) return -1;
    s->br[s->nbr] = (bk_rec){ s->nbp, 0, 0, 0, -1 };
    return s->nbr++;
}

/* the record r and everything added after it taken back (0x48db50 did not keep it, or it was painted at once) */
static void rec_drop(scene *s, int r)
{
    s->nbr = r;
    if (s->br[r].first < s->nbp) s->nbv = s->bp[s->br[r].first].v;
    s->nbp = s->br[r].first;
}

static bk_prim *rec_prim(scene *s, int r)
{
    if (r < 0 || grow((void **)&s->bp, &s->capbp, s->nbp + 1, sizeof *s->bp)) return NULL;
    bk_prim *q = &s->bp[s->nbp++];
    memset(q, 0, sizeof *q);
    q->v = s->nbv;
    s->br[r].count++;
    return q;
}

static void rec_poly(scene *s, int r, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p, int late)
{
    if (n < 3 || n > 16 || grow((void **)&s->bv, &s->capbv, s->nbv + n, sizeof *s->bv)) return;
    bk_prim *q = rec_prim(s, r);
    if (!q) return;
    memcpy(s->bv + s->nbv, v, (size_t)n * sizeof *v);
    s->nbv += n;
    q->n = n;
    q->p = *p;
    q->late = (uint8_t)late;
    q->key = -1e30f;
    for (int k = 0; late && k < n; k++) {
        float z = depth_of(c, v[k].p);
        if (z > q->key) q->key = z;
    }
}

static int late_far_first(const void *a, const void *b)
{
    float ka = ((const bk_late *)a)->key, kb = ((const bk_late *)b)->key;
    return ka > kb ? -1 : ka < kb;
}

/* one record: its faces in order, then its translucent faces farthest first (the original's models sort their faces
 * into a tree and paint it back to front, 0x434a40; the depth buffer stands in for that within one record) */
static void paint_rec(void *ctx, int user, int type)
{
    scene *s = ctx;
    const bk_rec *r = &s->br[user];
    int nl = 0;
    (void)type;
    if (r->culled && r->extra < 0) {   /* perf: a world object wholly off the picture - nothing to paint, but its face tree's tag goes by */
        s->tag = s->tag >= 3 && s->tag < 255 ? s->tag + 1 : 3;
        return;
    }
    int total = r->count;
    for (int x = r->extra; x >= 0; x = s->br[x].extra) total += s->br[x].count;   /* fidrender: attached faces */
    if (r->tree && total > 0 && !grow((void **)&s->tf, &s->captf, total, sizeof *s->tf)) {
        /* a world object (0x4356f0): its faces - and those of the records attached to it (fidrender: the movers linked
         * to it, the muzzle flashes under its guns) - in the face tree's order, each painted over whatever is there
         * (the original has no depth buffer) */
        int *o = realloc(s->tord, (size_t)s->captf * 2 * sizeof *o);
        if (o) {
            s->tord = o;
            int *at = o + s->captf, n = 0;
            for (int x = user; x >= 0; x = s->br[x].extra)
                for (int i = 0; i < s->br[x].count; i++) {
                    const bk_prim *q = &s->bp[s->br[x].first + i];
                    memcpy(s->tf[n].plane, q->tplane, sizeof s->tf[n].plane);
                    memcpy(s->tf[n].mid, q->tmid, sizeof s->tf[n].mid);
                    at[n++] = s->br[x].first + i;
                }
            int m = facetree_order(s->tf, total, s->tord);
            if (m >= 0) {
                s->tag = s->tag >= 3 && s->tag < 255 ? s->tag + 1 : 3;
                for (int k = 0; k < m; k++) {
                    const bk_prim *q = &s->bp[at[s->tord[k]]];
                    swr_paint p = q->p;
                    p.tag = s->tag;
                    swr_poly_paint(s->pt, s->pc, s->bv + q->v, q->n, &p);
                }
                return;
            }
        }
    }
    for (int i = r->first; i < r->first + r->count; i++) {
        const bk_prim *q = &s->bp[i];
        if (q->sprite) swr_sprite_tbl(s->pt, q->x0, q->y0, q->x1, q->y1, q->iz, q->tex, q->pal, q->tbl);
        else if (!q->late) swr_poly_paint(s->pt, s->pc, s->bv + q->v, q->n, &q->p);
        else if (!grow((void **)&s->bl, &s->capbl, nl + 1, sizeof *s->bl)) s->bl[nl++] = (bk_late){ q->key, i };
    }
    if (nl > 1) qsort(s->bl, (size_t)nl, sizeof *s->bl, late_far_first);
    for (int k = 0; k < nl; k++) {
        const bk_prim *q = &s->bp[s->bl[k].i];
        swr_poly_paint(s->pt, s->pc, s->bv + q->v, q->n, &q->p);
    }
}

/* a ground polygon into the buckets: the terrain's by its farthest corner (0x48ffa0: type 0), a road's by its nearest
 * (0x491180: type 1, which leaves its ranges behind it, 0x48d0c0). Both keep the view-space x of each corner */
static void ground_poly(scene *s, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p, int type)
{
    float x[16], z[16], key = type ? 1e30f : -1e30f;
    if (n > 16) return;   /* glitch: 16 for 0x491650's pads (0x48db50's limit); the terrain and the roads give 3 or 4 */
    for (int k = 0; k < n; k++) {
        float d[3] = { v[k].p[0] - c->pos[0], v[k].p[1] - c->pos[1], v[k].p[2] - c->pos[2] };
        x[k] = dot3(d, c->right);
        z[k] = dot3(d, c->fwd);
        if (type ? z[k] < key : z[k] > key) key = z[k];
    }
    if (!type && key < c->znear) return;   /* wholly behind the eye: the clipper (0x4d7488) leaves nothing */
    int r = rec_begin(s);
    if (r < 0) return;
    swr_paint q = *p;
    q.ground = type ? 2 : 1;
    rec_poly(s, r, c, v, n, &q, 0);
    if (bucket_add_poly(s->bk, type, key, x, z, n, r)) { rec_drop(s, r); return; }
    if (!type && key > s->bmax) s->bmax = key;
}

/* an object's record into the buckets: a sphere (centre in the world, radius) by its nearest depth, z - r (0x424b90) */
static int sphere_add(scene *s, const swr_camera *c, int r, int type, const float centre[3], float radius, const float *given)
{
    float d[3] = { centre[0] - c->pos[0], centre[1] - c->pos[1], centre[2] - c->pos[2] };
    float z = dot3(d, c->fwd), key = given ? *given : z - radius;
    if (!s->br[r].count && !s->br[r].culled) { rec_drop(s, r); return -1; }
    int got = bucket_add_object(s->bk, type, key, dot3(d, c->right), z, radius, r, s->rec_ent);
    if (got) rec_drop(s, r);   /* dropped (-1), or a linked mover painted in its group's record (1, fidrender) */
    return got;
}

static int mask_culled(const inst *in, const swr_camera *c, float radius)
{
    float d[3] = { in->centre[0] - c->pos[0], in->centre[1] - c->pos[1], in->centre[2] - c->pos[2] };
    return sqrtf(dot3(d, d)) - in->radius > radius || dot3(d, c->fwd) < -in->radius;
}

/* dash.c's live textures (scene_draw_model); NULL outside it */
static tex_image *(*tex_hook)(void *ctx, const char *name);
static void *tex_hook_ctx;

/* facetree.h: a face's plane (0x452890) and the middle of its corners (0x47d2d0's +0x34: their sum x 1 / n) in eye
 * space, kept on the primitive just added if there is one */
static void tree_face(scene *s, int before, const swr_camera *c, const inst *in, const geo_face *gf)
{
    if (s->nbp == before) return;
    bk_prim *q = &s->bp[s->nbp - 1];
    const geo_model *g = in->geo;
    float nw[3], o[3], sum[3] = { 0, 0, 0 }, mw[3];
    xf_dir(&in->m, gf->plane, nw);
    for (int k = 0; k < 3; k++) o[k] = in->m.p[k] - c->pos[k];
    float ne[3] = { dot3(nw, c->right), dot3(nw, c->up), dot3(nw, c->fwd) };
    float oe[3] = { dot3(o, c->right), dot3(o, c->up), dot3(o, c->fwd) };
    memcpy(q->tplane, ne, sizeof ne);
    q->tplane[3] = gf->plane[3] - (ne[0] * oe[0] + ne[1] * oe[1] + ne[2] * oe[2]);
    float inv = 1.0f / (float)gf->corners;
    for (int k = 0; k < gf->corners; k++)
        for (int a = 0; a < 3; a++) sum[a] += g->pos[gf->corner[k].vertex * 3 + a];
    for (int a = 0; a < 3; a++) sum[a] *= inv;
    xf_point(&in->m, sum, mw);
    for (int k = 0; k < 3; k++) mw[k] -= c->pos[k];
    q->tmid[0] = dot3(mw, c->right);
    q->tmid[1] = dot3(mw, c->up);
    q->tmid[2] = dot3(mw, c->fwd);
}

/* a model's faces into record r */
static void model_faces(scene *s, int r, const swr_camera *c, const inst *in)
{
    const geo_model *g = in->geo;
    for (int f = 0; f < g->nface; f++) {
        const geo_face *gf = &g->face[f];
        swr_vertex v[16];
        int before = s->nbp;
        if (gf->corners > 16) continue;
        for (int k = 0; k < gf->corners; k++) {
            xf_point(&in->m, g->pos + gf->corner[k].vertex * 3, v[k].p);
            v[k].u = gf->corner[k].u;
            v[k].v = gf->corner[k].v;
            float n[3] = { 0, 0, 0 };
            if (gf->corner[k].normal < (uint32_t)g->nvert) xf_dir(&in->m, g->nrm + gf->corner[k].normal * 3, n);
            v[k].i = s->facing ? 0.9f : model_shade(s, v[k].p, n, depth_of(c, v[k].p));   /* 0x48cef0: +0x14 = 0.9 */
        }
        if (s->mask_mode) {
            /* fidrender: 0x48cd80, a headlight mask's faces in the model's order: a face 0x452890 turns away is left
             * out; every corner at shade 0.85; with the roads option (0x5e14d3) and a texture that loads (0x47c320)
             * kind 0xc4 (0x4424e0: 0x5af150[texel << 8 | the pixel], no LUM), else kind 0x80 with the face's colour */
            float nw[3];
            xf_dir(&in->m, gf->plane, nw);
            if (facing(c, &v[0], nw)) continue;
            for (int k = 0; k < gf->corners; k++) v[k].i = 0.85f;
            tex_image *mt = s->opt[3] && gf->texture[0] ? get_tex(s, gf->texture) : NULL;
            swr_paint mp = { .pal = s->pal, .key = -1, .over = 1, .colour = in->fcol ? in->fcol[f] : 0 };
            if (mt) {
                mp.tex = mt;
                mp.edge = 1;
                mp.blend = 1;
                mp.tbl = s->mask_tbl;
            }
            rec_poly(s, r, c, v, gf->corners, &mp, 0);
            continue;
        }
        const char *tn = NULL;
        for (int q = 0; q < in->nswap; q++)
            if (!strcmp(gf->texture, in->swap[q].from)) tn = in->swap[q].to;   /* debris.c: a damage frame */
        if (!tn) tn = in->vtf ? vtf_resolve(in->vtf, gf->texture) : gf->texture;
        if (s->swap_from && !strcmp(tn, s->swap_from)) tn = s->swap_to;   /* fx.c: the effect's frame */
        tex_image *tex = tn[0] && !(tn[0] == 'v' && tn[2] == ' ') ? get_tex(s, tn) : NULL;
        if (tex_hook && tn[0]) { tex_image *o = tex_hook(tex_hook_ctx, tn); if (o) tex = o; }   /* dash.c */
        /* 0x48cef0 / 0x434f10: the face's kind is the table at 0x4d6078 by its first two flag bytes; a face whose texture
         * does not load loses bits 0x14 (untextured). Flag 0 = 4: flat, 5 (and 0): shaded per vertex; flag 1 bit 2
         * (kind 0x40): texel 255 is transparent (0x446700, 0x447640 through the table built by 0x43c100); bit 1 (kind
         * 2): the texture repeats. Textured flat faces are drawn without the LUM (0x44a570, 0x44aaf0, 0x447640) */
        int f0 = gf->flags[0], f1 = gf->flags[1];
        swr_paint p = { .tex = tex, .pal = s->pal, .colour = in->fcol ? in->fcol[f] : 0, .key = tex && (f1 & 4) ? 255 : -1,
                        .edge = !(f1 & 2), .gouraud = f0 != 4 };
        p.lum = s->have_lum && !(tex && f0 == 4) ? s->lum : NULL;
        if (!tex) p.edge = 0;
        /* 0x434a40: a face with its third flag byte set takes kind | 0x80. With a texture (rows 3 - 5 of 0x4d6078 give
         * 0x54 / 0x55 for the faces that have it: 0xd4 / 0xd5) that is 0x443910 - each texel put through the TBL with
         * what is under it, tbl[texel << 8 | under], no LUM, texel 255 leaving the picture as it is (row 255). An
         * untextured one (0xc0, 0x442a70: the picture darkened through 0x5c0350, built by 0x43b690) is left opaque;
         * no retail model has one in use (ASSUMPTIONS.md) */
        if (gf->flags[2] && tex && s->have_tbl && s->facing) {
            /* fidrender: 0x48cef0 makes the kind (kind & ~0x60) | 0xa0 - 0xa4 / 0xb4 (0x443320 / 0x444150): tbl[under << 8 |
             * texel], painted in face order with the rest (no retail effect model has such a face) */
            p.lum = NULL;
            p.gouraud = 0;
            p.key = -1;
            p.blend = 2;
            p.tbl = s->tbl;
            rec_poly(s, r, c, v, gf->corners, &p, 0);
            continue;
        }
        if (gf->flags[2] && tex && s->have_tbl) {
            p.lum = NULL;
            p.gouraud = 0;
            p.key = -1;
            p.blend = 1;
            p.tbl = s->tbl;
            rec_poly(s, r, c, v, gf->corners, &p, 1);
            tree_face(s, before, c, in, gf);
            continue;
        }
        rec_poly(s, r, c, v, gf->corners, &p, 0);
        tree_face(s, before, c, in, gf);
    }
}


/* a model: into the record being filled while scene_draw collects (s->cur), else painted at once */
static void draw_model(scene *s, swr_target *t, const swr_camera *c, const inst *in)
{
    if (s->collect) { model_faces(s, s->cur, c, in); return; }
    int r = rec_begin(s);
    if (r < 0) return;
    model_faces(s, r, c, in);
    s->pt = t;
    s->pc = c;
    paint_rec(s, r, BUCKET_WORLD);
    rec_drop(s, r);
}

/* perf: is the model's sphere wholly beyond one side of the picture (the planes through the eye and the picture's
 * edges: x focal + z = 0 and y focal w / h + z = 0, left, right, top and bottom), with room to spare (1% of its radius
 * and 0.05)? Then no face of it reaches a pixel: everything drawn lies within the sphere, and the near plane's
 * clipping only cuts the faces down */
static int object_outside(const scene *s, const swr_camera *c, const inst *in)
{
    float d[3] = { in->centre[0] - c->pos[0], in->centre[1] - c->pos[1], in->centre[2] - c->pos[2] };
    float ex = dot3(d, c->right), ey = dot3(d, c->up), ez = dot3(d, c->fwd);
    float ax = c->focal, ay = s->cull_ay, r = in->radius * 1.01f + 0.05f;
    if (!(ax > 0 && ay > 0 && r > 0 && isfinite(ex) && isfinite(ey) && isfinite(ez))) return 0;
    float nx = sqrtf(ax * ax + 1.0f), ny = sqrtf(ay * ay + 1.0f);
    return ax * ex + ez < -r * nx || ez - ax * ex < -r * nx || ay * ey + ez < -r * ny || ez - ay * ey < -r * ny;
}

/* detail: 0x424b90 (0x424d52 .. 0x424dd7 for a holder's children, 0x425065 .. for the others): the level an object of
 * the world list is drawn at, from its sphere's middle in view space (z), its radius r (+0x10) and the ranges
 * (+0x1c): d = z x (1 / camera +8, the projection's scale in pixels); with Object Detail on (0x5e14d9) the first k
 * of 0 .. 2 whose range x d is below r, else 3; with it off, 3 for the classes of 0x42e640 (1, 7, 9) and 2 or 3
 * (range 2) for the rest. An object without ranges (+0x30 = 0) is drawn at 0 */
static int object_detail(const scene *s, const swr_target *t, const swr_camera *c, int o, const float w[3], float br)
{
    const scene_obj *ob = &s->obj[o];
    if (!ob->has_lod) return 0;
    float d = depth_of(c, w) * (1.0f / (c->focal * (float)t->w * 0.5f));
    if (s->opt[9]) {
        for (int k = 0; k < 3; k++)
            if (ob->lod[k] * d < br) return k;
        return 3;
    }
    int cls = ob->cls, vehicle = ob->count > 0 && s->in[ob->first].vtf;
    if (cls ? cls == 1 || cls == 7 || cls == 9 : vehicle) return 3;
    return ob->lod[2] * d < br ? 2 : 3;
}

/* fidrender: an object's models at level det into record r, as object_record's second pass puts them (the port's draw
 * radius and the eye's back side leave a model out) */
static void object_record_faces(scene *s, const swr_camera *c, int o, int r, int det, float radius)
{
    for (int i = s->obj[o].first; i < s->obj[o].first + s->obj[o].count; i++) {
        const inst *in = &s->in[i];
        if (!in->geo || in->hidden || is_pad(in)) continue;
        float d[3] = { in->centre[0] - c->pos[0], in->centre[1] - c->pos[1], in->centre[2] - c->pos[2] };
        float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dist - in->radius > radius) continue;
        if (d[0] * c->fwd[0] + d[1] * c->fwd[1] + d[2] * c->fwd[2] < -in->radius) continue;
        inst at = *in;
        at.geo = in->dgeo[det];
        at.fcol = in->dfcol[det];
        if (at.geo) model_faces(s, r, c, &at);
    }
}

/* one object of the world list (0x424b90): its models into one record (type 6), by its sphere (0x42eb90 / 0x42e9f0,
 * scene_object_bounds); *key gets the record's key, -1 if nothing of it is drawn */
static int object_record(scene *s, const swr_camera *c, int o, float radius, float *key)
{
    float bc[3], br, w[3];
    if (scene_object_bounds(s, o, bc, &br)) return -1;
    xf_point(&s->obj[o].at, bc, w);
    if (!s->day) light_pick(&s->lights, s->obj[o].pos);       /* 0x434f10 -> 0x43a7c0 */
    int r = rec_begin(s);
    if (r < 0) return -1;
    s->cur = r;
    /* perf: when every model that would be drawn lies wholly beyond one side of the picture, none of their faces can
     * reach a pixel - the record is filed as before (its key, its bucket, its place in the tag sequence) but its faces
     * are not worked out (only whether it has any, as model_faces would add them: 3 to 16 corners) */
    int outside = 1, faces = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = s->obj[o].first; i < s->obj[o].first + s->obj[o].count; i++) {
            const inst *in = &s->in[i];
            if (!in->geo || in->hidden) continue;   /* wreck.c: a destroyed part whose new state has no model */
            if (is_pad(in)) continue;               /* glitch: a ground pad is drawn by draw_pads (0x491650) */
            float d[3] = { in->centre[0] - c->pos[0], in->centre[1] - c->pos[1], in->centre[2] - c->pos[2] };
            float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (dist - in->radius > radius) continue;
            if (d[0] * c->fwd[0] + d[1] * c->fwd[1] + d[2] * c->fwd[2] < -in->radius) continue;
            /* detail: the model of the object's level (0x4356f0 -> 0x47dc70(part, record +0x30)); none: nothing */
            inst at = *in;
            at.geo = in->dgeo[s->obj[o].det & 3];
            at.fcol = in->dfcol[s->obj[o].det & 3];
            if (!at.geo) continue;
            if (pass == 0) {
                if (outside && !object_outside(s, c, &at)) outside = 0;
                for (int f = 0; outside && !faces && f < at.geo->nface; f++)
                    faces = at.geo->face[f].corners >= 3 && at.geo->face[f].corners <= 16;
                continue;
            }
            if (outside) break;
            model_faces(s, r, c, &at);
        }
    /* fidrender: 0x4356f0 then puts the faces of the group's movers (0x48d530's links, bucket.h) into the same tree,
     * each at this record's level (0x550a08), with its own lights (0x43a7c0) */
    int mem[8], nm = bucket_link_members(s->bk, o, mem, 8);
    if (nm > 0 && outside) {   /* perf's shortcut is for the record's own models alone: they were left out */
        outside = 0;
        object_record_faces(s, c, o, r, s->obj[o].det & 3, radius);
    }
    for (int k = 0; k < nm; k++) {
        if (mem[k] >= 0 && mem[k] < s->nobj && mem[k] != s->hidden) {
            if (!s->day) light_pick(&s->lights, s->obj[mem[k]].pos);
            object_record_faces(s, c, mem[k], r, s->obj[o].det & 3, radius);
            if (s->orec) s->orec[mem[k]] = r;
        }
    }
    if (outside && faces) s->br[r].culled = 1;
    *key = depth_of(c, w) - br;
    s->br[r].tree = 1;   /* 0x48ccd0 -> 0x4356f0: painted through the face tree */
    s->rec_ent = o;      /* fidrender: 0x48db50 / 0x48d820 look the entity up in the links */
    int prev = s->orec ? s->orec[o] : -1;
    int got = sphere_add(s, c, r, BUCKET_WORLD, w, br, NULL);
    s->rec_ent = -1;
    if (s->orec) s->orec[o] = got == 0 ? r : prev;   /* a linked mover's faces are in its group's record */
    return got;
}

/* ---- the shadows (shadow.h) ---- */

/* 0x43d180's question for a sphere in eye space, as light.c asks it (the port's own planes: near, far and the four
 * sides of the picture, those with the radius x 1.1): is any of it in view? */
static int sphere_seen(const swr_camera *c, const swr_target *t, float far, const float e[3], float r)
{
    if (e[2] + r < c->znear || e[2] - r > far) return 0;
    float ax = 1.0f / c->focal, ay = ax * (float)t->h / (float)t->w;
    float nx = 1.0f / sqrtf(1.0f + ax * ax), ny = 1.0f / sqrtf(1.0f + ay * ay), rr = r * 1.1f;
    if ((ax * e[2] - e[0]) * nx < -rr || (ax * e[2] + e[0]) * nx < -rr) return 0;
    if ((ay * e[2] - e[1]) * ny < -rr || (ay * e[2] + e[1]) * ny < -rr) return 0;
    return 1;
}

/* 0x4a36f0 / 0x4a3a80: one part's shadow into record r. The part's middle (its entity's +0x84: the SDF record's
 * centre, else the middle of the box round its vertices, as scene_object_piece gives it) finds the ground plane;
 * each face whose plane normal is not against the light (in the part's space) goes onto it */
static void shadow_part(scene *s, int r, const swr_camera *c, inst *in, const float l[3], int heli)
{
    const geo_model *g = in->geo;
    if (!g || in->hidden || g->nvert < 3) return;   /* flag bit 0; 0x47dc70 gives a model of 3 vertices or more */
    float mid[3], p[3];
    if (in->has_rec) memcpy(mid, in->rec_centre, sizeof mid);
    else {
        float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
        for (int v = 0; v < g->nvert; v++)
            for (int a = 0; a < 3; a++) {
                if (g->pos[v * 3 + a] < lo[a]) lo[a] = g->pos[v * 3 + a];
                if (g->pos[v * 3 + a] > hi[a]) hi[a] = g->pos[v * 3 + a];
            }
        for (int a = 0; a < 3; a++) mid[a] = (lo[a] + hi[a]) * 0.5f;
    }
    xf_point(&in->m, mid, p);
    shadow_proj sp;
    if (shadow_setup(&sp, s->msn, l, p)) return;
    float ll[3] = { dot3(in->m.r, l), dot3(in->m.u, l), dot3(in->m.f, l) };   /* the light in the part's space */
    for (int f = 0; f < g->nface; f++) {
        const geo_face *gf = &g->face[f];
        if (gf->corners > 16 || gf->plane[1] * ll[1] + gf->plane[0] * ll[0] + gf->plane[2] * ll[2] < 0) continue;
        swr_vertex v[16];
        for (int k = 0; k < gf->corners; k++) {
            float w[3];
            xf_point(&in->m, g->pos + gf->corner[k].vertex * 3, w);
            shadow_point(&sp, w, v[k].p);
            v[k].u = v[k].v = 0;
            v[k].i = 0;   /* the corners' shade +0x14 = 0 */
        }
        swr_paint q = { .pal = s->pal, .key = -1, .over = 1 };
        if (heli && !gf->flags[2]) {
            /* 0x4a3a80: kind 0 (0x43ea00), flat colour 0xfe at shade 0 */
            q.colour = 0xfe;
            q.lum = s->have_lum ? s->lum : NULL;
        } else {
            q.dark = s->shadow_dark;   /* kind 0xc0 (0x442a70) */
            q.once = s->once;
        }
        rec_poly(s, r, c, v, gf->corners, &q, 0);
    }
}

/* 0x424b90: an object's shadow record (type 11 for list B, 3 for list A) when its sphere is in view (radius x 1.1)
 * and its middle less than 50 deep, by z - r; 0x4a3c20's light (0x43b050) and parts. The record is filed even when
 * no part has a shadow: a type 11 leaves its ranges all the same */
static void shadow_record(scene *s, const swr_target *t, const swr_camera *c, int o, int type)
{
    float bc[3], br, w[3];
    if (scene_object_bounds(s, o, bc, &br)) return;
    xf_point(&s->obj[o].at, bc, w);
    float d[3] = { w[0] - c->pos[0], w[1] - c->pos[1], w[2] - c->pos[2] };
    float e[3] = { dot3(d, c->right), dot3(d, c->up), dot3(d, c->fwd) };
    if (!sphere_seen(c, t, s->far, e, br * 1.1f) || !(e[2] < 50.0f)) return;   /* cmp eax, 0x42480000; jge */
    int r = rec_begin(s);
    if (r < 0) return;
    float l[3];
    shadow_light(l, s->day, s->light, s->strength, &s->lights, s->msn, w);
    int heli = s->obj[o].cls == 9;   /* 0x4a3c20: the class-9 path, 0x4a3a80 */
    /* detail: the record's +0x30 - 3 with Shadow Detail Low (0x5e14d6 = 1), else the object's own level */
    int det = s->opt[6] == 1 ? 3 : s->obj[o].det & 3;
    for (int i = s->obj[o].first; i < s->obj[o].first + s->obj[o].count; i++) {
        inst at = s->in[i];
        at.geo = s->in[i].dgeo[det];
        if (is_pad(&at)) continue;   /* glitch: a ground pad is not in the object's tree that 0x4a3c20 walks */
        shadow_part(s, r, c, &at, l, heli);
    }
    /* the headlight mask is a child of the car (0x4857d0 -> 0x493c90): shown only while the lights are on */
    for (int k = 0; k < s->nmask; k++)
        if (s->mask[k].obj == o && s->mask[k].on) shadow_part(s, r, c, &s->mask[k].in, l, heli);
    if (bucket_add_sphere(s->bk, type, e[2] - br, e[0], e[2], br, r)) rec_drop(s, r);
}

void scene_object_class(scene *s, int id, int cls)
{
    if (id >= 0 && id < s->nobj) s->obj[id].cls = cls;
    /* fidrender: 0x494316 - an OBJ of class 80, 82 or 83 is drawn as its first part on the ground list (is_pad) */
    if (id >= 0 && id < s->nobj && s->obj[id].count > 0 && (cls == 80 || cls == 82 || cls == 83)) s->in[s->obj[id].first].ground_obj = 1;
}

/* 0x424b90 -> 0x4919e0: a car's headlight mask (type 10) by the car's key - the mask's own nearest depth when its
 * middle is not beyond that key */
static void mask_record(scene *s, const swr_camera *c, const light_mask *k, float car_key)
{
    float z = depth_of(c, k->in.centre), key = z > car_key ? car_key : z - k->in.radius;
    int r = rec_begin(s);
    if (r < 0) return;
    s->mask_mode = 1;   /* fidrender: 0x48cd80's faces */
    model_faces(s, r, c, &k->in);
    s->mask_mode = 0;
    /* painted over whatever its bucket finds there (0x48cd80 -> 0x43d730, no depth buffer): what is nearer comes later */
    for (int i = s->br[r].first; i < s->br[r].first + s->br[r].count; i++) s->bp[i].p.over = 1;
    sphere_add(s, c, r, BUCKET_MASK, k->in.centre, k->in.radius, &key);
}

void scene_draw(scene *s, swr_target *t, const swr_camera *c, float radius)
{
    float lowest = 0;
    if (radius > s->far) radius = s->far;   /* detail: nothing beyond the camera's far distance (0x403360, Visibility Range) */
    /* 0x407550: the terrain (0x48e8d0), the roads (0x491180), the objects and the headlight masks (0x424b90) and the
     * effects and smoke go into the depth buckets (0x48db50); the sky, its band and the sun are drawn at once, and
     * 0x48d820 paints the buckets far to near over them. With no terrain the range is 0x48e8d0's: -300 .. 900 */
    if (!s->bk && !(s->bk = bucket_new())) return;
    swr_batch_begin(t);   /* perf: the drawing kept and done at the end, in parts (swr.h) */
    s->cull_ay = c->focal * (float)t->w / (float)(t->h > 0 ? t->h : 1);
    s->nbp = s->nbv = s->nbr = 0;
    s->collect = 1;
    s->bmax = -1e30f;
    bucket_range(s->bk, s->objects_only ? -10.0f : -300.0f, s->objects_only ? 500.0f : 900.0f);   /* cockpit: 0x47144b */
    if (s->msn && s->msn->ter && !s->objects_only) draw_terrain(s, t, c, radius, &lowest);
    if (s->bmax > -1e29f) bucket_range(s->bk, -300.0f, s->bmax + 300.0f);   /* 0x492090: the deepest vertex + 300 */
    if (s->msn && s->msn->nroad && !s->objects_only) draw_roads(s, t, c, radius);
    if (!s->objects_only) draw_pads(s, c, radius);   /* glitch: 0x491180 ends with 0x491650 (a road pass: not in the mirror's objects-only mode) */
    if (!s->day) light_frame(&s->lights, c, t->w, t->h, s->far);   /* 0x43a4d0 */
    /* detail: each object's level for this frame (0x424b90, before its shadows and its record) */
    for (int o = 0; o < s->nobj; o++) {
        float bc[3], br, w[3];
        s->obj[o].det = 0;
        if (scene_object_bounds(s, o, bc, &br)) continue;
        xf_point(&s->obj[o].at, bc, w);
        s->obj[o].det = object_detail(s, t, c, o, w, br);
    }
    /* the shadows (option 0x5e14d6 on, shadow.h): 0x407550 -> 0x439390 clears the bitmap; 0x424b90 files list B's
     * shadows (type 11), then list A's (type 3: 0x42e640's classes 1, 7, 9), before the objects themselves */
    size_t px = (size_t)t->w * (size_t)t->h;
    if (px > s->caponce) {
        uint8_t *q = realloc(s->once, px);
        if (q) { s->once = q; s->caponce = px; }
    }
    if (s->once && px <= s->caponce && s->opt[6] && !s->objects_only && !s->side_view) {   /* detail: 0x407550 / 0x424b90 only with 0x5e14d6 on */
        memset(s->once, 0, px);
        for (int pass = 0; pass < 2; pass++)
            for (int o = 0; o < s->nobj; o++) {
                int cls = s->obj[o].cls, vehicle = s->obj[o].count > 0 && s->in[s->obj[o].first].vtf;
                int a = cls ? cls == 1 || cls == 7 || cls == 9 : vehicle;
                if (a != pass || o == s->hidden) continue;
                shadow_record(s, t, c, o, a ? SHADOW_VEHICLE : SHADOW_STRUCTURE);
            }
    }
    /* fidrender: 0x424b90 (0x424fd7): a group's fixed entity that 0x43d180 does not see (radius x 1.1) loses its group */
    for (int o = 0; o < s->nobj; o++) {
        int mem[1];
        float bc[3], br, w[3];
        if (o == s->hidden || !bucket_link_members(s->bk, o, mem, 1)) continue;
        if (scene_object_bounds(s, o, bc, &br)) { bucket_link_off(s->bk, o); continue; }
        xf_point(&s->obj[o].at, bc, w);
        float d[3] = { w[0] - c->pos[0], w[1] - c->pos[1], w[2] - c->pos[2] };
        float e[3] = { dot3(d, c->right), dot3(d, c->up), dot3(d, c->fwd) };
        if (!sphere_seen(c, t, s->far, e, br * 1.1f)) bucket_link_off(s->bk, o);
    }
    /* the world list: the structures (and the rest that are not vehicles, 0x42e640) first, then the cockpit's own
     * car's mask (key -5), then the vehicles, then their masks (0x42e570 - by night only, 0x43a090) */
    if (grow((void **)&s->okey, &s->capokey, s->nobj + 1, sizeof *s->okey)) { s->collect = 0; swr_batch_end(); return; }
    if (!grow((void **)&s->orec, &s->caporec, s->nobj + 1, sizeof *s->orec))
        for (int o = 0; o < s->nobj; o++) s->orec[o] = -1;
    for (int pass = 0; pass < 2; pass++) {
        for (int o = 0; o < s->nobj; o++) {
            int vehicle = s->obj[o].count > 0 && s->in[s->obj[o].first].vtf;
            if (vehicle != pass) continue;
            s->okey[o] = 1e30f;
            if (o == s->hidden) continue;                                /* dash.c: the player's car in the cockpit */
            float key;
            if (object_record(s, c, o, radius, &key) >= 0) s->okey[o] = key;   /* fidrender: 1, a linked mover, too */
        }
        for (int k = 0; !pass && !s->side_view && k < s->nmask; k++)
            if (s->mask[k].on && s->mask[k].obj == s->hidden && !mask_culled(&s->mask[k].in, c, radius))
                mask_record(s, c, &s->mask[k], -5.0f);
    }
    for (int k = 0; !s->side_view && k < s->nmask; k++)
        if (s->mask[k].on && s->mask[k].obj != s->hidden && s->okey[s->mask[k].obj] < 1e29f && !mask_culled(&s->mask[k].in, c, radius))
            mask_record(s, c, &s->mask[k], s->okey[s->mask[k].obj]);
    /* detail: the ground scatter (0x42edc0, type 4) with Terrain Detail on (0x5e14d2) */
    if (s->scat && s->opt[2] && !s->objects_only && !s->side_view) scatter_draw(s->scat, s, t, c);
    /* fx.c: the effects (scene_draw_effect, type 7), the flying pieces (scene_draw_model, type 6) and the smoke
     * (scene_draw_smoke, type 9) */
    if (s->overlay) s->overlay(s->overlay_ctx, t, c, radius);
    s->collect = 0;
    if (s->msn && !s->objects_only) {
        /* detail: 0x407b40's way 2 with the clouds on (0x5e14d1); way 1 without them - or without the sky texture
         * (0x407a10 loads it only with the option on) */
        if (s->opt[1] && s->sky) {
            draw_sky(s, t, c);
            draw_band(s, t, c, lowest, 130.0f);
            draw_sun(s, t, c);
        } else {
            draw_sky_flat(s, t, c);
            draw_band(s, t, c, lowest, 80.0f);
        }
    }
    s->pt = t;
    s->pc = c;
    swr_clear_layer(t);
    swr_painter(1);
    bucket_paint(s->bk, paint_rec, s);
    swr_painter(0);
    swr_batch_end();
    s->nbp = s->nbv = s->nbr = 0;
}

void scene_draw_objects(scene *s, swr_target *t, const swr_camera *c, float radius)
{
    s->objects_only = 1;    /* cockpit */
    scene_draw(s, t, c, radius);
    s->objects_only = 0;
}

/* fidrender: the views 0x471390 (the mirror) and 0x4210b0 (the radar camera) draw - their objects through 0x424550,
 * not 0x424b90: no shadows (types 3, 11), no headlight masks (0x4919e0); and no ground scatter (0x42edc0) */
void scene_draw_side(scene *s, swr_target *t, const swr_camera *c, float radius, int objects_only)
{
    s->side_view = 1;
    s->objects_only = objects_only;
    scene_draw(s, t, c, radius);
    s->objects_only = 0;
    s->side_view = 0;
}

/* ---- fidrender: the bucket links (0x48d530 from the broad phase 0x469db0; bucket.h) ---- */

void scene_links_clear(scene *s)
{
    if (!s->bk && !(s->bk = bucket_new())) return;
    bucket_links_clear(s->bk);
}

void scene_link(scene *s, int fixed, int mover)
{
    if (fixed < 0 || fixed >= s->nobj || mover < 0 || mover >= s->nobj) return;
    if (!s->bk && !(s->bk = bucket_new())) return;
    /* 0x48d530: not when either is the cockpit's own car (0x42e620) in a cockpit view (0x4a847c) - the object dash.c
     * leaves out of the picture */
    if (s->hidden >= 0 && (fixed == s->hidden || mover == s->hidden)) return;
    bucket_link(s->bk, fixed, mover);
}

/* ---- light.c's hooks ---- */

int scene_night(const scene *s) { return s->day != 1; }

void scene_vehicle_lights(scene *s, int id, int head, int brake)
{
    if (id < 0 || id >= s->nobj) return;
    for (int i = s->obj[id].first; i < s->obj[id].first + s->obj[id].count; i++) {
        if (s->in[i].light_cls == 71) s->in[i].hidden = !head;
        if (s->in[i].light_cls == 72) s->in[i].hidden = !brake;
    }
    for (int k = 0; k < s->nmask; k++)
        if (s->mask[k].obj == id) s->mask[k].on = head;
}

void scene_lights_clear(scene *s) { light_init(&s->lights, s->day); }

void scene_light_point(scene *s, const float pos[3], float range)
{
    light_add(&s->lights, 0, range, 0, NULL, pos);
}

/* ---- fx.c's hooks ---- */

void scene_set_overlay(scene *s, scene_overlay_fn fn, void *ctx)
{
    s->overlay = fn;
    s->overlay_ctx = ctx;
}

const geo_model *scene_model(scene *s, const char *name) { return get_geo(s, name); }
const uint8_t *scene_palette(const scene *s) { return s->pal; }

int scene_draw_effect(scene *s, swr_target *t, const swr_camera *c, const char *model, const float r[3], const float u[3],
                      const float f[3], const float p[3], const char *from, const char *to)
{
    inst in;
    memset(&in, 0, sizeof in);
    in.geo = get_geo(s, model);
    if (!in.geo) return -1;
    in.fcol = get_fcol(s, model, in.geo);
    in.m = xf_from(r, u, f, p);
    in.part = -1;
    int rec = s->collect ? rec_begin(s) : -1;
    if (s->collect && rec < 0) return -1;
    if (rec >= 0) s->cur = rec;
    s->swap_from = from;
    s->swap_to = to;
    draw_model(s, t, c, &in);
    s->swap_from = s->swap_to = NULL;
    if (rec >= 0) {
        /* in scene_draw: an effect is an entity of the effects list facing the eye (class 0x34, flag 0x40), a record
         * of type 7 by its sphere's nearest depth (0x424b90) */
        inst_bounds(&in);
        sphere_add(s, c, rec, BUCKET_FACING, in.centre, in.radius, NULL);
    }
    return 0;
}

/* fidrender: an effect of the effects list (class 0x34, entity flag 0x40) as the bucket drawer of type 7 draws it,
 * 0x48cef0: the model of level 0 (0x47dc70(entity, 0)) turned to face the camera (0x58c4a0, the caller's rows), every
 * corner at shade 0.9 (not lit), each face painted at once in the model's face order (+0x14, then +0x30: no tree) */
int scene_draw_facing(scene *s, swr_target *t, const swr_camera *c, const char *model, const float r[3], const float u[3],
                      const float f[3], const float p[3], const char *from, const char *to)
{
    s->facing = 1;
    int got = scene_draw_effect(s, t, c, model, r, u, f, p, from, to);
    s->facing = 0;
    return got;
}

/* fidrender: 0x435be0 (the 3D dashboard): every model scene_draw_model draws between scene_tree_begin and
 * scene_tree_end (outside scene_draw) goes into one face tree (0x550a50 cleared once), painted at the end in the
 * tree's order over whatever is there - no depth test */
void scene_tree_begin(scene *s)
{
    if (s->collect || s->one_rec >= 0) return;
    s->nbp = s->nbv = s->nbr = 0;
    s->one_rec = rec_begin(s);
}

void scene_tree_end(scene *s, swr_target *t, const swr_camera *c)
{
    int r = s->one_rec;
    s->one_rec = -1;
    if (r < 0) return;
    s->br[r].tree = 1;
    s->pt = t;
    s->pc = c;
    swr_painter(1);
    paint_rec(s, r, BUCKET_WORLD);
    swr_painter(0);
    rec_drop(s, r);
}

/* fidrender: a model under object id (a muzzle flash, an entity under the gun's muzzle, 0x493300): in scene_draw its
 * faces go into the face tree of the record the object's faces went into (0x4356f0 walks the object's children);
 * with no such record nothing is drawn; outside scene_draw it is drawn as scene_draw_effect draws */
int scene_draw_attached(scene *s, swr_target *t, const swr_camera *c, int id, const char *model, const float r[3],
                        const float u[3], const float f[3], const float p[3], const char *from, const char *to)
{
    if (!s->collect) return scene_draw_effect(s, t, c, model, r, u, f, p, from, to);
    if (id < 0 || id >= s->nobj || !s->orec || s->orec[id] < 0 || s->orec[id] >= s->nbr) return -1;
    inst in;
    memset(&in, 0, sizeof in);
    in.geo = get_geo(s, model);
    if (!in.geo) return -1;
    in.fcol = get_fcol(s, model, in.geo);
    in.m = xf_from(r, u, f, p);
    in.part = -1;
    int rec = rec_begin(s);
    if (rec < 0) return -1;
    s->cur = rec;
    s->swap_from = from;
    s->swap_to = to;
    draw_model(s, t, c, &in);
    s->swap_from = s->swap_to = NULL;
    int at = s->orec[id];
    while (s->br[at].extra >= 0) at = s->br[at].extra;
    s->br[at].extra = rec;
    return 0;
}

/* fidrender: a polygon of a bucket drawer of its own (the flame streams' 0x46d3d0, type 8): in scene_draw a record keyed
 * by its nearest corner's depth (0x46dda2's loop over the view-space z), else painted at once */
void scene_draw_poly(scene *s, swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p, int type)
{
    if (!s->collect) { swr_poly_paint(t, c, v, n, p); return; }
    if (n < 3 || n > 16) return;
    float x[16], z[16], key = 1e30f;
    for (int k = 0; k < n; k++) {
        float d[3] = { v[k].p[0] - c->pos[0], v[k].p[1] - c->pos[1], v[k].p[2] - c->pos[2] };
        x[k] = dot3(d, c->right);
        z[k] = dot3(d, c->fwd);
        if (z[k] < key) key = z[k];
    }
    int r = rec_begin(s);
    if (r < 0) return;
    rec_poly(s, r, c, v, n, p, 0);
    if (bucket_add_poly(s->bk, type, key, x, z, n, r)) rec_drop(s, r);
}

/* ---- wreck.c's hooks: a part's model state (0x47db20) and its box from the model (0x46b5a0) ---- */

int scene_part_model(scene *s, int id, int k, const char *name)
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count) return -1;
    inst *in = &s->in[s->obj[id].first + k];
    geo_model *g = name && name[0] && strcmp(name, "null") ? get_geo(s, name) : NULL;
    in->geo = g;
    in->fcol = g ? get_fcol(s, name, g) : NULL;
    inst_bounds(in);
    inst_state(s, in, name);   /* detail */
    return 0;
}

/* debris.c: a car part's model state (0x47db20), and its texture swaps */
int scene_part_state(scene *s, int id, int k, const char *name)
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count) return -1;
    inst *in = &s->in[s->obj[id].first + k];
    geo_model *g = name && name[0] && strcmp(name, "null") ? get_geo(s, name) : NULL;
    in->geo = g;
    in->fcol = g ? get_fcol(s, name, g) : NULL;
    inst_bounds(in);
    inst_state(s, in, name);   /* detail */
    return 0;
}

int scene_part_swap(scene *s, int id, int k, const char *from, const char *to)
{
    if (id < 0 || id >= s->nobj || k < 0 || k >= s->obj[id].count || !from) return -1;
    inst *in = &s->in[s->obj[id].first + k];
    int q = 0;
    while (q < in->nswap && strcmp(in->swap[q].from, from)) q++;
    if (!to || !to[0]) {
        if (q < in->nswap) in->swap[q] = in->swap[--in->nswap];
        return 0;
    }
    if (q == in->nswap) {
        if (in->nswap >= (uint8_t)(sizeof in->swap / sizeof in->swap[0])) return -1;
        in->nswap++;
    }
    snprintf(in->swap[q].from, sizeof in->swap[q].from, "%s", from);
    snprintf(in->swap[q].to, sizeof in->swap[q].to, "%s", to);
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

/* ---- dash.c's hooks: the cockpit's own car left out (0x424550), and a model drawn on its own (0x435be0) ---- */

void scene_hide(scene *s, int id, int hidden)
{
    if (hidden && id >= 0 && id < s->nobj) s->hidden = id;
    else if (!hidden && s->hidden == id) s->hidden = -1;
}

int scene_hidden_object(const scene *s) { return s->hidden; }

void scene_remove(scene *s, int id)
{
    if (id < 0 || id >= s->nobj) return;
    for (int k = 0; k < s->nmask; k++) if (s->mask[k].obj == id) s->mask[k].on = 0;
    s->obj[id].count = 0;
}

int scene_draw_model(scene *s, swr_target *t, const swr_camera *c, int id, const char *model, const float right[3], const float up[3],
                     const float fwd[3], const float pos[3], tex_image *(*hook)(void *ctx, const char *name), void *ctx)
{
    geo_model *g = model && model[0] && strcmp(model, "null") ? get_geo(s, model) : NULL;
    if (!g) return -1;
    inst in;
    memset(&in, 0, sizeof in);
    in.geo = g;
    in.fcol = get_fcol(s, model, g);
    in.m = xf_from(right, up, fwd, pos);
    in.part = -1;
    if (id >= 0 && id < s->nobj && s->obj[id].count > 0) in.vtf = s->in[s->obj[id].first].vtf;   /* the object's paint */
    if (s->one_rec >= 0 && !s->collect) {   /* fidrender: into scene_tree_begin's record */
        tex_hook = hook;
        tex_hook_ctx = ctx;
        model_faces(s, s->one_rec, c, &in);
        tex_hook = NULL;
        tex_hook_ctx = NULL;
        return g->nface;
    }
    int rec = s->collect ? rec_begin(s) : -1;
    if (s->collect && rec < 0) return -1;
    if (rec >= 0) s->cur = rec;
    tex_hook = hook;
    tex_hook_ctx = ctx;
    draw_model(s, t, c, &in);
    tex_hook = NULL;
    tex_hook_ctx = NULL;
    if (rec >= 0) {
        /* in scene_draw (debris.c's flying pieces): a world object, type 6, by its sphere's nearest depth, painted
         * through the face tree (0x4356f0) */
        s->br[rec].tree = 1;
        inst_bounds(&in);
        sphere_add(s, c, rec, BUCKET_WORLD, in.centre, in.radius, NULL);
    }
    return g->nface;
}

/* fx.c: a smoke particle (0x46e650) - in scene_draw a record of type 9 keyed by its depth, its corners' x the picture's
 * (as the original stores them); outside it drawn at once */
void scene_draw_smoke(scene *s, swr_target *t, float x0, float y0, float x1, float y1, float iz, const tex_image *tex,
                      const uint8_t *pal, const uint8_t *tbl)
{
    if (!s->collect) { swr_sprite_tbl(t, x0, y0, x1, y1, iz, tex, pal, tbl); return; }
    if (!(iz > 0)) return;
    int r = rec_begin(s);
    bk_prim *q = rec_prim(s, r);
    if (!q) { if (r >= 0) rec_drop(s, r); return; }
    q->sprite = 1;
    q->x0 = x0; q->y0 = y0; q->x1 = x1; q->y1 = y1; q->iz = iz;
    q->tex = tex; q->pal = pal; q->tbl = tbl;
    float x[4] = { x0, x1, x1, x0 }, z[4];
    for (int k = 0; k < 4; k++) z[k] = 1.0f / iz;
    if (bucket_add_poly(s->bk, BUCKET_SMOKE, 1.0f / iz, x, z, 4, r)) rec_drop(s, r);
}

/* detail: 0x42edc0's model (scatter.h) - P's depth not over 120 (`jg` on the float's bits: a negative depth passes) and
 * a sphere of radius 2 in view (0x43d180); the vertices through the model's rows, the shades 0x43aa90 gives each
 * vertex normal, and every face filed alone as a type-4 polygon by its deepest corner: its corner k takes the k-th
 * shade (0x42f1f7 walks the shade array with the corner, not by the corner's normal), its kind 0x4d6078[flag 0 x 8 +
 * flag 1] (masked by the entity's +0x14, -1 from 0x41f320), its texture 0x47c320's or its colour (+8) */
int scene_draw_scatter(scene *s, swr_target *t, const swr_camera *c, const char *model, const float r[3], const float u[3],
                       const float f[3], const float p[3])
{
    if (!s->collect) return -1;
    geo_model *g = get_geo(s, model);
    if (!g) return -1;
    float d[3] = { p[0] - c->pos[0], p[1] - c->pos[1], p[2] - c->pos[2] };
    float e[3] = { dot3(d, c->right), dot3(d, c->up), dot3(d, c->fwd) };
    if (e[2] > 120.0f || !sphere_seen(c, t, s->far, e, 2.0f / 1.1f)) return -1;   /* sphere_seen takes the radius x 1.1 */
    const uint8_t *fcol = get_fcol(s, model, g);
    xf m = xf_from(r, u, f, p);
    if (!s->day) light_pick(&s->lights, p);
    for (int fi = 0; fi < g->nface; fi++) {
        const geo_face *gf = &g->face[fi];
        if (gf->corners > 16 || gf->corners < 3) continue;
        swr_vertex v[16];
        float x[16], z[16], key = -1e30f;
        for (int k = 0; k < gf->corners; k++) {
            xf_point(&m, g->pos + gf->corner[k].vertex * 3, v[k].p);
            v[k].u = gf->corner[k].u;
            v[k].v = gf->corner[k].v;
            /* the k-th shade: vertex normal k at vertex k (0x43aa90 lights the model's normals in order) */
            float n[3] = { 0, 0, 0 }, vk[3];
            int kk = k < g->nvert ? k : g->nvert - 1;
            xf_point(&m, g->pos + kk * 3, vk);
            xf_dir(&m, g->nrm + kk * 3, n);
            v[k].i = model_shade(s, vk, n, depth_of(c, vk));
            float dd[3] = { v[k].p[0] - c->pos[0], v[k].p[1] - c->pos[1], v[k].p[2] - c->pos[2] };
            x[k] = dot3(dd, c->right);
            z[k] = dot3(dd, c->fwd);
            if (z[k] > key) key = z[k];
        }
        /* as model_faces: the kind by the first two flag bytes; a texture that does not load: untextured */
        const char *tn = gf->texture;
        tex_image *tex = tn[0] && !(tn[0] == 'v' && tn[2] == ' ') ? get_tex(s, tn) : NULL;
        int f0 = gf->flags[0], f1 = gf->flags[1];
        swr_paint q = { .tex = tex, .pal = s->pal, .colour = fcol ? fcol[fi] : 0, .key = tex && (f1 & 4) ? 255 : -1,
                        .edge = tex && !(f1 & 2), .gouraud = f0 != 4 };
        q.lum = s->have_lum && !(tex && f0 == 4) ? s->lum : NULL;
        int rr = rec_begin(s);
        if (rr < 0) return -1;
        rec_poly(s, rr, c, v, gf->corners, &q, 0);
        if (bucket_add_poly(s->bk, 4, key, x, z, gf->corners, rr)) rec_drop(s, rr);   /* bucket.h type 4: 0x42edc0 */
    }
    return 0;
}

/* detail: Monitor Brightness (0x5e14dc). 0x43c1e0 (from 0x401290) fills 0x5ada50 + 256 x level, levels 1 .. 10, with
 * ftol(255 x (j / 255) ^ (1 / g)) for g = 0.8, 0.9, 1.0, 1.2, 1.4, 1.6, 1.8, 2.0, 2.2, 2.5; 0x43c170 / 0x43c2d0 put
 * every palette colour handed to the display through the level's row (0 or over 10: level 3) */
void scene_brightness(int level, uint8_t lut[256])
{
    static const double gam[10] = { 0.8, 0.9, 1.0, 1.2, 1.4, 1.6, 1.8, 2.0, 2.2, 2.5 };
    if (level < 1 || level > 10) level = 3;
    for (int j = 0; j < 256; j++) lut[j] = (uint8_t)(int)(pow(j * 0.00392156862745098, 1.0 / gam[level - 1]) * 255.0);
}
