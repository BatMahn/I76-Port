/*
 * fx.c - the .XDF effects: explosions, fire, hits (fx.h says what is rebuilt; docs/DECOMP.md "Effects" has the
 * addresses, ASSUMPTIONS.md what is not traced).
 */
#include "fx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "debris.h"
#include "flame.h"
#include "defs.h"
#include "game.h"
#include "proj.h"

#define FX_INTERVAL 0.1f            /* 0x4540d0 -> 0x47eb50: 0x3dcccccd, a frame every 0.1 s */
#define FX_FILES    64
#define SMOKE_PARTS 256             /* 0x46dfb0: 0x100 particle records (0x48 bytes) */
#define SMOKE_EMIT  128             /* ... and 0x80 emitters (0x24 bytes) */
#define SMOKE_LIFE  20              /* 0x46e360: drawn while +4 (frames) < 0x14 */
#define RAND_SCALE  3.05185e-05f    /* 0x4a6594: 1 / 32767 */

typedef struct {
    char   key[9];                  /* the table's +0 / +4: the first XGEO model's name (0x493400) */
    char   file[16];                /* the .XDF that brought it */
    int    frames;                  /* +0x10: XDFC +0 */
    float  time, damage, radius;    /* +0xc, +0x14, +0x18: XDFC +0x18, +0x1c, +0x20 */
    char   tex[14];                 /* 0x482ea0: the model's first face texture that has a .TMT ("" none) */
    int    ntex;
    char (*names)[9];               /* that TMT's frames (0x47ca60) */
} fx_def;

typedef struct { char file[16]; char key[9]; } fx_file;   /* what 0x493210 returned for a file ("" no model) */

typedef struct {
    int    def;
    float  pos[3];                  /* the entity's +0x40 .. +0x50 */
    double next;                    /* 0x47eb50's record +0: the next frame's time */
    int    frame;                   /* +0xc */
} fx_live;

/* 0x46e170's emitter: +0 the level (0x46e2b0), +4 puffs a frame, +8 the car, +0x10 the offset in the car */
typedef struct { int ent, level, count; float off[3]; } smoke_emitter;
/* 0x46e830's particle: +0 level, +4 age (frames), +8 / +0xc a speed that goes toward 0.75 of the car's, +0x10 the
 * velocity, +0x1c the car's direction of travel, +0x28 the position; and what the frame drew (0x46e650 before the move) */
typedef struct {
    int      used, level, age;
    unsigned seq;
    float    s, s_to, vel[3], dir[3];
    double   pos[3];
    int      drawn, dlevel, dage;
    float    dpos[3];
} smoke_part;

struct fx_sys {
    fx_def  *def;
    int      ndef;
    fx_file  file[FX_FILES];
    int      nfile;
    fx_live *live;
    int      nlive, cap;
    fx_stats st;
    /* car smoke (0x42d230, 0x46e170 .. 0x46e830) */
    smoke_emitter em[SMOKE_EMIT];   /* oldest first; 0x46e360 walks the newest first */
    int      nem;
    smoke_part part[SMOKE_PARTS];
    unsigned seq;
    float    jitter[256];           /* 0x5e0f90 (0x451510) */
    int      jit;                   /* 0x4db280 */
    uint32_t seed;                  /* rand() (0x496200) */
    tex_image *smoke_tex[36];       /* 0x577258 */
    int      smoke_ok;              /* 0x4dd080 */
    uint8_t  tbl[65536];
    int      have_tbl;
    float   *smoke_z;               /* by entity: the class-67 part's box +0x9c (0x42d230 reads [car + 0x410] + 0x9c) */
    int     *smoke_z_known;
};

static void lower(char *d, const char *s, size_t n)
{
    size_t i = 0;
    for (; i + 1 < n && s[i]; i++) d[i] = (char)(s[i] >= 'A' && s[i] <= 'Z' ? s[i] + 32 : s[i]);
    d[i] = 0;
}

static int find_key(const fx_sys *f, const char *key)
{
    for (int i = 0; i < f->ndef; i++)
        if (!strcmp(f->def[i].key, key)) return i;
    return -1;
}

/* 0x482ea0 / 0x47d2d0: the first face whose texture has a .TMT, and that TMT's names (0x47c970 -> 0x47ca60) */
static void def_frames(game *g, fx_def *d)
{
    const geo_model *m = scene_model(g->scn, d->key);
    for (int k = 0; m && k < m->nface; k++) {
        char file[24];
        size_t len = 0;
        if (!m->face[k].texture[0]) continue;
        snprintf(file, sizeof file, "%s.tmt", m->face[k].texture);
        uint8_t *t = i76fs_read(g->fs, file, &len);
        if (!t) continue;
        int n = tex_tmt(t, len, NULL, 0);
        if (n > 0 && (d->names = calloc((size_t)n, sizeof *d->names)) != NULL) {
            tex_tmt(t, len, d->names, n);
            d->ntex = n;
            snprintf(d->tex, sizeof d->tex, "%s", m->face[k].texture);
        }
        free(t);
        if (d->ntex) return;
    }
}

/* 0x493210 without a parent: the file's XDFC and first XGEO name; 0x453f50 puts it in the table unless its key is
 * there already. Returns the key ("" if the file has no model or does not load) */
static const char *load_file(game *g, fx_sys *f, const char *xdf)
{
    char name[16];
    lower(name, xdf, sizeof name);
    for (int i = 0; i < f->nfile; i++)
        if (!strcmp(f->file[i].file, name)) return f->file[i].key;
    if (f->nfile >= FX_FILES) return "";
    fx_file *ff = &f->file[f->nfile++];
    memset(ff, 0, sizeof *ff);
    snprintf(ff->file, sizeof ff->file, "%s", name);
    char path[24];
    size_t len = 0;
    snprintf(path, sizeof path, "%s%s", name, strchr(name, '.') ? "" : ".xdf");
    uint8_t *d = i76fs_read(g->fs, path, &len);
    if (!d) return ff->key;
    bwd2_chunk ch[8];
    int nc = bwd2_chunks(d, len, ch, 8);
    if (nc > 8) nc = 8;
    const bwd2_chunk *c = nc > 0 ? bwd2_find(ch, nc, "XDFC", 0) : NULL;
    const bwd2_chunk *x = nc > 0 ? bwd2_find(ch, nc, "XGEO", 0) : NULL;
    if (c && c->size >= 0x28 && x && x->size >= 4 + 100 && bwd2_u32(x->data) > 0) {
        char key[9];
        bwd2_name(key, x->data + 4, 8);
        if (strcmp(key, "null")) {
            snprintf(ff->key, sizeof ff->key, "%s", key);
            if (find_key(f, key) < 0) {
                fx_def *nd = realloc(f->def, (size_t)(f->ndef + 1) * sizeof *nd);
                if (nd) {
                    f->def = nd;
                    fx_def *e = &f->def[f->ndef++];
                    memset(e, 0, sizeof *e);
                    snprintf(e->key, sizeof e->key, "%s", key);
                    snprintf(e->file, sizeof e->file, "%s", name);
                    e->frames = (int)bwd2_u32(c->data);
                    e->time = bwd2_f32(c->data + 0x18);
                    e->damage = bwd2_f32(c->data + 0x1c);
                    e->radius = bwd2_f32(c->data + 0x20);
                    def_frames(g, e);
                    f->st.defs = f->ndef;
                }
            }
        }
    }
    free(d);
    return ff->key;
}

/* ---- drawing ---- */

static void smoke_draw_all(game *g, fx_sys *f, swr_target *t, const swr_camera *c);

/* fidrender: the flame streams' polygons into the depth buckets (0x46d3d0: type 8, keyed by the nearest corner) */
static void flame_sink(void *ctx, swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p)
{
    scene_draw_poly(ctx, t, c, v, n, p, 8);
}

static void flames(game *g, swr_target *t, const swr_camera *c)
{
    flame_set_sink(flame_sink, g->scn);
    proj_flame_draw(g, t, c);
    flame_set_sink(NULL, NULL);
}

static void draw(void *ctx, swr_target *t, const swr_camera *c, float radius)
{
    game *g = ctx;
    fx_sys *f = g->fx;
    if (!f) return;
    if (!f->nlive) { smoke_draw_all(g, f, t, c); flames(g, t, c); debris_draw(g, t, c, radius); return; }
    /* 0x407550 -> 0x58c4a0: the model turned about the vertical to face the camera (flag 0x40, 0x434a40) */
    float a = -c->fwd[0], b = -c->fwd[2], n2 = a * a + b * b;
    if (n2 < 1e-5f) { a = 0; b = -1; }
    else {
        float k = 1.0f / sqrtf(n2);
        a *= k;
        b *= k;
    }
    const float r[3] = { b, 0, -a }, u[3] = { 0, 1, 0 }, fw[3] = { a, 0, b };
    for (int i = 0; i < f->nlive; i++) {
        const fx_live *e = &f->live[i];
        const fx_def *d = &f->def[e->def];
        float dx = e->pos[0] - c->pos[0], dy = e->pos[1] - c->pos[1], dz = e->pos[2] - c->pos[2];
        if (dx * dx + dy * dy + dz * dz > (radius + 20.0f) * (radius + 20.0f)) continue;
        const char *to = NULL;
        char frame[9];
        if (d->ntex) {
            /* 0x47c200: the TMT's name for the frame (the original reads past the table for a frame beyond it; no
             * retail effect has more frames than its TMT) */
            lower(frame, d->names[e->frame < d->ntex ? e->frame : d->ntex - 1], sizeof frame);
            to = frame;
        }
        scene_draw_facing(g->scn, t, c, d->key, r, u, fw, e->pos, d->ntex ? d->tex : NULL, to);   /* fidrender: 0x48cef0 */
    }
    smoke_draw_all(g, f, t, c);
    flames(g, t, c);                               /* flame.c: the flame streams (fidrender: into the buckets) */
    debris_draw(g, t, c, radius);                  /* debris.c: flying pieces, muzzle flashes */
}

/* ---- car smoke ---- */

static int msrand(fx_sys *f)                     /* 0x496200: Microsoft's rand() */
{
    f->seed = f->seed * 214013u + 2531011u;
    return (int)((f->seed >> 16) & 0x7fff);
}

static float clamp1(float m) { return m > 1.0f ? 1.0f : m < -1.0f ? -1.0f : m; }

/* 0x451620: midpoint displacement between lo (value a) and hi (value b) */
static void jitter_split(fx_sys *f, int lo, float a, int hi, float b)
{
    for (;;) {
        int mid = (lo + hi) >> 1;
        float m = clamp1((a + b) * 0.5f + ((float)msrand(f) * 6.1037e-05f - 1.0f) * (float)(hi - lo) * 0.0195312f);
        f->jitter[mid] = m;
        if (lo == mid) return;
        jitter_split(f, lo, a, mid, m);
        lo = mid;
        a = m;
    }
}

/* 0x451510: 256 values by midpoint displacement over 0 .. 256 (both ends one random value), then each made the
 * difference from the one before it (the first from the last) */
static void jitter_table(fx_sys *f)
{
    float a = (float)msrand(f) * 6.1037e-05f - 1.0f;
    jitter_split(f, 0, a, 256, a);
    float prev = f->jitter[255];
    for (int i = 0; i < 256; i++) {
        float t = f->jitter[i];
        f->jitter[i] = t - prev;
        prev = t;
    }
}

/* 0x46dfb0: the 36 smoke pictures (xwp1 white, xsg1 grey, xbp1 black puffs, 4 frames in 3 rows each) */
static void smoke_load(game *g, fx_sys *f)
{
    static const char *set[3] = { "xwp1", "xsg1", "xbp1" };
    f->smoke_ok = 1;
    for (int i = 0; i < 36; i++) {
        char name[16];
        snprintf(name, sizeof name, "%s_%d%02d", set[i / 12], i % 12 / 4 + 1, i % 4 + 1);
        f->smoke_tex[i] = tex_load(g->fs, name);
        if (!f->smoke_tex[i]) f->smoke_ok = 0;        /* "Smoke animation not found" */
    }
    f->have_tbl = g->msn && !tex_table(g->fs, g->msn->tbl, f->tbl);
    /* 0x43c100(.., 0xff): the TBL's row 255 made the identity (0x5c0150's ramp): texel 255 leaves the pixel */
    for (int i = 0; f->have_tbl && i < 256; i++) f->tbl[255 << 8 | i] = (uint8_t)i;
}

/* the car's part of class 67 (0x485ac0 puts it at +0x410): the least z of its model's vertices, its box's +0x9c */
static float smoke_offset(game *g, fx_sys *f, int ent)
{
    if (ent < 0 || ent >= g->nent || !f->smoke_z) return 0;
    if (f->smoke_z_known[ent]) return f->smoke_z[ent];
    f->smoke_z_known[ent] = 1;
    char file[24];
    size_t len = 0, l2 = 0;
    vcf_def vcf;
    snprintf(file, sizeof file, "%s.vcf", g->ent[ent].def->name);
    uint8_t *d = i76fs_read(g->fs, file, &len), *d2 = NULL;
    if (d && !vcf_load(d, len, &vcf) && (d2 = i76fs_read(g->fs, vcf.vdf, &l2)) != NULL) {
        vdf_def vdf;
        if (!vdf_load(d2, l2, &vdf)) {
            for (int k = 0; k < vdf.geo.nparts; k++) {
                const def_part *p = &vdf.geo.part[k];
                const geo_model *m = p->cls == 67 ? scene_model(g->scn, p->name) : NULL;
                if (!m || !m->nvert) continue;
                float lo = 1e30f;
                for (int v = 0; v < m->nvert; v++)
                    if (m->pos[v * 3 + 2] < lo) lo = m->pos[v * 3 + 2];
                f->smoke_z[ent] = lo;
                break;
            }
            vdf_free(&vdf);
        }
    }
    free(d);
    free(d2);
    return f->smoke_z[ent];
}

static int find_emitter(const fx_sys *f, int ent)
{
    for (int i = f->nem - 1; i >= 0; i--)
        if (f->em[i].ent == ent) return i;
    return -1;
}

/* 0x46e220: the car's emitter goes */
static void smoke_stop(fx_sys *f, int ent)
{
    int i = find_emitter(f, ent);
    if (i < 0) return;
    memmove(&f->em[i], &f->em[i + 1], (size_t)(f->nem - i - 1) * sizeof f->em[0]);
    f->nem--;
}

/* 0x42d230: a car's health (0x40aae0 / 100, below 1) after damage: at 0.75 and over no smoke; under it level 0 (white)
 * above 0.6, 1 (grey) above 0.4, else 2 (black); the emitter (0x46e170) puts out two puffs a frame from (0, 0, the
 * 0x410 part's box +0x9c) in the car (0x46e270 sets the two again, 0x46e2b0 the level) */
static void smoke_health(game *g, fx_sys *f, int ent, float h)
{
    if (!f->smoke_ok) return;
    if (h >= 0.75f) { smoke_stop(f, ent); return; }
    int level = h > 0.6f ? 0 : h > 0.4f ? 1 : 2;
    int i = find_emitter(f, ent);
    if (i < 0) {
        if (f->nem >= SMOKE_EMIT) return;          /* 0x46e2e0: none free */
        smoke_emitter *e = &f->em[f->nem++];
        memset(e, 0, sizeof *e);
        e->ent = ent;
        e->off[2] = smoke_offset(g, f, ent);
        i = f->nem - 1;
    }
    f->em[i].count = 2;
    f->em[i].level = level;
}

/* 0x46e830: a particle from the free ones, else the oldest (0x46e910), at the head of the list */
static void smoke_spawn(game *g, fx_sys *f, int level, const double pos[3], int ent)
{
    smoke_part *p = NULL, *old = NULL;
    for (int i = 0; i < SMOKE_PARTS; i++) {
        if (!f->part[i].used) { p = &f->part[i]; break; }
        if (!old || f->part[i].seq < old->seq) old = &f->part[i];
    }
    if (!p) p = old;
    const dyn_car *c = &g->ent[ent].car;
    memset(p, 0, sizeof *p);
    p->used = 1;
    p->seq = ++f->seq;
    p->level = level;
    if (c->speed > 0.1f) {
        for (int k = 0; k < 3; k++) p->dir[k] = c->vel[k] * c->inv_speed;
        p->s = c->speed;
        p->s_to = c->speed * 0.75f;
    }
    p->vel[0] = c->vel[0];
    p->vel[1] = c->vel[1] + 1.2f;
    p->vel[2] = c->vel[2];
    memcpy(p->pos, pos, sizeof p->pos);
}

static int by_seq_desc(const void *a, const void *b)
{
    const smoke_part *x = *(smoke_part *const *)a, *y = *(smoke_part *const *)b;
    return x->seq < y->seq ? 1 : x->seq > y->seq ? -1 : 0;
}

/* 0x46e360 (in 0x407550, once a drawn frame, with the frame's time): the emitters, newest first, each puts out its
 * puffs; then every particle, newest first: past 20 frames it goes, else it is drawn (0x46e650) and moves */
static void smoke_tick(game *g, fx_sys *f, float dt)
{
    if (!f->smoke_ok) return;
    for (int i = f->nem - 1; i >= 0; i--) {
        smoke_emitter *e = &f->em[i];
        const game_entity *c = &g->ent[e->ent];
        for (int n = 0; n < e->count; n++) {
            float x = e->off[0], y = e->off[1] + 1.0f, z = e->off[2] - 1.0f;
            x += (float)msrand(f) * RAND_SCALE - 0.5f;
            z += (float)msrand(f) * RAND_SCALE - 0.5f;
            y += (float)msrand(f) * RAND_SCALE * 0.5f;
            double p[3];
            for (int k = 0; k < 3; k++) p[k] = (double)(c->right[k] * x + c->fwd[k] * z + c->up[k] * y) + (double)c->pos[k];
            smoke_spawn(g, f, e->level, p, e->ent);
        }
    }
    smoke_part *order[SMOKE_PARTS];
    int n = 0;
    for (int i = 0; i < SMOKE_PARTS; i++) {
        f->part[i].drawn = 0;
        if (f->part[i].used) order[n++] = &f->part[i];
    }
    qsort(order, (size_t)n, sizeof order[0], by_seq_desc);
    for (int i = 0; i < n; i++) {
        smoke_part *p = order[i];
        if (p->age >= SMOKE_LIFE) { p->used = 0; continue; }   /* 0x46e5f0 */
        p->drawn = 1;
        p->dlevel = p->level;
        p->dage = p->age;
        for (int k = 0; k < 3; k++) p->dpos[k] = (float)p->pos[k];
        for (int k = 0; k < 3; k++) p->pos[k] += (double)(p->vel[k] * dt);
        float s2 = dt * 2.0f, ns;
        if (s2 < 0 || s2 > 0.95f) ns = p->s_to;
        else {
            float d = p->s_to - p->s;
            ns = fabsf(d) < 0.005f ? p->s_to : dt * d * 2.0f + p->s;
        }
        float ds = ns - p->s;
        p->s = ns;
        f->jit = (f->jit + 1) & 255;
        float j = f->jitter[f->jit];
        for (int k = 0; k < 3; k++) p->vel[k] += p->dir[k] * ds + j;
        p->age++;
    }
}

typedef struct { float z; const smoke_part *p; } smoke_draw;
static int by_z_desc(const void *a, const void *b)
{
    float x = ((const smoke_draw *)a)->z, y = ((const smoke_draw *)b)->z;
    return x < y ? 1 : x > y ? -1 : 0;
}

/* 0x46e650: a puff within 60 of the eye (and past its near plane, 0.1) is a screen square 0.4 across each way from
 * its middle, textured by its level and age (0x4dd118: level x 20 + age % 20 -> frames 1 - 4 of the first row, the
 * second row three times, the third), kind 0x8c (through the TBL), in the depth buckets far to near */
static void smoke_draw_all(game *g, fx_sys *f, swr_target *t, const swr_camera *c)
{
    static const unsigned char frame[60] = {
        0, 1, 2, 3, 4, 5, 6, 7, 4, 5, 6, 7, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 16, 17, 18, 19,
        16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 28, 29, 30, 31, 28, 29, 30, 31, 32, 33, 34, 35 };
    if (!f->smoke_ok || !f->have_tbl) return;
    smoke_draw list[SMOKE_PARTS];
    int n = 0;
    for (int i = 0; i < SMOKE_PARTS; i++) {
        const smoke_part *p = &f->part[i];
        if (!p->used || !p->drawn) continue;
        float d[3] = { p->dpos[0] - c->pos[0], p->dpos[1] - c->pos[1], p->dpos[2] - c->pos[2] };
        float z = d[0] * c->fwd[0] + d[1] * c->fwd[1] + d[2] * c->fwd[2];
        if (z > 60.0f || !(z > 0.1f)) continue;
        list[n].z = z;
        list[n++].p = p;
    }
    qsort(list, (size_t)n, sizeof list[0], by_z_desc);
    const uint8_t *pal = scene_palette(g->scn);
    float half = (float)t->w * 0.5f;
    for (int i = 0; i < n; i++) {
        const smoke_part *p = list[i].p;
        float d[3] = { p->dpos[0] - c->pos[0], p->dpos[1] - c->pos[1], p->dpos[2] - c->pos[2] };
        float x = d[0] * c->right[0] + d[1] * c->right[1] + d[2] * c->right[2];
        float y = d[0] * c->up[0] + d[1] * c->up[1] + d[2] * c->up[2];
        float z = list[i].z, k = c->focal * half / z;
        float sx = half + x * k, sy = (float)t->h * 0.5f - y * k, w = 0.4f * k;
        int lv = p->dlevel < 0 ? 0 : p->dlevel > 2 ? 2 : p->dlevel;
        scene_draw_smoke(g->scn, t, sx - w, sy - w, sx + w, sy + w, 1.0f / z, f->smoke_tex[frame[lv * 20 + p->dage % 20]], pal, f->tbl);   /* type 9 */
    }
}

/* melee.c: the entity's slot holds a new car - its smoke emitter goes (0x46e220) */
void fx_car_reset(game *g, int ent)
{
    if (g->fx) smoke_stop(g->fx, ent);
}

void fx_car_damaged(game *g, int ent)
{
    fx_sys *f = g->fx;
    if (!f || ent < 0 || ent >= g->nent || !g->ent[ent].has_car) return;
    /* 0x429eb0 / 0x42a5d0: 0x40aae0 x 0.01, when under 1 */
    float h = (float)combat_health(g, ent) * 0.01f;
    if (h < 1.0f) smoke_health(g, f, ent, h);
}

/* ---- the system ---- */

fx_sys *fx_new(game *g)
{
    fx_sys *f = calloc(1, sizeof *f);
    if (!f) return NULL;
    g->fx = f;
    f->seed = 1;
    f->smoke_z = calloc((size_t)g->nent + 1, sizeof *f->smoke_z);
    f->smoke_z_known = calloc((size_t)g->nent + 1, sizeof *f->smoke_z_known);
    jitter_table(f);                               /* 0x451510 */
    smoke_load(g, f);                              /* 0x46dfb0 */
    /* 0x453ed0: the three stock effects, in this order */
    load_file(g, f, "xcarx1.xdf");
    load_file(g, f, "xbldx1.xdf");
    load_file(g, f, "xcars1.xdf");
    if (g->scn) scene_set_overlay(g->scn, draw, g);
    return f;
}

void fx_free(fx_sys *f)
{
    if (!f) return;
    for (int i = 0; i < f->ndef; i++) free(f->def[i].names);
    for (int i = 0; i < 36; i++) tex_free(f->smoke_tex[i]);
    free(f->smoke_z);
    free(f->smoke_z_known);
    free(f->def);
    free(f->live);
    free(f);
}

int fx_spawn_key(game *g, const char *key, const float pos[3])
{
    fx_sys *f = g->fx;
    if (!f || !key) return 0;
    char k[9];
    lower(k, key, sizeof k);
    int d = find_key(f, k);
    if (d < 0) return 0;                          /* 0x4540d0: no such effect, nothing */
    if (f->nlive == f->cap) {
        int cap = f->cap ? f->cap * 2 : 64;
        fx_live *nl = realloc(f->live, (size_t)cap * sizeof *nl);
        if (!nl) return 0;
        f->live = nl;
        f->cap = cap;
    }
    fx_live *e = &f->live[f->nlive++];
    e->def = d;
    memcpy(e->pos, pos, sizeof e->pos);
    e->frame = 0;
    e->next = g->time + FX_INTERVAL;              /* 0x47eb50: now (0x450f40) + 0.1 */
    f->st.started++;
    f->st.live = f->nlive;
    return 1;
}

int fx_spawn_xdf(game *g, const char *xdf, const float pos[3])
{
    fx_sys *f = g->fx;
    if (!f || !xdf || !xdf[0]) return 0;
    const char *key = load_file(g, f, xdf);
    return key[0] ? fx_spawn_key(g, key, pos) : 0;
}

void fx_tick(game *g, float dt)
{
    fx_sys *f = g->fx;
    if (!f) return;
    smoke_tick(g, f, dt);
    for (int i = 0; i < f->nlive;) {
        fx_live *e = &f->live[i];
        const int count = f->def[e->def].frames;
        int gone = 0;
        /* 0x47ec60, mode 2: while the time is past the next frame's, the next frame; past the last, 0x454510 */
        while (g->time > e->next) {
            e->next += FX_INTERVAL;
            if (count - 1 <= e->frame) { gone = 1; break; }
            e->frame++;
        }
        if (gone) {
            f->live[i] = f->live[--f->nlive];
            f->st.ended++;
            continue;
        }
        i++;
    }
    f->st.live = f->nlive;
}

/* 0x4540d0 with damage: the picture (proj.c calls back into fx_spawn_xdf) and 0x46a3e0; the damage record's attacker
 * is left 0 (0x4543a0) */
static void explode_key(game *g, const char *key, const float pos[3])
{
    fx_sys *f = g->fx;
    if (!f) return;
    int d = find_key(f, key);
    if (d < 0) return;
    proj_explode(g, f->def[d].file, -1, pos);
}

void fx_explode_key(game *g, const char *key, const float pos[3]) { explode_key(g, key, pos); }

void fx_car_wrecked(game *g, int ent)
{
    /* 0x42c580: the smoke stops (0x46e220), then 0x4540d0("x1_carx1", car, the car's position, car) */
    if (g->fx) smoke_stop(g->fx, ent);
    explode_key(g, "x1_carx1", g->ent[ent].pos);
}

/* ---- structures ---- */

typedef struct { float r[3], u[3], f[3], p[3]; } mat;

static void mat_point(const mat *m, const float v[3], float o[3])
{
    for (int i = 0; i < 3; i++) o[i] = m->p[i] + v[0] * m->r[i] + v[1] * m->u[i] + v[2] * m->f[i];
}
static void mat_dir(const mat *m, const float v[3], float o[3])
{
    for (int i = 0; i < 3; i++) o[i] = v[0] * m->r[i] + v[1] * m->u[i] + v[2] * m->f[i];
}

/* 0x42e6d0 / 0x42e780: part k's matrix in the world, through its parents (the object last) */
static mat part_world(const game *g, int ent, const def_parts *tab, int k, int depth)
{
    const game_entity *e = &g->ent[ent];
    const def_part *p = &tab->part[k];
    mat parent, m;
    int q = -1;
    if (depth < 32 && strcmp(p->parent, "world") && strcmp(p->parent, "null"))
        for (int i = 0; i < tab->nparts; i++)
            if (!strcmp(tab->part[i].name, p->parent)) { q = i; break; }
    if (q >= 0) parent = part_world(g, ent, tab, q, depth + 1);
    else {
        memcpy(parent.r, e->right, sizeof parent.r);
        memcpy(parent.u, e->up, sizeof parent.u);
        memcpy(parent.f, e->fwd, sizeof parent.f);
        memcpy(parent.p, e->pos, sizeof parent.p);
    }
    mat_dir(&parent, p->right, m.r);
    mat_dir(&parent, p->up, m.u);
    mat_dir(&parent, p->fwd, m.f);
    mat_point(&parent, p->pos, m.p);
    return m;
}

static int load_sdf(game *g, int ent, sdf_def *out)
{
    char file[24];
    size_t len = 0;
    snprintf(file, sizeof file, "%s.sdf", g->ent[ent].def->name);
    uint8_t *d = i76fs_read(g->fs, file, &len);
    int rc = d ? sdf_load(d, len, out) : -1;
    free(d);
    return rc;
}

static int is_structure(uint32_t c) { return c == 2 || c == 3 || c == 4 || c == 11 || c == 12; }   /* 0x42e5a0 */

/* 0x42e9b0(object, 0x1000000): depth first from the object's parts straight under it */
static int find_flagged(const def_parts *tab, const char *parent, uint32_t flag, int depth)
{
    for (int k = 0; k < tab->nparts && depth < 32; k++) {
        const def_part *p = &tab->part[k];
        int top = !strcmp(p->parent, "world") || !strcmp(p->parent, "null");
        if (parent ? strcmp(p->parent, parent) : !top) continue;
        if (!strcmp(p->name, "null") || !p->name[0]) continue;
        if (p->flags & flag) return k;
        int r = find_flagged(tab, p->name, flag, depth + 1);
        if (r >= 0) return r;
    }
    return -1;
}

void fx_structure_object(game *g, int ent)
{
    const msn_object *o = g->ent[ent].def;
    sdf_def sdf;
    /* 0x430900 / 0x430e40, the part straight under the object: the object a structure (0x42e5a0), its part flagged
     * 0x1000000, not class 3; the SDFC's effect (0x4944e0 -> 0x493210 into the record's +0x10), x1_bldx1 for "null" */
    if (!is_structure(o->cls) || load_sdf(g, ent, &sdf)) return;
    int k = find_flagged(&sdf.geo, NULL, 0x1000000u, 0);
    if (k >= 0 && o->cls != 3) {
        mat m = part_world(g, ent, &sdf.geo, k, 0);
        const char *key = strcmp(sdf.xdf, "null") && sdf.xdf[0] ? load_file(g, g->fx, sdf.xdf) : "x1_bldx1";
        if (!key[0]) key = "null";                 /* 0x493400: a file without a model gives "null" */
        if (strcmp(key, "null")) explode_key(g, key, m.p);
    }
    sdf_free(&sdf);
}

void fx_structure_part(game *g, int ent, int k)
{
    sdf_def sdf;
    if (load_sdf(g, ent, &sdf)) return;
    if (k >= 0 && k < sdf.geo.nparts) {
        const def_part *p = &sdf.geo.part[k];
        /* 0x430b78 / 0x431019: a structure part (0x42e5a0) with a model, not class 3; by its flags 0x400000
         * x1_bldx1, else 0x800000 x1_cars1, at the middle of the bottom of its box (+0x94 .. +0xa8: the record's
         * centre -/+ half) in the world (0x42e6d0) */
        const char *key = p->flags & 0x400000u ? "x1_bldx1" : p->flags & 0x800000u ? "x1_cars1" : NULL;
        if (key && is_structure(p->cls) && p->cls != 3 && strcmp(p->name, "null") && scene_model(g->scn, p->name)) {
            mat m = part_world(g, ent, &sdf.geo, k, 0);
            const float b[3] = { p->centre[0], p->centre[1] - p->half[1], p->centre[2] };
            float at[3];
            mat_point(&m, b, at);
            explode_key(g, key, at);
        }
    }
    sdf_free(&sdf);
    debris_structure_part(g, ent, k);              /* debris.c: 0x430900 / 0x430e40 -> 0x45b0a0, its SCHK pieces */
}

/* ---- the harness ---- */

void fx_get_stats(const game *g, fx_stats *out)
{
    memset(out, 0, sizeof *out);
    if (g->fx) *out = g->fx->st;
}

int fx_get(const game *g, int k, char key[9], float pos[3], int *frame)
{
    const fx_sys *f = g->fx;
    if (!f || k < 0 || k >= f->nlive) return -1;
    const fx_live *e = &f->live[k];
    snprintf(key, 9, "%s", f->def[e->def].key);
    memcpy(pos, e->pos, sizeof e->pos);
    *frame = e->frame;
    return 0;
}
