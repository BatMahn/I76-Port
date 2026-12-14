/* bookmark.c - see bookmark.h. Addresses are I76SHELL.DLL's unless they start with 0x4 (I76.EXE). */
#include "bookmark.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir_one(p) _mkdir(p)
#else
#define mkdir_one(p) mkdir(p, 0755)
#endif

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static size_t slen(const char *s, size_t max) { size_t n = 0; while (n < max && s[n]) n++; return n; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

void bm_path(const char *folder, const char *name, char *out, size_t n)
{
    size_t l = strlen(folder);
    snprintf(out, n, "%s%s%s", folder, l && (folder[l - 1] == '/' || folder[l - 1] == '\\') ? "" : "/", name);
}

/* a folder the port can write a file in: a scratch file made and removed */
static int writable(const char *dir)
{
    char p[1200];
    bm_path(dir, ".i76port-write-test", p, sizeof p);
    FILE *f = fopen(p, "wb");
    if (!f) return 0;
    int ok = fputc('x', f) != EOF;
    ok &= fclose(f) == 0;
    remove(p);
    return ok;
}

/* every folder on the way made (mkdir -p) */
static int make_dirs(const char *dir)
{
    char p[1024];
    snprintf(p, sizeof p, "%s", dir);
    for (char *c = p + 1; *c; c++)
        if (*c == '/' || *c == '\\') {
            char k = *c;
            *c = 0;
            if (mkdir_one(p) && errno != EEXIST) { /* (a drive letter or a folder already there) */ }
            *c = k;
        }
    return mkdir_one(p) && errno != EEXIST ? -1 : 0;
}

int bm_folder(const char *gamedir, char *out, size_t n)
{
    const char *env = getenv("I76_SAVE_DIR");
    if (env && *env) {
        make_dirs(env);
        snprintf(out, n, "%s", env);
        return writable(out) ? 2 : -1;
    }
    if (gamedir && *gamedir && writable(gamedir)) { snprintf(out, n, "%s", gamedir); return 0; }
    char dir[1024] = "";
#ifdef _WIN32
    const char *app = getenv("APPDATA");
    if (app && *app) snprintf(dir, sizeof dir, "%s\\I76Port", app);
#elif defined(__APPLE__)
    const char *home = getenv("HOME");
    if (home && *home) snprintf(dir, sizeof dir, "%s/Library/Application Support/I76Port", home);
#else
    const char *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    if (xdg && *xdg) snprintf(dir, sizeof dir, "%s/i76port", xdg);
    else if (home && *home) snprintf(dir, sizeof dir, "%s/.local/share/i76port", home);
#endif
    if (!dir[0]) { snprintf(out, n, "no folder to keep bookmarks in"); return -1; }
    make_dirs(dir);
    snprintf(out, n, "%s", dir);
    return writable(dir) ? 1 : -1;
}

static uint8_t *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 4096, n = 0;
    uint8_t *d = malloc(cap);
    while (d) {
        size_t got = fread(d + n, 1, cap - n, f);
        n += got;
        if (n < cap) break;
        uint8_t *g = realloc(d, cap * 2);
        if (!g) { free(d); d = NULL; break; }
        d = g;
        cap *= 2;
    }
    fclose(f);
    *len = n;
    return d;
}

static int spill(const char *path, const uint8_t *d, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int ok = fwrite(d, 1, n, f) == n;
    ok &= fclose(f) == 0;
    return ok ? 0 : -1;
}

/* 0x1002c2c0: u32 count, then each 60-byte entry kept when "%s.cmp" of its +0x24 opens */
int bm_dir_read(const char *folder, bm_entry *e, int max)
{
    char p[1200];
    bm_path(folder, "savegame.dir", p, sizeof p);
    size_t len = 0;
    uint8_t *d = slurp(p, &len);
    if (!d || len < 4) { free(d); return 0; }
    uint32_t count = rd32(d);
    int n = 0;
    for (uint32_t i = 0; i < count && 4 + (size_t)(i + 1) * 60 <= len && n < max; i++) {
        const uint8_t *r = d + 4 + (size_t)i * 60;
        bm_entry *x = &e[n];
        memset(x, 0, sizeof *x);
        x->mission = (int32_t)rd32(r);
        memcpy(x->name, r + 4, BM_NAME);
        x->name[BM_NAME] = 0;
        memcpy(x->file, r + 0x24, 0x10);
        x->file[16] = 0;
        x->outcome = (int32_t)rd32(r + 0x34);
        x->flags = rd32(r + 0x38);
        char c[64], cp[1200];
        snprintf(c, sizeof c, "%s.cmp", x->file);
        bm_path(folder, c, cp, sizeof cp);
        FILE *f = fopen(cp, "rb");
        if (!f) continue;
        fclose(f);
        n++;
    }
    free(d);
    return n;
}

/* 0x1002c220: the count and every entry (the bookmark's .cmp is the caller's: 0x1002bc70) */
int bm_dir_write(const char *folder, const bm_entry *e, int n)
{
    char p[1200];
    bm_path(folder, "savegame.dir", p, sizeof p);
    uint8_t *d = calloc(1, 4 + (size_t)(n > 0 ? n : 0) * 60);
    if (!d) return -1;
    wr32(d, (uint32_t)(n > 0 ? n : 0));
    for (int i = 0; i < n; i++) {
        uint8_t *r = d + 4 + (size_t)i * 60;
        wr32(r, (uint32_t)e[i].mission);
        memcpy(r + 4, e[i].name, slen(e[i].name, BM_NAME));
        memcpy(r + 0x24, e[i].file, slen(e[i].file, 0x10));
        wr32(r + 0x34, (uint32_t)e[i].outcome);
        wr32(r + 0x38, e[i].flags);
    }
    int r = spill(p, d, 4 + (size_t)(n > 0 ? n : 0) * 60);
    free(d);
    return r;
}

static const char cmp_magic[8] = { 'I', '7', '6', 'P', 'C', 'M', 'P', '1' };

int bm_cmp_write(const char *path, const bm_trip *t)
{
    int np = t->npart < 0 ? 0 : t->npart > BM_PARTS ? BM_PARTS : t->npart;
    /* carry: after the parts "CRY1", each part's catalogue code (16 bytes), armour[4] and chassis[4] - a .cmp
     * without it (an earlier port's) reads with no codes and armour / chassis 0 */
    size_t len = 8 + 4 + t->carlen + 4 + (size_t)np * 52 + 4 + (size_t)np * 16 + 32;
    uint8_t *d = calloc(1, len);
    if (!d) return -1;
    memcpy(d, cmp_magic, 8);
    wr32(d + 8, (uint32_t)t->carlen);
    if (t->carlen) memcpy(d + 12, t->car, t->carlen);
    uint8_t *q = d + 12 + t->carlen;
    wr32(q, (uint32_t)np);
    q += 4;
    for (int i = 0; i < np; i++, q += 52) {
        const bm_part *p = &t->part[i];
        memcpy(q, p->name, slen(p->name, 31));
        wr32(q + 32, (uint32_t)p->type);
        wr32(q + 36, (uint32_t)p->where);
        wr32(q + 40, (uint32_t)p->cond);
        wr32(q + 44, (uint32_t)p->full);
        wr32(q + 48, (uint32_t)p->slot);
    }
    memcpy(q, "CRY1", 4);
    q += 4;
    for (int i = 0; i < np; i++, q += 16) memcpy(q, t->part[i].code, slen(t->part[i].code, 15));
    for (int k = 0; k < 4; k++) { wr32(q + 4 * k, (uint32_t)t->armour[k]); wr32(q + 16 + 4 * k, (uint32_t)t->chassis[k]); }
    int r = spill(path, d, len);
    free(d);
    return r;
}

int bm_cmp_read(const char *path, bm_trip *t)
{
    size_t len = 0;
    uint8_t *d = slurp(path, &len);
    if (!d) return -1;
    memset(t, 0, sizeof *t);
    if (len < 16 || memcmp(d, cmp_magic, 8)) { free(d); return -2; }
    size_t cl = rd32(d + 8);
    if (12 + cl + 4 > len) { free(d); return -2; }
    uint32_t np = rd32(d + 12 + cl);
    if (np > BM_PARTS || 16 + cl + (size_t)np * 52 > len) { free(d); return -2; }
    t->car = malloc(cl ? cl : 1);
    if (!t->car) { free(d); return -2; }
    memcpy(t->car, d + 12, cl);
    t->carlen = cl;
    const uint8_t *q = d + 16 + cl;
    for (uint32_t i = 0; i < np; i++, q += 52) {
        bm_part *p = &t->part[i];
        memcpy(p->name, q, 31);
        p->name[31] = 0;
        p->type = (int32_t)rd32(q + 32);
        p->where = (int32_t)rd32(q + 36);
        p->cond = (int32_t)rd32(q + 40);
        p->full = (int32_t)rd32(q + 44);
        p->slot = (int32_t)rd32(q + 48);
    }
    t->npart = (int)np;
    size_t at = 16 + cl + (size_t)np * 52;   /* carry: the trailer, when there is one */
    if (at + 4 + (size_t)np * 16 + 32 <= len && !memcmp(d + at, "CRY1", 4)) {
        q = d + at + 4;
        for (uint32_t i = 0; i < np; i++, q += 16) { memcpy(t->part[i].code, q, 15); t->part[i].code[15] = 0; }
        for (int k = 0; k < 4; k++) { t->armour[k] = (int32_t)rd32(q + 4 * k); t->chassis[k] = (int32_t)rd32(q + 16 + 4 * k); }
    }
    free(d);
    return 0;
}

void bm_plyr_defaults(bm_plyr *p)
{
    static const uint8_t preset3[14] = { 5, 1, 1, 1, 1, 1, 2, 2, 1, 1, 1, 1, 3, 1 };   /* I76.EXE 0x4daf38 + 3 x 14 */
    static const uint8_t audio[6] = { 3, 5, 10, 8, 1, 0 };                               /* 0x10068fd8 */
    memset(p, 0, sizeof *p);
    memcpy(p->detail, preset3, sizeof p->detail);
    memcpy(p->audio, audio, sizeof p->audio);
}

/* 0x10039e20: 0x58 bytes "rb"; nothing changes when the file is not there */
int bm_plyr_read(const char *folder, bm_plyr *p)
{
    char path[1200];
    bm_path(folder, "I76PLYR.DEF", path, sizeof path);
    size_t len = 0;
    uint8_t *d = slurp(path, &len);
    if (!d || len < 0x58) { free(d); return -1; }
    memcpy(p->record, d, 64);
    memcpy(p->detail, d + 0x40, 14);
    memcpy(p->audio, d + 0x4e, 6);
    p->flags = rd32(d + 0x54);
    free(d);
    return 0;
}

/* 0x10039f30: the same 0x58 bytes "wb" */
int bm_plyr_write(const char *folder, const bm_plyr *p)
{
    char path[1200];
    bm_path(folder, "I76PLYR.DEF", path, sizeof path);
    uint8_t d[0x58];
    memcpy(d, p->record, 64);
    memcpy(d + 0x40, p->detail, 14);
    memcpy(d + 0x4e, p->audio, 6);
    wr32(d + 0x54, p->flags);
    return spill(path, d, sizeof d);
}

/* I76.EXE 0x463670 (single player: the count 1, teams 0, the player's record); the shell's 0x1003be80 */
int bm_nscr_write(const char *folder, const bm_standing *r, int n)
{
    char path[1200];
    bm_path(folder, "NSCR.DAT", path, sizeof path);
    remove(path);                                       /* 0x4965f0 first */
    uint8_t *d = calloc(1, 8 + (size_t)(n > 0 ? n : 0) * 0x54);
    if (!d) return -1;
    wr32(d, (uint32_t)(n > 0 ? n : 0));
    for (int i = 0; i < n; i++) {
        uint8_t *q = d + 8 + (size_t)i * 0x54;
        memcpy(q, r[i].name, slen(r[i].name, 31));
        memcpy(q + 0x20, r[i].model, slen(r[i].model, 31));
        wr32(q + 0x48, r[i].deaths);
        wr32(q + 0x4c, r[i].kills);
        wr32(q + 0x50, r[i].score);
    }
    int rc = spill(path, d, 8 + (size_t)(n > 0 ? n : 0) * 0x54);
    free(d);
    return rc;
}

/* 0x1003be80 with the teams word 0: the records as they are (the teams' sums, 0x1003bf0e on, are not rebuilt) */
int bm_nscr_read(const char *folder, bm_standing *r, int max)
{
    char path[1200];
    bm_path(folder, "NSCR.DAT", path, sizeof path);
    size_t len = 0;
    uint8_t *d = slurp(path, &len);
    if (!d || len < 8) { free(d); return 0; }
    uint32_t n = rd32(d);
    int k = 0;
    for (uint32_t i = 0; i < n && k < max && 8 + (size_t)(i + 1) * 0x54 <= len; i++, k++) {
        const uint8_t *q = d + 8 + (size_t)i * 0x54;
        memcpy(r[k].name, q, 32);
        r[k].name[32] = 0;
        memcpy(r[k].model, q + 0x20, 32);
        r[k].model[32] = 0;
        r[k].deaths = rd32(q + 0x48);
        r[k].kills = rd32(q + 0x4c);
        r[k].score = rd32(q + 0x50);
    }
    free(d);
    return k;
}
