/* Port Calder's world adapter for petelib's generic navigation plugin. */
#include "nav.h"

#include <math.h>
#include <stdlib.h>

#include "config.h"

static int cell_coord(float world)
{
    return (int)floorf((world - NAV_ORIGIN) / NAV_CELL);
}
static bool in_grid(int x, int z)
{
    return x >= 0 && x < NAV_SIZE && z >= 0 && z < NAV_SIZE;
}
static Vector3 cell_center(int x, int z, float y)
{
    return (Vector3)
    {
        NAV_ORIGIN + ((float)x + 0.5f) * NAV_CELL, y,
                      NAV_ORIGIN + ((float)z + 0.5f) * NAV_CELL
                      }
                      ;
}

void nav_build(nav_t *nav, const city_t *city)
{
    if (nav->api == NULL)
    {
        pl_plugin_registry_init(&nav->plugins, NULL, NULL, 0);
        pl_plugin_add_static(&nav->plugins, pl_navigation_plugin_descriptor());
        if (!pl_plugin_start_all(&nav->plugins))
            return;
        nav->api = (const pl_navigation_api_t *)pl_plugin_get_api(
            &nav->plugins, PL_NAVIGATION_PLUGIN_NAME, PL_NAVIGATION_PLUGIN_VERSION);
    }
    if (nav->api == NULL || !nav->api->grid_init(&nav->grid, NAV_SIZE, NAV_SIZE, NAV_CELL,
                                                 NAV_ORIGIN, NAV_ORIGIN, NAV_MAX_EXPANSIONS))
        return;

    const float radius = NAV_AGENT_RADIUS;
    for (int z = 0; z < NAV_SIZE; ++z)
        for (int x = 0; x < NAV_SIZE; ++x)
        {
            Vector3 p = cell_center(x, z, 0.0f);
            if (p.x < LAND_MIN + radius || p.x > LAND_MAX - radius || p.z < LAND_MIN + radius ||
                p.z > LAND_MAX - radius)
                nav->api->set_blocked(&nav->grid, x, z, true);
        }
    const float margin = NAV_CELL * 0.5f + 0.15f - radius > 0.0f ? 0.15f : radius - NAV_CELL * 0.5f;
    for (int i = 0; i < city->box_count; ++i)
    {
        const city_box_t *box = &city->boxes[i];
        if ((box->flags & BOX_FLAG_SOLID) == 0u || box->max.y <= CURB_HEIGHT + HUMAN_STEP_HEIGHT)
            continue;
        int x0 = cell_coord(box->min.x - margin), x1 = cell_coord(box->max.x + margin);
        int z0 = cell_coord(box->min.z - margin), z1 = cell_coord(box->max.z + margin);
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x)
                if (in_grid(x, z))
                    nav->api->set_blocked(&nav->grid, x, z, true);
    }
    nav->api->build_components(&nav->grid);
}

void nav_shutdown(nav_t *nav)
{
    if (nav->api != NULL)
    {
        nav->api->grid_shutdown(&nav->grid);
        pl_plugin_stop_all(&nav->plugins);
    }
    nav->api = NULL;
}

static int nearest_in_component(const nav_t *nav, float x, float z, int wanted, int max_ring)
{
    int cx = cell_coord(x), cz = cell_coord(z);
    for (int ring = 0; ring <= max_ring; ++ring)
        for (int dz = -ring; dz <= ring; ++dz)
            for (int dx = -ring; dx <= ring; ++dx)
            {
                if (abs(dx) != ring && abs(dz) != ring)
                    continue;
                if (in_grid(cx + dx, cz + dz) &&
                    nav->api->component_at(
                        &nav->grid, NAV_ORIGIN + ((float)(cx + dx) + 0.5f) * NAV_CELL,
                        NAV_ORIGIN + ((float)(cz + dz) + 0.5f) * NAV_CELL) == wanted)
                    return (cz + dz) * NAV_SIZE + cx + dx;
            }
    return -1;
}

int nav_relocate_markers(const nav_t *nav, city_t *city)
{
    if (!nav->api)
        return 0;
    Vector3 home = city->spots[SPOT_SAFEHOUSE];
    int main = nav->api->component_at(&nav->grid, home.x, home.z);
    if (main == 0)
        return 0;
    int moved = 0;
    for (int i = 0; i < city->marker_count; ++i)
    {
        city_marker_t *marker = &city->markers[i];
        if (marker->kind != MARKER_GUARD ||
            nav->api->component_at(&nav->grid, marker->position.x, marker->position.z) == main)
            continue;
        int cell = nearest_in_component(nav, marker->position.x, marker->position.z, main, 12);
        if (cell >= 0)
        {
            marker->position = cell_center(cell % NAV_SIZE, cell / NAV_SIZE, marker->position.y);
            ++moved;
        }
    }
    for (int spot = 0; spot < SPOT_COUNT; ++spot)
    {
        if (spot == SPOT_TRUCK || !city->spot_valid[spot] ||
            nav->api->component_at(&nav->grid, city->spots[spot].x, city->spots[spot].z) == main)
            continue;
        int cell = nearest_in_component(nav, city->spots[spot].x, city->spots[spot].z, main, 12);
        if (cell >= 0)
        {
            city->spots[spot] = cell_center(cell % NAV_SIZE, cell / NAV_SIZE, city->spots[spot].y);
            ++moved;
        }
    }
    return moved;
}

bool nav_walkable(const nav_t *nav, float x, float z)
{
    return nav->api && nav->api->walkable(&nav->grid, x, z);
}
int nav_component_at(const nav_t *nav, float x, float z)
{
    return nav->api ? nav->api->component_at(&nav->grid, x, z) : 0;
}
int nav_component_count(const nav_t *nav)
{
    return nav->api ? nav->api->component_count(&nav->grid) : 0;
}
int nav_last_expansions(const nav_t *nav)
{
    return nav->api ? nav->api->last_expansions(&nav->grid) : 0;
}
Vector3 nav_nearest_walkable(const nav_t *nav, Vector3 p, float radius)
{
    return nav->api ? nav->api->nearest_walkable(&nav->grid, p, radius) : p;
}
bool nav_line_walkable(const nav_t *nav, Vector3 a, Vector3 b)
{
    return nav->api && nav->api->line_walkable(&nav->grid, a, b);
}
int nav_find_path(const nav_t *nav, Vector3 a, Vector3 b, Vector3 *points, int max_points,
                  bool *complete)
{
    return nav->api ? nav->api->find_path((pl_nav_grid_t *)&nav->grid, a, b, points, max_points,
                                          complete)
                    : 0;
}
