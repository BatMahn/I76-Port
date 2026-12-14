/* vsffile.c - vehscn.vsf read and written (vsf.h: 0x485250 with 0x4e9e48's handlers, 0x487c90, 0x4878b0's chunks) -
 * the "carry" work */
#include "vsf.h"

#include <stdlib.h>
#include <string.h>

#include "bwd2.h"

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static float getf(const uint8_t *p) { return bwd2_f32(p); }
static void putf(uint8_t *p, float f) { union { float f; uint32_t u; } v; v.f = f; put32(p, v.u); }

/* ---- the file ---- */

int vsf_parse(const uint8_t *d, size_t len, vsf_state *v)
{
    memset(v, 0, sizeof *v);
    bwd2_chunk ch[256];
    int n = d ? bwd2_chunks(d, len, ch, 256) : -1;
    if (n < 1) return -1;
    if (n > 256) n = 256;
    for (int i = 0; i < n; i++) {
        const uint8_t *p = ch[i].data;
        if (!strcmp(ch[i].tag, "VCST") && ch[i].size >= 0x4c) {          /* 0x487710: 0x13 dwords to +0 */
            memcpy(v->car, p, 13);
            v->car[13] = 0;
            for (int k = 0; k < 4; k++) {
                v->armour[k] = (int32_t)bwd2_u32(p + 0x0d + 4 * k);
                v->chassis[k] = (int32_t)bwd2_u32(p + 0x1d + 4 * k);
            }
            for (int k = 0; k < 3; k++) v->vel[k] = getf(p + 0x2d + 4 * k);
            v->y = getf(p + 0x39);
            v->engine = (int32_t)bwd2_u32(p + 0x3d);
            v->brakes = (int32_t)bwd2_u32(p + 0x41);
            v->suspension = (int32_t)bwd2_u32(p + 0x45);
            memcpy(v->spec, p + 0x49, 3);
        } else if (!strcmp(ch[i].tag, "WLST") && ch[i].size >= 0x18) {   /* 0x4877e0: 6 dwords to +0x4c */
            for (int k = 0; k < 6; k++) v->wheel[k] = (int32_t)bwd2_u32(p + 4 * k);
        } else if (!strcmp(ch[i].tag, "WPST") && ch[i].size >= 0xc) {    /* 0x487840: appended, +0xbc counts */
            if (v->nweap < VSF_WEAPONS) {
                v->weap[v->nweap].mount = (int32_t)bwd2_u32(p);
                v->weap[v->nweap].cond = (int32_t)bwd2_u32(p + 4);
                v->weap[v->nweap].ammo = (int32_t)bwd2_u32(p + 8);
                v->nweap++;
            }
        } else if (!strcmp(ch[i].tag, "SALV") && ch[i].size >= 0x18) {   /* 0x487880: the callback (+0xb8) */
            if (v->nsalv < VSF_SALVAGE) {
                vsf_item *it = &v->salv[v->nsalv++];
                memcpy(it->name, p, 16);
                it->name[16] = 0;
                it->cond = (int32_t)bwd2_u32(p + 0x10);
                it->kind = (int32_t)bwd2_u32(p + 0x14);
            }
        } else if (!strcmp(ch[i].tag, "EXIT")) break;
    }
    return 0;
}

static uint8_t *chunk(uint8_t *o, const char *tag, const void *data, size_t n)
{
    memcpy(o, tag, 4);
    put32(o + 4, (uint32_t)(n + 8));
    if (n) memcpy(o + 8, data, n);
    return o + 8 + n;
}

uint8_t *vsf_build(const vsf_state *v, int shell, int no_salv, size_t *len)
{
    uint8_t *d = calloc(1, 20 + 84 + 32 + (size_t)VSF_WEAPONS * 20 + (size_t)VSF_SALVAGE * 32 + 8), *o = d, b[0x4c];
    if (!d) return NULL;
    uint8_t rev[4];
    put32(rev, 2);                                    /* 0x4848d0: "BWD2" (8), "REV" (12) with 2 */
    o = chunk(o, "BWD2", NULL, 0);
    o = chunk(o, "REV", rev, 4);
    memset(b, 0, sizeof b);
    memcpy(b, v->car, strlen(v->car) < 13 ? strlen(v->car) : 13);
    for (int k = 0; k < 4; k++) { put32(b + 0x0d + 4 * k, (uint32_t)v->armour[k]); put32(b + 0x1d + 4 * k, (uint32_t)v->chassis[k]); }
    for (int k = 0; k < 3; k++) putf(b + 0x2d + 4 * k, v->vel[k]);
    putf(b + 0x39, v->y);
    put32(b + 0x3d, (uint32_t)v->engine);
    put32(b + 0x41, (uint32_t)v->brakes);
    put32(b + 0x45, (uint32_t)v->suspension);
    memcpy(b + 0x49, v->spec, 3);
    o = chunk(o, "VCST", b, 0x4c);
    for (int k = 0; k < 6; k++) put32(b + 4 * k, (uint32_t)v->wheel[k]);
    o = chunk(o, "WLST", b, 0x18);
    for (int k = v->nweap - 1; k >= 0; k--) {          /* 0x487cf7 / 0x487b90: the last first */
        if (shell && v->weap[k].cond == -1) continue;   /* 0x487d01 */
        put32(b, (uint32_t)v->weap[k].mount);
        put32(b + 4, (uint32_t)v->weap[k].cond);
        put32(b + 8, (uint32_t)v->weap[k].ammo);
        o = chunk(o, "WPST", b, 0xc);
    }
    if (shell || !no_salv) {
        for (int k = 0; !shell && k < v->nsalv; k++) {  /* 0x488db0 */
            memset(b, 0, 0x18);
            memcpy(b, v->salv[k].name, strlen(v->salv[k].name) < 16 ? strlen(v->salv[k].name) : 16);
            put32(b + 0x10, (uint32_t)v->salv[k].cond);
            put32(b + 0x14, (uint32_t)v->salv[k].kind);
            o = chunk(o, "SALV", b, 0x18);
        }
        o = chunk(o, "EXIT", NULL, 0);
    }
    *len = (size_t)(o - d);
    return d;
}

