/*
 * debris.c - damage skins, debris and wheels thrown off, muzzle flashes (debris.h says what is rebuilt; docs/DECOMP.md
 * "Damage skins, debris and muzzle flashes" has the addresses, ASSUMPTIONS.md what is not traced).
 */
#include "debris.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "defs.h"
#include "fx.h"
#include "game.h"
#include "gunmodel.h"
#include "tex.h"

#define PIECES    150       /* 0x45ada0: 0x96 records of class 53 (0x44 bytes) */
#define PIECE_MDL 6         /* the models a piece carries (a wheel's parts) */
#define CHK_MAX   10        /* 0x45ae40: at most 10 pieces a part */
#define TABLE     251       /* 0x461750's table (0x573490 .. 0x57387c) */
#define FRAME_DT  0.1f      /* 0x454940 -> 0x47eb50: 0x3dcccccd */
#define RAND_K    3.05185e-05f   /* 1 / 32767 */

typedef struct { float r[3], u[3], f[3], p[3]; } mat;

static void mpoint(const mat *m, const float v[3], float o[3])
{
    for (int i = 0; i < 3; i++) o[i] = m->p[i] + v[0] * m->r[i] + v[1] * m->u[i] + v[2] * m->f[i];
}
static void mdir(const mat *m, const float v[3], float o[3])
{
    for (int i = 0; i < 3; i++) o[i] = v[0] * m->r[i] + v[1] * m->u[i] + v[2] * m->f[i];
}
/* a o b: b's frame given in a's */
static mat mmul(const mat *a, const mat *b)
{
    mat o;
    mdir(a, b->r, o.r);
    mdir(a, b->u, o.u);
    mdir(a, b->f, o.f);
    mpoint(a, b->p, o.p);
    return o;
}
static mat mfrom(const float r[3], const float u[3], const float f[3], const float p[3])
{
    mat m;
    memcpy(m.r, r, sizeof m.r);
    memcpy(m.u, u, sizeof m.u);
    memcpy(m.f, f, sizeof m.f);
    memcpy(m.p, p, sizeof m.p);
    return m;
}
static mat ent_mat(const game *g, int ent)
{
    const game_entity *e = &g->ent[ent];
    return mfrom(e->right, e->up, e->fwd, e->pos);
}
/* part i of a part table (group 0) in its object's space, through its parents ("world" / "null": the object) */
static mat part_local(const def_part *p, int n, int i, int depth)
{
    mat m = mfrom(p[i].right, p[i].up, p[i].fwd, p[i].pos);
    if (depth > 32 || !strcmp(p[i].parent, "world") || !strcmp(p[i].parent, "null") || !p[i].parent[0]) return m;
    for (int q = 0; q < n; q++)
        if (q != i && !strcmp(p[q].name, p[i].parent)) {
            mat pm = part_local(p, n, q, depth + 1);
            return mmul(&pm, &m);
        }
    return m;
}

/* a VCHK / SCHK record (0x485be0 / 0x4945c0 -> 0x45ae40): the model, its frame in the part's, +0x4c the radius,
 * +0x50 the half extents */
typedef struct { char name[9]; mat m; float radius, half[3]; } chk;
typedef struct { char part[9]; int n; chk c[CHK_MAX]; } chk_list;

static int chk_read(const uint8_t *d, size_t len, const char *tag, int stride, chk_list **out)
{
    bwd2_chunk ch[256];
    int nc = bwd2_chunks(d, len, ch, 256), n = 0;
    if (nc > 256) nc = 256;
    *out = NULL;
    for (int i = 0; i < nc; i++) {
        if (strcmp(ch[i].tag, tag) || ch[i].size < 12) continue;
        chk_list *l = realloc(*out, (size_t)(n + 1) * sizeof *l);
        if (!l) break;
        *out = l;
        chk_list *c = &l[n++];
        memset(c, 0, sizeof *c);
        bwd2_name(c->part, ch[i].data, 8);
        uint32_t cnt = bwd2_u32(ch[i].data + 8);
        for (uint32_t k = 0; k < cnt && (size_t)(12 + (k + 1) * (uint32_t)stride) <= ch[i].size; k++) {
            const uint8_t *r = ch[i].data + 12 + k * (uint32_t)stride;
            if (c->n >= CHK_MAX) break;           /* 0x45ae40: "too many" */
            chk *e = &c->c[c->n++];
            bwd2_name(e->name, r, 8);
            float v[12];
            for (int q = 0; q < 12; q++) v[q] = bwd2_f32(r + 8 + q * 4);
            e->m = mfrom(v, v + 3, v + 6, v + 9);
            e->radius = bwd2_f32(r + 0x4c);
            for (int q = 0; q < 3; q++) e->half[q] = bwd2_f32(r + 0x50 + q * 4);
        }
    }
    return n;
}

/* ---- the cars ---- */

typedef struct {
    int      ok, id;                /* id: the scene object */
    int      nparts;
    def_part *p0;                   /* VGEO group 0 (the tree) */
    char   (*state)[4][9];          /* each part's model at full detail in states 0 .. 3 (groups 0 .. 3) */
    int     *inst, *cur;            /* the scene model it is (-1 none), the state shown */
    int      body[5];               /* 0x4d5428 via 0x485ac0: the part of class 65 / 66 / 66 / 67 / 68 for sides 0 .. 4 */
    int      level[5];
    vtf_def  vtf;
    int      have_vtf;
    int      nslot[5];
    char     slot[5][6][9];         /* 0x4d5470 */
    char     frame[5][6][4][9];     /* the slot's .TMT frames 0 .. 3 */
    /* wheels (slots 0 .. 5, WLOC) */
    int      fitted[6], wstate[6], off[6], blown[6];
    int      gun_off[6];            /* fidrender: weapon j's component (10 + j) thrown off: its flag bit 0 */
    int      wn[6], wfirst[6];      /* its scene models */
    char     wname[6][PIECE_MDL][2][9];   /* intact / destroyed (WDF groups side x 8 + 0 / + 1) */
    mat      wlocal[6][PIECE_MDL];  /* each model in the wheel's frame */
    mat      wloc[6];               /* the wheel in the car */
    chk_list *chk;                  /* VCHK */
    int      nchk;
    tex_image *map[13];             /* the VTF's .MAP names (0x487060 -> 0x45afa0), loaded on first use */
    int      map_tried[13];
    int      wrecking;              /* flags 0x8000 without 0x4000: 0x42b830 runs 0x42c580's tail */
    float    left;                  /* +0x450 */
} dcar;

typedef struct {
    int      used;
    unsigned seq;
    int      nm;
    char     model[PIECE_MDL][9];
    mat      local[PIECE_MDL];
    float    m[9], vel[3], spin[3], centre[3];
    double   pos[3], end;
    int      paint;                 /* the scene object whose paint its faces take, -1 none */
    char     from[14];              /* 0x47bb20 on the piece: faces textured `from` show `to` */
    tex_image *to;
} piece;

typedef struct { char file[16]; int count, nparts; char part[4][9]; char tex[14]; int ntex; char (*names)[9]; } flash_def;
typedef struct { int ent, w, def, on; double start; mat m; } flash;

struct debris_sys {
    dcar    *car;
    int      n;
    piece    p[PIECES];
    unsigned seq;
    uint32_t seed;
    float    table[TABLE];
    int      next;
    flash_def *fdef;
    int      nfdef;
    flash   *fl;
    int      nfl;
    int     *thrown;                /* structures: parts whose pieces went (by entity, a bit per part up to 32) */
    debris_stats st;
    tex_image **old;                /* sweep: a remade car's .MAP textures still on flying pieces, freed once none is */
    int      nold, capold;
};

static int drand(debris_sys *d)                 /* 0x496200: rand() - the port's own sequence */
{
    d->seed = d->seed * 214013u + 2531011u;
    return (int)((d->seed >> 16) & 0x7fff);
}

static void lower(char *d, const char *s, size_t n)
{
    size_t i = 0;
    for (; i + 1 < n && s[i]; i++) d[i] = (char)(s[i] >= 'A' && s[i] <= 'Z' ? s[i] + 32 : s[i]);
    d[i] = 0;
}

static int is_null(const char *s) { return !s[0] || !strcmp(s, "null"); }

/* the .TMT's frame names (0x47c970 / 0x47ca60); returns the count */
static int tmt_names(game *g, const char *file, char (*out)[9], int max)
{
    size_t len = 0;
    char f[24];
    lower(f, file, sizeof f);
    if (!strchr(f, '.')) strncat(f, ".tmt", sizeof f - strlen(f) - 1);
    uint8_t *t = i76fs_read(g->fs, f, &len);
    if (!t) return 0;
    int n = tex_tmt(t, len, out, max);
    free(t);
    return n < 0 ? 0 : n;
}

static void car_setup(game *g, debris_sys *d, int i)
{
    dcar *c = &d->car[i];
    char file[24];
    size_t len = 0, l2 = 0, l3 = 0;
    vcf_def vcf;
    vdf_def vdf;
    snprintf(file, sizeof file, "%s.vcf", g->ent[i].def->name);
    uint8_t *dv = i76fs_read(g->fs, file, &len), *d2 = NULL, *d3 = NULL;
    if (!dv || vcf_load(dv, len, &vcf) || !(d2 = i76fs_read(g->fs, vcf.vdf, &l2)) || vdf_load(d2, l2, &vdf)) {
        free(dv);
        free(d2);
        return;
    }
    c->id = g->ent[i].scene_id;
    int n = vdf.geo.nparts;
    c->p0 = calloc((size_t)n + 1, sizeof *c->p0);
    c->state = calloc((size_t)n + 1, sizeof *c->state);
    c->inst = calloc((size_t)n + 1, sizeof *c->inst);
    c->cur = calloc((size_t)n + 1, sizeof *c->cur);
    if (c->p0 && c->state && c->inst && c->cur) {
        c->ok = 1;
        c->nparts = n;
        memcpy(c->p0, vdf.geo.part, (size_t)n * sizeof *c->p0);
        for (int k = 0; k < n; k++) {
            /* 0x485b80: VGEO groups (7, 4) - group = detail x 4 + state */
            for (int s = 0; s < 4; s++)
                if (s < vdf.geo.ngroups) snprintf(c->state[k][s], 9, "%s", vdf.geo.part[(size_t)s * n + k].name);
            c->inst[k] = -1;
        }
        int models = scene_object_models(g->scn, c->id), body = 0;
        for (int m = 0; m < models; m++) {
            int k = scene_object_part_index(g->scn, c->id, m);
            if (k >= 0 && k < n) { c->inst[k] = m; body = m + 1; }
        }
        /* 0x485ac0: classes 65 .. 68 (the last part of a class wins); 0x4d5428: sides 0 .. 4 -> 0, 1, 1, 2, 3 */
        int bycls[4] = { -1, -1, -1, -1 };
        for (int k = 0; k < n; k++)
            if (c->p0[k].cls >= 65 && c->p0[k].cls <= 68 && !is_null(c->p0[k].name)) bycls[c->p0[k].cls - 65] = k;
        static const int side_slot[5] = { 0, 1, 1, 2, 3 };
        for (int s = 0; s < 5; s++) { c->body[s] = bycls[side_slot[s]]; c->level[s] = -1; }
        /* the slot lists (0x4d5458 counts, 0x4d5470 names) and their frames through the VTF (0x487060) */
        static const char *const slots[5][6] = {
            { "v1 ft ft", "v1 ft lf", "v1 ft rt", "v1 ft tp", "v1 ft un", "v5 ft tp" }, { "v1 md lf" }, { "v1 md rt" },
            { "v1 bk bk", "v1 bk lf", "v1 bk rt", "v1 bk tp", "v1 bk un" }, { "v1 tp tp" } };
        static const int counts[5] = { 6, 1, 1, 5, 1 };
        if ((d3 = i76fs_read(g->fs, vcf.vtf, &l3)) != NULL && !vtf_load(d3, l3, &c->vtf)) c->have_vtf = 1;
        for (int s = 0; s < 5 && c->have_vtf; s++)
            for (int q = 0; q < counts[s]; q++) {
                const char *t = vtf_resolve(&c->vtf, slots[s][q]);
                char names[64][9];
                int nn = t[0] ? tmt_names(g, t, names, 64) : 0;
                if (nn <= 0) continue;
                int at = c->nslot[s]++;
                snprintf(c->slot[s][at], 9, "%s", slots[s][q]);
                /* 0x47c200(part, name, 0, frame, 1): the first index runs over the table's last dimension; the
                 * second index stays 0 (car tables have no animation flag, 0x47bb20) */
                for (int f = 0; f < 4; f++) snprintf(c->frame[s][at][f], 9, "%s", names[f < nn ? f : nn - 1]);
            }
        /* the wheels as scene_add placed them, after the body: slot order, each WDF group's loadable models */
        int at = body;
        for (int w = 0; w < vdf.nwheel && w < 6; w++) {
            const char *wn = vcf.wdf[w / 2];
            size_t l4 = 0;
            if (!vdf.wheel[w].used || is_null(wn)) continue;
            uint8_t *d4 = i76fs_read(g->fs, wn, &l4);
            wdf_def wdf;
            if (d4 && !wdf_load(d4, l4, &wdf)) {
                int base = vdf.wheel[w].pos[0] < 0 ? 8 : 0;
                c->fitted[w] = 1;
                c->wfirst[w] = at;
                c->wloc[w] = mfrom(vdf.wheel[w].right, vdf.wheel[w].up, vdf.wheel[w].fwd, vdf.wheel[w].pos);
                const def_part *p = wdf.geo.part + (size_t)base * wdf.geo.nparts;
                for (int k = 0; k < wdf.geo.nparts && base + 1 < wdf.geo.ngroups; k++) {
                    if (is_null(p[k].name) || !scene_model(g->scn, p[k].name)) continue;
                    if (c->wn[w] < PIECE_MDL) {
                        snprintf(c->wname[w][c->wn[w]][0], 9, "%s", p[k].name);
                        snprintf(c->wname[w][c->wn[w]][1], 9, "%s", p[k + wdf.geo.nparts].name);
                        c->wlocal[w][c->wn[w]] = part_local(p, wdf.geo.nparts, k, 0);
                    }
                    c->wn[w]++;
                    at++;
                }
                wdf_free(&wdf);
            }
            free(d4);
        }
        c->nchk = chk_read(d2, l2, "VCHK", 100, &c->chk);
    }
    vdf_free(&vdf);
    free(dv);
    free(d2);
    free(d3);
}

debris_sys *debris_new(game *g)
{
    debris_sys *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->n = g->nent;
    d->car = calloc((size_t)g->nent + 1, sizeof *d->car);
    d->thrown = calloc((size_t)g->nent + 1, sizeof *d->thrown);
    if (!d->car || !d->thrown) { debris_free(d); return NULL; }
    d->seed = 1;
    /* 0x461750: srand(0), then each entry 0.2 x the sum of ten rand() / 32767, - 1 */
    uint32_t s = 0;
    for (int k = 0; k < TABLE; k++) {
        float sum = 0;
        for (int j = 0; j < 10; j++) {
            s = s * 214013u + 2531011u;
            sum = (float)((s >> 16) & 0x7fff) * 3.0518509e-05f + sum;
        }
        d->table[k] = sum * 0.2f - 1.0f;
    }
    for (int i = 0; i < g->nent; i++)
        if (g->ent[i].has_car && g->ent[i].scene_id >= 0) car_setup(g, d, i);
    return d;
}

/* sweep: a texture a flying piece still shows (piece.to) is kept until the piece is gone - debris_vehicle_reset freed
 * the old car's .MAP textures under its pieces in flight, which were then painted from freed memory (ASan, M07) */
static int tex_on_piece(const debris_sys *d, const tex_image *t)
{
    for (int i = 0; i < PIECES; i++)
        if (d->p[i].used && d->p[i].to == t) return 1;
    return 0;
}
static void tex_retire(debris_sys *d, tex_image *t)
{
    int k = 0;
    for (int i = 0; i < d->nold; i++) {   /* the ones retired before whose pieces are gone */
        if (tex_on_piece(d, d->old[i])) d->old[k++] = d->old[i];
        else tex_free(d->old[i]);
    }
    d->nold = k;
    if (!t) return;
    if (!tex_on_piece(d, t)) { tex_free(t); return; }
    if (d->nold == d->capold) {
        int cap = d->capold ? d->capold * 2 : 16;
        tex_image **o = realloc(d->old, (size_t)cap * sizeof *o);
        if (!o) {   /* (no room to keep it: the pieces lose the texture rather than paint freed memory) */
            for (int i = 0; i < PIECES; i++) if (d->p[i].to == t) { d->p[i].to = NULL; d->p[i].from[0] = 0; }
            tex_free(t);
            return;
        }
        d->old = o;
        d->capold = cap;
    }
    d->old[d->nold++] = t;
}

/* melee.c: the entity's slot holds a new car (0x462b90) with a new scene object: skins and the tail as made */
void debris_vehicle_reset(game *g, int ent)
{
    debris_sys *d = g->debris;
    if (!d || ent < 0 || ent >= d->n) return;
    dcar *c = &d->car[ent];
    free(c->p0); free(c->state); free(c->inst); free(c->cur); free(c->chk);
    for (int k = 0; k < 13; k++) tex_retire(d, c->map[k]);
    memset(c, 0, sizeof *c);
    d->thrown[ent] = 0;
    if (g->ent[ent].has_car && g->ent[ent].scene_id >= 0) car_setup(g, d, ent);
}

void debris_free(debris_sys *d)
{
    if (!d) return;
    for (int i = 0; d->car && i < d->n; i++) {
        dcar *c = &d->car[i];
        free(c->p0); free(c->state); free(c->inst); free(c->cur); free(c->chk);
        for (int k = 0; k < 13; k++) tex_free(c->map[k]);
    }
    for (int i = 0; i < d->nold; i++) tex_free(d->old[i]);
    free(d->old);
    for (int i = 0; i < d->nfdef; i++) free(d->fdef[i].names);
    free(d->fdef);
    free(d->fl);
    free(d->thrown);
    free(d->car);
    free(d);
}

static dcar *get_car(const game *g, int ent)
{
    debris_sys *d = g->debris;
    if (!d || ent < 0 || ent >= d->n || !d->car[ent].ok) return NULL;
    return &d->car[ent];
}

/* ---- damage skins ---- */

/* 0x482f20: the part and everything under it to state s (0x47db20: the same name changes nothing) */
static void part_state(game *g, dcar *c, int k, int s, int depth)
{
    if (depth > 32) return;
    if (c->inst[k] >= 0 && c->cur[k] != s) {
        if (strcmp(c->state[k][c->cur[k]], c->state[k][s])) scene_part_state(g->scn, c->id, c->inst[k], c->state[k][s]);
        c->cur[k] = s;
        g->debris->st.skins++;
    }
    for (int q = 0; q < c->nparts; q++)
        if (q != k && !is_null(c->p0[q].name) && !strcmp(c->p0[q].parent, c->p0[k].name)) part_state(g, c, q, s, depth + 1);
}

/* 0x42c4b0 for a wheel (side 5 + slot): above level 2 the destroyed state and, once, 0x4301a0 (tblow.wav; its
 * +0x1c x 0.688 is not rebuilt) */
static void wheel_state(game *g, int ent, dcar *c, int w, int level)
{
    if (w < 0 || w > 5 || !c->fitted[w] || c->off[w]) return;
    int s = level > 2 ? 1 : 0;
    if (s && !c->blown[w]) {
        c->blown[w] = 1;
        sfx_play(g, "tblow.wav", ent);
    }
    if (c->wstate[w] == s) return;
    c->wstate[w] = s;
    g->debris->st.wheel_states++;
    for (int m = 0; m < c->wn[w] && m < PIECE_MDL; m++) scene_part_state(g->scn, c->id, c->wfirst[w] + m, c->wname[w][m][s]);
}

/* 0x42c4b0(side, level) for sides 0 .. 4 and the caller's 0x47c200 loop (frames 0, 1, 1, 2, 3) */
static void side_skin(game *g, dcar *c, int side, int level)
{
    static const int state[5] = { 0, 0, 1, 2, 3 }, frame[5] = { 0, 1, 1, 2, 3 };
    if (level < 0 || level > 4) return;
    c->level[side] = level;
    int k = c->body[side];
    if (k < 0) return;
    part_state(g, c, k, state[level], 0);
    if (c->inst[k] < 0) return;
    for (int q = 0; q < c->nslot[side]; q++)
        scene_part_swap(g->scn, c->id, c->inst[k], c->slot[side][q], c->frame[side][q][frame[level]]);
}

void debris_side(game *g, int ent, int side, double h)
{
    dcar *c = get_car(g, ent);
    if (!c || side < 0 || side > 4) return;
    /* 0x429eb0 after 0x42bf90: above 0.75 level 0, above 0.5 1, above 0.25 2, else 3 */
    int level = h > 0.75 ? 0 : h > 0.5 ? 1 : h > 0.25 ? 2 : 3;
    side_skin(g, c, side, level);
}

void debris_wheel(game *g, int ent, int slot, int hp, int hp_max)
{
    dcar *c = get_car(g, ent);
    if (!c) return;
    /* 0x42bf90 (0x42fd90): share = hp / max (0 without a maximum); above 0.75 0, 0.5 1, 0.25 2, else 3 */
    float share = hp_max ? (float)hp / (float)hp_max : 0.0f;
    int level = share > 0.75f ? 0 : share > 0.5f ? 1 : share > 0.25f ? 2 : 3;
    wheel_state(g, ent, c, slot, level);
}

/* ---- flying pieces (class 53) ---- */

static piece *piece_new(debris_sys *d)
{
    piece *p = NULL, *old = NULL;
    for (int i = 0; i < PIECES; i++) {
        if (!d->p[i].used) { p = &d->p[i]; break; }
        if (!old || d->p[i].seq < old->seq) old = &d->p[i];
    }
    if (!p) p = old;                               /* 0x45bc10: none free - the oldest goes */
    memset(p, 0, sizeof *p);
    p->used = 1;
    p->seq = ++d->seq;
    p->paint = -1;
    d->st.pieces++;
    return p;
}

/* 0x4617e0: velocity v + 10 x three entries of the table, spin 20 x the next three */
static void launch(debris_sys *d, piece *p, const float v[3])
{
    for (int i = 0; i < 3; i++) { p->vel[i] = d->table[d->next] * 10.0f + v[i]; d->next = (d->next + 1) % TABLE; }
    for (int i = 0; i < 3; i++) { p->spin[i] = d->table[d->next] * 20.0f; d->next = (d->next + 1) % TABLE; }
}

static void piece_place(piece *p, const mat *m)
{
    memcpy(p->m, m->r, sizeof m->r);
    memcpy(p->m + 3, m->u, sizeof m->u);
    memcpy(p->m + 6, m->f, sizeof m->f);
    for (int i = 0; i < 3; i++) p->pos[i] = m->p[i];
}

/* 0x45c780: a CHUNK model at a point, identity frame, its life given */
static void chunk(game *g, const char *name, const float at[3], const float v[3], float life)
{
    debris_sys *d = g->debris;
    if (!scene_model(g->scn, name)) return;
    piece *p = piece_new(d);
    static const float r[3] = { 1, 0, 0 }, u[3] = { 0, 1, 0 }, f[3] = { 0, 0, 1 };
    mat m = mfrom(r, u, f, at);
    piece_place(p, &m);
    p->nm = 1;
    snprintf(p->model[0], 9, "%s", name);
    p->local[0] = mfrom(r, u, f, (const float[3]){ 0, 0, 0 });
    p->end = g->time + life;                       /* 0x45ba80: now + the life */
    launch(d, p, v);
    d->st.chunks++;
}

void debris_hit(game *g, int ent, const float point[3])
{
    if (!g->debris || !point || ent < 0 || ent >= g->nent) return;
    /* 0x429eb0: the point in the world (0x452740), CHUNK4 from it, (0, 5, 0), 2.5 s */
    mat m = ent_mat(g, ent);
    float w[3];
    mpoint(&m, point, w);
    chunk(g, "chunk4", w, (const float[3]){ 0, 5, 0 }, 2.5f);
}

/* the map texture 0x45b3f0 puts on a car piece: "vc c<n> tp" -> .MAP n ("1234567890ab"), "v1 bo dy" -> 12 */
static int piece_texture(game *g, dcar *c, const char *model, char from[14], tex_image **to)
{
    const geo_model *m = scene_model(g->scn, model);
    for (int f = 0; m && f < m->nface; f++) {
        const char *t = m->face[f].texture;
        int idx = -1;
        char ch;
        if (sscanf(t, "vc c%c tp", &ch) == 1) {
            const char *s = strchr("1234567890ab", ch);
            idx = s && ch ? (int)(s - "1234567890ab") : -1;
        } else if (!strncmp(t, "v1 bo dy", 8)) idx = 12;
        if (idx < 0) continue;
        if (!c->have_vtf || is_null(c->vtf.map[idx])) return 0;
        if (!c->map_tried[idx]) {
            c->map_tried[idx] = 1;
            c->map[idx] = tex_load(g->fs, c->vtf.map[idx]);
        }
        snprintf(from, 14, "%s", t);
        *to = c->map[idx];
        return 1;
    }
    return 0;
}

static mat part_world(const game *g, int ent, const def_part *p0, int n, int k)
{
    mat e = ent_mat(g, ent), l = part_local(p0, n, k, 0);
    return mmul(&e, &l);
}

/* 0x45b3f0: one of the part's pieces, picked at random, leaves it (and is gone from its list) */
static void throw_one(game *g, int ent, dcar *c, int k)
{
    debris_sys *d = g->debris;
    chk_list *l = NULL;
    for (int i = 0; i < c->nchk; i++)
        if (!strcmp(c->chk[i].part, c->p0[k].name)) { l = &c->chk[i]; break; }
    if (!l || l->n <= 0) return;
    int r = drand(d) % l->n;
    chk e = l->c[r];
    memmove(&l->c[r], &l->c[r + 1], (size_t)(l->n - r - 1) * sizeof l->c[0]);
    l->n--;
    if (!scene_model(g->scn, e.name)) return;
    piece *p = piece_new(d);
    mat pw = part_world(g, ent, c->p0, c->nparts, k), m = mmul(&pw, &e.m);
    piece_place(p, &m);
    p->nm = 1;
    snprintf(p->model[0], 9, "%s", e.name);
    static const float r0[3] = { 1, 0, 0 }, u0[3] = { 0, 1, 0 }, f0[3] = { 0, 0, 1 }, z[3] = { 0, 0, 0 };
    p->local[0] = mfrom(r0, u0, f0, z);
    p->paint = c->id;
    piece_texture(g, c, e.name, p->from, &p->to);
    p->end = g->time + 15.0;                       /* 0x45bc10 */
    launch(d, p, (const float[3]){ 0, 10, 0 });
    d->st.thrown++;
}

/* 0x42c580's case 0: a wheel off (0x45b760 with mode 0: the wheel's tree as a piece where it is) */
static void wheel_off(game *g, int ent, dcar *c)
{
    debris_sys *d = g->debris;
    int s = drand(d) % 5, w = s;
    while (!c->fitted[w] || c->off[w] || !c->wn[w]) {
        w = (w + 1) % 5;
        if (w == s) return;
    }
    c->off[w] = 1;                                 /* the component's flag bit 0 */
    mat car = ent_mat(g, ent), wm = mmul(&car, &c->wloc[w]);
    /* the velocity: the wheel's place in the car (0x42e850), y left out, made 8 long, 2 up; turned into the world */
    float x = c->wloc[w].p[0], z = c->wloc[w].p[2], l2 = x * x + z * z;
    float k = l2 > 0 ? 1.0f / sqrtf(l2) : 0.0f, vl[3] = { x * k * 8.0f, 2.0f, z * k * 8.0f }, v[3];
    mdir(&car, vl, v);
    piece *p = piece_new(d);
    piece_place(p, &wm);
    p->paint = c->id;
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    for (int m = 0; m < c->wn[w] && m < PIECE_MDL; m++) {
        const char *name = c->wname[w][m][c->wstate[w]];
        scene_part_state(g->scn, c->id, c->wfirst[w] + m, NULL);   /* gone from the car */
        const geo_model *gm = is_null(name) ? NULL : scene_model(g->scn, name);
        if (!gm) continue;
        snprintf(p->model[p->nm], 9, "%s", name);
        p->local[p->nm] = c->wlocal[w][m];
        for (int v2 = 0; v2 < gm->nvert; v2++) {
            float q[3];
            mpoint(&p->local[p->nm], gm->pos + v2 * 3, q);
            for (int a = 0; a < 3; a++) {
                if (q[a] < lo[a]) lo[a] = q[a];
                if (q[a] > hi[a]) hi[a] = q[a];
            }
        }
        p->nm++;
    }
    /* 0x42eb90 / 0x42e9f0: the middle of the tree's box; nothing (or a radius under 0.0001) and the piece goes */
    if (!p->nm || !(hi[0] > lo[0] || hi[1] > lo[1] || hi[2] > lo[2])) { p->used = 0; return; }
    for (int a = 0; a < 3; a++) p->centre[a] = (lo[a] + hi[a]) * 0.5f;
    p->end = g->time + 15.0;
    launch(d, p, v);
    d->st.wheels_off++;
}

/* fidrender: 0x42c580's case 1 (0x42cb87): a weapon off. From slot 10 + rand() % 6 on, the first component there and
 * not hidden (flag bit 0), else nothing; its place in the car (0x42e850) made unit length, x 15, turned into the world
 * (0x452740 with the car's matrix) is the velocity; a new entity "v-chnk" (0x41f320) at the component's world matrix
 * (0x42e6d0) takes the component's children of class 0x3f (the GGEO's gun parts, 0x41fad0 / 0x41fa20) and is thrown
 * as a piece (0x45b760 mode 0: its tree's models, the middle of their box its centre); the component is hidden. The
 * port's component is the car's weapon j (combat.c's component 10 + j) and its children the models its gun added to
 * the car (gunmodel.h) */
static void gun_off(game *g, int ent, dcar *c)
{
    debris_sys *d = g->debris;
    int s0 = drand(d) % 6, j = s0, first = 0, n = 0, hp, hpm, a, b;
    float hard[12], x;
    for (;;) {
        if (!c->gun_off[j] && combat_weapon_comp(g, ent, j, &hp, &hpm, &a, &b, &x)) break;
        j = (j + 1) % 6;
        if (j == s0) return;
    }
    n = gunmodel_get(g, ent, j, &first, hard);
    if (!n) {   /* no models (a type-4 hardpoint builds none): an empty tree - 0x45b760 drops it */
        c->gun_off[j] = 1;
        return;
    }
    mat car = ent_mat(g, ent), hm = mfrom(hard, hard + 3, hard + 6, hard + 9), wm = mmul(&car, &hm);
    float l = sqrtf(hard[9] * hard[9] + hard[10] * hard[10] + hard[11] * hard[11]), k = l > 0 ? 15.0f / l : 0.0f;
    float vl[3] = { hard[9] * k, hard[10] * k, hard[11] * k }, v[3];
    mdir(&car, vl, v);
    piece *p = piece_new(d);
    piece_place(p, &wm);
    p->paint = c->id;
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    for (int m = 0; m < n && p->nm < PIECE_MDL; m++) {
        char name[17];
        float lc[12];
        if (scene_object_model_info(g->scn, c->id, first + m, name, lc)) continue;
        scene_object_model_hide(g->scn, c->id, first + m, 1);   /* gone from the car */
        const geo_model *gm = scene_model(g->scn, name);
        if (!gm) continue;
        /* the model's frame in the component's: hm's rows are orthonormal, so its inverse is its transpose */
        mat ol = mfrom(lc, lc + 3, lc + 6, lc + 9), in;
        float dp[3] = { ol.p[0] - hm.p[0], ol.p[1] - hm.p[1], ol.p[2] - hm.p[2] };
        const float *rows[3] = { ol.r, ol.u, ol.f };
        float *outs[3] = { in.r, in.u, in.f };
        for (int r = 0; r < 3; r++)
            for (int q = 0; q < 3; q++) {
                const float *ax = q == 0 ? hm.r : q == 1 ? hm.u : hm.f;
                outs[r][q] = rows[r][0] * ax[0] + rows[r][1] * ax[1] + rows[r][2] * ax[2];
            }
        for (int q = 0; q < 3; q++) {
            const float *ax = q == 0 ? hm.r : q == 1 ? hm.u : hm.f;
            in.p[q] = dp[0] * ax[0] + dp[1] * ax[1] + dp[2] * ax[2];
        }
        snprintf(p->model[p->nm], 9, "%.8s", name);
        p->local[p->nm] = in;
        for (int v2 = 0; v2 < gm->nvert; v2++) {
            float q[3];
            mpoint(&in, gm->pos + v2 * 3, q);
            for (int ax = 0; ax < 3; ax++) {
                if (q[ax] < lo[ax]) lo[ax] = q[ax];
                if (q[ax] > hi[ax]) hi[ax] = q[ax];
            }
        }
        p->nm++;
    }
    c->gun_off[j] = 1;                             /* 0x42cdc9: the component's flag bit 0 */
    if (!p->nm || !(hi[0] > lo[0] || hi[1] > lo[1] || hi[2] > lo[2])) { p->used = 0; return; }
    for (int ax = 0; ax < 3; ax++) p->centre[ax] = (lo[ax] + hi[ax]) * 0.5f;
    p->end = g->time + 15.0;
    launch(d, p, v);
    d->st.thrown++;
}

/* 0x42c580(ent, 0): the wreck's tail, rand() & 15 */
static void tail(game *g, int ent, dcar *c)
{
    debris_sys *d = g->debris;
    const game_entity *e = &g->ent[ent];
    d->st.tails++;
    switch (drand(d) & 15) {
    case 0:
        wheel_off(g, ent, c);
        break;
    case 1:
        gun_off(g, ent, c);
        break;
    case 2: case 3:
        /* each part straight under the car (newest child first: 0x41fa20), half the time, 0x45b3f0 */
        for (int k = c->nparts - 1; k >= 0; k--) {
            const char *par = c->p0[k].parent;
            if (is_null(c->p0[k].name) || c->inst[k] < 0 || !(!strcmp(par, "world") || !strcmp(par, "null") || !par[0])) continue;
            if (drand(d) & 1) throw_one(g, ent, c, k);
        }
        break;
    case 4: case 5:
        /* CHUNK1 (odd rand) or CHUNK2 at the car, (0, 15, 0), 15 s */
        chunk(g, drand(d) & 1 ? "chunk1" : "chunk2", e->pos, (const float[3]){ 0, 15, 0 }, 15.0f);
        break;
    case 6: case 7: {
        /* x1_cars1 at the car less (rand() - 0x7fff) >> 1 x the collision record's +0x10 (taken as the bounding
         * radius) x 1 / 16383.5 across, x 1 / 65534 up */
        float at[3];
        int a = (drand(d) - 0x7fff) >> 1;
        at[0] = (float)a * e->bound_radius * 6.10389e-05f + e->pos[0];
        a = (drand(d) - 0x7fff) >> 1;
        at[1] = (float)a * e->bound_radius * 1.52593e-05f + e->pos[1];
        a = (drand(d) - 0x7fff) >> 1;
        at[2] = (float)a * e->bound_radius * 6.10389e-05f + e->pos[2];
        fx_explode_key(g, "x1_cars1", at);
        break;
    }
    default:
        break;
    }
}

void debris_car_wrecked(game *g, int ent)
{
    dcar *c = get_car(g, ent);
    if (!c) return;
    /* 0x42c580: every side 0 .. 10 at level 4 (0x42c4b0), the frames 3 on sides 0 .. 4 */
    for (int s = 0; s < 5; s++) side_skin(g, c, s, 4);
    for (int w = 0; w < 6; w++) wheel_state(g, ent, c, w, 4);
    /* +0x450 = 10, flags 0x8000: 0x42b830 runs the tail until it is spent */
    c->wrecking = 1;
    c->left = 10.0f;
}

/* heli.c: 0x45c780 for a helicopter's end */
void debris_chunk(game *g, const char *name, const float at[3], const float v[3], float life)
{
    if (g->debris) chunk(g, name, at, v, life);
}

/* ---- structures (0x45b0a0) ---- */

void debris_structure_part(game *g, int ent, int k)
{
    debris_sys *d = g->debris;
    if (!d || ent < 0 || ent >= d->n || k < 0) return;
    if (k < 32) {
        if (d->thrown[ent] & (1 << k)) return;
        d->thrown[ent] |= 1 << k;
    }
    char file[24];
    size_t len = 0;
    snprintf(file, sizeof file, "%s.sdf", g->ent[ent].def->name);
    uint8_t *data = i76fs_read(g->fs, file, &len);
    sdf_def sdf;
    if (!data || sdf_load(data, len, &sdf)) { free(data); return; }
    chk_list *l = NULL;
    int n = chk_read(data, len, "SCHK", 120, &l);
    if (k < sdf.geo.nparts)
        for (int i = 0; i < n; i++) {
            if (strcmp(l[i].part, sdf.geo.part[k].name)) continue;
            mat pw = part_world(g, ent, sdf.geo.part, sdf.geo.nparts, k);
            /* every piece at once, each from the part's frame x its own, (0, 10, 0); the list goes */
            for (int q = 0; q < l[i].n; q++) {
                if (!scene_model(g->scn, l[i].c[q].name)) continue;
                piece *p = piece_new(d);
                mat m = mmul(&pw, &l[i].c[q].m);
                piece_place(p, &m);
                p->nm = 1;
                snprintf(p->model[0], 9, "%s", l[i].c[q].name);
                static const float r0[3] = { 1, 0, 0 }, u0[3] = { 0, 1, 0 }, f0[3] = { 0, 0, 1 }, z[3] = { 0, 0, 0 };
                p->local[0] = mfrom(r0, u0, f0, z);
                p->end = g->time + 15.0;
                launch(d, p, (const float[3]){ 0, 10, 0 });
                d->st.structure_thrown++;
            }
            break;
        }
    free(l);
    sdf_free(&sdf);
    free(data);
}

/* ---- muzzle flashes ---- */

static int flash_def_get(game *g, debris_sys *d, const char *xdf)
{
    char name[16];
    lower(name, xdf, sizeof name);
    for (int i = 0; i < d->nfdef; i++)
        if (!strcmp(d->fdef[i].file, name)) return d->fdef[i].nparts ? i : -1;
    flash_def *nd = realloc(d->fdef, (size_t)(d->nfdef + 1) * sizeof *nd);
    if (!nd) return -1;
    d->fdef = nd;
    flash_def *f = &d->fdef[d->nfdef++];
    memset(f, 0, sizeof *f);
    snprintf(f->file, sizeof f->file, "%s", name);
    size_t len = 0;
    uint8_t *data = i76fs_read(g->fs, name, &len);
    if (!data) return -1;
    bwd2_chunk ch[8];
    int nc = bwd2_chunks(data, len, ch, 8);
    if (nc > 8) nc = 8;
    const bwd2_chunk *c = nc > 0 ? bwd2_find(ch, nc, "XDFC", 0) : NULL;
    const bwd2_chunk *x = nc > 0 ? bwd2_find(ch, nc, "XGEO", 0) : NULL;
    if (c && c->size >= 4 && x && x->size >= 4) {
        uint32_t n = bwd2_u32(x->data);
        f->count = (int)bwd2_u32(c->data);         /* XDFC +0 -> 0x454860's +0x18 */
        /* detail 0: the first n records, each under the muzzle; 0x41fa20 puts each new one first, so the first child
         * (whose texture 0x454860 / 0x454940 step) is the last record */
        for (uint32_t k = 0; k < n && k < 4 && (size_t)(4 + (k + 1) * 100) <= x->size; k++) {
            char pn[9];
            bwd2_name(pn, x->data + 4 + k * 100, 8);
            if (!is_null(pn) && scene_model(g->scn, pn)) snprintf(f->part[f->nparts++], 9, "%s", pn);
        }
        /* 0x482ea0 on the first child: its first face texture that has a .TMT */
        const geo_model *m = f->nparts ? scene_model(g->scn, f->part[f->nparts - 1]) : NULL;
        for (int q = 0; m && q < m->nface && !f->ntex; q++) {
            if (!m->face[q].texture[0]) continue;
            char names[64][9];
            int nn = tmt_names(g, m->face[q].texture, names, 64);
            if (nn <= 0 || !(f->names = calloc((size_t)nn, sizeof *f->names))) continue;
            memcpy(f->names, names, (size_t)nn * sizeof *f->names);
            f->ntex = nn;
            snprintf(f->tex, sizeof f->tex, "%s", m->face[q].texture);
        }
    }
    free(data);
    return f->nparts ? d->nfdef - 1 : -1;
}

void debris_muzzle_flash(game *g, int ent, int w, const char *xdf, const float m[12])
{
    debris_sys *d = g->debris;
    if (!d || !xdf || is_null(xdf) || !strstr(xdf, ".xdf")) return;
    int def = flash_def_get(g, d, xdf);
    if (def < 0) return;
    flash *f = NULL;
    for (int i = 0; i < d->nfl; i++)
        if (d->fl[i].ent == ent && d->fl[i].w == w) { f = &d->fl[i]; break; }
    if (!f) {
        flash *nf = realloc(d->fl, (size_t)(d->nfl + 1) * sizeof *nf);
        if (!nf) return;
        d->fl = nf;
        f = &d->fl[d->nfl++];
        memset(f, 0, sizeof *f);
        f->ent = ent;
        f->w = w;
    }
    /* 0x454940: shown (0x42e290), the frames from 0 again (0x47e9f0, 0x47eb50(.., 0.1, 0, count, 0x454a60)) */
    f->def = def;
    f->on = 1;
    f->start = g->time;
    f->m = mfrom(m, m + 3, m + 6, m + 9);
    d->st.flashes++;
}

/* ---- the frame ---- */

/* 0x471d40 (as dyn.c's and wreck.c's): turn rows by w x dt */
static void turn(float m[9], const float w[3], float dt)
{
    float a = -(w[0] * dt), b = -(w[1] * dt), gm = -(w[2] * dt);
    float sa = sinf(a), ca = cosf(a), sb = sinf(b), cb = cosf(b), sg = sinf(gm), cg = cosf(gm);
    const float ry[3][3] = { { cb, 0, -sb }, { 0, 1, 0 }, { sb, 0, cb } };
    const float rx[3][3] = { { 1, 0, 0 }, { 0, ca, sa }, { 0, -sa, ca } };
    const float rz[3][3] = { { cg, sg, 0 }, { -sg, cg, 0 }, { 0, 0, 1 } };
    float t[3][3], r[3][3], o[9];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) t[i][k] = rx[i][0] * ry[0][k] + rx[i][1] * ry[1][k] + rx[i][2] * ry[2][k];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) r[i][k] = rz[i][0] * t[0][k] + rz[i][1] * t[1][k] + rz[i][2] * t[2][k];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) o[i * 3 + k] = r[i][0] * m[k] + r[i][1] * m[3 + k] + r[i][2] * m[6 + k];
    memcpy(m, o, sizeof o);
}

/* 0x45bca0: a piece's frame - its life, gravity 9.8 at its middle, the turn, the ground (0x477290): a bounce
 * reflects the velocity on the ground's normal and quarters it, under 0.1 up it stops; going up when it meets the
 * ground (the two velocities' mean) it goes */
static void fly(game *g, piece *p, float dt)
{
    if (g->time > p->end) { p->used = 0; return; }
    float c[3], *m = p->m;
    for (int i = 0; i < 3; i++) c[i] = (float)p->pos[i] + m[i] * p->centre[0] + m[3 + i] * p->centre[1] + m[6 + i] * p->centre[2];
    float vy0 = p->vel[1];
    c[0] += p->vel[0] * dt;
    c[2] += p->vel[2] * dt;
    c[1] += (p->vel[1] + 0.5f * (-9.8f * dt)) * dt;
    p->vel[1] += -9.8f * dt;
    turn(m, p->spin, dt);
    dyn_world w;
    game_dyn_world(g, &w);
    float h, n[3];
    w.ground(w.user, c[0], c[1], c[2], &h, n);
    if (!(c[1] > h)) {
        float vy = (vy0 + p->vel[1]) * 0.5f;
        p->vel[1] = vy;
        if (vy > 0) { p->used = 0; return; }
        float k = (n[1] * p->vel[1] + n[2] * p->vel[2] + n[0] * p->vel[0]) * -2.0f;
        c[1] = h;
        for (int i = 0; i < 3; i++) p->vel[i] = (k * n[i] + p->vel[i]) * 0.25f;
        if (fabsf(p->vel[1]) < 0.1f) {
            p->vel[0] = p->vel[1] = p->vel[2] = 0;
            p->spin[0] = p->spin[1] = p->spin[2] = 0;
        }
    }
    for (int i = 0; i < 3; i++) p->pos[i] = c[i] - (m[i] * p->centre[0] + m[3 + i] * p->centre[1] + m[6 + i] * p->centre[2]);
}

void debris_tick(game *g, float dt)
{
    debris_sys *d = g->debris;
    if (!d || dt <= 0) return;
    /* 0x42b830, once a step for each car: the tail while flags 0x8000, then +0x450 down by the step */
    for (int i = 0; i < d->n; i++) {
        dcar *c = &d->car[i];
        if (!c->ok || !c->wrecking) continue;
        tail(g, i, c);
        c->left -= dt;
        if (!(c->left > 0)) c->wrecking = 0;
    }
    int live = 0;
    for (int i = 0; i < PIECES; i++)
        if (d->p[i].used) {
            fly(g, &d->p[i], dt);
            live += d->p[i].used;
        }
    d->st.live = live;
    /* 0x47ec60 for the flashes: past the last frame's 0.1 s, 0x454a60 hides them */
    for (int i = 0; i < d->nfl; i++) {
        flash *f = &d->fl[i];
        if (f->on && g->time > f->start + (double)FRAME_DT * d->fdef[f->def].count) f->on = 0;
    }
}

static tex_image *piece_hook(void *ctx, const char *name)
{
    const piece *p = ctx;
    return p->from[0] && !strcmp(name, p->from) ? p->to : NULL;
}

void debris_draw(game *g, swr_target *t, const swr_camera *c, float radius)
{
    debris_sys *d = g->debris;
    if (!d) return;
    for (int i = 0; i < PIECES; i++) {
        piece *p = &d->p[i];
        if (!p->used) continue;
        float dx = (float)p->pos[0] - c->pos[0], dy = (float)p->pos[1] - c->pos[1], dz = (float)p->pos[2] - c->pos[2];
        if (dx * dx + dy * dy + dz * dz > (radius + 20.0f) * (radius + 20.0f)) continue;
        float z[3] = { (float)p->pos[0], (float)p->pos[1], (float)p->pos[2] };
        mat pm = mfrom(p->m, p->m + 3, p->m + 6, z);
        for (int k = 0; k < p->nm; k++) {
            mat w = mmul(&pm, &p->local[k]);
            scene_draw_model(g->scn, t, c, p->paint, p->model[k], w.r, w.u, w.f, w.p, p->from[0] ? piece_hook : NULL, p);
        }
    }
    for (int i = 0; i < d->nfl; i++) {
        const flash *f = &d->fl[i];
        if (!f->on || f->ent < 0 || f->ent >= g->nent) continue;
        /* glitch: the flash's parts are entities under the gun's muzzle (0x493300), in the car's tree - 0x424550
         * leaves the whole object the cockpit follows out of the draw list (0x4247f3), its flashes too */
        if (g->ent[f->ent].scene_id >= 0 && g->ent[f->ent].scene_id == scene_hidden_object(g->scn)) continue;
        const flash_def *fd = &d->fdef[f->def];
        mat car = ent_mat(g, f->ent), w = mmul(&car, &f->m);
        float dx = w.p[0] - c->pos[0], dy = w.p[1] - c->pos[1], dz = w.p[2] - c->pos[2];
        if (dx * dx + dy * dy + dz * dz > (radius + 20.0f) * (radius + 20.0f)) continue;
        /* frame k from 0.1 k s after the shot */
        int k = 0;
        while (k + 1 < fd->count && g->time > f->start + (double)FRAME_DT * (k + 1)) k++;
        char to[9];
        if (fd->ntex) lower(to, fd->names[k < fd->ntex ? k : fd->ntex - 1], sizeof to);
        for (int q = 0; q < fd->nparts; q++) {
            int first = q == fd->nparts - 1;
            /* fidrender: into the car's face tree (the flash is a child of the gun, 0x493300) */
            scene_draw_attached(g->scn, t, c, g->ent[f->ent].scene_id, fd->part[q], w.r, w.u, w.f, w.p,
                                first && fd->ntex ? fd->tex : NULL, first && fd->ntex ? to : NULL);
        }
    }
}

/* fidrender: flash k's place in the world while it is shown (0x454940 gives the flash's entity a point light of 25,
 * 0x43a1f0, which 0x454a60 takes away when the frames end); -1 past the last flash, 1 when it is not shown */
int debris_flash_get(const game *g, int k, float pos[3])
{
    const debris_sys *d = g->debris;
    if (!d || k < 0 || k >= d->nfl) return -1;
    const flash *f = &d->fl[k];
    if (!f->on || f->ent < 0 || f->ent >= g->nent) return 1;
    mat car = ent_mat(g, f->ent), w = mmul(&car, &f->m);
    for (int i = 0; i < 3; i++) pos[i] = w.p[i];
    return 0;
}

/* ---- the harness ---- */

void debris_get_stats(const game *g, debris_stats *out)
{
    memset(out, 0, sizeof *out);
    if (g->debris) *out = g->debris->st;
}

int debris_skin(const game *g, int ent, int level[5], int wheel[6])
{
    const dcar *c = get_car(g, ent);
    if (!c) return 0;
    for (int s = 0; s < 5; s++) level[s] = c->level[s];
    for (int w = 0; w < 6; w++) wheel[w] = !c->fitted[w] ? -1 : c->off[w] ? 2 : c->wstate[w];
    return 1;
}
