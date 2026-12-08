#include "swr.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

swr_target *swr_new(int w, int h)
{
    swr_target *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->w = w;
    t->h = h;
    t->rgb = malloc((size_t)w * (size_t)h * 3);
    t->depth = malloc((size_t)w * (size_t)h * sizeof(float));
    t->index = calloc((size_t)w * (size_t)h, 1);
    t->layer = calloc((size_t)w * (size_t)h, 1);
    if (!t->rgb || !t->depth || !t->index || !t->layer) { swr_free(t); return NULL; }
    return t;
}

void swr_free(swr_target *t)
{
    if (!t) return;
    free(t->rgb);
    free(t->depth);
    free(t->index);
    free(t->layer);
    free(t);
}

void swr_clear(swr_target *t, const uint8_t top[3], const uint8_t bottom[3])
{
    for (int y = 0; y < t->h; y++) {
        float k = t->h > 1 ? (float)y / (float)(t->h - 1) : 0;
        uint8_t c[3];
        for (int i = 0; i < 3; i++) c[i] = (uint8_t)((float)top[i] + ((float)bottom[i] - (float)top[i]) * k);
        for (int x = 0; x < t->w; x++) {
            memcpy(t->rgb + ((size_t)y * (size_t)t->w + (size_t)x) * 3, c, 3);
            t->depth[(size_t)y * (size_t)t->w + (size_t)x] = 0;
            t->index[(size_t)y * (size_t)t->w + (size_t)x] = 0;
            t->layer[(size_t)y * (size_t)t->w + (size_t)x] = 0;
        }
    }
}

void swr_look(swr_camera *c, const float pos[3], float yaw, float pitch)
{
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    memcpy(c->pos, pos, sizeof c->pos);
    c->fwd[0] = sy * cp; c->fwd[1] = sp; c->fwd[2] = cy * cp;
    c->right[0] = cy; c->right[1] = 0; c->right[2] = -sy;
    c->up[0] = -sy * sp; c->up[1] = cp; c->up[2] = -cy * sp;
}

static int g_painter;
void swr_painter(int on) { g_painter = on; }

typedef struct { float x, y, iz, uz, vz; } sv;   /* screen x, y; 1/z; u/z; v/z */

static void tri(swr_target *t, const sv *a, const sv *b, const sv *c, const tex_image *tex, const uint8_t *pal,
                const uint8_t rgb[3], float shade, int key)
{
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    if (fabsf(area) < 1e-6f) return;
    float minx = fminf(a->x, fminf(b->x, c->x)), maxx = fmaxf(a->x, fmaxf(b->x, c->x));
    float miny = fminf(a->y, fminf(b->y, c->y)), maxy = fmaxf(a->y, fmaxf(b->y, c->y));
    int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx), y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > t->w - 1) x1 = t->w - 1;
    if (y1 > t->h - 1) y1 = t->h - 1;
    float inv = 1.0f / area;
    uint8_t flat[3];
    for (int i = 0; i < 3; i++) {
        float f = (float)rgb[i] * shade;
        flat[i] = (uint8_t)(f > 255 ? 255 : f);
    }
    for (int y = y0; y <= y1; y++) {
        float py = (float)y + 0.5f;
        for (int x = x0; x <= x1; x++) {
            float px = (float)x + 0.5f;
            float w0 = ((b->x - px) * (c->y - py) - (b->y - py) * (c->x - px)) * inv;
            float w1 = ((c->x - px) * (a->y - py) - (c->y - py) * (a->x - px)) * inv;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float iz = w0 * a->iz + w1 * b->iz + w2 * c->iz;
            size_t at = (size_t)y * (size_t)t->w + (size_t)x;
            if (iz <= t->depth[at]) continue;
            uint8_t *o = t->rgb + at * 3;
            if (tex) {
                float u = (w0 * a->uz + w1 * b->uz + w2 * c->uz) / iz, v = (w0 * a->vz + w1 * b->vz + w2 * c->vz) / iz;
                u -= floorf(u);
                v -= floorf(v);
                int tx = (int)(u * (float)tex->w), ty = (int)(v * (float)tex->h);
                if (tx >= tex->w) tx = tex->w - 1;
                if (ty >= tex->h) ty = tex->h - 1;
                uint8_t idx = tex->pix[(size_t)ty * (size_t)tex->w + (size_t)tx];
                if ((int)idx == key) continue;
                for (int i = 0; i < 3; i++) {
                    float f = (float)pal[idx * 3 + i] * shade;
                    o[i] = (uint8_t)(f > 255 ? 255 : f);
                }
            } else {
                memcpy(o, flat, 3);
            }
            t->depth[at] = iz;
        }
    }
}

typedef struct { float x, y, z, u, v, i; } cv;   /* view space */

/* clip against the near plane and project; returns the screen polygon's vertex count (0: nothing to draw) */
static int project(const swr_target *t, const swr_camera *c, const swr_vertex *v, int n, sv *s, float *si)
{
    cv in[17], out[34];
    if (n < 3 || n > 16) return 0;
    int behind = 0;
    for (int i = 0; i < n; i++) {
        float d[3] = { v[i].p[0] - c->pos[0], v[i].p[1] - c->pos[1], v[i].p[2] - c->pos[2] };
        in[i].x = d[0] * c->right[0] + d[1] * c->right[1] + d[2] * c->right[2];
        in[i].y = d[0] * c->up[0] + d[1] * c->up[1] + d[2] * c->up[2];
        in[i].z = d[0] * c->fwd[0] + d[1] * c->fwd[1] + d[2] * c->fwd[2];
        in[i].u = v[i].u;
        in[i].v = v[i].v;
        in[i].i = v[i].i;
        behind += in[i].z < c->znear;
    }
    if (behind == n) return 0;
    int m = 0;
    if (behind == 0) {
        memcpy(out, in, (size_t)n * sizeof *in);
        m = n;
    } else {
        for (int i = 0; i < n; i++) {
            const cv *a = &in[i], *b = &in[(i + 1) % n];
            int ia = a->z >= c->znear, ib = b->z >= c->znear;
            if (ia) out[m++] = *a;
            if (ia != ib) {
                float k = (c->znear - a->z) / (b->z - a->z);
                cv *o = &out[m++];
                o->x = a->x + (b->x - a->x) * k;
                o->y = a->y + (b->y - a->y) * k;
                o->z = c->znear;
                o->u = a->u + (b->u - a->u) * k;
                o->v = a->v + (b->v - a->v) * k;
                o->i = a->i + (b->i - a->i) * k;
            }
        }
    }
    if (m < 3) return 0;
    float half = (float)t->w * 0.5f, f = c->focal * half;
    for (int i = 0; i < m; i++) {
        float iz = 1.0f / out[i].z;
        s[i].x = half + out[i].x * f * iz;
        s[i].y = (float)t->h * 0.5f - out[i].y * f * iz;
        s[i].iz = iz;
        s[i].uz = out[i].u * iz;
        s[i].vz = out[i].v * iz;
        if (si) si[i] = out[i].i;
    }
    return m;
}

void swr_poly(swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const tex_image *tex, const uint8_t *pal,
              const uint8_t rgb[3], float shade, int key)
{
    sv s[34];
    int m = project(t, c, v, n, s, NULL);
    for (int i = 1; i + 1 < m; i++) tri(t, &s[0], &s[i], &s[i + 1], tex, pal, rgb, shade, key);
}

int swr_lum_row(float shade)
{
    return ((int)ceilf((1.0f - shade) * 7936.0f) >> 8) & 0xff;
}

static void tri_paint(swr_target *t, const sv *a, const sv *b, const sv *c, float ia, float ib, float ic, const swr_paint *p)
{
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    if (fabsf(area) < 1e-6f) return;
    float minx = fminf(a->x, fminf(b->x, c->x)), maxx = fmaxf(a->x, fmaxf(b->x, c->x));
    float miny = fminf(a->y, fminf(b->y, c->y)), maxy = fmaxf(a->y, fmaxf(b->y, c->y));
    int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx), y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > t->w - 1) x1 = t->w - 1;
    if (y1 > t->h - 1) y1 = t->h - 1;
    float inv = 1.0f / area;
    const tex_image *tex = p->tex;
    const uint8_t *row = p->lum ? p->lum + ((size_t)swr_lum_row(ia) << 8) : NULL;
    float su = tex ? (float)(p->edge ? tex->w - 1 : tex->w) : 0, sw = tex ? (float)(p->edge ? tex->h - 1 : tex->h) : 0;
    for (int y = y0; y <= y1; y++) {
        float py = (float)y + 0.5f;
        for (int x = x0; x <= x1; x++) {
            float px = (float)x + 0.5f;
            float w0 = ((b->x - px) * (c->y - py) - (b->y - py) * (c->x - px)) * inv;
            float w1 = ((c->x - px) * (a->y - py) - (c->y - py) * (a->x - px)) * inv;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float iz = w0 * a->iz + w1 * b->iz + w2 * c->iz;
            size_t at = (size_t)y * (size_t)t->w + (size_t)x;
            if (p->dark) {   /* 0x442a70: 0x5c0350[the pixel], each pixel once a frame */
                if (p->once[at]) continue;
                p->once[at] = 1;
                int d = p->dark[t->index[at]];
                memcpy(t->rgb + at * 3, p->pal + d * 3, 3);
                t->index[at] = (uint8_t)d;
                continue;
            }
            if (p->background ? t->depth[at] != 0
                              : !p->over && !(g_painter && (t->layer[at] == 1 || (p->tag && t->layer[at] == p->tag))) && iz <= t->depth[at])
                continue;
            int idx = p->colour;
            if (tex) {
                float u = (w0 * a->uz + w1 * b->uz + w2 * c->uz) / iz, v = (w0 * a->vz + w1 * b->vz + w2 * c->vz) / iz;
                int tx, ty;
                if (p->edge) {
                    tx = (int)floorf(u * su);
                    ty = (int)floorf(v * sw);
                    tx = tx < 0 ? 0 : tx >= tex->w ? tex->w - 1 : tx;
                    ty = ty < 0 ? 0 : ty >= tex->h ? tex->h - 1 : ty;
                } else {
                    tx = (int)floorf(u * su) % tex->w;
                    ty = (int)floorf(v * sw) % tex->h;
                    if (tx < 0) tx += tex->w;
                    if (ty < 0) ty += tex->h;
                }
                idx = tex->pix[(size_t)ty * (size_t)tex->w + (size_t)tx];
                if (idx == p->key) continue;
            }
            if (p->lum) {
                if (p->gouraud) idx = p->lum[((size_t)swr_lum_row(w0 * ia + w1 * ib + w2 * ic) << 8) | (size_t)idx];
                else idx = row[idx];
            }
            if (p->blend) {
                int under = t->index[at];
                idx = p->blend == 1 ? p->tbl[(size_t)idx << 8 | (size_t)under] : p->tbl[(size_t)under << 8 | (size_t)idx];
                if (idx == under) continue;   /* the picture's index unchanged (texel 255, row 255): leave its colour */
            }
            memcpy(t->rgb + at * 3, p->pal + idx * 3, 3);
            t->index[at] = (uint8_t)idx;
            if (!p->background && !p->blend && !p->over) {
                t->depth[at] = iz;
                if (g_painter) t->layer[at] = p->ground ? 1 : p->tag ? (uint8_t)p->tag : 2;
            }
        }
    }
}

void swr_poly_paint(swr_target *t, const swr_camera *c, const swr_vertex *v, int n, const swr_paint *p)
{
    sv s[34];
    float si[34];
    int m = project(t, c, v, n, s, si);
    /* the flat shade is vertex 0's - after clipping the first vertex may be a new one with an interpolated shade; the
     * original passes the shade unchanged to every vertex of a flat polygon, so use the caller's vertex 0 */
    if (m && !p->gouraud) for (int i = 0; i < m; i++) si[i] = v[0].i;
    for (int i = 1; i + 1 < m; i++) tri_paint(t, &s[0], &s[i], &s[i + 1], si[0], si[i], si[i + 1], p);
}

void swr_sprite(swr_target *t, float x0, float y0, float x1, float y1, const tex_image *tex, const uint8_t *pal,
                const uint8_t *lum, int base)
{
    if (!tex || x1 <= x0 || y1 <= y0) return;
    int ix0 = (int)ceilf(x0 - 0.5f), ix1 = (int)floorf(x1 - 0.5f), iy0 = (int)ceilf(y0 - 0.5f), iy1 = (int)floorf(y1 - 0.5f);
    for (int y = iy0 < 0 ? 0 : iy0; y <= iy1 && y < t->h; y++)
        for (int x = ix0 < 0 ? 0 : ix0; x <= ix1 && x < t->w; x++) {
            int tx = (int)(((float)x + 0.5f - x0) / (x1 - x0) * (float)tex->w), ty = (int)(((float)y + 0.5f - y0) / (y1 - y0) * (float)tex->h);
            tx = tx < 0 ? 0 : tx >= tex->w ? tex->w - 1 : tx;
            ty = ty < 0 ? 0 : ty >= tex->h ? tex->h - 1 : ty;
            int texel = tex->pix[(size_t)ty * (size_t)tex->w + (size_t)tx];
            if (texel == 255) continue;
            size_t at = (size_t)y * (size_t)t->w + (size_t)x;
            if (t->depth[at] != 0) continue;
            int idx = lum[(size_t)((base - t->index[at]) & 255) << 8 | (size_t)texel];
            memcpy(t->rgb + at * 3, pal + idx * 3, 3);
            t->index[at] = (uint8_t)idx;
        }
}

void swr_sprite_tbl(swr_target *t, float x0, float y0, float x1, float y1, float iz, const tex_image *tex, const uint8_t *pal,
                    const uint8_t *tbl)
{
    if (!tex || !tex->w || !tex->h || x1 <= x0 || y1 <= y0) return;
    int ix0 = (int)ceilf(x0 - 0.5f), ix1 = (int)floorf(x1 - 0.5f), iy0 = (int)ceilf(y0 - 0.5f), iy1 = (int)floorf(y1 - 0.5f);
    for (int y = iy0 < 0 ? 0 : iy0; y <= iy1 && y < t->h; y++)
        for (int x = ix0 < 0 ? 0 : ix0; x <= ix1 && x < t->w; x++) {
            size_t at = (size_t)y * (size_t)t->w + (size_t)x;
            if (!g_painter && t->depth[at] > iz) continue;
            int tx = (int)(((float)x + 0.5f - x0) / (x1 - x0) * (float)tex->w), ty = (int)((y1 - ((float)y + 0.5f)) / (y1 - y0) * (float)tex->h);
            tx = tx < 0 ? 0 : tx >= tex->w ? tex->w - 1 : tx;
            ty = ty < 0 ? 0 : ty >= tex->h ? tex->h - 1 : ty;
            int idx = tbl[(size_t)tex->pix[(size_t)ty * (size_t)tex->w + (size_t)tx] << 8 | t->index[at]];
            memcpy(t->rgb + at * 3, pal + idx * 3, 3);
            t->index[at] = (uint8_t)idx;
        }
}

/* PNG with stored (uncompressed) deflate blocks: no zlib dependency */
static uint32_t crc_table[256];
static uint32_t crc32_update(uint32_t c, const uint8_t *p, size_t n)
{
    if (!crc_table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t k = i;
            for (int j = 0; j < 8; j++) k = k & 1 ? 0xedb88320u ^ (k >> 1) : k >> 1;
            crc_table[i] = k;
        }
    for (size_t i = 0; i < n; i++) c = crc_table[(c ^ p[i]) & 0xff] ^ (c >> 8);
    return c;
}
static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static int chunk(FILE *f, const char *tag, const uint8_t *d, size_t n)
{
    uint8_t h[8], c[4];
    be32(h, (uint32_t)n);
    memcpy(h + 4, tag, 4);
    uint32_t crc = crc32_update(0xffffffffu, h + 4, 4);
    crc = crc32_update(crc, d, n) ^ 0xffffffffu;
    be32(c, crc);
    return fwrite(h, 1, 8, f) == 8 && fwrite(d, 1, n, f) == n && fwrite(c, 1, 4, f) == 4 ? 0 : -1;
}

int swr_write_png(const swr_target *t, const char *path)
{
    size_t row = (size_t)t->w * 3 + 1, raw = row * (size_t)t->h;
    size_t blocks = (raw + 65534) / 65535, zn = 2 + raw + blocks * 5 + 4;
    uint8_t *z = malloc(zn), *line = malloc(raw);
    FILE *f = fopen(path, "wb");
    int rc = -1;
    if (z && line && f) {
        for (int y = 0; y < t->h; y++) {
            line[(size_t)y * row] = 0;
            memcpy(line + (size_t)y * row + 1, t->rgb + (size_t)y * (size_t)t->w * 3, row - 1);
        }
        size_t o = 0;
        z[o++] = 0x78;
        z[o++] = 0x01;
        uint32_t a = 1, b = 0;
        for (size_t i = 0; i < raw; i++) {
            a = (a + line[i]) % 65521;
            b = (b + a) % 65521;
        }
        for (size_t i = 0; i < raw; i += 65535) {
            size_t n = raw - i < 65535 ? raw - i : 65535;
            z[o++] = i + n == raw;
            z[o++] = (uint8_t)n;
            z[o++] = (uint8_t)(n >> 8);
            z[o++] = (uint8_t)~n;
            z[o++] = (uint8_t)(~n >> 8);
            memcpy(z + o, line + i, n);
            o += n;
        }
        be32(z + o, b << 16 | a);
        o += 4;
        uint8_t ihdr[13] = { 0 };
        be32(ihdr, (uint32_t)t->w);
        be32(ihdr + 4, (uint32_t)t->h);
        ihdr[8] = 8;
        ihdr[9] = 2;
        static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
        if (fwrite(sig, 1, 8, f) == 8 && !chunk(f, "IHDR", ihdr, 13) && !chunk(f, "IDAT", z, o) && !chunk(f, "IEND", sig, 0)) rc = 0;
    }
    if (f && fclose(f)) rc = -1;
    free(z);
    free(line);
    return rc;
}
