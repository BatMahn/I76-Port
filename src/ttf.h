/*
 * ttf.h - TrueType text as I76.EXE's in-game menu draws it through GDI (igmenu.h): the menu's fonts are made with
 * CreateFontIndirectA (0x439ad0: height = the record's cell height, weight 100, OUT_TT_PRECIS, PROOF_QUALITY, the
 * face "Lee" - the CD's LEE_____.TTF, which 0x439c80 installs as Lee.fot - or "Arial Bold") and written with
 * TextOutA (transparent background, 0x44ce70) into an 8-bit picture.
 *
 * What is the port's: the outlines are drawn as they are stored (no hinting program is run - GDI runs the font's
 * own), at whole pixels with no smoothing (Windows 95's GDI text on an 8-bit picture has none), a pixel set when its
 * middle is inside the outline (non-zero winding). The size follows GDI's rule for a positive height: the em is the
 * cell height x units per em / (usWinAscent + usWinDescent), rounded; the ascent and descent are those two
 * scaled and rounded; advances come from the font's hdmx table at that size when it has one, else the scaled
 * advance rounded (ASSUMPTIONS.md). Portable C99, no dependencies.
 */
#ifndef I76_TTF_H
#define I76_TTF_H
#include <stddef.h>
#include <stdint.h>

typedef struct ttf ttf;

/* a .TTF (a copy of the bytes is kept); NULL if it is not a TrueType font with glyf outlines */
ttf *ttf_new(const uint8_t *d, size_t len);
void ttf_free(ttf *f);

/* a size of a font: CreateFont's positive height (the cell) */
typedef struct {
    const ttf *f;
    int   ppem;            /* the em in pixels */
    float scale;           /* pixels per font unit */
    int   ascent, descent; /* tmAscent / tmDescent */
} ttf_size;
int  ttf_at(const ttf *f, int cell, ttf_size *out);   /* 0 on success */

/* GetTextExtentPoint32A's cx for n bytes of text (Windows-1252 as Latin-1) */
int  ttf_extent(const ttf_size *s, const char *text, int n);
/* GetTextExtentExPointA's fit: how many of the n bytes fit in maxw pixels */
int  ttf_fit(const ttf_size *s, const char *text, int n, int maxw);
/* TextOutA with TA_TOP: n bytes with the cell's top-left at x, y, each set pixel of an 8-bit picture (w x h, rows top
 * first, clipped) becoming colour */
void ttf_draw(const ttf_size *s, uint8_t *pix, int w, int h, int x, int y, const char *text, int n, uint8_t colour);
#endif
