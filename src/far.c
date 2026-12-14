/* far.c - cars far from the camera (far.h has what was read) */
#include "far.h"

#include <math.h>

void far_camera(game *g, const float pos[3], float fov, float zoom)
{
    /* 0x43ca60: the zoom within 0.5 .. 8 (`cmp; jge` / `jle` on the bits: both bounds kept) */
    if (zoom < 0.5f) zoom = 0.5f;
    if (zoom > 8.0f) zoom = 8.0f;
    float c = tanf(fov * 0.5f);                       /* +0x2c: 0x43c8a0, sin / cos of fov x 0.5 */
    for (int i = 0; i < 3; i++) g->far_cam[i] = pos[i];   /* +0x160: 0x43cf00 */
    g->far_radius = sqrtf(zoom * 600.0f * (zoom * 600.0f) * (c * c + 1.0f));   /* +0x18 */
    g->far_known = 1;
}

int far_beyond(const game *g, const double pos[3], float more)
{
    if (!g->far_known) return 0;
    /* 0x4042c0: the differences as floats, the sum of squares against (more + +0x18)^2 */
    float dx = (float)(pos[0] - (double)g->far_cam[0]), dy = (float)(pos[1] - (double)g->far_cam[1]);
    float dz = (float)(pos[2] - (double)g->far_cam[2]), r = more + g->far_radius;
    double d2 = (double)dx * dx + (double)dy * dy + (double)dz * dz;
    return (double)r * r < d2;
}

int far_car(const game *g, const game_entity *e) { return far_beyond(g, e->car.pos, 25.0f); }

void far_mark(game *g)
{
    for (int i = 0; i < g->nent; i++)
        if (g->ent[i].has_car) g->ent[i].car.far = far_car(g, &g->ent[i]);
}
