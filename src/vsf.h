/*
 * vsf.h - the T.R.I.P. car's state between missions, "addon\vehscn.vsf", rebuilt from I76.EXE (the "carry" work;
 * docs/DECOMP.md "The car carried between T.R.I.P. missions").
 *
 * The file is a BWD2 chunk list (I76.EXE 0x4848d0 / 0x484980: "BWD2", "REV", then chunks whose tag 0x484980 writes
 * byte-swapped, so the file has them as below; a chunk's size counts its 8-byte header):
 *   VCST  76 bytes: +0x00 the car file ("vehscn.vcf", 13 bytes), +0x0d armour (4 x i32: front, left, right, back -
 *         the record's +0x138 order), +0x1d chassis (4 x i32), +0x2d velocity (3 floats), +0x39 the car's height
 *         (float), +0x3d engine, +0x41 brakes, +0x45 suspension (i32 conditions), +0x49 three add-on bytes
 *   WLST  24 bytes: the six wheels' conditions (FR, FL, MR, ML, BR, BL: the record's +0x3a8 .. +0x3bc order)
 *   WPST  12 bytes each: {mount, condition, ammunition (-1: as the .VCF has it)}
 *   SALV  24 bytes each: {char name[16], condition (-1: whole), kind (1: from the mission's .FSI)} - field salvage
 *   EXIT  (no payload)
 * I76.EXE writes it after a won T.R.I.P. mission (0x4025ba .. 0x402644: 0x488e60, then 0x4878b0("addon",
 * "vehscn.vsf")); the shell reads it between missions (the EXE table's +0x18 = 0x48b420 -> 0x485250, handlers
 * 0x487710 / 0x4877e0 / 0x487840 / 0x487880) and writes its own (+0x1c = 0x48b540 -> 0x48b700 -> 0x487c90), which
 * the game reads when it loads the player's car in a T.R.I.P. mission (0x485030 -> 0x4e9ff8's handlers 0x487570,
 * 0x487730, 0x487810).
 */
#ifndef I76_VSF_H
#define I76_VSF_H
#include <stddef.h>
#include <stdint.h>

struct game;

#define VSF_WEAPONS 16
#define VSF_SALVAGE 128

typedef struct { char name[17]; int32_t cond, kind; } vsf_item;

/* the 0xc0-byte buffer 0x48b420 reads into (VCST at +0, WLST at +0x4c, WPST from +0x64, their count at +0xbc) and
 * the SALV records (handed to the shell's callback 0x1001fdf0 one by one) */
typedef struct {
    char     car[14];
    int32_t  armour[4], chassis[4];
    float    vel[3], y;
    int32_t  engine, brakes, suspension;
    uint8_t  spec[3];
    int32_t  wheel[6];
    int      nweap;
    struct { int32_t mount, cond, ammo; } weap[VSF_WEAPONS];
    int      nsalv;
    vsf_item salv[VSF_SALVAGE];
} vsf_state;

/* 0x485250 with the table 0x4e9e48: 0 on success (any chunk list), -1 not a BWD2 file */
int      vsf_parse(const uint8_t *d, size_t len, vsf_state *v);
/* the file: shell = 1 as 0x487c90 writes it (WPST records whose condition is -1 left out, no SALV), 0 as 0x4878b0
 * writes it (every WPST, then SALV unless no_salv - 0x488db0 for mission "t12" - and EXIT only when SALV was
 * written). WPST go out last first in both. malloc'd */
uint8_t *vsf_build(const vsf_state *v, int shell, int no_salv, size_t *len);

/* ---- the game's side ---- */
/* I76PLYR.DEF's flags as the game has them (0x5e14e4: 2 = salvage management off) */
void vsf_set_flags(struct game *g, uint32_t flags);
/* 0x488950 from 0x429eb0 / 0x42ac90 / 0x42c580: a car not the player's died - what is left of its parts goes on the
 * mission's field salvage list (0x488a40) */
void vsf_car_died(struct game *g, int ent);
/* 0x4025ba .. 0x402644 after a won mission: in a T.R.I.P. mission (0x606e24 == 2, not "t04"): the mission's .FSI
 * (0x488e60) onto the salvage list, then the player's car and the list as "vehscn.vsf" (0x4878b0), put into the
 * game's file system (i76fs_put) for the shell. Returns 1 if a file was made */
int  vsf_mission_won(struct game *g, const char *mission);
/* 0x485030's tail: loading the player's car in a T.R.I.P. mission, "<car>.vsf" when there is one (the shell's) -
 * the parts' conditions and the weapons' (0x487570, 0x487730, 0x487810). Called by game_new_car */
void vsf_load(struct game *g, const char *mission);
void vsf_free(struct game *g);
#endif
