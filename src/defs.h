/*
 * defs.h - Interstate '76 object definitions (BWD2 files, bwd2.h): structures (.SDF), vehicles (.VCF -> .VDF + .VTF
 * + .WDF) and their part tables.
 *
 * A part record (I76.EXE 0x493ed0 walks them; 120 bytes in SDF, 100 in VDF / WDF):
 *   char name[8]         the model, <name>.GEO ("NULL": no model)
 *   float right[3], up[3], forward[3], position[3]    relative to the parent
 *   char parent[8]       another part of the same group, or "WORLD" (the object itself)
 *   +64 36 bytes (SDF 56) not decoded; u32 at +92 is the part's class (SDF: 81 = attached to the object's root chain)
 *   SDF only (0x494790 copies them to the part's entity): +64 float centre[3] (entity +0x84), +76 float radius
 *       (+0x90), +80 float half extents[3] (the box +0x94: centre - half .. centre + half), +96 u32 flags (+0x10:
 *       bits 12..15 the collision kind, 0x2000 box, 0x3000 faces, 0x4000 / 0x5000 pole; bit 0 left out of the bounds)
 *
 * SGEO: u32 parts, then 6 groups of that many records - detail level 0..2, each intact then destroyed
 *       (I76.EXE 0x494560: groups (3, 2)). e.g. AA1_RMP1, AA1ARMP1, AA2_RMP1 ...
 * VGEO: u32 parts, then 28 groups - 7 variants x 4 (I76.EXE 0x485b80: groups (7, 4)); group 0 is the intact car at
 *       full detail, groups 4, 8, 12 the lower detail levels, 16 an alternative set (e.g. with weapon mounts).
 * WGEO: u32 parts, then 16 groups (right wheel: 4 detail levels x intact / destroyed, then the same for left).
 * WLOC: 6 wheel positions, each u32 (1 = fitted; other values leave the rest as leftovers), float right[3], up[3],
 *       forward[3], position[3], u32 (56 bytes). Slots 0, 1 are the front pair (right, left), 4, 5 the rear.
 *
 * VCFC (129 bytes; I76.EXE 0x4852a0): char name[16], vdf[13], vtf[13], u32 engine, u32 suspension, u32 brakes (rows
 *       of COMPNENT.CDF's tables, from 0; 0x488110 takes them in that order), wdf[3][13] (front, middle, rear;
 *       "null" = none), then armour and chassis strength values (not decoded).
 * VDFC (64 bytes; 0x4856b0): char name[20], u32, u32, 5 x float at +0x1c (the detail ranges, copied to the loader's
 *       context +0x3c and by 0x423d30 to the world list's +0x1c; SDFC has them at +0x14), float mass at +48
 *       (stored at the vehicle record's +0xa4, where 0x487e50 adds each fitted component's weight), float +52,
 *       float +56, u32 +60.
 * COMPNENT.CDF (0x487e50): three sections, each a name table (u32 count, count x char[16]... padded to 64 rows) and
 *       one record per row: ENGN u32 ?, float power (104,440 .. 290,940 - watts: 140 to 390 hp), float weight;
 *       BRAK u32 ?, float strength (1.0 .. 2.0), float weight; SUSP u32 ?, float stiffness (1.0 .. 2.0), float
 *       percentage (stored as (100 - x) / 100), float weight.
 * VTFC: char vdf[13], paint[16], then 78 x char[13] paint-slot tables (.TMT) and 13 x char[13] .MAP names. Slots, as
 *       I76.EXE 0x487060 assigns them: for V = 1, 3, 5 (26 slots each): "V<n> FT xx", "V<n> MD xx", "V<n> BK xx",
 *       "V<n> TP xx" with xx = FT BK RT LF TP UN (6 each), then "V<n> FB FT" and "V<n> BB BK". A GEO face names its
 *       slot ("v1 ft tp"); vtf_resolve returns the texture to load.
 */
#ifndef I76_DEFS_H
#define I76_DEFS_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char     name[9], parent[9];
    float    right[3], up[3], fwd[3], pos[3];
    uint32_t cls;
    float    centre[3], radius, half[3];   /* SDF records only (0 in the others) */
    uint32_t flags;        /* +96: the entity flags (0xf000: the collision kind - 0x1000 none, 0x2000 a box ...) */
    uint32_t hp;           /* +100, SDF only: the part's hit points (I76.EXE 0x494790 -> 0x430e20 for classes 2, 3, 4,
                            * 11, 12; 0 in 100-byte records) */
} def_part;

typedef struct {
    int       nparts, ngroups;
    def_part *part;        /* [group * nparts + i] */
} def_parts;

typedef struct {
    char      name[17];
    uint32_t  cls;
    char      xdf[14];     /* the explosion / debris definition */
    def_parts geo;         /* 6 groups */
    float     lod[5];      /* detail: SDFC +0x14, the detail ranges (I76.EXE 0x4944e0; scene.c picks a detail level by them) */
} sdf_def;

typedef struct { int used; float right[3], up[3], fwd[3], pos[3]; } def_loc;   /* used: the record's first u32 is 1 */
typedef struct {
    char      name[21];
    float     mass;        /* the bare vehicle; components add theirs */
    float     drag;        /* VDFC +56 */
    uint32_t  kind;        /* VDFC +24: the vehicle kind, 0x4856b0 -> vehicle +0x47c (1 cars ... 5 trucks, 6 tank, 7 helicopters,
                            * 8 turrets, 9 Armadillo); picks the horn (0x476380) and, for 5 - 7, the engine sound (0x476310) */
    def_parts geo;         /* 28 groups */
    float     lod[5];      /* detail: VDFC +0x1c, the detail ranges (0x4856b0) */
    def_loc   wheel[6];
    int       nwheel;
    int       has_colp;
    float     colp[12];    /* COLP: the body's outline - four lengths (nose .. tail), four widths, four heights */
    /* HLOC (80 bytes each, at most 7; 0x486250 / 0x4862e0 into the vehicle record's hardpoints at +0x378, 0xfc
     * each): char part[16], u32 mount (+0xb0: what a VCF's WEPN names), u32 ? (+0xb4), u32 type (+0xb8: 1 .. 5,
     * picks the GDF's GPOF record), float right[3], up[3], fwd[3], pos[3] (+0xbc), u32 (+0x4c, second pass) */
    int       nhard;
    struct { char part[17]; uint32_t mount, w1, type, w4c; float right[3], up[3], fwd[3], pos[3]; } hard[7];
} vdf_def;

typedef struct {
    char name[17], vdf[14], vtf[14], wdf[3][14];
    uint32_t engine, suspension, brakes;   /* rows of the component tables */
    int  nweapon;
    struct { uint32_t mount; char gdf[14]; } weapon[16];   /* WEPN (17 bytes; 0x4863d0 / 0x4869b0): u32 mount, char gdf[13] */
    /* VCFC +0x5d (0x4852a0): u32 armour[4], chassis[4] - one per side, front, left, right, back (0x429eb0's
     * numbering); u32 +0x7d (into the loader's context, 0x485400) */
    uint32_t armour[4], chassis[4];
} vcf_def;

typedef struct {
    char vdf[14], paint[17];
    char slot[78][14];
    char map[13][14];
} vtf_def;

typedef struct {
    char      name[21];
    def_parts geo;         /* 16 groups */
} wdf_def;

typedef struct { char name[17]; uint32_t w0; float value, percent, weight; } cdf_part;
typedef struct { cdf_part engine[8], brakes[8], suspension[8]; int nengine, nbrakes, nsuspension; } cdf_def;
int  cdf_load(const uint8_t *d, size_t len, cdf_def *out);

/* each: 0 on success, -1 if the file does not have the expected chunks. *_free releases the part tables */
int  sdf_load(const uint8_t *d, size_t len, sdf_def *out);
void sdf_free(sdf_def *s);
int  vdf_load(const uint8_t *d, size_t len, vdf_def *out);
void vdf_free(vdf_def *v);
int  vcf_load(const uint8_t *d, size_t len, vcf_def *out);
int  vtf_load(const uint8_t *d, size_t len, vtf_def *out);

/* GDF, a weapon (I76.EXE's two-pass table at 0x4e9f38; handlers 0x486ac0, 0x486b30, 0x486db0, 0x486f80, 0x486fb0).
 * GDFC (128 bytes; copied whole into the loader's context by 0x486ac0, then field by field by the VCF's WEPN
 * handler 0x4863d0 into the weapon-type table at 0x56f730 (0x454e20, 0x88 bytes a type) and the weapon table at
 * 0x55f9c0 (0x457160, 0x50 bytes a weapon); "T+x" below is the type table, "W+x" the weapon table):
 *   +0x00 char name[16]          T+0x00
 *   +0x10 u32  family            T+0x54 (1 hand gun, 2 guns and cannons, 3 mortars, 4 rockets, 5 flame, 6 droppers)
 *   +0x14 u32  index             T+0x50; 10 and up: a turret (0x4863d0 then takes GPOF record 3, index - 10)
 *   +0x18 5 x float              not traced (the same layout as SDFC +0x14, which 0x423d30 keeps for the radar)
 *   +0x2c u32  damage per shot   T+0x58 -> the shot (0x458710) -> the projectile's +0x44 -> 0x45ced0
 *   +0x30 u32  ?                 T+0x5c, W+0xc (0x455560 divides one by the other; probably the weapon's hit points)
 *   +0x34 float, +0x38 char[12], +0x44 u16   not traced
 *   +0x46 float life (s)         T+0x60 -> the projectile's +4 / +8, counted down (0x458f40; 0 means 5)
 *   +0x4a float reload (s)       T+0x64: the wait after a burst (0x458340)
 *   +0x4e float rate             T+0x68: shots a second within a burst (0x458340: the gap is 1 / rate)
 *   +0x52 u32  burst             T+0x70: shots per pull of the trigger
 *   +0x56 float speed            T+0x6c: the projectile's speed along its own forward axis (0x458f40)
 *   +0x5a u32  kind              T+0x78: which projectile update runs (0x459b50) and how shots are batched
 *   +0x5e u32  rounds            W+0x18: the ammunition (0x457160)
 *   +0x62 float                  T+0x7c, not traced
 *   +0x66 char muzzle[13]        the muzzle flash .XDF (0x4863d0 -> 0x493210)
 *   +0x73 char sound[13]         the firing sound, W+0x2c (played by 0x458710)
 * GPOF (192 bytes): 4 records of float right[3], up[3], fwd[3], pos[3] - the gun on a hardpoint of type 1, 2, 3, 5
 *       (type 4: no offset; 0x486b30).
 * ORDF (133 bytes; 0x486f80, then 0x4863d0 -> 0x458c50 into the projectile-type table at 0x5e1a40, 0xc8 bytes):
 *   +0 u32 kind (= GDFC's), +4 float (+0x34; not traced), +8 float (+0x38; 4 for mortars, 1 droppers, 0 guns:
 *   not traced), +0xc u32 damage types (+0x60: the bits 0x45ced0 shares the damage over), then names (.XDF, .WAV)
 * GGEO / OGEO: part tables of 100-byte records (the gun's models; OGEO: u32 count, records).
 */
typedef struct {
    char     name[17];
    uint32_t family, index, damage, hp, burst, kind, rounds;
    float    life, reload, rate, speed, t7c;
    char     muzzle[14], sound[14];
    int      ngpof;
    float    gpof[4][12];
    uint32_t ord_kind, ord_damage_types;
    float    ord_4, ord_8;
    char     ord_name[9][14];   /* ORDF +0x10: 9 x char[13] (proj.c: 0x4863d0 / 0x458c50 -> the hit effects of 0x45c950) */
} gdf_def;
int  gdf_load(const uint8_t *d, size_t len, gdf_def *out);
int  wdf_load(const uint8_t *d, size_t len, wdf_def *out);
void wdf_free(wdf_def *w);
/* a face's texture on a painted vehicle: the VTF's table for a "v<n> xx yy" slot name, else the name itself */
const char *vtf_resolve(const vtf_def *vtf, const char *face_texture);
#endif
