/*
 * gunmodel.c - the fixed guns' models on the cars (gunmodel.h; I76.EXE 0x486db0 / 0x493c10 / 0x493c90).
 */
#include "gunmodel.h"

#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "game.h"
#include "i76fs.h"
#include "scene.h"

/* 0x4527c0(out, a, b): a's frame placed in b's */
static void mul(float out[12], const float a[12], const float b[12])
{
    float o[12];
    for (int i = 0; i < 4; i++)
        for (int c = 0; c < 3; c++)
            o[i * 3 + c] = a[i * 3] * b[c] + a[i * 3 + 1] * b[3 + c] + a[i * 3 + 2] * b[6 + c] + (i == 3 ? b[9 + c] : 0.0f);
    memcpy(out, o, sizeof o);
}

int gunmodel_add(game *g, int ent, const char *gdf, int type, const float hard[12])
{
    /* 0x486e2a: the jump table 0x486f68 - type 1 the first triple of group pointers (0x486e3e), type 2 the second
     * (0x486e44), type 5 the fourth (0x486e50); type 4 (0x486e56) builds nothing (0x486e5a) */
    if ((type != 1 && type != 2 && type != 5) || !g->scn || ent < 0 || ent >= g->nent || g->ent[ent].scene_id < 0) return 0;
    size_t len = 0;
    uint8_t *data = i76fs_read(g->fs, gdf, &len);
    if (!data) return 0;
    bwd2_chunk ch[16];
    int n = bwd2_chunks(data, len, ch, 16);
    const bwd2_chunk *c = n > 0 ? bwd2_find(ch, n > 16 ? 16 : n, "GGEO", 0) : NULL;
    uint32_t parts = c && c->size >= 4 ? bwd2_u32(c->data) : 0;
    if (!c || parts == 0 || parts > 16 || c->size < 4 + (size_t)parts * 12 * 100) { free(data); return 0; }
    /* 0x493c10: group k's records start at 4 + k x parts x 100; the full-detail group of the type */
    const uint8_t *grp = c->data + 4 + (size_t)(type == 5 ? 3 : type - 1) * 3 * parts * 100;
    float frame[16][12];
    char names[16][9];
    int placed = 0, id = g->ent[ent].scene_id;
    for (uint32_t k = 0; k < parts; k++) {
        const uint8_t *p = grp + k * 100;
        char parent[9];
        bwd2_objname(names[k], p);
        bwd2_objname(parent, p + 56);
        float m[12];
        for (int j = 0; j < 12; j++) m[j] = bwd2_f32(p + 8 + 4 * j);
        /* 0x493c90: a part's parent is the record of that name before it, or W+8 ("world") - the hardpoint's frame */
        const float *up = hard;
        for (uint32_t q = 0; q < k; q++)
            if (!strcmp(names[q], parent)) { up = frame[q]; break; }
        mul(frame[k], m, up);
        if (!names[k][0] || !strcmp(names[k], "null")) continue;
        int at = scene_object_add_model(g->scn, id, names[k], frame[k], frame[k] + 3, frame[k] + 6, frame[k] + 9);
        /* drawn only: the shots and the collisions keep the car's own parts (ASSUMPTIONS.md) */
        if (at >= 0 && !scene_object_model_visual(g->scn, id, at)) placed++;
        if (at >= 0) {
            /* fidrender: 0x493c90 makes each part's entity from the first group and names the model of level L from
             * group L (0x47d700(entity, name, 0, L)); its parent W+8 being of class 0x32, level 2's name is given to
             * level 3 as well (0x493e2b) */
            char lv[4][9];
            const char *nl[4];
            for (int L = 0; L < 3; L++) bwd2_objname(lv[L], grp + (size_t)L * parts * 100 + k * 100);
            memcpy(lv[3], lv[2], sizeof lv[3]);
            for (int L = 0; L < 4; L++) nl[L] = lv[L];
            scene_object_model_levels(g->scn, id, at, nl);
        }
    }
    free(data);
    return placed;
}

/* fidrender: which models each weapon added (gunmodel.h) */
typedef struct { int ent, j, first, count; float hard[12]; } gun_range;
static const struct game *rg;
static gun_range *rng;
static int nrng, caprng;

void gunmodel_note(game *g, int ent, int j, int first, const float hard[12])
{
    if (!g->scn || ent < 0 || ent >= g->nent || g->ent[ent].scene_id < 0) return;
    if (rg != g) { rg = g; nrng = 0; }
    int count = scene_object_models(g->scn, g->ent[ent].scene_id) - first;
    for (int i = 0; i < nrng; i++)
        if (rng[i].ent == ent && rng[i].j == j) { rng[i] = rng[--nrng]; break; }   /* the car's weapons made again */
    if (count <= 0) return;
    if (nrng == caprng) {
        int cap = caprng ? caprng * 2 : 64;
        gun_range *p = realloc(rng, (size_t)cap * sizeof *p);
        if (!p) return;
        rng = p;
        caprng = cap;
    }
    gun_range *r = &rng[nrng++];
    r->ent = ent;
    r->j = j;
    r->first = first;
    r->count = count;
    memcpy(r->hard, hard, sizeof r->hard);
}

int gunmodel_get(const game *g, int ent, int j, int *first, float hard[12])
{
    if (rg != g) return 0;
    for (int i = 0; i < nrng; i++)
        if (rng[i].ent == ent && rng[i].j == j) {
            *first = rng[i].first;
            memcpy(hard, rng[i].hard, sizeof rng[i].hard);
            return rng[i].count;
        }
    return 0;
}
