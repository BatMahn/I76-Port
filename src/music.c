/* music.c - the CD music from a folder of WAV tracks (music.h says what was read from where) */
#include "music.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "sfx.h"

#define DEFAULT_LEVEL 3         /* 0x44d660: 0x5e14de = 3 */
#define POLL_MS       60000.0   /* 0x468830: 0xea60 (0x1388 in game state 6, which a mission is not: 0x401290 sets 5) */

struct music {
    char   path[MUSIC_TRACKS + 2][1024];   /* [t]: the file of track t, "" none */
    int    last;                /* 0x5773c4 */
    /* the device */
    int    mode;                /* MUSIC_STOPPED / MUSIC_PLAYING */
    int    track, end;          /* playing track, and the track whose start ends the run */
    FILE  *f;
    long   left;                /* bytes of the data chunk still to read */
    int    rate, chans, bits, align;
    unsigned phase;             /* the resampler: source frames advance by rate per output frame of the mix */
    int32_t hold[2];            /* the last output frame (held when the source is slower than the mix) */
    long   frames;              /* source frames read from this track */
    float  gain;                /* 0x478a90's volume, 0 .. 1 */
    /* the game's side (0x4dc7a0, 0x4dc7a8, 0x4dc7b0, 0x5774a8) */
    int    want, on, prev, started, level;
    double now_ms, next_ms;
};

static int ci_prefix(const char *s, const char *p)
{
    for (; *p; s++, p++)
        if (tolower((unsigned char)*s) != *p) return 0;
    return 1;
}

/* "track" NN ".wav", any case: the track number, else 0 */
static int track_number(const char *name)
{
    if (!ci_prefix(name, "track")) return 0;
    const char *p = name + 5;
    int n = 0, digits = 0;
    while (*p == ' ' || *p == '_' || *p == '-') p++;
    while (isdigit((unsigned char)*p) && digits < 3) { n = n * 10 + (*p - '0'); p++; digits++; }
    if (!digits || n < 1 || n > MUSIC_TRACKS) return 0;
    char ext[8];
    size_t l = strlen(p);
    if (l != 4) return 0;
    for (size_t i = 0; i <= l; i++) ext[i] = (char)tolower((unsigned char)p[i]);
    return strcmp(ext, ".wav") ? 0 : n;
}

music *music_open(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return NULL;
    music *m = calloc(1, sizeof *m);
    if (!m) { closedir(d); return NULL; }
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        int t = track_number(e->d_name);
        if (!t || m->path[t][0]) continue;
        snprintf(m->path[t], sizeof m->path[t], "%s/%s", dir, e->d_name);
        if (t > m->last) m->last = t;
    }
    closedir(d);
    if (!m->last) { free(m); return NULL; }
    m->mode = MUSIC_STOPPED;
    m->want = -1;
    m->prev = MUSIC_STOPPED;
    m->level = DEFAULT_LEVEL;
    const char *lv = getenv("I76_MUSIC_LEVEL");   /* the port's own: the options' music level, 0 .. 20 */
    if (lv && *lv) m->level = atoi(lv);
    music_set_level(m, m->level);
    return m;
}

music *music_open_game(const char *gamedir)
{
    DIR *d = opendir(gamedir && *gamedir ? gamedir : ".");
    if (!d) return NULL;
    char path[1024] = "";
    struct dirent *e;
    while ((e = readdir(d)) != NULL)
        if (ci_prefix(e->d_name, "music") && !e->d_name[5]) { snprintf(path, sizeof path, "%s/%s", gamedir, e->d_name); break; }
    closedir(d);
    return path[0] ? music_open(path) : NULL;
}

static void close_track(music *m)
{
    if (m->f) fclose(m->f);
    m->f = NULL;
    m->left = 0;
}

void music_close(music *m)
{
    if (!m) return;
    close_track(m);
    free(m);
}

int music_last(const music *m) { return m ? m->last : 0; }
int music_has(const music *m, int t) { return m && t >= 1 && t <= m->last && m->path[t][0]; }
int music_mode(const music *m) { return m ? m->mode : MUSIC_NONE; }
int music_track(const music *m) { return m && m->mode == MUSIC_PLAYING ? m->track : 0; }
double music_seconds(const music *m) { return m && m->rate ? (double)m->frames / m->rate : 0; }

static uint32_t le32(const unsigned char *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static unsigned le16(const unsigned char *p) { return (unsigned)p[0] | (unsigned)p[1] << 8; }

/* a WAV's header up to its data chunk; 0 if it is a PCM WAV the port reads */
static int open_track(music *m, int t)
{
    close_track(m);
    if (!music_has(m, t)) return -1;
    FILE *f = fopen(m->path[t], "rb");
    if (!f) return -1;
    unsigned char h[40];
    int fmt_ok = 0;
    if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) { fclose(f); return -1; }
    for (;;) {
        if (fread(h, 1, 8, f) != 8) break;
        uint32_t size = le32(h + 4);
        if (!memcmp(h, "fmt ", 4) && size >= 16) {
            unsigned char b[40];
            size_t n = size < sizeof b ? size : sizeof b;
            if (fread(b, 1, n, f) != n) break;
            if (size > n && fseek(f, (long)(size - n), SEEK_CUR)) break;
            if (size & 1) fseek(f, 1, SEEK_CUR);
            unsigned tag = le16(b);
            if (tag == 0xfffe && n >= 26) tag = le16(b + 24);   /* WAVE_FORMAT_EXTENSIBLE: the subformat's first word */
            m->chans = (int)le16(b + 2);
            m->rate = (int)le32(b + 4);
            m->align = (int)le16(b + 12);
            m->bits = (int)le16(b + 14);
            fmt_ok = tag == 1 && m->chans >= 1 && m->rate > 0 && m->rate <= 384000 &&   /* sweep: a damaged header's rate (the mix sums rate / 22,050 frames in an int) */
                      (m->bits == 8 || m->bits == 16 || m->bits == 24 || m->bits == 32) &&
                     m->align == m->chans * m->bits / 8;
        } else if (!memcmp(h, "data", 4)) {
            if (!fmt_ok) break;
            m->f = f;
            m->left = (long)size;
            m->track = t;
            m->frames = 0;
            m->phase = 0;
            return 0;
        } else if (fseek(f, (long)(size + (size & 1)), SEEK_CUR)) break;
    }
    fclose(f);
    return -1;
}

int music_play_range(music *m, int from, int to)
{
    if (!m) return -1;
    if (to > m->last + 1) to = m->last + 1;   /* the port: past the end of the disc is the end */
    if (from < 1 || from > m->last || to <= from || open_track(m, from)) return -1;   /* the data track cannot be played */
    m->end = to;
    m->mode = MUSIC_PLAYING;
    return 0;
}

int music_play(music *m, int t)
{
    /* 0x4787f0: t within the disc; a playing (or paused) one stopped first; to the start of max(t + 1, 15) */
    if (!m || t < 1 || t > m->last) return -1;
    if (m->mode == MUSIC_PLAYING || m->mode == MUSIC_PAUSED) music_stop(m);
    return music_play_range(m, t, t < 15 ? 15 : t + 1);
}

void music_stop(music *m)
{
    if (!m) return;
    close_track(m);
    m->mode = MUSIC_STOPPED;
    m->track = 0;
}

void music_set_level(music *m, int level)
{
    if (!m) return;
    /* 0x478a90: level 1 is silence; level x 3276 (ecx = 3276 v by its lea / sub chain), at most 0xffff */
    long v = level == 1 ? 0 : (long)level * 3276;
    if (v < 0) v = 0;
    if (v > 0xffff) v = 0xffff;
    m->level = level;
    m->gain = (float)v / 65535.0f;
}

/* the next source frame as 16-bit left and right; 0 at the end of the run */
static int next_frame(music *m, int32_t lr[2])
{
    while (m->left < m->align) {
        /* the next track of the run that has a file */
        int t = m->track + 1;
        close_track(m);
        while (t < m->end && open_track(m, t)) t++;
        if (t >= m->end) { music_stop(m); return 0; }
    }
    unsigned char b[64];
    int a = m->align > (int)sizeof b ? 0 : m->align;
    if (!a || fread(b, 1, (size_t)a, m->f) != (size_t)a) { m->left = 0; return next_frame(m, lr); }
    m->left -= a;
    m->frames++;
    int bytes = m->bits / 8;
    for (int c = 0; c < 2; c++) {
        const unsigned char *p = b + (c < m->chans ? c : 0) * bytes;
        int32_t v;
        if (bytes == 1) v = ((int32_t)p[0] - 128) * 256;
        else v = (int32_t)(int8_t)p[bytes - 1] * 256 + p[bytes - 2];   /* the top 16 bits */
        lr[c] = v;
    }
    return 1;
}

void music_mix(music *m, int32_t *acc, int frames, int rate)
{
    if (!m || m->mode != MUSIC_PLAYING || rate <= 0) return;
    for (int i = 0; i < frames && m->mode == MUSIC_PLAYING; i++) {
        /* the source frames that fall in this output frame, averaged; none (a slower source): the last held */
        int32_t sum[2] = { 0, 0 }, lr[2];
        int n = 0;
        m->phase += (unsigned)m->rate;
        while (m->phase >= (unsigned)rate) {
            m->phase -= (unsigned)rate;
            if (!next_frame(m, lr)) break;
            sum[0] += lr[0];
            sum[1] += lr[1];
            n++;
        }
        if (n) { m->hold[0] = sum[0] / n; m->hold[1] = sum[1] / n; }
        acc[i * 2] += (int32_t)((float)m->hold[0] * m->gain);
        acc[i * 2 + 1] += (int32_t)((float)m->hold[1] * m->gain);
    }
}

/* ---- the game's side ---- */

static void say(game *g, const char *what)
{
    char line[160];
    snprintf(line, sizeof line, "music: %s", what);
    game_log(g, line);
}

/* 0x4686c0: the mission's track */
static void mission_start(game *g, music *m)
{
    char line[120];
    m->want = (int)g->msn->wrld0;              /* WRLD +0 (0x492fd0 -> 0x4686b0) */
    m->prev = music_mode(m);                   /* 0x4784b0: 0x5774a8 */
    if (m->level <= 1 || !music_has(m, m->want)) {
        snprintf(line, sizeof line, "track %d %s", m->want, m->level <= 1 ? "not played (music level off)" : "not in the music folder - no music");
        m->want = -1;
        say(g, line);
        return;
    }
    music_play(m, m->want);
    m->prev = music_mode(m);                   /* 0x478640 */
    if (m->prev != MUSIC_PLAYING) { m->want = -1; say(g, "the track did not start"); return; }
    m->on = 1;
    snprintf(line, sizeof line, "track %d (on through track %d)", m->want, m->want < 15 ? 14 : m->want);
    say(g, line);
}

void music_frame(game *g, float dt)
{
    if (!g->sound) return;
    music *m = snd_music(g->sound);
    if (!snd_music_tried(g->sound)) {
        m = music_open_game(i76fs_dir(g->fs));
        snd_set_music(g->sound, m);
        if (m && sfx_music_level(g) >= 0) music_set_level(m, sfx_music_level(g));   /* detail: the options' level */
        if (!m) say(g, "no music folder (or no TrackNN.wav in it)");
        else mission_start(g, m);
    }
    if (!m) return;
    m->now_ms += (double)dt * 1000.0;          /* timeGetTime: the game's time here */
    /* 0x468830 */
    if (!m->on || !(m->now_ms > m->next_ms)) return;
    m->next_ms = m->now_ms + POLL_MS;
    int mode = music_mode(m);
    if (mode == MUSIC_OPEN || mode == MUSIC_NONE) { m->on = 0; return; }
    if (m->level <= 1 || mode == m->prev) return;   /* 0x478770: only a change of mode */
    m->prev = mode;
    if (m->want == -1) return;
    music_play(m, 2);                          /* game state 6 would play m->want again */
    m->prev = music_mode(m);
    char line[80];
    snprintf(line, sizeof line, "the run of tracks ended: track 2 (on through 14)%s", m->prev == MUSIC_PLAYING ? "" : " did not start");
    say(g, line);
}
