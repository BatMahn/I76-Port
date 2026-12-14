/*
 * i76avi.h - the CD's three game previews (AVI\CUBA.AVI, DARK.AVI, GEAR.AVI) for the launcher (tools/i76splash.c):
 * a RIFF AVI reader and a Cinepak ('cvid') decoder, the port's own. The original's SPLASH.EXE plays them through
 * VIDDLL.DLL (imported by ordinal: 0x403f2a open, 0x403f36 play, 0x403f3c is-playing, 0x403f42 stop, 0x403f30
 * close; DECOMP.md "SPLASH.EXE"), which hands them to Windows' Video for Windows - so the decoding is Windows' and
 * nothing of it is in the CD's files: this is written from the Cinepak bitstream as it is publicly documented
 * (the format of every retail Cinepak decoder), not read from any of the CD's code.
 *
 * Checked on the retail CD1: all three are 320 x 240 Cinepak at 66,667 us a frame (15 a second) with one PCM audio
 * stream, 22,050 Hz 16-bit mono.
 */
#ifndef I76_AVI_H
#define I76_AVI_H
#include <stddef.h>
#include <stdint.h>

typedef struct i76avi i76avi;

/* the whole file read and indexed; NULL with the reason in err */
i76avi *avi_open(const char *path, char *err, size_t errn);
void avi_close(i76avi *a);
int  avi_width(const i76avi *a);
int  avi_height(const i76avi *a);
int  avi_frames(const i76avi *a);
double avi_frame_seconds(const i76avi *a);
/* frame k (0 .. frames-1) into argb (width x height, 0xffRRGGBB); frames are decoded in order (inter frames build on
 * the last one), so a jump forward decodes the frames between; a jump back starts again from frame 0. 0 on success */
int  avi_decode(i76avi *a, int k, uint32_t *argb);
/* the audio stream's PCM (NULL, 0 if none): bits 8 (unsigned) or 16 (signed little-endian), channels, rate */
const uint8_t *avi_audio(const i76avi *a, size_t *len, int *bits, int *channels, int *rate);
#endif
