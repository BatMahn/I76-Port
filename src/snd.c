#include "snd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "music.h"

#define VOICES 8
#define QUEUE  16
#define PLACED SND_PLACED

typedef struct {
    uint8_t *file;        /* the whole file; pcm points into it */
    const uint8_t *pcm;
    uint32_t n, rate;
    double   at;          /* position in source samples */
    int      active;
    char     name[20];
    /* the placed voices (sfx.c): looping, paused, the two channels' gains and the playing rate */
    int      loop, paused, keep;   /* keep: a placed voice stays loaded when it ends (sfx.c frees it) */
    float    gain_l, gain_r;
    double   sum2;        /* what this voice has put into the mix: the sum of squares of its left-right mean, */
    long     nsum;        /* and how many frames (snd_voice_level) */
} voice;

struct snd {
    i76fs *fs;
    int    rate;
    voice  v[VOICES];
    voice  radio;
    voice  engine;
    int    engine_row;
    voice  placed[PLACED];
    struct { char name[20]; int priority; } q[QUEUE];
    int    nq, radio_priority;
    struct music *music;  /* music.c: the CD's tracks from the music folder */
    int    music_tried;
};

static int load(snd *s, voice *v, const char *name)
{
    size_t len = 0;
    uint8_t *d = i76fs_read(s->fs, name, &len);
    memset(v, 0, sizeof *v);
    if (!d) {
        /* the code names effects ".wav" (e.g. "cnote.wav"); in the archive they are .GPW */
        char alt[24];
        size_t l = strlen(name);
        if (l < 5 || l > 20 || strcmp(name + l - 4, ".wav")) return -1;
        memcpy(alt, name, l + 1);
        memcpy(alt + l - 4, ".gpw", 4);
        d = i76fs_read(s->fs, alt, &len);
        if (!d) return -1;
    }
    /* the RIFF may sit behind a GAS0 header: find it, then its fmt and data chunks */
    size_t o = 0;
    while (o + 12 <= len && memcmp(d + o, "RIFF", 4)) o++;
    if (o + 12 > len || memcmp(d + o + 8, "WAVE", 4)) { free(d); return -1; }
    uint32_t rate = 0, bits = 0, chans = 0, fmt = 0;
    for (size_t c = o + 12; c + 8 <= len;) {
        uint32_t size = bwd2_u32(d + c + 4);
        if (size > len - c - 8) size = (uint32_t)(len - c - 8);
        if (!memcmp(d + c, "fmt ", 4) && size >= 16) {
            fmt = bwd2_u16(d + c + 8);
            chans = bwd2_u16(d + c + 10);
            rate = bwd2_u32(d + c + 12);
            bits = bwd2_u16(d + c + 22);
        } else if (!memcmp(d + c, "data", 4)) {
            if (fmt != 1 || chans != 1 || bits != 8 || rate == 0) break;
            v->file = d;
            v->pcm = d + c + 8;
            v->n = size;
            v->rate = rate;
            v->active = 1;
            v->gain_l = v->gain_r = 1.0f;
            snprintf(v->name, sizeof v->name, "%.19s", name);
            return 0;
        }
        c += 8 + size + (size & 1);
    }
    free(d);
    return -1;
}

static void stop(voice *v)
{
    free(v->file);
    memset(v, 0, sizeof *v);
}

snd *snd_new(i76fs *fs, int rate)
{
    snd *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->fs = fs;
    s->rate = rate;
    s->engine_row = -1;
    return s;
}

void snd_free(snd *s)
{
    if (!s) return;
    for (int i = 0; i < VOICES; i++) stop(&s->v[i]);
    stop(&s->radio);
    stop(&s->engine);
    for (int i = 0; i < PLACED; i++) stop(&s->placed[i]);
    music_close(s->music);
    free(s);
}

int snd_play(snd *s, const char *name)
{
    for (int i = 0; i < VOICES; i++)
        if (!s->v[i].active) return load(s, &s->v[i], name);
    return -1;
}

void snd_radio_clear(snd *s)
{
    s->nq = 0;
    stop(&s->radio);
}

void snd_radio_stop(snd *s) { stop(&s->radio); }
int snd_radio_empty(const snd *s) { return !s->radio.active && s->nq == 0; }
const char *snd_radio_playing(const snd *s) { return s->radio.active ? s->radio.name : NULL; }

void snd_radio(snd *s, const char *name, int priority)
{
    if (s->radio.active || s->nq) {
        int head = s->radio.active ? s->radio_priority : s->q[0].priority;
        if (priority == 5) return;
        if (priority == 6 && head < 5) return;
        if (priority == 1 || (priority < 5 && head >= 5)) snd_radio_clear(s);
    }
    if (s->nq == QUEUE) return;
    int at = priority == 2 ? 0 : s->nq;
    memmove(&s->q[at + 1], &s->q[at], (size_t)(s->nq - at) * sizeof s->q[0]);
    snprintf(s->q[at].name, sizeof s->q[at].name, "%.19s", name);
    s->q[at].priority = priority;
    s->nq++;
    if (priority == 2) stop(&s->radio);   /* it takes over from the clip that was playing */
}

void snd_engine(snd *s, int row, float rpm)
{
    static const char *const idle[6] = { "einp1.wav", "eihp.wav", "eishp.wav", "eisv.wav", "eitank.wav", "eimarx.wav" };   /* 0x4ddcf0 */
    if (row != s->engine_row) {
        stop(&s->engine);
        s->engine_row = row;
        if (row >= 0 && row < 6) load(s, &s->engine, idle[row]);
    }
    if (s->engine.active) s->engine.rate = (uint32_t)(((rpm - 1050.0f) * 0.00020202f + 1.0f) * 8268.75f);   /* 0x4761d0 */
}

/* one voice into the stereo accumulator (acc: frames x 2); level: the port's own scale for a full-volume sample */
static void mix_voice(voice *v, int rate, int32_t *acc, int frames, double level)
{
    double step = (double)v->rate / (double)rate;
    double gl = v->gain_l * level, gr = v->gain_r * level;
    for (int i = 0; i < frames && v->active; i++) {
        if (v->loop && v->n > 2)
            while (v->at >= (double)(v->n - 1)) v->at -= (double)(v->n - 1);
        uint32_t k = (uint32_t)v->at;
        if (k + 1 >= v->n) {
            if (v->loop) break;
            if (v->keep) { v->paused = 1; v->at = 0; }
            else stop(v);
            break;
        }
        double f = v->at - (double)k;
        double a = (double)v->pcm[k] - 128.0, b = (double)v->pcm[k + 1] - 128.0, x = a + (b - a) * f;
        int32_t l = (int32_t)(x * gl), r = (int32_t)(x * gr);
        acc[i * 2] += l;
        acc[i * 2 + 1] += r;
        v->sum2 += 0.25 * (double)(l + r) * (double)(l + r);
        v->nsum++;
        v->at += step;
    }
}

void snd_mix(snd *s, int16_t *out, int frames)
{
    while (frames > 0) {
        int32_t acc[1024];
        int n = frames > 512 ? 512 : frames;
        memset(acc, 0, sizeof acc);
        for (int i = 0; i < VOICES; i++)
            if (s->v[i].active) mix_voice(&s->v[i], s->rate, acc, n, 160.0);
        if (!s->radio.active && s->nq) {
            /* the next clip in line; one that cannot be loaded is dropped */
            s->radio_priority = s->q[0].priority;
            load(s, &s->radio, s->q[0].name);
            memmove(&s->q[0], &s->q[1], (size_t)(--s->nq) * sizeof s->q[0]);
        }
        if (s->radio.active) mix_voice(&s->radio, s->rate, acc, n, 160.0);
        if (s->engine.active && s->engine.n > 2) {
            /* looped, at half the level of the rest (the port's own balance) */
            s->engine.loop = 1;
            mix_voice(&s->engine, s->rate, acc, n, 80.0);
        }
        for (int i = 0; i < PLACED; i++)
            if (s->placed[i].active && !s->placed[i].paused) mix_voice(&s->placed[i], s->rate, acc, n, 160.0);
        music_mix(s->music, acc, n, s->rate);     /* music.c: the CD's track, unplaced */
        for (int i = 0; i < n * 2; i++) out[i] = (int16_t)(acc[i] > 32767 ? 32767 : acc[i] < -32768 ? -32768 : acc[i]);
        out += n * 2;
        frames -= n;
    }
}

/* ---- the placed voices (sfx.c) ---- */

int snd_voice_new(snd *s, const char *name, int header[7], int *rate)
{
    for (int i = 0; i < PLACED; i++) {
        voice *v = &s->placed[i];
        if (v->active) continue;
        if (load(s, v, name)) return -1;
        for (int k = 0; k < 6; k++) header[k] = -1;
        header[6] = 0;
        /* the GAS0 header (0x477690: a sample whose first dword is "GAS0" carries 0x1c bytes of parameters) */
        if (v->pcm - v->file >= 28 && !memcmp(v->file, "GAS0", 4))
        {
            for (int k = 0; k < 6; k++) header[k] = (int)bwd2_u32(v->file + 4 + 4 * k);
            header[6] = 1;
        }
        *rate = (int)v->rate;
        v->paused = v->keep = 1;
        v->gain_l = v->gain_r = 0;
        return i;
    }
    return -1;
}

static voice *placed(snd *s, int h) { return h >= 0 && h < PLACED && s->placed[h].active ? &s->placed[h] : NULL; }

void snd_voice_play(snd *s, int h, int loop)
{
    voice *v = placed(s, h);
    if (v) { v->paused = 0; v->loop = loop; }
}

void snd_voice_pause(snd *s, int h)
{
    voice *v = placed(s, h);
    if (v) v->paused = 1;
}

void snd_voice_set(snd *s, int h, float gain_l, float gain_r, float rate)
{
    voice *v = placed(s, h);
    if (!v) return;
    v->gain_l = gain_l;
    v->gain_r = gain_r;
    if (rate < 100.0f) rate = 100.0f;           /* DirectSound's DSBFREQUENCY_MIN .. MAX */
    if (rate > 100000.0f) rate = 100000.0f;
    v->rate = (uint32_t)rate;
}

int snd_voice_playing(const snd *s, int h)
{
    return h >= 0 && h < PLACED && s->placed[h].active && !s->placed[h].paused;
}

void snd_voice_free(snd *s, int h)
{
    if (h >= 0 && h < PLACED) stop(&s->placed[h]);
}

double snd_voice_level(snd *s, int h, int reset)
{
    if (h < 0 || h >= PLACED) return 0;
    voice *v = &s->placed[h];
    double r = v->nsum ? v->sum2 / (double)v->nsum : 0;
    if (reset) { v->sum2 = 0; v->nsum = 0; }
    return r;
}

void snd_set_music(snd *s, struct music *m)
{
    if (!s) return;
    if (s->music != m) music_close(s->music);
    s->music = m;
    s->music_tried = 1;
}

struct music *snd_music(snd *s) { return s ? s->music : NULL; }
int snd_music_tried(const snd *s) { return s ? s->music_tried : 1; }
