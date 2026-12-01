/*
 * nav.c
 * ----------------------------------------------------------------------------
 * Walkability grid, component labels and A* (see nav.h).
 * ----------------------------------------------------------------------------
 */

#include "nav.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SQRT2 1.41421356f
#define MAX_RAW_PATH 8192

static int cell_coord(const float world)
{
    return (int)floorf((world - NAV_ORIGIN) / NAV_CELL);
}

static bool in_grid(const int x, const int z)
{
    return x >= 0 && x < NAV_SIZE && z >= 0 && z < NAV_SIZE;
}

static Vector3 cell_center(const int cell, const float y)
{
    const int x = cell % NAV_SIZE;
    const int z = cell / NAV_SIZE;
    return CLITERAL(Vector3){ NAV_ORIGIN + ((float)x + 0.5f) * NAV_CELL, y,
                              NAV_ORIGIN + ((float)z + 0.5f) * NAV_CELL };
}

static bool cell_open(const nav_t *const nav, const int x, const int z)
{
    return in_grid(x, z) && nav->blocked[z * NAV_SIZE + x] == 0u;
}

/* ========================================================================== */
/* Build                                                                      */
/* ========================================================================== */

static void label_components(nav_t *const nav)
{
    memset(nav->component, 0, sizeof(nav->component));
    int *const queue = nav->parent;   /* scratch reuse */
    unsigned short label = 0;
    for (int start = 0; start < NAV_CELL_COUNT; ++start)
    {
        if (nav->blocked[start] != 0u || nav->component[start] != 0u)
        {
            continue;
        }
        if (label == 65535u)
        {
            break;
        }
        ++label;
        int head = 0;
        int tail = 0;
        queue[tail++] = start;
        nav->component[start] = label;
        while (head < tail)
        {
            const int cell = queue[head++];
            const int x = cell % NAV_SIZE;
            const int z = cell / NAV_SIZE;
            const int nx[4] = { x + 1, x - 1, x, x };
            const int nz[4] = { z, z, z + 1, z - 1 };
            for (int dir = 0; dir < 4; ++dir)
            {
                if (!cell_open(nav, nx[dir], nz[dir]))
                {
                    continue;
                }
                const int next = nz[dir] * NAV_SIZE + nx[dir];
                if (nav->component[next] == 0u && tail < NAV_CELL_COUNT)
                {
                    nav->component[next] = label;
                    queue[tail++] = next;
                }
            }
        }
    }
    nav->component_count = label;
}

void nav_build(nav_t *const nav, const city_t *const city)
{
    memset(nav->blocked, 0, sizeof(nav->blocked));
    const float radius = NAV_AGENT_RADIUS;

    /* Off the island. */
    for (int z = 0; z < NAV_SIZE; ++z)
    {
        for (int x = 0; x < NAV_SIZE; ++x)
        {
            const Vector3 center = cell_center(z * NAV_SIZE + x, 0.0f);
            if (center.x < LAND_MIN + radius || center.x > LAND_MAX - radius ||
                center.z < LAND_MIN + radius || center.z > LAND_MAX - radius)
            {
                nav->blocked[z * NAV_SIZE + x] = 1u;
            }
        }
    }

    /* Solid boxes too tall to step onto.  Every cell the box (plus a small
     * margin) touches is blocked, not just cells whose centers it covers:
     * a 12 cm fence would otherwise slip between cell centers.  A free cell
     * center is then at least half a cell plus the margin from any box,
     * which is more than the agent radius. */
    const float margin = NAV_CELL * 0.5f + 0.15f - radius > 0.0f ? 0.15f : radius - NAV_CELL * 0.5f;
    for (int index = 0; index < city->box_count; ++index)
    {
        const city_box_t *const box = &city->boxes[index];
        if ((box->flags & BOX_FLAG_SOLID) == 0u ||
            box->max.y <= CURB_HEIGHT + HUMAN_STEP_HEIGHT)
        {
            continue;
        }
        const int x0 = cell_coord(box->min.x - margin);
        const int x1 = cell_coord(box->max.x + margin);
        const int z0 = cell_coord(box->min.z - margin);
        const int z1 = cell_coord(box->max.z + margin);
        for (int z = z0; z <= z1; ++z)
        {
            for (int x = x0; x <= x1; ++x)
            {
                if (in_grid(x, z))
                {
                    nav->blocked[z * NAV_SIZE + x] = 1u;
                }
            }
        }
    }
    label_components(nav);
    nav->stamp = 0u;
}

/* Nearest cell in component `wanted` within `max_ring` cells, or -1. */
static int nearest_in_component(const nav_t *const nav, const float x, const float z,
                                const int wanted, const int max_ring)
{
    const int cx = cell_coord(x);
    const int cz = cell_coord(z);
    for (int ring = 0; ring <= max_ring; ++ring)
    {
        for (int dz = -ring; dz <= ring; ++dz)
        {
            for (int dx = -ring; dx <= ring; ++dx)
            {
                if (abs(dx) != ring && abs(dz) != ring)
                {
                    continue;
                }
                if (in_grid(cx + dx, cz + dz) &&
                    nav->component[(cz + dz) * NAV_SIZE + (cx + dx)] == (unsigned short)wanted)
                {
                    return (cz + dz) * NAV_SIZE + (cx + dx);
                }
            }
        }
    }
    return -1;
}

int nav_relocate_markers(const nav_t *const nav, city_t *const city)
{
    const Vector3 home = city->spots[SPOT_SAFEHOUSE];
    const int main = nav_component_at(nav, home.x, home.z);
    if (main == 0)
    {
        return 0;
    }
    int moved = 0;
    for (int index = 0; index < city->marker_count; ++index)
    {
        city_marker_t *const marker = &city->markers[index];
        if (marker->kind != MARKER_GUARD ||
            nav_component_at(nav, marker->position.x, marker->position.z) == main)
        {
            continue;
        }
        const int cell = nearest_in_component(nav, marker->position.x, marker->position.z, main, 12);
        if (cell >= 0)
        {
            marker->position = cell_center(cell, marker->position.y);
            ++moved;
        }
    }
    for (int spot = 0; spot < SPOT_COUNT; ++spot)
    {
        if (spot == SPOT_TRUCK || !city->spot_valid[spot] ||
            nav_component_at(nav, city->spots[spot].x, city->spots[spot].z) == main)
        {
            continue;
        }
        const int cell = nearest_in_component(nav, city->spots[spot].x, city->spots[spot].z, main, 12);
        if (cell >= 0)
        {
            city->spots[spot] = cell_center(cell, city->spots[spot].y);
            ++moved;
        }
    }
    return moved;
}

/* ========================================================================== */
/* Queries                                                                    */
/* ========================================================================== */

bool nav_walkable(const nav_t *const nav, const float x, const float z)
{
    return cell_open(nav, cell_coord(x), cell_coord(z));
}

int nav_component_at(const nav_t *const nav, const float x, const float z)
{
    const int cx = cell_coord(x);
    const int cz = cell_coord(z);
    if (!in_grid(cx, cz))
    {
        return 0;
    }
    return nav->component[cz * NAV_SIZE + cx];
}

/* Nearest open cell index within a square ring search, or -1. */
static int nearest_open_cell(const nav_t *const nav, const float x, const float z,
                             const int max_ring)
{
    const int cx = cell_coord(x);
    const int cz = cell_coord(z);
    if (cell_open(nav, cx, cz))
    {
        return cz * NAV_SIZE + cx;
    }
    for (int ring = 1; ring <= max_ring; ++ring)
    {
        int best = -1;
        float best_distance = 1.0e9f;
        for (int dz = -ring; dz <= ring; ++dz)
        {
            for (int dx = -ring; dx <= ring; ++dx)
            {
                if (abs(dx) != ring && abs(dz) != ring)
                {
                    continue;
                }
                if (!cell_open(nav, cx + dx, cz + dz))
                {
                    continue;
                }
                const float distance = (float)(dx * dx + dz * dz);
                if (distance < best_distance)
                {
                    best_distance = distance;
                    best = (cz + dz) * NAV_SIZE + (cx + dx);
                }
            }
        }
        if (best >= 0)
        {
            return best;
        }
    }
    return -1;
}

Vector3 nav_nearest_walkable(const nav_t *const nav, const Vector3 point, const float max_radius)
{
    const int cell = nearest_open_cell(nav, point.x, point.z, (int)(max_radius / NAV_CELL) + 1);
    if (cell < 0)
    {
        return point;
    }
    if (cell == cell_coord(point.z) * NAV_SIZE + cell_coord(point.x))
    {
        return point;
    }
    return cell_center(cell, point.y);
}

bool nav_line_walkable(const nav_t *const nav, const Vector3 from, const Vector3 to)
{
    const float dx = to.x - from.x;
    const float dz = to.z - from.z;
    const float length = sqrtf(dx * dx + dz * dz);
    const int steps = (int)(length / (NAV_CELL * 0.4f)) + 1;
    for (int step = 0; step <= steps; ++step)
    {
        const float t = (float)step / (float)steps;
        if (!nav_walkable(nav, from.x + dx * t, from.z + dz * t))
        {
            return false;
        }
    }
    return true;
}

/* ========================================================================== */
/* A*                                                                         */
/* ========================================================================== */

static void heap_push(nav_t *const nav, const float f, const int cell)
{
    if (nav->heap_count >= NAV_HEAP_CAPACITY)
    {
        return;
    }
    int index = nav->heap_count++;
    while (index > 0)
    {
        const int parent = (index - 1) / 2;
        if (nav->heap[parent].f <= f)
        {
            break;
        }
        nav->heap[index] = nav->heap[parent];
        index = parent;
    }
    nav->heap[index].f = f;
    nav->heap[index].cell = cell;
}

static int heap_pop(nav_t *const nav)
{
    if (nav->heap_count <= 0)
    {
        return -1;
    }
    const int top = nav->heap[0].cell;
    const nav_heap_entry_t last = nav->heap[--nav->heap_count];
    int index = 0;
    for (;;)
    {
        const int left = index * 2 + 1;
        if (left >= nav->heap_count)
        {
            break;
        }
        int child = left;
        if (left + 1 < nav->heap_count && nav->heap[left + 1].f < nav->heap[left].f)
        {
            child = left + 1;
        }
        if (nav->heap[child].f >= last.f)
        {
            break;
        }
        nav->heap[index] = nav->heap[child];
        index = child;
    }
    if (nav->heap_count > 0)
    {
        nav->heap[index] = last;
    }
    return top;
}

static float octile(const int a, const int b)
{
    const int dx = abs(a % NAV_SIZE - b % NAV_SIZE);
    const int dz = abs(a / NAV_SIZE - b / NAV_SIZE);
    const int lo = dx < dz ? dx : dz;
    const int hi = dx < dz ? dz : dx;
    return (float)hi + (SQRT2 - 1.0f) * (float)lo;
}

int nav_find_path(nav_t *const nav, const Vector3 from, const Vector3 to, Vector3 *const out_points,
                  const int max_points, bool *const out_complete)
{
    if (out_complete != NULL)
    {
        *out_complete = false;
    }
    if (max_points <= 0)
    {
        return 0;
    }
    const int start = nearest_open_cell(nav, from.x, from.z, 3);
    const int goal = nearest_open_cell(nav, to.x, to.z, 5);
    if (start < 0 || goal < 0)
    {
        return 0;
    }
    if (nav->component[start] != nav->component[goal])
    {
        return 0;
    }
    if (nav_line_walkable(nav, from, to))
    {
        out_points[0] = to;
        if (out_complete != NULL)
        {
            *out_complete = true;
        }
        return 1;
    }

    ++nav->stamp;
    if (nav->stamp == 0u)
    {
        memset(nav->seen, 0, sizeof(nav->seen));
        memset(nav->closed, 0, sizeof(nav->closed));
        nav->stamp = 1u;
    }
    const unsigned int stamp = nav->stamp;
    nav->heap_count = 0;
    nav->g[start] = 0.0f;
    nav->parent[start] = -1;
    nav->seen[start] = stamp;
    heap_push(nav, octile(start, goal), start);

    int best = start;
    float best_h = octile(start, goal);
    bool found = false;
    int expansions = 0;
    static const int ox[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
    static const int oz[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };

    while (expansions < NAV_MAX_EXPANSIONS)
    {
        const int cell = heap_pop(nav);
        if (cell < 0)
        {
            break;
        }
        if (nav->closed[cell] == stamp)
        {
            continue;
        }
        nav->closed[cell] = stamp;
        ++expansions;
        if (cell == goal)
        {
            found = true;
            break;
        }
        const float h = octile(cell, goal);
        if (h < best_h)
        {
            best_h = h;
            best = cell;
        }
        const int x = cell % NAV_SIZE;
        const int z = cell / NAV_SIZE;
        for (int dir = 0; dir < 8; ++dir)
        {
            const int nx = x + ox[dir];
            const int nz = z + oz[dir];
            if (!cell_open(nav, nx, nz))
            {
                continue;
            }
            if (dir >= 4 && (!cell_open(nav, nx, z) || !cell_open(nav, x, nz)))
            {
                continue;   /* no cutting corners */
            }
            const int next = nz * NAV_SIZE + nx;
            if (nav->closed[next] == stamp)
            {
                continue;
            }
            const float cost = nav->g[cell] + (dir >= 4 ? SQRT2 : 1.0f);
            if (nav->seen[next] != stamp || cost < nav->g[next])
            {
                nav->seen[next] = stamp;
                nav->g[next] = cost;
                nav->parent[next] = cell;
                heap_push(nav, cost + octile(next, goal), next);
            }
        }
    }
    nav->last_expansions = expansions;

    const int end = found ? goal : best;
    if (end == start)
    {
        return 0;
    }

    /* Walk back to the start. */
    static int raw[MAX_RAW_PATH];
    int raw_count = 0;
    for (int cell = end; cell >= 0 && raw_count < MAX_RAW_PATH; cell = nav->parent[cell])
    {
        raw[raw_count++] = cell;
        if (cell == start)
        {
            break;
        }
    }
    /* raw is goal..start; reverse into start..goal order (dropping start). */
    for (int left = 0, right = raw_count - 1; left < right; ++left, --right)
    {
        const int swap = raw[left];
        raw[left] = raw[right];
        raw[right] = swap;
    }

    /* String pull: from each anchor jump to the last cell still in sight. */
    int count = 0;
    Vector3 anchor = from;
    int index = 1;
    while (index < raw_count && count < max_points)
    {
        int reach = index;
        while (reach + 1 < raw_count && nav_line_walkable(nav, anchor, cell_center(raw[reach + 1], from.y)))
        {
            ++reach;
        }
        Vector3 point = cell_center(raw[reach], from.y);
        if (reach == raw_count - 1 && found)
        {
            point = to;
        }
        out_points[count++] = point;
        anchor = point;
        index = reach + 1;
    }
    if (out_complete != NULL)
    {
        *out_complete = found && index >= raw_count;
    }
    return count;
}
