/* i76audio.c - the game's sound device (i76audio.h) */
#include "i76audio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct i76audio {
    SDL_AudioStream *stream;
    SDL_AudioDeviceID dev;      /* the stream's (logical) device */
    int    rate;                /* the device's rate: the stream's input and the mix's output */
    int    lead_ms;             /* how far ahead the queue is kept */
    int    pushed;              /* something has been queued since the stream opened (an empty queue is then a dry run) */
    int    underruns;
    Uint64 calm_since, opened, next_log, last_fill;
    int    log, stall_ms, stall_every, drop_s, dropped, stalled_s;
    char   why[64];
};

static int device_rate(SDL_AudioDeviceID dev)
{
    SDL_AudioSpec spec;
    int frames = 0;
    if (!SDL_GetAudioDeviceFormat(dev, &spec, &frames) || spec.freq < 8000 || spec.freq > 192000) return 44100;
    return spec.freq;
}

static void say(i76audio *a, const char *what)
{
    printf("sound: %s (%d Hz, %d ms ahead)\n", what, a->rate, a->lead_ms);
}

static int open_stream(i76audio *a, int paused)
{
    a->rate = device_rate(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK);
    const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, a->rate };
    a->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (!a->stream) { a->dev = 0; return -1; }
    a->dev = SDL_GetAudioStreamDevice(a->stream);
    /* the logical device's own rate can differ from what the default reported: follow it */
    int r = device_rate(a->dev);
    if (r != a->rate) {
        a->rate = r;
        const SDL_AudioSpec s2 = { SDL_AUDIO_S16, 2, r };
        SDL_SetAudioStreamFormat(a->stream, &s2, NULL);
    }
    a->pushed = 0;
    a->opened = SDL_GetTicksNS();
    if (!paused) SDL_ResumeAudioStreamDevice(a->stream);
    return 0;
}

i76audio *i76audio_open(void)
{
    i76audio *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->lead_ms = AUDIO_MIN_MS;
    const char *e = getenv("I76_AUDIO_LOG");
    a->log = e && atoi(e);
    e = getenv("I76_AUDIO_STALL");
    if (e && sscanf(e, "%d:%d", &a->stall_ms, &a->stall_every) != 2) a->stall_ms = 0;
    e = getenv("I76_AUDIO_DROP");
    a->drop_s = e ? atoi(e) : 0;
    if (open_stream(a, 0)) fprintf(stderr, "no sound: %s (waiting for a playback device)\n", SDL_GetError());
    else if (a->log) say(a, "opened");
    a->calm_since = SDL_GetTicksNS();
    return a;
}

void i76audio_close(i76audio *a)
{
    if (!a) return;
    if (a->stream) SDL_DestroyAudioStream(a->stream);
    free(a);
}

SDL_AudioStream *i76audio_stream(const i76audio *a) { return a ? a->stream : NULL; }

int i76audio_event(i76audio *a, const SDL_Event *e)
{
    if (!a || (e->type != SDL_EVENT_AUDIO_DEVICE_ADDED && e->type != SDL_EVENT_AUDIO_DEVICE_REMOVED &&
               e->type != SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED))
        return 0;
    if (e->adevice.recording) return 1;
    if (e->type == SDL_EVENT_AUDIO_DEVICE_REMOVED && a->stream && e->adevice.which == a->dev) {
        /* the stream's own device is gone (SDL could not move it to another): open the default again */
        int paused = SDL_AudioStreamDevicePaused(a->stream);
        SDL_DestroyAudioStream(a->stream);
        a->stream = NULL;
        if (open_stream(a, paused)) printf("sound: the device was lost; waiting for another\n");
        else say(a, "the device was lost; opened the default again");
        return 1;
    }
    if (e->type == SDL_EVENT_AUDIO_DEVICE_ADDED && !a->stream) {
        if (!open_stream(a, 0)) say(a, "a playback device came: opened");
        return 1;
    }
    if (a->stream) {
        /* another device came or went, or a format changed: the default may have moved - follow the device's rate */
        int r = device_rate(a->dev);
        if (r != a->rate) {
            a->rate = r;
            const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, r };
            SDL_SetAudioStreamFormat(a->stream, &spec, NULL);   /* what is queued plays on at its old rate */
            say(a, "the device's rate changed");
        }
    }
    return 1;
}

void i76audio_fill(i76audio *a, snd *s)
{
    if (!a) return;
    const Uint64 now = SDL_GetTicksNS();
    if (a->drop_s && !a->dropped && a->stream && now - a->opened >= (Uint64)a->drop_s * 1000000000u) {
        SDL_Event ev;
        memset(&ev, 0, sizeof ev);
        ev.type = SDL_EVENT_AUDIO_DEVICE_REMOVED;
        ev.adevice.which = a->dev;
        SDL_PushEvent(&ev);
        a->dropped = 1;
        printf("sound: test - the device's removal pushed\n");
    }
    if (a->stall_ms > 0 && a->stall_every > 0) {
        int sec = (int)(now / 1000000000u);
        if (sec % a->stall_every == 0 && sec != a->stalled_s) { a->stalled_s = sec; SDL_Delay((Uint32)a->stall_ms); }
    }
    if (!a->stream) return;
    if (s && snd_output_rate(s) != a->rate) snd_set_output(s, a->rate);
    /* back after more than a second without a fill (between missions, a loading pause): a fresh start, no underrun */
    if (now - a->last_fill > 1000000000u) a->pushed = 0;
    a->last_fill = now;
    int queued = SDL_GetAudioStreamQueued(a->stream) / 4;
    const int paused = SDL_AudioStreamDevicePaused(a->stream);
    if (!paused && a->pushed && queued == 0) {
        /* ran dry: the frame took longer than the lead */
        a->underruns++;
        a->calm_since = now;
        if (a->lead_ms < AUDIO_MAX_MS) {
            a->lead_ms = a->lead_ms * 3 / 2 > AUDIO_MAX_MS ? AUDIO_MAX_MS : a->lead_ms * 3 / 2;
            snprintf(a->why, sizeof a->why, "the queue ran dry (%d so far)", a->underruns);
            say(a, a->why);
        }
    } else if (now - a->calm_since > (Uint64)AUDIO_CALM_S * 1000000000u) {
        a->calm_since = now;
        if (a->lead_ms > AUDIO_MIN_MS) {
            a->lead_ms = a->lead_ms * 9 / 10 < AUDIO_MIN_MS ? AUDIO_MIN_MS : a->lead_ms * 9 / 10;
            if (a->log) say(a, "calm: the lead shrinks");
        }
    }
    int want = (int)((long)a->rate * a->lead_ms / 1000) - queued;
    while (want > 0) {
        int16_t pcm[2 * 1024];
        int n = want > 1024 ? 1024 : want;
        if (s) snd_mix(s, pcm, n);
        else memset(pcm, 0, sizeof(int16_t) * 2 * (size_t)n);
        SDL_PutAudioStreamData(a->stream, pcm, n * 4);
        a->pushed = 1;
        want -= n;
    }
    if (a->log && now >= a->next_log) {
        a->next_log = now + 1000000000u;
        printf("sound: %d frames queued, %d underruns, lead %d ms, %d Hz%s\n", queued, a->underruns, a->lead_ms, a->rate, paused ? ", paused" : "");
    }
}
