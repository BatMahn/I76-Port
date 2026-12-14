/*
 * snd.h - sound: the game's samples (.WAV, and .GPW - a "GAS0" header in front of a WAV; all 8-bit mono, 11,025 Hz
 * but one at 22,050) mixed to 16-bit mono, and the radio queue.
 *
 * The radio (I76.EXE 0x46fa70; the script's cb / cbPrior / cbFrom...): clips wait in a list and play one after
 * another. A new clip of priority 1 - or of any priority below 5 while the one playing is 5 or above - empties the
 * list first (0x46fd20); priority 2 goes to the front; the script's plain "cb" is priority 3 and goes to the end.
 * The engine (0x476240, 0x476310, 0x4761d0): one looping sample chosen by the engine's row in COMPNENT.CDF -
 * einp1, eihp, eishp, eisv - played at 8268.75 x (1 + (rpm - 1050) / 4950) Hz.
 * The mix is stereo (the original's primary buffer: 0x477ff0 sets 2 channels, 8 bits, 11,025 Hz - 22,050 while a
 * cutscene plays, 0x44e6e0); the radio and the one-off samples sit in the middle. Placed sounds (sfx.h) play on the
 * voices below, which carry a gain per channel and a rate that sfx.c sets every frame. Mixing levels are the port's own
 * (ASSUMPTIONS.md).
 *
 * audioqa: a voice plays its buffer as DirectSound does - a loop goes from its last frame straight on to its first
 * (the period is the whole buffer), a one-shot plays every frame and stops (a sample that ends off silence clicks
 * there, as it did in the original; aheli.wav and eishp.wav loop with a step at the joint in the data itself). The
 * frames are read through a windowed sinc (snd.c KHALF; was linear interpolation, whose images of an 11,025 Hz sample
 * reached -8 dB) at the rate sfx.c sets (DirectSound's SetFrequency: whole hertz, 100 .. 100,000). The effects are
 * mixed at the rate given to snd_new (22,050: game.c) and clipped once at the end, as DirectSound's mixer saturates;
 * snd_set_output converts them (resamp.h) for a device at 44,100 or 48,000 without changing them.
 */
#ifndef I76_SND_H
#define I76_SND_H
#include <stdint.h>

#include "i76fs.h"

typedef struct snd snd;

snd *snd_new(i76fs *fs, int rate);
void snd_free(snd *s);
/* a one-off sample ("cnote.wav"); 0 if it started */
int  snd_play(snd *s, const char *name);
void snd_radio(snd *s, const char *name, int priority);
/* fixes: the in-game menu's pause (0x4679a0, on) and resume (0x467a20, off) of the unplaced voices: one-shots stop,
 * the radio holds its place */
void snd_hold(snd *s, int on);
void snd_radio_clear(snd *s);            /* killCB */
void snd_radio_stop(snd *s);             /* stopCB: the clip playing */
int  snd_radio_empty(const snd *s);      /* isCBEmpty */
const char *snd_radio_playing(const snd *s);
/* the engine loop: the COMPNENT.CDF engine row (-1: none) and the rpm now */
void snd_engine(snd *s, int engine_row, float rpm);
/* the next frames of the mix: out holds frames x 2 samples, left then right, at the output's rate */
void snd_mix(snd *s, int16_t *out, int frames);
/* audioqa: the rate snd_mix writes (default: the mix's rate given to snd_new). Another rate: the effects are still
 * mixed at the mix's rate and converted (resamp.h), so they sound the same; the music (music.c) is resampled from its
 * own rate straight to the output's - a 44,100 Hz output plays a CD rip as it is */
void snd_set_output(snd *s, int rate);
int  snd_output_rate(const snd *s);

/* placed voices, for sfx.c. snd_voice_new loads a sample paused and silent: header gets the six GAS0 fields
 * (priority, instances, type, volume, random pitch, rate; -1 each when unset) and header[6] = 1 if the file has a
 * GAS0 header at all (0 and all -1 if not); rate gets the WAV's sample rate. -1 if it cannot be loaded or all SND_PLACED voices are taken */
#define SND_PLACED 32
int  snd_voice_new(snd *s, const char *name, int header[7], int *rate);
void snd_voice_play(snd *s, int h, int loop);      /* starts, or goes on from where it was paused */
void snd_voice_pause(snd *s, int h);
void snd_voice_set(snd *s, int h, float gain_l, float gain_r, float rate);
int  snd_voice_playing(const snd *s, int h);       /* 0 once paused or, unlooped, at its end */
void snd_voice_free(snd *s, int h);
/* the mean square of what the voice has put into the mix since the last reset (16-bit units, left-right mean) */
double snd_voice_level(snd *s, int h, int reset);

/* the music (music.h), mixed in with the rest; snd_free closes it. snd_music_tried: snd_set_music has been called
 * (with NULL too: there is no music folder) */
struct music;
void snd_set_music(snd *s, struct music *m);
struct music *snd_music(snd *s);
int  snd_music_tried(const snd *s);
#endif
