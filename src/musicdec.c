/* musicdec.c - FLAC, MP3, OGG Vorbis (and other WAVs) for the music, through miniaudio's decoders (musicdec.h) */
#include "musicdec.h"

#include <stdlib.h>

/* miniaudio for decoding only: no playback or capture devices (SDL plays the mix), no engine, node graph, resource
 * manager, encoders, generators or threads, and nothing loaded at run time */
#define MA_NO_DEVICE_IO
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_THREADING
#define MA_NO_RUNTIME_LINKING
/* stb_vorbis's declarations first, so that miniaudio builds its Vorbis decoder on them; its body after */
#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>
#undef STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>

struct musicdec {
    ma_decoder dec;
};

musicdec *musicdec_open(const char *path, int format, int *rate, int *chans)
{
    ma_encoding_format enc;
    switch (format) {
    case MUSICDEC_WAV:    enc = ma_encoding_format_wav; break;
    case MUSICDEC_FLAC:   enc = ma_encoding_format_flac; break;
    case MUSICDEC_VORBIS: enc = ma_encoding_format_vorbis; break;
    case MUSICDEC_MP3:    enc = ma_encoding_format_mp3; break;
    default: return NULL;
    }
    musicdec *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    /* 16-bit out, at the file's own channel count and rate (0, 0): music.c does the rest as for its WAVs */
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, 0, 0);
    cfg.encodingFormat = enc;   /* that decoder only: a file is not guessed at as another format */
    if (ma_decoder_init_file(path, &cfg, &d->dec) != MA_SUCCESS) { free(d); return NULL; }
    ma_format f;
    ma_uint32 c = 0, r = 0;
    if (ma_decoder_get_data_format(&d->dec, &f, &c, &r, NULL, 0) != MA_SUCCESS || f != ma_format_s16 || c < 1 || r < 1) {
        musicdec_close(d);
        return NULL;
    }
    *rate = (int)r;
    *chans = (int)c;
    return d;
}

long musicdec_read(musicdec *d, int16_t *out, long frames)
{
    if (!d || frames <= 0) return 0;
    ma_uint64 got = 0;
    ma_result r = ma_decoder_read_pcm_frames(&d->dec, out, (ma_uint64)frames, &got);
    if (r != MA_SUCCESS && r != MA_AT_END) return 0;   /* a damaged stream: its end */
    return (long)got;
}

void musicdec_close(musicdec *d)
{
    if (!d) return;
    ma_decoder_uninit(&d->dec);
    free(d);
}
