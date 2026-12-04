/*
 * fnt.h - the game's bitmap fonts (BASE6X7.FNT and the two larger ones): "1." u16 0, u32 glyphs (128), u32 height,
 * u32 transparent index (255), u32 offset[glyphs]; each glyph is u32 width then width x height palette indices,
 * rows top first. Checked: every glyph of BASE6X7.FNT ends where the next begins.
 */
#ifndef I76_FNT_H
#define I76_FNT_H
#include "i76fs.h"
#include "swr.h"

typedef struct {
    int      nglyph, height, clear;
    uint8_t *data;
    size_t   len;
} fnt_font;

fnt_font *fnt_load(i76fs *fs, const char *name);
void fnt_free(fnt_font *f);
int  fnt_width(const fnt_font *f, const char *text, int scale);
/* draw text with its top-left at x, y in the colour rgb, each font pixel scale x scale; returns the x after it */
int  fnt_draw(const fnt_font *f, swr_target *t, int x, int y, const char *text, const uint8_t rgb[3], int scale);
#endif
