/* sfx.c - placed sounds (sfx.h says what was read from where) */
#include "sfx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "music.h"
#include "vsnd.h"

#define OBJECTS   64        /* the port's limit on sound objects (the original allocates them, 0x477f00) */
#define RANGE     600.0f    /* 0x4681b0: 0x258 */
#define MIN_NEAR  10.0f     /* 0x466fa0: flMinDistance 10, or 100 with flag 0x200 */
#define MIN_LOUD  100.0f
#define MAX_DIST  400.0f    /* 0x466fa0 / 0x467f70: flMaxDistance */
#define DOPPLER   0.8f      /* 0x467f70: flDopplerFactor */
#define SOUND_SPEED 343.0f  /* DirectSound3D's speed of sound with distance factor 1 (not in the EXE) */

/* obj +0x78 */
enum { ST_ACTIVE = 1, ST_PARKED = 2, ST_PLAYING = 4, ST_HELD = 8 /* fixes: +0x78 & 8 */, ST_FIXED = 0x10,
       PARK_VOICE = 0x20, PARK_RANGE = 0x40, PARK_MUTED = 0x80, PARK_INSTANCE = 0x100 };
/* obj +0x14, the descriptor's flags */
enum { F_SFX = 2, F_OTHER = 4, F_FREQ = 0x20, F_VOLUME = 0x40, F_PLACED = 0x100, F_LOUD = 0x200 };
/* the GAS0 fields, obj +0x34 .. +0x48 */
enum { P_PRIORITY, P_INSTANCES, P_TYPE, P_VOLUME, P_RANDOM, P_RATE };

typedef struct {
    int      used;
    unsigned state, flags, seq;
    char     name[16];
    int      ent;            /* obj +0x5c, -1: none */
    int      p[6];           /* the merged parameters */
    float    freq, volume;   /* obj +0x18, +0x1c */
    int      refs;           /* obj +0x74 (type 2) */
    int      engine;         /* the per-frame callback is the engine's (0x4761d0) */
    float    pos[3], vel[3]; /* where it is once fixed (flag 0x200) */
    int      voice;
    double   started;
    float    gain, pan, dist, amp;   /* last applied: distance gain, pan (-1 left .. 1 right), distance, volume */
    double   gsum2;                  /* for the trace: the square of the channels' mean gain, summed over frames */
    int      gn;
} sobj;

struct sfx_sys {
    sobj     o[OBJECTS];
    unsigned seq;
    int      voices, level_sfx, level_other;
    int      music_level;            /* detail: 0x5e14de for music.c (-1: music.c's own) */
    float    lpos[3], lright[3], lvel[3];
    int      listener;               /* the listener has been placed this frame */
    float    vtable[101];            /* 0x5e2cc0 */
    int      nent;
    unsigned char *engine_was, *air_was;
    int      trace;
    double   next_report;
    vsnd    *veh;                    /* vsnd.c: tyres, horns, starters */
};

sfx_sys *sfx_new(void)
{
    sfx_sys *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->voices = 8;          /* 0x44d660: 0x5e14e1 = 8 -> 0x467100 -> device +0x10 */
    s->level_sfx = 5;       /* 0x5e14df = 5 -> device +0x14 (category 2) */
    s->level_other = 10;    /* 0x5e14e0 = 10 -> device +0x18 (category 4: the radio) */
    s->music_level = -1;
    /* 0x467170: [0] = -10000, [i] = 100 / ln 2 x ln(i / 100) x 4 */
    s->vtable[0] = -10000.0f;
    for (int i = 1; i <= 100; i++) s->vtable[i] = (float)(100.0 / log(2.0) * log(i * 0.01) * 4.0);
    const char *t = getenv("I76_SFX");
    s->trace = t ? atoi(t) : 0;
    s->veh = vsnd_new();
    return s;
}

void sfx_free(sfx_sys *s)
{
    if (!s) return;
    free(s->engine_was);
    free(s->air_was);
    vsnd_free(s->veh);
    free(s);
}

static void vsub(float *o, const float *a, const float *b) { for (int i = 0; i < 3; i++) o[i] = a[i] - b[i]; }
static float vdot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static const char *ent_name(const game *g, int ent)
{
    return ent < 0 ? "-" : g->ent[ent].def ? g->ent[ent].def->name : "?";
}

static void ent_vel(const game *g, int ent, float v[3])
{
    /* 0x425be0: the object's velocity through its class; the port keeps one for cars only */
    if (ent >= 0 && g->ent[ent].has_car) memcpy(v, g->ent[ent].car.vel, sizeof(float) * 3);
    else v[0] = v[1] = v[2] = 0;
}

/* 0x4681b0(ent, 0, 600): within 600 units of the player's car (no player: always) */
static int in_range(const game *g, int ent)
{
    if (ent < 0 || g->player < 0) return 1;
    float d[3];
    vsub(d, g->ent[ent].pos, g->ent[g->player].pos);
    return RANGE * RANGE > vdot(d, d);
}

/* the same for a place (a sound left where it started) */
static int in_range_at(const game *g, const float p[3])
{
    if (g->player < 0) return 1;
    float d[3];
    vsub(d, p, g->ent[g->player].pos);
    return RANGE * RANGE > vdot(d, d);
}

static int count_active(const sfx_sys *s)
{
    int n = 0;
    for (int i = 0; i < OBJECTS; i++) n += s->o[i].used && (s->o[i].state & ST_ACTIVE);
    return n;
}

/* the active list is kept by priority, highest first; one that joins goes after those of its own priority
 * (0x467c10). before(a, b): a comes earlier in it */
static int before(const sobj *a, const sobj *b)
{
    return a->p[P_PRIORITY] != b->p[P_PRIORITY] ? a->p[P_PRIORITY] > b->p[P_PRIORITY] : a->seq < b->seq;
}

static void release(game *g, sobj *o)
{
    sfx_sys *s = g->sfx;
    if (s->trace) printf("  [%6.2f] sfx end   %-12s at %-10s after %.2f s\n", g->time, o->name, ent_name(g, o->ent), g->time - o->started);
    snd_voice_free(g->sound, o->voice);
    memset(o, 0, sizeof *o);
    o->voice = -1;
}

static void activate(sfx_sys *s, sobj *o)
{
    o->state = (o->state & ~(unsigned)(ST_PARKED | PARK_VOICE | PARK_RANGE | PARK_MUTED | PARK_INSTANCE)) | ST_ACTIVE;
    o->seq = ++s->seq;
}

/* 0x468280(obj, why): out of the active list and silent. A loop (type 1) waits to be retried; anything else is
 * done with - the original parks those too, without their object (0x467c10), where nothing brings them back */
static int park(game *g, sobj *o, unsigned why)
{
    if (o->p[P_TYPE] != 1) { release(g, o); return 0; }
    snd_voice_pause(g->sound, o->voice);
    o->state = (o->state & ~(unsigned)(ST_ACTIVE | ST_PLAYING)) | ST_PARKED | why;
    return 1;
}

/* 0x467d80: may it play? 1 yes, 2 no (too many of it), 3 out of range, 4 no voice, 5 its category is muted,
 * 6 it took over one of its own (try again) */
static int may_play(game *g, sobj *o)
{
    sfx_sys *s = g->sfx;
    if (((o->flags & F_SFX) && !s->level_sfx) || ((o->flags & F_OTHER) && !s->level_other)) return 5;
    if (o->ent >= 0 && !in_range(g, o->ent)) return 3;
    if (o->ent < 0 && (o->state & ST_FIXED) && !in_range_at(g, o->pos)) return 3;   /* 0x468640's effect object */
    int same = 0;
    for (int i = 0; i < OBJECTS; i++) {
        const sobj *x = &s->o[i];
        same += x != o && x->used && (x->state & ST_ACTIVE) && !strcmp(x->name, o->name);
    }
    if (same >= o->p[P_INSTANCES]) {
        /* the first of its name, in the list's order, of lower priority */
        sobj *v = NULL;
        for (int i = 0; i < OBJECTS; i++) {
            sobj *x = &s->o[i];
            if (x == o || !x->used || !(x->state & ST_ACTIVE) || strcmp(x->name, o->name) || x->p[P_PRIORITY] >= o->p[P_PRIORITY]) continue;
            if (!v || before(x, v)) v = x;
        }
        if (v && s->trace) printf("  [%6.2f] sfx %-12s at %-10s takes over from the one at %s\n", g->time, o->name, ent_name(g, o->ent), ent_name(g, v->ent));
        return v && park(g, v, PARK_INSTANCE) ? 6 : 2;
    }
    int playing = count_active(s) - !!(o->state & ST_ACTIVE);
    /* the radio is one of the original's sound objects too (0x46fc00, priority 10000) */
    if (snd_radio_playing(g->sound)) playing++;
    if (playing < s->voices) return 1;
    sobj *last = NULL;
    for (int i = 0; i < OBJECTS; i++) {
        sobj *x = &s->o[i];
        if (x != o && x->used && (x->state & ST_ACTIVE) && (!last || before(last, x))) last = x;
    }
    if (last && last->p[P_PRIORITY] < o->p[P_PRIORITY]) {
        if (s->trace) printf("  [%6.2f] sfx %-12s takes the voice of %s at %s\n", g->time, o->name, last->name, ent_name(g, last->ent));
        park(g, last, PARK_VOICE);
        return 1;
    }
    return 4;
}

/* 0x477690 for an object made: returns 1 if it is in the active list or waiting */
static int start(game *g, sobj *o)
{
    for (;;) {
        int r = may_play(g, o);
        if (r == 6) continue;
        if (r == 1) { activate(g->sfx, o); return 1; }
        if (r == 2) {
            if (g->sfx->trace) printf("  [%6.2f] sfx refused %-12s at %-10s (as many playing as it allows)\n", g->time, o->name, ent_name(g, o->ent));
            release(g, o);
            return 0;
        }
        if (g->sfx->trace) printf("  [%6.2f] sfx %-12s at %-10s waits (%s)\n", g->time, o->name, ent_name(g, o->ent), r == 3 ? "out of range" : r == 4 ? "no voice" : "muted");
        return park(g, o, r == 3 ? PARK_RANGE : r == 4 ? PARK_VOICE : PARK_MUTED);
    }
}

static sobj *find_active(sfx_sys *s, const char *name, int ent)
{
    /* 0x467770: the active list only */
    sobj *f = NULL;
    for (int i = 0; i < OBJECTS; i++) {
        sobj *x = &s->o[i];
        if (x->used && (x->state & ST_ACTIVE) && x->ent == ent && !strcmp(x->name, name) && (!f || before(x, f))) f = x;
    }
    return f;
}

/* 0x467260(name, ent, desc, params): call: the caller's GAS0 fields (-1 unset) or NULL; flags: the descriptor's */
static sobj *play(game *g, const char *name, int ent, const int *call, unsigned flags, int engine, const float *at)
{
    sfx_sys *s = g->sfx;
    if (!s || !name || !name[0]) return NULL;
    if (ent >= 0 && call && call[P_TYPE] != 1 && !in_range(g, ent)) return NULL;
    sobj *x = find_active(s, name, ent);
    if (x && x->p[P_TYPE] == 2) { x->refs++; return x; }
    int c[6] = { -1, -1, -1, -1, -1, -1 };
    if (call) memcpy(c, call, sizeof c);
    /* the player's car's own sounds: +20 (on a caller's priority that was unset, -1 + 20) */
    if (ent >= 0 && ent == g->player) c[P_PRIORITY] = call ? c[P_PRIORITY] + 20 : 20;
    sobj *o = NULL;
    for (int i = 0; i < OBJECTS && !o; i++)
        if (!s->o[i].used) o = &s->o[i];
    if (!o) return NULL;
    memset(o, 0, sizeof *o);
    int h[7], rate = 0;
    o->voice = snd_voice_new(g->sound, name, h, &rate);
    if (o->voice < 0) { o->voice = -1; return NULL; }
    o->used = 1;
    snprintf(o->name, sizeof o->name, "%.15s", name);
    o->ent = ent;
    o->flags = flags & 6 ? flags : flags | F_SFX;
    o->engine = engine;
    o->started = g->time;
    /* 0x467510: a GAS0 header, with its defaults (priority 50, 1 instance, type 0, volume 100, no random pitch) */
    static const int def[5] = { 50, 1, 0, 100, 0 };
    for (int k = 0; k < 5; k++) o->p[k] = h[6] ? (h[k] != -1 ? h[k] : def[k]) : -1;
    /* 0x467580: the caller's over it, its priority added; what is still unset takes the defaults but the priority */
    if (c[P_PRIORITY] != -1) o->p[P_PRIORITY] += c[P_PRIORITY];
    for (int k = 1; k < 5; k++) {
        if (c[k] != -1) o->p[k] = c[k];
        else if (o->p[k] == -1) o->p[k] = def[k];
    }
    o->p[P_RATE] = rate;    /* 0x47797a: the WAV's own rate */
    o->freq = (float)rate;
    o->volume = (float)o->p[P_VOLUME];
    if (at) {
        /* sfx_play_at: at an effect's place, left there (flag 0x200's fixing, done at once) */
        memcpy(o->pos, at, sizeof o->pos);
        o->state |= ST_FIXED;
    }
    if (s->trace) printf("  [%6.2f] sfx ask   %-12s at %-10s priority %d, instances %d, type %d, volume %d\n", g->time, o->name, ent_name(g, ent),
                         o->p[P_PRIORITY], o->p[P_INSTANCES], o->p[P_TYPE], o->p[P_VOLUME]);
    return start(g, o) && o->used ? o : NULL;
}

int sfx_play(game *g, const char *name, int ent)
{
    if (ent < 0) ent = g->player;   /* 0x468580: no object - the player's car (none: unplaced) */
    return play(g, name, ent, NULL, 0, 0, NULL) != NULL;
}

int sfx_play_shared(game *g, const char *name, int ent)
{
    if (ent < 0) ent = g->player;
    int c[6] = { -1, -1, 2, -1, -1, -1 };   /* 0x4685d0: type 2 */
    return play(g, name, ent, c, 0, 0, NULL) != NULL;
}

static void engine_start(game *g, int ent)
{
    /* 0x476240: the sample by the engine's row (0x476310: table 0x4ddcf0; vehicle kinds 6, 5, 7 - VDFC +24 - take
     * rows 4, 5, 6), looped, priority 79 for the player's car, the pitch callback 0x4761d0 */
    static const char *const row[7] = { "einp1.wav", "eihp.wav", "eishp.wav", "eisv.wav", "eitank.wav", "eimarx.wav", "aheli.wav" };
    const game_entity *e = &g->ent[ent];
    int kind = vsnd_kind(g, ent), r = kind == 6 ? 4 : kind == 5 ? 5 : kind == 7 ? 6 : e->engine_row;
    if (r < 0 || r > 6) return;
    int c[6] = { -1, -1, 1, -1, -1, -1 };
    if (ent == g->player) c[P_PRIORITY] = 0x4f;
    play(g, row[r], ent, c, 9, 1, NULL);
}

static void engine_stop(game *g, int ent)
{
    /* 0x4763b0: the engine's sample at the object, in the active list, is let go (0x467480) */
    for (int i = 0; i < OBJECTS; i++) {
        sobj *x = &g->sfx->o[i];
        if (x->used && x->engine && x->ent == ent && (x->state & ST_ACTIVE)) { release(g, x); return; }
    }
}

int sfx_event(game *g, int kind, int ent)
{
    if (ent < 0) ent = g->player;
    if (ent < 0) return 0;
    int loud = 0, c[6] = { -1, -1, -1, -1, -1, -1 };
    const char *name = NULL;
    switch (kind) {
    case SFX_ENGINE_ON: engine_start(g, ent); return 1;
    case SFX_ENGINE_OFF: engine_stop(g, ent); return 1;
    case SFX_HORN: return vsnd_horn(g, ent, 0);   /* 0x476440(ent, 0): the horn by vehicle kind (vsnd.c) */
    case SFX_LAND: if (ent != g->player) return 0; name = "vland.wav"; break;
    case SFX_VVCOLL: name = "vvcoll.wav"; loud = 1; break;
    case SFX_VBCOLL: name = "vbcoll.wav"; loud = 1; break;
    case SFX_EXPLODE: name = "vexplode.wav"; loud = 1; break;
    case SFX_MGUN: name = "vmgun.wav"; break;
    case SFX_MISSILE: name = "vmissile.wav"; break;
    case SFX_SKID_ON:
        /* 0x4683c0 case 10: the player's, once (0x467910), looped */
        if (ent != g->player || find_active(g->sfx, "vskid.wav", ent)) return 0;
        c[P_TYPE] = 1;
        return play(g, "vskid.wav", ent, c, 0, 0, NULL) != NULL;
    case SFX_SKID_OFF:
        if (ent == g->player) {
            sobj *x = find_active(g->sfx, "vskid.wav", ent);
            if (x) release(g, x);
        }
        return 1;
    case SFX_SIGN: name = "vcsign.wav"; break;
    default: return 0;
    }
    /* 0x468640 marks 5, 6 and 7 with flag 0x200: heard at full volume to 100 units, left where they started */
    return play(g, name, ent, loud ? c : NULL, loud ? F_LOUD : 0, 0, NULL) != NULL;
}

void sfx_siren(game *g, int ent, int on)
{
    if (ent < 0) return;
    if (on) play(g, "aps2.wav", ent, NULL, 0, 0, NULL);
    else {
        sobj *x = find_active(g->sfx, "aps2.wav", ent);
        if (x) release(g, x);
    }
}

int sfx_play_loop(game *g, const char *name, int ent)
{
    if (ent < 0) ent = g->player;
    int c[6] = { -1, -1, 1, -1, -1, -1 };   /* parameters of type 1 (0x476440 with its loop argument) */
    return play(g, name, ent, c, 0, 0, NULL) != NULL;
}

int sfx_play_at(game *g, const char *name, const float at[3])
{
    /* 0x468640 at the object 0x4540d0 made: flag 0x200, no parameters */
    return play(g, name, -1, NULL, F_LOUD, 0, at) != NULL;
}

int sfx_dashboard(const game *g, const char *name)
{
    /* 0x4765d0: nothing without the part or when its root is not the player's (+0x10 & 0x10); 0x467260(name, part,
     * 0, 0) - no parameters, so +20 priority by the root's flag, as sfx_play gives the player's car */
    if (!g || !g->sfx || g->player < 0) return 0;
    return play((game *)g, name, g->player, NULL, 0, 0, NULL) != NULL;
}

void sfx_stop(game *g, const char *name, int ent)
{
    if (!g->sfx) return;
    if (ent < 0) ent = g->player;
    sobj *x = find_active(g->sfx, name, ent);   /* 0x467770, then 0x467480 */
    if (x) release(g, x);
}

vsnd *sfx_vehicles(game *g) { return g->sfx ? g->sfx->veh : NULL; }
int sfx_trace(const game *g) { return g->sfx ? g->sfx->trace : 0; }

/* ---- once a frame ---- */

/* 0x4761d0: the engine's frequency from its rpm, 8268.75 x (1 + (rpm - 1050) x 0.00020202) Hz; flags 0x160 */
static int engine_pitch(game *g, sobj *o)
{
    const game_entity *e = &g->ent[o->ent];
    if (!e->has_car) return 0;
    o->freq = (e->car.engine.rpm - 1050.0f) * 0.00020202f * 8268.75f + 8268.75f;
    o->flags |= F_FREQ | F_VOLUME | F_PLACED;
    return 1;
}

/* 0x466ea0 / 0x466fa0 and what DirectSound does with them */
static void apply(game *g, sobj *o)
{
    sfx_sys *s = g->sfx;
    /* the volume: 0x5e2cc0[trunc(volume x 0.1 x level)] hundredths of a dB */
    int level = (o->flags & F_OTHER) ? s->level_other : s->level_sfx;
    int idx = (int)((double)o->volume * 0.1 * level);
    if (idx < 0) idx = 0;
    if (idx > 100) idx = 100;
    /* audioqa: 0x466ea0 hands SetVolume ftol(0x5e2cc0[idx]) (0x496690: truncated), whole hundredths of a dB */
    float amp = idx ? powf(10.0f, (float)(long)s->vtable[idx] / 2000.0f) : 0.0f;
    float gl = amp, gr = amp, freq = o->freq;
    o->amp = amp;
    o->gain = 1;
    o->pan = 0;
    o->dist = -1;
    if (o->ent >= 0 || (o->state & ST_FIXED)) {
        float p[3], v[3], d[3], lv[3];
        if (o->state & ST_FIXED) { memcpy(p, o->pos, sizeof p); memcpy(v, o->vel, sizeof v); }
        else { memcpy(p, g->ent[o->ent].pos, sizeof p); ent_vel(g, o->ent, v); }
        /* the player's car in an inside view sits at the listener (0x4a847c); the port's view is outside */
        if (o->state & ST_FIXED) {}
        else if (o->flags & F_LOUD) {
            /* 0x466fa0 with flag 0x200: placed once, then let go of its object */
            memcpy(o->pos, p, sizeof p);
            memcpy(o->vel, v, sizeof v);
            o->state |= ST_FIXED;
            o->ent = -1;
        }
        vsub(d, s->lpos, p);
        float dist = sqrtf(vdot(d, d)), mind = (o->flags & F_LOUD) ? MIN_LOUD : MIN_NEAR;
        /* DirectSound3D's distance law with rolloff 1: min / d, held at max distance */
        float dd = dist > MAX_DIST ? MAX_DIST : dist;
        float gain = dd > mind ? mind / dd : 1.0f;
        float x = 0;
        if (dist > 1e-4f) {
            for (int i = 0; i < 3; i++) d[i] /= dist;     /* now from the sound to the listener */
            x = -vdot(d, s->lright);                      /* where the sound is: -1 left .. 1 right */
            /* Doppler: f' = f (c - D vl) / (c - D vs), velocities along the line from the sound to the listener */
            memcpy(lv, s->lvel, sizeof lv);
            float vs = vdot(v, d), vl = vdot(lv, d);
            float num = SOUND_SPEED - DOPPLER * vl, den = SOUND_SPEED - DOPPLER * vs;
            if (num < SOUND_SPEED * 0.1f) num = SOUND_SPEED * 0.1f;
            if (den < SOUND_SPEED * 0.1f) den = SOUND_SPEED * 0.1f;
            freq *= num / den;
        }
        if (x > 1) x = 1;
        if (x < -1) x = -1;
        /* the pan: the far channel turned down (the port's law, ASSUMPTIONS.md) */
        gl = amp * gain * (x > 0 ? 1 - x : 1);
        gr = amp * gain * (x < 0 ? 1 + x : 1);
        o->gain = gain;
        o->pan = x;
        o->dist = dist;
    }
    snd_voice_set(g->sound, o->voice, gl, gr, freq);
    o->gsum2 += 0.25 * (double)(gl + gr) * (double)(gl + gr);
    o->gn++;
    o->flags &= ~(unsigned)0x1e0;
}

static void listener(game *g)
{
    /* 0x467a60: at the camera (0x4a85e8), turned with it (0x4a84c8's columns), at the player's car's velocity. The
     * port's camera: the front ends' chase view */
    sfx_sys *s = g->sfx;
    swr_camera cam;
    memset(&cam, 0, sizeof cam);
    game_camera(g, &cam, 11.0f, 3.5f);
    memcpy(s->lpos, cam.pos, sizeof s->lpos);
    memcpy(s->lright, cam.right, sizeof s->lright);
    ent_vel(g, g->player, s->lvel);
}

/* the events the port's game code does not raise itself: engines on and off (0x4761b0 at a car's making, 0x42b830
 * kinds 1 / 2, 0x42d560, the deaths' kind 2) and the player's landing (0x46fe20: kind 4 as the landed state clears) */
static void events(game *g, float dt)
{
    sfx_sys *s = g->sfx;
    vsnd_frame(g, dt);     /* vsnd.c: starters (0x42b830), the player's tyres (0x475ee0), dead drivers' horns */
    if (s->nent != g->nent) {
        free(s->engine_was);
        free(s->air_was);
        s->engine_was = calloc((size_t)g->nent + 1, 1);
        s->air_was = calloc((size_t)g->nent + 1, 1);
        s->nent = g->nent;
        if (!s->engine_was || !s->air_was) { s->nent = 0; return; }
    }
    for (int i = 0; i < g->nent; i++) {
        game_entity *e = &g->ent[i];
        if (!e->has_car) continue;
        int on = !e->dead && (e->car.flags & DYN_ENGINE_ON) && e->engine_row >= 0;
        if (on && !s->engine_was[i]) sfx_event(g, SFX_ENGINE_ON, i);
        if (!on && s->engine_was[i]) sfx_event(g, SFX_ENGINE_OFF, i);
        s->engine_was[i] = (unsigned char)on;
        int air = !!(e->car.flags & DYN_AIRBORNE);
        if (i == g->player && !air && s->air_was[i]) sfx_event(g, SFX_LAND, i);
        s->air_was[i] = (unsigned char)air;
    }
}

void sfx_frame(game *g, float dt)
{
    sfx_sys *s = g->sfx;
    if (!s) return;
    events(g, dt);
    /* 0x468010: loops that wait are tried again while voices are free */
    for (int i = 0; i < OBJECTS && count_active(s) < s->voices; i++) {
        sobj *o = &s->o[i];
        if (!o->used || !(o->state & ST_PARKED) || !o->p[P_TYPE]) continue;
        unsigned why = o->state & (PARK_VOICE | PARK_RANGE | PARK_MUTED | PARK_INSTANCE);
        if ((why & PARK_MUTED) && !(((o->flags & F_SFX) && s->level_sfx) || ((o->flags & F_OTHER) && s->level_other))) why = 0;
        if (!why) continue;
        may_play(g, o);         /* whatever it answers, the original puts it back in the list */
        if (o->used) activate(s, o);
    }
    /* 0x4680d0: beyond 600 units of the player's car, silenced; back in range, started again */
    if (g->player >= 0) {
        for (int i = 0; i < OBJECTS; i++) {
            sobj *o = &s->o[i];
            if (o->used && (o->state & ST_ACTIVE) && o->ent >= 0 && !in_range(g, o->ent)) {
                if (s->trace && (o->state & ST_PLAYING)) printf("  [%6.2f] sfx %-12s at %-10s out of range\n", g->time, o->name, ent_name(g, o->ent));
                park(g, o, PARK_RANGE);
            }
        }
        for (int i = 0; i < OBJECTS; i++) {
            sobj *o = &s->o[i];
            if (o->used && (o->state & ST_PARKED) && (o->state & PARK_RANGE) && o->p[P_TYPE] && o->ent >= 0 && in_range(g, o->ent)) {
                o->state &= ~(unsigned)ST_PARKED;
                start(g, o);
            }
        }
    }
    listener(g);
    /* 0x466b70: each sound in the active list */
    for (int i = 0; i < OBJECTS; i++) {
        sobj *o = &s->o[i];
        if (!o->used || !(o->state & ST_ACTIVE)) continue;
        if (!(o->state & ST_PLAYING)) {
            /* 0x467610: start it */
            if (o->p[P_TYPE] == 2) o->refs = 1;
            o->volume = (float)o->p[P_VOLUME];
            o->freq = (float)o->p[P_RATE];
            if (o->p[P_RANDOM]) {
                static const float pitch[10] = { 0.8f, 0.84f, 0.88f, 0.92f, 0.96f, 1.0f, 1.04f, 1.08f, 1.12f, 1.16f };   /* 0x4dc748 */
                o->freq *= pitch[rand() % 10];
            }
            if (o->engine && !engine_pitch(g, o)) { release(g, o); continue; }
            o->flags |= 0x1e0;
            apply(g, o);
            snd_voice_play(g->sound, o->voice, o->p[P_TYPE] != 0);
            o->state |= ST_PLAYING;
            if (s->trace)
                printf("  [%6.2f] sfx start %-12s at %-10s distance %6.1f  gain %.3f  pan %+.2f  volume %.3f  %5.0f Hz  priority %d\n", g->time, o->name,
                       o->ent >= 0 ? ent_name(g, o->ent) : (o->state & ST_FIXED) ? "(fixed)" : "-", o->dist, o->gain, o->pan, o->amp, o->freq,
                       o->p[P_PRIORITY]);
            continue;
        }
        if (o->p[P_TYPE] == 2) {
            if (!o->refs) { release(g, o); continue; }   /* nobody asked for it this frame */
            o->refs = 0;
        }
        if (!snd_voice_playing(g->sound, o->voice)) { release(g, o); continue; }   /* it has finished */
        if (o->ent >= 0) o->flags |= F_PLACED;
        o->volume = (float)o->p[P_VOLUME];
        if (o->p[P_RANDOM] != 1) o->freq = (float)o->p[P_RATE];
        if (o->engine && !engine_pitch(g, o)) { release(g, o); continue; }
        apply(g, o);
    }
    music_frame(g, dt);    /* 0x468830 (and 0x4686c0 on the first frame): music.c */
    if (s->trace >= 2 && g->time >= s->next_report) {
        s->next_report = g->time + 1.0;
        for (int i = 0; i < OBJECTS; i++) {
            sobj *o = &s->o[i];
            if (!o->used || !o->engine) continue;
            double ms = snd_voice_level(g->sound, o->voice, 1), mg = o->gn ? sqrt(o->gsum2 / o->gn) : 0;
            printf("  [%6.2f] sfx engine %-10s at %-10s (%d) %s distance %6.1f  gain %.3f (10/d)  pan %+.2f  %5.0f Hz  mix rms %7.1f  "
                   "rms / (volume x gain), over the last second %7.1f\n", g->time, o->name, ent_name(g, o->ent), o->ent,
                   (o->state & ST_PLAYING) ? "playing" : "waiting", o->dist, o->gain, o->pan, o->freq, sqrt(ms), mg > 0 ? sqrt(ms) / mg : 0.0);
            o->gsum2 = 0;
            o->gn = 0;
        }
    }
}

/* detail: I76PLYR.DEF's sound bytes as I76.EXE applies them when the in-game menu closes (0x44b9c0) and at the start:
 * 0x467100(channels) -> device +0x10, 0x4671d0(-1, -1, -1) - each level from 0x5e14de / df / e0, 1 counting as 0 -
 * music to 0x478a90, effects to device +0x14, voice (the radio) to +0x18 */
void sfx_set_levels(struct game *g, const uint8_t audio[6])
{
    sfx_sys *s = g ? g->sfx : NULL;
    if (!s) return;
    s->voices = audio[3];
    s->level_sfx = audio[1] == 1 ? 0 : audio[1];
    s->level_other = audio[2] == 1 ? 0 : audio[2];
    s->music_level = audio[0];
    music *m = g->sound ? snd_music(g->sound) : NULL;
    if (m) music_set_level(m, audio[0]);   /* 0x478a90 (level 1 is silence there) */
}
int sfx_music_level(const struct game *g) { return g && g->sfx ? g->sfx->music_level : -1; }

void sfx_menu(game *g, int on)
{
    sfx_sys *s = g->sfx;
    if (!s) return;
    snd_hold(g->sound, on);
    for (int i = 0; i < OBJECTS; i++) {
        sobj *o = &s->o[i];
        if (!o->used || !(o->state & ST_ACTIVE)) continue;
        if (on) {
            /* fixes: 0x4679a0 - every sound of the active list but those of descriptor flag 8 (the engines: they play
             * on under the menu, state 0x10) is stopped (0x4676d0); flag 1 is held (+0x78 |= 8); the rest go to the
             * parked list without a reason (0x477f90 / 0x467c10: a loop stays there, anything else is let go) */
            if (o->engine) continue;
            if (o->flags & 1) { snd_voice_pause(g->sound, o->voice); o->state |= ST_HELD; continue; }
            if (s->trace) printf("  [%6.2f] sfx menu  %-12s at %-10s stopped\n", g->time, o->name, ent_name(g, o->ent));
            park(g, o, 0);
        } else if (o->state & ST_HELD) {
            /* fixes: 0x467a20 - the active ones not playing (+0x78 & 4 clear) played again (0x467610), 8 cleared */
            snd_voice_play(g->sound, o->voice, o->p[P_TYPE] != 0);
            o->state &= ~(unsigned)ST_HELD;
        }
    }
}
