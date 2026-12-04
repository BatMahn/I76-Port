/*
 * geo.h - Interstate '76 models (.GEO; 6,881 inside the PAK archives, 7 loose in I76.ZFS).
 *
 *   "OEG." u32 ?  char name[16]  u32 vertices  u32 faces  u32 ? (0 in every file)
 *   float position[vertices][3]
 *   float normal[vertices][3]
 *   faces: u32 ?  u32 corners (3 .. 10)  u8 rgb[3]  float plane[4]  u32 ? (0)  u8 flags[3]  char texture[13]
 *          u32 ?  u32 ?   then per corner: u32 vertex, u32 normal, float u, float v
 *
 * Validated: every one of the 6,888 files parses to its last byte with all indices in range. The texture is a name
 * without extension: a .TMT (texture table, tex.h), a .VQM or a .MAP, or - on vehicles - a paint slot such as
 * "V1 FT TP" that the vehicle's VTF resolves (defs.h). Fields marked ? are not decoded yet.
 */
#ifndef I76_GEO_H
#define I76_GEO_H
#include <stddef.h>
#include <stdint.h>

typedef struct { uint32_t vertex, normal; float u, v; } geo_corner;
typedef struct {
    uint32_t    id;          /* the first field, role unknown */
    int         corners;
    uint8_t     rgb[3];
    float       plane[4];
    uint8_t     flags[3];
    char        texture[14]; /* lower case; "" = untextured (rgb) */
    geo_corner *corner;
} geo_face;
typedef struct {
    char      name[17];
    int       nvert, nface;
    float    *pos, *nrm;     /* nvert * 3 each */
    geo_face *face;
    geo_corner *corners;     /* all faces' corners, one allocation */
} geo_model;

/* NULL if the data is not a well-formed GEO */
geo_model *geo_load(const uint8_t *d, size_t len);
void geo_free(geo_model *m);
#endif
