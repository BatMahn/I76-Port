/*
 * i76audio.h - the game's sound device (the port's own; the original's DirectSound set-up is in snd.h / sfx.h): the
 * mix pushed to SDL3's default playback device a little ahead of the picture.
 *
 *   - the rate: the device's own (SDL_GetAudioDeviceFormat; 44,100 if it says none), so SDL converts nothing - the
 *     effects are mixed at 22,050 as always and converted by snd.c (resamp.h), the music goes from its rip's rate
 *     straight to the device's. SDL3's own converter measured 40 dB THD+N on a 15 kHz tone from 44,100 to 48,000
 *     (resamp.c: 86 dB, the 16-bit test tone's own limit), so the port does the converting.
 *   - latency: the queue is kept AUDIO_MIN_MS ahead (plus SDL's device buffer); when the queue is found empty while
 *     playing (an underrun: a frame took longer than the queue) the lead grows by half, up to AUDIO_MAX_MS, and
 *     shrinks back by a tenth after each AUDIO_CALM_S seconds without one (an empty queue after more than a second
 *     without a fill - between missions, while loading - is a fresh start, not an underrun)
 *   - devices: SDL3 moves a stream opened on the default device to the new default by itself (headphones
 *     unplugged); when the device itself is lost (SDL_EVENT_AUDIO_DEVICE_REMOVED for the stream's device) the stream
 *     is opened again on the default, or as soon as a playback device is added; on any device event the device's
 *     rate is looked at again and the mix follows it. A stream the game had paused (window in the background) stays
 *     paused when it is opened again.
 *
 * Test hooks (environment): I76_AUDIO_LOG=1 prints the queue once a second and every change; I76_AUDIO_STALL=
 * "ms:every_s" sleeps ms milliseconds in every every_s-th second's first fill (a slow frame); I76_AUDIO_DROP=t pushes
 * a synthetic SDL_EVENT_AUDIO_DEVICE_REMOVED for the stream's device t seconds after it opened (SDL has no way to
 * unplug a device of its dummy / disk drivers).
 */
#ifndef I76_AUDIO_H
#define I76_AUDIO_H
#include <SDL3/SDL.h>

#include "../src/snd.h"

#define AUDIO_MIN_MS 60
#define AUDIO_MAX_MS 400
#define AUDIO_CALM_S 20

typedef struct i76audio i76audio;

/* never NULL but out of memory; with no device it waits for one (i76audio_stream NULL) */
i76audio *i76audio_open(void);
void i76audio_close(i76audio *a);
/* the stream now (NULL: no device) - for pausing it and for the cutscenes */
SDL_AudioStream *i76audio_stream(const i76audio *a);
/* an SDL event: the audio device ones are handled (1), anything else is left (0) */
int  i76audio_event(i76audio *a, const SDL_Event *e);
/* once a frame: the mix (s; NULL: silence) topped up to the lead */
void i76audio_fill(i76audio *a, snd *s);
#endif
