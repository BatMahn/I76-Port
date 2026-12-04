#include "geo.h"

#include <stdlib.h>
#include <string.h>

#include "bwd2.h"

geo_model *geo_load(const uint8_t *d, size_t len)
{
    if (len < 36 || memcmp(d, "OEG.", 4)) return NULL;
    uint32_t nv = bwd2_u32(d + 24), nf = bwd2_u32(d + 28);
    if (nv > 100000 || nf > 100000 || 36 + (size_t)nv * 24 > len) return NULL;
    /* first pass: count corners and check bounds */
    size_t o = 36 + (size_t)nv * 24, total = 0;
    for (uint32_t f = 0; f < nf; f++) {
        if (o + 55 > len) return NULL;
        uint32_t c = bwd2_u32(d + o + 4);
        if (c < 3 || c > 64 || o + 55 + (size_t)c * 16 > len) return NULL;
        total += c;
        o += 55 + (size_t)c * 16;
    }
    if (o != len) return NULL;
    geo_model *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    m->pos = malloc((size_t)nv * 3 * sizeof(float) + 1);
    m->nrm = malloc((size_t)nv * 3 * sizeof(float) + 1);
    m->face = calloc(nf ? nf : 1, sizeof *m->face);
    m->corners = malloc((total ? total : 1) * sizeof *m->corners);
    if (!m->pos || !m->nrm || !m->face || !m->corners) { geo_free(m); return NULL; }
    bwd2_name(m->name, d + 8, 16);
    m->nvert = (int)nv;
    m->nface = (int)nf;
    for (uint32_t i = 0; i < nv * 3; i++) {
        m->pos[i] = bwd2_f32(d + 36 + (size_t)i * 4);
        m->nrm[i] = bwd2_f32(d + 36 + (size_t)nv * 12 + (size_t)i * 4);
    }
    o = 36 + (size_t)nv * 24;
    geo_corner *c = m->corners;
    for (uint32_t f = 0; f < nf; f++) {
        geo_face *gf = &m->face[f];
        gf->id = bwd2_u32(d + o);
        gf->corners = (int)bwd2_u32(d + o + 4);
        memcpy(gf->rgb, d + o + 8, 3);
        for (int k = 0; k < 4; k++) gf->plane[k] = bwd2_f32(d + o + 11 + (size_t)k * 4);
        memcpy(gf->flags, d + o + 31, 3);
        bwd2_name(gf->texture, d + o + 34, 13);
        gf->corner = c;
        o += 55;
        for (int k = 0; k < gf->corners; k++, c++, o += 16) {
            c->vertex = bwd2_u32(d + o);
            c->normal = bwd2_u32(d + o + 4);
            c->u = bwd2_f32(d + o + 8);
            c->v = bwd2_f32(d + o + 12);
            if (c->vertex >= nv || c->normal >= nv) { geo_free(m); return NULL; }
        }
    }
    return m;
}

void geo_free(geo_model *m)
{
    if (!m) return;
    free(m->pos);
    free(m->nrm);
    free(m->face);
    free(m->corners);
    free(m);
}
