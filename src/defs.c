#include "defs.h"

#include <stdlib.h>
#include <string.h>

#include "bwd2.h"

#define MAXCH 2048

static void vec3(float *v, const uint8_t *p)
{
    for (int i = 0; i < 3; i++) v[i] = bwd2_f32(p + i * 4);
}

static int parts_load(const bwd2_chunk *c, size_t rec, int groups, def_parts *out)
{
    memset(out, 0, sizeof *out);
    if (!c || c->size < 4) return -1;
    uint32_t n = bwd2_u32(c->data);
    if (n > 4096 || 4 + (size_t)n * (size_t)groups * rec > c->size) return -1;
    out->part = calloc((size_t)n * (size_t)groups + 1, sizeof *out->part);
    if (!out->part) return -1;
    out->nparts = (int)n;
    out->ngroups = groups;
    for (size_t i = 0; i < (size_t)n * (size_t)groups; i++) {
        const uint8_t *p = c->data + 4 + i * rec;
        def_part *d = &out->part[i];
        bwd2_objname(d->name, p);
        vec3(d->right, p + 8);
        vec3(d->up, p + 20);
        vec3(d->fwd, p + 32);
        vec3(d->pos, p + 44);
        bwd2_objname(d->parent, p + 56);
        d->cls = bwd2_u32(p + 92);
        d->flags = bwd2_u32(p + 96);
        d->hp = rec >= 104 ? bwd2_u32(p + 100) : 0;
        if (rec == 120) {      /* 0x494790 */
            vec3(d->centre, p + 64);
            d->radius = bwd2_f32(p + 76);
            vec3(d->half, p + 80);
        }
    }
    return 0;
}

static int open_chunks(const uint8_t *d, size_t len, bwd2_chunk *ch)
{
    int n = bwd2_chunks(d, len, ch, MAXCH);
    if (n < 3 || n > MAXCH || strcmp(ch[0].tag, "BWD2")) return -1;
    return n;
}

int sdf_load(const uint8_t *d, size_t len, sdf_def *out)
{
    bwd2_chunk *ch = malloc(MAXCH * sizeof *ch);
    int rc = -1, n;
    memset(out, 0, sizeof *out);
    if (!ch) return -1;
    if ((n = open_chunks(d, len, ch)) > 0) {
        const bwd2_chunk *c = bwd2_find(ch, n, "SDFC", 0);
        if (c && c->size >= 70) {
            bwd2_name(out->name, c->data, 16);
            out->cls = bwd2_u32(c->data + 16);
            bwd2_name(out->xdf, c->data + 44, 13);
            /* detail: SDFC +0x14, 5 floats - the detail ranges (0x4944e0 -> the loader's +0x3c, 0x423d30 -> world list +0x1c) */
            for (int k = 0; k < 5; k++) out->lod[k] = bwd2_f32(c->data + 0x14 + 4 * k);
            rc = parts_load(bwd2_find(ch, n, "SGEO", 0), 120, 6, &out->geo);
        }
    }
    free(ch);
    return rc;
}

void sdf_free(sdf_def *s) { free(s->geo.part); s->geo.part = NULL; }

int vdf_load(const uint8_t *d, size_t len, vdf_def *out)
{
    bwd2_chunk *ch = malloc(MAXCH * sizeof *ch);
    int rc = -1, n;
    memset(out, 0, sizeof *out);
    if (!ch) return -1;
    if ((n = open_chunks(d, len, ch)) > 0) {
        const bwd2_chunk *c = bwd2_find(ch, n, "VDFC", 0), *w = bwd2_find(ch, n, "WLOC", 0);
        if (c && c->size >= 20) {
            bwd2_name(out->name, c->data, 20);
            out->mass = c->size >= 52 ? bwd2_f32(c->data + 48) : 0;
            out->drag = c->size >= 60 ? bwd2_f32(c->data + 56) : 0;
            out->kind = c->size >= 28 ? bwd2_u32(c->data + 24) : 0;
            /* detail: VDFC +0x1c, 5 floats - the detail ranges (0x4856b0 -> the loader's +0x3c) */
            for (int k = 0; c->size >= 0x30 && k < 5; k++) out->lod[k] = bwd2_f32(c->data + 0x1c + 4 * k);
            rc = parts_load(bwd2_find(ch, n, "VGEO", 0), 100, 28, &out->geo);
            const bwd2_chunk *cp = bwd2_find(ch, n, "COLP", 0);
            if (cp && cp->size >= 48) {
                out->has_colp = 1;
                for (int i = 0; i < 12; i++) out->colp[i] = bwd2_f32(cp->data + i * 4);
            }
            for (int k = 0; k < n && out->nhard < 7; k++) {
                /* HLOC, one chunk per hardpoint (0x486250: at most 7) */
                if (strcmp(ch[k].tag, "HLOC") || ch[k].size < 80) continue;
                const uint8_t *p = ch[k].data;
                bwd2_name(out->hard[out->nhard].part, p, 16);
                out->hard[out->nhard].mount = bwd2_u32(p + 16);
                out->hard[out->nhard].w1 = bwd2_u32(p + 20);
                out->hard[out->nhard].type = bwd2_u32(p + 24);
                vec3(out->hard[out->nhard].right, p + 28);
                vec3(out->hard[out->nhard].up, p + 40);
                vec3(out->hard[out->nhard].fwd, p + 52);
                vec3(out->hard[out->nhard].pos, p + 64);
                out->hard[out->nhard].w4c = bwd2_u32(p + 76);
                out->nhard++;
            }
            if (rc == 0 && w && w->size >= 6 * 56) {
                out->nwheel = 6;
                for (int i = 0; i < 6; i++) {
                    const uint8_t *p = w->data + i * 56 + 4;
                    out->wheel[i].used = bwd2_u32(p - 4) == 1;
                    vec3(out->wheel[i].right, p);
                    vec3(out->wheel[i].up, p + 12);
                    vec3(out->wheel[i].fwd, p + 24);
                    vec3(out->wheel[i].pos, p + 36);
                }
            }
        }
    }
    free(ch);
    return rc;
}

void vdf_free(vdf_def *v) { free(v->geo.part); v->geo.part = NULL; }

int vcf_load(const uint8_t *d, size_t len, vcf_def *out)
{
    bwd2_chunk *ch = malloc(MAXCH * sizeof *ch);
    int rc = -1, n;
    memset(out, 0, sizeof *out);
    if (!ch) return -1;
    if ((n = open_chunks(d, len, ch)) > 0) {
        const bwd2_chunk *c = bwd2_find(ch, n, "VCFC", 0);
        if (c && c->size >= 93) {
            bwd2_name(out->name, c->data, 16);
            bwd2_name(out->vdf, c->data + 16, 13);
            bwd2_name(out->vtf, c->data + 29, 13);
            out->engine = bwd2_u32(c->data + 42);
            out->suspension = bwd2_u32(c->data + 46);
            out->brakes = bwd2_u32(c->data + 50);
            for (int i = 0; i < 3; i++) bwd2_name(out->wdf[i], c->data + 54 + i * 13, 13);
            if (c->size >= 0x7d)
                for (int i = 0; i < 4; i++) {
                    out->armour[i] = bwd2_u32(c->data + 0x5d + i * 4);
                    out->chassis[i] = bwd2_u32(c->data + 0x6d + i * 4);
                }
            for (int i = 0; i < n && out->nweapon < 16; i++)
                if (!strcmp(ch[i].tag, "WEPN") && ch[i].size >= 17) {
                    out->weapon[out->nweapon].mount = bwd2_u32(ch[i].data);
                    bwd2_name(out->weapon[out->nweapon].gdf, ch[i].data + 4, 13);
                    out->nweapon++;
                }
            rc = 0;
        }
    }
    free(ch);
    return rc;
}

int gdf_load(const uint8_t *d, size_t len, gdf_def *out)
{
    bwd2_chunk ch[16];
    memset(out, 0, sizeof *out);
    int n = bwd2_chunks(d, len, ch, 16);
    if (n < 3 || n > 16 || strcmp(ch[0].tag, "BWD2")) return -1;
    const bwd2_chunk *c = bwd2_find(ch, n, "GDFC", 0), *g = bwd2_find(ch, n, "GPOF", 0), *o = bwd2_find(ch, n, "ORDF", 0);
    if (!c || c->size < 128 || !o || o->size < 16) return -1;
    const uint8_t *p = c->data;
    bwd2_name(out->name, p, 16);
    out->family = bwd2_u32(p + 0x10);
    out->index = bwd2_u32(p + 0x14);
    out->damage = bwd2_u32(p + 0x2c);
    out->hp = bwd2_u32(p + 0x30);
    out->life = bwd2_f32(p + 0x46);
    out->reload = bwd2_f32(p + 0x4a);
    out->rate = bwd2_f32(p + 0x4e);
    out->burst = bwd2_u32(p + 0x52);
    out->speed = bwd2_f32(p + 0x56);
    out->kind = bwd2_u32(p + 0x5a);
    out->rounds = bwd2_u32(p + 0x5e);
    out->t7c = bwd2_f32(p + 0x62);
    bwd2_name(out->muzzle, p + 0x66, 13);
    bwd2_name(out->sound, p + 0x73, 13);
    if (g && g->size >= 192) {
        out->ngpof = 4;
        for (int r = 0; r < 4; r++)
            for (int k = 0; k < 12; k++) out->gpof[r][k] = bwd2_f32(g->data + r * 48 + k * 4);
    }
    out->ord_kind = bwd2_u32(o->data);
    out->ord_4 = bwd2_f32(o->data + 4);
    out->ord_8 = bwd2_f32(o->data + 8);
    out->ord_damage_types = bwd2_u32(o->data + 12);
    for (int k = 0; k < 9 && o->size >= (size_t)(16 + 13 * (k + 1)); k++) bwd2_name(out->ord_name[k], o->data + 16 + 13 * k, 13);
    return 0;
}

int vtf_load(const uint8_t *d, size_t len, vtf_def *out)
{
    bwd2_chunk ch[8];
    memset(out, 0, sizeof *out);
    int n = bwd2_chunks(d, len, ch, 8);
    if (n < 3) return -1;
    const bwd2_chunk *c = bwd2_find(ch, n > 8 ? 8 : n, "VTFC", 0);
    if (!c || c->size < 29 + 91 * 13) return -1;
    bwd2_name(out->vdf, c->data, 13);
    bwd2_name(out->paint, c->data + 13, 16);
    for (int i = 0; i < 78; i++) bwd2_name(out->slot[i], c->data + 29 + i * 13, 13);
    for (int i = 0; i < 13; i++) bwd2_name(out->map[i], c->data + 29 + 78 * 13 + i * 13, 13);
    return 0;
}

int wdf_load(const uint8_t *d, size_t len, wdf_def *out)
{
    bwd2_chunk ch[8];
    memset(out, 0, sizeof *out);
    int n = bwd2_chunks(d, len, ch, 8);
    if (n < 3) return -1;
    if (n > 8) n = 8;
    const bwd2_chunk *c = bwd2_find(ch, n, "WDFC", 0);
    if (!c || c->size < 20) return -1;
    bwd2_name(out->name, c->data, 20);
    return parts_load(bwd2_find(ch, n, "WGEO", 0), 100, 16, &out->geo);
}

void wdf_free(wdf_def *w) { free(w->geo.part); w->geo.part = NULL; }

const char *vtf_resolve(const vtf_def *vtf, const char *t)
{
    /* "v<n> gg ss": n = 1, 3, 5; gg = ft md bk tp (ss = ft bk rt lf tp un), or fb ft / bb bk */
    static const char *const grp[] = { "ft", "md", "bk", "tp" }, *const side[] = { "ft", "bk", "rt", "lf", "tp", "un" };
    if (!vtf || strlen(t) != 8 || t[0] != 'v' || t[2] != ' ' || t[5] != ' ') return t;
    /* I76.EXE 0x487060 -> 0x487490: every part of the car's tree has the material "V1 BO DY.map" (0x47d2d0 appends
     * ".map": there is no "V1 BO DY.tmt") swapped by 0x487360 -> 0x47bb20 for the VTF's 13th .MAP name, unless that
     * name is "null" (0x487360's strncmp with 0x4a90f4); then the face keeps its own colour */
    if (!strcmp(t, "v1 bo dy")) return vtf->map[12][0] && strncmp(vtf->map[12], "null", 4) ? vtf->map[12] : t;
    int level = t[1] == '1' ? 0 : t[1] == '3' ? 1 : t[1] == '5' ? 2 : -1;
    if (level < 0) return t;
    int slot = -1;
    if (!strncmp(t + 3, "fb", 2)) slot = 24;
    else if (!strncmp(t + 3, "bb", 2)) slot = 25;
    else
        for (int g = 0; g < 4; g++)
            for (int s = 0; s < 6; s++)
                if (!strncmp(t + 3, grp[g], 2) && !strncmp(t + 6, side[s], 2)) slot = g * 6 + s;
    if (slot < 0) return t;
    /* the bumper slots are one pair for all three levels (I76.EXE 0x487060 passes the same two entries) */
    const char *r = vtf->slot[slot >= 24 ? slot : level * 26 + slot];
    return r[0] && strcmp(r, "null") ? r : "";
}

int cdf_load(const uint8_t *d, size_t len, cdf_def *out)
{
    bwd2_chunk ch[64];
    memset(out, 0, sizeof *out);
    int n = bwd2_chunks(d, len, ch, 64);
    if (n < 3 || n > 64) return -1;
    const uint8_t *names = NULL;
    size_t nnames = 0;
    for (int i = 0; i < n; i++) {
        const bwd2_chunk *c = &ch[i];
        if (!strcmp(c->tag, "NTBL") || !strcmp(c->tag, "BTBL") || !strcmp(c->tag, "STBL")) {
            names = c->data + 4;
            nnames = c->size >= 4 ? (c->size - 4) / 16 : 0;
            continue;
        }
        cdf_part *p = NULL;
        int *count = NULL, susp = !strcmp(c->tag, "SUSP");
        if (!strcmp(c->tag, "ENGN")) { p = out->engine; count = &out->nengine; }
        else if (!strcmp(c->tag, "BRAK")) { p = out->brakes; count = &out->nbrakes; }
        else if (susp) { p = out->suspension; count = &out->nsuspension; }
        if (!p || *count >= 8 || c->size < (susp ? 16u : 12u)) continue;
        p += *count;
        if (names && (size_t)*count < nnames) bwd2_name(p->name, names + (size_t)*count * 16, 16);
        p->w0 = bwd2_u32(c->data);
        p->value = bwd2_f32(c->data + 4);
        p->percent = susp ? bwd2_f32(c->data + 8) : 0;
        p->weight = bwd2_f32(c->data + (susp ? 12 : 8));
        (*count)++;
    }
    return out->nengine && out->nbrakes && out->nsuspension ? 0 : -1;
}
