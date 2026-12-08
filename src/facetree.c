/*
 * facetree.c - a world object's faces in the original's painting order (I76.EXE 0x434a40 / 0x435b90 insertion,
 * 0x4356f0's walk; facetree.h).
 */
#include "facetree.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* the bits of d over 0x80000000 (the walk's integer compare): a negative d, -0 not counted */
static int neg(float d) { return d < 0; }

int facetree_order(const facetree_face *f, int n, int *order)
{
    if (n <= 0) return 0;
    int *br = malloc((size_t)n * 2 * sizeof *br), *stack = malloc((size_t)n * sizeof *stack);
    if (!br || !stack) { free(br); free(stack); return -1; }
    for (int i = 0; i < 2 * n; i++) br[i] = -1;
    /* 0x434a40 / 0x435b90: down from the root by the side of each node's plane the new face's middle is on */
    for (int i = 1; i < n; i++) {
        int at = 0;
        for (;;) {
            const float *p = f[at].plane;
            float s = p[1] * f[i].mid[1] + p[2] * f[i].mid[2] + p[0] * f[i].mid[0] + p[3];
            int side = s < 0;   /* fcomp 0.0: below it the second branch (+0x44) */
            if (br[2 * at + side] < 0) { br[2 * at + side] = i; break; }
            at = br[2 * at + side];
        }
    }
    /* 0x4356f0: push nodes going down the far branch (the first when d < 0), pop one, paint it if it faces the eye,
     * then on down its near branch */
    int sp = 0, m = 0, at = 0;
    for (;;) {
        while (at >= 0) {
            stack[sp++] = at;
            at = br[2 * at + (neg(f[at].plane[3]) ? 0 : 1)];
        }
        if (!sp) break;
        int k = stack[--sp];
        if (!(f[k].plane[3] > 0)) order[m++] = k;   /* 0x434c44: d > 0 (as an integer) - not drawn */
        at = br[2 * k + (neg(f[k].plane[3]) ? 1 : 0)];
    }
    free(br);
    free(stack);
    return m;
}
