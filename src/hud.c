/*
 * hud.c - the original's in-car display, notepad and map screen (hud.h). Each function names the I76.EXE function it
 * follows; docs/DECOMP.md "The dashboard, radar, notepad and map" has the whole reading.
 *
 * Bitmaps. The gauges' pictures reach the screen through 0x43d910 mode 5, which reads their rows backwards: as
 * stored they are upside down. Here they are turned over when loaded and every coordinate is top-down; ETBL's y
 * values are top-down in the turned picture (0x481420 makes bottom-up rows of them with "height - y"). The notepad
 * and the map go to the screen with mode 0 (rows in stored order) and are used as stored.
 */
#include "hud.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "defs.h"
#include "radar.h"
#include "radarcam.h"
#include "sfx.h"
#include "special.h"
#include "tex.h"
#include "wreck.h"

typedef struct { int w, h; uint8_t *p; } himg;   /* palette indices, rows top first */

typedef struct { char name[17]; int x, y, w, h; } etbl_el;
typedef struct { char map[14]; int kind, n; etbl_el *el; } etbl;

typedef struct { char name[32]; himg img; int ok; } cached;

#define HUD_CACHE   96
#define HUD_SLOTS   5     /* the weapons panel's rows (0x4561f0: at most 5) */
#define HUD_SPSLOTS 3     /* the specials panel's rows (0x42dfc0: 0x11 .. 0x13) */
#define HUD_CONTACTS 64

typedef struct {
    int   ent;            /* game entity */
    float x, z;           /* +0xc / +0x10: across and ahead of the player's car (0x4202d0) */
    float dist;           /* +0x14 (0x42e4c0) */
    float next_age;       /* +0x18: when the blip next fades a step */
    int   age;            /* +0x1c: row of the colour ramp, 0 brightest, 0x69 faded; 0xff the target */
} contact;

struct hud {
    i76fs  *fs;
    int     lo;           /* the 320 x 200 art (0x4d4b8c = 0: screen modes 6 and up) */
    uint8_t pal[768];
    etbl   *tab;
    int     ntab;
    cached  cache[HUD_CACHE];
    int     ncache;
    /* the panels the game paints into (persistent, like the original's textures) */
    himg    sy, cm, gear, bk, bks;
    int     have_sy, have_cm, have_gear, have_bk, have_bks;
    /* 0x426b60 / 0x427090 / 0x4274d0 state: last drawn state of each diagram part (-1: none yet, 0x426410) */
    int     sys_last[8], comp_last[7], gear_last;
    float   compass_last;
    int     compass_x;
    int     speed_frame, rpm_frame;
    float   mph, rpm, heading;
    float   armour_scale[8];   /* 100 / starting value (0x425e50) */
    float   comp_scale[7];     /* cockpit: the components' 100 / maximum (0x425e50: 0x54f8cc, 0x550170, 0x54fa08 ..) */
    int     comp_scaled[7];
    /* weapons panel */
    int     nslot, nweap;
    int     wfamily[WG_WEAPONS], windex[WG_WEAPONS];   /* by the car's weapon (combat.c's order) */
    int     wdiode[HUD_SLOTS];
    int     digit[HUD_SLOTS][4];  /* 0x4dc258 / 0x4dc270 / 0x4dc288 / 0x4dc2a0: what each counter wheel shows */
    int     row_weapon[HUD_SLOTS], row_turret[HUD_SLOTS];   /* radar: the panel's rows are the weapon groups (0x4561f0) */
    int     row_on[HUD_SLOTS];    /* the label drawn: 1 "_on", 0 "_off", -1 none */
    /* specials panel (0x42dfc0 / 0x42d9d0): per row the diode drawn (0x4d5c18), the label's running state drawn
     * (the port's; 0x4d5c08 stays -1 in the original, which redraws the label every frame) and the counter wheels
     * (0x4d5c28 / 0x4d5c38 / 0x4d5c48 / 0x4d5c58) */
    int     sp_diode[HUD_SPSLOTS], sp_label[HUD_SPSLOTS], sp_digit[HUD_SPSLOTS][4];
    /* radar (0x41ff50: range 1, on; 0x41fff0: sweep record, 29 steps to the turn) */
    int     range, sweep, sweep_prev, steps, radar_drawn;
    int     frame30, radar_off;   /* fidrender: 0x4208f0's frame 30 (zradf030): the radar camera's flag on the sweep, or the radar off */
    int     growled;          /* cockpit: 0x4d3aa0, CGROWL.WAV played since contacts appeared (0x41fbc0 clears it) */
    double  sweep_time;
    contact con[HUD_CONTACTS];
    int     ncon;
    uint8_t ramp[256];        /* 0x50a4d8 (0x41fcf0) */
    himg    radar;            /* this frame's radar picture */
    struct radarcam *rcam;    /* radarcam.c: 0x4210b0's view through the turret gun */
    int     have_radar;
    himg    mirror;           /* cockpit: dash.c's mirror picture, upright (0x5e2a80 through 0x43d910 mode 5) */
    int     have_mirror;
    uint32_t seed;            /* MSVC rand(), for the panels' housings (0x4561f0, 0x42dfc0) */
    int     ok_vdf;
};

/* ---- pictures ---- */

static void img_free(himg *m) { free(m->p); m->p = NULL; m->w = m->h = 0; }

static int img_copy(himg *dst, const himg *src)
{
    dst->p = malloc((size_t)src->w * (size_t)src->h);
    if (!dst->p) return -1;
    memcpy(dst->p, src->p, (size_t)src->w * (size_t)src->h);
    dst->w = src->w;
    dst->h = src->h;
    return 0;
}

/* a picture, turned upright (flip) or in its stored row order; cached by name */
static const himg *load_img(hud *h, const char *name, int flip)
{
    for (int i = 0; i < h->ncache; i++)
        if (!strcmp(h->cache[i].name, name)) return h->cache[i].ok ? &h->cache[i].img : NULL;
    if (h->ncache >= HUD_CACHE) return NULL;
    cached *c = &h->cache[h->ncache++];
    snprintf(c->name, sizeof c->name, "%s", name);
    c->ok = 0;
    tex_image *t = tex_load(h->fs, name + (flip ? 0 : 4));
    if (!t) return NULL;
    c->img.w = t->w;
    c->img.h = t->h;
    c->img.p = malloc((size_t)t->w * (size_t)t->h);
    if (c->img.p) {
        for (int y = 0; y < t->h; y++)
            memcpy(c->img.p + (size_t)y * (size_t)t->w, t->pix + (size_t)(flip ? t->h - 1 - y : y) * (size_t)t->w, (size_t)t->w);
        c->ok = 1;
    }
    tex_free(t);
    return c->ok ? &c->img : NULL;
}
static const himg *get_img(hud *h, const char *name) { return load_img(h, name, 1); }
/* the notepad and the map go to the screen in their stored order (0x43d910 mode 0, 0x43df60), not flipped */
static const himg *get_raw(hud *h, const char *name)
{
    char key[28];
    snprintf(key, sizeof key, "raw:%.23s", name);
    return load_img(h, key, 0);
}

static uint8_t nearest(const uint8_t *pal, float r, float g, float b)
{
    /* 0x43c050: the first palette entry with the least squared distance, over all 256 */
    int best = 0;
    float bd = 1e6f;
    for (int i = 0; i < 256; i++) {
        float dr = r - pal[i * 3] / 255.0f, dg = g - pal[i * 3 + 1] / 255.0f, db = b - pal[i * 3 + 2] / 255.0f;
        float d = dg * dg + dr * dr + db * db;
        if (d < bd) { bd = d; best = i; }
    }
    return (uint8_t)best;
}

/* MSVC's rand(): what 0x496200 is (seed * 214013 + 2531011, bits 16 .. 30) */
static int msrand(hud *h)
{
    h->seed = h->seed * 214013u + 2531011u;
    return (int)((h->seed >> 16) & 0x7fff);
}

/* ---- ETBL (0x481320, 0x4815f0, 0x481570) ---- */

static void load_etbl(hud *h, const uint8_t *d, size_t len)
{
    int n = bwd2_chunks(d, len, NULL, 0);
    if (n <= 0) return;
    bwd2_chunk *ch = calloc((size_t)n, sizeof *ch);
    if (!ch) return;
    bwd2_chunks(d, len, ch, n);
    for (int i = 0; i < n; i++) {
        if (strcmp(ch[i].tag, "ETBL") || ch[i].size < 21) continue;
        const uint8_t *p = ch[i].data;
        uint32_t kind = bwd2_u32(p + 13), cnt = bwd2_u32(p + 17);
        if (cnt > 512 || 21 + (size_t)cnt * 32 > ch[i].size) continue;
        /* 0x481320: a table already listed under its map name is not added again */
        char map[14];
        bwd2_name(map, p, 13);
        int dup = 0;
        for (int k = 0; k < h->ntab; k++) dup |= h->tab[k].kind == (int)kind && !strcmp(h->tab[k].map, map);
        if (dup) continue;
        etbl *nt = realloc(h->tab, (size_t)(h->ntab + 1) * sizeof *nt);
        if (!nt) break;
        h->tab = nt;
        etbl *t = &h->tab[h->ntab];
        memcpy(t->map, map, sizeof map);
        t->kind = (int)kind;
        t->n = (int)cnt;
        t->el = calloc(cnt ? cnt : 1, sizeof *t->el);
        if (!t->el) break;
        for (uint32_t e = 0; e < cnt; e++) {
            const uint8_t *r = p + 21 + e * 32;
            bwd2_name(t->el[e].name, r, 16);
            t->el[e].x = (int32_t)bwd2_u32(r + 16);
            t->el[e].y = (int32_t)bwd2_u32(r + 20);
            t->el[e].w = (int32_t)bwd2_u32(r + 24);
            t->el[e].h = (int32_t)bwd2_u32(r + 28);
        }
        h->ntab++;
    }
    free(ch);
}

/* 0x4815f0: a piece of art by name, from the kind-0 tables (map name and rectangle) */
static const etbl_el *src_el(const hud *h, const char *name, const char **map)
{
    for (int i = 0; i < h->ntab; i++) {
        if (h->tab[i].kind != 0) continue;
        for (int e = 0; e < h->tab[i].n; e++)
            if (!strcmp(h->tab[i].el[e].name, name)) { *map = h->tab[i].map; return &h->tab[i].el[e]; }
    }
    return NULL;
}

/* 0x481570: a place by name in a panel's kind-1 table */
static const etbl_el *dst_el(const hud *h, const char *map, const char *name)
{
    for (int i = 0; i < h->ntab; i++) {
        if (h->tab[i].kind != 1 || strcmp(h->tab[i].map, map)) continue;
        for (int e = 0; e < h->tab[i].n; e++)
            if (!strcmp(h->tab[i].el[e].name, name)) return &h->tab[i].el[e];
        return NULL;
    }
    return NULL;
}

/* the hi-res names are the 320 x 200 names without their leading "3" (0x4d4b8c added to every name's address) */
static const char *nm(const hud *h, const char *lo_name) { return h->lo ? lo_name : lo_name + 1; }

/* 0x481420: the art piece src copied (texel 255 left out: 0x43d910 mode 1) to the place dst of the panel. The
 * source rows are 0x4392f0's (height - y - h + 1) .. (height - y) counted from the bottom: top-down that is y - 1 ..
 * y + h - 2; the destination's top is the place's y */
static void put(hud *h, himg *panel, const char *map, const char *dst, const char *src)
{
    const char *smap = NULL;
    const etbl_el *d = dst_el(h, map, dst), *s = src_el(h, src, &smap);
    if (!d || !s || !panel->p) return;
    const himg *im = get_img(h, smap);
    if (!im) return;
    for (int r = 0; r < s->h; r++) {
        int sy = s->y - 1 + r, dy = d->y + r;
        if (sy < 0 || sy >= im->h || dy < 0 || dy >= panel->h) continue;
        for (int c = 0; c < s->w; c++) {
            int sx = s->x + c, dx = d->x + c;
            if (sx < 0 || sx >= im->w || dx < 0 || dx >= panel->w) continue;
            uint8_t v = im->p[sy * im->w + sx];
            if (v != 255) panel->p[dy * panel->w + dx] = v;
        }
    }
}

/* 0x4819f0 (across) and 0x481800 (down): a window of the strip between the art pieces a and b, at the fraction f of
 * the way, copied whole (0x43d910 mode 0) to the place dst. The window is one texel wider (0x4819f0) or taller
 * (0x481800) than piece a and one row higher: 0x4392f0 is given the inclusive ends x .. x + w and
 * (height - y - h) .. (height - y). Returns the strip column / row used */
static int roll(hud *h, himg *panel, const char *map, const char *dst, const char *a, const char *b, float f, int down)
{
    const char *ma = NULL, *mb = NULL;
    const etbl_el *d = dst_el(h, map, dst), *ea = src_el(h, a, &ma), *eb = src_el(h, b, &mb);
    if (!d || !ea || !eb || !panel->p) return -1;
    const himg *im = get_img(h, ma);
    if (!im) return -1;
    int from = down ? ea->y : ea->x, to = down ? eb->y : eb->x;
    int at = from + (int)((float)(to - from) * f + 0.5f);   /* ftol of the product plus 0.5 */
    if (at == from) at = to;
    int sx0 = down ? ea->x : at, sy0 = down ? at : ea->y;
    int wcols = ea->w + 1, hrows = ea->h + 1;
    for (int r = 0; r < hrows; r++) {
        int sy = sy0 - 1 + r, dy = d->y - 1 + r;
        if (sy < 0 || sy >= im->h || dy < 0 || dy >= panel->h) continue;
        for (int c = 0; c < wcols; c++) {
            int sx = sx0 + c, dx = d->x + c;
            if (sx < 0 || sx >= im->w || dx < 0 || dx >= panel->w) continue;
            panel->p[dy * panel->w + dx] = im->p[sy * im->w + sx];
        }
    }
    return at;
}

/* ---- setting up (0x426410, 0x425e50, 0x4561f0, 0x42dc00, 0x41ff50, 0x41fcf0) ---- */

static int load_panel(hud *h, himg *dst, const char *name)
{
    const himg *im = get_img(h, name);
    return im ? img_copy(dst, im) : -1;
}

/* the 5 states of a diagram part: name suffix and the percentage range (0x4d4328: 24-byte rows, name[16], lo, hi) */
static const struct { const char *suffix; int lo, hi; } part_state[5] = {
    { "_off", 100, 100 }, { "_grn", 67, 99 }, { "_ylw", 34, 66 }, { "_red", 1, 33 }, { "_drk", 0, 0 },
};
/* the weapon diodes' (0x4db480): off, green, yellow, red, drk with the same ranges */
static const char *const diode_name[5] = { "3off", "3green", "3yellow", "3red", "3drk" };

/* 0x4569b0(family, index, turret, on)'s name tables, 16-byte names by 7 x family + index: 0x4db498 off, 0x4db738 on,
 * 0x4db9d8 a turret's off, 0x4dbc78 a turret's on (each name ends "_off" / "_on"); NULL for an empty entry (0x496df0:
 * the first letter not alphanumeric) and outside family 2 .. 6, index .. 7 (index 7 would read the next family's
 * first name: no weapon has it) */
static const char *dymo_base(int family, int index, int turret)
{
    static const char *const fixed[7][7] = {
        { 0 }, { 0 },
        { "30cal_mg", "50cal_mg", "762_mg", "20mm_can", "25mm_can", "30mm_can", "hades_can" },
        { "he_mortar", "wp_mortar", "clustrbmb", "ezk_mortar", 0, 0, 0 },
        { "fr_rocket", "an_missile", "dr_missile", "cherub_msl", 0, 0, 0 },
        { "flame", "gaslaunchr", "napalm", "pyro_tonic", 0, 0, 0 },
        { "oilslick", "smokescrn", "caltrops", "landmines", "bloxdroppr", "firedroppr", "car_eraser" },
    };
    static const char *const turrets[7][7] = {
        { 0 }, { 0 },
        { "30cal_trt", "50cal_trt", "762_trt", "20mm_trt", "25mm_trt", "30mm_trt", "hades_trt" },
        { 0 },
        { "fr_trt", "aim_trt", "dr_trt", "cherub_trt", 0, 0, 0 },
        { "flame_trt", "gas_trt", "napalm_trt", "pyro_trt", 0, 0, 0 },
        { 0 },
    };
    if (family < 2 || family > 6 || index < 0 || index > 6) return NULL;
    return turret ? turrets[family][index] : fixed[family][index];
}

hud *hud_new(game *g)
{
    if (!g || g->player < 0 || !g->fs) return NULL;
    hud *h = calloc(1, sizeof *h);
    if (!h) return NULL;
    h->fs = g->fs;
    h->seed = 1;
    if (tex_palette(g->fs, g->msn->palette, h->pal)) { free(h); return NULL; }
    h->pal[0] = h->pal[1] = h->pal[2] = 0;   /* as scene.c: index 0 black */
    /* the player's VCF -> VDF: its ETBL chunks, the armour's starting values, the weapons */
    char file[24];
    size_t len = 0, l2 = 0;
    vcf_def vcf;
    snprintf(file, sizeof file, "%s.vcf", g->ent[g->player].def->name);
    uint8_t *d = i76fs_read(g->fs, file, &len), *d2 = NULL;
    if (!d || vcf_load(d, len, &vcf) || !(d2 = i76fs_read(g->fs, vcf.vdf, &l2))) { free(d); free(h); return NULL; }
    load_etbl(h, d2, l2);
    free(d2);
    free(d);
    for (int k = 0; k < 4; k++) {   /* 0x425e50: 100 / the starting value, front left right back, armour then chassis */
        h->armour_scale[k] = vcf.armour[k] ? 100.0f / (float)vcf.armour[k] : 0;
        h->armour_scale[4 + k] = vcf.chassis[k] ? 100.0f / (float)vcf.chassis[k] : 0;
    }
    for (int k = 0; k < vcf.nweapon && h->nweap < WG_WEAPONS; k++) {   /* combat.c's order: the WEPN chunks that load */
        size_t l3 = 0;
        gdf_def gd;
        uint8_t *d3 = i76fs_read(g->fs, vcf.weapon[k].gdf, &l3);
        if (!d3 || gdf_load(d3, l3, &gd)) { free(d3); continue; }
        free(d3);
        h->wfamily[h->nweap] = (int)gd.family;
        h->windex[h->nweap] = gd.index >= 10 ? (int)gd.index - 10 : (int)gd.index;   /* T+0x50 (index - 10 for a turret) */
        h->nweap++;
    }
    if (!h->ntab) { hud_free(h); return NULL; }
    h->lo = 0;
    hud_draw(h, g, NULL, -1);   /* picks the art for the default 640-wide layout; hud_draw switches on a size change */
    return h;
}

static void gauges(hud *h, const game *g);

/* 0x456c10 / 0x42dfc0's diode row: ftol(hp / max x 100) against the rows (0x4db480 / 0x4d5978: off 100, green
 * 67 - 99, yellow 34 - 66, red 1 - 33, drk 0); -1 when no row holds it */
static int diode_row(int hp, int hp_max)
{
    static const int lo[5] = { 100, 67, 34, 1, 0 }, hi[5] = { 100, 99, 66, 33, 0 };
    if (hp_max <= 0) return -1;
    int pc = (int)((double)(uint32_t)hp / (double)(uint32_t)hp_max * 100.0);   /* (fild, fdivp, fmul 100, ftol) */
    int row = -1;
    for (int r = 0; r < 5; r++)
        if (lo[r] <= pc && pc <= hi[r]) row = r;   /* (the loop goes on: the last row that holds it) */
    return row;
}

/* 0x456c10(set, group, weapon, draw): the weapon's diode when its row differs from the one drawn, or always */
static void weapon_diode(hud *h, const game *g, int k, int draw)
{
    int wk = h->row_weapon[k], hp = 0, hp_max = 0;
    if (wk < 0 || !combat_weapon_hp(g, g->player, wk, &hp, &hp_max)) return;
    int r = diode_row(hp, hp_max);
    if (r < 0 || (r == h->wdiode[k] && !draw)) return;
    char dst[24];
    snprintf(dst, sizeof dst, "%s%d", nm(h, "3diode_"), k + 1);
    put(h, &h->bk, h->lo ? "zbk_320.map" : "zbk_.map", dst, nm(h, diode_name[r]));
    h->wdiode[k] = r;
}

/* the specials' labels by class (0x4d5838 off, 0x4d58d8 on; 16-byte names, classes 0 - 9) */
static const char *const sp_off[10] = { "3sp_empty_off", "3radar_off", "3nitrous_off", "3blower_off", "3xaust_off",
                                        "3structo_off", "3curb_off", "3mud_off", "3heated_off", "3cuphldr_off" };
static const char *const sp_on[10] = { "3sp_empty_on", "3radar_on", "3nitrous_on", "3blower_on", "3xaust_on",
                                       "3structo_on", "3curb_on", "3mud_on", "3heated_on", "3cuphldr_on" };

/* 0x42dcd0(add-on, row, draw): the four counter wheels of the add-on's uses (+4) - drawn as they are (draw), or each
 * that differs from its digit stepped back one (9 after 0) and drawn */
static void special_wheels(hud *h, int k, int uses, int draw)
{
    static const char *const wheel[4] = { "3sp_num_ones_", "3sp_num_tens_", "3sp_num_hunds_", "3sp_num_thous_" };
    int want[4] = { uses % 10, uses / 10 % 10, uses / 100 % 10, uses / 1000 % 10 };   /* (idiv: C's truncation) */
    char dst[24];
    for (int w = 0; w < 4; w++) {
        if (want[w] == h->sp_digit[k][w] && !draw) continue;
        if (!draw && --h->sp_digit[k][w] == -1) h->sp_digit[k][w] = 9;
        snprintf(dst, sizeof dst, "%s%d", nm(h, wheel[w]), k + 1);
        roll(h, &h->bks, h->lo ? "zbks_320.map" : "zbks_.map", dst, nm(h, "3top"), nm(h, "3bottom"), (float)h->sp_digit[k][w] * 0.1f, 1);
    }
}

/* 0x42dfc0 (draw: the set-up, after the row's housing) and 0x42d9d0 (each frame) for row k's add-on */
static void special_row(hud *h, const game *g, int k, int draw)
{
    const special_set *s = special_peek(g, g->player);
    if (!s || k >= s->n || !s->cls[k]) return;
    const char *map = h->lo ? "zbks_320.map" : "zbks_.map";
    char dst[24];
    int cls = s->cls[k];
    /* the diode: the hit points (+8) over the maximum (+0xc), when its row differs from the one drawn */
    int r = diode_row(s->hp[k], s->hp_max[k]);
    if (r >= 0 && (draw || r != h->sp_diode[k])) {
        snprintf(dst, sizeof dst, "%s%d", nm(h, "3sp_diode_"), k + 1);
        put(h, &h->bks, map, dst, nm(h, diode_name[r]));
        h->sp_diode[k] = r;
    }
    /* the label: "_on" while running (+0x10) with uses left (+4 > 0) */
    int run = s->uses[k] > 0 ? s->running[k] : 0;
    if ((draw || run != h->sp_label[k]) && cls >= 0 && cls < 10) {
        snprintf(dst, sizeof dst, "%s%d", nm(h, "3sp_dymo_"), k + 1);
        put(h, &h->bks, map, dst, nm(h, run ? sp_on[cls] : sp_off[cls]));
        h->sp_label[k] = run;
    }
    if (draw) {
        int u = s->uses[k];
        h->sp_digit[k][0] = u % 10; h->sp_digit[k][1] = u / 10 % 10; h->sp_digit[k][2] = u / 100 % 10; h->sp_digit[k][3] = u / 1000 % 10;
    }
    special_wheels(h, k, s->uses[k], draw);
}

/* (re)build the panels for the hi-res or the 320 x 200 art (0x426410, 0x4561f0, 0x42dc00) */
static void build(hud *h, const game *g, int lo)
{
    h->lo = lo;
    img_free(&h->mirror);
    img_free(&h->sy); img_free(&h->cm); img_free(&h->gear); img_free(&h->bk); img_free(&h->bks);
    /* 0x426410: the names by 0x4d4b8c (0x4d48c8 + 13 x index) */
    h->have_sy = !load_panel(h, &h->sy, lo ? "zsy_320.map" : "zsy_.map");
    h->have_cm = !load_panel(h, &h->cm, lo ? "zcm_320.map" : "zcm_.map");
    h->have_gear = !load_panel(h, &h->gear, "zgear101.map");
    h->have_bk = !load_panel(h, &h->bk, lo ? "zbk_320.map" : "zbk_.map");
    h->have_bks = !load_panel(h, &h->bks, lo ? "zbks_320.map" : "zbks_.map");
    for (int i = 0; i < 8; i++) h->sys_last[i] = -1;    /* 0x426647: rep stosd -1 into 0x550180 */
    for (int i = 0; i < 7; i++) h->comp_last[i] = -1;   /* 0x54fa20 */
    h->gear_last = -1;                                   /* 0x54f950 */
    h->compass_last = -500.0f;                           /* 0x5501a0 */
    /* the weapons panel (0x4561f0): a row per weapon group (set +0x50 of them, groups 0 .. 4 in 0x454c20's order:
     * row k is group k, hardpoint<k+1>_fire), each a housing picked at random (rand() / 32767 x 5: 0 .. 5, where 5
     * names no piece of art and draws nothing), then for a group with a weapon its diode, label and counter */
    const char *bkmap = lo ? "zbk_320.map" : "zbk_.map";
    char dst[24], src[24];
    int ammo[WG_WEAPONS] = { 0 };
    char names[WG_WEAPONS][17];
    int n = combat_weapons(g, g->player, names, ammo, WG_WEAPONS);
    combat_gun gun[WG_WEAPONS];
    int ng = combat_guns(g, g->player, gun, WG_WEAPONS);
    for (int k = 0; k < ng; k++) {   /* the weapons as combat.c has them (the type's family, T+0x54, and index, T+0x50) */
        h->wfamily[k] = gun[k].family;
        h->windex[k] = gun[k].index >= 10 ? gun[k].index - 10 : gun[k].index;
    }
    if (ng > 0) h->nweap = ng;
    wgroup_set ws;
    if (g->wgroup.built) ws = g->wgroup;
    else wgroup_build(g, &ws);   /* (the panel is set up before the first frame has made the groups) */
    h->nslot = ws.ngroups < HUD_SLOTS ? ws.ngroups : HUD_SLOTS;
    for (int k = 0; k < HUD_SLOTS; k++) { h->row_weapon[k] = -1; h->row_turret[k] = 0; h->row_on[k] = -1; }
    for (int k = 0; k < h->nslot; k++) {
        int r = (int)((float)msrand(h) * 3.05185e-05f * 5.0f);
        snprintf(dst, sizeof dst, "%s%d", nm(h, "3bracket_"), k + 1);
        snprintf(src, sizeof src, "%s%d", nm(h, "3housing"), r + 1);
        put(h, &h->bk, bkmap, dst, src);
        int wk = ws.g[k].weapon;
        if (wk < 0 || wk >= n || wk >= h->nweap) continue;
        h->row_weapon[k] = wk;
        h->row_turret[k] = ws.facing[wk] == 4;   /* W+0x4c == 4 */
        /* 0x456c10(set, group, weapon, 1): the diode by the weapon's hit points in percent */
        h->wdiode[k] = -1;
        weapon_diode(h, g, k, 1);
        /* 0x4569b0: the label, "_on" when the weapon's group (W+0x14) is one of the selection's first five */
        int on = 0;
        for (int s = 0; s < 5; s++) on |= ws.sel[s] >= 0 && ws.sel[s] == ws.group_of[wk];
        const char *base = dymo_base(h->wfamily[wk], h->windex[wk], h->row_turret[k]);
        if (base) {
            snprintf(dst, sizeof dst, "%s%d", nm(h, "3dymo_"), k + 1);
            snprintf(src, sizeof src, "%s%s%s", h->lo ? "3" : "", base, on ? "_on" : "_off");
            put(h, &h->bk, bkmap, dst, src);
            h->row_on[k] = on;
        }
        int a = ammo[wk];
        h->digit[k][0] = a % 10; h->digit[k][1] = a / 10 % 10; h->digit[k][2] = a / 100 % 10; h->digit[k][3] = a / 1000 % 10;
        static const char *const wheel[4] = { "3num_ones_", "3num_tens_", "3num_hunds_", "3num_thous_" };
        for (int w = 0; w < 4; w++) {   /* 0x456cf0 with its last argument 1: draw what the wheel holds */
            snprintf(dst, sizeof dst, "%s%d", nm(h, wheel[w]), k + 1);
            roll(h, &h->bk, bkmap, dst, nm(h, "3top"), nm(h, "3bottom"), (float)h->digit[k][w] * 0.1f, 1);
        }
    }
    /* the specials panel (0x42dfc0): a housing per row (slots 17 - 19: the car's add-ons), then for an add-on its
     * diode, label and counter */
    const char *bksmap = lo ? "zbks_320.map" : "zbks_.map";
    for (int k = 0; k < HUD_SPSLOTS; k++) {
        int r = (int)((float)msrand(h) * 3.05185e-05f * 5.0f);
        snprintf(dst, sizeof dst, "%s%d", nm(h, "3sp_bracket_"), k + 1);
        snprintf(src, sizeof src, "%s%d", nm(h, "3housing"), r + 1);
        put(h, &h->bks, bksmap, dst, src);
        h->sp_diode[k] = h->sp_label[k] = -1;
        special_row(h, g, k, 1);
    }
    gauges(h, g);
}

void hud_free(hud *h)
{
    if (!h) return;
    for (int i = 0; i < h->ncache; i++) img_free(&h->cache[i].img);
    for (int i = 0; i < h->ntab; i++) free(h->tab[i].el);
    free(h->tab);
    img_free(&h->mirror);
    img_free(&h->sy); img_free(&h->cm); img_free(&h->gear); img_free(&h->bk); img_free(&h->bks); img_free(&h->radar);
    radarcam_free(h->rcam);
    free(h);
}

/* ---- every frame ---- */

/* 0x427090 (armour and chassis) and 0x4274d0 (components): a part is redrawn when its state changes */
static void systems(hud *h, const game *g)
{
    if (!h->have_sy) return;
    const char *map = h->lo ? "zsy_320.map" : "zsy_.map";
    int arm[4] = { 0 }, ch[4] = { 0 };
    if (combat_vehicle(g, g->player, arm, ch)) return;
    /* the eight parts, each with its value (front, left, right, back as 0x427090 pairs vehicle +0x138 .. +0x154) */
    static const char *const part[8] = { "3farm", "3larm", "3rarm", "3barm", "3fchas", "3lchas", "3rchas", "3bchas" };
    int val[8];
    for (int k = 0; k < 4; k++) {
        val[k] = (int)((float)arm[k] * h->armour_scale[k] + 0.5f);
        val[4 + k] = (int)((float)ch[k] * h->armour_scale[4 + k] + 0.5f);
    }
    char src[24];
    for (int s = 0; s < 5; s++)
        for (int k = 0; k < 8; k++)
            if (part_state[s].lo <= val[k] && val[k] <= part_state[s].hi && h->sys_last[k] != s) {
                snprintf(src, sizeof src, "%s%s", nm(h, part[k]), part_state[s].suffix);
                put(h, &h->sy, map, nm(h, part[k]), src);
                h->sys_last[k] = s;
                if (s == 4) sfx_dashboard(g, "cwstat.wav");   /* 0x4271ea ..: entering "_drk", 0x4765d0(0x4d5280) */
            }
    /* components (0x4274d0; cockpit): engine +0x3c4 (0x42f480), suspension +0x3c8 (0x430650), brakes +0x3cc
     * (0x4304a0), the tyres +0x3b8 / +0x3bc / +0x3a8 / +0x3ac (0x42fd90: wheel slots 4, 5, 0, 1) - their hit points
     * x 100 / the maximum the first paint saw (0x425e50) + 0.5, ftol, against the same five state rows (0x4d46e8 ..,
     * the tyres all 0x4d4850's "3tire_*"); a part redrawn when its state changes; entering "_drk" plays CWSTAT.WAV
     * and the part's voice (0x4d52b0 GDSGC21 engine, 0x4d52a4 GDSGC24 suspension, 0x4d5298 GDSGC23 brakes,
     * 0x4d528c GDSGC22 every tyre) through 0x4765d0 */
    static const char *const comp[7] = { "3engine", "3suspen", "3brakes", "3rrtire", "3rltire", "3frtire", "3fltire" };
    static const char *const comp_art[7] = { "3engine", "3suspen", "3brakes", "3tire", "3tire", "3tire", "3tire" };
    static const char *const comp_voice[7] = { "gdsgc21.wav", "gdsgc24.wav", "gdsgc23.wav", "gdsgc22.wav", "gdsgc22.wav",
                                               "gdsgc22.wav", "gdsgc22.wav" };
    static const int comp_slot[7] = { 7, 8, 9, 4, 5, 0, 1 };
    int hp[10], hp_max[10];
    if (!wreck_components(g, g->player, hp, hp_max)) return;
    for (int k = 0; k < 7; k++) {
        int sl = comp_slot[k];
        if (hp_max[sl] < 0) { val[k] = -1; continue; }   /* an empty slot: drawn never (0x42fd90 leaves the values unset) */
        if (!h->comp_scaled[k]) {
            h->comp_scale[k] = hp_max[sl] ? 100.0f / (float)hp_max[sl] : 0;
            h->comp_scaled[k] = 1;
        }
        val[k] = (int)((float)hp[sl] * h->comp_scale[k] + 0.5f);
    }
    for (int s = 0; s < 5; s++)
        for (int k = 0; k < 7; k++)
            if (part_state[s].lo <= val[k] && val[k] <= part_state[s].hi && h->comp_last[k] != s) {
                snprintf(src, sizeof src, "%s%s", nm(h, comp_art[k]), part_state[s].suffix);
                put(h, &h->sy, map, nm(h, comp[k]), src);
                h->comp_last[k] = s;
                if (s == 4) {
                    sfx_dashboard(g, "cwstat.wav");
                    sfx_dashboard(g, comp_voice[k]);
                }
            }
}

/* the contacts (radar.c: 0x4202d0) and the sweep of 0x4208f0. Returns 1 when the picture is to be painted again: the
 * sweep stepped, or a target is held (0x4208f0's target path paints every frame) */
static int radar_follow(hud *h, const game *g)
{
    radar_state *r = g->radar;
    double now = g->time;
    h->ncon = 0;
    if (!r || !r->built) return 0;
    h->range = r->range;
    for (int k = 0; k < r->ncon && h->ncon < HUD_CONTACTS; k++) {
        const radar_contact *c = &r->con[k];
        contact *o = &h->con[h->ncon++];
        o->ent = c->ent;
        o->x = c->x;
        o->z = c->z;
        o->dist = c->dist;
        o->next_age = c->next_age;
        o->age = c->age;
    }
    float step = 6.2831853f / (float)h->steps;
    int tk = r->target >= 0 && (r->flags & 0x10) ? -1 : -2;
    for (int k = 0; tk == -1 && k < r->ncon; k++)
        if (r->con[k].ent == r->target) tk = k;
    if (tk >= 0) {
        /* 0x420996, a target held: the sweep's frame is the target's bearing, atan2(x, z) in 0 .. 2 pi x 30 / 2 pi
         * (4.77465), kept in 0 .. 29; the frame before (+8) is left as the last free-running step set it */
        float a = atan2f(r->con[tk].x, r->con[tk].z);
        if (a < 0) a += 6.2831853f;
        int f = (int)(a * 4.77465f);
        if (f >= 30) f -= 30;
        else if (f < 0) f += 30;
        h->sweep = f;
        h->frame30 = 0;
    } else {
        /* 0x420d04: one step of the table 0x50a5e0 every 0.2 s of game time; nothing at all before the time */
        if (now < h->sweep_time) return !h->have_radar;
        /* fidrender: 0x420d72 - with flag 2 (the radar camera) the picture is frame 30, not the sweep's (+0xc, which
         * steps all the same) */
        h->frame30 = (r->flags & 2) != 0;
        h->sweep_prev = h->sweep;
        while (h->sweep_time < now) {
            h->sweep_time += 0.2f;
            h->sweep = h->sweep == 29 ? 0 : h->sweep + 1;
        }
    }
    /* 0x420a73 / 0x420e0e: the angles of this frame (a, frame x 2 pi / the record's +4, past pi less 2 pi) and of the
     * frame before (b, +8 x the same step: less 2 pi whenever a is negative, else only past pi). 0x420bb1 / 0x420f3c:
     * a contact whose bearing atan2(x, z) lies within b .. a and that is not the target lights up (fade row 0, in the
     * radar's own record: it fades from there, 0x4204bd) and CRADAR.WAV is played for it (0x4765d0 at the radar
     * entity, +0x7c) */
    float a1 = (float)h->sweep * step, a0 = (float)h->sweep_prev * step;
    if (a1 > 3.14159265f) a1 -= 6.2831853f;
    if (a1 < 0) a0 -= 6.2831853f;
    else if (a0 > 3.14159265f) a0 -= 6.2831853f;
    for (int k = 0; k < h->ncon; k++) {
        contact *c = &h->con[k];
        float a = atan2f(c->x, c->z);
        if (!(a < a0) && !(a1 < a) && c->ent != r->target) {
            c->age = 0;
            r->con[k].age = 0;
            sfx_dashboard(g, "cradar.wav");
        }
    }
    /* 0x420c79 / 0x421003: with a contact listed (radled_1) CGROWL.WAV once, until a picture with none (radled_2)
     * clears the latch 0x4d3aa0 */
    if (h->ncon > 0) {
        if (!h->growled) sfx_dashboard(g, "cgrowl.wav");
        h->growled = 1;
    } else h->growled = 0;
    return 1;
}

/* the radar's picture this frame (0x4208f0, normal path): the sweep frame of zradf000.tmt, the range lamp, the
 * contact lamp, the blips */
static void radar_paint(hud *h)
{
    char name[32];
    snprintf(name, sizeof name, "zradf%03d", h->radar_off || h->frame30 ? 30 : h->sweep);   /* fidrender: frame 30 */
    const himg *bg = get_img(h, name);
    img_free(&h->radar);
    h->have_radar = 0;
    h->radar_drawn = 0;
    if (!bg || img_copy(&h->radar, bg)) return;
    h->have_radar = 1;
    if (h->radar_off) return;   /* fidrender: 0x42108a - the radar off: frame 30 alone (0x47c200), nothing over it */
    /* 0x4816e0(.., "zrad.map", "range_pos", range name) - the names by range at 0x4d3a50 */
    put(h, &h->radar, "zrad.map", "range_pos", h->range == 0 ? "range_1" : "range_3");
    const float range = h->range == 0 ? 100.0f : 600.0f;   /* 0x4d3a48 */
    int any = 0;
    for (int k = 0; k < h->ncon; k++) {
        const contact *c = &h->con[k];
        any = 1;   /* 0x420eb6: set for every listed contact, before the range test */
        float fx = c->x / range, fz = c->z / range;
        if (fz * fz + fx * fx > 1.0f) continue;
        /* 0x420f16: column 0x61 + x x 52, row (from the bottom) 0x39 + z x 52, kept inside, a 2 x 2 block */
        int col = (int)(fx * 52.0f) + 0x61, row = (int)(fz * 52.0f) + 0x39;
        if (col > h->radar.w - 1) col = h->radar.w - 1;
        if (row > h->radar.h - 1) row = h->radar.h - 1;
        if (col < 0) col = 0;
        if (row < 0) row = 0;
        uint8_t colour = h->ramp[c->age & 255];
        for (int x = col; x < col + 2 && x < h->radar.w; x++)
            for (int y = row; y < row + 2 && y < h->radar.h; y++) h->radar.p[(h->radar.h - 1 - y) * h->radar.w + x] = colour;
        h->radar_drawn++;
    }
    put(h, &h->radar, "zrad.map", "led_pos", any ? "radled_1" : "radled_2");   /* 0x420c86 / 0x420cd6 */
}

/* the gauges' part of 0x426b60 (speedometer, tachometer, damage diagram, compass, gear selector) */
static void gauges(hud *h, const game *g)
{
    const game_entity *e = &g->ent[g->player];
    const dyn_car *c = &e->car;
    /* 0x426eb0: the speedometer's frame, from the engine's +0x24 (mph): at most 150, not below 0, x 0.193333 */
    float v = c->engine.mph;
    if (v > 150.0f) v = 150.0f;
    if (v < 0) v = 0;
    h->mph = v;
    h->speed_frame = (int)(v * 0.193333f);
    if (h->speed_frame > 29) h->speed_frame = 29;
    /* 0x426b60: the tachometer's, from +0x1c (rpm) at most 8400, x 0.003625 */
    float r = c->engine.rpm;
    if (r > 8400.0f) r = 8400.0f;
    h->rpm = r;
    h->rpm_frame = (int)(r * 0.003625f);
    if (h->rpm_frame > 29) h->rpm_frame = 29;
    systems(h, g);
    /* the compass (0x426d49): the heading in degrees 0 .. 360; on a change the strip's window is copied */
    float hd = atan2f(e->fwd[0], e->fwd[2]);
    if (hd < 0) hd += 6.2831853f;
    float deg = hd * 57.2958f;
    h->heading = deg;
    if (h->have_cm && deg != h->compass_last) {
        int x = roll(h, &h->cm, h->lo ? "zcm_320.map" : "zcm_.map", nm(h, "3compass_window"), nm(h, "3left"), nm(h, "3right"),
                     deg * 0.00277778f, 0);
        if (x >= 0) h->compass_x = x;
        h->compass_last = deg;
    }
    /* the gear selector (0x426e05): on a change of +0x104, the plate (prndback over prnd), then the arrow at the
     * place named by the selector (0x4d42a8: park, reverse, neutral, drive, second, first) */
    static const char *const sel[6] = { "park", "reverse", "neutral", "drive", "second", "first" };
    if (h->have_gear && c->mode != h->gear_last && c->mode >= 0 && c->mode < 6) {
        put(h, &h->gear, "zgear101.map", "prnd", "prndback");
        put(h, &h->gear, "zgear101.map", sel[c->mode], "arrow");
        h->gear_last = c->mode;
    }
}

void hud_tick(hud *h, const game *g)
{
    if (!h || g->player < 0) return;
    gauges(h, g);
    /* the ammunition counters (0x455d90 -> 0x456cf0 with 0): a wheel that differs from the count steps back one */
    if (h->have_bk) {
        int ammo[WG_WEAPONS] = { 0 };
        char names[WG_WEAPONS][17];
        int n = combat_weapons(g, g->player, names, ammo, WG_WEAPONS);
        static const char *const wheel[4] = { "3num_ones_", "3num_tens_", "3num_hunds_", "3num_thous_" };
        char dst[24], src[24];
        for (int k = 0; k < h->nslot; k++) {
            int wk = h->row_weapon[k];
            if (wk < 0 || wk >= n) continue;
            /* the labels as 0x457a30 / 0x457df0 / 0x458030 redraw them when the selection changes (row = group):
             * "_off" for a group dropped, "_on" for one added */
            if (g->wgroup.built && h->row_on[k] >= 0) {
                int on = 0;
                for (int s = 0; s < 5; s++) on |= g->wgroup.sel[s] >= 0 && g->wgroup.sel[s] == g->wgroup.group_of[wk];
                const char *base = dymo_base(h->wfamily[wk], h->windex[wk], h->row_turret[k]);
                if (on != h->row_on[k] && base) {
                    snprintf(dst, sizeof dst, "%s%d", nm(h, "3dymo_"), k + 1);
                    snprintf(src, sizeof src, "%s%s%s", h->lo ? "3" : "", base, on ? "_on" : "_off");
                    put(h, &h->bk, h->lo ? "zbk_320.map" : "zbk_.map", dst, src);
                    h->row_on[k] = on;
                }
            }
            weapon_diode(h, g, k, 0);   /* 0x455d90 -> 0x456c10(set, group, weapon, 0) */
            int want[4] = { ammo[wk] % 10, ammo[wk] / 10 % 10, ammo[wk] / 100 % 10, ammo[wk] / 1000 % 10 };
            for (int w = 0; w < 4; w++) {
                if (want[w] == h->digit[k][w]) continue;
                if (--h->digit[k][w] == -1) h->digit[k][w] = 9;
                snprintf(dst, sizeof dst, "%s%d", nm(h, wheel[w]), k + 1);
                roll(h, &h->bk, h->lo ? "zbk_320.map" : "zbk_.map", dst, nm(h, "3top"), nm(h, "3bottom"), (float)h->digit[k][w] * 0.1f, 1);
            }
        }
    }
    /* the specials panel each frame (0x426b60 -> 0x42d9d0): labels, diodes, counters */
    if (h->have_bks)
        for (int k = 0; k < HUD_SPSLOTS; k++) special_row(h, g, k, 0);
    /* fidrender: 0x42092d - the radar off (flag 1 clear or 4 set: 0x4214c0 toggles 4) shows frame 30 and nothing
     * else, before the radar camera's and the view's tests */
    {
        const radar_state *rs = g->radar;
        int off = rs && rs->built && (!(rs->flags & 1) || (rs->flags & 4));
        if (off != h->radar_off || (off && !h->have_radar)) {
            h->radar_off = off;
            radar_paint(h);
        }
        if (off) return;
    }
    /* 0x4208f0 with the radar camera on (radarcam.c: target, flag 2, a turret's matrix, zradmask.map): 0x4210b0 only */
    if (radarcam_active(g) && h->ok_vdf) {   /* (h->ramp is made by the first hud_draw) */
        const himg *mask = get_img(h, "zradmask");
        if (!h->have_radar) radar_paint(h);
        if (!h->rcam) h->rcam = radarcam_new();
        if (h->have_radar && mask &&
            radarcam_paint(h->rcam, g, h->pal, h->ramp, mask->p, mask->w, mask->h, h->radar.p, h->radar.w, h->radar.h)) {
            h->radar_drawn = 0;
            return;
        }
    }
    /* the radar's picture is painted again when the sweep steps, every frame while a target is held */
    /* cockpit: 0x420978 - nothing more unless the view's kind (0x4a8480) is 0, the cockpit */
    if (g->view_kind != 0 || (g->cine && g->cam_mode)) return;   /* (the script's pushCam sets kind 5 at once) */
    if (radar_follow(h, g) || !h->have_radar) radar_paint(h);
}

/* ---- drawing ---- */

/* the overlay's places by screen mode (0x4d4b80: 24-byte rows, +4 scaled, +8 x, +0xc y, +0x10 w, +0x14 h; row for
 * mode m, element k at 0x4d4b80 + 24 x (m + 8k)): radar, weapons, damage diagram, compass, speedometer, tachometer,
 * gear selector, specials, rear-view mirror */
static const int layout[9][9][5] = {
    { { 0 } },
    { { 0, 0, 0, 174, 120 }, { 0, 175, 0, 182, 124 }, { 0, 400, 0, 140, 118 }, { 0, 15, 1153, 87, 66 }, { 0, 600, 1100, 79, 79 },
      { 0, 825, 1100, 79, 79 }, { 0, 650, 1172, 211, 28 }, { 0, 1418, 1124, 182, 76 }, { 0, 1425, 10, 175, 55 } },
    { { 0, 0, 0, 174, 120 }, { 0, 175, 0, 182, 124 }, { 0, 400, 0, 140, 118 }, { 0, 15, 977, 87, 66 }, { 0, 480, 915, 79, 79 },
      { 0, 660, 915, 79, 79 }, { 0, 515, 999, 211, 28 }, { 0, 1098, 948, 182, 76 }, { 0, 1105, 10, 175, 55 } },
    { { 0, 0, 0, 174, 120 }, { 0, 175, 0, 182, 124 }, { 0, 400, 0, 140, 118 }, { 0, 15, 731, 87, 66 }, { 0, 384, 654, 79, 79 },
      { 0, 528, 654, 79, 79 }, { 0, 390, 739, 211, 28 }, { 0, 842, 692, 182, 76 }, { 0, 849, 10, 175, 55 } },
    { { 0, 0, 0, 174, 120 }, { 0, 175, 0, 182, 124 }, { 0, 400, 0, 140, 118 }, { 0, 15, 553, 87, 66 }, { 0, 300, 481, 79, 79 },
      { 0, 412, 481, 79, 79 }, { 0, 290, 572, 211, 28 }, { 0, 618, 524, 182, 76 }, { 0, 640, 10, 175, 55 } },
    { { 0, 0, 0, 174, 120 }, { 0, 190, 0, 182, 124 }, { 0, 392, 0, 140, 118 }, { 0, 15, 433, 87, 66 }, { 0, 220, 373, 79, 79 },
      { 0, 350, 373, 79, 79 }, { 0, 225, 452, 211, 28 }, { 0, 458, 404, 182, 76 }, { 0, 465, 125, 175, 55 } },
    { { 1, 0, 0, 116, 80 }, { 0, 120, 0, 105, 65 }, { 0, 235, 0, 66, 56 }, { 0, 2, 342, 37, 28 }, { 0, 163, 295, 52, 52 },
      { 0, 262, 295, 52, 52 }, { 1, 185, 344, 105, 14 }, { 0, 375, 327, 105, 43 }, { 1, 370, 10, 100, 35 } },
    { { 1, -24, 0, 109, 68 }, { 0, 89, 0, 105, 65 }, { 0, 198, 0, 66, 56 }, { 0, 2, 182, 37, 28 }, { 0, 39, 155, 42, 42 },
      { 0, 85, 155, 42, 42 }, { 1, 112, 184, 105, 14 }, { 0, 214, 165, 105, 43 }, { 1, 233, 63, 87, 22 } },
    { { 1, -24, 0, 109, 68 }, { 0, 89, 0, 105, 65 }, { 0, 198, 0, 66, 56 }, { 0, 2, 182, 37, 28 }, { 0, 39, 155, 42, 42 },
      { 0, 85, 155, 42, 42 }, { 1, 112, 184, 105, 14 }, { 0, 214, 165, 105, 43 }, { 1, 233, 63, 87, 22 } },
};

/* 0x438db0: the screen mode by width */
static int screen_mode(int w) { return w == 800 ? 4 : w == 1024 ? 3 : w == 640 ? 5 : w == 320 ? 7 : 6; }

/* 0x43d910 mode 5 (texel 255 left out), or 0x43df60 into x0 .. x1, y0 .. y1 when scaled (nearest texel: the port's) */
static void blit(const hud *h, swr_target *t, const himg *m, int x, int y, int sw, int sh, int key)
{
    if (!m || !m->p) return;
    int dw = sw > 0 ? sw : m->w, dh = sh > 0 ? sh : m->h;
    /* perf: only the columns and rows inside the picture are visited (the others were skipped one by one) */
    int c0 = x < 0 ? -x : 0, c1 = t->w - x < dw ? t->w - x : dw;
    int r0 = y < 0 ? -y : 0, r1 = t->h - y < dh ? t->h - y : dh;
    for (int r = r0; r < r1; r++) {
        int ty = y + r;
        int sy = sh > 0 ? r * m->h / dh : r;
        for (int c = c0; c < c1; c++) {
            int tx = x + c;
            int sx = sw > 0 ? c * m->w / dw : c;
            uint8_t v = m->p[sy * m->w + sx];
            if (key && v == 255) continue;
            size_t at = (size_t)ty * (size_t)t->w + (size_t)tx;
            memcpy(t->rgb + at * 3, h->pal + v * 3, 3);
            if (t->index) t->index[at] = v;
        }
    }
}

/* a line of BASE6X7.FNT into an index picture (fnt.h's format), each font pixel s x s; returns the width */
static int text_width(const fnt_font *f, const char *s, int n, int sc)
{
    int x = 0;
    for (int i = 0; i < n && s[i]; i++) {
        unsigned ch = (unsigned char)s[i];
        if (ch >= (unsigned)f->nglyph) ch = '?';
        x += (int)bwd2_u32(f->data + bwd2_u32(f->data + 16 + ch * 4)) * sc;
    }
    return x;
}
static void text_put(const fnt_font *f, himg *m, int x, int y, const char *s, int n, int sc, uint8_t colour)
{
    for (int i = 0; i < n && s[i]; i++) {
        unsigned ch = (unsigned char)s[i];
        if (ch >= (unsigned)f->nglyph) ch = '?';
        uint32_t o = bwd2_u32(f->data + 16 + ch * 4);
        int w = (int)bwd2_u32(f->data + o);
        const uint8_t *gl = f->data + o + 4;
        for (int gy = 0; gy < f->height; gy++)
            for (int gx = 0; gx < w; gx++) {
                if (gl[gy * w + gx] == f->clear) continue;
                for (int a = 0; a < sc; a++)
                    for (int b = 0; b < sc; b++) {
                        int px = x + gx * sc + b, py = y + gy * sc + a;
                        if (px >= 0 && py >= 0 && px < m->w && py < m->h) m->p[py * m->w + px] = colour;
                    }
            }
        x += w * sc;
    }
}

/* 0x453b90: one objective, word-wrapped into the box; continuation lines indented by 10 (5 at 320 x 200 is not
 * traced: the same 10 is passed for both); struck through when strike is set. Returns the height used */
static int note_text(const fnt_font *f, himg *m, int left, int top, int width, int line, int indent, const char *s, int strike,
                     int sc, uint8_t ink, uint8_t grey)
{
    int y = top;
    size_t len = strlen(s);
    while (*s) {
        /* GetTextExtentExPoint: how many characters fit */
        int fit = 0;
        while ((size_t)fit < len && text_width(f, s, fit + 1, sc) <= width) fit++;
        int n = fit;
        if ((size_t)fit < len) {   /* back off to a space (0x453ca0), unless there is none */
            int k = fit - 1;
            while (k > 0 && s[k] != ' ' && s[k] != '\t') k--;
            n = k > 0 ? k : fit;
            if (n <= 0) n = 1;
        } else n = (int)len;
        text_put(f, m, left, y, s, n, sc, ink);
        if (strike) {   /* 0x44b310: across the line at half the text's height, nearest(0.2, 0.2, 0.2) */
            int w = text_width(f, s, n, sc), my = y + f->height * sc / 2;
            for (int x = left; x < left + w; x++)
                if (x >= 0 && x < m->w && my >= 0 && my < m->h) m->p[my * m->w + x] = grey;
        }
        y += line;
        s += n;
        len -= (size_t)n;
        while (*s == ' ' || *s == '\t') { s++; len--; }
        if (indent) { left += indent; width -= indent; indent = 0; }
    }
    return y - top;
}

static void draw_notepad(hud *h, const game *g, swr_target *t)
{
    /* 0x41e950: zhpd.map with the screen's digit - zhpd6 (a .VQM, 640 x 480) or zhpd3 (320 x 200) */
    const himg *bg = get_raw(h, h->lo ? "zhpd3" : "zhpd6");
    if (!bg || !g->font) { game_hud(g, t, 1); return; }
    himg pad;
    if (img_copy(&pad, bg)) return;
    /* 0x41ec0b: the text box 448 x 317 at (82, 102); 228 x 199 at (40, 41) for 320 x 200 */
    int bx = h->lo ? 40 : 82, by = h->lo ? 41 : 102, bw = h->lo ? 228 : 448;
    int line = h->lo ? 14 : 16;   /* 0x41f022: 14, or 16 below mode 6 */
    int sc = h->lo ? 1 : 2;       /* the port's: BASE6X7.FNT for the Lee typeface */
    uint8_t ink = nearest(h->pal, 16 / 255.0f, 16 / 255.0f, 16 / 255.0f), grey = nearest(h->pal, 0.2f, 0.2f, 0.2f);
    int y = by;
    for (int i = 0; i < g->nobjective; i++) {
        int st = g->objective_state[i];
        if (st & OBJ_HIDDEN) continue;
        y += note_text(g->font, &pad, bx, y, bw, line, 10, g->objective[i], (st & OBJ_SUCCEEDED) != 0, sc, ink, grey) + line;
    }
    /* 0x41ee07: whole if the sizes match, else stretched to the screen (0x43df60) */
    if (pad.w == t->w && pad.h == t->h) blit(h, t, &pad, 0, 0, 0, 0, 0);
    else blit(h, t, &pad, 0, 0, t->w, t->h, 0);
    img_free(&pad);
}

static void draw_map(hud *h, const game *g, swr_target *t)
{
    /* 0x44f7f0: the overview picture WRLD names ("zmap6t01.map"; the disc has it as .VQM, which tex_load finds
     * under the name without its extension), shown by 0x41e8c0: whole, or stretched to the screen */
    char name[24];
    snprintf(name, sizeof name, "%s", g->msn->overview);
    const himg *m = get_raw(h, name);
    if (!m) {
        char *dot = strrchr(name, '.');
        if (dot) *dot = 0;
        m = get_raw(h, name);
    }
    if (!m) { game_hud(g, t, 0); return; }
    if (m->w == t->w && m->h == t->h) blit(h, t, m, 0, 0, 0, 0, 0);
    else blit(h, t, m, 0, 0, t->w, t->h, 0);
}

void hud_draw(hud *h, const game *g, swr_target *t, int screen)
{
    if (!h) { if (t) game_hud(g, t, screen == HUD_NOTEPAD); return; }
    int mode = screen_mode(t ? t->w : 640);
    int lo = mode >= 6;
    if (!h->ok_vdf || lo != h->lo) {
        /* the colour ramp (0x41fcf0): row i is the palette's nearest to (0.388 - i 0.00152, 0.776 - i 0.00217,
         * 0.388 - i 0.00152); row 255 nearest to yellow (1, 1, 0) */
        for (int i = 0; i < 255; i++)
            h->ramp[i] = nearest(h->pal, 0.388235f - (float)i * 0.00152249f, 0.776471f - (float)i * 0.0021684f, 0.388235f - (float)i * 0.00152249f);
        h->ramp[255] = nearest(h->pal, 1, 1, 0);
        h->range = 1;      /* 0x41ff50 */
        h->steps = 29;     /* 0x420053 */
        build(h, g, lo);
        h->ok_vdf = 1;
    }
    if (!t) return;
    if (screen == HUD_NOTEPAD) { draw_notepad(h, g, t); return; }
    if (screen == HUD_MAP) { draw_map(h, g, t); return; }
    if (screen != HUD_TEXT) {
    /* 0x4279c0: the nine pieces at their places */
    char name[32];
    if (!h->have_radar) radar_paint(h);
    snprintf(name, sizeof name, "%s%02d", h->lo ? "zsped3" : "zsped1", h->speed_frame + 1);
    const himg *sp = get_img(h, name);
    snprintf(name, sizeof name, "%s%02d", h->lo ? "zrpms3" : "zrpms1", h->rpm_frame + 1);
    const himg *rp = get_img(h, name);
    const himg *piece[9] = { h->have_radar ? &h->radar : NULL, h->have_bk ? &h->bk : NULL, h->have_sy ? &h->sy : NULL,
                             h->have_cm ? &h->cm : NULL, sp, rp, h->have_gear ? &h->gear : NULL, h->have_bks ? &h->bks : NULL,
                             h->have_mirror ? &h->mirror : NULL };   /* cockpit: 0x471040's mirror */
    for (int k = 0; k < 9; k++) {
        const int *L = layout[mode][k];
        if (L[0]) blit(h, t, piece[k], L[1], L[2], L[3], L[4], 1);
        else blit(h, t, piece[k], L[1], L[2], 0, 0, 1);
    }
    }
    /* the port's: the script's messages and the mission's end, as game_hud draws them, below the radar */
    if (g->font) {
        static const uint8_t shade[3] = { 0, 0, 0 }, amber[3] = { 255, 200, 60 }, red[3] = { 255, 90, 70 }, green[3] = { 120, 230, 120 };
        int s = t->w >= 600 ? 2 : 1, lh = (g->font->height + 2) * s, row = 0, top = layout[mode][0][2] + layout[mode][0][4] + 6;
        for (int i = g->nlog - 1; i >= 0 && row < 4; i--) {
            if (g->time - g->log_time[i] > 8.0) break;
            row++;
        }
        for (int i = g->nlog - row, k = 0; i < g->nlog; i++, k++) {
            fnt_draw(g->font, t, 6 + s, top + k * lh + s, g->log[i], shade, s);
            fnt_draw(g->font, t, 6, top + k * lh, g->log[i], strstr(g->log[i], "FAILED") ? red : amber, s);
        }
        if (g->ended) {
            const char *m = g->end_success ? "MISSION COMPLETE" : "MISSION FAILED";
            int x = (t->w - fnt_width(g->font, m, s * 2)) / 2;
            fnt_draw(g->font, t, x + s, t->h / 2 + s, m, shade, s * 2);
            fnt_draw(g->font, t, x, t->h / 2, m, g->end_success ? green : red, s * 2);
        }
    }
}

void hud_get_state(const hud *h, hud_state *o)
{
    memset(o, 0, sizeof *o);
    if (!h) return;
    o->speed_frame = h->speed_frame;
    o->rpm_frame = h->rpm_frame;
    o->gear = h->gear_last;
    o->compass_x = h->compass_x;
    o->radar_frame = h->sweep;
    o->radar_range = h->range;
    o->radar_drawn = h->radar_drawn;
    o->mph = h->mph;
    o->rpm = h->rpm;
    o->heading_deg = h->heading;
    const float range = h->range == 0 ? 100.0f : 600.0f;
    for (int k = 0; k < h->ncon && o->ncontact < 16; k++) {
        const contact *c = &h->con[k];
        int n = o->ncontact++;
        float fx = c->x / range, fz = c->z / range;
        o->contact_ent[n] = c->ent;
        o->contact_age[n] = c->age;
        o->contact_px[n] = o->contact_py[n] = -1;
        if (fz * fz + fx * fx <= 1.0f) {
            o->contact_px[n] = (int)(fx * 52.0f) + 0x61;
            o->contact_py[n] = 119 - ((int)(fz * 52.0f) + 0x39);   /* top-down, in the 120-row picture */
        }
    }
}

void hud_mirror(hud *h, const uint8_t *pix, int w, int hgt)
{
    if (!h) return;
    h->have_mirror = 0;
    if (!pix || w <= 0 || hgt <= 0) return;
    if (h->mirror.w != w || h->mirror.h != hgt) {
        img_free(&h->mirror);
        if (!(h->mirror.p = malloc((size_t)w * (size_t)hgt))) return;
        h->mirror.w = w;
        h->mirror.h = hgt;
    }
    /* 0x43d910 mode 5 reads the bitmap's rows backwards: stored bottom first, it reaches the screen upright */
    for (int y = 0; y < hgt; y++) memcpy(h->mirror.p + (size_t)y * (size_t)w, pix + (size_t)(hgt - 1 - y) * (size_t)w, (size_t)w);
    h->have_mirror = 1;
}

const uint8_t *hud_panel(const hud *h, const char *tex, int *w, int *hgt)
{
    if (!h || !h->ok_vdf) return NULL;
    const himg *m = NULL;
    char want[16];
    snprintf(want, sizeof want, "%s", tex);
    char *dot = strchr(want, '.');
    if (dot) *dot = 0;
    if (!strcmp(want, h->lo ? "zsy_320" : "zsy_") && h->have_sy) m = &h->sy;
    else if (!strcmp(want, h->lo ? "zcm_320" : "zcm_") && h->have_cm) m = &h->cm;
    else if (!strcmp(want, "zgear101") && h->have_gear) m = &h->gear;
    else if (!strcmp(want, h->lo ? "zbk_320" : "zbk_") && h->have_bk) m = &h->bk;
    else if (!strcmp(want, h->lo ? "zbks_320" : "zbks_") && h->have_bks) m = &h->bks;
    else if (!strcmp(want, "zradf000") && h->have_radar) m = &h->radar;
    if (!m || !m->p) return NULL;
    *w = m->w;
    *hgt = m->h;
    return m->p;
}
