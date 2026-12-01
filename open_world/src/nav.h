/*
 * nav.h
 * ----------------------------------------------------------------------------
 * Navigation for people on foot.
 *
 * The island is rasterized into a NAV_SIZE x NAV_SIZE grid of NAV_CELL meter
 * cells.  A cell is blocked when a solid box too tall to step onto covers
 * its center after the box is grown by the agent radius, or when it is off
 * the island.  Connected components are labeled once at build time so a
 * search between two disconnected areas fails instantly.
 *
 * nav_find_path runs A* (8 neighbors, no corner cutting, octile heuristic)
 * with an expansion budget, then string-pulls the cell path into a few
 * straight segments.  If the budget runs out it returns the partial path
 * that ends closest to the goal, so a chasing AI still makes progress.
 *
 * The A* scratch arrays live in nav_t (inside game_t) rather than on the
 * stack: they are several megabytes.
 * ----------------------------------------------------------------------------
 */

#ifndef NAV_H
#define NAV_H

#include <stdbool.h>

#include "raylib.h"
#include "config.h"
#include "city.h"

#define NAV_CELL_COUNT (NAV_SIZE * NAV_SIZE)
#define NAV_HEAP_CAPACITY (NAV_MAX_EXPANSIONS * 8)

typedef struct nav_heap_entry_s
{
    float f;
    int   cell;
} nav_heap_entry_t;

typedef struct nav_s
{
    unsigned char    blocked[NAV_CELL_COUNT];
    unsigned short   component[NAV_CELL_COUNT];  /* 0 = blocked             */
    int              component_count;

    /* A* scratch. */
    float            g[NAV_CELL_COUNT];
    int              parent[NAV_CELL_COUNT];
    unsigned int     seen[NAV_CELL_COUNT];       /* == stamp: g is valid    */
    unsigned int     closed[NAV_CELL_COUNT];     /* == stamp: expanded      */
    unsigned int     stamp;
    nav_heap_entry_t heap[NAV_HEAP_CAPACITY];
    int              heap_count;
    int              last_expansions;            /* for --verify stats      */
} nav_t;

/* Rasterizes the city.  Call once after city_generate. */
void nav_build(nav_t *nav, const city_t *city);

/* Moves guard posts and named spots that ended up in a pocket cut off from
 * the safehouse (boxed in by crates and fences) to the nearest cell that is
 * connected.  Returns how many moved. */
int nav_relocate_markers(const nav_t *nav, city_t *city);

bool nav_walkable(const nav_t *nav, float x, float z);

/* Component label under a point (0 = blocked / off the grid). */
int nav_component_at(const nav_t *nav, float x, float z);

/* Nearest walkable cell center within `max_radius` meters, or `point`
 * itself when none is found. */
Vector3 nav_nearest_walkable(const nav_t *nav, Vector3 point, float max_radius);

/* True when a straight walk between the points crosses no blocked cell. */
bool nav_line_walkable(const nav_t *nav, Vector3 from, Vector3 to);

/* Writes up to `max_points` waypoints (excluding the start, ending at or
 * near the goal).  Returns the count, 0 when no progress is possible.
 * `out_complete` (may be NULL) says whether the goal itself was reached. */
int nav_find_path(nav_t *nav, Vector3 from, Vector3 to, Vector3 *out_points, int max_points,
                  bool *out_complete);

#endif /* NAV_H */
