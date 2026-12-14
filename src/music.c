/* music.c - the CD music from a folder of ripped tracks (music.h says what was read from where) */
#include "music.h"

#include <ctype.h>
#include <math.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "musicdec.h"
#include "resamp.h"
#include "sfx.h"

#define DEFAULT_LEVEL 3         /* 0x44d660: 0x5e14de = 3 */
#define POLL_MS       60000.0   /* 0x468830: 0xea60 (0x1388 in game state 6, which a mission is not: 0x401290 sets 5) */

struct music {
    char   path[MUSIC_TRACKS + 2][1024];   /* [t]: the file of track t, "" none */
    int    kind[MUSIC_TRACKS + 2];         /* [t]: its MUSICDEC_ format (the port's: WAV, FLAC, OGG, MP3 rips) */
    int    last;                /* 0x5773c4 */
    /* the device */
    int    mode;                /* MUSIC_STOPPED / MUSIC_PLAYING */
    int    track, end;          /* playing track, and the track whose start ends the run */
    FILE  *f;
    long   left;                /* bytes of the data chunk still to read */
    int    rate, chans, bits, align;
    musicdec *dec;              /* a track read through miniaudio (musicdec.h) instead of f */
    int16_t dbuf[2048];         /* its decoded frames, chans samples each */
    int    dn, dpos;            /* frames in dbuf, the next one */
    resamp *rs;                 /* audioqa: the resampler from the track's rate to the mix's (resamp.h) */
    int    stash, draining;     /* a frame of a next track at another rate held back (in stashed); the run's end is
                                 * read and the resampler's tail still to come out */
    int32_t stashed[2];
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

/* the port's: the rips it plays, by extension (any case); a track with several takes the first kind in this order */
static const struct { const char *ext; int kind; } kinds[] = {
    { ".wav", MUSICDEC_WAV }, { ".flac", MUSICDEC_FLAC }, { ".ogg", MUSICDEC_VORBIS }, { ".mp3", MUSICDEC_MP3 },
};

/* "track" NN then ".wav", ".flac", ".ogg" or ".mp3", any case: the track number (and *kind), else 0 */
static int track_number(const char *name, int *kind)
{
    if (!ci_prefix(name, "track")) return 0;
    const char *p = name + 5;
    int n = 0, digits = 0;
    while (*p == ' ' || *p == '_' || *p == '-') p++;
    while (isdigit((unsigned char)*p) && digits < 3) { n = n * 10 + (*p - '0'); p++; digits++; }
    if (!digits || n < 1 || n > MUSIC_TRACKS) return 0;
    char ext[8];
    size_t l = strlen(p);
    if (l < 4 || l > 5) return 0;
    for (size_t i = 0; i <= l; i++) ext[i] = (char)tolower((unsigned char)p[i]);
    for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++)
        if (!strcmp(ext, kinds[k].ext)) { *kind = kinds[k].kind; return n; }
    return 0;
}

music *music_open(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return NULL;
    music *m = calloc(1, sizeof *m);
    if (!m) { closedir(d); return NULL; }
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        int kind = 0, t = track_number(e->d_name, &kind);
        if (!t || (m->path[t][0] && m->kind[t] <= kind)) continue;
        snprintf(m->path[t], sizeof m->path[t], "%s/%s", dir, e->d_name);
        m->kind[t] = kind;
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
    musicdec_close(m->dec);
    m->dec = NULL;
    m->dn = m->dpos = 0;
    m->left = 0;
}

void music_close(music *m)
{
    if (!m) return;
    close_track(m);
    resamp_free(m->rs);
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
static int open_wav(music *m, int t)
{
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
            return 0;
        } else if (fseek(f, (long)(size + (size & 1)), SEEK_CUR)) break;
    }
    fclose(f);
    return -1;
}

/* the port's: a FLAC, OGG Vorbis or MP3 rip, or a WAV open_wav does not read (float, ADPCM, ...), through miniaudio */
static int open_decoded(music *m, int t)
{
    int rate = 0, chans = 0;
    musicdec *d = musicdec_open(m->path[t], m->kind[t], &rate, &chans);
    if (!d) return -1;
    if (rate > 384000 || chans > 64) { musicdec_close(d); return -1; }   /* open_wav's rate limit (the mix's int sums) */
    m->dec = d;
    m->rate = rate;
    m->chans = chans;
    m->bits = 16;
    m->align = chans * 2;
    m->dn = m->dpos = 0;
    m->track = t;
    m->frames = 0;
    return 0;
}

static int open_track(music *m, int t)
{
    close_track(m);
    if (!music_has(m, t)) return -1;
    if (m->kind[t] == MUSICDEC_WAV && !open_wav(m, t)) return 0;
    return open_decoded(m, t);
}

int music_play_range(music *m, int from, int to)
{
    if (!m) return -1;
    if (to > m->last + 1) to = m->last + 1;   /* the port: past the end of the disc is the end */
    if (from < 1 || from > m->last || to <= from || open_track(m, from)) return -1;   /* the data track cannot be played */
    m->end = to;
    m->stash = m->draining = 0;
    if (m->rs) resamp_reset(m->rs);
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
    m->stash = m->draining = 0;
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
    if (m->dec) {
        if (m->dpos >= m->dn) {
            m->dpos = 0;
            m->dn = (int)musicdec_read(m->dec, m->dbuf, (long)(sizeof m->dbuf / sizeof m->dbuf[0]) / m->chans);
        }
        if (m->dpos < m->dn) {
            const int16_t *p = m->dbuf + (size_t)m->dpos++ * (size_t)m->chans;
            m->frames++;
            lr[0] = p[0];
            lr[1] = p[m->chans > 1 ? 1 : 0];
            return 1;
        }
        musicdec_close(m->dec);   /* its end: on to the next track as below */
        m->dec = NULL;
        m->left = 0;
    }
    while (!m->dec && m->left < m->align) {
        /* the next track of the run that has a file */
        int t = m->track + 1;
        close_track(m);
        while (t < m->end && open_track(m, t)) t++;
        if (t >= m->end) { music_stop(m); return 0; }
    }
    if (m->dec) return next_frame(m, lr);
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

/* audioqa: the resampler's input - the run's next frame; 0 at its end (the mode is then stopped: the resampler's tail
 * still comes out), or when the next track of the run is at another rate (its first frame held for a new resampler) */
static int pull_frame(void *user, float lr[2])
{
    music *m = user;
    int32_t v[2];
    if (m->mode != MUSIC_PLAYING) return 0;
    int rate = m->rate;
    if (!next_frame(m, v)) { m->draining = 1; return 0; }
    if (m->rate != rate) {
        m->stash = 1;
        m->stashed[0] = v[0];
        m->stashed[1] = v[1];
        return 0;
    }
    lr[0] = (float)v[0];
    lr[1] = (float)v[1];
    return 1;
}

/* the stashed first frame of a track at a new rate, then the run as before */
static int pull_stashed(void *user, float lr[2])
{
    music *m = user;
    if (m->stash) {
        m->stash = 0;
        lr[0] = (float)m->stashed[0];
        lr[1] = (float)m->stashed[1];
        return 1;
    }
    return pull_frame(user, lr);
}

void music_mix(music *m, int32_t *acc, int frames, int rate)
{
    /* audioqa: the track's frames through resamp.c's windowed-sinc filter to the mix's rate (equal rates: as they are),
     * at 0x478a90's level. Replaces the old averaging (KNOWN_ISSUES: 31 - 38 dB THD+N for 32 / 48 kHz rips) */
    if (!m || rate <= 0 || (m->mode != MUSIC_PLAYING && !m->draining)) return;
    float f[2 * 512];
    while (frames > 0) {
        int n = frames > 512 ? 512 : frames;
        if (!m->rs || (!m->stash && resamp_rate_in(m->rs) != m->rate) || resamp_rate_out(m->rs) != rate) {
            /* a new rate on either side: a new filter (from silence - a track's start) */
            resamp_free(m->rs);
            m->rs = m->rate > 0 ? resamp_new(m->rate, rate) : NULL;
            if (!m->rs) { m->draining = 0; return; }
        }
        memset(f, 0, sizeof(float) * 2 * (size_t)n);
        int stash = m->stash, got = resamp_run(m->rs, f, n, stash ? pull_stashed : pull_frame, m);
        for (int i = 0; i < 2 * got; i++) acc[i] += (int32_t)lrintf(f[i] * m->gain);
        acc += 2 * got;
        frames -= got;
        if (got == n) continue;
        /* the filter's input ended: a track at another rate goes on through a new one, else the run is over */
        if (m->stash && m->mode == MUSIC_PLAYING) { resamp_free(m->rs); m->rs = NULL; continue; }
        m->draining = 0;
        if (m->rs) resamp_reset(m->rs);
        return;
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
        if (!m) say(g, "no music folder (or no TrackNN.wav / .flac / .ogg / .mp3 in it)");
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
