/*
 * musicdec.h - the music's compressed rips (FLAC, MP3, OGG Vorbis; and WAVs music.c's own reader does not take) decoded
 * by miniaudio (third_party/miniaudio, with third_party/stb_vorbis for Vorbis) to 16-bit PCM at the file's own rate and
 * channel count; music.c resamples and mixes it as it does its WAVs. The port's own - nothing here is from I76.EXE
 * (the original plays CD audio through MCI: music.h).
 *
 * src/musicdec.c is the only file that includes miniaudio; it is built as its own object (Makefile) with the
 * third-party folders as system includes, so their warnings stay out of the port's -Wall -Wextra build.
 */
#ifndef I76_MUSICDEC_H
#define I76_MUSICDEC_H
#include <stdint.h>

enum { MUSICDEC_WAV = 1, MUSICDEC_FLAC, MUSICDEC_VORBIS, MUSICDEC_MP3 };

typedef struct musicdec musicdec;

/* the file at path as the given format (no other is tried); NULL when it does not decode. *rate and *chans: the
 * file's own */
musicdec *musicdec_open(const char *path, int format, int *rate, int *chans);
/* up to frames frames (chans 16-bit samples each, interleaved) into out; the number read, 0 at the end */
long musicdec_read(musicdec *d, int16_t *out, long frames);
void musicdec_close(musicdec *d);
#endif
