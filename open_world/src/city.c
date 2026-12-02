/*
 * city.c
 * ----------------------------------------------------------------------------
 * City storage, the collision grid and every spatial query (see city.h).
 *
 * Raycasts walk the collision grid cell by cell along the ray's XZ shadow
 * (a 2D DDA) and slab test the boxes in each cell, stopping as soon as the
 * best hit so far is closer than the far edge of the current cell.  A small
 * "mailbox" stamp keeps a box that spans many cells from being tested more
 * than once per query.
 * ----------------------------------------------------------------------------
 */

#include "city.h"

#include <math.h>
#include <string.h>

/* Query scratch: one stamp per box.  Not simulation state, just a cache that
 * lets const queries skip boxes they have already looked at. */
static unsigned int box_mark[MAX_CITY_BOXES];
static unsigned int mark_stamp = 0u;

static unsigned int next_stamp(void)
{
    ++mark_stamp;
    if (mark_stamp == 0u)
    {
        memset(box_mark, 0, sizeof(box_mark));
        mark_stamp = 1u;
    }
    return mark_stamp;
}

/* ========================================================================== */
/* RNG                                                                        */
/* ========================================================================== */

unsigned int city_rand(city_t *const city)
{
    unsigned int x = city->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    city->rng = x;
    return x;
}

float city_randf(city_t *const city, const float min_value, const float max_value)
{
    const float unit = (float)(city_rand(city) & 0xffffffu) / (float)0xffffff;
    return min_value + (max_value - min_value) * unit;
}

int city_randi(city_t *const city, const int min_value, const int max_value)
{
    if (max_value <= min_value)
    {
        return min_value;
    }
    const unsigned int span = (unsigned int)(max_value - min_value + 1);
    return min_value + (int)(city_rand(city) % span);
}

/* ========================================================================== */
/* Adding things                                                              */
/* ========================================================================== */

int city_add_box(city_t *const city, const Vector3 min, const Vector3 max,
                 const unsigned short flags)
{
    if (city->box_count >= MAX_CITY_BOXES)
    {
        return -1;
    }
    city_box_t *const box = &city->boxes[city->box_count];
    box->min = min;
    box->max = max;
    box->flags = flags;
    return city->box_count++;
}

int city_add_piece(city_t *const city, const Vector3 min, const Vector3 max, const facade_t facade,
                   const Color color, const roof_t roof)
{
    if (city->piece_count >= MAX_CITY_PIECES)
    {
        return -1;
    }
    city_piece_t *const piece = &city->pieces[city->piece_count];
    memset(piece, 0, sizeof(*piece));
    piece->min = min;
    piece->max = max;
    piece->facade = facade;
    piece->color = color;
    piece->roof = roof;
    piece->uv_offset_u = (unsigned char)(city_rand(city) % 8u);
    piece->uv_offset_v = (unsigned char)(city_rand(city) % 8u);
    piece->parapet = roof == ROOF_FLAT && (max.y - min.y) > 7.0f;
    return city->piece_count++;
}

int city_add_prop(city_t *const city, const prop_type_t type, const Vector3 position,
                  const Vector3 size, const float yaw, const Color color)
{
    if (city->prop_count >= MAX_CITY_PROPS)
    {
        return -1;
    }
    city_prop_t *const prop = &city->props[city->prop_count];
    prop->type = type;
    prop->position = position;
    prop->size = size;
    prop->yaw = yaw;
    prop->color = color;
    return city->prop_count++;
}

int city_add_marker(city_t *const city, const marker_kind_t kind, const int data,
                    const Vector3 position, const float yaw)
{
    if (city->marker_count >= MAX_CITY_MARKERS)
    {
        return -1;
    }
    city_marker_t *const marker = &city->markers[city->marker_count];
    marker->kind = kind;
    marker->data = data;
    marker->position = position;
    marker->yaw = yaw;
    return city->marker_count++;
}

void city_set_spot(city_t *const city, const spot_t spot, const Vector3 position, const float yaw)
{
    city->spots[spot] = position;
    city->spot_yaw[spot] = yaw;
    city->spot_valid[spot] = true;
}

/* ========================================================================== */
/* Collision grid                                                             */
/* ========================================================================== */

static int grid_coord(const float world)
{
    int cell = (int)floorf((world - COLLISION_ORIGIN) / COLLISION_CELL);
    if (cell < 0)
    {
        cell = 0;
    }
    if (cell >= COLLISION_GRID)
    {
        cell = COLLISION_GRID - 1;
    }
    return cell;
}

void city_build_grid(city_t *const city)
{
    memset(city->cell_count, 0, sizeof(city->cell_count));

    /* Pass 1: count references per cell. */
    for (int index = 0; index < city->box_count; ++index)
    {
        const city_box_t *const box = &city->boxes[index];
        const int x0 = grid_coord(box->min.x);
        const int x1 = grid_coord(box->max.x);
        const int z0 = grid_coord(box->min.z);
        const int z1 = grid_coord(box->max.z);
        for (int z = z0; z <= z1; ++z)
        {
            for (int x = x0; x <= x1; ++x)
            {
                ++city->cell_count[z * COLLISION_GRID + x];
            }
        }
    }

    /* Prefix sums give each cell its slice of `refs`. */
    int total = 0;
    for (int cell = 0; cell < COLLISION_GRID * COLLISION_GRID; ++cell)
    {
        city->cell_start[cell] = total;
        total += city->cell_count[cell];
        city->cell_count[cell] = 0;
    }
    if (total > MAX_COLLISION_REFS)
    {
        TraceLog(LOG_WARNING, "CITY: collision refs overflow (%d)", total);
    }

    /* Pass 2: fill. */
    for (int index = 0; index < city->box_count; ++index)
    {
        const city_box_t *const box = &city->boxes[index];
        const int x0 = grid_coord(box->min.x);
        const int x1 = grid_coord(box->max.x);
        const int z0 = grid_coord(box->min.z);
        const int z1 = grid_coord(box->max.z);
        for (int z = z0; z <= z1; ++z)
        {
            for (int x = x0; x <= x1; ++x)
            {
                const int cell = z * COLLISION_GRID + x;
                const int slot = city->cell_start[cell] + city->cell_count[cell];
                if (slot < MAX_COLLISION_REFS)
                {
                    city->refs[slot] = index;
                    ++city->cell_count[cell];
                }
            }
        }
    }
    city->ref_count = total < MAX_COLLISION_REFS ? total : MAX_COLLISION_REFS;
}

/* ========================================================================== */
/* Simple queries                                                             */
/* ========================================================================== */

const char *district_name(const district_t district)
{
    switch (district)
    {
    case DISTRICT_ELM:
        return "Elm Heights";
    case DISTRICT_SPIRE:
        return "The Spire";
    case DISTRICT_FOUNDRY:
        return "Foundry Row";
    case DISTRICT_DOCKS:
        return "Saltmarsh Docks";
    default:
        return "Port Calder";
    }
}

bool city_block_at(const float x, const float z, int *const out_block_x, int *const out_block_z)
{
    const int block_x = (int)floorf(x / BLOCK_PITCH);
    const int block_z = (int)floorf(z / BLOCK_PITCH);
    if (block_x < 0 || block_x >= CITY_BLOCKS || block_z < 0 || block_z >= CITY_BLOCKS)
    {
        return false;
    }
    const float local_x = x - (float)block_x * BLOCK_PITCH;
    const float local_z = z - (float)block_z * BLOCK_PITCH;
    if (local_x < ROAD_HALF_WIDTH || local_x > BLOCK_PITCH - ROAD_HALF_WIDTH ||
        local_z < ROAD_HALF_WIDTH || local_z > BLOCK_PITCH - ROAD_HALF_WIDTH)
    {
        return false;
    }
    *out_block_x = block_x;
    *out_block_z = block_z;
    return true;
}

district_t city_district_at(const city_t *const city, const float x, const float z)
{
    int block_x = (int)floorf(x / BLOCK_PITCH);
    int block_z = (int)floorf(z / BLOCK_PITCH);
    block_x = block_x < 0 ? 0 : (block_x >= CITY_BLOCKS ? CITY_BLOCKS - 1 : block_x);
    block_z = block_z < 0 ? 0 : (block_z >= CITY_BLOCKS ? CITY_BLOCKS - 1 : block_z);
    return city->blocks[block_z][block_x].district;
}

Rectangle city_block_curb_rect(const int block_x, const int block_z)
{
    return CLITERAL(Rectangle)
    {
        (float)block_x * BLOCK_PITCH + ROAD_HALF_WIDTH,
                                (float)block_z * BLOCK_PITCH + ROAD_HALF_WIDTH,
                                BLOCK_PITCH - 2.0f * ROAD_HALF_WIDTH,
                                BLOCK_PITCH - 2.0f * ROAD_HALF_WIDTH
                                }
                                ;
}

Rectangle city_block_lot_rect(const int block_x, const int block_z)
{
    const float inset = ROAD_HALF_WIDTH + SIDEWALK_WIDTH;
    return CLITERAL(Rectangle)
    {
        (float)block_x * BLOCK_PITCH + inset,
                                (float)block_z * BLOCK_PITCH + inset, BLOCK_PITCH - 2.0f * inset,
                                BLOCK_PITCH - 2.0f * inset
                                }
                                ;
}

/* Distance from `value` to the nearest road line (multiples of the pitch,
 * clamped to the city's span). */
static float road_line_distance(const float value)
{
    float line = roundf(value / BLOCK_PITCH);
    line = line < 0.0f ? 0.0f : (line > (float)CITY_BLOCKS ? (float)CITY_BLOCKS : line);
    return fabsf(value - line * BLOCK_PITCH);
}

bool city_on_road(const float x, const float z)
{
    const float lo = -ROAD_HALF_WIDTH;
    const float hi = CITY_SIZE + ROAD_HALF_WIDTH;
    if (x < lo || x > hi || z < lo || z > hi)
    {
        return false;
    }
    return road_line_distance(x) <= ROAD_HALF_WIDTH || road_line_distance(z) <= ROAD_HALF_WIDTH;
}

bool city_on_land(const float x, const float z)
{
    return x >= LAND_MIN && x <= LAND_MAX && z >= LAND_MIN && z <= LAND_MAX;
}

float city_base_height(const float x, const float z)
{
    if (!city_on_land(x, z))
    {
        return WATER_LEVEL;
    }
    return city_on_road(x, z) ? 0.0f : CURB_HEIGHT;
}

/* Squared distance from a point to a box's XZ footprint (0 inside). */
static float footprint_distance_sq(const city_box_t *const box, const float x, const float z)
{
    const float cx = x < box->min.x ? box->min.x : (x > box->max.x ? box->max.x : x);
    const float cz = z < box->min.z ? box->min.z : (z > box->max.z ? box->max.z : z);
    const float dx = x - cx;
    const float dz = z - cz;
    return dx * dx + dz * dz;
}

int city_query_boxes(const city_t *const city, const float min_x, const float min_z,
                     const float max_x, const float max_z, int *const out_boxes, const int max_out)
{
    const unsigned int stamp = next_stamp();
    const int x0 = grid_coord(min_x);
    const int x1 = grid_coord(max_x);
    const int z0 = grid_coord(min_z);
    const int z1 = grid_coord(max_z);
    int count = 0;
    for (int z = z0; z <= z1; ++z)
    {
        for (int x = x0; x <= x1; ++x)
        {
            const int cell = z * COLLISION_GRID + x;
            const int start = city->cell_start[cell];
            const int end = start + city->cell_count[cell];
            for (int ref = start; ref < end; ++ref)
            {
                const int index = city->refs[ref];
                if (box_mark[index] == stamp)
                {
                    continue;
                }
                box_mark[index] = stamp;
                const city_box_t *const box = &city->boxes[index];
                if (box->max.x < min_x || box->min.x > max_x || box->max.z < min_z ||
                    box->min.z > max_z)
                {
                    continue;
                }
                if (count < max_out)
                {
                    out_boxes[count++] = index;
                }
            }
        }
    }
    return count;
}

float city_ground_height(const city_t *const city, const float x, const float z, const float radius,
                         const float feet_y)
{
    float ground = city_base_height(x, z);
    int boxes[64];
    const int count =
        city_query_boxes(city, x - radius, z - radius, x + radius, z + radius, boxes, 64);
    const float stand_radius = radius * 0.6f;
    for (int index = 0; index < count; ++index)
    {
        const city_box_t *const box = &city->boxes[boxes[index]];
        if ((box->flags & BOX_FLAG_SOLID) == 0u)
        {
            continue;
        }
        if (box->max.y > feet_y + HUMAN_STEP_HEIGHT || box->max.y <= ground)
        {
            continue;
        }
        if (footprint_distance_sq(box, x, z) <= stand_radius * stand_radius)
        {
            ground = box->max.y;
        }
    }
    return ground;
}

bool city_point_free(const city_t *const city, const float x, const float z, const float radius)
{
    if (!city_on_land(x, z))
    {
        return false;
    }
    int boxes[64];
    const int count =
        city_query_boxes(city, x - radius, z - radius, x + radius, z + radius, boxes, 64);
    for (int index = 0; index < count; ++index)
    {
        const city_box_t *const box = &city->boxes[boxes[index]];
        if ((box->flags & BOX_FLAG_SOLID) == 0u || box->max.y < CURB_HEIGHT + HUMAN_STEP_HEIGHT)
        {
            continue;
        }
        if (footprint_distance_sq(box, x, z) < radius * radius)
        {
            return false;
        }
    }
    return true;
}

/* ========================================================================== */
/* Raycast                                                                    */
/* ========================================================================== */

/* Slab test.  On a hit writes the entry distance and the face normal. */
static bool ray_box(const city_box_t *const box, const Vector3 origin, const Vector3 dir,
                    const float max_distance, float *const out_t, Vector3 *const out_normal)
{
    float t_enter = 0.0f;
    float t_exit = max_distance;
    int enter_axis = -1;
    float enter_sign = 0.0f;
    const float o[3] =
    {
        origin.x, origin.y, origin.z
    }
    ;
    const float d[3] =
    {
        dir.x, dir.y, dir.z
    }
    ;
    const float lo[3] =
    {
        box->min.x, box->min.y, box->min.z
    }
    ;
    const float hi[3] =
    {
        box->max.x, box->max.y, box->max.z
    }
    ;

    for (int axis = 0; axis < 3; ++axis)
    {
        if (fabsf(d[axis]) < 1.0e-8f)
        {
            if (o[axis] < lo[axis] || o[axis] > hi[axis])
            {
                return false;
            }
            continue;
        }
        const float inv = 1.0f / d[axis];
        float t0 = (lo[axis] - o[axis]) * inv;
        float t1 = (hi[axis] - o[axis]) * inv;
        float sign = -1.0f;
        if (t0 > t1)
        {
            const float swap = t0;
            t0 = t1;
            t1 = swap;
            sign = 1.0f;
        }
        if (t0 > t_enter)
        {
            t_enter = t0;
            enter_axis = axis;
            enter_sign = sign;
        }
        if (t1 < t_exit)
        {
            t_exit = t1;
        }
        if (t_enter > t_exit)
        {
            return false;
        }
    }
    if (enter_axis < 0)
    {
        /* Started inside the box. */
        *out_t = 0.0f;
        *out_normal = CLITERAL(Vector3)
        {
            -dir.x, -dir.y, -dir.z
        }
        ;
        return true;
    }
    *out_t = t_enter;
    Vector3 normal =
    {
        0.0f, 0.0f, 0.0f
    }
    ;
    if (enter_axis == 0)
    {
        normal.x = enter_sign;
    }
    else if (enter_axis == 1)
    {
        normal.y = enter_sign;
    }
    else
    {
        normal.z = enter_sign;
    }
    *out_normal = normal;
    return true;
}

city_hit_t city_raycast(const city_t *const city, const Vector3 origin, const Vector3 dir,
                        const float max_distance, const unsigned short flag_mask)
{
    city_hit_t result;
    memset(&result, 0, sizeof(result));
    result.box = -1;
    result.distance = max_distance;

    /* The pavement (or the harbor) first: a plane at the base height. */
    if (dir.y < -1.0e-5f)
    {
        float t = (0.0f - origin.y) / dir.y;
        if (t >= 0.0f && t < result.distance)
        {
            const float px = origin.x + dir.x * t;
            const float pz = origin.z + dir.z * t;
            const float base = city_base_height(px, pz);
            t = (base - origin.y) / dir.y;
            if (t >= 0.0f && t < result.distance)
            {
                result.hit = true;
                result.distance = t;
                result.normal = CLITERAL(Vector3)
                {
                    0.0f, 1.0f, 0.0f
                }
                ;
            }
        }
    }

    /* 2D DDA across the collision grid. */
    const unsigned int stamp = next_stamp();
    float pos_x = (origin.x - COLLISION_ORIGIN) / COLLISION_CELL;
    float pos_z = (origin.z - COLLISION_ORIGIN) / COLLISION_CELL;
    int cell_x = (int)floorf(pos_x);
    int cell_z = (int)floorf(pos_z);
    const int step_x = dir.x > 0.0f ? 1 : -1;
    const int step_z = dir.z > 0.0f ? 1 : -1;
    const float inv_x = fabsf(dir.x) > 1.0e-8f ? COLLISION_CELL / fabsf(dir.x) : 1.0e30f;
    const float inv_z = fabsf(dir.z) > 1.0e-8f ? COLLISION_CELL / fabsf(dir.z) : 1.0e30f;
    float next_x =
        fabsf(dir.x) > 1.0e-8f
            ? ((step_x > 0 ? (floorf(pos_x) + 1.0f - pos_x) : (pos_x - floorf(pos_x))) * inv_x)
            : 1.0e30f;
    float next_z =
        fabsf(dir.z) > 1.0e-8f
            ? ((step_z > 0 ? (floorf(pos_z) + 1.0f - pos_z) : (pos_z - floorf(pos_z))) * inv_z)
            : 1.0e30f;
    float cell_t = 0.0f;

    for (int guard = 0; guard < COLLISION_GRID * 3; ++guard)
    {
        if (cell_x >= 0 && cell_x < COLLISION_GRID && cell_z >= 0 && cell_z < COLLISION_GRID)
        {
            const int cell = cell_z * COLLISION_GRID + cell_x;
            const int start = city->cell_start[cell];
            const int end = start + city->cell_count[cell];
            for (int ref = start; ref < end; ++ref)
            {
                const int index = city->refs[ref];
                if (box_mark[index] == stamp)
                {
                    continue;
                }
                box_mark[index] = stamp;
                const city_box_t *const box = &city->boxes[index];
                if ((box->flags & flag_mask) == 0u)
                {
                    continue;
                }
                float t;
                Vector3 normal;
                if (ray_box(box, origin, dir, result.distance, &t, &normal) && t < result.distance)
                {
                    result.hit = true;
                    result.distance = t;
                    result.normal = normal;
                    result.box = index;
                }
            }
        }
        else if ((cell_x < 0 && step_x < 0) || (cell_x >= COLLISION_GRID && step_x > 0) ||
                 (cell_z < 0 && step_z < 0) || (cell_z >= COLLISION_GRID && step_z > 0))
        {
            break;
        }

        /* Advance to the next cell. */
        if (next_x < next_z)
        {
            cell_t = next_x;
            next_x += inv_x;
            cell_x += step_x;
        }
        else
        {
            cell_t = next_z;
            next_z += inv_z;
            cell_z += step_z;
        }
        if (cell_t > result.distance || cell_t > max_distance)
        {
            break;
        }
    }

    if (result.hit)
    {
        result.point = CLITERAL(Vector3)
        {
            origin.x + dir.x * result.distance,
                                          origin.y + dir.y * result.distance,
                                          origin.z + dir.z * result.distance
                                          }
                                          ;
    }
    return result;
}

bool city_line_clear(const city_t *const city, const Vector3 from, const Vector3 to,
                     const unsigned short flag_mask)
{
    const Vector3 delta =
    {
        to.x - from.x, to.y - from.y, to.z - from.z
    }
    ;
    const float length = sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    if (length < 1.0e-4f)
    {
        return true;
    }
    const Vector3 dir =
    {
        delta.x / length, delta.y / length, delta.z / length
    }
    ;
    const city_hit_t hit = city_raycast(city, from, dir, length, flag_mask);
    return !hit.hit || hit.distance >= length - 0.05f;
}
