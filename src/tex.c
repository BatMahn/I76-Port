#include "tex.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"

void tex_free(tex_image *t)
{
    if (!t) return;
    free(t->pix);
    free(t);
}

static tex_image *tex_new(uint32_t w, uint32_t h)
{
    if (w == 0 || h == 0 || w > 4096 || h > 4096) return NULL;
    tex_image *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->w = (int)w;
    t->h = (int)h;
    t->pix = malloc((size_t)w * h);
    if (!t->pix) { free(t); return NULL; }
    return t;
}

static tex_image *load_map(const uint8_t *d, size_t len)
{
    if (len < 8) return NULL;
    uint32_t w = bwd2_u32(d), h = bwd2_u32(d + 4);
    if (w == 0 || h == 0 || w > 4096 || h > 4096 || (size_t)w * h + 8 > len) return NULL;
    tex_image *t = tex_new(w, h);
    if (t) memcpy(t->pix, d + 8, (size_t)w * h);
    return t;
}

static tex_image *load_vqm(i76fs *fs, const uint8_t *d, size_t len)
{
    if (len < 24) return NULL;
    uint32_t w = bwd2_u32(d), h = bwd2_u32(d + 4);
    if (w == 0 || h == 0 || w > 4096 || h > 4096) return NULL;
    uint32_t bw = (w + 3) / 4, bh = (h + 3) / 4;
    if (24 + (size_t)bw * bh * 2 > len) return NULL;
    char cbk[13];
    bwd2_name(cbk, d + 8, 12);
    size_t clen = 0;
    uint8_t *cb = i76fs_read(fs, cbk, &clen);
    uint32_t ncode = cb && clen >= 4 ? bwd2_u32(cb) : 0;
    if (ncode > (clen - 4) / 16) ncode = (uint32_t)((clen - 4) / 16);
    tex_image *t = tex_new(w, h);
    if (t)
        for (uint32_t by = 0; by < bh; by++)
            for (uint32_t bx = 0; bx < bw; bx++) {
                uint16_t code = bwd2_u16(d + 24 + ((size_t)by * bw + bx) * 2);
                const uint8_t *blk = !(code & 0x8000) && code < ncode ? cb + 4 + (size_t)code * 16 : NULL;
                for (uint32_t y = 0; y < 4 && by * 4 + y < h; y++)
                    for (uint32_t x = 0; x < 4 && bx * 4 + x < w; x++)
                        t->pix[(size_t)(by * 4 + y) * w + bx * 4 + x] = blk ? blk[y * 4 + x] : (uint8_t)code;
            }
    free(cb);
    return t;
}

int tex_tmt(const uint8_t *d, size_t len, char (*names)[9], int max)
{
    if (len < 64 || bwd2_u32(d) != 1) return -1;
    uint32_t dims = bwd2_u32(d + 20);
    if (dims < 1 || dims > 4) return -1;
    size_t n = 1;
    for (uint32_t i = 0; i < dims; i++) {
        uint32_t s = bwd2_u32(d + 24 + i * 4);
        if (s == 0 || s > 256) return -1;
        n *= s;
    }
    if (64 + n * 8 > len) return -1;
    for (size_t i = 0; i < n && (int)i < max; i++) bwd2_name(names[i], d + 64 + i * 8, 8);
    return (int)n;
}

static tex_image *load_file(i76fs *fs, const char *name, int depth)
{
    size_t len = 0, l = strlen(name);
    const char *ext = l > 4 ? name + l - 4 : "";
    uint8_t *d = i76fs_read(fs, name, &len);
    tex_image *t = NULL;
    if (!d) return NULL;
    if (!strcmp(ext, ".vqm")) t = load_vqm(fs, d, len);
    else if (!strcmp(ext, ".map")) t = load_map(d, len);
    else if (!strcmp(ext, ".tmt") && depth == 0) {
        char names[1][9];
        if (tex_tmt(d, len, names, 1) > 0) {
            char n2[16];
            snprintf(n2, sizeof n2, "%s.vqm", names[0]);
            t = load_file(fs, n2, 1);
            if (!t) {
                snprintf(n2, sizeof n2, "%s.map", names[0]);
                t = load_file(fs, n2, 1);
            }
        }
    }
    free(d);
    return t;
}

tex_image *tex_load(i76fs *fs, const char *name)
{
    char low[32], n2[40];
    bwd2_name(low, (const uint8_t *)name, sizeof low - 1);
    size_t l = strlen(low);
    if (l == 0 || !strcmp(low, "null")) return NULL;
    if (l > 4 && !strcmp(low + l - 4, ".map")) {
        /* I76.EXE 0x47dfc0: a ".map" name loads the ".vqm" of the same stem when there is one (0x492600), else the
         * .map (0x5e2ff0, set only to 0 at 0x452a26, would swap the order) - the VTFs' .MAP names are PAK .VQMs */
        snprintf(n2, sizeof n2, "%.*s.vqm", (int)(l - 4), low);
        tex_image *t = load_file(fs, n2, 0);
        if (t) return t;
    }
    if (l > 4 && low[l - 4] == '.') return load_file(fs, low, 0);
    static const char *const ext[] = { ".tmt", ".vqm", ".map" };
    for (int i = 0; i < 3; i++) {
        snprintf(n2, sizeof n2, "%s%s", low, ext[i]);
        tex_image *t = load_file(fs, n2, 0);
        if (t) return t;
    }
    return NULL;
}

int tex_palette(i76fs *fs, const char *name, uint8_t rgb[768])
{
    size_t len = 0;
    uint8_t *d = i76fs_read(fs, name, &len);
    if (!d || len < 768) { free(d); return -1; }
    memcpy(rgb, d, 768);
    free(d);
    return 0;
}

int tex_table(i76fs *fs, const char *name, uint8_t out[65536])
{
    size_t len = 0;
    uint8_t *d = i76fs_read(fs, name, &len);
    if (!d || len < 65536) { free(d); return -1; }
    memcpy(out, d, 65536);
    free(d);
    return 0;
}
