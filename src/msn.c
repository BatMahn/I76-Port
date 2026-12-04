#include "msn.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"

#define MAXTOP 16

int msn_is_vehicle(uint32_t c) { return c == 1 || c == 8 || c == 9; }
int msn_is_structure(uint32_t c)
{
    return c == 2 || c == 3 || c == 4 || c == 7 || c == 10 || c == 11 || c == 12 || c == 80 || c == 82 || c == 83;
}

static void vec3(float *v, const uint8_t *p)
{
    for (int i = 0; i < 3; i++) v[i] = bwd2_f32(p + i * 4);
}

/* the FSM chunk: a stream of u32 words (I76.EXE 0x40bc60 reads it one word at a time) */
typedef struct { const uint8_t *p; size_t n, i; int bad; } words;
static uint32_t w32(words *w)
{
    if (w->i + 4 > w->n) { w->bad = 1; return 0; }
    uint32_t v = bwd2_u32(w->p + w->i);
    w->i += 4;
    return v;
}
static void wstr(words *w, char *dst, size_t n)
{
    if (w->i + n > w->n) { w->bad = 1; dst[0] = 0; return; }
    memcpy(dst, w->p + w->i, n);
    dst[n] = 0;
    w->i += n;
}
static uint32_t wcount(words *w, size_t each)
{
    uint32_t c = w32(w);
    if (w->bad || (size_t)c * each > w->n - w->i) { w->bad = 1; return 0; }
    return c;
}

static int fsm_parse(const uint8_t *d, size_t len, msn_fsm *f)
{
    words w = { d, len, 0, 0 };
    f->naction = (int)wcount(&w, 40);
    f->action = calloc((size_t)f->naction + 1, sizeof *f->action);
    if (!f->action) return -1;
    for (int i = 0; i < f->naction; i++) wstr(&w, f->action[i], 40);
    f->nentity = (int)wcount(&w, 48);
    f->entity = calloc((size_t)f->nentity + 1, sizeof *f->entity);
    if (!f->entity) return -1;
    for (int i = 0; i < f->nentity; i++) {
        wstr(&w, f->entity[i].name, 40);
        wstr(&w, f->entity[i].id, 8);
    }
    f->nsound = (int)wcount(&w, 40);
    f->sound = calloc((size_t)f->nsound + 1, sizeof *f->sound);
    if (!f->sound) return -1;
    for (int i = 0; i < f->nsound; i++) wstr(&w, f->sound[i], 40);
    f->npath = (int)wcount(&w, 44);
    f->path = calloc((size_t)f->npath + 1, sizeof *f->path);
    if (!f->path) return -1;
    for (int i = 0; i < f->npath; i++) {
        wstr(&w, f->path[i].name, 40);
        uint32_t n = wcount(&w, 12);
        f->path[i].npoints = (int)n;
        f->path[i].pts = malloc(((size_t)n * 3 + 1) * sizeof(float));
        if (!f->path[i].pts) return -1;
        for (uint32_t k = 0; k < n * 3; k++) {
            union { uint32_t u; float fl; } v;
            v.u = w32(&w);
            f->path[i].pts[k] = v.fl;
        }
    }
    f->nmachine = (int)wcount(&w, 168);
    f->machine = calloc((size_t)f->nmachine + 1, sizeof *f->machine);
    if (!f->machine) return -1;
    for (int i = 0; i < f->nmachine; i++) {
        f->machine[i].start = w32(&w);
        f->machine[i].nargs = w32(&w);
        for (int k = 0; k < 40; k++) f->machine[i].arg[k] = w32(&w);
    }
    f->nconst = (int)wcount(&w, 4);
    f->constant = calloc((size_t)f->nconst + 1, sizeof *f->constant);
    if (!f->constant) return -1;
    for (int i = 0; i < f->nconst; i++) f->constant[i] = w32(&w);
    f->ncode = (int)wcount(&w, 8);
    f->code = calloc((size_t)f->ncode + 1, sizeof *f->code);
    if (!f->code) return -1;
    for (int i = 0; i < f->ncode; i++) {
        f->code[i].op = w32(&w);
        f->code[i].arg = (int32_t)w32(&w);
    }
    return w.bad || w.i != w.n ? -1 : 0;
}

static int sub(const bwd2_chunk *top, int ntop, const char *tag, bwd2_chunk **out, int *n)
{
    const bwd2_chunk *c = bwd2_find(top, ntop, tag, 0);
    *out = NULL;
    *n = 0;
    if (!c) return -1;
    int cnt = bwd2_chunks(c->data, c->size, NULL, 0);
    if (cnt < 0) return -1;
    *out = malloc(((size_t)cnt + 1) * sizeof **out);
    if (!*out) return -1;
    *n = bwd2_chunks(c->data, c->size, *out, cnt);
    return 0;
}

msn_mission *msn_load(i76fs *fs, const char *name, char *err, size_t errn)
{
    char file[32];
    size_t len = 0;
    snprintf(file, sizeof file, "%.20s%s", name, strchr(name, '.') ? "" : ".msn");
    uint8_t *d = i76fs_read(fs, file, &len);
    if (!d) { snprintf(err, errn, "mission file %s not found", file); return NULL; }
    msn_mission *m = calloc(1, sizeof *m);
    bwd2_chunk top[MAXTOP], *ch = NULL;
    int ntop = bwd2_chunks(d, len, top, MAXTOP), n = 0;
    const bwd2_chunk *c;
    const char *why = "not a BWD2 mission";
    if (!m || ntop < 3 || ntop > MAXTOP || strcmp(top[0].tag, "BWD2")) goto fail;
    snprintf(m->name, sizeof m->name, "%.11s", file);
    if (strchr(m->name, '.')) *strchr(m->name, '.') = 0;

    why = "WDEF / WRLD missing or short";
    if (sub(top, ntop, "WDEF", &ch, &n) || !(c = bwd2_find(ch, n, "WRLD", 0)) || c->size < 302) goto fail;
    m->wrld0 = bwd2_u32(c->data);
    m->hour = bwd2_u32(c->data + 134);
    m->view = bwd2_u32(c->data + 298);
    bwd2_name(m->intro, c->data + 4, 13);
    bwd2_name(m->outro, c->data + 17, 13);
    bwd2_name(m->palette, c->data + 30, 13);
    bwd2_name(m->lum, c->data + 43, 13);
    bwd2_name(m->tbl, c->data + 56, 13);
    bwd2_name(m->notepad, c->data + 69, 13);
    bwd2_name(m->sky, c->data + 82, 13);
    bwd2_name(m->backdrop, c->data + 95, 13);
    bwd2_name(m->surface, c->data + 108, 13);
    bwd2_name(m->overview, c->data + 121, 13);
    for (int i = 0; i < 8; i++) {
        const uint8_t *r = c->data + 138 + i * 20;
        m->surface_row[i].friction = bwd2_f32(r);
        m->surface_row[i].rolling = bwd2_f32(r + 4);
        m->surface_row[i].roughness = bwd2_f32(r + 8);
        m->surface_row[i].f3 = bwd2_f32(r + 12);
        m->surface_row[i].damage = (int32_t)bwd2_u32(r + 16);
    }
    if ((c = bwd2_find(ch, n, "WREV", 0)) && c->size >= 4) m->rev_w = bwd2_u32(c->data);
    free(ch);

    why = "TDEF / ZMAP / ZONE missing or short";
    if (sub(top, ntop, "TDEF", &ch, &n) || !(c = bwd2_find(ch, n, "ZMAP", 0)) || c->size < 1 + MSN_ZMAP * MSN_ZMAP) goto fail;
    m->nzone = c->data[0];
    memcpy(m->zmap, c->data + 1, MSN_ZMAP * MSN_ZMAP);
    why = "zone number too large in the zone map";   /* the original's own check (0x494c10) */
    for (int i = 0; i < MSN_ZMAP * MSN_ZMAP; i++)
        if (c->data[1 + i] != 0xff && c->data[1 + i] >= m->nzone) goto fail;
    if ((c = bwd2_find(ch, n, "ZONE", 0)) && c->size >= 14) bwd2_name(m->terfile, c->data + 1, 13);
    if ((c = bwd2_find(ch, n, "TREV", 0)) && c->size >= 4) m->rev_t = bwd2_u32(c->data);
    free(ch);
    if (m->terfile[0]) {
        size_t tl = 0;
        uint8_t *t = i76fs_read(fs, m->terfile, &tl);
        size_t need = (size_t)m->nzone * MSN_ZONE_CELLS * MSN_ZONE_CELLS * 2;
        if (t && tl >= need && need) {
            uint16_t *h = malloc(need);
            if (h)
                for (size_t i = 0; i < need / 2; i++) h[i] = bwd2_u16(t + i * 2);
            m->ter = h;
        }
        free(t);
    }

    why = "RDEF malformed";
    if (sub(top, ntop, "RDEF", &ch, &n)) goto fail;
    m->road = calloc((size_t)n + 1, sizeof *m->road);
    if (!m->road) goto fail;
    for (int i = 0; i < n; i++) {
        if (!strcmp(ch[i].tag, "RREV") && ch[i].size >= 4) m->rev_r = bwd2_u32(ch[i].data);
        if (strcmp(ch[i].tag, "RSEG") || ch[i].size < 8) continue;
        uint32_t np = bwd2_u32(ch[i].data + 4);
        if (8 + (size_t)np * 24 > ch[i].size) goto fail;
        msn_road *r = &m->road[m->nroad++];
        r->type = bwd2_u32(ch[i].data);
        r->npoints = (int)np;
        r->pts = malloc(((size_t)np * 6 + 1) * sizeof(float));
        if (!r->pts) goto fail;
        for (uint32_t k = 0; k < np * 6; k++) r->pts[k] = bwd2_f32(ch[i].data + 8 + (size_t)k * 4);
    }
    free(ch);

    why = "ODEF malformed";
    if (sub(top, ntop, "ODEF", &ch, &n)) goto fail;
    m->object = calloc((size_t)n + 1, sizeof *m->object);
    if (!m->object) goto fail;
    for (int i = 0; i < n; i++) {
        if (!strcmp(ch[i].tag, "OREV") && ch[i].size >= 4) m->rev_o = bwd2_u32(ch[i].data);
        if (strcmp(ch[i].tag, "OBJ") || ch[i].size < 100) continue;
        msn_object *o = &m->object[m->nobject++];
        const uint8_t *p = ch[i].data;
        o->instance = bwd2_objname(o->name, p);
        memcpy(o->raw, p, 8);
        vec3(o->right, p + 8);
        vec3(o->up, p + 20);
        vec3(o->fwd, p + 32);
        vec3(o->pos, p + 44);
        o->cls = bwd2_u32(p + 92);
        o->flags = bwd2_u16(p + 96);
        o->team = bwd2_u16(p + 98);
    }
    free(ch);

    why = "ADEF / FSM malformed";
    if (sub(top, ntop, "ADEF", &ch, &n)) goto fail;
    if ((c = bwd2_find(ch, n, "AREV", 0)) && c->size >= 4) m->rev_a = bwd2_u32(c->data);
    if ((c = bwd2_find(ch, n, "FSM", 0)) && c->size > 0 && fsm_parse(c->data, c->size, &m->fsm)) goto fail;
    free(ch);
    free(d);
    return m;
fail:
    snprintf(err, errn, "%s: %s", file, why);
    free(ch);
    free(d);
    msn_free(m);
    return NULL;
}

void msn_free(msn_mission *m)
{
    if (!m) return;
    for (int i = 0; i < m->nroad; i++) free(m->road[i].pts);
    for (int i = 0; i < m->fsm.npath; i++) free(m->fsm.path[i].pts);
    free(m->road);
    free(m->object);
    free(m->ter);
    free(m->fsm.action);
    free(m->fsm.entity);
    free(m->fsm.sound);
    free(m->fsm.path);
    free(m->fsm.machine);
    free(m->fsm.constant);
    free(m->fsm.code);
    free(m);
}

uint16_t msn_cell(const msn_mission *m, int cx, int cz)
{
    if (!m->ter || cx < 0 || cz < 0) return 0;
    int zx = cx / MSN_ZONE_CELLS, zz = cz / MSN_ZONE_CELLS;
    if (zx >= MSN_ZMAP || zz >= MSN_ZMAP) return 0;
    uint8_t zone = m->zmap[zz][zx];
    if (zone == 0xff) return 0;
    return m->ter[((size_t)zone * MSN_ZONE_CELLS + (size_t)(cz % MSN_ZONE_CELLS)) * MSN_ZONE_CELLS + (size_t)(cx % MSN_ZONE_CELLS)];
}

float msn_height(const msn_mission *m, float x, float z)
{
    float fx = x / MSN_CELL_SIZE, fz = z / MSN_CELL_SIZE;
    int cx = (int)floorf(fx), cz = (int)floorf(fz);
    float tx = fx - (float)cx, tz = fz - (float)cz;
    float h00 = (float)(msn_cell(m, cx, cz) & 0xfff), h10 = (float)(msn_cell(m, cx + 1, cz) & 0xfff);
    float h01 = (float)(msn_cell(m, cx, cz + 1) & 0xfff), h11 = (float)(msn_cell(m, cx + 1, cz + 1) & 0xfff);
    return ((h00 * (1 - tx) + h10 * tx) * (1 - tz) + (h01 * (1 - tx) + h11 * tx) * tz) * MSN_HEIGHT_UNIT;
}

void msn_normal(const msn_mission *m, float x, float z, float n[3])
{
    /* I76.EXE 0x491bf0 */
    float sx = x / MSN_CELL_SIZE, sz = z / MSN_CELL_SIZE;
    int cx = (int)sx, cz = (int)sz;
    float fx = sx - (float)cx, fz = sz - (float)cz, dx, dz;
#define H(a, b) ((float)(msn_cell(m, (a), (b)) & 0xfff))
    /* Which half of the cell: the original compares x - cx with z - cz - the WORLD coordinates less the cell
     * indices, not the fractions within the cell (0x491c16 - 0x491c3a). On the retail maps z is far larger than
     * x wherever there is anything, so the first branch is the one that runs; the second, whose two slopes come
     * out negated, is only reached where x - cx >= z - cz */
    (void)fx; (void)fz;
    if ((double)x - (double)cx < (double)z - (double)cz) {
        dx = H(cx, cz + 1) - H(cx + 1, cz + 1);
        dz = H(cx, cz) - H(cx, cz + 1);
    } else {
        dx = H(cx + 1, cz) - H(cx, cz);
        dz = H(cx + 1, cz + 1) - H(cx + 1, cz);
    }
#undef H
    float k = (1.0f / MSN_CELL_SIZE) * MSN_HEIGHT_UNIT;
    dx *= k;
    dz *= k;
    float r = 1.0f / sqrtf(dx * dx + dz * dz + 1.0f);
    n[0] = dx * r;
    n[1] = r;
    n[2] = dz * r;
}

int msn_blocked(const msn_mission *m, float x, float z)
{
    /* I76.EXE 0x48e280: bit 12 of the nearest cell corner's word */
    return (msn_cell(m, (int)lrintf(x / MSN_CELL_SIZE), (int)lrintf(z / MSN_CELL_SIZE)) >> 12) & 1;
}

int msn_surface(const msn_mission *m, float x, float z)
{
    /* I76.EXE 0x48e380: rounds to the nearest cell corner */
    return msn_cell(m, (int)lrintf(x / MSN_CELL_SIZE), (int)lrintf(z / MSN_CELL_SIZE)) >> 13;
}
