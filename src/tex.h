/*
 * tex.h - Interstate '76 textures. All are 8-bit, coloured by the mission's palette.
 *
 *   .ACT  palette: 256 x (r, g, b), 8 bits each
 *   .LUM  256 x 256 lighting table, .TBL 256 x 256 translucency table (both loaded by WRLD's handler, I76.EXE
 *         0x492fd0). The LUM goes to 0x5c0450 (0x437b40 -> 0x43bcc0) and the span drawers read it as
 *         lum[row << 8 | colour]: row 0 is the brightest, about row 8 leaves the palette as it is, rows 31 .. 254 are
 *         the darkest and row 255 is row 0 again (in every retail file). A shade s (0 .. 1) picks row
 *         ceil((1 - s) * 7936) >> 8 (0x441480, 0x43ea00: 7936 = 31 * 256).
 *   .MAP  u32 width, u32 height, width x height pixels (all 365 files: no other bytes)
 *   .CBK  codebook: u32 count (4096), count x 16 bytes - 4 x 4 pixel blocks, rows top first
 *   .VQM  u32 width, u32 height, char codebook[12], u32 ?, then one u16 per 4 x 4 block (rows of ceil(width / 4)):
 *         bit 15 set = the whole block is the colour in the low byte, else a codebook index. All 4,833 files have
 *         exactly that size and name a codebook that exists.
 *   .TMT  texture table: u32[16] header - [0] 1, [5] dimensions (1 or 2), [6..] each dimension's size, float at
 *         [10] - then 8-character names (no extension), one per combination. Vehicle tables are damage state x
 *         detail level; the port uses entry 0 until damage exists.
 *
 * A model's face names a texture without extension; tex_load tries .TMT (entry 0), then .VQM, then .MAP.
 */
#ifndef I76_TEX_H
#define I76_TEX_H
#include <stddef.h>
#include <stdint.h>

#include "i76fs.h"

typedef struct {
    int      w, h;
    uint8_t *pix;   /* w * h palette indices, rows top first */
} tex_image;

/* name with an extension: that file; without: .tmt, .vqm, .map in that order. NULL if nothing decodes */
tex_image *tex_load(i76fs *fs, const char *name);
void tex_free(tex_image *t);
/* a palette as 256 RGB triples; 0 on success */
int tex_palette(i76fs *fs, const char *name, uint8_t rgb[768]);
/* a 64 KB table (.LUM, .TBL) into out; 0 on success */
int tex_table(i76fs *fs, const char *name, uint8_t out[65536]);
/* a TMT's names: up to max 9-byte strings into names; returns the count, -1 if not a TMT */
int tex_tmt(const uint8_t *d, size_t len, char (*names)[9], int max);
#endif
