/* vsf.c - the T.R.I.P. car's state between missions (vsf.h; docs/DECOMP.md "The car carried between T.R.I.P.
 * missions", the "carry" work) */
#include "vsf.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bwd2.h"
#include "combat.h"
#include "defs.h"
#include "game.h"
#include "special.h"
#include "wreck.h"

static void logf_(game *g, const char *fmt, const char *a, const char *b)
{
    char line[160];
    snprintf(line, sizeof line, fmt, a, b);
    game_log(g, line);
}

/* ---- the game's side: the field salvage list 0x4e9c24 (a node per kind in the order first met, each with its
 * items in order: 0x488a40) ---- */

typedef struct vsf_game {
    uint32_t flags;                 /* 0x5e14e4 */
    int      number;                /* 0x606e20 with 0x606e24 == 2: the T.R.I.P. mission's number, else 0 */
    int      kind[VSF_SALVAGE];     /* 0x488a40's kinds: 0 .wdf, 1 .gdf, 2 eng, 3 sus, 4 bra, 5 spc */
    vsf_item item[VSF_SALVAGE];
    int      n;
    int      order[6], norder;      /* the kinds' nodes in the order they were made */
} vsf_game;

static vsf_game *vg(game *g)
{
    if (!g->vsf) g->vsf = calloc(1, sizeof(vsf_game));
    return g->vsf;
}

void vsf_set_flags(game *g, uint32_t flags) { vsf_game *v = vg(g); if (v) v->flags = flags; }
void vsf_free(game *g) { if (g) { free(g->vsf); g->vsf = NULL; } }

/* 0x484410: a mission "<letter><number>.msn" - 0x606e24 (1 'm', 2 't') and 0x606e20 (the number) */
static int trip_number(const char *mission)
{
    const char *b = mission, *p;
    for (p = mission; *p; p++) if (*p == '/' || *p == '\\' || *p == ':') b = p + 1;
    const char *dot = strchr(b, '.');
    size_t n = dot ? (size_t)(dot - b) : strlen(b);
    if (n != 3 || tolower((unsigned char)b[0]) != 't') return 0;
    int k = atoi(b + 1);
    return k > 0 ? k : 0;
}

/* 0x4ea8f0: per kind {records, how far into the name they are compared, count}; a record {name (strncmp over its
 * length), +0x10 the first mission (+1) it may be found in the T.R.I.P. (mode 2), +0x14 in mode 3, +0x18 1: the
 * kind's lowest - always allowed} */
typedef struct { const char *name; int m2, m3, base; } tier;
static const tier t_wdf[] = { { "a", 1, 1, 1 }, { "b", 3, 1, 0 }, { "c", 7, 3, 0 }, { "d", 11, 5, 0 } };
static const tier t_gdf[] = {
    { "gmlight.gdf", 1, 1, 1 }, { "gmmedium.gdf", 3, 1, 0 }, { "gclight.gdf", 5, 2, 0 }, { "gcmedium.gdf", 7, 3, 0 },
    { "gmheavy.gdf", 9, 4, 0 }, { "gcheavy.gdf", 12, 6, 0 }, { "gchades.gdf", 15, 7, 0 }, { "tmlight.gdf", 7, 3, 1 },
    { "tmmedium.gdf", 7, 3, 0 }, { "tclight.gdf", 14, 7, 0 }, { "tcmedium.gdf", 14, 7, 0 }, { "tmheavy.gdf", 9, 4, 0 },
    { "tcheavy.gdf", 14, 7, 0 }, { "tchades.gdf", 15, 7, 0 }, { "gdumb.gdf", 1, 1, 1 }, { "gsheat.gdf", 5, 2, 0 },
    { "gsradar.gdf", 10, 5, 0 }, { "gscherub.gdf", 14, 7, 0 }, { "tdumb.gdf", 9, 4, 1 }, { "tsheat.gdf", 9, 4, 0 },
    { "tsradar.gdf", 10, 5, 0 }, { "tscherub.gdf", 14, 7, 0 }, { "gflight.gdf", 2, 1, 1 }, { "gfmedium.gdf", 4, 2, 0 },
    { "gfheavy.gdf", 8, 4, 0 }, { "gfpyro.gdf", 12, 6, 0 }, { "tflight.gdf", 14, 7, 1 }, { "tfmedium.gdf", 14, 7, 0 },
    { "tfheavy.gdf", 14, 7, 0 }, { "tfpyro.gdf", 14, 7, 0 }, { "ggrenade.gdf", 2, 1, 1 }, { "gwhiteph.gdf", 6, 3, 0 },
    { "gcluster.gdf", 10, 5, 0 }, { "gezkill.gdf", 13, 6, 0 }, { "goilslck.gdf", 1, 1, 1 }, { "gblox.gdf", 4, 2, 0 },
    { "glandmin.gdf", 9, 4, 0 }, { "gfirdrop.gdf", 13, 6, 0 }, { "gceracer.gdf", 16, 7, 0 } };
static const tier t_eng[] = { { "01", 1, 1, 1 }, { "02", 5, 2, 0 }, { "03", 9, 4, 0 }, { "04", 13, 6, 0 } };
static const tier t_sus[] = { { "01", 1, 1, 1 }, { "02", 4, 2, 0 }, { "03", 8, 4, 0 }, { "04", 12, 6, 0 } };
static const tier t_bra[] = { { "01", 1, 1, 1 }, { "02", 2, 1, 0 }, { "03", 6, 3, 0 }, { "04", 10, 5, 0 } };
static const tier t_spc[] = { { "05", 1, 1, 1 }, { "02", 3, 1, 0 }, { "04", 5, 2, 0 }, { "07", 6, 3, 0 }, { "01", 7, 3, 0 },
                              { "06", 8, 4, 0 }, { "09", 10, 5, 0 }, { "03", 11, 5, 0 }, { "08", 13, 6, 0 } };
static const struct { const tier *t; int off, n; } tiers[6] = {
    { t_wdf, 7, 4 }, { t_gdf, 0, 39 }, { t_eng, 3, 4 }, { t_sus, 3, 4 }, { t_bra, 3, 4 }, { t_spc, 3, 9 } };

/* 0x489120(name, kind, number, mode): the first record the name matches; walking back from it to the kind's lowest,
 * the first one allowed by now (number <= its first mission is not; mode 2 / 3 compare +0x10 / +0x14) replaces the
 * name; a name no record matches is refused (0) */
static int allowed(char *name, size_t cap, int kind, int number, int mode)
{
    const tier *t = tiers[kind].t;
    int off = tiers[kind].off, ok = 0;
    if (strlen(name) < (size_t)off) return 0;
    for (int i = 0; i < tiers[kind].n && !ok; i++) {
        if (strncmp(name + off, t[i].name, strlen(t[i].name))) continue;
        int j = i;
        for (; j >= 0 && t[j].base != 1; j--)
            if ((mode == 2 && t[j].m2 <= number) || (mode == 3 && t[j].m3 <= number)) { ok = 1; break; }
        if (!ok) { if (j < 0) j = 0; ok = t[j].base; }   /* 0x4891df: the record it stopped at (its +0x18) */
        if (!ok || j == i) continue;
        size_t l = strlen(t[j].name);
        if (off) { if ((size_t)off + l < cap) memcpy(name + off, t[j].name, l); }   /* strncpy over the code */
        else snprintf(name, cap, "%s", t[j].name);
    }
    return ok;
}

/* 0x488a40(name, condition, kind): onto the salvage list - by the name's extension (.wdf, .gdf) or its first three
 * letters (eng, sus, bra, spc); a wheel's name starts "wauto_0" (0x488b98); 0x489120 may refuse or lower it */
static int salvage_add(game *g, const char *name, int cond, int kind)
{
    vsf_game *v = vg(g);
    if (!v || (v->flags & 2)) return 0;
    const char *dot = strrchr(name, '.');
    int k;
    if (dot && !strcmp(dot, ".wdf")) k = 0;
    else if (dot && !strcmp(dot, ".gdf")) k = 1;
    else if (dot && dot[1]) { logf_(g, "Unknown Salvage type %s found%s", name, ""); return 0; }
    else if (!strncmp(name, "eng", 3)) k = 2;
    else if (!strncmp(name, "sus", 3)) k = 3;
    else if (!strncmp(name, "bra", 3)) k = 4;
    else if (!strncmp(name, "spc", 3)) k = 5;
    else { logf_(g, "Unknown Salvage type %s found%s", name, ""); return 0; }
    char buf[64];
    snprintf(buf, sizeof buf, "%s", name);
    if (k == 0 && strlen(buf) >= 7) memcpy(buf, "wauto_0", 7);
    int number = v->number;
    if (!allowed(buf, sizeof buf, k, number + 1, number ? 2 : 0)) return 1;
    if (v->n >= VSF_SALVAGE) return 0;
    int seen = 0;
    for (int i = 0; i < v->norder; i++) seen |= v->order[i] == k;
    if (!seen) v->order[v->norder++] = k;
    v->kind[v->n] = k;
    snprintf(v->item[v->n].name, sizeof v->item[v->n].name, "%.16s", buf);
    v->item[v->n].cond = cond;
    v->item[v->n].kind = kind;
    v->n++;
    return 1;
}

/* the name a .VCF's file field gives (0x492c50: its 8 characters, then the extension) */
static void base_name(char *out, size_t n, const char *file, const char *ext)
{
    const char *dot = strchr(file, '.');
    size_t l = dot ? (size_t)(dot - file) : strlen(file);
    if (l > 8) l = 8;
    snprintf(out, n, "%.*s%s", (int)l, file, ext);
}

/* 0x4883f0(vehicle, out): the car's 96 records (0x60 bytes: +0x40 the value, +0x44 the second, +0x50 a weapon's
 * mount, +0x58 the 8-character name) - here only what 0x4878b0 / 0x488950 read: 0 - 5 the wheels (0x42fd90's hit
 * points, the .WDF's name), 7 the engine ("eng%02d" of its row + 1), 8 the suspension ("sus"), 9 the brakes ("bra"),
 * 10 - 16 the weapons (0x4551d0: W+0xc, W+0x18, the mount, the .GDF's name), 0x11 - 0x13 the add-ons (1 when there
 * is one; "spc%02d" of its kind), 0x40 - 0x5f armour and chassis from +0x138 / +0x148. The player's car (0x42e620)
 * has its components divided by 4 and its armour by 2 (ftol truncates) */
typedef struct { int val, val2, mount; char name[16]; } vrec;
static int dump_car(game *g, int ent, vrec r[96])
{
    memset(r, 0, sizeof(vrec) * 96);
    for (int i = 0; i < 96; i++) strcpy(r[i].name, "null");   /* 0x488442 */
    const int player = ent == g->player;
    const float div = player ? 4.0f : 1.0f, adiv = player ? 2.0f : 1.0f;
    char file[24];
    size_t len = 0;
    snprintf(file, sizeof file, "%s.vcf", g->ent[ent].def->name);
    uint8_t *d = i76fs_read(g->fs, file, &len);
    vcf_def vcf;
    int have = d && !vcf_load(d, len, &vcf);
    free(d);
    int armour[4], chassis[4];
    if (!combat_vehicle(g, ent, armour, chassis)) {
        /* records 0x40 .. 0x4f: +0x138 (armour, chassis, then their starting values), 0x50 .. 0x5f from +0x148 */
        for (int k = 0; k < 4; k++) {
            r[0x40 + k].val = (int)((float)armour[k] / adiv);
            r[0x44 + k].val = (int)((float)chassis[k] / adiv);
            r[0x50 + k].val = (int)((float)chassis[k] / adiv);
        }
    }
    int hp[10], hp_max[10];
    if (wreck_components(g, ent, hp, hp_max) > 0) {
        for (int s = 0; s < 6; s++) {
            if (hp[s] < 0) continue;   /* no wheel entity: the record stays as made */
            r[s].val = (int)((float)hp[s] / div);
            if (have) base_name(r[s].name, sizeof r[s].name, vcf.wdf[s / 2], "");
        }
        static const char *const pre[3] = { "eng", "sus", "bra" };
        for (int s = 7; s < 10; s++) {
            r[s].val = hp[s] < 0 ? 300 : (int)((float)hp[s] / div);   /* 0x42f480: 300 / 300 without one */
            if (have) snprintf(r[s].name, sizeof r[s].name, "%s%02u", pre[s - 7],
                               (s == 7 ? vcf.engine : s == 8 ? vcf.suspension : vcf.brakes) + 1u);
        }
    }
    for (int k = 0; have && k < vcf.nweapon && k < 7; k++) {
        int whp = 0, wmax = 0, mount = 0, a, b, fam;
        float dot;
        char names[16][17];
        int ammo[16];
        int nw = combat_weapons(g, ent, names, ammo, 16);
        if (k >= nw || !combat_weapon_hp(g, ent, k, &whp, &wmax) || combat_weapon_place(g, ent, k, &mount, &a, &b, &fam, &dot)) continue;
        r[10 + k].val = whp;
        r[10 + k].val2 = ammo[k];
        r[10 + k].mount = mount;
        base_name(r[10 + k].name, sizeof r[10 + k].name, vcf.weapon[k].gdf, "");
    }
    const special_set *sp = special_peek(g, ent);
    for (int k = 0; k < 3; k++) {
        int present = sp && k < sp->n;
        r[0x11 + k].val = (int)((float)present / div);
        if (present) snprintf(r[0x11 + k].name, sizeof r[0x11 + k].name, "spc%02d", sp->cls[k]);
    }
    return have;
}

void vsf_car_died(game *g, int ent)
{
    vsf_game *v = vg(g);
    if (!v || (v->flags & 2) || ent < 0 || ent >= g->nent || ent == g->player || !g->ent[ent].has_car) return;
    vrec r[96];
    dump_car(g, ent, r);
    /* 0x488950: records 0 .. 0x12 with a value above 0 and a name, each with its extension (the table 0x488a2c:
     * wheels .wdf, weapons .gdf, the rest none), condition its value, kind 0 */
    for (int i = 0; i <= 0x12; i++) {
        if (!strcmp(r[i].name, "null") || r[i].val <= 0) continue;
        char name[24];
        snprintf(name, sizeof name, "%s%s", r[i].name, i < 6 ? ".wdf" : i >= 10 && i < 17 ? ".gdf" : "");
        if (!salvage_add(g, name, r[i].val, 0)) break;
    }
}

int vsf_mission_won(game *g, const char *mission)
{
    vsf_game *v = vg(g);
    if (!v || g->player < 0) return 0;
    int number = trip_number(mission);
    const char *b = mission, *p;
    for (p = mission; *p; p++) if (*p == '/' || *p == '\\' || *p == ':') b = p + 1;
    if (!number || !strncmp(b, "t04", 3)) return 0;    /* 0x4025ba: 0x496140(.., "t04", 3) */
    int t12 = !strncmp(b, "t12", 3);                   /* 0x58dc84 */
    /* 0x488e60: "<mission>.fsi", a line at a time (0x453a70, 255 bytes): '#' lines left out, the rest cut at the
     * first space (0x496df0(c, 8)) and added with condition -1 and kind 1 */
    if (!(v->flags & 2)) {
        char fsi[64];
        const char *dot = strchr(b, '.');
        snprintf(fsi, sizeof fsi, "%.*s.fsi", (int)(dot ? dot - b : (long)strlen(b)), b);
        size_t len = 0;
        uint8_t *d = i76fs_read(g->fs, fsi, &len);
        for (size_t i = 0; d && i < len;) {
            char line[256];
            size_t k = 0;
            while (i < len && d[i] != '\n' && k + 1 < sizeof line) line[k++] = (char)d[i++];
            while (i < len && d[i] != '\n') i++;
            i++;
            line[k] = 0;
            if (line[0] == '#') continue;
            for (k = 0; line[k]; k++) if (isspace((unsigned char)line[k])) { line[k] = 0; break; }
            if (line[0]) salvage_add(g, line, -1, 1);
        }
        free(d);
    }
    /* 0x4878b0("addon", "vehscn.vsf") */
    vrec r[96];
    dump_car(g, g->player, r);
    vsf_state s;
    memset(&s, 0, sizeof s);
    snprintf(s.car, sizeof s.car, "vehscn.vcf");      /* the file's own name, ".vcf" (0x4a8100) */
    for (int k = 0; k < 6; k++) s.wheel[k] = r[k].val;
    s.engine = r[7].val;
    s.suspension = r[8].val;
    s.brakes = r[9].val;
    for (int k = 0; k < 3; k++) s.spec[k] = (uint8_t)r[0x11 + k].val;
    /* records 0x40 and 0x50 both go to +0x0d (0x487b11 / 0x487b1b: esi and edi start at the same place), the later
     * one stays; +0x11 .. +0x2c are left 0 */
    s.armour[0] = r[0x40].val;
    s.armour[0] = r[0x50].val;
    for (int k = 10; k <= 16; k++)
        if (strcmp(r[k].name, "null") && s.nweap < VSF_WEAPONS) {
            s.weap[s.nweap].mount = r[k].mount;   /* {+0x50, +0x40, +0x44} */
            s.weap[s.nweap].cond = r[k].val;
            s.weap[s.nweap].ammo = r[k].val2;
            s.nweap++;
        }
    for (int o = 0; o < v->norder; o++)
        for (int i = 0; i < v->n && s.nsalv < VSF_SALVAGE; i++)
            if (v->kind[i] == v->order[o]) s.salv[s.nsalv++] = v->item[i];
    size_t len = 0;
    uint8_t *f = vsf_build(&s, 0, t12, &len);
    int ok = f && !i76fs_put(g->fs, "vehscn.vsf", f, len);
    free(f);
    return ok;
}

void vsf_load(game *g, const char *mission)
{
    vsf_game *v = vg(g);
    if (!v) return;
    v->number = trip_number(mission);
    if (g->player < 0 || !v->number) return;   /* 0x485123: 0x606e24 == 2 */
    char file[24];
    snprintf(file, sizeof file, "%s.vsf", g->ent[g->player].def->name);
    size_t len = 0;
    uint8_t *d = i76fs_read(g->fs, file, &len);
    vsf_state s;
    if (!d || !len || vsf_parse(d, len, &s)) { free(d); return; }
    free(d);
    int ent = g->player;
    /* 0x487570: a VCST of another car only prints 0x4eaa9c; the engine (+0x3c4's record +0), the suspension
     * (+0x3c8, +0) and the brakes (+0x3cc, +4) take the conditions - their hit points only, before 0x4294e0 makes
     * the player's four times as many (wreck.c already has: so x 4 here) */
    char nm[16];
    base_name(nm, sizeof nm, s.car, "");
    if (strncmp(nm, g->ent[ent].def->name, 8)) logf_(g, "vsf: %s is for another car%s", s.car, "");
    const int f = 4;
    wreck_component_set(g, ent, 7, s.engine * f);
    wreck_component_set(g, ent, 8, s.suspension * f);
    wreck_component_set(g, ent, 9, s.brakes * f);
    for (int k = 0; k < 6; k++) wreck_component_set(g, ent, k, s.wheel[k] * f);   /* 0x487730: fitted ones */
    for (int k = 0; k < s.nweap; k++)                                             /* 0x487810 -> 0x4552a0 */
        combat_weapon_set(g, ent, s.weap[k].mount, s.weap[k].cond, s.weap[k].ammo);
    char line[160];
    snprintf(line, sizeof line, "vsf: %s - engine %d, suspension %d, brakes %d, wheels %d %d %d %d %d %d, %d weapons", file,
             (int)s.engine, (int)s.suspension, (int)s.brakes, (int)s.wheel[0], (int)s.wheel[1], (int)s.wheel[2],
             (int)s.wheel[3], (int)s.wheel[4], (int)s.wheel[5], s.nweap);
    game_log(g, line);
}
