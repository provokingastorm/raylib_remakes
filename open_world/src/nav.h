/* World-specific navigation setup for Port Calder. Generic grid operations
 * and A* live in petelib's navigation plugin. */
#ifndef NAV_H
#define NAV_H

#include <stdbool.h>

#include "petelib_navigation.h"
#include "petelib_plugin.h"
#include "raylib.h"
#include "city.h"

#define MAX_PATH_POINTS 16

typedef struct nav_s
{
    pl_plugin_registry_t plugins;
    const pl_navigation_api_t *api;
    pl_nav_grid_t grid;
}
nav_t;

void nav_build(nav_t *nav, const city_t *city);
void nav_shutdown(nav_t *nav);
int nav_relocate_markers(const nav_t *nav, city_t *city);
bool nav_walkable(const nav_t *nav, float x, float z);
int nav_component_at(const nav_t *nav, float x, float z);
int nav_component_count(const nav_t *nav);
int nav_last_expansions(const nav_t *nav);
Vector3 nav_nearest_walkable(const nav_t *nav, Vector3 point, float max_radius);
bool nav_line_walkable(const nav_t *nav, Vector3 from, Vector3 to);
int nav_find_path(const nav_t *nav, Vector3 from, Vector3 to, Vector3 *out_points, int max_points,
                  bool *out_complete);

#endif
