/*
 * facetree.h - the order I76.EXE paints a world object's faces in (0x4356f0 / 0x434f10 / 0x4352e0 with 0x434a40,
 * 0x434e70, 0x4351f0, 0x435b90; docs/DECOMP.md "The models' face tree").
 *
 * The original has no depth buffer, also not within a model. A world object's drawer puts every face of every part
 * (the entity's children, depth first) into one tree as it transforms them to the eye: each face is a node with its
 * plane in eye space (0x452890) and the middle of its corners (0x47d2d0's +0x34) in eye space; a new node goes down
 * from the root to the side of each node's plane its middle is on (plane . middle + d < 0: the second branch, +0x44;
 * else the first, +0x40) and hangs there. A face whose plane has the eye on its inner side (d > 0 in eye space: the
 * GEO's planes face into the model) is put in the tree all the same but not drawn. Then the tree is painted far side
 * first: at each node the branch on the side away from the eye (the first when d < 0), the node, then the other.
 */
#ifndef I76_FACETREE_H
#define I76_FACETREE_H

typedef struct {
    float plane[4];   /* in eye space: n . x + d */
    float mid[3];     /* the middle of the corners, in eye space */
} facetree_face;

/* the faces 0 .. n-1 in the order they go into the tree; order[] gets the drawn ones (d <= 0) in painting order.
 * Returns how many, -1 if out of memory */
int facetree_order(const facetree_face *f, int n, int *order);
#endif
