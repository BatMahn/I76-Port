/*
 * sndtest - a test bench for snd.c's voices (not built by "all"): a synthetic 8-bit mono WAV (a sine of freq Hz at
 * src Hz, a whole number of cycles long) put in the game's file lookup as "qtone.wav", played on a placed voice at
 * rate Hz, looped or once, and the mix written as a WAV (at snd's 22,050, or at -out rate through snd_set_output).
 *
 *   sndtest <gamedir> <src> <freq> <cycles> <rate> <seconds> <out.wav> [-once] [-out rate] [-gain g] [-dc d] [-voices n]
 *
 * -dc: the sample's last value pulled d steps of 128 off the sine (a sample that ends off silence); -voices: that many
 * voices of it at once (the mix's clipping).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/i76fs.h"
#include "../src/snd.h"

static void put32(unsigned char *p, unsigned long v) { for (int i = 0; i < 4; i++) p[i] = (unsigned char)(v >> (8 * i)); }
static void put16(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }

int main(int argc, char **argv)
{
    if (argc < 8) { fprintf(stderr, "usage: sndtest <gamedir> <src> <freq> <cycles> <rate> <seconds> <out.wav> [-once] [-out rate] [-gain g] [-dc d] [-voices n]\n"); return 2; }
    char err[256];
    i76fs *fs = i76fs_open(argv[1], err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 1; }
    int src = atoi(argv[2]), cycles = atoi(argv[4]), once = 0, out = 22050, dc = 0, voices = 1;
    double freq = atof(argv[3]), rate = atof(argv[5]), secs = atof(argv[6]), gain = 1.0;
    for (int i = 8; i < argc; i++) {
        if (!strcmp(argv[i], "-once")) once = 1;
        else if (!strcmp(argv[i], "-out") && i + 1 < argc) out = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-gain") && i + 1 < argc) gain = atof(argv[++i]);
        else if (!strcmp(argv[i], "-dc") && i + 1 < argc) dc = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-voices") && i + 1 < argc) voices = atoi(argv[++i]);
    }
    int n = (int)lround(cycles * src / freq);
    unsigned char *w = calloc(1, 44 + (size_t)n);
    memcpy(w, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\0\0\0\0\0\0\0\0\x01\0\x08\0data", 40);
    put32(w + 4, 36 + (unsigned long)n);
    put32(w + 24, (unsigned long)src);
    put32(w + 28, (unsigned long)src);
    put16(w + 32, 1);
    put32(w + 40, (unsigned long)n);
    unsigned seed = 1;
    for (int i = 0; i < n; i++) {
        seed = seed * 1103515245u + 12345u;
        double d = ((seed >> 16) & 0x7fff) / 32768.0 - ((seed >> 1) & 0x7fff) / 32768.0;   /* TPDF dither */
        double v = 127.0 * 0.99 * sin(2 * 3.14159265358979 * freq * i / src) + d;
        if (i == n - 1) v += dc;
        long q = lround(v) + 128;
        w[44 + i] = (unsigned char)(q < 0 ? 0 : q > 255 ? 255 : q);
    }
    i76fs_put(fs, "qtone.wav", w, 44 + (size_t)n);
    snd *s = snd_new(fs, 22050);
#ifndef SNDTEST_BASE   /* the 0.16.0 snd.c has no snd_set_output */
    if (out != 22050) snd_set_output(s, out);
#endif
    for (int k = 0; k < voices; k++) {
        int h[7], r = 0, v = snd_voice_new(s, "qtone.wav", h, &r);
        if (v < 0) { fprintf(stderr, "no voice\n"); return 1; }
        snd_voice_set(s, v, (float)gain, (float)gain, (float)rate);
        snd_voice_play(s, v, !once);
    }
    FILE *f = fopen(argv[7], "wb");
    unsigned char hd[44] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\0\0\0\0\0\0\0\0\x04\0\x10\0data";
    fwrite(hd, 1, 44, f);
    long total = (long)(secs * out), done = 0;
    while (done < total) {
        int16_t pcm[2 * 735];
        int m = total - done > 735 ? 735 : (int)(total - done);
        snd_mix(s, pcm, m);
        fwrite(pcm, 4, (size_t)m, f);
        done += m;
    }
    put32(hd + 4, 36 + (unsigned long)done * 4);
    put32(hd + 24, (unsigned long)out);
    put32(hd + 28, (unsigned long)out * 4);
    put32(hd + 40, (unsigned long)done * 4);
    rewind(f);
    fwrite(hd, 1, 44, f);
    fclose(f);
    snd_free(s);
    i76fs_close(fs);
    free(w);
    printf("%ld frames at %d Hz (%d samples a loop)\n", done, out, n);
    return 0;
}
