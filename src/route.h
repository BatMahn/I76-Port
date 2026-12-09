/*
 * route.h - what the computer's drivers' route search knows of roads and structures, rebuilt from I76.EXE.
 *
 *   0x492d20  the road pieces: each RSEG of N cross-sections is cut into pieces that share their end cross-sections
 *             (N - 1 steps halved, rounded up, until at most 24; pieces of that many steps while more than 4 steps
 *             are left after the next one, then one piece for the rest - none if that rest is a single step). All
 *             pieces are on one list (0x4eb6f8): +0 the RSEG's number, +4 / +8 next / previous piece, +0xc set on
 *             an RSEG's last piece, +0x14 the cross-section count, +0x28 the cross-sections.
 *   0x4909e0  a piece's centre (+0x18, +0x20): the middle of the box round its left and right edge points.
 *   0x490f80  the nearest road point to (x, z): the pieces whose centres are no farther than the first kept one's
 *             (at most eight, the farthest replaced when full), then their right-edge points.
 *   0x41ae90  two pieces on the same RSEG.
 *   0x411310  the lane points along one RSEG between two of its points (0x410b20 for each, 0x41ac40 to step,
 *             0x41ada0 to stop) - the long way round when the RSEG closes on itself (0x4110f0: its first and last
 *             right-edge points within 9 units) and that way is shorter in cross-sections (0x41ba40 which way,
 *             0x4111a0 how far, 0x411220 the other way).
 *   0x412a00  the search's shortcut: both ends within sqrt(111) of a cross-section of the same RSEG -> the road's
 *             lane points (0x4116a0) and no search.
 *   0x4109b0 / 0x4100a0  links (0x505570, 500 records of 40 bytes, kept in a binary tree at 0x50552c): for every
 *             object of class 12 (bridges) its first part of class 13 (the deck): the deck's box (+0x94 .. +0xa0)
 *             five units longer at each end, in the world; along the deck's width every five units a pair of
 *             grid points beyond its two ends (rounded outward to the 10-unit grid), each linked to the other.
 *   0x4126b0  the search's ninth neighbour: the link out of a cell, unless its object is destroyed (flag 0x200).
 *   0x411a20  the route's pass for links: a link point and the point after it are moved sideways on the deck by
 *             which end and which side of it they are on, and the leg between them gets a point every 5 units.
 */
#ifndef I76_ROUTE_H
#define I76_ROUTE_H

struct game;
struct route_net;

/* a route point as 0x412420's passes keep them: flag 0 open ground, 1 road, 2 link */
typedef struct { float x, z, flag; } route_pt;

/* at a mission's start, after its objects are placed (0x4909e0's pieces, 0x4109b0's links); NULL on no memory */
struct route_net *route_net_new(const struct game *g);
void route_net_free(struct route_net *n);
/* 0x490f80: the nearest road point (piece, index in it); -1 when there are no pieces */
int route_nearest(const struct game *g, float x, float z, int *idx);
/* the RSEG a piece belongs to (-1 for none) - 0x41ae90 compares these */
int route_piece_road(const struct game *g, int piece);
/* 0x412a00's test: the start (x, z) and the goal both near the same RSEG (then the route is that road's lane points
 * and there is no search) */
int route_shortcut(const struct game *g, float x, float z, float gx, float gz);
/* 0x411310: lane points from (pa, ia) to (pb, ib) of the same RSEG appended to out (flag 1), at most max in all */
void route_walk(const struct game *g, int pa, int ia, int pb, int ib, route_pt *out, int *n, int max);
/* 0x4126b0's lookup: the link out of grid point (x, z); 1 and its other end, 0 none */
int route_link(const struct game *g, int x, int z, int *x2, int *z2);
/* 0x411a20 over a route; returns the new count */
int route_links_pass(const struct game *g, const route_pt *in, int n, route_pt *out, int max);
#endif
