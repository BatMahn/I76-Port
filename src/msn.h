/*
 * msn.h - Interstate '76 missions (MISSIONS folder, .MSN files; BWD2 - bwd2.h) and their terrain (.TER).
 *
 * I76.EXE 0x484410 opens "<name>.msn" (t## = the T.R.I.P. story, s## = scenarios, a01 = training, m## = multiplayer melee maps) and
 * dispatches the top-level containers through the table at 0x4e9750:
 *
 * WDEF: WREV u32, WRLD (I76.EXE 0x492fd0; 318 bytes):
 *     +0   u32 ?            +4  char intro[13], +17 outro[13]   the Smacker cutscenes around the mission
 *     +30  char palette[13] (.ACT)   +43 lum[13] (.LUM)   +56 tbl[13] (.TBL)
 *     +69  char notepad[13] (.NPT objectives text)        +82 sky[13] (.MAP)
 *     +95  char backdrop[13] (.SDF; 0x494a30 places it at the world origin - ngscrng1 is "scrounge", 16 small
 *          quads, not a scenery ring)                     +108 surface[13] (.MAP, the ground texture)
 *     +121 char overview[13] (.MAP, the map screen)       +134 u32 hour of the day (0x43a0d0)
 *     +138 the surface table (0x4931e0 copies it to 0x5e3020): 8 x { float friction, float rolling resistance,
 *          float roughness, float ?, i32 damage per second } - one row per terrain surface type
 *     +298 u32, stored as a float (0x4a8470); 600 in most missions: the camera's far distance when the "far view"
 *          option is on (0x403360; 150 when it is off)
 * TDEF: TREV u32, ZMAP (0x494c10): u8 zones, u8 map[80][80] - the zone at each cell, 0xff = none;
 *       ZONE (0x494c80): u8 ?, char ter[13] - the terrain file: zones x 128 x 128 u16, 32,768 bytes per zone.
 * RDEF: RREV u32, RSEG (0x492d20) per road: u32 type, u32 points, points x { float left[3], right[3] }.
 * ODEF: OREV u32, OBJ (0x494170; 100 bytes) per object: char name[8] (bit 7 of each character is an instance marker), float right[3], up[3], forward[3],
 *       position[3], 36 bytes ?, u32 class, u16 flags (0x10: the player's vehicle), u16 team. Class 1, 8, 9: a vehicle, <name>.VCF ("spawn" / "regen"
 *       are the multiplayer start and repair points); 2, 3, 4, 7, 10, 11, 12, 80, 82, 83: a structure, <name>.SDF.
 * LDEF: LREV u32 (empty in every retail mission)
 * ADEF: AREV u32, FSM (0x408400 -> 0x40bc60) the mission script, as u32 words:
 *     actions: count, count x char[40]            the script's action names ("behave", "attack", "camObjObj" ...)
 *     entities: count, count x { char[40] label, char object[8] }   (0x40bae0) - the script's name for a mission object
 *     sound clips: count, count x char[40]
 *     paths: count, count x { char[40] name, u32 points, points x float[3] }   (0x40b810)
 *     machines: count, count x { u32 start, u32 arguments, u32 argument[40] }   (0x40b9d0)
 *     constants: count, count x u32
 *     code: count, count x { u32 opcode, i32 operand }
 *   Validated: every retail mission's FSM parses to its last byte.
 *
 * Terrain words (0x491f00, 0x491bf0, 0x48e380): the low 12 bits are the height in units of 0.1; the top 3 bits are
 * the surface type (a row of WRLD's surface table). A cell is 5 world units (0x494ce0 passes 5.0 to 0x48e820, which
 * stores its reciprocal at 0x5e30c4). msn_height is 0x491f00: bilinear over the cell. msn_normal is 0x491bf0: the
 * cell is split along its diagonal, one normal per half - but the original picks the half by comparing the world
 * coordinates less the cell indices, which on the retail maps always picks the same one (see msn.c). msn_surface is 0x48e380: the type at
 * the nearest cell corner.
 */
#ifndef I76_MSN_H
#define I76_MSN_H
#include <stddef.h>
#include <stdint.h>

#include "i76fs.h"

#define MSN_ZMAP        80
#define MSN_ZONE_CELLS  128
#define MSN_CELL_SIZE   5.0f
#define MSN_ZONE_SIZE   (MSN_ZONE_CELLS * MSN_CELL_SIZE)
#define MSN_HEIGHT_UNIT 0.1f

typedef struct { float friction, rolling, roughness, f3; int32_t damage; } msn_surface_row;

typedef struct {
    char     name[9];      /* the definition: <name>.vcf / <name>.sdf */
    uint8_t  raw[8];       /* the name as stored, instance bits included: what the script's entity table names */
    unsigned instance;     /* the name's high bits (bwd2_objname): tells same-named objects apart */
    float    right[3], up[3], fwd[3], pos[3];
    uint32_t cls;
    uint16_t flags;        /* +96: bit 4 (0x10) = the player's vehicle (I76.EXE 0x42e620 tests it on the entity) */
    uint16_t team;         /* +98: 1 on the player's cars, 2 on opponents, 0 on bystanders in the retail missions */
} msn_object;

typedef struct {
    uint32_t type;
    int      npoints;
    float   *pts;          /* npoints x (left xyz, right xyz) */
} msn_road;

typedef struct { char name[41]; char id[9]; /* raw: instance bits included */ } fsm_entity;
typedef struct { char name[41]; int npoints; float *pts; } fsm_path;
typedef struct { uint32_t start, nargs, arg[40]; } fsm_machine;
typedef struct { uint32_t op; int32_t arg; } fsm_ins;
typedef struct {
    int naction, nentity, nsound, npath, nmachine, nconst, ncode;
    char (*action)[41];
    fsm_entity *entity;
    char (*sound)[41];
    fsm_path *path;
    fsm_machine *machine;
    uint32_t *constant;
    fsm_ins *code;
} msn_fsm;

typedef struct {
    char name[16];
    char intro[14], outro[14], palette[14], lum[14], tbl[14], notepad[14], sky[14], backdrop[14], surface[14],
         overview[14], terfile[14];
    uint32_t  wrld0, rev_w, rev_t, rev_r, rev_o, rev_a;
    uint32_t  hour;        /* WRLD +134: the time of day, 0 .. 23 (0x43a0d0 picks the sun or moon from it) */
    uint32_t  view;        /* WRLD +298: the far view distance (0x4931c8 stores it as a float at 0x4a8470) */
    msn_surface_row surface_row[8];
    int       nzone;
    uint8_t   zmap[MSN_ZMAP][MSN_ZMAP];   /* [z][x] */
    uint16_t *ter;                         /* nzone x 128 x 128, NULL if the .TER is missing */
    int       nroad;
    msn_road *road;
    int       nobject;
    msn_object *object;
    msn_fsm   fsm;
} msn_mission;

/* name: "m01", "m01.msn" ... NULL on failure with the reason in err */
msn_mission *msn_load(i76fs *fs, const char *name, char *err, size_t errn);
void msn_free(msn_mission *m);
/* the ground's height at a world position (bilinear inside a cell); 0 outside the zones */
float msn_height(const msn_mission *m, float x, float z);
/* the ground's normal and surface type at a world position, as the original computes them */
void msn_normal(const msn_mission *m, float x, float z, float n[3]);
int msn_surface(const msn_mission *m, float x, float z);
/* the cell's "no way through" bit, which the drivers' route search reads (0x48e280) */
int msn_blocked(const msn_mission *m, float x, float z);
/* one cell corner's raw u16 (zone-relative), 0 outside */
uint16_t msn_cell(const msn_mission *m, int cx, int cz);
int msn_is_vehicle(uint32_t cls);
int msn_is_structure(uint32_t cls);
#endif
