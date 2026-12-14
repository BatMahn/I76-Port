/*
 * ttf.c - TrueType outlines drawn the way the in-game menu's GDI text is (ttf.h says what is the original's and what
 * is the port's).
 */
#include "ttf.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

struct ttf {
    uint8_t *d;
    size_t   len;
    unsigned head, hhea, hmtx, loca, glyf, cmap, os2, hdmx, maxp;
    size_t   glyf_len, loca_len, hmtx_len, hdmx_len;
    int      upem, loca_long, nglyph, nhmtx, win_asc, win_desc;
    unsigned cmap_sub;   /* the format 4 (or 0) subtable used, from the file's start; 0: none */
    int      cmap_fmt, cmap_symbol;
};

static unsigned u16(const ttf *f, size_t o) { return o + 2 <= f->len ? (unsigned)f->d[o] << 8 | f->d[o + 1] : 0; }
static int s16(const ttf *f, size_t o) { unsigned v = u16(f, o); return v >= 0x8000 ? (int)v - 0x10000 : (int)v; }
static uint32_t u32(const ttf *f, size_t o)
{
    return o + 4 <= f->len ? (uint32_t)f->d[o] << 24 | (uint32_t)f->d[o + 1] << 16 | (uint32_t)f->d[o + 2] << 8 | f->d[o + 3] : 0;
}

ttf *ttf_new(const uint8_t *d, size_t len)
{
    if (!d || len < 12) return NULL;
    ttf *f = calloc(1, sizeof *f);
    if (!f) return NULL;
    f->d = malloc(len);
    if (!f->d) { free(f); return NULL; }
    memcpy(f->d, d, len);
    f->len = len;
    unsigned n = u16(f, 4);
    size_t lens[9] = { 0 };
    for (unsigned i = 0; i < n; i++) {
        size_t r = 12 + (size_t)i * 16;
        uint32_t off = u32(f, r + 8), ln = u32(f, r + 12);
        if (off > len || ln > len - off) continue;
        static const char *const tag[9] = { "head", "hhea", "hmtx", "loca", "glyf", "cmap", "OS/2", "hdmx", "maxp" };
        for (int k = 0; k < 9; k++)
            if (r + 4 <= len && !memcmp(d + r, tag[k], 4)) {
                unsigned *slot[9] = { &f->head, &f->hhea, &f->hmtx, &f->loca, &f->glyf, &f->cmap, &f->os2, &f->hdmx, &f->maxp };
                *slot[k] = off;
                lens[k] = ln;
            }
    }
    f->hmtx_len = lens[2];
    f->loca_len = lens[3];
    f->glyf_len = lens[4];
    f->hdmx_len = lens[7];
    if (!f->head || !f->hhea || !f->hmtx || !f->loca || !f->glyf || !f->cmap || !f->maxp) { ttf_free(f); return NULL; }
    f->upem = (int)u16(f, f->head + 18);
    f->loca_long = s16(f, f->head + 50) != 0;
    f->nglyph = (int)u16(f, f->maxp + 4);
    f->nhmtx = (int)u16(f, f->hhea + 34);
    if (f->os2 && lens[6] >= 78) { f->win_asc = (int)u16(f, f->os2 + 74); f->win_desc = (int)u16(f, f->os2 + 76); }
    else { f->win_asc = s16(f, f->hhea + 4); f->win_desc = -s16(f, f->hhea + 6); }
    if (f->upem <= 0 || f->win_asc + f->win_desc <= 0 || f->nhmtx <= 0) { ttf_free(f); return NULL; }
    /* the character map: Windows Unicode (3, 1) format 4, else Windows symbol (3, 0), else Macintosh (1, 0) format 0 */
    unsigned nt = u16(f, f->cmap + 2);
    int best = 0;
    for (unsigned i = 0; i < nt; i++) {
        size_t r = f->cmap + 4 + (size_t)i * 8;
        unsigned pid = u16(f, r), eid = u16(f, r + 2), sub = f->cmap + u32(f, r + 4);
        unsigned fmt = u16(f, sub);
        int rank = pid == 3 && eid == 1 && fmt == 4 ? 3 : pid == 3 && eid == 0 && fmt == 4 ? 2 : pid == 1 && fmt == 0 ? 1 : 0;
        if (rank > best) { best = rank; f->cmap_sub = sub; f->cmap_fmt = (int)fmt; f->cmap_symbol = rank == 2; }
    }
    if (!best) { ttf_free(f); return NULL; }
    return f;
}

void ttf_free(ttf *f)
{
    if (!f) return;
    free(f->d);
    free(f);
}

static int glyph_of(const ttf *f, int ch)
{
    unsigned c = (unsigned)ch & 0xff;   /* Latin-1 */
    size_t s = f->cmap_sub;
    if (f->cmap_fmt == 0) return s + 6 + c < f->len ? (int)f->d[s + 6 + c] : 0;
    if (f->cmap_symbol) c |= 0xf000;
    unsigned segx2 = u16(f, s + 6);
    size_t ends = s + 14, starts = ends + segx2 + 2, deltas = starts + segx2, ranges = deltas + segx2;
    for (unsigned i = 0; i < segx2; i += 2) {
        unsigned end = u16(f, ends + i);
        if (c > end) continue;
        unsigned start = u16(f, starts + i);
        if (c < start) return 0;
        unsigned delta = u16(f, deltas + i), ro = u16(f, ranges + i);
        if (!ro) return (int)((c + delta) & 0xffff);
        size_t at = ranges + i + ro + 2 * (c - start);
        unsigned g = u16(f, at);
        return g ? (int)((g + delta) & 0xffff) : 0;
    }
    return 0;
}

static size_t glyph_at(const ttf *f, int g, size_t *len)
{
    if (g < 0 || g >= f->nglyph) return 0;
    size_t a, b;
    if (f->loca_long) { a = u32(f, f->loca + (size_t)g * 4); b = u32(f, f->loca + (size_t)g * 4 + 4); }
    else { a = (size_t)u16(f, f->loca + (size_t)g * 2) * 2; b = (size_t)u16(f, f->loca + (size_t)g * 2 + 2) * 2; }
    if (b <= a || b > f->glyf_len) return 0;
    *len = b - a;
    return f->glyf + a;
}

int ttf_at(const ttf *f, int cell, ttf_size *out)
{
    if (!f || cell <= 0) return -1;
    memset(out, 0, sizeof *out);
    out->f = f;
    out->ppem = (int)floor((double)cell * f->upem / (f->win_asc + f->win_desc) + 0.5);
    if (out->ppem < 1) out->ppem = 1;
    out->scale = (float)out->ppem / (float)f->upem;
    out->ascent = (int)floor(f->win_asc * (double)out->scale + 0.5);
    out->descent = (int)floor(f->win_desc * (double)out->scale + 0.5);
    return 0;
}

static int advance(const ttf_size *s, int ch)
{
    const ttf *f = s->f;
    int g = glyph_of(f, ch);
    if (f->hdmx && f->hdmx_len >= 8) {
        /* hdmx: the advances at whole sizes, as the hinted font has them */
        unsigned nrec = u16(f, f->hdmx + 2);
        uint32_t rsz = u32(f, f->hdmx + 4);
        for (unsigned i = 0; i < nrec && rsz >= 2; i++) {
            size_t r = f->hdmx + 8 + (size_t)i * rsz;
            if (r + 2 + (size_t)g >= f->hdmx + f->hdmx_len) break;
            if (f->d[r] == s->ppem && g < (int)(rsz - 2)) return f->d[r + 2 + g];
        }
    }
    int k = g < f->nhmtx ? g : f->nhmtx - 1;
    return (int)floor(u16(f, f->hmtx + (size_t)k * 4) * (double)s->scale + 0.5);
}

int ttf_extent(const ttf_size *s, const char *text, int n)
{
    int w = 0;
    for (int i = 0; i < n && text[i]; i++) w += advance(s, (unsigned char)text[i]);
    return w;
}

int ttf_fit(const ttf_size *s, const char *text, int n, int maxw)
{
    int w = 0, i = 0;
    for (; i < n && text[i]; i++) {
        w += advance(s, (unsigned char)text[i]);
        if (w > maxw) break;
    }
    return i;
}

/* ---- outlines to edges ---- */

typedef struct { float x0, y0, x1, y1; } edge;
typedef struct { edge *e; int n, cap; } edges;
typedef struct { float a, b, c, d, dx, dy; } xform;   /* font units -> pixels: x' = a x + c y + dx, y' = b x + d y + dy */

static void add_edge(edges *E, float x0, float y0, float x1, float y1)
{
    if (y0 == y1) return;
    if (E->n == E->cap) {
        int cap = E->cap ? E->cap * 2 : 256;
        edge *ne = realloc(E->e, (size_t)cap * sizeof *ne);
        if (!ne) return;
        E->e = ne;
        E->cap = cap;
    }
    E->e[E->n++] = (edge){ x0, y0, x1, y1 };
}

static void add_quad(edges *E, float x0, float y0, float cx, float cy, float x1, float y1)
{
    const int steps = 8;
    float px = x0, py = y0;
    for (int i = 1; i <= steps; i++) {
        float t = (float)i / steps, u = 1 - t;
        float x = u * u * x0 + 2 * u * t * cx + t * t * x1, y = u * u * y0 + 2 * u * t * cy + t * t * y1;
        add_edge(E, px, py, x, y);
        px = x;
        py = y;
    }
}

static void outline(const ttf *f, int g, const xform *m, edges *E, int depth)
{
    size_t len = 0, o = glyph_at(f, g, &len);
    if (!o || len < 10 || depth > 8) return;
    size_t end = o + len;
    int nc = s16(f, o);
    if (nc < 0) {
        /* a compound glyph: its parts, each moved (ARGS_ARE_XY_VALUES) and scaled */
        size_t p = o + 10;
        for (;;) {
            if (p + 4 > end) return;
            unsigned fl = u16(f, p), sub = u16(f, p + 2);
            p += 4;
            float dx = 0, dy = 0;
            if (fl & 1) { if (fl & 2) { dx = (float)s16(f, p); dy = (float)s16(f, p + 2); } p += 4; }
            else { if (fl & 2) { dx = (float)(int8_t)f->d[p]; dy = (float)(int8_t)f->d[p + 1]; } p += 2; }
            float a = 1, b = 0, c = 0, d = 1;
            if (fl & 8) { a = d = (float)s16(f, p) / 16384.0f; p += 2; }
            else if (fl & 0x40) { a = (float)s16(f, p) / 16384.0f; d = (float)s16(f, p + 2) / 16384.0f; p += 4; }
            else if (fl & 0x80) { a = (float)s16(f, p) / 16384.0f; b = (float)s16(f, p + 2) / 16384.0f; c = (float)s16(f, p + 4) / 16384.0f; d = (float)s16(f, p + 6) / 16384.0f; p += 8; }
            xform sm = { m->a * a + m->c * b, m->b * a + m->d * b, m->a * c + m->c * d, m->b * c + m->d * d,
                         m->a * dx + m->c * dy + m->dx, m->b * dx + m->d * dy + m->dy };
            outline(f, (int)sub, &sm, E, depth + 1);
            if (!(fl & 0x20)) return;
        }
    }
    if (nc == 0) return;
    size_t ep = o + 10, ins = ep + (size_t)nc * 2;
    int npt = (int)u16(f, ins - 2) + 1;
    if (ins + 2 > end || npt <= 0 || npt > 0x10000) return;
    size_t p = ins + 2 + u16(f, ins);
    uint8_t *flag = malloc((size_t)npt);
    float *px = malloc((size_t)npt * sizeof *px), *py = malloc((size_t)npt * sizeof *py);
    if (!flag || !px || !py) { free(flag); free(px); free(py); return; }
    for (int i = 0; i < npt;) {
        if (p >= end) { npt = i; break; }
        uint8_t fl = f->d[p++];
        int rep = 0;
        if (fl & 8) { if (p >= end) { npt = i; break; } rep = f->d[p++]; }
        for (int r = 0; r <= rep && i < npt; r++) flag[i++] = fl;
    }
    int v = 0;
    for (int i = 0; i < npt; i++) {
        uint8_t fl = flag[i];
        if (fl & 2) { if (p < end) { int dv = f->d[p++]; v += (fl & 0x10) ? dv : -dv; } }
        else if (!(fl & 0x10)) { v += s16(f, p); p += 2; }
        px[i] = (float)v;
    }
    v = 0;
    for (int i = 0; i < npt; i++) {
        uint8_t fl = flag[i];
        if (fl & 4) { if (p < end) { int dv = f->d[p++]; v += (fl & 0x20) ? dv : -dv; } }
        else if (!(fl & 0x20)) { v += s16(f, p); p += 2; }
        py[i] = (float)v;
    }
    for (int i = 0; i < npt; i++) {
        float x = px[i], y = py[i];
        px[i] = m->a * x + m->c * y + m->dx;
        py[i] = m->b * x + m->d * y + m->dy;
    }
    int first = 0;
    for (int c = 0; c < nc; c++) {
        int last = (int)u16(f, ep + (size_t)c * 2);
        if (last >= npt || last < first) break;
        int n = last - first + 1;
        /* start at an on-curve point, or between the first two off-curve ones */
        int s0 = -1;
        for (int k = 0; k < n; k++) if (flag[first + k] & 1) { s0 = k; break; }
        float sx, sy;
        if (s0 >= 0) { sx = px[first + s0]; sy = py[first + s0]; }
        else { s0 = 0; sx = (px[first] + px[first + (n > 1)]) / 2; sy = (py[first] + py[first + (n > 1)]) / 2; }
        float cx = sx, cy = sy, ctlx = 0, ctly = 0;
        int have_ctl = 0;
        for (int k = 1; k <= n; k++) {
            int i = first + (s0 + k) % n;
            float x = px[i], y = py[i];
            if (flag[i] & 1) {
                if (have_ctl) add_quad(E, cx, cy, ctlx, ctly, x, y);
                else add_edge(E, cx, cy, x, y);
                cx = x; cy = y; have_ctl = 0;
            } else {
                if (have_ctl) {
                    float mx = (ctlx + x) / 2, my = (ctly + y) / 2;
                    add_quad(E, cx, cy, ctlx, ctly, mx, my);
                    cx = mx; cy = my;
                }
                ctlx = x; ctly = y; have_ctl = 1;
            }
        }
        if (have_ctl) add_quad(E, cx, cy, ctlx, ctly, sx, sy);
        else add_edge(E, cx, cy, sx, sy);
        first = last + 1;
    }
    free(flag);
    free(px);
    free(py);
}

static int cmp_float(const void *a, const void *b)
{
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

/* every pixel whose middle is inside the edges (non-zero winding) becomes colour */
static void fill(const edges *E, uint8_t *pix, int w, int h, uint8_t colour)
{
    if (!E->n) return;
    float ymin = E->e[0].y0, ymax = ymin;
    for (int i = 0; i < E->n; i++) {
        const edge *e = &E->e[i];
        if (e->y0 < ymin) ymin = e->y0;
        if (e->y1 < ymin) ymin = e->y1;
        if (e->y0 > ymax) ymax = e->y0;
        if (e->y1 > ymax) ymax = e->y1;
    }
    int r0 = (int)floorf(ymin) - 1, r1 = (int)ceilf(ymax) + 1;
    if (r0 < 0) r0 = 0;
    if (r1 > h) r1 = h;
    float *xs = malloc((size_t)E->n * 2 * sizeof *xs);   /* x, then the winding as a float */
    if (!xs) return;
    for (int r = r0; r < r1; r++) {
        float yc = (float)r + 0.5f;
        int n = 0;
        for (int i = 0; i < E->n; i++) {
            const edge *e = &E->e[i];
            float ya = e->y0, yb = e->y1;
            int dir = 1;
            if (ya > yb) { float t = ya; ya = yb; yb = t; dir = -1; }
            if (!(yc >= ya && yc < yb)) continue;
            float t = (yc - e->y0) / (e->y1 - e->y0);
            xs[n * 2] = e->x0 + t * (e->x1 - e->x0);
            xs[n * 2 + 1] = (float)dir;
            n++;
        }
        qsort(xs, (size_t)n, 2 * sizeof *xs, cmp_float);
        int wind = 0;
        for (int k = 0; k + 1 < n; k++) {
            wind += (int)xs[k * 2 + 1];
            if (!wind) continue;
            float xa = xs[k * 2], xb = xs[k * 2 + 2];
            int c0 = (int)ceilf(xa - 0.5f), c1 = (int)ceilf(xb - 0.5f);   /* middles in [xa, xb) */
            if (c0 < 0) c0 = 0;
            if (c1 > w) c1 = w;
            for (int c = c0; c < c1; c++) pix[(size_t)r * (size_t)w + (size_t)c] = colour;
        }
    }
    free(xs);
}

void ttf_draw(const ttf_size *s, uint8_t *pix, int w, int h, int x, int y, const char *text, int n, uint8_t colour)
{
    if (!s || !s->f || !pix) return;
    edges E = { 0 };
    int pen = x;
    float base = (float)(y + s->ascent);
    for (int i = 0; i < n && text[i]; i++) {
        int ch = (unsigned char)text[i];
        xform m = { s->scale, 0, 0, -s->scale, (float)pen, base };
        outline(s->f, glyph_of(s->f, ch), &m, &E, 0);
        pen += advance(s, ch);
    }
    fill(&E, pix, w, h, colour);
    free(E.e);
}
