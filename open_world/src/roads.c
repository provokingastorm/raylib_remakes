/*
 * roads.c
 * ----------------------------------------------------------------------------
 * Road graph queries and routing (see roads.h).
 * ----------------------------------------------------------------------------
 */

#include "roads.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int road_node(const int i, const int j)
{
    if (i < 0 || i >= ROAD_NODES || j < 0 || j >= ROAD_NODES)
    {
        return -1;
    }
    return j * ROAD_NODES + i;
}

int road_node_i(const int node)
{
    return node % ROAD_NODES;
}

int road_node_j(const int node)
{
    return node / ROAD_NODES;
}

Vector3 road_node_position(const int node)
{
    return CLITERAL(Vector3)
    {
        (float)road_node_i(node) * BLOCK_PITCH, 0.0f,
                              (float)road_node_j(node) * BLOCK_PITCH
                              }
                              ;
}

static int clamp_index(const int value, const int max_value)
{
    return value < 0 ? 0 : (value > max_value ? max_value : value);
}

int road_nearest_node(const Vector3 point)
{
    const int i = clamp_index((int)roundf(point.x / BLOCK_PITCH), ROAD_NODES - 1);
    const int j = clamp_index((int)roundf(point.z / BLOCK_PITCH), ROAD_NODES - 1);
    return road_node(i, j);
}

int road_neighbors(const int node, int out_nodes[4])
{
    const int i = road_node_i(node);
    const int j = road_node_j(node);
    int count = 0;
    const int di[4] =
    {
        1, -1, 0, 0
    }
    ;
    const int dj[4] =
    {
        0, 0, 1, -1
    }
    ;
    for (int dir = 0; dir < 4; ++dir)
    {
        const int next = road_node(i + di[dir], j + dj[dir]);
        if (next >= 0)
        {
            out_nodes[count++] = next;
        }
    }
    return count;
}

bool road_adjacent(const int a, const int b)
{
    if (a < 0 || b < 0)
    {
        return false;
    }
    const int di = abs(road_node_i(a) - road_node_i(b));
    const int dj = abs(road_node_j(a) - road_node_j(b));
    return di + dj == 1;
}

Vector3 road_direction(const int a, const int b)
{
    const Vector3 pa = road_node_position(a);
    const Vector3 pb = road_node_position(b);
    const float dx = pb.x - pa.x;
    const float dz = pb.z - pa.z;
    const float length = sqrtf(dx * dx + dz * dz);
    if (length < 1.0e-4f)
    {
        return CLITERAL(Vector3)
        {
            0.0f, 0.0f, 1.0f
        }
        ;
    }
    return CLITERAL(Vector3)
    {
        dx / length, 0.0f, dz / length
    }
    ;
}

/* Right hand side of a travel direction (see config.h). */
static Vector3 right_of(const Vector3 dir)
{
    return CLITERAL(Vector3)
    {
        -dir.z, 0.0f, dir.x
    }
    ;
}

Vector3 road_lane_point(const int a, const int b, const float distance)
{
    const Vector3 pa = road_node_position(a);
    const Vector3 dir = road_direction(a, b);
    const Vector3 right = right_of(dir);
    return CLITERAL(Vector3)
    {
        pa.x + dir.x * distance + right.x * LANE_OFFSET, 0.0f,
                              pa.z + dir.z * distance + right.z * LANE_OFFSET
                              }
                              ;
}

Vector3 road_turn_point(const int a, const int b, const int c)
{
    const Vector3 pb = road_node_position(b);
    const Vector3 d1 = road_direction(a, b);
    const Vector3 r1 = right_of(d1);
    if (c < 0 || c == a)
    {
        return CLITERAL(Vector3)
        {
            pb.x + r1.x * LANE_OFFSET, 0.0f, pb.z + r1.z * LANE_OFFSET
        }
        ;
    }
    const Vector3 d2 = road_direction(b, c);
    const float straight = d1.x * d2.x + d1.z * d2.z;
    if (straight > 0.9f)
    {
        return CLITERAL(Vector3)
        {
            pb.x + r1.x * LANE_OFFSET, 0.0f, pb.z + r1.z * LANE_OFFSET
        }
        ;
    }
    /* Perpendicular lanes cross at b + (r1 + r2) * offset. */
    const Vector3 r2 = right_of(d2);
    return CLITERAL(Vector3)
    {
        pb.x + (r1.x + r2.x) * LANE_OFFSET, 0.0f,
                              pb.z + (r1.z + r2.z) * LANE_OFFSET
                              }
                              ;
}

bool road_node_in_district(const city_t *const city, const int node, const district_t district)
{
    const int i = road_node_i(node);
    const int j = road_node_j(node);
    for (int dj = -1; dj <= 0; ++dj)
    {
        for (int di = -1; di <= 0; ++di)
        {
            const int bx = i + di;
            const int bz = j + dj;
            if (bx < 0 || bx >= CITY_BLOCKS || bz < 0 || bz >= CITY_BLOCKS)
            {
                continue;
            }
            if (city->blocks[bz][bx].district == district)
            {
                return true;
            }
        }
    }
    return false;
}

int road_find_route(const int from, const int to, int *const out_nodes, const int max_nodes)
{
    if (from < 0 || to < 0 || from == to)
    {
        return 0;
    }
    int previous[ROAD_NODE_COUNT];
    int queue[ROAD_NODE_COUNT];
    for (int node = 0; node < ROAD_NODE_COUNT; ++node)
    {
        previous[node] = -2;
    }
    int head = 0;
    int tail = 0;
    queue[tail++] = from;
    previous[from] = -1;
    while (head < tail)
    {
        const int node = queue[head++];
        if (node == to)
        {
            break;
        }
        int neighbors[4];
        const int count = road_neighbors(node, neighbors);
        for (int index = 0; index < count; ++index)
        {
            const int next = neighbors[index];
            if (previous[next] == -2)
            {
                previous[next] = node;
                queue[tail++] = next;
            }
        }
    }
    if (previous[to] == -2)
    {
        return 0;
    }
    int length = 0;
    for (int node = to; node != from; node = previous[node])
    {
        ++length;
    }
    if (length > max_nodes)
    {
        return 0;
    }
    int index = length - 1;
    for (int node = to; node != from; node = previous[node])
    {
        out_nodes[index--] = node;
    }
    return length;
}

Vector3 road_walk_waypoint(const Vector3 from, const Vector3 goal, const float direct_range)
{
    const float gx = goal.x - from.x;
    const float gz = goal.z - from.z;
    if (gx * gx + gz * gz < direct_range * direct_range)
    {
        return goal;
    }
    const int target = road_nearest_node(goal);
    /* Of the four corners around us, the one that leaves the least to walk. */
    const int base_i = clamp_index((int)floorf(from.x / BLOCK_PITCH), ROAD_NODES - 1);
    const int base_j = clamp_index((int)floorf(from.z / BLOCK_PITCH), ROAD_NODES - 1);
    int best_node = -1;
    float best_cost = 1.0e9f;
    for (int dj = 0; dj <= 1; ++dj)
    {
        for (int di = 0; di <= 1; ++di)
        {
            const int node = road_node(clamp_index(base_i + di, ROAD_NODES - 1),
                                       clamp_index(base_j + dj, ROAD_NODES - 1));
            const Vector3 at = road_node_position(node);
            const float dx = at.x - from.x;
            const float dz = at.z - from.z;
            int route[MAX_ROUTE_NODES];
            const int hops =
                node == target ? 0 : road_find_route(node, target, route, MAX_ROUTE_NODES);
            const float cost = sqrtf(dx * dx + dz * dz) + (float)hops * BLOCK_PITCH;
            if (cost < best_cost)
            {
                best_cost = cost;
                best_node = node;
            }
        }
    }
    if (best_node < 0 || best_node == target)
    {
        return goal;
    }
    const Vector3 corner = road_node_position(best_node);
    const float cx = corner.x - from.x;
    const float cz = corner.z - from.z;
    if (cx * cx + cz * cz > 9.0f * 9.0f)
    {
        return corner;
    }
    int route[MAX_ROUTE_NODES];
    const int hops = road_find_route(best_node, target, route, MAX_ROUTE_NODES);
    return hops > 0 ? road_node_position(route[0]) : goal;
}

void road_nearest_lane(const Vector3 point, int *const out_a, int *const out_b,
                       float *const out_distance)
{
    const float line_x = roundf(point.x / BLOCK_PITCH);
    const float line_z = roundf(point.z / BLOCK_PITCH);
    const float dx = fabsf(point.x - line_x * BLOCK_PITCH);
    const float dz = fabsf(point.z - line_z * BLOCK_PITCH);

    if (dz <= dx)
    {
        /* East-west road at z = line_z. */
        const int j = clamp_index((int)line_z, ROAD_NODES - 1);
        const int i = clamp_index((int)floorf(point.x / BLOCK_PITCH), ROAD_NODES - 2);
        const bool south_half = point.z > (float)j * BLOCK_PITCH;
        *out_a = south_half ? road_node(i, j) : road_node(i + 1, j);
        *out_b = south_half ? road_node(i + 1, j) : road_node(i, j);
    }
    else
    {
        /* North-south road at x = line_x. */
        const int i = clamp_index((int)line_x, ROAD_NODES - 1);
        const int j = clamp_index((int)floorf(point.z / BLOCK_PITCH), ROAD_NODES - 2);
        const bool east_half = point.x > (float)i * BLOCK_PITCH;
        *out_a = east_half ? road_node(i, j + 1) : road_node(i, j);
        *out_b = east_half ? road_node(i, j) : road_node(i, j + 1);
    }
    const Vector3 pa = road_node_position(*out_a);
    const Vector3 dir = road_direction(*out_a, *out_b);
    float along = (point.x - pa.x) * dir.x + (point.z - pa.z) * dir.z;
    along = along < 0.0f ? 0.0f : (along > BLOCK_PITCH ? BLOCK_PITCH : along);
    *out_distance = along;
}
