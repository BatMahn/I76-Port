/*
 * bookmark.h - the files the menu shell keeps between runs (the "shell3" work; docs/DECOMP.md "Bookmarks, OPTIONS
 * and I76PLYR.DEF"): the bookmark directory savegame.dir, one save%3.3d.cmp per bookmark, the T.R.I.P.'s
 * trip4.spc, and the player's options file I76PLYR.DEF. Portable C, no SDL.
 *
 * Where they go: the original opens them by bare name, i.e. in the game folder (its working folder). The port uses
 * the game folder too when it can write there; when it cannot (a CD, a read-only install) it uses a folder of its own
 * per user - %APPDATA%\I76Port on Windows, ~/Library/Application Support/I76Port on macOS, $XDG_DATA_HOME/i76port
 * (else ~/.local/share/i76port) elsewhere. I76_SAVE_DIR, when set, overrides both (the tests use it).
 *
 * savegame.dir (0x1002c220 writes it, 0x1002c2c0 reads it) is the original's format, byte for byte: u32 count,
 * count x 60-byte entries - +0 i32 the T.R.I.P. mission played last (0x1008ea00's), +4 char[32] the name typed,
 * +0x24 char[] "save%3.3d" (the .cmp's name without ".cmp"), +0x34 i32 that mission's outcome (0x1008e9e4's: 1 won),
 * +0x38 u32 the option flags' bit 2 (0x10068fe0 & 2: salvage management off). An entry whose .cmp does not open is
 * left out when the directory is read (0x1002c2c0).
 *
 * The .cmp is NOT the original's. The original's (0x1002bc70) is the shell's 2,244-byte car record (I76.EXE's
 * 0x489cf0 layout: names, part records, armour, chassis) followed by the part list and the repair list as raw
 * 32-byte nodes and 84-byte catalogue records - a memory image the port does not have. The port's .cmp keeps what
 * that image is made of, in its own terms:
 *     "I76PCMP1"                    8 bytes, magic and version
 *     u32 len, len bytes            the car as a .VCF (BWD2) - what 0x489cf0 read into the car record and 0x487d60
 *                                   writes back out of it (the shell's addon\vehscn.vcf)
 *     u32 n, n x 52-byte parts      the part list 0x10068be4: char name[32] (the catalogue record's +0 name),
 *                                   i32 catalogue type (+0x1e), i32 where (node +0x10: 1 car, 2 van, 3 repair,
 *                                   4 field salvage), i32 condition (+0xc), i32 full condition (catalogue +0x4c),
 *                                   i32 the port's slot (a wheel's place, a weapon's or special's chunk)
 * All numbers little-endian. An original .cmp is recognised (no magic) and refused.
 *
 * I76PLYR.DEF (0x10039e20 reads, 0x10039f30 writes; I76.EXE 0x44d660 / 0x44d7b0 the same 0x58 bytes) is the
 * original's format: +0 the 64-byte T.R.I.P. record (0x101098a0 - +0x18 the mission, +0x20 the mode, +0x29 the car
 * file), +0x40 14 detail bytes (0x10068fc8 = I76.EXE 0x5e14d0: +0 screen resolution, +1 clouds, +2 terrain detail,
 * +6 shadow detail, +7 terrain resolution, +8 the 3D dashboard (0x5e14d8), +9 object detail, +0xa visibility range,
 * +0xb terrain textures, +0xc monitor brightness, +0xd rear mirror), +0x4e 6 sound bytes (0x10068fd8 = 0x5e14de:
 * music, effects, voice levels, channels, ...), +0x54 u32 flags (0x10068fe0 = 0x5e14e4: 1 arcade physics,
 * 2 no salvage management, 4 unlimited ammo, 8 unlimited armour, 0x10 unlimited chassis reinforcement,
 * 0x20 unlimited wiper fluid).
 */
#ifndef I76_BOOKMARK_H
#define I76_BOOKMARK_H
#include <stddef.h>
#include <stdint.h>

#define BM_MAX      200    /* entries the port lists (the original's list grows without a limit) */
#define BM_NAME     32     /* +4 .. +0x23 */
#define BM_PARTS    64

typedef struct {
    int32_t  mission;          /* +0 */
    char     name[BM_NAME + 1];/* +4 */
    char     file[17];         /* +0x24 "save%3.3d" */
    int32_t  outcome;          /* +0x34 */
    uint32_t flags;            /* +0x38 */
} bm_entry;

typedef struct { char name[32]; int32_t type, where, cond, full, slot; char code[16]; /* carry */ } bm_part;
typedef struct {
    uint8_t *car;              /* the .VCF; malloc'd by bm_cmp_read */
    size_t   carlen;
    bm_part  part[BM_PARTS];
    int      npart;
    int32_t  armour[4], chassis[4];   /* carry: the shell's 0x1008ba68 / 0x1008ba50 */
} bm_trip;

typedef struct { uint8_t record[64], detail[14], audio[6]; uint32_t flags; } bm_plyr;

/* the folder: 0 the game folder, 1 the per-user folder, 2 I76_SAVE_DIR; -1 none could be made (out says why) */
int  bm_folder(const char *gamedir, char *out, size_t n);
/* path = folder/name */
void bm_path(const char *folder, const char *name, char *out, size_t n);

/* savegame.dir: the entries whose .cmp exists (0x1002c2c0); 0 when there is no directory */
int  bm_dir_read(const char *folder, bm_entry *e, int max);
int  bm_dir_write(const char *folder, const bm_entry *e, int n);

/* a .cmp (or trip4.spc) in the port's format: 0 on success; bm_cmp_read: -1 no file, -2 not the port's */
int  bm_cmp_write(const char *path, const bm_trip *t);
int  bm_cmp_read(const char *path, bm_trip *t);

/* I76PLYR.DEF. The defaults are what the shell has before reading one: the detail bytes from I76.EXE's preset 3
 * (0x44e260 -> 0x4daf38; the port's choice, ASSUMPTIONS.md), the sound bytes 3, 5, 10, 8, 1, 0 (0x10068fd8 as
 * stored = I76.EXE 0x44d660's), flags 0. bm_plyr_read: 0 read, -1 none (p untouched) */
void bm_plyr_defaults(bm_plyr *p);
int  bm_plyr_read(const char *folder, bm_plyr *p);
int  bm_plyr_write(const char *folder, const bm_plyr *p);

/* NSCR.DAT, the melee's standings (I76.EXE 0x463670 writes it after a melee, the shell's STANDINGS 0x1003be80 reads
 * it): u32 count, u32 teams (0 in a single-player melee), count x 0x54-byte records - +0 char[32] the driver
 * (block +0xe), +0x20 char[32] the car's make / model (block +0x2e, the car record's +0 name), +0x40 u32 (not
 * written: stack garbage there), +0x44 u32 0, +0x48 u32 deaths (the player's vehicle +0x454 & 0x8020: 1 or 0), +0x4c
 * u32 kills (0x4ed940), +0x50 u32 score (0x4ed93c) */
typedef struct { char name[33], model[33]; uint32_t deaths, kills, score; } bm_standing;
int  bm_nscr_write(const char *folder, const bm_standing *r, int n);
int  bm_nscr_read(const char *folder, bm_standing *r, int max);
#endif
