/*
 * bwd2.h - Interstate '76's chunked files (MSN, SDF, VDF, VCF, VTF, WDF, GDF, XDF, CDF): MechWarrior 2's BWD chunk
 * list, second revision. A file is a flat list of chunks, tag[4] u32 size (the 8-byte header included) payload; the
 * first two are "BWD2" (size 8) and "REV" (u32). Container chunks (WDEF, TDEF, RDEF, ODEF, LDEF, ADEF in missions)
 * hold a chunk list of their own; "EXIT" (size 8) ends a list. I76.EXE reads them through tables of { char tag[8];
 * handler; flags } at 0x4e9750 .. 0x4eb920 (docs/DECOMP.md lists every table and handler).
 *
 * Validated on the retail CD1: all 40 missions and all 813 definition files walk to their last byte.
 */
#ifndef I76_BWD2_H
#define I76_BWD2_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char           tag[5];
    const uint8_t *data;   /* payload, pointing into the file */
    size_t         size;   /* payload size */
} bwd2_chunk;

/* The chunks of one list (a whole file, or a container's payload). Returns the count, or -1 if a chunk overruns the
 * list. chunks = NULL counts only; at most max are stored. */
int bwd2_chunks(const uint8_t *p, size_t len, bwd2_chunk *chunks, int max);
/* the n-th (0-based) chunk with this tag, or NULL */
const bwd2_chunk *bwd2_find(const bwd2_chunk *chunks, int count, const char *tag, int n);

static inline uint32_t bwd2_u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static inline uint16_t bwd2_u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static inline float bwd2_f32(const uint8_t *p) { union { uint32_t u; float f; } v; v.u = bwd2_u32(p); return v.f; }
/* a fixed-width name field: up to n bytes, lower-cased, zero-terminated into dst[n + 1] */
void bwd2_name(char *dst, const uint8_t *src, size_t n);
/* an object or part name, char[8]: bit 7 of each character is cleared (I76.EXE 0x492c50 masks all eight with 127
 * before adding ".geo" / ".sdf" / ".vcf"; the mission editor sets those bits to tell instances apart). Returns the
 * eight high bits as a number, first character = bit 0 */
unsigned bwd2_objname(char dst[9], const uint8_t *src);
#endif
