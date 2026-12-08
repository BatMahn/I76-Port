/*
 * i76fs.h - Interstate '76 file lookup: loose files, I76.ZFS and the PAK archives inside it.
 *
 * I76.ZFS (I76.EXE's archive reader): "ZFSF", u32 version (1), u32 name length (16), u32 entries per directory
 * (100), u32 file count, u32 key (0: the retail disc's archive is not encrypted), u32 offset of the first directory.
 * A directory is u32 offset of the next directory (0: last), then 100 entries of name[16], u32 offset, u32 index,
 * u32 size, u32 time, u32 flags. Validated on the retail CD1: 3,847 files, all flags 0 (stored).
 *
 * <name>.PAK / <name>.PIX pairs inside the ZFS: the PIX is text - a count line, then "name offset size" lines -
 * indexing the PAK. 884 pairs hold 13,585 members (6,881 GEO, 4,817 VQM, 1,886 TMT, 1 MAP); members with the same
 * name are byte-identical.
 *
 * Lookup order: Addon/ then Missions/ then the game folder itself (I76.EXE 0x494d50 tries "Addon\%s" then
 * "Missions\%s" for mission files), then the ZFS, then PAK members. Cutscenes are looked for in Cutscene/ and Smk/
 * too (the original's message: "does not exists on the cd or the smk directory"). Names are case-insensitive.
 */
#ifndef I76_FS_H
#define I76_FS_H
#include <stddef.h>
#include <stdint.h>

typedef struct i76fs i76fs;

/* gamedir: the folder holding I76.ZFS (an installed game, or the CD's root). NULL on failure, the reason in err */
i76fs *i76fs_open(const char *gamedir, char *err, size_t errn);
void   i76fs_close(i76fs *fs);
/* the whole file, malloc'd (free it), one zero byte appended past *len; NULL if there is no such file */
uint8_t *i76fs_read(i76fs *fs, const char *name, size_t *len);
int    i76fs_exists(i76fs *fs, const char *name);
/* a file written by the program (the shell's Addon\vehscn.vcf): looked up before anything else from now on; a copy
 * of d is kept (replacing one of the same name). 0 on success */
int    i76fs_put(i76fs *fs, const char *name, const uint8_t *d, size_t len);
/* archive listing: entries 0 .. count-1, ZFS files first, then PAK members; where: 0 ZFS, 1 PAK member */
int    i76fs_count(const i76fs *fs);
const char *i76fs_name(const i76fs *fs, int i, size_t *size, int *where);
const char *i76fs_dir(const i76fs *fs);
#endif
