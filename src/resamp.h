/*
 * resamp.h - the port's sample-rate converter: a windowed-sinc (Kaiser) filter, evaluated polyphase from one table,
 * for any pair of rates, stereo, streaming. The port's own - nothing here is from I76.EXE (the original's music is the
 * CD's analog line and its effects are DirectSound's mix: music.h, snd.h).
 *
 * The filter: cut off at 0.46 of the lower rate's frequency with a 0.08-wide transition (pass band to 0.42, stop band
 * from 0.5 - so nothing folds back into the band below the lower rate's Nyquist frequency), a Kaiser window of beta
 * 10.06 (about 100 dB down in the stop band), 80 taps at the lower rate (40 either side). The table holds RESAMP_PHASES
 * points a tap, read with linear interpolation. Equal rates are passed through unchanged (no filtering at all).
 * The filter is centred: output frame n is the input at time n x in / out, the input read up to 40 lower-rate frames
 * ahead of it (so a source is pulled a little before its frames are heard).
 */
#ifndef I76_RESAMP_H
#define I76_RESAMP_H
#include <stdint.h>

#define RESAMP_PHASES 512

typedef struct resamp resamp;

/* the next input frame (two samples, 16-bit scale) into lr; 0 at the end of the input (zeros follow) */
typedef int (*resamp_pull)(void *user, float lr[2]);

/* in, out: rates in Hz (1 .. 768,000); NULL if out of memory */
resamp *resamp_new(int in, int out);
void resamp_free(resamp *r);
/* forget the input read so far (a new track): the next frame is the input's first */
void resamp_reset(resamp *r);
/* frames output frames added into acc (frames x 2 floats); returns the number made before the input ended and its
 * tail (the filter's half width) was out - less than frames only at the end */
int  resamp_run(resamp *r, float *acc, int frames, resamp_pull pull, void *user);
int  resamp_rate_in(const resamp *r);
int  resamp_rate_out(const resamp *r);
#endif
