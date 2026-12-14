/*
 * dash.c - the original's camera views and its 3D in-car dashboard (dash.h). Each function names the I76.EXE function
 * it follows; docs/DECOMP.md "Camera views and the 3D dashboard" has the reading.
 *
 * Matrices are I76.EXE's: rows right, up, forward and a position; m_mul(a, b) is 0x4527c0(out, a, b) - a point is taken
 * through a, then through b.
 */
#include "dash.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "defs.h"
#include "geo.h"
#include "hands.h"
#include "input.h"
#include "proj.h"
#include "scene.h"
#include "sfx.h"
#include "tex.h"

typedef struct { float r[3], u[3], f[3], p[3]; } mat;

#define DEG 0.0174533f       /* 0x4a5020 */
#define PI_F 3.14159274f
#define TWO_PI 6.28318548f   /* 0x4a504c */

#define DASH_PANELS 6

typedef struct {
    char model[9];
    mat  local;       /* in the car: group 0's tree (0x485b80 builds the entities from it) */
    int  hidden;      /* entity flag 1 (0x42e2d0): the other resolution's panel, the zoomed reticle */
    int  lo, hi, retc6, retc1;
    uint32_t cls;     /* group 0's class: 0x1d the inside mirror (0x471060), 0x1f the steering wheel (0x4342f0) */
} dash_part;

/* the update functions 0x4a8478 holds */
enum { U_NONE, U_COCKPIT /* 0x404520 */, U_BINOC /* 0x404c60 */, U_TRACK /* 0x403be0 */, U_DEATH /* 0x403540 */,
       U_FIXED /* 0x4055e0 */, U_HOOD /* 0x405190 */, U_SIDE /* 0x405c70 */, U_OVER /* 0x406340 */,
       U_ENEMY /* 0x406560 */, U_TARGET /* 0x406a60 */, U_SHOT /* 0x406e80 */ };

#define CAM_STACK 8     /* 0x58c4e0: 8 saved cameras, 0x4a86e0 the top (8: empty; a push takes it down) */

/* 0x4a8478 .. 0x4a86df: the camera as the stack keeps it (0x9a dwords a copy) */
typedef struct {
    int   upd, cockpit, kind;            /* 0x4a8478, 0x4a847c, 0x4a8480 */
    float fov, zoom;                     /* the camera record 0x4a8488 (0x43c8a0's field of view, +0x34 the zoom) */
    int   follow;                        /* 0x4a8660: the followed object (entity index; a shot's handle for U_SHOT) */
    float height;                        /* 0x4a866c (the overview) */
    float c_pitch, c_yaw, c_roll, c_dist;   /* 0x4a8670, 0x4a8674, 0x4a8678, 0x4a867c */
    float s_pitch, s_yaw, s_roll, s_dist;   /* their followers 0x4a8680, 0x4a8684, 0x4a8688, 0x4a868c */
    float off[3];                        /* 0x4a8690 */
    float q_target[4], q_cur[4];         /* 0x4a869c, 0x4a86ac */
    float pitch_t, pitch, yaw_t, yaw, roll_t, roll;   /* 0x4a86bc .. 0x4a86d0 */
    mat   cam;                           /* where 0x43cf00 last put the camera */
    int   placed;
} cam_rec;

#define WHEEL_FRAMES 64

struct dash {
    game *g;
    int   player, scene_id, ok;
    dash_part *part;
    int   npart, nhidden, drawn, lo;
    /* VLOC (0x4857d0): 0x28 the eye (+0x398), 0x23 / 0x24 the needles (+0x3f8 / +0x3fc) */
    int   has_eye, has_speed, has_rpm;
    mat   eye, speed_base, rpm_base;
    float speed_angle, rpm_angle;    /* the needles' records +0x44 (radians) */
    /* the view */
    int   view, dash3d, by_key, last_outside;   /* the last code set, 0x5e14d8, 0x581ebc, 0x581ec0 */
    cam_rec c, stack[CAM_STACK];
    int   sp;                                   /* 0x4a86e0 */
    /* the axes 0x480290 fills (INPUT.MAP): pilot_yaw_delta / pitch / roll (0x4def70 / 78 / 80; the glances write
     * them too), track_distance / pitch_delta / yaw_delta (0x4def8c / 94 / 9c), zoom_factor (0x4defa4, 16.16),
     * overview_zoom_delta (0x4defbc); the glances' flags (0x4def87 .. 0x4def8b) */
    int   ax_yaw, ax_pitch, ax_roll, ax_dist, ax_tpitch, ax_tyaw, ax_zoom, ax_ozoom;
    int   gl_left, gl_right, gl_up, gl_down, gl_target;
    int   gstate, prev_kind, aside, bin_yaw;    /* 0x4e9254, 0x4e9240, 0x4d4b90, 0x4e9238 */
    int   zoomed;                               /* 0x550638: the zoomed reticle shown (0x428810) */
    int   controls_off, was_dead;               /* 0x4df024 cleared by a death (0x480680) */
    /* 0x470d40's followers */
    float sway[3];
    /* the kind 4 / 8 views: 0x4ed89c the timer, 0x4ed8a0 / 0x4ed8b8 the two places, 0x4ed8e0 the shot's matrix */
    float timer, own[3], tgt[3];
    mat   shot_m;
    /* the dashboard's live textures */
    tex_image panel[DASH_PANELS];
    char  panel_name[DASH_PANELS][16];
    tex_image *wheel[WHEEL_FRAMES];   /* zswls101.tmt's entries */
    int   nwheel, wheel_frame, wheel_target;   /* 0x4342f0's record: +4 the frame, +8 the target (from 9) */
    /* the rear-view mirror (0x471060 / 0x471390) */
    int   mirror_part, mirror_on;                /* the class 0x1d part, 0x4dd928 */
    hands hands;                                 /* hands.c: the class 0x20 / 0x21 parts (0x433810) */
    char  mirror_name[16];                       /* its texture (zmiri101) */
    tex_image *mirror_art;                       /* the texture as loaded (0x5e2ab0's copy) */
    tex_image mirror_tex;                        /* what the part shows: the view behind with the art over it */
    swr_target *mirror_t;
    int   mirror_drawn;
    int   mirror_mode;                           /* cockpit: the option byte 0x5e14dd (0 off, 1 objects only, 2 all) */
    const hud *hd;
};

/* ---- matrices ---- */

static const mat ident = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 0 } };

static void v_through(const mat *m, const float v[3], float o[3])
{
    for (int i = 0; i < 3; i++) o[i] = v[0] * m->r[i] + v[1] * m->u[i] + v[2] * m->f[i];
}

/* 0x4527c0 */
static mat m_mul(const mat *a, const mat *b)
{
    mat o;
    v_through(b, a->r, o.r);
    v_through(b, a->u, o.u);
    v_through(b, a->f, o.f);
    v_through(b, a->p, o.p);
    for (int i = 0; i < 3; i++) o.p[i] += b->p[i];
    return o;
}

static mat m_from(const float r[3], const float u[3], const float f[3], const float p[3])
{
    mat m;
    memcpy(m.r, r, sizeof m.r);
    memcpy(m.u, u, sizeof m.u);
    memcpy(m.f, f, sizeof m.f);
    memcpy(m.p, p, sizeof m.p);
    return m;
}

/* 0x426eb0 / 0x426b60's needle turn and 0x4518e0's first factor: right (c, 0, -s), forward (s, 0, c) */
static mat rot_y(float a)
{
    mat m = ident;
    float s = sinf(a), c = cosf(a);
    m.r[0] = c; m.r[2] = -s;
    m.f[0] = s; m.f[2] = c;
    return m;
}
/* 0x4518e0's second: up (0, c, s), forward (0, -s, c) */
static mat rot_x(float a)
{
    mat m = ident;
    float s = sinf(a), c = cosf(a);
    m.u[1] = c; m.u[2] = s;
    m.f[1] = -s; m.f[2] = c;
    return m;
}
/* 0x4518e0's third: right (c, s, 0), up (-s, c, 0) */
static mat rot_z(float a)
{
    mat m = ident;
    float s = sinf(a), c = cosf(a);
    m.r[0] = c; m.r[1] = s;
    m.u[0] = -s; m.u[1] = c;
    return m;
}

static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross3(const float a[3], const float b[3], float o[3])
{
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}
static void norm3(float v[3])
{
    float l = sqrtf(dot3(v, v));
    if (l > 0) for (int i = 0; i < 3; i++) v[i] /= l;
}

/* ---- quaternions (x, y, z, w): 0x451ce0 from a matrix, 0x451bb0 to one, 0x451eb0 slerp ---- */

static void q_from(const mat *m, float q[4])
{
    const float M[9] = { m->r[0], m->r[1], m->r[2], m->u[0], m->u[1], m->u[2], m->f[0], m->f[1], m->f[2] };
    float tr = M[0] + M[4] + M[8];
    if (tr > 0) {
        float s = sqrtf(tr + 1.0f), k = 0.5f / s;
        q[3] = s * 0.5f;
        q[0] = (M[7] - M[5]) * k;
        q[1] = (M[2] - M[6]) * k;
        q[2] = (M[3] - M[1]) * k;
        return;
    }
    /* the largest diagonal term, then the next two in turn (0x4db288: 1, 2, 0) */
    static const int nxt[3] = { 1, 2, 0 };
    int i = 0;
    if (M[4] > M[0]) i = 1;
    if (M[8] > M[i * 4]) i = 2;
    int j = nxt[i], k = nxt[j];
    float s = sqrtf(M[i * 4] - M[j * 4] - M[k * 4] + 1.0f);
    q[i] = s * 0.5f;
    s = 0.5f / s;
    q[3] = (M[k * 3 + j] - M[j * 3 + k]) * s;
    q[j] = (M[j * 3 + i] + M[i * 3 + j]) * s;
    q[k] = (M[k * 3 + i] + M[i * 3 + k]) * s;
}

static mat q_mat(const float q[4])
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    mat m = ident;
    m.r[0] = 1 - 2 * (y * y + z * z); m.r[1] = 2 * (x * y - z * w); m.r[2] = 2 * (x * z + y * w);
    m.u[0] = 2 * (x * y + z * w); m.u[1] = 1 - 2 * (x * x + z * z); m.u[2] = 2 * (y * z - x * w);
    m.f[0] = 2 * (x * z - y * w); m.f[1] = 2 * (y * z + x * w); m.f[2] = 1 - 2 * (x * x + y * y);
    return m;
}

static void q_slerp(const float a[4], const float b[4], float t, float out[4])
{
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], o[4];
    if (d + 1.0f > 0.0001f) {
        float s0, s1;
        if (1.0f - d > 0.0001f) {
            float ang = atan2f(sqrtf(1.0f - d * d), d), inv = 1.0f / sinf(ang);
            s0 = sinf((1.0f - t) * ang) * inv;
            s1 = sinf(t * ang) * inv;
        } else {
            s0 = 1.0f - t;
            s1 = t;
        }
        for (int i = 0; i < 4; i++) o[i] = a[i] * s0 + b[i] * s1;
    } else {
        /* opposite: toward a quarter turn of a (0x45201b) */
        float p[4] = { -a[1], a[0], a[3], a[2] }, s0 = sinf((1.0f - t) * 1.5707964f), s1 = sinf(t * 1.5707964f);
        for (int i = 0; i < 4; i++) o[i] = a[i] * s0 + p[i] * s1;
    }
    float l2 = o[0] * o[0] + o[1] * o[1] + o[2] * o[2] + o[3] * o[3];
    if (fabsf(1.0f - l2) > 0.0001f) {
        float k = (float)(0.9999 / sqrt((double)l2));   /* 0x4a60d8 */
        for (int i = 0; i < 4; i++) o[i] *= k;
    }
    memcpy(out, o, sizeof o);
}

/* 0x403ae0: the car's heading alone, from its forward row's x and z */
static void heading_q(const game_entity *e, float q[4])
{
    float a = e->fwd[2], b = e->fwd[0];
    float l2 = a * a + b * b;
    if (l2 < 0.001f) { a = e->right[0]; b = e->right[2]; }
    else { float k = 1.0f / sqrtf(l2); a *= k; b *= k; }
    mat h = ident;
    h.r[0] = a; h.r[2] = -b;
    h.f[0] = b; h.f[2] = a;
    q_from(&h, q);
}

/* the follower used by every camera here: toward the target at rate x dt, snapped when within 0.005 or when rate x
 * dt is outside 0 .. 0.95 */
static float follow(float cur, float target, float dt, float rate)
{
    float k = dt * rate;
    if (k < 0 || k > 0.95f) return target;
    float d = target - cur;
    if (fabsf(d) < 0.005f) return target;
    return cur + d * dt * rate;
}

/* ---- loading ---- */

static int geo_has_tex(const geo_model *g, const char *name)
{
    for (int f = 0; f < g->nface; f++)
        if (!strcmp(g->face[f].texture, name)) return 1;
    return 0;
}

dash *dash_new(game *g, int dash3d)
{
    if (!g || g->player < 0) return NULL;
    const game_entity *e = &g->ent[g->player];
    dash *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->g = g;
    d->player = g->player;
    d->scene_id = e->scene_id;
    d->dash3d = dash3d != 0;
    d->mirror_part = -1;
    char file[32];
    size_t len = 0, l2 = 0;
    snprintf(file, sizeof file, "%s.vcf", e->def->name);
    uint8_t *vc = i76fs_read(g->fs, file, &len);
    vcf_def vcf;
    if (!vc || vcf_load(vc, len, &vcf)) { free(vc); free(d); return NULL; }
    free(vc);
    uint8_t *vd = i76fs_read(g->fs, vcf.vdf, &l2);
    vdf_def vdf;
    if (!vd || vdf_load(vd, l2, &vdf)) { free(vd); free(d); return NULL; }
    /* VLOC records (0x4857d0): u32 type, then right, up, forward, position */
    int n = bwd2_chunks(vd, l2, NULL, 0);
    bwd2_chunk *ch = n > 0 ? calloc((size_t)n, sizeof *ch) : NULL;
    if (ch) {
        bwd2_chunks(vd, l2, ch, n);
        for (int i = 0; i < n; i++) {
            if (strcmp(ch[i].tag, "VLOC") || ch[i].size < 52) continue;
            const uint8_t *p = ch[i].data;
            float v[12];
            for (int k = 0; k < 12; k++) v[k] = bwd2_f32(p + 4 + k * 4);
            mat m = m_from(v, v + 3, v + 6, v + 9);
            switch (bwd2_u32(p)) {
            case 0x28: d->eye = m; d->has_eye = 1; break;          /* player only: +0x398 */
            case 0x23: d->speed_base = m; d->has_speed = 1; break; /* +0x3f8 (0x4263b0 keeps the matrix) */
            case 0x24: d->rpm_base = m; d->has_rpm = 1; break;     /* +0x3fc */
            default: break;                                        /* 0x26 headlight mask, 0x2a +0x12c: not here */
            }
        }
        free(ch);
    }
    free(vd);
    /* group 16 (detail level 4) models at group 0's places */
    const def_parts *t = &vdf.geo;
    if (t->ngroups > 16) {
        d->part = calloc((size_t)t->nparts + 1, sizeof *d->part);
        const def_part *g0 = t->part, *g16 = t->part + (size_t)16 * (size_t)t->nparts;
        for (int i = 0; d->part && i < t->nparts; i++) {
            if (!g16[i].name[0] || !strcmp(g16[i].name, "null")) continue;
            dash_part *dp = &d->part[d->npart];
            snprintf(dp->model, sizeof dp->model, "%s", g16[i].name);
            dp->cls = g0[i].cls;
            mat m = m_from(g0[i].right, g0[i].up, g0[i].fwd, g0[i].pos);
            const char *parent = g0[i].parent;
            for (int depth = 0; depth < 16 && parent[0] && strcmp(parent, "world") && strcmp(parent, "null"); depth++) {
                int k = 0;
                for (; k < t->nparts; k++)
                    if (!strcmp(g0[k].name, parent)) break;
                if (k == t->nparts) break;
                mat pm = m_from(g0[k].right, g0[k].up, g0[k].fwd, g0[k].pos);
                m = m_mul(&m, &pm);
                parent = g0[k].parent;
            }
            dp->local = m;
            /* which panels the model shows: 0x426410 / 0x4561f0 / 0x42dc00 find the parts by these names */
            snprintf(file, sizeof file, "%s.geo", dp->model);
            size_t gl = 0;
            uint8_t *gd = i76fs_read(g->fs, file, &gl);
            geo_model *gm = gd ? geo_load(gd, gl) : NULL;
            free(gd);
            if (gm) {
                dp->lo = geo_has_tex(gm, "zsy_320") || geo_has_tex(gm, "zcm_320") || geo_has_tex(gm, "zbk_320") || geo_has_tex(gm, "zbks_320");
                dp->hi = geo_has_tex(gm, "zsy_") || geo_has_tex(gm, "zcm_") || geo_has_tex(gm, "zbk_") || geo_has_tex(gm, "zbks_");
                dp->retc6 = geo_has_tex(gm, "zretc_6");
                dp->retc1 = geo_has_tex(gm, "zretc_1");
                /* 0x471060: the inside mirror (class 0x1d) shows the first texture its level-4 model names */
                if (dp->cls == 0x1d && d->mirror_part < 0)
                    for (int f = 0; f < gm->nface; f++)
                        if (gm->face[f].texture[0]) {
                            snprintf(d->mirror_name, sizeof d->mirror_name, "%s", gm->face[f].texture);
                            d->mirror_part = d->npart;
                            break;
                        }
                hands_part(&d->hands, g->fs, dp->cls, gm, (float)g->time);   /* 0x433810 */
                geo_free(gm);
            }
            d->npart++;
        }
    }
    vdf_free(&vdf);
    /* the steering wheel's pictures: zswls101.tmt's entries (0x434430 shows entry +4 of 0x4342f0's record) */
    uint8_t *tm = i76fs_read(g->fs, "zswls101.tmt", &len);
    if (tm) {
        char names[WHEEL_FRAMES][9];
        int k = tex_tmt(tm, len, names, WHEEL_FRAMES);
        for (int i = 0; i < k && i < WHEEL_FRAMES; i++) d->wheel[d->nwheel++] = tex_load(g->fs, names[i]);
        free(tm);
    }
    d->wheel_frame = d->wheel_target = 9;
    /* the mirror's picture (0x471060: 0x47dfc0 on the texture's name) */
    if (d->mirror_part >= 0) {
        d->mirror_art = tex_load(g->fs, d->mirror_name);
        if (!d->mirror_art || d->mirror_art->w <= 0 || d->mirror_art->h <= 0) { tex_free(d->mirror_art); d->mirror_art = NULL; d->mirror_part = -1; }
    }
    if (d->mirror_art) {
        d->mirror_t = swr_new(d->mirror_art->w, d->mirror_art->h);
        d->mirror_tex.w = d->mirror_art->w;
        d->mirror_tex.h = d->mirror_art->h;
        d->mirror_tex.pix = calloc((size_t)d->mirror_art->w * (size_t)d->mirror_art->h, 1);
        if (!d->mirror_t || !d->mirror_tex.pix) d->mirror_part = -1;
    }
    /* no eye (vxcargo, vxtanker): 0x404520 would leave the camera where it was - no cockpit at all here */
    d->ok = d->has_eye;
    if (!d->ok) { dash_free(d); return NULL; }
    /* 0x403360(1): the camera's state as a mission starts (the far distance: the mission's, the "far view" option
     * taken as on), then the view 0x19 */
    d->sp = CAM_STACK;
    d->gstate = 2;                          /* 0x4e9254's starting value */
    d->c.cockpit = 1;
    d->c.kind = 0;
    d->c.fov = 1.5707964f;
    d->c.zoom = 1.0f;
    d->c.c_pitch = d->c.s_pitch = 0.523599f;    /* 0x3f060a92 */
    d->c.c_dist = d->c.s_dist = 5.5f;
    d->ax_dist = -1;                        /* track_distance not given: the followers' starting 5.5 (ASSUMPTIONS.md) */
    d->lo = -1;
    /* 0x471060: the mirror is on when the option asks for one (taken as on), and its part hidden when it is off */
    d->mirror_on = d->mirror_part >= 0;
    d->mirror_mode = 2;                     /* cockpit: no option given - the full view (ASSUMPTIONS.md) */
    dash_set_view(d, g, DASH_START);
    g->hands = &d->hands;                   /* handgun.c: the arms the hand guns go with (0x433810's records) */
    return d;
}

void dash_free(dash *d)
{
    if (!d) return;
    if (d->g && d->g->scn) scene_hide(d->g->scn, d->scene_id, 0);
    if (d->g && d->g->hands == &d->hands) d->g->hands = NULL;
    for (int i = 0; i < DASH_PANELS; i++) free(d->panel[i].pix);
    for (int i = 0; i < d->nwheel; i++) tex_free(d->wheel[i]);
    hands_free(&d->hands);
    tex_free(d->mirror_art);
    free(d->mirror_tex.pix);
    swr_free(d->mirror_t);
    free(d->part);
    free(d);
}

/* ---- the views ---- */

int dash_code(const char *name)
{
    /* GAMEKEY.MAP's names (0x4e6da0) for the views */
    static const struct { const char *name; int code; } tab[] = {
        { "COCKPIT_VIEW", 1 }, { "FREEEYE_VIEW", 2 }, { "CHASE_VIEW", 3 }, { "OVER_VIEW", 4 }, { "TRACK_VIEW", 5 },
        { "PRESET_VIEW_1", 0x0d }, { "PRESET_VIEW_2", 0x0e }, { "PRESET_VIEW_3", 0x0f }, { "PRESET_VIEW_4", 0x10 },
        { "PRESET_VIEW_5", 0x11 }, { "PRESET_VIEW_6", 0x12 }, { "PRESET_VIEW_7", 0x13 }, { "PRESET_VIEW_8", 0x14 },
        { "PRESET_VIEW_9", 0x15 }, { "PRESET_VIEW_10", 0x16 }, { "PRESET_VIEW_11", 0x17 }, { "PRESET_VIEW_12", 0x18 },
        { "TOGGLE_REARVIEW", 0x0b },
    };
    for (size_t i = 0; i < sizeof tab / sizeof tab[0]; i++)
        if (!strcmp(tab[i].name, name)) return tab[i].code;
    return -1;
}

/* the look's targets from the pilot's axes */
static void look_from_axes(dash *d)
{
    d->c.pitch_t = (float)d->ax_pitch * DEG;
    d->c.yaw_t = (float)d->ax_yaw * DEG;
    d->c.roll_t = (float)d->ax_roll * DEG;
}

/* the stack (0x58c4e0, top 0x4a86e0, 8 when empty): a push takes the top down and saves the camera there (0x406450,
 * 0x406950, 0x406d40: only with the top at 1 or more); a pop takes the camera back from the top and moves the top up
 * (only below 8), then sets the look's targets from the axes */
static int cam_push(dash *d)
{
    if (d->sp < 1) return -1;
    d->stack[--d->sp] = d->c;
    return 0;
}
static int cam_pop(dash *d)
{
    if (d->sp >= CAM_STACK) return -1;
    d->c = d->stack[d->sp++];
    look_from_axes(d);
    return 0;
}
/* the first step of every setup but 0x406450 / 0x406950 / 0x406d40: leaving a kind 4 view takes back the camera it saved */
static void leave_kind4(dash *d)
{
    if (d->c.kind == 4) cam_pop(d);
}

/* 0x451ce0 of the followed object's matrix as both heading quaternions (0x4a86ac, 0x4a869c) */
static void q_from_entity(dash *d, const game_entity *e)
{
    mat m = m_from(e->right, e->up, e->fwd, e->pos);
    q_from(&m, d->c.q_cur);
    memcpy(d->c.q_target, d->c.q_cur, sizeof d->c.q_cur);
}

/* the fixed camera setups: 0x405450 (PRESET_VIEW_3), 0x405ee0 (8), 0x406070 (9) - update 0x4055e0 - and 0x405b10 (6),
 * 0x405d80 (7) - update 0x405c70 */
static void set_fixed(dash *d, const game_entity *e, float pitch, float yaw)
{
    leave_kind4(d);
    d->c.fov = 1.5707964f;                    /* 0x3fc90fda */
    d->c.follow = d->player;
    d->c.cockpit = 0;
    d->c.kind = 1;
    q_from_entity(d, e);
    d->c.s_pitch = pitch;                     /* 0x4a8680 */
    d->c.s_yaw = yaw;                         /* 0x4a8684 */
    d->c.upd = U_FIXED;
}
static void set_side(dash *d, float yaw, float z)
{
    leave_kind4(d);
    d->c.fov = 1.5707964f;
    d->c.follow = d->player;
    d->c.cockpit = 0;
    d->c.kind = 1;
    d->c.s_pitch = 0;                         /* 0x4a8680 */
    d->c.s_yaw = yaw;                         /* 0x4a8684 */
    d->c.c_roll = 0;                          /* 0x4a8678 (0x4a8688, the roll 0x405c70 reads, is never written: 0) */
    d->c.off[0] = -1.5f;                      /* 0x4a8690 = 0xbfc00000 */
    d->c.off[1] = 0;
    d->c.off[2] = z;                          /* 0x4a8698: 0.2 (0x3e4ccccd) or -0.25 (0xbe800000) */
    d->c.upd = U_SIDE;
}
/* 0x406450 / 0x406950: the radar's target needed; from another kind the camera is pushed first (refused when the
 * stack is full) */
static int set_kind4(dash *d, const game *g, int upd)
{
    if (proj_radar_target(g, d->player) < 0) return 1;
    if (d->c.kind != 4 && cam_push(d)) return 1;
    d->c.fov = 1.5707964f;
    d->c.follow = d->player;
    d->c.cockpit = 0;
    d->c.kind = 4;
    d->c.upd = upd;
    return 0;
}

int dash_set_view(dash *d, const game *g, int code)
{
    if (!d || !d->ok || (g->cine && g->cam_mode)) return -1;   /* 0x407016: kind 5, the script's camera */
    const game_entity *e = &g->ent[d->player];
    int rc = 0;
    switch (code) {
    case DASH_BINOCULARS:
        /* 0x4049e0: only from the cockpit (kind 0) or the binoculars themselves (2) */
        if (d->c.kind != 0 && d->c.kind != 2) { rc = 1; break; }
        /* 0x428810 (in the driving state 0x4db008 = 1, the only one here): the zoomed reticle swaps in or out */
        d->zoomed = !d->zoomed;
        if (d->zoomed) {
            d->c.zoom = 1.0f;                     /* 0x43ca60(1) */
            d->c.fov = 1.5707964f;
            d->c.cockpit = 1;
            d->c.follow = d->player;
            d->c.kind = 2;
            d->c.upd = U_BINOC;
            break;
        }
        if (d->c.kind == 0) d->dash3d ^= 1;
        leave_kind4(d);
        d->c.zoom = 1.0f;
        d->c.fov = 1.5707964f;
        d->ax_zoom = 0x10000;                     /* 0x4defa4 */
        q_from_entity(d, e);
        d->c.follow = d->player;
        d->c.cockpit = 1;
        d->c.kind = 0;
        d->c.upd = U_COCKPIT;
        break;
    case DASH_PRESET_1:
        /* 0x404380: chosen again from the cockpit, it switches the dashboard (0x5e14d8 ^= 1) */
        if (d->c.kind == 0) d->dash3d ^= 1;
        /* fall through */
    case DASH_START:
        /* 0x404890 (and 0x404380's rest): zoom 1, the field of view pi / 2, the zoom axis 0x4defa4 = 0x10000; 0x404380
         * also takes both heading quaternions from the car's matrix (0x451ce0) */
        leave_kind4(d);
        d->c.zoom = 1.0f;
        d->c.fov = 1.5707964f;
        d->ax_zoom = 0x10000;
        if (code == DASH_PRESET_1) q_from_entity(d, e);
        d->c.follow = d->player;
        d->c.cockpit = 1;
        d->c.kind = 0;
        d->c.upd = U_COCKPIT;
        break;
    case DASH_PRESET_2:
    case DASH_DEATH:
        /* 0x4059a0 (kind 7, update 0x403be0) and 0x406bb0 (kind 6, update 0x403540): the heading quaternion 0x403ae0
         * as both the target and the followed one */
        leave_kind4(d);
        d->c.fov = 1.5707964f;
        d->c.follow = d->player;
        d->c.cockpit = 0;
        heading_q(e, d->c.q_cur);
        memcpy(d->c.q_target, d->c.q_cur, sizeof d->c.q_cur);
        d->c.kind = code == DASH_DEATH ? 6 : 7;
        d->c.upd = code == DASH_DEATH ? U_DEATH : U_TRACK;
        break;
    case 0x0f: set_fixed(d, e, 0.261799f, 3.14159f); break;     /* 0x405450: 0x3e860a92, 0x40490fda - in front */
    case 0x14: set_fixed(d, e, 0.261799f, 2.61799f); break;     /* 0x405ee0: 0x40278d36 */
    case 0x15: set_fixed(d, e, 0.261799f, 0.523599f); break;    /* 0x406070: 0x3f060a92 */
    case 0x12: set_side(d, 0, 0.2f); break;                     /* 0x405b10 */
    case 0x13: set_side(d, 3.14159f, -0.25f); break;            /* 0x405d80 */
    case 0x10:
        /* 0x405000: the hood (update 0x405190), a field of view of 2 pi / 3 (0x40060a92) */
        leave_kind4(d);
        d->c.fov = 2.0943952f;
        d->c.follow = d->player;
        d->c.cockpit = 0;
        d->c.kind = 1;
        q_from_entity(d, e);
        d->c.s_pitch = d->c.s_yaw = 0;
        d->c.upd = U_HOOD;
        break;
    case 0x16:
        /* 0x406200: the overview from 100 up (kind 3, update 0x406340) */
        leave_kind4(d);
        d->c.height = 100.0f;
        d->c.fov = 1.5707964f;
        d->c.cockpit = 0;
        d->c.follow = d->player;
        d->c.kind = 3;
        d->c.upd = U_OVER;
        break;
    case 0x17: rc = set_kind4(d, g, U_ENEMY); break;            /* 0x406450 (update 0x406560) */
    case 0x18: rc = set_kind4(d, g, U_TARGET); break;           /* 0x406950 (update 0x406a60) */
    case 0x11: {
        /* 0x406d40: the player's last shot of kinds 2 - 5, 7, 8 while it flies (0x45c910), not from kind 5 or 8, the
         * camera pushed first (refused when the stack is full); kind 8, update 0x406e80 */
        int shot = proj_camera_shot(g);
        if (shot < 0 || d->c.kind == 8 || cam_push(d)) { rc = 1; break; }
        d->c.cockpit = 0;
        d->c.kind = 8;
        d->c.zoom = 1.0f;
        d->c.fov = 1.5707964f;
        d->c.follow = shot;
        d->c.upd = U_SHOT;
        break;
    }
    default:
        return -1;
    }
    if (rc) return rc;
    /* 0x407049: a view other than the binoculars puts the reticle back (0x428890) and the zoom to 1 */
    if (d->c.kind != 2) {
        d->zoomed = 0;
        d->c.zoom = 1.0f;
    }
    d->view = code;
    return 0;
}

int dash_key_view(dash *d, const game *g, int code)
{
    if (!d) return -1;
    if (code == DASH_TOGGLE_REARVIEW) {
        /* 0x4712e0: the mirror on or off, its part hidden while it is off */
        if (d->mirror_part < 0) return 1;
        d->mirror_on = !d->mirror_on;
        return 0;
    }
    /* 0x4809b0: 0x0d sets 0x581ebc; 0x0e .. 0x18 keep the code in 0x581ec0 and clear 0x581ebc */
    if (code == DASH_PRESET_1) d->by_key = 1;
    else if (code > DASH_PRESET_1 && code <= DASH_PRESET_12) { d->last_outside = code; d->by_key = 0; }
    else if (code != DASH_BINOCULARS) return -1;
    return dash_set_view(d, g, code);
}

int dash_toggle_combat_view(dash *d, const game *g)
{
    if (!d) return -1;
    /* 0x480940 */
    if (!d->by_key) { d->by_key = 1; return dash_set_view(d, g, DASH_PRESET_1); }
    d->by_key = 0;
    return dash_set_view(d, g, d->last_outside);
}

void dash_look(dash *d, int yaw, int pitch, int roll)
{
    if (!d || d->controls_off) return;
    d->ax_yaw = yaw;
    d->ax_pitch = pitch;
    d->ax_roll = roll;
}

void dash_track(dash *d, int distance, int pitch_delta, int yaw_delta)
{
    if (!d || d->controls_off) return;
    d->ax_dist = distance;
    d->ax_tpitch = pitch_delta;
    d->ax_tyaw = yaw_delta;
}

void dash_zoom(dash *d, int zoom_factor, int overview_zoom_delta)
{
    if (!d || d->controls_off) return;
    d->ax_zoom = zoom_factor;
    d->ax_ozoom = overview_zoom_delta;
}

void dash_glance(dash *d, int left, int right, int up, int down, int target)
{
    if (!d || d->controls_off) return;
    d->gl_left = left != 0;
    d->gl_right = right != 0;
    d->gl_up = up != 0;
    d->gl_down = down != 0;
    d->gl_target = target != 0;
}

void dash_input(dash *d, const input *in)
{
    if (!d || !in) return;
    /* 0x480290 writes an analog function's value only when INPUT.MAP gave it a record */
    if (input_analog_bound(in, IN_PILOT_YAW_DELTA) || input_analog_bound(in, IN_PILOT_PITCH) || input_analog_bound(in, IN_PILOT_ROLL))
        dash_look(d, input_analog_bound(in, IN_PILOT_YAW_DELTA) ? input_value(in, IN_PILOT_YAW_DELTA) : d->ax_yaw,
                  input_analog_bound(in, IN_PILOT_PITCH) ? input_value(in, IN_PILOT_PITCH) : d->ax_pitch,
                  input_analog_bound(in, IN_PILOT_ROLL) ? input_value(in, IN_PILOT_ROLL) : d->ax_roll);
    dash_track(d, input_analog_bound(in, IN_TRACK_DISTANCE) ? input_value(in, IN_TRACK_DISTANCE) : d->ax_dist,
               input_analog_bound(in, IN_TRACK_PITCH_DELTA) ? input_value(in, IN_TRACK_PITCH_DELTA) : d->ax_tpitch,
               input_analog_bound(in, IN_TRACK_YAW_DELTA) ? input_value(in, IN_TRACK_YAW_DELTA) : d->ax_tyaw);
    dash_zoom(d, input_analog_bound(in, IN_ZOOM_FACTOR) ? input_value(in, IN_ZOOM_FACTOR) : d->ax_zoom,
              input_analog_bound(in, IN_OVERVIEW_ZOOM_DELTA) ? input_value(in, IN_OVERVIEW_ZOOM_DELTA) : d->ax_ozoom);
    dash_glance(d, input_on(in, IN_PILOT_GLANCE_LEFT), input_on(in, IN_PILOT_GLANCE_RIGHT), input_on(in, IN_PILOT_GLANCE_UP),
                input_on(in, IN_PILOT_GLANCE_DOWN), input_on(in, IN_PILOT_GLANCE_TARGET));
}

/* ---- every frame ---- */

/* 0x470d40's followers: the car's acceleration along and across it as 0x470ca0 has it (-0.008 x the parts along the
 * forward and right rows), followed at 2 x dt by three heights */
static void sway_tick(dash *d, const game_entity *e, float dt)
{
    const dyn_car *c = &e->car;
    float k = dt * 2.0f;
    float along[3], rest[3];
    float f2 = dot3(e->fwd, e->fwd), q = f2 > 0 ? dot3(c->acc, e->fwd) / f2 : 0;
    for (int i = 0; i < 3; i++) { along[i] = e->fwd[i] * q; rest[i] = c->acc[i] - along[i]; }
    float a = -0.008f * dot3(along, e->fwd), b = -0.008f * dot3(rest, e->right);
    /* 0x4dd918: a - b (snapped when 2dt is outside 0 .. 0.95 or within 0.005) */
    float t = a - b, dd = t - d->sway[0];
    d->sway[0] = (k < 0 || k > 0.95f || fabsf(dd) < 0.005f) ? t : dd * dt * 2.0f + d->sway[0];
    /* 0x4dd91c: b + a */
    t = b + a;
    dd = t - d->sway[1];
    d->sway[1] = (k < 0 || k > 0.95f || fabsf(dd) < 0.005f) ? t : dt * dd * 2.0f + d->sway[1];
    /* 0x4dd920: a x -16 */
    t = a * -16.0f;
    dd = t - d->sway[2];
    d->sway[2] = (k < 0 || k > 0.95f || fabsf(dd) < 0.005f) ? t : dt * dd * 2.0f + d->sway[2];
}

/* 0x470d40's matrix: the plane through the front corners (+-2 x track, height, 2 x wheelbase) and the middle of the
 * back (0, height, -2 x wheelbase) gives the up row (0x452640), forward kept toward +z (0x452170) */
static mat sway_mat(const dash *d, const game_entity *e)
{
    const dyn_car *c = &e->car;
    float A[3] = { 2 * c->track, d->sway[1], 2 * c->wheelbase }, B[3] = { 0, d->sway[2], -2 * c->wheelbase },
          C[3] = { -2 * c->track, d->sway[0], 2 * c->wheelbase }, u[3], v[3], n[3], w[3] = { 0, 0, 1 };
    for (int i = 0; i < 3; i++) { u[i] = B[i] - A[i]; v[i] = C[i] - A[i]; }
    cross3(u, v, n);
    norm3(n);
    mat m = ident;
    cross3(n, w, m.r);
    norm3(m.r);
    memcpy(m.u, n, sizeof n);
    cross3(m.r, n, m.f);
    return m;
}

/* the look's followers of 0x404520 / 0x405190 (rate 4) and 0x404c60 (rate 2): the targets from the axes, the yaw
 * the short way round (snapped within 0.005, no 0.95 test), pitch and roll by follow() */
static void look_tick(dash *d, float dt, float rate)
{
    cam_rec *c = &d->c;
    look_from_axes(d);
    float dy = c->yaw_t - c->yaw;
    if (fabs((double)dy) < 0.005) c->yaw = c->yaw_t;
    else if (dy >= 0) {
        if (dy > PI_F) { c->yaw += (dy - TWO_PI) * dt * rate; if (c->yaw < 0) c->yaw += TWO_PI; }
        else c->yaw += dy * dt * rate;
    } else {
        if (dy < -PI_F) { c->yaw += (dy + TWO_PI) * dt * rate; if (c->yaw > TWO_PI) c->yaw -= TWO_PI; }
        else c->yaw += dy * dt * rate;
    }
    c->pitch = follow(c->pitch, c->pitch_t, dt, rate);
    c->roll = follow(c->roll, c->roll_t, dt, rate);
}

/* 0x4518e0(pitch, yaw, roll, x, y, z): roll, then pitch, then yaw, placed at (x, y, z) */
static mat look_mat(float pitch, float yaw, float roll, float x, float y, float z)
{
    mat ry = rot_y(yaw), rx = rot_x(pitch), rz = rot_z(roll);
    mat m = m_mul(&rz, &rx);
    m = m_mul(&m, &ry);
    m.p[0] = x;
    m.p[1] = y;
    m.p[2] = z;
    return m;
}

/* 0x491f00 + 0.5: the camera kept above the ground */
static void above_ground(const game *g, mat *m)
{
    float ground = msn_height(g->msn, m->p[0], m->p[2]) + 0.5f;
    if (ground > m->p[1]) m->p[1] = ground;
}

/* the middle of an object's bounding sphere in the world (0x452740 of the slot's +4 through its matrix) */
static void middle(const game_entity *e, float o[3])
{
    mat car = m_from(e->right, e->up, e->fwd, e->pos);
    v_through(&car, e->bound_centre, o);
    for (int i = 0; i < 3; i++) o[i] += e->pos[i];
}

/* 0x403be0 / 0x403540 / 0x4055e0's heading: 0x403ae0's quaternion, negated when its dot with the last target is
 * negative, becomes the target; the followed one slerps toward it at 2 x dt (0x451eb0) */
static void heading_tick(dash *d, const game_entity *e, float dt)
{
    float q[4];
    heading_q(e, q);
    if (q[0] * d->c.q_target[0] + q[1] * d->c.q_target[1] + q[2] * d->c.q_target[2] + q[3] * d->c.q_target[3] < 0)
        for (int i = 0; i < 4; i++) q[i] = -q[i];
    memcpy(d->c.q_target, q, sizeof q);
    q_slerp(d->c.q_cur, d->c.q_target, dt * 2.0f, d->c.q_cur);
}

/* (0, 0, -min(radius x distance, 150)) x pitch about x x yaw about y (right (c, 0, s), forward (-s, 0, c)) x the
 * followed heading at the middle (raised by lift) */
static mat orbit_mat(const dash *d, const game_entity *e, float lift)
{
    float dist = e->bound_radius * d->c.s_dist;
    if (dist > 150.0f) dist = 150.0f;
    mat tr = ident, rx = rot_x(d->c.s_pitch), ry = rot_y(-d->c.s_yaw);
    tr.p[2] = -dist;
    mat c = m_mul(&tr, &rx);
    c = m_mul(&c, &ry);
    mat h = q_mat(d->c.q_cur);
    middle(e, h.p);
    h.p[1] += lift;
    return m_mul(&c, &h);
}

/* 0x403be0 (PRESET_VIEW_2) and 0x403540 (the death camera): the track axes move the targets, followed at 2 x dt */
static void track_tick(dash *d, const game *g, const game_entity *e, float dt)
{
    cam_rec *c = &d->c;
    c->c_pitch += (float)d->ax_tpitch * DEG;
    if (c->c_pitch < DEG) c->c_pitch = DEG;
    if (c->c_pitch > 1.5707964f) c->c_pitch = 1.5707964f;
    c->c_yaw += (float)d->ax_tyaw * DEG;
    if (fabsf(c->c_yaw) > 6283.185f) {
        /* 0x403c87 / 0x4035f0: the remainder by 2 pi - of the follower, which goes to the target (as the code reads) */
        float r = remainderf(c->s_yaw, TWO_PI);
        c->c_yaw = r < 0 ? r + TWO_PI : r;
    }
    if (d->ax_dist >= 0) {
        c->c_dist = (float)d->ax_dist;
        if (c->c_dist < 1.0f) c->c_dist = 1.0f;
        if (c->c_dist > 10.0f) c->c_dist = 10.0f;
    }
    c->s_dist = follow(c->s_dist, c->c_dist, dt, 2.0f);
    c->s_pitch = follow(c->s_pitch, c->c_pitch, dt, 2.0f);
    c->s_yaw = follow(c->s_yaw, c->c_yaw, dt, 2.0f);
    heading_tick(d, e, dt);
    c->cam = orbit_mat(d, e, 0);
    above_ground(g, &c->cam);
    c->placed = 1;
}

/* 0x4522e0(pos, dir): forward dir normalised, right (fz, 0, -fx) normalised ((1, 0, 0) when fx^2 + fz^2 < 0.02), up
 * forward x right */
static mat look_at(const float pos[3], const float dir[3])
{
    mat m = ident;
    float l = sqrtf(dot3(dir, dir));
    for (int i = 0; i < 3; i++) m.f[i] = l > 0 ? dir[i] / l : 0;
    float h = m.f[0] * m.f[0] + m.f[2] * m.f[2];
    if (h < 0.02f) { m.r[0] = 1; m.r[1] = 0; m.r[2] = 0; }
    else {
        float k = 1.0f / sqrtf(h);
        m.r[0] = m.f[2] * k; m.r[1] = 0; m.r[2] = -m.f[0] * k;
    }
    cross3(m.f, m.r, m.u);
    memcpy(m.p, pos, sizeof m.p);
    return m;
}

/* 0x4066b0(a, b): from 7.5 beyond a + (0, 3, 0), looking along b - (a - (0, 2, 0)); when that rises more than 0.03
 * the camera swings up about a + (0, 3, 0) by (rise - 0.03) x 7.5, at most 0.523599 (0x451e40 about the right row,
 * negated angle); kept 0.5 above the ground */
static mat over_shoulder(const game *g, const float a[3], const float b[3])
{
    float P[3] = { a[0], a[1] + 3.0f, a[2] }, u[3] = { b[0] - a[0], b[1] - (a[1] - 2.0f), b[2] - a[2] }, Q[3];
    norm3(u);
    for (int i = 0; i < 3; i++) Q[i] = P[i] - 7.5f * u[i];
    mat m = look_at(Q, u);
    if (u[1] > 0.03f) {
        float ang = (u[1] - 0.03f) * 7.5f;
        if (!(ang < 0.523599f)) ang = 0.523599f;
        float h = 1.0f / sqrtf(u[0] * u[0] + u[2] * u[2]);
        float ax[3] = { u[2] * h, 0, -u[0] * h }, s = sinf(-ang * 0.5f), c = cosf(-ang * 0.5f);
        float q[4] = { s * ax[0], s * ax[1], s * ax[2], c };
        mat R = q_mat(q);
        memcpy(R.p, P, sizeof P);
        for (int i = 0; i < 3; i++) m.p[i] = -7.5f * u[i];
        m = m_mul(&m, &R);
    }
    above_ground(g, &m);
    return m;
}

static void run_update(dash *d, const game *g, float dt, int depth);

/* 0x406560 / 0x406a60 / 0x406e80's end: after the timer the saved camera comes back (with the top below 8) and its
 * update runs */
static void restore_and_run(dash *d, const game *g, float dt, int depth)
{
    if (cam_pop(d)) return;
    if (depth < 4) run_update(d, g, dt, depth + 1);
}

static void run_update(dash *d, const game *g, float dt, int depth)
{
    cam_rec *c = &d->c;
    if (c->follow < 0 && c->upd != U_SHOT) c->follow = d->player;   /* 0x4a8660 empty: 0x423fc0, the player */
    const game_entity *e = &g->ent[c->upd == U_SHOT ? d->player : c->follow];
    mat car = m_from(e->right, e->up, e->fwd, e->pos);
    switch (c->upd) {
    case U_COCKPIT: {
        /* 0x404520: look (0x4518e0: roll, then pitch, then yaw) x sway (0x470d40) x the eye in the world (0x42e6d0) */
        look_tick(d, dt, 4.0f);
        sway_tick(d, e, dt);
        mat look = look_mat(c->pitch, c->yaw, c->roll, 0, 0, 0), sw = sway_mat(d, e), eyew = m_mul(&d->eye, &car);
        c->cam = m_mul(&look, &sw);
        c->cam = m_mul(&c->cam, &eyew);
        c->zoom = 1.0f;
        c->placed = 1;
        break;
    }
    case U_BINOC: {
        /* 0x404c60: look x the eye in the car x sway (0x470d40) x the car; the followers at 2 x dt; the zoom from
         * zoom_factor (16.16), within 0.5 .. 8 (0x43ca60) */
        look_tick(d, dt, 2.0f);
        sway_tick(d, e, dt);
        mat look = look_mat(c->pitch, c->yaw, c->roll, 0, 0, 0), sw = sway_mat(d, e);
        mat t = m_mul(&sw, &car);
        t = m_mul(&d->eye, &t);
        c->cam = m_mul(&look, &t);
        c->zoom = (float)d->ax_zoom * 1.52588e-05f;   /* 0x4a5088 */
        if (c->zoom < 0.5f) c->zoom = 0.5f;
        if (c->zoom > 8.0f) c->zoom = 8.0f;
        c->placed = 1;
        break;
    }
    case U_TRACK:
        track_tick(d, g, e, dt);
        break;
    case U_DEATH:
        /* 0x403540: 0x403be0's camera, nothing when the followed slot holds no object */
        track_tick(d, g, e, dt);
        break;
    case U_FIXED:
        /* 0x4055e0: the distance from track_distance (1 .. 10) followed at 2 x dt; pitch and yaw as the setup left
         * them; the heading as 0x403be0's; looking at the middle raised by 2 */
        if (d->ax_dist >= 0) {
            c->c_dist = (float)d->ax_dist;
            if (c->c_dist < 1.0f) c->c_dist = 1.0f;
            if (c->c_dist > 10.0f) c->c_dist = 10.0f;
        }
        c->s_dist = follow(c->s_dist, c->c_dist, dt, 2.0f);
        heading_tick(d, e, dt);
        c->cam = orbit_mat(d, e, 2.0f);
        above_ground(g, &c->cam);
        c->placed = 1;
        break;
    case U_HOOD: {
        /* 0x405190: the pilot's look (followers at 4 x dt) at (0, 0.7, 3.5) in the car; zoom 1 */
        look_tick(d, dt, 4.0f);
        mat look = look_mat(c->pitch, c->yaw, c->roll, 0, 0.7f, 3.5f);
        c->cam = m_mul(&look, &car);
        c->zoom = 1.0f;
        c->placed = 1;
        break;
    }
    case U_SIDE: {
        /* 0x405c70: 0x4518e0(0x4a8680, 0x4a8684, 0x4a8688, 0x4a8690 ..) moved by the middle, in the car; above the ground */
        mat m = look_mat(c->s_pitch, c->s_yaw, c->s_roll, c->off[0], c->off[1], c->off[2]);
        for (int i = 0; i < 3; i++) m.p[i] += e->bound_centre[i];
        c->cam = m_mul(&m, &car);
        above_ground(g, &c->cam);
        c->placed = 1;
        break;
    }
    case U_OVER: {
        /* 0x406340: the height x (1 + 0.01 x overview_zoom_delta), at most 0.85 x the far distance, at least 4 x the
         * radius; straight down, north up, over the object's x and z at the ground's height + the height */
        float far = g->msn && g->msn->view ? (float)g->msn->view : 600.0f;
        c->height *= (float)d->ax_ozoom * 0.01f + 1.0f;
        if (far * 0.85f < c->height) c->height = far * 0.85f;
        if (e->bound_radius * 4.0f > c->height) c->height = e->bound_radius * 4.0f;
        mat m = ident;
        m.u[1] = 0; m.u[2] = 1;
        m.f[1] = -1; m.f[2] = 0;
        m.p[0] = e->pos[0];
        m.p[2] = e->pos[2];
        m.p[1] = msn_height(g->msn, e->pos[0], e->pos[2]) + c->height;
        c->cam = m;
        c->placed = 1;
        break;
    }
    case U_ENEMY:
    case U_TARGET: {
        /* 0x406560 / 0x406a60: with the radar's target, the timer 3 and both places kept; without, the last places
         * until the timer runs out, then the saved camera. 0x406560 looks past the target at the car, 0x406a60 past
         * the car at the target (0x4066b0) */
        memcpy(d->own, e->pos, sizeof d->own);
        int t = proj_radar_target(g, c->follow);
        if (t >= 0) {
            d->timer = 3.0f;
            memcpy(d->tgt, g->ent[t].pos, sizeof d->tgt);
        } else {
            d->timer -= dt;
            if (!(d->timer > 0)) { restore_and_run(d, g, dt, depth); break; }
        }
        c->cam = c->upd == U_ENEMY ? over_shoulder(g, d->tgt, d->own) : over_shoulder(g, d->own, d->tgt);
        c->placed = 1;
        break;
    }
    case U_SHOT: {
        /* 0x406e80: while the shot followed is the last one (0x45c910), 5 behind it and 20 degrees above its line
         * ((0, 5 sin 20, -5 cos 20), pitched 0.349066 about x), the timer 1 and its matrix kept (0x4ed8e0); after it
         * the kept matrix until the timer runs out, then the saved camera */
        int cur = proj_camera_shot(g);
        float m12[12];
        if (cur >= 0 && cur == c->follow && !proj_shot_frame(g, cur, m12)) {
            d->shot_m = m_from(m12, m12 + 3, m12 + 6, m12 + 9);
            d->timer = 1.0f;
        } else {
            d->timer -= dt;
            if (!(d->timer > 0)) { restore_and_run(d, g, dt, depth); break; }
        }
        mat m = rot_x(0.349066f);
        m.p[1] = 5.0f * sinf(0.349066f);
        m.p[2] = -5.0f * cosf(0.349066f);
        c->cam = m_mul(&m, &d->shot_m);
        c->zoom = 1.0f;
        c->placed = 1;
        break;
    }
    default:
        break;
    }
}

/* 0x482b70: the cockpit glance states' angles (pilot_yaw, pilot_pitch, pilot_roll) */
static const int glance_angle[8][3] = {
    { -88, -3, -2 }, { -45, 0, -2 }, { 0, -13, 0 }, { 0, 6, 0 }, { 93, -3, 2 }, { 45, 0, 2 }, { 160, -2, 2 }, { 160, 0, 2 }
};
/* 0x4e9258: the next state by the glances held: left, left + down, none, down, right, right + down, up */
static const int glance_next[8][7] = {
    { 0, 1, 2, 3, 2, 3, 2 }, { 0, 1, 2, 3, 2, 3, 2 }, { 0, 1, 2, 3, 4, 5, 4 }, { 0, 1, 2, 3, 4, 5, 4 },
    { 2, 3, 2, 3, 4, 5, 6 }, { 2, 3, 2, 3, 4, 5, 6 }, { 4, 5, 4, 5, 4, 5, 6 }, { 4, 5, 4, 5, 4, 5, 6 }
};

/* 0x4824a0(car, target): the look turned to the target's middle (0x424130) - yaw when within -2.26893 .. 2.79253 of
 * the car's heading, pitch when within 0.279253 - in whole degrees (ftol) */
static void glance_at(dash *d, const game_entity *e, const game_entity *t)
{
    float m[3], dv[3];
    middle(t, m);
    for (int i = 0; i < 3; i++) dv[i] = m[i] - e->pos[i];
    const float *a = e->fwd;
    float y = atan2f(a[0], a[2]) - atan2f(dv[0], dv[2]);   /* 0x482cd0: wrapped to -pi .. pi, then negated */
    if (y > PI_F) y -= TWO_PI;
    else if (y < -PI_F) y += TWO_PI;
    y = -y;
    if (y < 2.79253f && y > -2.26893f) d->ax_yaw = (int)(y * 57.2958f);
    float p = atan2f(sqrtf(dot3(a, a)), a[1]) - atan2f(sqrtf(dot3(dv, dv)), dv[1]);   /* 0x482d70 */
    if (p > PI_F) p -= TWO_PI;
    else if (p < -PI_F) p += TWO_PI;
    if (p < 0.279253f && p > -0.279253f) d->ax_pitch = (int)(p * 57.2958f);
}

/* 0x481c10 (from 0x480870, each frame before the camera moves): the cockpit's glances (0x4825c0, entered by 0x482310)
 * and the binoculars' (0x482380, entered by 0x4822d0) write the pilot's axes */
static void glances(dash *d, const game *g)
{
    const game_entity *e = &g->ent[d->player];
    int kind = d->c.kind;
    int t = proj_radar_target(g, d->player);
    if (kind == 0) {
        if (d->prev_kind != 0) {
            /* 0x482310: state 2's angles (0x482c10) as targets and followers at once */
            d->ax_yaw = glance_angle[2][0];
            d->ax_pitch = glance_angle[2][1];
            d->ax_roll = glance_angle[2][2];
            look_from_axes(d);
            d->c.yaw = d->c.yaw_t;
            d->c.pitch = d->c.pitch_t;
            d->c.roll = d->c.roll_t;
        }
        /* 0x4825c0 */
        int ax = (d->gl_left ? 0x1000 : 0) | (d->gl_right ? 0x100 : 0) | (d->gl_up ? 0x10 : 0) | (d->gl_down ? 1 : 0);
        int s = d->gstate;
        if (!ax) s = glance_next[d->gstate][2];
        else if (d->gstate >= 6) s = 6;
        else switch (ax) {
            case 0x1000: s = glance_next[d->gstate][0]; break;
            case 0x1001: s = glance_next[d->gstate][1]; break;
            case 0x1: s = glance_next[d->gstate][3]; break;
            case 0x100: s = glance_next[d->gstate][4]; break;
            case 0x101: s = glance_next[d->gstate][5]; break;
            case 0x10: s = glance_next[d->gstate][6]; break;
            default: break;
        }
        int at = d->gl_target && t >= 0;
        if (at) glance_at(d, e, &g->ent[t]);
        else {
            d->gstate = s;
            d->ax_yaw = glance_angle[s][0];
            d->ax_pitch = glance_angle[s][1];
            d->ax_roll = glance_angle[s][2];
        }
        d->ax_zoom = 0x10000;
        d->aside = !(d->gstate == 2 && !at);   /* 0x4279b0 / 0x4279a0 -> 0x4d4b90 */
        hands_glance(&d->hands, d->gstate, d->c.yaw);   /* hands.c: 0x482a59 .. 0x482b02 */
    }
    if (kind != 0) hands_reset(&d->hands);           /* 0x481c10: 0x4339d0(car, 1), (car, 2) */
    if (kind == 2) {
        if (d->prev_kind != 2) {
            /* 0x4822d0 */
            d->ax_yaw = d->ax_pitch = d->ax_roll = 0;
            d->bin_yaw = 0;
            d->c.yaw_t = d->c.pitch_t = d->c.roll_t = d->c.yaw = d->c.pitch = d->c.roll = 0;
        }
        /* 0x482380 */
        if (d->gl_target && t >= 0) glance_at(d, e, &g->ent[t]);
        else {
            if (d->gl_left && !d->gl_down) { if (d->bin_yaw > -88) d->bin_yaw -= 29; }
            else if (d->gl_left) d->bin_yaw = -45;
            else if (d->gl_right && !d->gl_down) { if (d->bin_yaw < 93) d->bin_yaw += 31; }
            else if (d->gl_right) d->bin_yaw = 45;
            else d->bin_yaw = 0;
            d->ax_yaw = d->bin_yaw;
        }
    }
    d->prev_kind = kind;
    /* the glances are used up (0x4def87 .. 0x4def8a cleared) */
    d->gl_left = d->gl_right = d->gl_up = d->gl_down = 0;
}

/* cockpit: 0x481c10's sound - in a view of a kind other than 0 (the cockpit) and 2 (the binoculars) ADWIND.WAV is asked
 * for as a shared loop (0x4685d0, kept going while asked for every frame) at the followed object ([0x4a8660] +0);
 * in kinds 0 and 2 the one playing there is let go (0x467770 -> 0x467480). The script's camera (kind 5) is one of
 * the others. A shot followed (PRESET_VIEW_5) is not an entity of the port's: the wind goes with the player's car */
static void cockpit_sounds(dash *d, int kind)
{
    game *g = d->g;
    int ent = d->c.follow >= 0 && d->c.upd != U_SHOT ? d->c.follow : d->player;
    if (!g || ent < 0) return;
    if (kind != 0 && kind != 2) sfx_play_shared(g, "adwind.wav", ent);
    else sfx_stop(g, "adwind.wav", ent);
}

void dash_tick(dash *d, const game *g, float dt)
{
    if (!d || !d->ok) return;
    const game_entity *e = &g->ent[d->player];
    /* the needles (0x426eb0, 0x426b60) */
    float mph = e->car.engine.mph;
    if (mph > 150.0f) mph = 150.0f;
    if (!(mph >= 0)) mph = 0;
    float deg = mph * 1.85333f;
    if (deg > 180.0f) deg -= 360.0f;
    d->speed_angle = deg * DEG;
    float rpm = e->car.engine.rpm;
    if (rpm > 8400.0f) rpm = 8400.0f;
    deg = rpm * 0.028125f;
    if (deg > 180.0f) deg -= 360.0f;
    d->rpm_angle = deg * DEG;
    /* the steering wheel: 0x4343c0 sets the target from the steering (+0xe0): 9 - 9 s turned one way, 9 + 27 |s| the
     * other; 0x434430 follows it at 2 x dt in whole frames (ftol) */
    float s = e->car.steer;
    d->wheel_target = s < 0 ? (int)(-s * 27.0f) + 9 : (int)(-s * 9.0f) + 9;
    {
        float k = dt * 2.0f, f;
        if (k < 0 || k > 0.95f) f = (float)d->wheel_target;
        else {
            float dd = (float)d->wheel_target - (float)d->wheel_frame;
            f = fabsf(dd) < 0.005f ? (float)d->wheel_target : dd * dt * 2.0f + (float)d->wheel_frame;
        }
        d->wheel_frame = (int)f;
    }
    if (g->cine && g->cam_mode) {
        /* the script's camera (0x452d50) runs instead; 0x481c10 sees its kind 5, so the cockpit's glances start over
         * (0x482310) when it hands the camera back */
        d->prev_kind = 5;
        if (d->g) d->g->view_kind = 5;             /* cockpit: hud.c's radar (0x4208f0) reads the kind */
        hands_reset(&d->hands);                    /* 0x481c10 in kind 5 */
        cockpit_sounds(d, 5);
        hands_tick(&d->hands, (float)g->time);
        return;
    }
    /* the car's deaths (0x429eb0 / 0x42ac90 / 0x42c580, ...): the game's controls off (0x480680), the death camera,
     * track_yaw_delta 8 */
    if (e->dead && !d->was_dead) {
        d->was_dead = 1;
        d->controls_off = 1;
        dash_set_view(d, g, DASH_DEATH);
        d->ax_tyaw = 8;
    }
    cockpit_sounds(d, d->c.kind);                  /* cockpit: 0x481c10's ADWIND.WAV */
    glances(d, g);
    hands_tick(&d->hands, (float)g->time);         /* the texture animator's 0x433d10 */
    run_update(d, g, dt, 0);
    if (d->g) d->g->view_kind = d->c.kind;         /* cockpit: hud.c's radar (0x4208f0) reads the kind */
}

int dash_camera(dash *d, const game *g, swr_camera *cam)
{
    if (!d || !d->ok) return -1;
    int cine = g->cine && g->cam_mode;
    if (d->player >= 0 && g->ent[d->player].scene_id != d->scene_id) {
        /* melee.c made the player's car again (a regen point): its new scene object */
        scene_hide(g->scn, d->scene_id, 0);
        d->scene_id = g->ent[d->player].scene_id;
    }
    /* 0x424550: the object a cockpit camera follows is not drawn (0x452d00 clears 0x4a847c for the script's camera) */
    scene_hide(g->scn, d->scene_id, !cine && d->c.cockpit);
    if (cine || !d->c.placed) return -1;
    const mat *c = &d->c.cam;
    memcpy(cam->pos, c->p, sizeof c->p);
    memcpy(cam->right, c->r, sizeof c->r);
    memcpy(cam->up, c->u, sizeof c->u);
    memcpy(cam->fwd, c->f, sizeof c->f);
    /* 0x43c8a0 / 0x43ca60: the field of view across, narrowed by the zoom */
    cam->focal = d->c.zoom / tanf(d->c.fov * 0.5f);
    if (d->c.cockpit) cam->znear = 0.05f;
    return 0;
}

/* ---- the 3D dashboard ---- */

static tex_image *live_tex(void *ctx, const char *name)
{
    dash *d = ctx;
    tex_image *hand = hands_tex(&d->hands, name);   /* hands.c */
    if (hand) return hand;
    if (!strcmp(name, "zswls101")) {
        /* 0x47c200: entry +4 of the record (no bound in the original; kept within the TMT here) */
        if (d->nwheel <= 0) return NULL;
        int f = d->wheel_frame < 0 ? 0 : d->wheel_frame >= d->nwheel ? d->nwheel - 1 : d->wheel_frame;
        return d->wheel[f];
    }
    if (d->mirror_drawn && !strcmp(name, d->mirror_name)) return &d->mirror_tex;
    for (int i = 0; i < DASH_PANELS; i++) {
        if (strcmp(d->panel_name[i], name)) continue;
        int w = 0, h = 0;
        const uint8_t *p = hud_panel(d->hd, name, &w, &h);
        if (!p) return NULL;
        tex_image *t = &d->panel[i];
        if (t->w != w || t->h != h) {
            free(t->pix);
            t->pix = malloc((size_t)w * (size_t)h);
            if (!t->pix) { t->w = t->h = 0; return NULL; }
            t->w = w;
            t->h = h;
        }
        /* hud.c keeps its pictures upright; a texture is as stored, bottom row first */
        for (int y = 0; y < h; y++) memcpy(t->pix + (size_t)y * (size_t)w, p + (size_t)(h - 1 - y) * (size_t)w, (size_t)w);
        return t;
    }
    return NULL;
}

/* 0x471390: the view behind (0x4715d0: the eye in the world with its right and forward rows negated; 0x471060's
 * camera: a field of view of 0.523599, far 100, the picture mirrored and stored bottom row first by its negated
 * scales) drawn into a picture the size of the mirror's texture, then the texture blitted over it through 0x5d0450
 * (0x43d910 mode 1: out = table[texel << 8 | under]; rows of their own index, row 255 the identity, row 1 set to
 * 255 for the blit by 0x43c0c0(1, 0xff)): the texture's 255s (the glass) show the view, its 1s become transparent;
 * the part then shows that picture */
static void mirror_draw(dash *d, game *g)
{
    d->mirror_drawn = 0;
    if (d->mirror_part < 0 || !d->mirror_on || !d->mirror_t || !d->mirror_mode) return;   /* 0x4713b8: option 0x5e14dd */
    const game_entity *e = &g->ent[d->player];
    mat car = m_from(e->right, e->up, e->fwd, e->pos), m = m_mul(&d->eye, &car);
    swr_camera mc = { .focal = 1.0f / tanf(0.523599f * 0.5f), .znear = 0.05f };
    memcpy(mc.pos, m.p, sizeof mc.pos);
    for (int i = 0; i < 3; i++) { mc.right[i] = -m.r[i]; mc.up[i] = m.u[i]; mc.fwd[i] = -m.f[i]; }
    swr_target *t = d->mirror_t;
    if (d->mirror_mode == 1) {
        /* cockpit: 0x471438 clears the picture to index 0xea (0x439390); option 1 (0x471446) then puts only the
         * objects (0x424550), the effects (0x46c5e0), the smoke (0x46e950) and the flames (0x46d3d0) into the depth
         * buckets, ranged -10 .. 500 (0x5f31a4 / 0x5f319c), and paints them (0x48d820): no terrain, roads or sky */
        static const uint8_t black[3] = { 0, 0, 0 };
        swr_clear(t, black, black);
        memset(t->index, 0xea, (size_t)t->w * (size_t)t->h);
        scene_draw_side(g->scn, t, &mc, 100.0f, 1);   /* fidrender: 0x424550 - no masks */
    } else {
    /* fidrender: option 2 clears to 0xea as well (0x439390 comes before both), then the terrain (0x48e8d0), the roads
     * (0x491180), the flames, the objects through 0x424550 (no shadows or masks), the effects, the smoke and the sky
     * (0x407b40(0xef, ...) as the main view's) - no ground scatter (0x42edc0 is not called) */
    static const uint8_t black[3] = { 0, 0, 0 };
    swr_clear(t, black, black);
    memset(t->index, 0xea, (size_t)t->w * (size_t)t->h);
    scene_draw_side(g->scn, t, &mc, 100.0f, 0);
    }
    const tex_image *art = d->mirror_art;
    int w = t->w, h = t->h;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            size_t o = (size_t)y * (size_t)w + (size_t)x;
            uint8_t a = art->pix[o];
            d->mirror_tex.pix[o] = a == 255 ? t->index[(size_t)(h - 1 - y) * (size_t)w + (size_t)(w - 1 - x)] : a == 1 ? 255 : a;
        }
    d->mirror_drawn = 1;
}

void dash_draw(dash *d, game *g, swr_target *t, const swr_camera *cam, const hud *h)
{
    if (!d) return;
    d->drawn = 0;
    d->mirror_drawn = 0;
    if (h) hud_mirror((hud *)h, NULL, 0, 0);   /* cockpit: the 2D gauges' mirror (0x471040) only once drawn below */
    /* 0x407550: the mirror and the dashboard only in a cockpit view (0x4a847c) */
    if (!d->ok || !t || (g->cine && g->cam_mode) || !d->c.cockpit) return;
    mirror_draw(d, g);
    /* cockpit: 0x471040 hands 0x4279c0 the mirror's picture (0x5e2a80) while 0x4dd928 is set - the 2D gauges' ninth
     * piece. The hud is the front end's own (non-const) one; dash_draw takes it const for hud_panel */
    if (h && d->mirror_drawn) hud_mirror((hud *)h, d->mirror_tex.pix, d->mirror_tex.w, d->mirror_tex.h);
    if (!d->dash3d) return;
    const game_entity *e = &g->ent[d->player];
    /* 0x438db0's screen mode by width: 640, 800 and 1024 use the full-size art, anything else the 320 art (0x426410) */
    int lo = !(t->w == 640 || t->w == 800 || t->w == 1024);
    if (lo != d->lo) {
        d->lo = lo;
        static const char *const hi_names[DASH_PANELS] = { "zsy_", "zcm_", "zgear101", "zbk_", "zbks_", "zradf000" };
        static const char *const lo_names[DASH_PANELS] = { "zsy_320", "zcm_320", "zgear101", "zbk_320", "zbks_320", "zradf000" };
        for (int i = 0; i < DASH_PANELS; i++) snprintf(d->panel_name[i], sizeof d->panel_name[i], "%s", lo ? lo_names[i] : hi_names[i]);
    }
    d->nhidden = 0;
    for (int i = 0; i < d->npart; i++) {
        dash_part *p = &d->part[i];
        /* 0x426410 / 0x4561f0 / 0x42dc00 hide the other resolution's panels; 0x428890 / 0x428810 show zretc_1 or,
         * zoomed (the binoculars), zretc_6; 0x4712e0 hides the mirror while it is off */
        p->hidden = (lo ? p->hi : p->lo) || (d->zoomed ? p->retc1 : p->retc6) || (i == d->mirror_part && !d->mirror_on);
        d->nhidden += p->hidden;
    }
    d->hd = h;
    /* 0x435be0 sorts the parts' faces on their own and draws them after the world's (0x48d820): over everything
     * (fidrender: all of them in one face tree, painted back to front with no depth test - scene_tree_begin) */
    if (t->depth) memset(t->depth, 0, (size_t)t->w * (size_t)t->h * sizeof *t->depth);
    swr_batch_begin(t);   /* perf: the dashboard's drawing kept and done at the end, in parts (swr.h) */
    scene_tree_begin(g->scn);
    mat car = m_from(e->right, e->up, e->fwd, e->pos);
    for (int i = 0; i < d->npart; i++) {
        const dash_part *p = &d->part[i];
        if (p->hidden) continue;
        mat w = m_mul(&p->local, &car);
        if (scene_draw_model(g->scn, t, cam, d->scene_id, p->model, w.r, w.u, w.f, w.p, live_tex, d) >= 0) d->drawn++;
    }
    /* the needles: needle.geo at (turn about y) x the VLOC matrix (0x426eb0, 0x426b60) */
    for (int k = 0; k < 2; k++) {
        if (!(k ? d->has_rpm : d->has_speed)) continue;
        mat r = rot_y(k ? d->rpm_angle : d->speed_angle), w = m_mul(&r, k ? &d->rpm_base : &d->speed_base);
        w = m_mul(&w, &car);
        if (scene_draw_model(g->scn, t, cam, d->scene_id, "needle", w.r, w.u, w.f, w.p, NULL, NULL) >= 0) d->drawn++;
    }
    scene_tree_end(g->scn, t, cam);
    swr_batch_end();
}

int dash_hud_screen(const dash *d, const game *g, int screen)
{
    if (!d || !d->ok || screen != HUD_DRIVING) return screen;
    /* 0x4279c0: the nine bitmaps only without the 3D dashboard, not in the binoculars, and while looking ahead */
    if ((g->cine && g->cam_mode) || !d->c.cockpit || d->dash3d || d->c.kind == 2 || d->aside) return HUD_TEXT;
    return HUD_DRIVING;
}

void dash_get_state(const dash *d, dash_state *o)
{
    memset(o, 0, sizeof *o);
    if (!d) return;
    o->view = d->view;
    o->kind = d->c.kind;
    o->cockpit = d->c.cockpit;
    o->dash3d = d->dash3d;
    o->parts = d->npart;
    o->hidden = d->nhidden;
    o->drawn = d->drawn;
    o->speed_deg = d->speed_angle / DEG;
    o->rpm_deg = d->rpm_angle / DEG;
    memcpy(o->eye, d->eye.p, sizeof o->eye);
    memcpy(o->sway, d->sway, sizeof o->sway);
    o->chase_dist = d->c.s_dist;
    o->chase_pitch = d->c.s_pitch;
    o->chase_yaw = d->c.s_yaw;
    o->fov = d->c.fov;
    o->zoom = d->c.zoom;
    o->height = d->c.height;
    o->look[0] = d->c.pitch / DEG;
    o->look[1] = d->c.yaw / DEG;
    o->look[2] = d->c.roll / DEG;
    o->stack = d->sp;
    o->glance = d->gstate;
    o->aside = d->aside;
    o->zoomed = d->zoomed;
    o->wheel_frame = d->wheel_frame;
    o->wheel_target = d->wheel_target;
    o->mirror_on = d->mirror_on;
    o->mirror_drawn = d->mirror_drawn;
    o->controls_off = d->controls_off;
}

/* detail: 0x471060 - 0x4dd928 = (Rear Mirror, option 0x5e14dd, != 0); the part is hidden while it is off */
void dash_mirror_option(dash *d, int option)
{
    if (d) d->mirror_on = d->mirror_part >= 0 && option != 0;
    if (d) d->mirror_mode = option;   /* cockpit: 0x471390 reads the byte each frame - 1 objects only, else all */
}
