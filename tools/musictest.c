/*
 * musictest - a test bench for music.c's reading and resampling (not built by "all"): a folder of TrackNN files,
 * one track played from its start and mixed at a rate, written as a 16-bit stereo WAV. The level is 20 (a gain of
 * 0.9998), so the WAV holds the track as music.c resamples it. With tools/thdn.py it measures THD+N of test tones.
 *
 *   musictest <music folder> <track>[-<last>] <mix rate> <seconds> <out.wav>      (a run of tracks: from track to last)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/music.h"

static void put32(unsigned char *p, unsigned long v) { for (int i = 0; i < 4; i++) p[i] = (unsigned char)(v >> (8 * i)); }

int main(int argc, char **argv)
{
    if (argc < 6) { fprintf(stderr, "usage: musictest <music folder> <track> <mix rate> <seconds> <out.wav>\n"); return 2; }
    music *m = music_open(argv[1]);
    if (!m) { fprintf(stderr, "no tracks in %s\n", argv[1]); return 1; }
    int track = atoi(argv[2]), last = strchr(argv[2], '-') ? atoi(strchr(argv[2], '-') + 1) : track, rate = atoi(argv[3]);
    long total = (long)(atof(argv[4]) * rate);
    music_set_level(m, 20);
    if (music_play_range(m, track, last + 1)) { fprintf(stderr, "track %d does not play\n", track); return 1; }
    FILE *f = fopen(argv[5], "wb");
    if (!f) return 1;
    unsigned char h[44] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\0\0\0\0\0\0\0\0\x04\0\x10\0data";
    fwrite(h, 1, 44, f);
    long done = 0;
    while (done < total) {
        int32_t acc[2 * 1024];
        int16_t out[2 * 1024];
        int n = total - done > 1024 ? 1024 : (int)(total - done);
        memset(acc, 0, sizeof acc);
        music_mix(m, acc, n, rate);
        for (int i = 0; i < 2 * n; i++) out[i] = (int16_t)(acc[i] > 32767 ? 32767 : acc[i] < -32768 ? -32768 : acc[i]);
        fwrite(out, 4, (size_t)n, f);
        done += n;
    }
    put32(h + 4, 36 + (unsigned long)done * 4);
    put32(h + 24, (unsigned long)rate);
    put32(h + 28, (unsigned long)rate * 4);
    put32(h + 40, (unsigned long)done * 4);
    rewind(f);
    fwrite(h, 1, 44, f);
    fclose(f);
    music_close(m);
    printf("%ld frames at %d Hz, music %s\n", done, rate, music_mode(m) == MUSIC_PLAYING ? "playing" : "stopped");
    return 0;
}
