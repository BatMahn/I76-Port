/*
 * i76avi.c - an AVI reader and Cinepak decoder for the launcher's game previews (i76avi.h says what and why; the
 * port's own code, not the original's).
 */
#include "i76avi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t y[4], r[4], g[4], b[4]; } cvid_entry;   /* one codebook entry as four RGB pixels */
typedef struct { cvid_entry v4[256], v1[256]; } cvid_strip;

struct i76avi {
    uint8_t *file;
    size_t len;
    int w, h, nframe, cap;
    double frame_s;
    size_t *foff, *fsize;      /* the video chunks' data, in file order */
    uint8_t *audio;
    size_t alen, acap;
    int abits, achan, arate;
    int vstream, astream, nstream;
    int last;                  /* the frame in pic (-1 none) */
    uint32_t *pic;             /* the decoded picture (inter frames change it) */
    cvid_strip strip[32];
};

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t be24(const uint8_t *p) { return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2]; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static int add_frame(i76avi *a, size_t off, size_t size)
{
    if (a->nframe == a->cap) {
        int nc = a->cap ? a->cap * 2 : 256;
        size_t *o = realloc(a->foff, sizeof *o * (size_t)nc), *s = o ? realloc(a->fsize, sizeof *s * (size_t)nc) : NULL;
        if (o) a->foff = o;
        if (!o || !s) return -1;
        a->fsize = s;
        a->cap = nc;
    }
    a->foff[a->nframe] = off;
    a->fsize[a->nframe++] = size;
    return 0;
}

static int add_audio(i76avi *a, const uint8_t *d, size_t n)
{
    if (a->alen + n > a->acap) {
        size_t nc = a->acap ? a->acap * 2 : 65536;
        while (nc < a->alen + n) nc *= 2;
        uint8_t *g = realloc(a->audio, nc);
        if (!g) return -1;
        a->audio = g;
        a->acap = nc;
    }
    memcpy(a->audio + a->alen, d, n);
    a->alen += n;
    return 0;
}

/* the chunks from p to end: hdrl's stream headers, movi's data (LIST 'rec ' groups gone into) */
static int walk(i76avi *a, size_t p, size_t end, int in_movi)
{
    while (p + 8 <= end) {
        const uint8_t *c = a->file + p;
        size_t n = le32(c + 4), body = p + 8;
        if (n > end - body) n = end - body;
        if (!memcmp(c, "LIST", 4) && n >= 4) {
            int movi = !memcmp(c + 8, "movi", 4);
            if (!memcmp(c + 8, "strl", 4)) a->nstream++;
            if (walk(a, body + 4, body + n, in_movi || movi)) return -1;
        } else if (!memcmp(c, "avih", 4) && n >= 40) {
            a->frame_s = le32(c + 8) / 1e6;
        } else if (!memcmp(c, "strh", 4) && n >= 8) {
            if (!memcmp(c + 8, "vids", 4) && a->vstream < 0) {
                if (memcmp(c + 12, "cvid", 4) && memcmp(c + 12, "CVID", 4)) return -2;
                a->vstream = a->nstream - 1;
            } else if (!memcmp(c + 8, "auds", 4) && a->astream < 0) a->astream = a->nstream - 1;
        } else if (!memcmp(c, "strf", 4)) {
            if (a->nstream - 1 == a->vstream && n >= 12) { a->w = (int)le32(c + 12); a->h = (int)le32(c + 16); }
            else if (a->nstream - 1 == a->astream && n >= 16) {
                if (le16(c + 8) != 1) a->astream = -2;   /* not PCM: no sound */
                else { a->achan = (int)le16(c + 10); a->arate = (int)le32(c + 12); a->abits = (int)le16(c + 22); }
            }
        } else if (in_movi && c[0] >= '0' && c[0] <= '9' && c[1] >= '0' && c[1] <= '9') {
            int s = (c[0] - '0') * 10 + (c[1] - '0');
            if (s == a->vstream && (c[2] == 'd' || c[2] == 'D')) { if (add_frame(a, body, n)) return -1; }
            else if (s == a->astream && c[2] == 'w' && c[3] == 'b') { if (add_audio(a, c + 8, n)) return -1; }
        }
        p = body + n + (n & 1);
    }
    return 0;
}

i76avi *avi_open(const char *path, char *err, size_t errn)
{
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(err, errn, "%s: cannot open", path); return NULL; }
    i76avi *a = calloc(1, sizeof *a);
    if (!a) { fclose(f); snprintf(err, errn, "out of memory"); return NULL; }
    fseek(f, 0, SEEK_END);
    long l = ftell(f);
    fseek(f, 0, SEEK_SET);
    a->file = l > 12 ? malloc((size_t)l) : NULL;
    if (!a->file || fread(a->file, 1, (size_t)l, f) != (size_t)l) { fclose(f); avi_close(a); snprintf(err, errn, "%s: cannot read", path); return NULL; }
    fclose(f);
    a->len = (size_t)l;
    a->vstream = a->astream = -1;
    a->last = -1;
    if (memcmp(a->file, "RIFF", 4) || memcmp(a->file + 8, "AVI ", 4)) { avi_close(a); snprintf(err, errn, "%s: not an AVI file", path); return NULL; }
    int r = walk(a, 12, a->len, 0);
    if (r == -2) { avi_close(a); snprintf(err, errn, "%s: not Cinepak video", path); return NULL; }
    if (r || a->vstream < 0 || a->nframe < 1 || a->w < 4 || a->h < 4 || a->w > 2048 || a->h > 2048) {
        avi_close(a);
        snprintf(err, errn, "%s: no video found", path);
        return NULL;
    }
    if (a->frame_s <= 0) a->frame_s = 1.0 / 15;
    a->pic = calloc((size_t)a->w * (size_t)a->h, sizeof *a->pic);
    if (!a->pic) { avi_close(a); snprintf(err, errn, "out of memory"); return NULL; }
    for (size_t i = 0; i < (size_t)a->w * (size_t)a->h; i++) a->pic[i] = 0xff000000u;
    return a;
}

void avi_close(i76avi *a)
{
    if (!a) return;
    free(a->file);
    free(a->foff);
    free(a->fsize);
    free(a->audio);
    free(a->pic);
    free(a);
}

int avi_width(const i76avi *a) { return a->w; }
int avi_height(const i76avi *a) { return a->h; }
int avi_frames(const i76avi *a) { return a->nframe; }
double avi_frame_seconds(const i76avi *a) { return a->frame_s; }

const uint8_t *avi_audio(const i76avi *a, size_t *len, int *bits, int *channels, int *rate)
{
    if (a->astream < 0 || !a->alen || (a->abits != 8 && a->abits != 16) || a->achan < 1 || a->arate < 1000) { *len = 0; return NULL; }
    *len = a->alen;
    *bits = a->abits;
    *channels = a->achan;
    *rate = a->arate;
    return a->audio;
}

/* ---- Cinepak ---- */

static uint8_t clip(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* a codebook chunk: 0x20 / 0x22 (V4 / V1) all 256 entries, 0x21 / 0x23 only those a 32-bit mask selects; +4: no
 * colour (4 bytes an entry, grey) */
static void codebook(cvid_entry *cb, int id, const uint8_t *d, const uint8_t *e)
{
    int n = (id & 4) ? 4 : 6;
    uint32_t mask = 0, flag = 0;
    for (int i = 0; i < 256; i++) {
        if ((id & 1) && !(mask >>= 1)) {
            if (d + 4 > e) break;
            flag = be32(d);
            d += 4;
            mask = 0x80000000u;
        }
        if (!(id & 1) || (flag & mask)) {
            if (d + n > e) break;
            int u = n == 6 ? (int8_t)d[4] : 0, v = n == 6 ? (int8_t)d[5] : 0;
            for (int k = 0; k < 4; k++) {
                int y = d[k];
                cb[i].y[k] = d[k];
                cb[i].r[k] = clip(y + 2 * v);
                cb[i].g[k] = clip(y - u / 2 - v);
                cb[i].b[k] = clip(y + 2 * u);
            }
            d += n;
        }
    }
}

static uint32_t px(const cvid_entry *c, int k) { return 0xff000000u | (uint32_t)c->r[k] << 16 | (uint32_t)c->g[k] << 8 | c->b[k]; }

/* a vectors chunk: 0x30 intra (a mask bit a block: V4 or V1), 0x31 inter (first a bit: changed or kept), 0x32 V1 only */
static void vectors(i76avi *a, const cvid_strip *s, int id, const uint8_t *d, const uint8_t *e, int y1, int y2)
{
    uint32_t mask = 0, flag = 0;
    for (int y = y1; y < y2; y += 4)
        for (int x = 0; x < a->w; x += 4) {
            if ((id & 1) && !(mask >>= 1)) {
                if (d + 4 > e) return;
                flag = be32(d);
                d += 4;
                mask = 0x80000000u;
            }
            if ((id & 1) && !(flag & mask)) continue;   /* inter: the block is kept */
            if (!(id & 2) && !(mask >>= 1)) {
                if (d + 4 > e) return;
                flag = be32(d);
                d += 4;
                mask = 0x80000000u;
            }
            uint32_t blk[16];
            if ((id & 2) || !(flag & mask)) {   /* V1: one entry, each of its four lumas a 2 x 2 */
                if (d + 1 > e) return;
                const cvid_entry *c = &s->v1[*d++];
                for (int py = 0; py < 4; py++)
                    for (int qx = 0; qx < 4; qx++) blk[py * 4 + qx] = px(c, (py / 2) * 2 + qx / 2);
            } else {                            /* V4: four entries, one a 2 x 2 quarter */
                if (d + 4 > e) return;
                for (int q = 0; q < 4; q++) {
                    const cvid_entry *c = &s->v4[d[q]];
                    int ox = (q & 1) * 2, oy = (q >> 1) * 2;
                    for (int k = 0; k < 4; k++) blk[(oy + k / 2) * 4 + ox + (k & 1)] = px(c, k);
                }
                d += 4;
            }
            for (int py = 0; py < 4 && y + py < a->h; py++)
                for (int qx = 0; qx < 4 && x + qx < a->w; qx++) a->pic[(size_t)(y + py) * (size_t)a->w + (size_t)(x + qx)] = blk[py * 4 + qx];
        }
}

static void cvid_frame(i76avi *a, const uint8_t *d, size_t n)
{
    if (n < 10) return;
    const uint8_t *e = d + n;
    int flags = d[0], nstrip = (int)be16(d + 8);
    d += 10;
    int y0 = 0;
    for (int i = 0; i < nstrip && i < 32 && d + 12 <= e; i++) {
        size_t ssize = be24(d + 1);
        int sh = (int)be16(d + 8);   /* the strip's height (y2 - y1 as stored: its rows from y0) */
        if (ssize < 12 || ssize > (size_t)(e - d)) return;
        if (i > 0 && !(flags & 1)) a->strip[i] = a->strip[i - 1];   /* codebooks carried from the strip above */
        const uint8_t *c = d + 12, *se = d + ssize;
        int y1 = y0, y2 = y0 + sh;
        if (y2 > a->h) y2 = a->h;
        while (c + 4 <= se) {
            int id = c[0];
            size_t cs = be24(c + 1);
            if (cs < 4 || cs > (size_t)(se - c)) break;
            const uint8_t *cd = c + 4, *ce = c + cs;
            if (id >= 0x20 && id <= 0x27) codebook((id & 2) ? a->strip[i].v1 : a->strip[i].v4, id, cd, ce);
            else if (id >= 0x30 && id <= 0x32) vectors(a, &a->strip[i], id, cd, ce, y1, y2);
            c += cs;
        }
        y0 = y2;
        d = se;
    }
}

int avi_decode(i76avi *a, int k, uint32_t *argb)
{
    if (k < 0 || k >= a->nframe) return -1;
    if (k < a->last) a->last = -1;
    while (a->last < k) {
        int f = ++a->last;
        if (a->fsize[f]) cvid_frame(a, a->file + a->foff[f], a->fsize[f]);
    }
    memcpy(argb, a->pic, sizeof *argb * (size_t)a->w * (size_t)a->h);
    return 0;
}
