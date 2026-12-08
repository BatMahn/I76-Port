/*
 * ground.c - drivable structure surfaces and the ground query (I76.EXE 0x477290; ground.h has the list of what was
 * read). The structures do not move, so each one's faces are put into the world once, when the mission is set up -
 * as 0x478e70 does for a part when its object is created (0x46b830).
 */
#include "ground.h"

#include <stdlib.h>
#include <string.h>

#include "game.h"

typedef struct {
    float n[3], d;              /* the plane, normal out of the model (0x478e70: the model's normal reversed) */
    int corners;
    const geo_corner *corner;   /* the model's corners: .vertex indexes the structure's world vertices at vbase */
    int vbase;
} gface;

typedef struct {
    float cx, cz, r;            /* 0x424250: the collision record's sphere, in x and z */
    int first, count;           /* its faces in the ground's face array, in list order */
    int ent;                    /* the game entity (ground_rebuild) */
} gstruct;

struct ground {
    gstruct *st;
    int nst;
    gface *face;
    int nface, capface;
    float *wv;                  /* world vertices of every kept part */
    int nwv, capwv;
};

/* 0x46b480 / 0x46b830: whether a part of an object of class cls gets a world mesh (collision kind 0x3000): its own
 * kind (flags & 0xf000), else the class's (3, 11 and 12: 0x3000); none for kind 0x1000, class 55 parts, parts with
 * flag bit 0, and models of fewer than three vertices */
static int part_meshed(uint32_t cls, const scene_part *p)
{
    uint32_t k = p->flags & 0xf000;
    if (!k) k = (cls == 3 || cls == 11 || cls == 12) ? 0x3000 : 0;
    if (k != 0x3000 || p->cls == 55 || (p->flags & 1)) return 0;
    return p->geo && p->geo->nvert > 2;
}

static int grow(void **p, int *cap, int need, size_t size)
{
    if (need <= *cap) return 0;
    int nc = *cap ? *cap : 256;
    while (nc < need) nc *= 2;
    void *np = realloc(*p, (size_t)nc * size);
    if (!np) return -1;
    *p = np;
    *cap = nc;
    return 0;
}

/* 0x477570 for one part: its world vertices, then each face of three or more corners (0x478e70) whose world normal
 * leans up by more than 0.4 */
static int add_part(ground *gr, const scene_part *pt)
{
    const geo_model *m = pt->geo;
    if (grow((void **)&gr->wv, &gr->capwv, (gr->nwv + m->nvert) * 3, sizeof *gr->wv)) return -1;
    int vbase = gr->nwv;
    for (int i = 0; i < m->nvert; i++) {
        const float *q = m->pos + i * 3;
        for (int k = 0; k < 3; k++)
            gr->wv[(vbase + i) * 3 + k] = pt->pos[k] + pt->r[k] * q[0] + pt->u[k] * q[1] + pt->f[k] * q[2];
    }
    gr->nwv += m->nvert;
    /* 0x478e70 lists the faces last to first; 0x477570 puts each in front of the record's list in that order, so
     * the record's list has this part's faces first to last */
    for (int i = 0; i < m->nface; i++) {
        const geo_face *fc = &m->face[i];
        if (fc->corners < 3) continue;
        float n[3];
        for (int k = 0; k < 3; k++) n[k] = -(pt->r[k] * fc->plane[0] + pt->u[k] * fc->plane[1] + pt->f[k] * fc->plane[2]);
        if (!(n[1] > 0.4f)) continue;                     /* 0x477570: face +8 over 0x3ecccccd */
        if (grow((void **)&gr->face, &gr->capface, gr->nface + 1, sizeof *gr->face)) return -1;
        gface *f = &gr->face[gr->nface++];
        const float *v0 = gr->wv + (vbase + fc->corner[0].vertex) * 3;
        memcpy(f->n, n, sizeof n);
        f->d = -(v0[0] * n[0] + v0[1] * n[1] + v0[2] * n[2]);
        f->corners = fc->corners;
        f->corner = fc->corner;
        f->vbase = vbase;
    }
    return 0;
}

/* 0x4774e0 / 0x477510: an object's surface list - depth first through its parts, each part's faces put in front, so
 * the last part's come first; for a bridge (class 12) only parts of class 13. Appended to the face array; its
 * sphere from the object's present bounds. -1 when out of memory */
static int add_object(ground *gr, const game *g, int ent, gstruct *s)
{
    const game_entity *e = &g->ent[ent];
    uint32_t cls = e->def->cls;
    float centre[3], radius;
    s->first = gr->nface;
    s->count = 0;
    s->ent = ent;
    if (scene_object_bounds(g->scn, e->scene_id, centre, &radius)) return 0;
    for (int k = scene_object_models(g->scn, e->scene_id) - 1; k >= 0; k--) {
        scene_part pt;
        if (scene_object_piece(g->scn, e->scene_id, k, &pt) || !part_meshed(cls, &pt)) continue;
        if (cls == 12 && pt.cls != 13) continue;
        if (add_part(gr, &pt)) return -1;
    }
    s->count = gr->nface - s->first;
    s->cx = e->pos[0] + e->right[0] * centre[0] + e->up[0] * centre[1] + e->fwd[0] * centre[2];
    s->cz = e->pos[2] + e->right[2] * centre[0] + e->up[2] * centre[1] + e->fwd[2] * centre[2];
    s->r = radius;
    return 0;
}

ground *ground_new(game *g)
{
    ground *gr = calloc(1, sizeof *gr);
    if (!gr) return NULL;
    gr->st = calloc((size_t)g->nent + 1, sizeof *gr->st);
    if (!gr->st) { free(gr); return NULL; }
    /* 0x477200 puts each new structure in front of the list: the last created is asked first */
    for (int i = g->nent - 1; i >= 0; i--) {
        const game_entity *e = &g->ent[i];
        uint32_t cls = e->def->cls;
        if (e->has_car || e->vehicle || e->scene_id < 0 || cls < 11 || cls > 13) continue;   /* 0x477600 */
        gstruct *s = &gr->st[gr->nst];
        if (add_object(gr, g, i, s)) { ground_free(gr); return NULL; }
        if (!s->count) continue;                          /* 0x4774e0: an empty list is not kept */
        gr->nst++;
    }
    return gr;
}

void ground_rebuild(ground *gr, game *g, int ent)
{
    /* 0x46b280 after a part's state changed (0x430900 ...): 0x4775c0 frees the object's surface list, 0x4774e0 builds
     * it again from the parts' new meshes (0x46b480 -> 0x46b830 -> 0x478e70) and the record's sphere is set again
     * (0x42eb90 / 0x42e9f0). Only an object already on the list at 0x5773bc is asked (0x477200 put it there at its
     * creation, and nothing else does); its old faces stay unused in the arrays */
    for (int i = 0; gr && i < gr->nst; i++)
        if (gr->st[i].ent == ent) {
            gstruct s;
            if (add_object(gr, g, ent, &s)) return;       /* out of memory: the old list stays */
            gr->st[i] = s;
            return;
        }
}

void ground_free(ground *gr)
{
    if (!gr) return;
    free(gr->st);
    free(gr->face);
    free(gr->wv);
    free(gr);
}

int ground_count(const ground *gr, int *faces)
{
    if (faces) *faces = gr ? gr->nface : 0;
    return gr ? gr->nst : 0;
}

/* 0x479340: is (x, z) inside the face's outline seen from above. The corners must lie on both sides of the point in
 * x and in z; then each edge crossing the line z is put left or right of the point - one crossing on each side is
 * inside (the faces are convex), two on one side outside; on an edge counts as inside. Edges are walked from
 * (last, first) back to (first, second) */
static int inside_xz(const ground *gr, const gface *f, float x, float z)
{
    const float *wv = gr->wv + f->vbase * 3;
    int bits = 0, left = 0, right = 0;
    for (int k = f->corners - 1; k >= 0 && bits != 15; k--) {
        const float *p = wv + f->corner[k].vertex * 3;
        bits |= p[0] > x ? 2 : 1;
        bits |= z < p[2] ? 8 : 4;
    }
    if (bits != 15) return 0;
    const float *c = wv + f->corner[0].vertex * 3;
    for (int k = f->corners - 1; k >= 0; k--) {
        const float *p = wv + f->corner[k].vertex * 3;
        int side;
        if (p[2] < z && c[2] < z) goto next;
        if (p[2] > z && c[2] > z) goto next;
        if (p[2] == z && c[2] == z) return !((p[0] < x && c[0] < x) || (p[0] > x && c[0] > x));
        if (p[2] == z) goto next;
        if (p[0] < x && c[0] < x) side = -1;
        else if (p[0] > x && c[0] > x) side = 1;
        else {
            float t = (c[0] - p[0]) / (c[2] - p[2]) * (z - p[2]) - x + p[0];
            if (t < 0) side = -1;
            else if (!(t > 0)) return 1;
            else side = 1;
        }
        if (side < 0) {
            if (left) return 0;
            if (right) return 1;
            left = 1;
        } else {
            if (right) return 0;
            if (left) return 1;
            right = 1;
        }
    next:
        c = p;
    }
    return 0;
}

/* 0x477620: the first face of the structure whose outline holds (x, z): its height there (0x479140) and normal */
static int structure_at(const ground *gr, const gstruct *s, float x, float z, float *h, float n[3])
{
    for (int i = s->first; i < s->first + s->count; i++) {
        const gface *f = &gr->face[i];
        if (!inside_xz(gr, f, x, z)) continue;
        *h = -(f->n[0] * x + f->n[2] * z + f->d) / f->n[1];
        memcpy(n, f->n, sizeof f->n);
        return 1;
    }
    return 0;
}

void ground_at(const ground *gr, const game *g, float x, float y, float z, float *height, float normal[3])
{
    int near = 0, below = 0;
    float near_h = 0, below_h = 0, near_n[3] = { 0 }, below_n[3] = { 0 };
    for (int i = 0; gr && i < gr->nst; i++) {
        const gstruct *s = &gr->st[i];
        float dx = x - s->cx, dz = z - s->cz, h, n[3];
        if (s->r * s->r < dz * dz + dx * dx) continue;
        if (!structure_at(gr, s, x, z, &h, n)) continue;
        /* none within 3 yet: the highest below y */
        if (!near && y > h && (!below || below_h < h)) { below = 1; below_h = h; memcpy(below_n, n, sizeof n); }
        /* the highest within 3 of y */
        if (h + 3.0f > y && h - 3.0f < y && (!near || near_h < h)) { near = 1; near_h = h; memcpy(near_n, n, sizeof n); }
    }
    if (near) {
        *height = near_h;
        if (normal) memcpy(normal, near_n, sizeof near_n);
    } else if (below) {
        *height = below_h;
        if (normal) memcpy(normal, below_n, sizeof below_n);
    } else {
        *height = msn_height(g->msn, x, z);
        if (normal) msn_normal(g->msn, x, z, normal);
    }
}
