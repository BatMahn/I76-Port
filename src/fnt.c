#include "fnt.h"

#include <stdlib.h>
#include <string.h>

#include "bwd2.h"

fnt_font *fnt_load(i76fs *fs, const char *name)
{
    size_t len = 0;
    uint8_t *d = i76fs_read(fs, name, &len);
    if (!d || len < 16 || d[0] != '1' || d[1] != '.') { free(d); return NULL; }
    uint32_t n = bwd2_u32(d + 4), h = bwd2_u32(d + 8);
    if (n == 0 || n > 256 || h == 0 || h > 64 || 16 + (size_t)n * 4 > len) { free(d); return NULL; }
    for (uint32_t i = 0; i < n; i++) {
        uint32_t o = bwd2_u32(d + 16 + i * 4);
        if ((size_t)o + 4 > len || (size_t)o + 4 + (size_t)bwd2_u32(d + o) * h > len) { free(d); return NULL; }
    }
    fnt_font *f = calloc(1, sizeof *f);
    if (!f) { free(d); return NULL; }
    f->nglyph = (int)n;
    f->height = (int)h;
    f->clear = (int)bwd2_u32(d + 12);
    f->data = d;
    f->len = len;
    return f;
}

void fnt_free(fnt_font *f)
{
    if (!f) return;
    free(f->data);
    free(f);
}

static const uint8_t *glyph(const fnt_font *f, unsigned char ch, int *w)
{
    if (ch >= f->nglyph) ch = '?';
    uint32_t o = bwd2_u32(f->data + 16 + (size_t)ch * 4);
    *w = (int)bwd2_u32(f->data + o);
    return f->data + o + 4;
}

int fnt_width(const fnt_font *f, const char *text, int scale)
{
    int x = 0, w;
    for (; *text; text++) {
        glyph(f, (unsigned char)*text, &w);
        x += w * scale;
    }
    return x;
}

int fnt_draw(const fnt_font *f, swr_target *t, int x, int y, const char *text, const uint8_t rgb[3], int scale)
{
    for (; *text; text++) {
        int w;
        const uint8_t *g = glyph(f, (unsigned char)*text, &w);
        for (int gy = 0; gy < f->height; gy++)
            for (int gx = 0; gx < w; gx++) {
                if (g[gy * w + gx] == f->clear) continue;
                for (int sy = 0; sy < scale; sy++)
                    for (int sx = 0; sx < scale; sx++) {
                        int px = x + gx * scale + sx, py = y + gy * scale + sy;
                        if (px < 0 || py < 0 || px >= t->w || py >= t->h) continue;
                        memcpy(t->rgb + ((size_t)py * (size_t)t->w + (size_t)px) * 3, rgb, 3);
                    }
            }
        x += w * scale;
    }
    return x;
}
