#include "i76fs.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char     name[20];   /* lower case */
    uint32_t off, size;
    int      where;
} fs_ent;

struct i76fs {
    char    dir[1024];
    FILE   *zfs;
    fs_ent *ent;       /* listing order */
    int     n, cap;
    int    *sorted;    /* indices by name */
    int     nsorted;
    struct memfile { char name[64]; uint8_t *d; size_t len; struct memfile *next; } *mem;   /* i76fs_put */
};

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static void lower(char *dst, size_t n, const char *src)
{
    size_t i = 0;
    for (; src[i] && i + 1 < n; i++) dst[i] = (char)tolower((unsigned char)src[i]);
    dst[i] = 0;
}

/* a directory entry by case-insensitive name: the real spelling in out (dir/name) */
static int find_ci(const char *dir, const char *name, char *out, size_t outn)
{
    DIR *d = opendir(dir);
    if (!d) return 0;
    char want[256], have[256];
    lower(want, sizeof want, name);
    struct dirent *e;
    int found = 0;
    while ((e = readdir(d)) != NULL) {
        lower(have, sizeof have, e->d_name);
        if (!strcmp(want, have)) {
            snprintf(out, outn, "%s/%s", dir, e->d_name);
            found = 1;
            break;
        }
    }
    closedir(d);
    return found;
}

static int add(i76fs *fs, const char *name, uint32_t off, uint32_t size, int where)
{
    if (fs->n == fs->cap) {
        int cap = fs->cap ? fs->cap * 2 : 4096;
        fs_ent *e = realloc(fs->ent, (size_t)cap * sizeof *e);
        if (!e) return -1;
        fs->ent = e;
        fs->cap = cap;
    }
    fs_ent *e = &fs->ent[fs->n++];
    lower(e->name, sizeof e->name, name);
    e->off = off;
    e->size = size;
    e->where = where;
    return 0;
}

static const i76fs *g_sort;
static int cmp_idx(const void *a, const void *b)
{
    int ia = *(const int *)a, ib = *(const int *)b;
    int c = strcmp(g_sort->ent[ia].name, g_sort->ent[ib].name);
    return c ? c : ia - ib;   /* the earlier entry wins a duplicate name (ZFS files before PAK members) */
}

static int lookup(const i76fs *fs, const char *lname)
{
    int lo = 0, hi = fs->nsorted - 1, hit = -1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        int c = strcmp(lname, fs->ent[fs->sorted[mid]].name);
        if (c == 0) { hit = mid; hi = mid - 1; }
        else if (c < 0) hi = mid - 1;
        else lo = mid + 1;
    }
    return hit < 0 ? -1 : fs->sorted[hit];
}

static uint8_t *read_at(FILE *f, uint32_t off, uint32_t size)
{
    uint8_t *p = malloc((size_t)size + 1);
    if (!p) return NULL;
    if (fseek(f, (long)off, SEEK_SET) || fread(p, 1, size, f) != size) { free(p); return NULL; }
    p[size] = 0;
    return p;
}

static void resort(i76fs *fs)
{
    for (int i = 0; i < fs->n; i++) fs->sorted[i] = i;
    fs->nsorted = fs->n;
    g_sort = fs;
    qsort(fs->sorted, (size_t)fs->n, sizeof *fs->sorted, cmp_idx);
}

i76fs *i76fs_open(const char *gamedir, char *err, size_t errn)
{
    i76fs *fs = calloc(1, sizeof *fs);
    char path[1280];
    if (!fs) return NULL;
    snprintf(fs->dir, sizeof fs->dir, "%s", gamedir);
    if (!find_ci(gamedir, "i76.zfs", path, sizeof path) || !(fs->zfs = fopen(path, "rb"))) {
        snprintf(err, errn, "I76.ZFS not found in %s", gamedir);
        free(fs);
        return NULL;
    }
    uint8_t h[28];
    if (fread(h, 1, 28, fs->zfs) != 28 || memcmp(h, "ZFSF", 4) || rd32(h + 4) != 1 || rd32(h + 8) != 16) {
        snprintf(err, errn, "%s is not a version 1 ZFS archive", path);
        goto fail;
    }
    uint32_t perdir = rd32(h + 12), total = rd32(h + 16), key = rd32(h + 20), dir = rd32(h + 24);
    if (key || perdir == 0 || perdir > 4096) {
        snprintf(err, errn, "%s: encrypted or unsupported ZFS (key %08x)", path, (unsigned)key);
        goto fail;
    }
    /* sweep: the archive's length, to refuse a damaged or partly copied one here with a message (a directory block
     * cut short was read past what fread filled; an entry past the end failed later as a missing file) */
    long flen = !fseek(fs->zfs, 0, SEEK_END) ? ftell(fs->zfs) : -1;
    if (flen < 0) { snprintf(err, errn, "%s cannot be read", path); goto fail; }
    uint8_t *buf = malloc(4 + (size_t)perdir * 36);
    uint32_t *seen = malloc(4096 * sizeof *seen);   /* the first 4096 blocks' places: a block met again is a loop */
    if (!buf || !seen) { free(buf); free(seen); goto fail; }
    for (uint32_t blocks = 0; dir && (uint32_t)fs->n < total; blocks++) {
        size_t want = 4 + (size_t)perdir * 36;
        int again = 0;
        for (uint32_t k = 0; k < blocks && k < 4096 && !again; k++) again = seen[k] == dir;
        if (blocks < 4096) seen[blocks] = dir;
        if (again || blocks > total || (unsigned long)dir + want > (unsigned long)flen || fseek(fs->zfs, (long)dir, SEEK_SET) ||
            fread(buf, 1, want, fs->zfs) != want) {
            free(seen);
            snprintf(err, errn, "%s is damaged or incomplete (its directory is cut short or loops) - copy it from the CD again", path);
            free(buf);
            goto fail;
        }
        for (uint32_t i = 0; i < perdir && (uint32_t)fs->n < total; i++) {
            const uint8_t *e = buf + 4 + i * 36;
            char name[17];
            memcpy(name, e, 16);
            name[16] = 0;
            if (name[0] && (unsigned long long)rd32(e + 16) + rd32(e + 24) > (unsigned long long)flen) {
                snprintf(err, errn, "%s is damaged or incomplete (%s lies past its end) - copy it from the CD again", path, name);
                free(seen);
                free(buf);
                goto fail;
            }
            if (name[0] && add(fs, name, rd32(e + 16), rd32(e + 24), 0)) { free(seen); free(buf); goto fail; }
        }
        dir = rd32(buf);
    }
    free(seen);
    free(buf);
    if ((uint32_t)fs->n != total) {
        snprintf(err, errn, "%s: directory lists %d of %u files", path, fs->n, (unsigned)total);
        goto fail;
    }
    /* PAK members, through each PIX index */
    int nz = fs->n;
    fs->sorted = malloc((size_t)nz * sizeof *fs->sorted + 1);
    if (!fs->sorted) goto fail;
    resort(fs);
    for (int i = 0; i < nz; i++) {
        size_t l = strlen(fs->ent[i].name);
        if (l < 5 || strcmp(fs->ent[i].name + l - 4, ".pix")) continue;
        char pak[20];
        memcpy(pak, fs->ent[i].name, l + 1);
        memcpy(pak + l - 4, ".pak", 4);
        int pi = lookup(fs, pak);
        if (pi < 0) continue;
        uint32_t pak_off = fs->ent[pi].off, pak_size = fs->ent[pi].size;
        char *txt = (char *)read_at(fs->zfs, fs->ent[i].off, fs->ent[i].size);
        if (!txt) goto fail;
        char *p = txt;
        long count = strtol(p, &p, 10);
        for (long k = 0; k < count; k++) {
            char name[64];
            unsigned long off, size;
            int used = 0;
            if (sscanf(p, " %63s %lu %lu%n", name, &off, &size, &used) != 3) break;
            p += used;
            if (off + size > pak_size || strlen(name) > 16) continue;
            if (add(fs, name, pak_off + (uint32_t)off, (uint32_t)size, 1)) { free(txt); goto fail; }
        }
        free(txt);
    }
    int *s = realloc(fs->sorted, (size_t)fs->n * sizeof *s + 1);
    if (!s) goto fail;
    fs->sorted = s;
    resort(fs);
    return fs;
fail:
    if (!err[0]) snprintf(err, errn, "out of memory or read error opening %s", path);
    i76fs_close(fs);
    return NULL;
}

void i76fs_close(i76fs *fs)
{
    if (!fs) return;
    if (fs->zfs) fclose(fs->zfs);
    while (fs->mem) { struct memfile *m = fs->mem; fs->mem = m->next; free(m->d); free(m); }
    free(fs->ent);
    free(fs->sorted);
    free(fs);
}

static FILE *open_loose(i76fs *fs, const char *name)
{
    static const char *const sub[] = { "addon", "missions", "cutscene", "smk", NULL };
    char dir[1280], path[1600];
    for (int i = 0; sub[i]; i++)
        if (find_ci(fs->dir, sub[i], dir, sizeof dir) && find_ci(dir, name, path, sizeof path)) {
            FILE *f = fopen(path, "rb");
            if (f) return f;
        }
    if (find_ci(fs->dir, name, path, sizeof path)) return fopen(path, "rb");
    return NULL;
}

/* the files the shell writes into Addon\ (I76SHELL.DLL 0x1001d6a0: addon\vehscn.vcf), kept in memory: found first */
static struct memfile *find_mem(const i76fs *fs, const char *name)
{
    char l[64];
    lower(l, sizeof l, name);
    for (struct memfile *m = fs->mem; m; m = m->next)
        if (!strcmp(m->name, l)) return m;
    return NULL;
}

int i76fs_put(i76fs *fs, const char *name, const uint8_t *d, size_t len)
{
    struct memfile *m = find_mem(fs, name);
    uint8_t *c = malloc(len + 1);
    if (!c) return -1;
    memcpy(c, d, len);
    c[len] = 0;
    if (!m) {
        if (!(m = calloc(1, sizeof *m))) { free(c); return -1; }
        lower(m->name, sizeof m->name, name);
        m->next = fs->mem;
        fs->mem = m;
    }
    free(m->d);
    m->d = c;
    m->len = len;
    return 0;
}

uint8_t *i76fs_read(i76fs *fs, const char *name, size_t *len)
{
    struct memfile *m = find_mem(fs, name);
    if (m) {
        uint8_t *p = malloc(m->len + 1);
        if (p) { memcpy(p, m->d, m->len + 1); if (len) *len = m->len; }
        return p;
    }
    FILE *f = open_loose(fs, name);
    if (f) {
        uint8_t *p = NULL;
        long n;
        if (!fseek(f, 0, SEEK_END) && (n = ftell(f)) >= 0 && !fseek(f, 0, SEEK_SET) && (p = malloc((size_t)n + 1)) != NULL) {
            if (fread(p, 1, (size_t)n, f) == (size_t)n) {
                p[n] = 0;
                if (len) *len = (size_t)n;
            } else {
                free(p);
                p = NULL;
            }
        }
        fclose(f);
        if (p) return p;
    }
    char l[64];
    lower(l, sizeof l, name);
    int i = lookup(fs, l);
    if (i < 0) return NULL;
    if (len) *len = fs->ent[i].size;
    return read_at(fs->zfs, fs->ent[i].off, fs->ent[i].size);
}

int i76fs_exists(i76fs *fs, const char *name)
{
    if (find_mem(fs, name)) return 1;
    char l[64];
    lower(l, sizeof l, name);
    if (lookup(fs, l) >= 0) return 1;
    FILE *f = open_loose(fs, name);
    if (f) fclose(f);
    return f != NULL;
}

int i76fs_count(const i76fs *fs) { return fs->n; }
const char *i76fs_dir(const i76fs *fs) { return fs->dir; }

const char *i76fs_name(const i76fs *fs, int i, size_t *size, int *where)
{
    if (i < 0 || i >= fs->n) return NULL;
    if (size) *size = fs->ent[i].size;
    if (where) *where = fs->ent[i].where;
    return fs->ent[i].name;
}
