/*
 * roads.h
 * ----------------------------------------------------------------------------
 * The road graph.
 *
 * Every crossing of two roads is a node: ROAD_NODES x ROAD_NODES of them on
 * a regular grid, node (i, j) at world (i * BLOCK_PITCH, j * BLOCK_PITCH).
 * Every pair of neighboring nodes is joined by a two lane road.  Traffic
 * keeps right: a car heading from node A to node B drives on the line
 * LANE_OFFSET meters to the right of the A->B center line.
 *
 * Routes are breadth first searches over the graph (it has 121 nodes, so a
 * search is cheaper than caching).  The turn point between two lanes is
 * where their offset lines cross, which makes right turns tight and left
 * turns wide without any special cases.
 * ----------------------------------------------------------------------------
 */

#ifndef ROADS_H
#define ROADS_H

#include <stdbool.h>

#include "raylib.h"
#include "config.h"
#include "city.h"

#define ROAD_NODE_COUNT (ROAD_NODES * ROAD_NODES)

int     road_node(int i, int j);            /* -1 when off the grid          */
int     road_node_i(int node);
int     road_node_j(int node);
Vector3 road_node_position(int node);
int     road_nearest_node(Vector3 point);

/* Neighbors of a node (2 to 4).  Returns the count. */
int road_neighbors(int node, int out_nodes[4]);
bool road_adjacent(int a, int b);

/* Unit direction of travel from a to b. */
Vector3 road_direction(int a, int b);

/* Point on the a->b lane, `distance` meters past node a. */
Vector3 road_lane_point(int a, int b, float distance);

/* Where the a->b lane meets the b->c lane. */
Vector3 road_turn_point(int a, int b, int c);

/* True when any of the four blocks touching the node is in `district`. */
bool road_node_in_district(const city_t *city, int node, district_t district);

/* Breadth first route.  Writes nodes after `from` up to and including `to`.
 * Returns the count, 0 when from == to or the route does not fit. */
int road_find_route(int from, int to, int *out_nodes, int max_nodes);

/* The nearest lane to a point: the edge (a, b) and how far along it. */
void road_nearest_lane(Vector3 point, int *out_a, int *out_b, float *out_distance);

/* Walking far: the next street corner on the way to `goal`, so each A*
 * search on foot stays short.  Returns `goal` itself when it is within
 * `direct_range` or the walk is all on one corner. */
Vector3 road_walk_waypoint(Vector3 from, Vector3 goal, float direct_range);

#endif /* ROADS_H */
