/*
 * citygen.c
 * ----------------------------------------------------------------------------
 * The city as text, and the block generators that turn each glyph into
 * buildings, props, spots and collision boxes.
 *
 * The map is CITY_BLOCKS rows of CITY_BLOCKS glyphs, north (row 0) first,
 * west (column 0) on the left:
 *
 *   H houses          R apartments       O offices          T towers
 *   P park            L parking plaza    W warehouses       C container yard
 *   F factory         K gang hideout     D Lantern Diner    A hospital
 *   $ Calder Hardware G Teo's garage     V Vane Tower       Y truck yard
 *   Q Tidewater HQ    E Elm Commons
 *
 * Districts follow from position: the three southern rows are Saltmarsh
 * Docks, then the three western columns are Elm Heights, the three eastern
 * columns Foundry Row, and the middle is The Spire.
 *
 * Every generator works inside the block's lot (the square inside the
 * sidewalks) and builds with a deterministic RNG seeded from the city seed.
 * ----------------------------------------------------------------------------
 */

#include "city.h"
#include "interior.h"

#include <math.h>
#include <string.h>

#include "level_data.h"

/* ========================================================================== */
/* The map                                                                    */
/* ========================================================================== */

const char *city_map_row(const int row)
{
    static char rows[CITY_BLOCKS][CITY_BLOCKS + 1];
    static bool initialized = false;
    if (!initialized)
    {
        city_layout_default(rows);
        initialized = true;
    }
    return (row >= 0 && row < CITY_BLOCKS) ? rows[row] : "";
}

static block_type_t block_type_of(const char glyph)
{
    switch (glyph)
    {
    case 'H':
        return BLOCK_HOUSES;
    case 'R':
        return BLOCK_APARTMENTS;
    case 'O':
        return BLOCK_OFFICES;
    case 'T':
        return BLOCK_TOWERS;
    case 'P':
        return BLOCK_PARK;
    case 'L':
        return BLOCK_PLAZA;
    case 'W':
        return BLOCK_WAREHOUSES;
    case 'C':
        return BLOCK_CONTAINERS;
    case 'F':
        return BLOCK_FACTORY;
    case 'K':
        return BLOCK_HIDEOUT;
    case 'D':
        return BLOCK_DINER;
    case 'A':
        return BLOCK_HOSPITAL;
    case '$':
        return BLOCK_SHOP;
    case 'G':
        return BLOCK_GARAGE;
    case 'V':
        return BLOCK_VANE;
    case 'Y':
        return BLOCK_TRUCK_YARD;
    case 'Q':
        return BLOCK_TIDE_HQ;
    case 'E':
        return BLOCK_COMMONS;
    default:
        return BLOCK_PLAZA;
    }
}

static district_t district_of(const int block_x, const int block_z)
{
    if (block_z >= 7)
    {
        return DISTRICT_DOCKS;
    }
    if (block_x <= 2)
    {
        return DISTRICT_ELM;
    }
    if (block_x >= 7)
    {
        return DISTRICT_FOUNDRY;
    }
    return DISTRICT_SPIRE;
}

/* ========================================================================== */
/* Palettes                                                                   */
/* ========================================================================== */

static const Color office_colors[] =
{
    {
        120, 138, 158, 255
    }
    ,
    {
        92, 118, 140, 255
    }
    ,
    {
        150, 160, 170, 255
    }
    ,
    {
        176, 168, 150, 255
    }
    ,
    {
        96, 112, 120, 255
    }
    ,
    {
        140, 150, 132, 255
    }
    ,
    {
        110, 126, 150, 255
    }
    ,
    {
        164, 150, 136, 255
    }
    ,
}
;
static const Color apartment_colors[] =
{
    {
        156, 86, 66, 255
    }
    ,
    {
        172, 112, 82, 255
    }
    ,
    {
        200, 184, 152, 255
    }
    ,
    {
        124, 98, 86, 255
    }
    ,
    {
        170, 142, 120, 255
    }
    ,
    {
        116, 124, 142, 255
    }
    ,
    {
        190, 152, 112, 255
    }
    ,
    {
        140, 76, 70, 255
    }
    ,
}
;
static const Color industrial_colors[] =
{
    {
        132, 132, 126, 255
    }
    ,
    {
        150, 112, 86, 255
    }
    ,
    {
        112, 122, 102, 255
    }
    ,
    {
        162, 156, 142, 255
    }
    ,
    {
        98, 102, 110, 255
    }
    ,
    {
        120, 104, 92, 255
    }
    ,
}
;
static const Color house_colors[] =
{
    {
        206, 176, 146, 255
    }
    ,
    {
        172, 192, 204, 255
    }
    ,
    {
        214, 204, 164, 255
    }
    ,
    {
        186, 146, 134, 255
    }
    ,
    {
        156, 176, 146, 255
    }
    ,
    {
        222, 214, 204, 255
    }
    ,
    {
        180, 160, 196, 255
    }
    ,
}
;
static const Color container_colors[] =
{
    {
        168, 52, 40, 255
    }
    ,
    {
        40, 84, 150, 255
    }
    ,
    {
        46, 120, 70, 255
    }
    ,
    {
        214, 120, 36, 255
    }
    ,
    {
        210, 180, 50, 255
    }
    ,
    {
        40, 130, 130, 255
    }
    ,
    {
        200, 200, 196, 255
    }
    ,
    {
        120, 60, 110, 255
    }
    ,
}
;

#define PALETTE_PICK(city, palette)                                                                \
    (palette[city_randi((city), 0, (int)(sizeof(palette) / sizeof(palette[0])) - 1)])

static const Color gang_colors[DISTRICT_COUNT] =
{
    {
        200, 200, 200, 255
    }
    , /* Elm: nobody                                  */
    {
        150, 70, 200, 255
    }
    ,  /* Velvet Syndicate                             */
    {
        235, 120, 30, 255
    }
    ,  /* Cinder Crew                                  */
    {
        30, 170, 160, 255
    }
    ,  /* Tidewater Kings                              */
}
;

/* ========================================================================== */
/* Lots and small helpers                                                     */
/* ========================================================================== */

typedef struct lot_s
{
    float x0, z0, x1, z1; /* lot rectangle (inside the sidewalks)     */
    float cx, cz;
    int block_x, block_z;
    district_t district;
}
lot_t;

#define GROUND CURB_HEIGHT

static Vector3 v3(const float x, const float y, const float z)
{
    return CLITERAL(Vector3)
    {
        x, y, z
    }
    ;
}

static Color shade(const Color color, const float factor)
{
    const float r = (float)color.r * factor;
    const float g = (float)color.g * factor;
    const float b = (float)color.b * factor;
    return CLITERAL(Color)
    {
        (unsigned char)(r > 255.0f ? 255.0f : r),
                            (unsigned char)(g > 255.0f ? 255.0f : g),
                            (unsigned char)(b > 255.0f ? 255.0f : b), 255
                            }
                            ;
}

/* First box added by the block being generated.  The collision grid is only
 * rebuilt between blocks, so free-space checks also scan these by hand. */
static int block_box_start = 0;

/* True when a circle at (x, z) touches no tall solid box, including boxes
 * this block has added since the grid was last built. */
static bool spot_free(const city_t *const city, const float x, const float z, const float radius)
{
    if (!city_point_free(city, x, z, radius))
    {
        return false;
    }
    for (int index = block_box_start; index < city->box_count; ++index)
    {
        const city_box_t *const box = &city->boxes[index];
        if ((box->flags & BOX_FLAG_SOLID) == 0u)
        {
            continue;
        }
        const float cx = x < box->min.x ? box->min.x : (x > box->max.x ? box->max.x : x);
        const float cz = z < box->min.z ? box->min.z : (z > box->max.z ? box->max.z : z);
        if ((x - cx) * (x - cx) + (z - cz) * (z - cz) < radius * radius)
        {
            return false;
        }
    }
    return true;
}

/* A building volume: rendered piece + solid collision box. */
static void building(city_t *const city, const float x0, const float z0, const float x1,
                     const float z1, const float height, const facade_t facade, const Color color,
                     const roof_t roof)
{
    const Vector3 min = v3(x0, 0.0f, z0);
    const Vector3 max = v3(x1, height, z1);
    city_add_piece(city, min, max, facade, color, roof);
    float top = height;
    if (roof != ROOF_FLAT)
    {
        const float span = roof == ROOF_GABLE_X ? (z1 - z0) : (x1 - x0);
        top += span * 0.30f;
    }
    city_add_box(city, min, v3(x1, top, z1), BOX_FLAG_SOLID | BOX_FLAG_SHOTS | BOX_FLAG_BUILDING);
}

/* A volume stacked on top of another (tower above a podium). */
static void building_on(city_t *const city, const float x0, const float z0, const float x1,
                        const float z1, const float base, const float top, const facade_t facade,
                        const Color color)
{
    const int piece =
        city_add_piece(city, v3(x0, base, z0), v3(x1, top, z1), facade, color, ROOF_FLAT);
    (void)piece;
    city_add_box(city, v3(x0, base, z0), v3(x1, top, z1),
                 BOX_FLAG_SOLID | BOX_FLAG_SHOTS | BOX_FLAG_BUILDING);
}

/* A prop plus an axis aligned collision box around its (yawed) extents. */
static void solid_prop(city_t *const city, const prop_type_t type, const float x, const float z,
                       const float base, const Vector3 size, const float yaw, const Color color,
                       const unsigned short flags)
{
    city_add_prop(city, type, v3(x, base, z), size, yaw, color);
    const float c = fabsf(cosf(yaw));
    const float s = fabsf(sinf(yaw));
    const float half_x = 0.5f * (size.x * c + size.z * s);
    const float half_z = 0.5f * (size.x * s + size.z * c);
    city_add_box(city, v3(x - half_x, base, z - half_z), v3(x + half_x, base + size.y, z + half_z),
                 flags);
}

#define COVER_FLAGS (BOX_FLAG_SOLID | BOX_FLAG_SHOTS | BOX_FLAG_COVER)

static void crate(city_t *const city, const float x, const float z, const float yaw)
{
    const float size = city_randf(city, 1.15f, 1.4f);
    const Color wood =
    {
        (unsigned char)city_randi(city, 140, 170), 110, 70, 255
    }
    ;
    solid_prop(city, PROP_CRATE, x, z, GROUND, v3(size, size * 0.92f, size), yaw, wood,
               COVER_FLAGS);
}

static void barrier(city_t *const city, const float x, const float z, const float yaw)
{
    solid_prop(city, PROP_BARRIER, x, z, GROUND, v3(2.6f, 1.05f, 0.65f), yaw,
               CLITERAL(Color)
               {
                   182, 180, 172, 255
               }
               , COVER_FLAGS);
}

static void barrel(city_t *const city, const float x, const float z, const Color color)
{
    solid_prop(city, PROP_BARREL, x, z, GROUND, v3(0.75f, 1.1f, 0.75f), 0.0f, color, COVER_FLAGS);
}

static void planter(city_t *const city, const float x, const float z, const float yaw)
{
    solid_prop(city, PROP_PLANTER, x, z, GROUND, v3(2.6f, 0.95f, 1.3f), yaw,
               CLITERAL(Color)
               {
                   150, 146, 138, 255
               }
               , COVER_FLAGS);
}

static void dumpster(city_t *const city, const float x, const float z, const float yaw)
{
    const Color colors[3] =
    {
        {
            40, 90, 60, 255
        }
        ,
        {
            60, 70, 110, 255
        }
        ,
        {
            120, 60, 40, 255
        }
    }
    ;
    solid_prop(city, PROP_DUMPSTER, x, z, GROUND, v3(2.1f, 1.3f, 1.3f), yaw,
               colors[city_randi(city, 0, 2)], COVER_FLAGS);
}

static void bench(city_t *const city, const float x, const float z, const float yaw)
{
    solid_prop(city, PROP_BENCH, x, z, GROUND, v3(1.8f, 0.5f, 0.6f), yaw,
               CLITERAL(Color)
               {
                   120, 86, 60, 255
               }
               , BOX_FLAG_SOLID);
}

static void tree(city_t *const city, const float x, const float z, const float scale)
{
    const Color leaves =
    {
        (unsigned char)city_randi(city, 50, 80),
                           (unsigned char)city_randi(city, 105, 140),
                           (unsigned char)city_randi(city, 50, 70), 255
                           }
                           ;
    const float yaw = city_randf(city, 0.0f, 6.28f);
    if (city->breakable_count >= MAX_CITY_BREAKABLES)
    {
        return;
    }
    /* Drawn and knocked over by breakables.c / render.c, not as a prop. */
    city_breakable_t *const item = &city->breakables[city->breakable_count++];
    item->kind = BREAKABLE_TREE;
    item->base = v3(x, GROUND, z);
    item->yaw = yaw;
    item->size = v3(3.2f * scale, 6.5f * scale, 3.2f * scale);
    item->color = leaves;
    item->box = city_add_box(city, v3(x - 0.25f, GROUND, z - 0.25f),
                             v3(x + 0.25f, GROUND + 3.0f, z + 0.25f),
                             BOX_FLAG_SOLID | BOX_FLAG_SHOTS | BOX_FLAG_BREAKABLE);
}

/* A street lamp.  Posts are drawn and knocked over by breakables.c /
 * render.c, not as props. */
static void lamp(city_t *const city, const float x, const float z, const float yaw)
{
    if (city->lamp_count >= MAX_CITY_LAMPS || city->breakable_count >= MAX_CITY_BREAKABLES)
    {
        return;
    }
    const int box = city_add_box(city, v3(x - 0.14f, GROUND, z - 0.14f),
                                 v3(x + 0.14f, GROUND + LAMP_POST_HEIGHT, z + 0.14f),
                                 BOX_FLAG_SOLID | BOX_FLAG_BREAKABLE);
    const Vector3 arm =
    {
        sinf(yaw) * 1.1f, 0.0f, cosf(yaw) * 1.1f
    }
    ;
    city->lamps[city->lamp_count] = v3(x + arm.x, GROUND + 5.45f, z + arm.z);
    city_breakable_t *const item = &city->breakables[city->breakable_count];
    item->kind = BREAKABLE_LAMP;
    item->base = v3(x, GROUND, z);
    item->yaw = yaw;
    item->size = v3(0.25f, LAMP_POST_HEIGHT, 0.25f);
    item->color = CLITERAL(Color){ 70, 74, 80, 255 };
    item->box = box;
    city->lamp_breakable[city->lamp_count] = city->breakable_count;
    city->breakable_count += 1;
    city->lamp_count += 1;
}

static void traffic_light(city_t *const city, const int node, const int slot,
                          const bool east_west, const float x, const float z, const float yaw)
{
    if (city->breakable_count >= MAX_CITY_BREAKABLES)
    {
        return;
    }
    const int box = city_add_box(city, v3(x - 0.42f, GROUND, z - 0.42f),
                                 v3(x + 0.42f, GROUND + 5.4f, z + 0.42f),
                                 BOX_FLAG_SOLID | BOX_FLAG_SHOTS | BOX_FLAG_BREAKABLE);
    if (box < 0)
    {
        return;
    }
    const int index = city->breakable_count++;
    city_breakable_t *const item = &city->breakables[index];
    item->kind = BREAKABLE_TRAFFIC_LIGHT;
    item->base = v3(x, GROUND, z);
    item->yaw = yaw;
    item->size = v3(0.16f, 5.4f, 0.16f);
    item->color = CLITERAL(Color){ 72, 76, 82, 255 };
    item->box = box;
    item->signal_node = node;
    item->signal_east_west = east_west;
    city->traffic_light_breakables[node][slot] = index;
}

static void traffic_lights(city_t *const city)
{
    for (int j = 0; j < ROAD_NODES; ++j)
    {
        for (int i = 0; i < ROAD_NODES; ++i)
        {
            const int node = j * ROAD_NODES + i;
            const float x = (float)i * BLOCK_PITCH;
            const float z = (float)j * BLOCK_PITCH;
            traffic_light(city, node, 0, true, x - 6.2f, z - 6.2f, PI * 0.5f);
            traffic_light(city, node, 1, true, x + 6.2f, z + 6.2f, -PI * 0.5f);
            traffic_light(city, node, 2, false, x + 6.2f, z - 6.2f, 0.0f);
            traffic_light(city, node, 3, false, x - 6.2f, z + 6.2f, PI);
        }
    }
}

static void flat(city_t *const city, const prop_type_t type, const float x0, const float z0,
                 const float x1, const float z1, const float lift, const Color color)
{
    city_add_prop(city, type, v3((x0 + x1) * 0.5f, GROUND + lift, (z0 + z1) * 0.5f),
                  v3(x1 - x0, 0.0f, z1 - z0), 0.0f, color);
}

static void sign(city_t *const city, const float x, const float y, const float z, const float width,
                 const float height, const float yaw, const Color glow)
{
    city_add_prop(city, PROP_SIGN, v3(x, y, z), v3(width, height, 0.3f), yaw, glow);
}

/* An awning over a doorway: overhead, so it blocks bullets and the camera
 * but not people. */
static void awning(city_t *const city, const float x, const float y, const float z,
                   const float width, const float depth, const Color color)
{
    const float thickness = 0.25f;
    city_add_prop(city, PROP_AWNING, v3(x, y, z), v3(width, thickness, depth), 0.0f, color);
    city_add_box(city, v3(x - width * 0.5f, y, z - depth * 0.5f),
                 v3(x + width * 0.5f, y + thickness, z + depth * 0.5f), BOX_FLAG_SHOTS);
}

static void banner(city_t *const city, const float x, const float z, const Color color)
{
    city_add_prop(city, PROP_BANNER, v3(x, GROUND, z), v3(1.4f, 4.6f, 0.1f),
                  city_randf(city, 0.0f, 6.28f), color);
    city_add_box(city, v3(x - 0.1f, GROUND, z - 0.1f), v3(x + 0.1f, GROUND + 4.6f, z + 0.1f),
                 BOX_FLAG_SOLID);
}

static void roof_clutter(city_t *const city, const float x0, const float z0, const float x1,
                         const float z1, const float top, const bool water_tower)
{
    const int count = city_randi(city, 1, 3);
    for (int index = 0; index < count; ++index)
    {
        const float x = city_randf(city, x0 + 2.5f, x1 - 2.5f);
        const float z = city_randf(city, z0 + 2.5f, z1 - 2.5f);
        city_add_prop(city, PROP_AC_UNIT, v3(x, top, z),
                      v3(city_randf(city, 1.8f, 3.2f), city_randf(city, 1.0f, 1.8f),
                         city_randf(city, 1.6f, 2.6f)),
                      0.0f, CLITERAL(Color)
                      {
                          150, 152, 150, 255
                      }
                      );
    }
    if (water_tower && (x1 - x0) > 8.0f && (z1 - z0) > 8.0f)
    {
        city_add_prop(
            city, PROP_WATER_TOWER,
            v3(city_randf(city, x0 + 3.0f, x1 - 3.0f), top, city_randf(city, z0 + 3.0f, z1 - 3.0f)),
            v3(3.0f, 5.5f, 3.0f), 0.0f, CLITERAL(Color)
            {
                120, 92, 70, 255
            }
            );
    }
}

static void guard_post(city_t *const city, const int group, const float x, const float z)
{
    city_add_marker(city, MARKER_GUARD, group, v3(x, GROUND, z), 0.0f);
}

/* When set, cover clusters leave a 10 m wide lane from the middle of the
 * yard to its north edge clear, so a parked truck can drive out. */
static bool keep_north_lane = false;

/* Cover clusters spread over a yard, each with a guard post beside it. */
static void cover_clusters(city_t *const city, const lot_t *const lot, const float inset,
                           const int group, const int count)
{
    const float span_x = (lot->x1 - lot->x0) - 2.0f * inset;
    const float span_z = (lot->z1 - lot->z0) - 2.0f * inset;
    int placed = 0;
    for (int attempt = 0; attempt < 60 && placed < count; ++attempt)
    {
        const int gx = city_randi(city, 0, 2);
        const int gz = city_randi(city, 0, 2);
        const float x =
            lot->x0 + inset + span_x * ((float)gx + 0.5f) / 3.0f + city_randf(city, -2.0f, 2.0f);
        const float z =
            lot->z0 + inset + span_z * ((float)gz + 0.5f) / 3.0f + city_randf(city, -2.0f, 2.0f);
        /* Keep the middle of the yard clear: spots, trucks and lieutenants
         * stand there. */
        if (!spot_free(city, x, z, 2.6f) ||
            (fabsf(x - lot->cx) < 6.0f && fabsf(z - lot->cz) < 6.0f) ||
            (keep_north_lane && fabsf(x - lot->cx) < 7.5f && z < lot->cz + 6.0f))
        {
            continue;
        }
        const int style = city_randi(city, 0, 3);
        const float yaw = city_randi(city, 0, 1) == 0 ? 0.0f : PI * 0.5f;
        if (style == 0)
        {
            crate(city, x, z, 0.0f);
            crate(city, x + 1.45f, z + city_randf(city, -0.3f, 0.3f), 0.0f);
        }
        else if (style == 1)
        {
            barrier(city, x, z, yaw);
        }
        else if (style == 2)
        {
            const Color drum =
            {
                70, 90, 120, 255
            }
            ;
            barrel(city, x, z, drum);
            barrel(city, x + 0.85f, z + 0.2f, drum);
            barrel(city, x + 0.4f, z + 0.85f, drum);
        }
        else
        {
            crate(city, x, z, 0.0f);
            barrier(city, x + 0.2f, z + 1.6f, 0.0f);
        }
        /* The guard post sits toward the middle of the yard, somewhere a
         * person actually fits. */
        const float to_x = lot->cx - x;
        const float to_z = lot->cz - z;
        const float length = sqrtf(to_x * to_x + to_z * to_z) + 0.001f;
        for (float reach = 2.8f; reach < 7.0f; reach += 0.8f)
        {
            const float post_x = x + to_x / length * reach;
            const float post_z = z + to_z / length * reach;
            if (spot_free(city, post_x, post_z, 0.9f))
            {
                guard_post(city, group, post_x, post_z);
                break;
            }
        }
        ++placed;
    }
}

/* Chain link fence along a lot edge with a gate gap in the middle. */
static void fence_edge(city_t *const city, const float ax, const float az, const float bx,
                       const float bz, const float gate)
{
    const float dx = bx - ax;
    const float dz = bz - az;
    const float length = sqrtf(dx * dx + dz * dz);
    const float yaw = fabsf(dx) > fabsf(dz) ? 0.0f : PI * 0.5f;
    const float half = (length - gate) * 0.5f;
    for (int side = 0; side < 2; ++side)
    {
        const float t0 = side == 0 ? 0.0f : (half + gate) / length;
        const float t1 = side == 0 ? half / length : 1.0f;
        const float cx = ax + dx * (t0 + t1) * 0.5f;
        const float cz = az + dz * (t0 + t1) * 0.5f;
        const float panel = (t1 - t0) * length;
        city_add_prop(city, PROP_FENCE, v3(cx, GROUND, cz), v3(panel, 2.4f, 0.08f), yaw,
                      CLITERAL(Color)
                      {
                          150, 156, 160, 255
                      }
                      );
        const float hx = yaw == 0.0f ? panel * 0.5f : 0.06f;
        const float hz = yaw == 0.0f ? 0.06f : panel * 0.5f;
        city_add_box(city, v3(cx - hx, GROUND, cz - hz), v3(cx + hx, GROUND + 2.4f, cz + hz),
                     BOX_FLAG_SOLID);
    }
}

/* ========================================================================== */
/* Block generators                                                           */
/* ========================================================================== */

static void gen_houses(city_t *const city, const lot_t *const lot)
{
    const float width = (lot->x1 - lot->x0) / 3.0f;
    for (int row = 0; row < 2; ++row)
    {
        for (int column = 0; column < 3; ++column)
        {
            if (city_randi(city, 0, 9) == 0)
            {
                /* An empty plot: a lawn and a tree. */
                const float x = lot->x0 + width * ((float)column + 0.5f);
                const float z = row == 0 ? lot->z0 + 6.0f : lot->z1 - 6.0f;
                tree(city, x, z, city_randf(city, 0.9f, 1.2f));
                continue;
            }
            const float x0 = lot->x0 + width * (float)column + city_randf(city, 1.2f, 2.2f);
            const float x1 = lot->x0 + width * (float)(column + 1) - city_randf(city, 1.2f, 2.2f);
            const float depth = city_randf(city, 8.5f, 11.0f);
            const float setback = city_randf(city, 1.0f, 3.0f);
            const float z0 = row == 0 ? lot->z0 + setback : lot->z1 - setback - depth;
            const float z1 = z0 + depth;
            const float height = city_randf(city, 5.0f, 7.4f);
            building(city, x0, z0, x1, z1, height, FACADE_APARTMENT,
                     PALETTE_PICK(city, house_colors), ROOF_GABLE_X);
        }
    }

    /* Back gardens between the rows. */
    flat(city, PROP_GRASS, lot->x0, lot->z0 + 13.5f, lot->x1, lot->z1 - 13.5f, 0.02f,
         CLITERAL(Color)
         {
             86, 124, 70, 255
         }
         );
    const int trees = city_randi(city, 2, 4);
    for (int index = 0; index < trees; ++index)
    {
        tree(city, city_randf(city, lot->x0 + 3.0f, lot->x1 - 3.0f),
             city_randf(city, lot->z0 + 15.5f, lot->z1 - 15.5f), city_randf(city, 0.8f, 1.2f));
    }
    for (int column = 1; column < 3; ++column)
    {
        const float x = lot->x0 + width * (float)column;
        city_add_prop(city, PROP_HEDGE, v3(x, GROUND, lot->cz),
                      v3(0.8f, 1.2f, (lot->z1 - lot->z0) - 28.0f), 0.0f,
                      CLITERAL(Color)
                      {
                          60, 100, 56, 255
                      }
                      );
        city_add_box(city, v3(x - 0.4f, GROUND, lot->z0 + 14.0f),
                     v3(x + 0.4f, GROUND + 1.2f, lot->z1 - 14.0f), COVER_FLAGS);
    }
}

/* One apartment bar, sometimes split into two heights. */
static void apartment_bar(city_t *const city, const float x0, const float z0, const float x1,
                          const float z1)
{
    const Color color = PALETTE_PICK(city, apartment_colors);
    const bool split = city_randi(city, 0, 2) == 0;
    const bool along_x = (x1 - x0) > (z1 - z0);
    if (!split)
    {
        const float height = FLOOR_HEIGHT * (float)city_randi(city, 3, 6);
        building(city, x0, z0, x1, z1, height, FACADE_APARTMENT, color, ROOF_FLAT);
        roof_clutter(city, x0, z0, x1, z1, height, city_randi(city, 0, 2) == 0);
        return;
    }
    const float cut = along_x ? x0 + (x1 - x0) * city_randf(city, 0.35f, 0.65f)
                              : z0 + (z1 - z0) * city_randf(city, 0.35f, 0.65f);
    for (int half = 0; half < 2; ++half)
    {
        const float height = FLOOR_HEIGHT * (float)city_randi(city, 3, 6);
        const float a0 = along_x ? (half == 0 ? x0 : cut) : x0;
        const float a1 = along_x ? (half == 0 ? cut : x1) : x1;
        const float b0 = along_x ? z0 : (half == 0 ? z0 : cut);
        const float b1 = along_x ? z1 : (half == 0 ? cut : z1);
        building(city, a0, b0, a1, b1, height, FACADE_APARTMENT,
                 half == 0 ? color : shade(color, 0.85f), ROOF_FLAT);
        roof_clutter(city, a0, b0, a1, b1, height, half == 0);
    }
}

static void gen_apartments(city_t *const city, const lot_t *const lot)
{
    const float bar = city_randf(city, 10.0f, 12.5f);
    apartment_bar(city, lot->x0, lot->z0, lot->x1, lot->z0 + bar);
    apartment_bar(city, lot->x0, lot->z1 - bar, lot->x1, lot->z1);
    apartment_bar(city, lot->x0, lot->z0 + bar + 3.5f, lot->x0 + bar, lot->z1 - bar - 3.5f);
    const bool open_east = city_randi(city, 0, 1) == 0;
    if (!open_east)
    {
        apartment_bar(city, lot->x1 - bar, lot->z0 + bar + 3.5f, lot->x1, lot->z1 - bar - 3.5f);
    }

    /* Courtyard. */
    const float cx0 = lot->x0 + bar + 1.0f;
    const float cx1 = open_east ? lot->x1 : lot->x1 - bar - 1.0f;
    const float cz0 = lot->z0 + bar + 1.0f;
    const float cz1 = lot->z1 - bar - 1.0f;
    flat(city, PROP_GRASS, cx0 + 1.0f, cz0 + 1.0f, cx1 - 1.0f, cz1 - 1.0f, 0.02f,
         CLITERAL(Color)
         {
             92, 128, 76, 255
         }
         );
    tree(city, (cx0 + cx1) * 0.5f + city_randf(city, -3.0f, 3.0f),
         (cz0 + cz1) * 0.5f + city_randf(city, -3.0f, 3.0f), city_randf(city, 1.0f, 1.3f));
    bench(city, cx0 + 3.0f, cz0 + 2.0f, 0.0f);
    bench(city, cx1 - 3.0f, cz1 - 2.0f, 0.0f);
    planter(city, cx0 + 3.5f, cz1 - 3.0f, 0.0f);
    dumpster(city, cx1 - 3.0f, cz0 + 2.5f, 0.0f);
}

static void gen_offices(city_t *const city, const lot_t *const lot)
{
    const bool along_x = city_randi(city, 0, 1) == 0;
    const int count = city_randi(city, 2, 3);
    const float span = along_x ? (lot->x1 - lot->x0) : (lot->z1 - lot->z0);
    const float gap = 4.0f;
    const float each = (span - gap * (float)(count - 1)) / (float)count;
    for (int index = 0; index < count; ++index)
    {
        const float a0 = (along_x ? lot->x0 : lot->z0) + (each + gap) * (float)index;
        const float a1 = a0 + each;
        float b0 = along_x ? lot->z0 : lot->x0;
        float b1 = along_x ? lot->z1 : lot->x1;
        /* Some buildings step back from one street for a small forecourt. */
        if (city_randi(city, 0, 2) == 0)
        {
            b0 += city_randf(city, 5.0f, 9.0f);
            const float fx = along_x ? (a0 + a1) * 0.5f : (b0 - 3.0f);
            const float fz = along_x ? (b0 - 3.0f) : (a0 + a1) * 0.5f;
            planter(city, fx, fz, along_x ? 0.0f : PI * 0.5f);
        }
        const float height = city_randf(city, 14.0f, 40.0f);
        const bool modern = city_randi(city, 0, 4) < 3;
        const Color color =
            modern ? PALETTE_PICK(city, office_colors) : PALETTE_PICK(city, apartment_colors);
        const float x0 = along_x ? a0 : b0;
        const float x1 = along_x ? a1 : b1;
        const float z0 = along_x ? b0 : a0;
        const float z1 = along_x ? b1 : a1;
        building(city, x0, z0, x1, z1, height, modern ? FACADE_OFFICE : FACADE_APARTMENT, color,
                 ROOF_FLAT);
        roof_clutter(city, x0, z0, x1, z1, height, false);
    }
    /* Alley clutter. */
    dumpster(city, lot->cx + city_randf(city, -3.0f, 3.0f), lot->cz + city_randf(city, -3.0f, 3.0f),
             along_x ? PI * 0.5f : 0.0f);
}

static void gen_towers(city_t *const city, const lot_t *const lot, const float min_height,
                       const float max_height)
{
    const Color color = PALETTE_PICK(city, office_colors);
    if (city_randi(city, 0, 4) < 3)
    {
        /* Podium plus tower. */
        const float podium = city_randf(city, 8.0f, 12.0f);
        const float inset = 1.0f;
        building(city, lot->x0 + inset, lot->z0 + inset, lot->x1 - inset, lot->z1 - inset, podium,
                 FACADE_OFFICE, shade(color, 0.9f), ROOF_FLAT);
        const float t = city_randf(city, 6.0f, 9.0f);
        const float top = city_randf(city, min_height, max_height);
        building_on(city, lot->x0 + t, lot->z0 + t, lot->x1 - t, lot->z1 - t, podium, top,
                    FACADE_OFFICE, color);
        city_add_prop(city, PROP_ANTENNA, v3(lot->cx, top, lot->cz), v3(0.4f, 10.0f, 0.4f), 0.0f,
                      CLITERAL(Color)
                      {
                          160, 160, 160, 255
                      }
                      );
        roof_clutter(city, lot->x0 + inset, lot->z0 + inset, lot->x0 + t - 0.5f, lot->z1 - inset,
                     podium, false);
    }
    else
    {
        /* Twin slabs with a gap. */
        const float mid = lot->cx;
        for (int side = 0; side < 2; ++side)
        {
            const float x0 = side == 0 ? lot->x0 + 1.0f : mid + 2.5f;
            const float x1 = side == 0 ? mid - 2.5f : lot->x1 - 1.0f;
            const float top = city_randf(city, min_height * 0.8f, max_height * 0.85f);
            building(city, x0, lot->z0 + 3.0f, x1, lot->z1 - 3.0f, top, FACADE_OFFICE,
                     side == 0 ? color : shade(color, 0.85f), ROOF_FLAT);
            roof_clutter(city, x0, lot->z0 + 3.0f, x1, lot->z1 - 3.0f, top, false);
        }
        planter(city, mid, lot->z0 + 5.0f, PI * 0.5f);
        planter(city, mid, lot->z1 - 5.0f, PI * 0.5f);
    }
}

static void park_paths(city_t *const city, const lot_t *const lot)
{
    const Color grass =
    {
        84, 128, 66, 255
    }
    ;
    const Color path =
    {
        176, 168, 150, 255
    }
    ;
    flat(city, PROP_GRASS, lot->x0, lot->z0, lot->x1, lot->z1, 0.02f, grass);
    flat(city, PROP_PATH, lot->cx - 1.6f, lot->z0, lot->cx + 1.6f, lot->z1, 0.04f, path);
    flat(city, PROP_PATH, lot->x0, lot->cz - 1.6f, lot->cx - 1.6f, lot->cz + 1.6f, 0.04f, path);
    flat(city, PROP_PATH, lot->cx + 1.6f, lot->cz - 1.6f, lot->x1, lot->cz + 1.6f, 0.04f, path);
}

static void park_trees(city_t *const city, const lot_t *const lot, const int count)
{
    int placed = 0;
    for (int attempt = 0; attempt < count * 8 && placed < count; ++attempt)
    {
        const float x = city_randf(city, lot->x0 + 2.0f, lot->x1 - 2.0f);
        const float z = city_randf(city, lot->z0 + 2.0f, lot->z1 - 2.0f);
        if (fabsf(x - lot->cx) < 4.5f || fabsf(z - lot->cz) < 4.5f || !spot_free(city, x, z, 2.5f))
        {
            continue;
        }
        tree(city, x, z, city_randf(city, 0.9f, 1.5f));
        ++placed;
    }
}

static void gen_park(city_t *const city, const lot_t *const lot)
{
    park_paths(city, lot);
    solid_prop(city, PROP_FOUNTAIN, lot->cx, lot->cz, GROUND, v3(6.0f, 0.8f, 6.0f), 0.0f,
               CLITERAL(Color)
               {
                   170, 166, 160, 255
               }
               , COVER_FLAGS);
    park_trees(city, lot, 12);
    bench(city, lot->cx - 3.2f, lot->z0 + 8.0f, PI * 0.5f);
    bench(city, lot->cx + 3.2f, lot->z1 - 8.0f, PI * 0.5f);
    bench(city, lot->x0 + 8.0f, lot->cz - 3.2f, 0.0f);
    bench(city, lot->x1 - 8.0f, lot->cz + 3.2f, 0.0f);
    lamp(city, lot->cx - 2.4f, lot->cz - 9.0f, -PI * 0.5f);
    lamp(city, lot->cx + 2.4f, lot->cz + 9.0f, PI * 0.5f);
}

static void gen_commons(city_t *const city, const lot_t *const lot)
{
    park_paths(city, lot);
    city_add_prop(city, PROP_FOUNTAIN, v3(lot->cx, GROUND, lot->cz), v3(5.0f, 0.7f, 5.0f), 0.0f,
                  CLITERAL(Color)
                  {
                      170, 166, 160, 255
                  }
                  );
    city_add_box(city, v3(lot->cx - 2.5f, GROUND, lot->cz - 2.5f),
                 v3(lot->cx + 2.5f, GROUND + 0.7f, lot->cz + 2.5f), COVER_FLAGS);
    park_trees(city, lot, 8);
    /* A ring of planters: the mission's firefight happens here. */
    for (int index = 0; index < 6; ++index)
    {
        const float angle = (float)index * (2.0f * PI / 6.0f) + 0.5f;
        const float x = lot->cx + sinf(angle) * 11.0f;
        const float z = lot->cz + cosf(angle) * 11.0f;
        planter(city, x, z, angle);
        guard_post(city, GUARD_GROUP_SPOT(SPOT_COMMONS), lot->cx + sinf(angle) * 7.0f,
                   lot->cz + cosf(angle) * 7.0f);
    }
    lamp(city, lot->cx - 2.4f, lot->z0 + 4.0f, -PI * 0.5f);
    lamp(city, lot->cx + 2.4f, lot->z1 - 4.0f, PI * 0.5f);
    city_set_spot(city, SPOT_COMMONS, v3(lot->cx, GROUND, lot->cz + 5.0f), PI);
}

static void gen_plaza(city_t *const city, const lot_t *const lot)
{
    flat(city, PROP_PATH, lot->x0, lot->z0, lot->x1, lot->z1, 0.03f,
         CLITERAL(Color)
         {
             70, 72, 76, 255
         }
         );
    /* Two rows of five bays facing each other across a drive aisle. */
    for (int row = 0; row < 2; ++row)
    {
        const float z = row == 0 ? lot->z0 + 6.0f : lot->z1 - 6.0f;
        const float yaw = row == 0 ? 0.0f : PI;
        for (int bay = 0; bay < 6; ++bay)
        {
            const float x = lot->x0 + 6.0f + (float)bay * 6.4f;
            if (bay < 5)
            {
                city_add_marker(city, MARKER_PARKING, 0, v3(x + 3.2f, GROUND, z), yaw);
            }
            flat(city, PROP_STRIPE, x - 0.08f, z - 2.6f, x + 0.08f, z + 2.6f, 0.05f,
                 CLITERAL(Color)
                 {
                     220, 220, 210, 255
                 }
                 );
        }
    }
    barrier(city, lot->x0 + 2.0f, lot->cz - 4.0f, PI * 0.5f);
    barrier(city, lot->x1 - 2.0f, lot->cz + 4.0f, PI * 0.5f);
    barrier(city, lot->cx - 6.0f, lot->cz, 0.0f);
    barrier(city, lot->cx + 6.0f, lot->cz, 0.0f);
    planter(city, lot->cx, lot->cz + 3.0f, 0.0f);
    building(city, lot->x1 - 5.0f, lot->cz - 2.0f, lot->x1 - 1.5f, lot->cz + 2.0f, 3.0f,
             FACADE_PLAIN, CLITERAL(Color)
             {
                 200, 190, 120, 255
             }
             , ROOF_FLAT);
    lamp(city, lot->cx, lot->z0 + 1.0f, PI);
    lamp(city, lot->cx, lot->z1 - 1.0f, 0.0f);
}

static void yard_clutter(city_t *const city, const lot_t *const lot, const float z0, const float z1,
                         const int count)
{
    for (int index = 0; index < count; ++index)
    {
        const float x = city_randf(city, lot->x0 + 3.0f, lot->x1 - 3.0f);
        const float z = city_randf(city, z0 + 2.0f, z1 - 2.0f);
        if (!spot_free(city, x, z, 2.4f))
        {
            continue;
        }
        const int kind = city_randi(city, 0, 3);
        if (kind == 0)
        {
            crate(city, x, z, 0.0f);
        }
        else if (kind == 1)
        {
            barrel(city, x, z, CLITERAL(Color)
            {
                150, 60, 40, 255
            }
            );
            barrel(city, x + 0.85f, z, CLITERAL(Color)
            {
                150, 60, 40, 255
            }
            );
        }
        else if (kind == 2)
        {
            dumpster(city, x, z, 0.0f);
        }
        else
        {
            crate(city, x, z, 0.0f);
            crate(city, x, z + 1.45f, 0.0f);
        }
    }
}

static void gen_warehouses(city_t *const city, const lot_t *const lot)
{
    const float depth = city_randf(city, 16.0f, 20.0f);
    const float height = city_randf(city, 8.0f, 12.0f);
    building(city, lot->x0 + 1.0f, lot->z0 + 1.0f, lot->x1 - 1.0f, lot->z0 + 1.0f + depth, height,
             FACADE_INDUSTRIAL, PALETTE_PICK(city, industrial_colors), ROOF_GABLE_X);
    if (city_randi(city, 0, 1) == 0)
    {
        const float width = city_randf(city, 18.0f, 26.0f);
        building(city, lot->x0 + 1.0f, lot->z1 - 14.0f, lot->x0 + 1.0f + width, lot->z1 - 1.0f,
                 city_randf(city, 6.0f, 9.0f), FACADE_INDUSTRIAL,
                 PALETTE_PICK(city, industrial_colors), ROOF_FLAT);
    }
    flat(city, PROP_PATH, lot->x0, lot->z0 + depth + 1.0f, lot->x1, lot->z1, 0.03f,
         CLITERAL(Color)
         {
             96, 94, 90, 255
         }
         );
    yard_clutter(city, lot, lot->z0 + depth + 2.0f, lot->z1, 7);
}

static void container_stack(city_t *const city, const float x, const float z, const float yaw,
                            const int levels)
{
    const Color color = PALETTE_PICK(city, container_colors);
    const Vector3 size =
    {
        12.2f, 2.6f, 2.45f
    }
    ;
    for (int level = 0; level < levels; ++level)
    {
        const Color tint = level % 2 == 0 ? color : PALETTE_PICK(city, container_colors);
        city_add_prop(city, PROP_CONTAINER, v3(x, GROUND + 2.6f * (float)level, z), size, yaw,
                      tint);
    }
    const float half_x = yaw == 0.0f ? size.x * 0.5f : size.z * 0.5f;
    const float half_z = yaw == 0.0f ? size.z * 0.5f : size.x * 0.5f;
    city_add_box(city, v3(x - half_x, GROUND, z - half_z),
                 v3(x + half_x, GROUND + 2.6f * (float)levels, z + half_z),
                 BOX_FLAG_SOLID | BOX_FLAG_SHOTS | (levels == 1 ? 0u : 0u));
}

static void gen_containers(city_t *const city, const lot_t *const lot)
{
    flat(city, PROP_PATH, lot->x0, lot->z0, lot->x1, lot->z1, 0.03f,
         CLITERAL(Color)
         {
             110, 106, 98, 255
         }
         );
    for (int row = 0; row < 6; ++row)
    {
        const float z = lot->z0 + 3.0f + (float)row * 7.6f;
        for (int column = 0; column < 3; ++column)
        {
            if (city_randi(city, 0, 5) == 0)
            {
                continue;
            }
            const float x = lot->x0 + 7.0f + (float)column * 15.0f;
            container_stack(city, x, z, 0.0f, city_randi(city, 1, 3));
        }
    }
    if (city_randi(city, 0, 1) == 0)
    {
        city_add_prop(city, PROP_CRANE, v3(lot->cx, GROUND, lot->cz),
                      v3(lot->x1 - lot->x0 + 2.0f, 18.0f, lot->z1 - lot->z0 - 4.0f), 0.0f,
                      CLITERAL(Color)
                      {
                          210, 160, 40, 255
                      }
                      );
        const float lx[2] =
        {
            lot->x0 - 0.5f, lot->x1 + 0.5f
        }
        ;
        const float lz[2] =
        {
            lot->z0 + 2.0f, lot->z1 - 2.0f
        }
        ;
        for (int i = 0; i < 2; ++i)
        {
            for (int j = 0; j < 2; ++j)
            {
                city_add_box(city, v3(lx[i] - 0.5f, GROUND, lz[j] - 0.5f),
                             v3(lx[i] + 0.5f, GROUND + 18.0f, lz[j] + 0.5f),
                             BOX_FLAG_SOLID | BOX_FLAG_SHOTS);
            }
        }
    }
}

static void gen_factory(city_t *const city, const lot_t *const lot)
{
    const Color color = PALETTE_PICK(city, industrial_colors);
    const float hall_x1 = lot->x0 + city_randf(city, 24.0f, 30.0f);
    building(city, lot->x0 + 1.0f, lot->z0 + 1.0f, hall_x1, lot->z1 - 10.0f,
             city_randf(city, 11.0f, 16.0f), FACADE_INDUSTRIAL, color, ROOF_GABLE_Z);
    const int stacks = city_randi(city, 1, 2);
    for (int index = 0; index < stacks; ++index)
    {
        const float x = hall_x1 + 4.0f + (float)index * 5.0f;
        const float z = lot->z0 + 6.0f + (float)index * 3.0f;
        const float height = city_randf(city, 26.0f, 36.0f);
        city_add_prop(city, PROP_STACK, v3(x, GROUND, z), v3(3.0f, height, 3.0f), 0.0f,
                      CLITERAL(Color)
                      {
                          150, 90, 70, 255
                      }
                      );
        city_add_box(city, v3(x - 1.5f, GROUND, z - 1.5f), v3(x + 1.5f, GROUND + height, z + 1.5f),
                     BOX_FLAG_SOLID | BOX_FLAG_SHOTS | BOX_FLAG_BUILDING);
        city_add_marker(city, MARKER_SMOKE, 0, v3(x, GROUND + height + 0.5f, z), 0.0f);
    }
    for (int index = 0; index < 2; ++index)
    {
        const float x = lot->x1 - 5.0f;
        const float z = lot->z0 + 18.0f + (float)index * 9.0f;
        city_add_prop(city, PROP_TANK, v3(x, GROUND, z), v3(7.0f, 8.0f, 7.0f), 0.0f,
                      CLITERAL(Color)
                      {
                          190, 190, 182, 255
                      }
                      );
        city_add_box(city, v3(x - 3.3f, GROUND, z - 3.3f), v3(x + 3.3f, GROUND + 8.0f, z + 3.3f),
                     BOX_FLAG_SOLID | BOX_FLAG_SHOTS);
    }
    flat(city, PROP_PATH, lot->x0, lot->z1 - 10.0f, lot->x1, lot->z1, 0.03f,
         CLITERAL(Color)
         {
             92, 90, 86, 255
         }
         );
    yard_clutter(city, lot, lot->z1 - 10.0f, lot->z1, 4);
}

static void gen_diner(city_t *const city, const lot_t *const lot)
{
    /* The Lantern Diner, set back behind a forecourt on the north street. */
    const float dx0 = lot->x0 + 3.0f;
    const float dx1 = lot->x0 + 19.0f;
    const float dz0 = lot->z0 + 10.0f;
    const float dz1 = lot->z0 + 20.0f;
    building(city, dx0, dz0, dx1, dz1, 4.6f, FACADE_PLAIN, CLITERAL(Color)
    {
        222, 206, 170, 255
    }
    ,
             ROOF_FLAT);
    sign(city, (dx0 + dx1) * 0.5f, 5.3f, dz0 + 0.2f, 9.0f, 1.3f, PI,
         CLITERAL(Color)
         {
             255, 150, 50, 255
         }
         );
    awning(city, (dx0 + dx1) * 0.5f, 2.7f, dz0 - 1.0f, 14.0f, 2.0f,
           CLITERAL(Color)
           {
               170, 40, 36, 255
           }
           );
    flat(city, PROP_PATH, lot->x0, lot->z0, dx1 + 2.0f, dz0, 0.03f,
         CLITERAL(Color)
         {
             150, 140, 126, 255
         }
         );
    bench(city, dx0 + 2.5f, dz0 - 4.0f, 0.0f);
    bench(city, dx1 - 2.5f, dz0 - 4.0f, 0.0f);
    city_set_spot(city, SPOT_DINER, v3(lot->x0 + 11.0f, GROUND, lot->z0 + 5.0f), PI);
    /* One space between the diner and the walk-up, nose to the street. */
    city_add_marker(city, MARKER_PARKING, 0, v3(dx1 + 3.0f, GROUND, lot->z0 + 4.0f), PI);

    /* The safehouse walk-up on the east side. */
    building(city, lot->x0 + 25.0f, lot->z0 + 1.0f, lot->x1 - 1.0f, lot->z0 + 16.0f, 14.0f,
             FACADE_APARTMENT, CLITERAL(Color)
             {
                 120, 96, 110, 255
             }
             , ROOF_FLAT);
    roof_clutter(city, lot->x0 + 25.0f, lot->z0 + 1.0f, lot->x1 - 1.0f, lot->z0 + 16.0f, 14.0f,
                 true);
    city_set_spot(city, SPOT_SAFEHOUSE, v3(lot->x0 + 32.0f, GROUND, lot->z0 - 2.0f), PI);

    apartment_bar(city, lot->x0, lot->z1 - 12.0f, lot->x1, lot->z1);
    tree(city, lot->x0 + 30.0f, lot->z0 + 22.0f, 1.2f);
    dumpster(city, lot->x0 + 22.0f, lot->z0 + 24.0f, 0.0f);
}

static void gen_hospital(city_t *const city, const lot_t *const lot)
{
    building(city, lot->x0 + 2.0f, lot->z0 + 10.0f, lot->x1 - 2.0f, lot->z1 - 2.0f, 18.0f,
             FACADE_OFFICE, CLITERAL(Color)
             {
                 228, 228, 222, 255
             }
             , ROOF_FLAT);
    sign(city, lot->cx, 15.0f, lot->z0 + 9.8f, 2.6f, 2.6f, PI, CLITERAL(Color)
    {
        230, 40, 40, 255
    }
    );
    awning(city, lot->cx, 3.2f, lot->z0 + 8.0f, 12.0f, 4.0f, CLITERAL(Color)
    {
        200, 200, 200, 255
    }
    );
    flat(city, PROP_PATH, lot->x0, lot->z0, lot->x1, lot->z0 + 10.0f, 0.03f,
         CLITERAL(Color)
         {
             160, 158, 150, 255
         }
         );
    for (int index = 0; index < 5; ++index)
    {
        const float x = lot->x0 + 6.0f + (float)index * 8.0f;
        city_add_prop(city, PROP_BOLLARD, v3(x, GROUND, lot->z0 + 1.0f), v3(0.3f, 0.9f, 0.3f), 0.0f,
                      CLITERAL(Color)
                      {
                          220, 200, 60, 255
                      }
                      );
    }
    city_set_spot(city, SPOT_HOSPITAL, v3(lot->cx, GROUND, lot->z0 + 5.0f), PI);
}

static void gen_shop(city_t *const city, const lot_t *const lot, const spot_t spot)
{
    const float sx0 = lot->x0 + 2.0f;
    const float sx1 = lot->x0 + 16.0f;
    building(city, sx0, lot->z0 + 4.0f, sx1, lot->z0 + 14.0f, 4.8f, FACADE_PLAIN,
             CLITERAL(Color)
             {
                 96, 104, 92, 255
             }
             , ROOF_FLAT);
    sign(city, (sx0 + sx1) * 0.5f, 5.5f, lot->z0 + 4.2f, 8.0f, 1.2f, PI,
         CLITERAL(Color)
         {
             80, 230, 110, 255
         }
         );
    awning(city, (sx0 + sx1) * 0.5f, 2.8f, lot->z0 + 3.0f, 12.0f, 2.0f,
           CLITERAL(Color)
           {
               40, 110, 60, 255
           }
           );
    city_set_spot(city, spot, v3((sx0 + sx1) * 0.5f, GROUND, lot->z0 + 1.5f), PI);
    gen_offices(city, &(lot_t)
    {
        lot->x0 + 20.0f, lot->z0, lot->x1, lot->z1,
                                (lot->x0 + 20.0f + lot->x1) * 0.5f, lot->cz, lot->block_x,
                                lot->block_z, lot->district
                                }
                                );
    apartment_bar(city, lot->x0, lot->z1 - 14.0f, lot->x0 + 17.0f, lot->z1);
}

static void gen_garage(city_t *const city, const lot_t *const lot)
{
    building(city, lot->x0 + 22.0f, lot->z0 + 1.0f, lot->x1 - 1.0f, lot->z0 + 22.0f, 7.5f,
             FACADE_INDUSTRIAL, CLITERAL(Color)
             {
                 120, 120, 130, 255
             }
             , ROOF_FLAT);
    sign(city, lot->x0 + 21.8f, 6.2f, lot->z0 + 11.0f, 8.0f, 1.2f, -PI * 0.5f,
         CLITERAL(Color)
         {
             60, 170, 255, 255
         }
         );
    flat(city, PROP_PATH, lot->x0, lot->z0, lot->x0 + 22.0f, lot->z0 + 26.0f, 0.03f,
         CLITERAL(Color)
         {
             84, 84, 88, 255
         }
         );
    /* Fenced at the back only: cars come in off either street. */
    fence_edge(city, lot->x0, lot->z0 + 26.0f, lot->x0 + 22.0f, lot->z0 + 26.0f, 0.0f);
    barrel(city, lot->x0 + 20.0f, lot->z0 + 24.0f, CLITERAL(Color)
    {
        30, 30, 30, 255
    }
    );
    barrel(city, lot->x0 + 19.0f, lot->z0 + 24.2f, CLITERAL(Color)
    {
        30, 30, 30, 255
    }
    );
    crate(city, lot->x0 + 2.0f, lot->z0 + 23.5f, 0.0f);
    city_set_spot(city, SPOT_GARAGE_DROP, v3(lot->x0 + 11.0f, GROUND, lot->z0 + 13.0f), PI);
    city_set_spot(city, SPOT_GARAGE, v3(lot->x0 + 19.0f, GROUND, lot->z0 + 5.0f), PI);
    building(city, lot->x0 + 1.0f, lot->z1 - 14.0f, lot->x1 - 1.0f, lot->z1 - 1.0f, 10.0f,
             FACADE_INDUSTRIAL, PALETTE_PICK(city, industrial_colors), ROOF_GABLE_X);
}

static void gen_vane(city_t *const city, const lot_t *const lot)
{
    const Color glass =
    {
        76, 64, 104, 255
    }
    ;
    building(city, lot->x0 + 6.0f, lot->z0 + 20.0f, lot->x1 - 6.0f, lot->z1 - 1.0f, 14.0f,
             FACADE_OFFICE, shade(glass, 1.2f), ROOF_FLAT);
    building_on(city, lot->x0 + 10.0f, lot->z0 + 23.0f, lot->x1 - 10.0f, lot->z1 - 4.0f, 14.0f,
                138.0f, FACADE_OFFICE, glass);
    sign(city, lot->cx, 134.0f, lot->z0 + 22.8f, 14.0f, 3.0f, PI,
         CLITERAL(Color)
         {
             190, 90, 255, 255
         }
         );
    city_add_prop(city, PROP_ANTENNA, v3(lot->cx, 138.0f, lot->cz + 10.0f), v3(0.6f, 18.0f, 0.6f),
                  0.0f, CLITERAL(Color)
                  {
                      200, 200, 200, 255
                  }
                  );
    flat(city, PROP_PATH, lot->x0, lot->z0, lot->x1, lot->z0 + 20.0f, 0.03f,
         CLITERAL(Color)
         {
             150, 146, 156, 255
         }
         );
    city_add_prop(city, PROP_FOUNTAIN, v3(lot->cx, GROUND, lot->z0 + 10.0f), v3(6.0f, 0.8f, 6.0f),
                  0.0f, CLITERAL(Color)
                  {
                      120, 110, 140, 255
                  }
                  );
    city_add_box(city, v3(lot->cx - 3.0f, GROUND, lot->z0 + 7.0f),
                 v3(lot->cx + 3.0f, GROUND + 0.8f, lot->z0 + 13.0f), COVER_FLAGS);
    const float px[6] =
    {
        -15.0f, -8.0f, 8.0f, 15.0f, -12.0f, 12.0f
    }
    ;
    const float pz[6] =
    {
        4.0f, 16.0f, 16.0f, 4.0f, 10.0f, 10.0f
    }
    ;
    for (int index = 0; index < 6; ++index)
    {
        planter(city, lot->cx + px[index], lot->z0 + pz[index], index >= 4 ? PI * 0.5f : 0.0f);
        guard_post(city, GUARD_GROUP_SPOT(SPOT_VANE_PLAZA), lot->cx + px[index] * 0.85f,
                   lot->z0 + pz[index] + 2.2f);
    }
    barrier(city, lot->cx - 4.0f, lot->z0 + 18.0f, 0.0f);
    barrier(city, lot->cx + 4.0f, lot->z0 + 18.0f, 0.0f);
    guard_post(city, GUARD_GROUP_SPOT(SPOT_VANE_PLAZA), lot->cx, lot->z0 + 18.5f);
    guard_post(city, GUARD_GROUP_SPOT(SPOT_VANE_PLAZA), lot->cx - 6.0f, lot->z0 + 13.0f);
    banner(city, lot->x0 + 2.0f, lot->z0 + 2.0f, gang_colors[DISTRICT_SPIRE]);
    banner(city, lot->x1 - 2.0f, lot->z0 + 2.0f, gang_colors[DISTRICT_SPIRE]);
    lamp(city, lot->cx - 9.0f, lot->z0 + 1.0f, PI);
    lamp(city, lot->cx + 9.0f, lot->z0 + 1.0f, PI);
    city_set_spot(city, SPOT_VANE_PLAZA, v3(lot->cx, GROUND, lot->z0 + 4.0f), PI);
}

static void gen_truck_yard(city_t *const city, const lot_t *const lot)
{
    flat(city, PROP_PATH, lot->x0, lot->z0, lot->x1, lot->z1, 0.03f,
         CLITERAL(Color)
         {
             104, 100, 94, 255
         }
         );
    for (int row = 0; row < 5; ++row)
    {
        const float z = lot->z0 + 4.0f + (float)row * 9.0f;
        container_stack(city, lot->x0 + 3.0f, z, PI * 0.5f, city_randi(city, 1, 3));
        container_stack(city, lot->x1 - 3.0f, z, PI * 0.5f, city_randi(city, 1, 3));
    }
    keep_north_lane = true;
    cover_clusters(city, lot, 9.0f, GUARD_GROUP_SPOT(SPOT_TRUCK_YARD), 6);
    keep_north_lane = false;
    /* The truck waits at the curb outside the gate, nose east with the
     * traffic, guarded from the yard. */
    city_set_spot(city, SPOT_TRUCK, v3(lot->cx + 4.0f, 0.0f, lot->z0 - SIDEWALK_WIDTH - 0.95f),
                  PI * 0.5f);
    city_set_spot(city, SPOT_TRUCK_YARD, v3(lot->cx, GROUND, lot->z0 + 4.0f), PI);
    banner(city, lot->cx - 6.0f, lot->z0 + 2.0f, gang_colors[DISTRICT_DOCKS]);
}

static void gen_tide_hq(city_t *const city, const lot_t *const lot)
{
    building(city, lot->x0 + 1.0f, lot->z1 - 18.0f, lot->x1 - 1.0f, lot->z1 - 1.0f, 11.0f,
             FACADE_INDUSTRIAL, CLITERAL(Color)
             {
                 60, 110, 112, 255
             }
             , ROOF_GABLE_X);
    sign(city, lot->cx, 9.0f, lot->z1 - 18.2f, 12.0f, 1.5f, PI, gang_colors[DISTRICT_DOCKS]);
    flat(city, PROP_PATH, lot->x0, lot->z0, lot->x1, lot->z1 - 18.0f, 0.03f,
         CLITERAL(Color)
         {
             98, 96, 92, 255
         }
         );
    container_stack(city, lot->x0 + 3.0f, lot->z0 + 8.0f, PI * 0.5f, 2);
    container_stack(city, lot->x1 - 3.0f, lot->z0 + 8.0f, PI * 0.5f, 3);
    const lot_t yard =
    {
        lot->x0,         lot->z0,      lot->x1,
                         lot->z1 - 18.0f, lot->cx,      (lot->z0 + lot->z1 - 18.0f) * 0.5f,
                         lot->block_x,    lot->block_z, lot->district
                         }
                         ;
    cover_clusters(city, &yard, 6.0f, GUARD_GROUP_SPOT(SPOT_TIDE_HQ), 7);
    banner(city, lot->x0 + 8.0f, lot->z1 - 20.0f, gang_colors[DISTRICT_DOCKS]);
    banner(city, lot->x1 - 8.0f, lot->z1 - 20.0f, gang_colors[DISTRICT_DOCKS]);
    city_set_spot(city, SPOT_TIDE_HQ, v3(lot->cx, GROUND, lot->z0 + 12.0f), PI);
}

static void gen_hideout(city_t *const city, const lot_t *const lot)
{
    if (city->hideout_count >= MAX_HIDEOUTS)
    {
        gen_plaza(city, lot);
        return;
    }
    const int index = city->hideout_count++;
    city_hideout_t *const hideout = &city->hideouts[index];
    hideout->center = v3(lot->cx, GROUND, lot->cz);
    hideout->radius = 26.0f;
    hideout->district = lot->district;
    hideout->block_x = lot->block_x;
    hideout->block_z = lot->block_z;

    const Color dirt =
    {
        112, 100, 84, 255
    }
    ;
    flat(city, PROP_PATH, lot->x0, lot->z0, lot->x1, lot->z1, 0.03f, dirt);

    /* Fences with gates in the middle of each side. */
    fence_edge(city, lot->x0, lot->z0, lot->x1, lot->z0, 7.0f);
    fence_edge(city, lot->x0, lot->z1, lot->x1, lot->z1, 7.0f);
    fence_edge(city, lot->x0, lot->z0, lot->x0, lot->z1, 7.0f);
    fence_edge(city, lot->x1, lot->z0, lot->x1, lot->z1, 7.0f);

    /* A shack in one corner and a container in another. */
    const int corner = city_randi(city, 0, 3);
    const float sx = (corner & 1) ? lot->x1 - 10.0f : lot->x0 + 2.0f;
    const float sz = (corner & 2) ? lot->z1 - 8.0f : lot->z0 + 2.0f;
    building(city, sx, sz, sx + 8.0f, sz + 6.0f, 3.6f, FACADE_INDUSTRIAL,
             PALETTE_PICK(city, industrial_colors), ROOF_FLAT);
    const float cx = (corner & 1) ? lot->x0 + 9.0f : lot->x1 - 9.0f;
    const float cz = (corner & 2) ? lot->z0 + 4.0f : lot->z1 - 4.0f;
    container_stack(city, cx, cz, 0.0f, 1);

    cover_clusters(city, lot, 7.0f, index, 7);
    banner(city, lot->cx + 3.0f, lot->cz - 3.0f, gang_colors[lot->district]);
    banner(city, sx + 4.0f, (corner & 2) ? sz - 2.0f : sz + 8.0f, gang_colors[lot->district]);
    city_add_prop(city, PROP_BARREL, v3(lot->cx - 2.0f, GROUND, lot->cz + 2.0f),
                  v3(0.8f, 1.0f, 0.8f), 0.0f, CLITERAL(Color)
                  {
                      40, 40, 40, 255
                  }
                  );
}

/* ========================================================================== */
/* Streets: lamps, parking along curbs, the waterfront                        */
/* ========================================================================== */

static void street_furniture(city_t *const city, const int block_x, const int block_z)
{
    const Rectangle curb = city_block_curb_rect(block_x, block_z);
    const float inset = 0.8f;
    const block_type_t type = city->blocks[block_z][block_x].type;

    /* Lamps at a quarter and three quarters along each side, arms out over
     * the road. */
    for (int side = 0; side < 4; ++side)
    {
        for (int slot = 0; slot < 2; ++slot)
        {
            const float t = slot == 0 ? 0.25f : 0.75f;
            float x;
            float z;
            float yaw;
            switch (side)
            {
            case 0:
                x = curb.x + curb.width * t;
                z = curb.y + inset;
                yaw = PI;
                break;
            case 1:
                x = curb.x + curb.width * t;
                z = curb.y + curb.height - inset;
                yaw = 0.0f;
                break;
            case 2:
                x = curb.x + inset;
                z = curb.y + curb.height * t;
                yaw = -PI * 0.5f;
                break;
            default:
                x = curb.x + curb.width - inset;
                z = curb.y + curb.height * t;
                yaw = PI * 0.5f;
                break;
            }
            lamp(city, x, z, yaw);
        }
    }

    /* Street trees in the leafy district. */
    if (city->blocks[block_z][block_x].district == DISTRICT_ELM && type != BLOCK_COMMONS)
    {
        for (int side = 0; side < 2; ++side)
        {
            const float z = side == 0 ? curb.y + 1.6f : curb.y + curb.height - 1.6f;
            tree(city, curb.x + curb.width * 0.5f, z, 0.75f);
        }
    }

    /* Parked cars along the curb, away from the intersections.  The marker
     * sits in the parking strip between the lane and the curb. */
    /* Traffic keeps right (see config.h for the yaw convention), so a car
     * parked against a block's north curb faces east, and so on round. */
    const bool busy = city->blocks[block_z][block_x].district != DISTRICT_DOCKS;
    /* No curb parking where a mission truck has to pull out or pull in. */
    const bool keep_clear = type == BLOCK_TRUCK_YARD || type == BLOCK_GARAGE;
    const int count = keep_clear ? 0 : (busy ? city_randi(city, 0, 2) : city_randi(city, 0, 1));
    const float gap = 0.95f; /* car center to curb: clear of the lane */
    for (int index = 0; index < count; ++index)
    {
        const int side = city_randi(city, 0, 3);
        const float t = city_randf(city, 0.35f, 0.65f);
        float x;
        float z;
        float yaw;
        switch (side)
        {
        case 0:
            x = curb.x + curb.width * t;
            z = curb.y - gap;
            yaw = PI * 0.5f;
            break;
        case 1:
            x = curb.x + curb.width * t;
            z = curb.y + curb.height + gap;
            yaw = -PI * 0.5f;
            break;
        case 2:
            x = curb.x - gap;
            z = curb.y + curb.height * t;
            yaw = PI;
            break;
        default:
            x = curb.x + curb.width + gap;
            z = curb.y + curb.height * t;
            yaw = 0.0f;
            break;
        }
        city_add_marker(city, MARKER_PARKING, 1, v3(x, 0.0f, z), yaw);
    }
}

static void waterfront(city_t *const city)
{
    /* Invisible tall walls on the sea wall line keep everyone on the island;
     * the visible wall is drawn by the mesh builder. */
    const float lo = LAND_MIN;
    const float hi = LAND_MAX;
    const float t = 1.0f;
    const unsigned short flags = BOX_FLAG_SOLID | BOX_FLAG_WATER_WALL;
    city_add_box(city, v3(lo - t, -3.0f, lo - t), v3(hi + t, 5.0f, lo), flags);
    city_add_box(city, v3(lo - t, -3.0f, hi), v3(hi + t, 5.0f, hi + t), flags);
    city_add_box(city, v3(lo - t, -3.0f, lo), v3(lo, 5.0f, hi), flags);
    city_add_box(city, v3(hi, -3.0f, lo), v3(hi + t, 5.0f, hi), flags);

    /* Promenade lamps and bollards. */
    const float edge = LAND_MIN + 2.0f;
    const float far_edge = LAND_MAX - 2.0f;
    for (float s = 16.0f; s < CITY_SIZE; s += 32.0f)
    {
        lamp(city, s, edge, PI);
        lamp(city, s, far_edge, 0.0f);
        lamp(city, edge, s, -PI * 0.5f);
        lamp(city, far_edge, s, PI * 0.5f);
    }
    for (float s = 0.0f; s <= CITY_SIZE; s += 9.0f)
    {
        city_add_prop(city, PROP_BOLLARD, v3(s, GROUND, far_edge + 1.0f), v3(0.4f, 0.6f, 0.4f),
                      0.0f, CLITERAL(Color)
                      {
                          60, 60, 64, 255
                      }
                      );
    }
}

/* ========================================================================== */
/* Entry point                                                                */
/* ========================================================================== */

void city_generate_layout(city_t *const city, const unsigned int seed,
                          const char layout[CITY_BLOCKS][CITY_BLOCKS + 1])
{
    memset(city, 0, sizeof(*city));
    city->rng = seed != 0u ? seed : 0x9e3779b9u;
    for (int node = 0; node < ROAD_NODES * ROAD_NODES; ++node)
    {
        for (int slot = 0; slot < 4; ++slot)
        {
            city->traffic_light_breakables[node][slot] = -1;
        }
    }

    for (int block_z = 0; block_z < CITY_BLOCKS; ++block_z)
    {
        for (int block_x = 0; block_x < CITY_BLOCKS; ++block_x)
        {
            city_block_t *const block = &city->blocks[block_z][block_x];
            block->glyph = layout[block_z][block_x];
            block->type = block_type_of(block->glyph);
            block->district = district_of(block_x, block_z);
        }
    }

    /* city_point_free (used while scattering props) needs the grid, so it is
     * rebuilt after each block; the city is small enough that this is fast. */
    for (int block_z = 0; block_z < CITY_BLOCKS; ++block_z)
    {
        for (int block_x = 0; block_x < CITY_BLOCKS; ++block_x)
        {
            const Rectangle rect = city_block_lot_rect(block_x, block_z);
            lot_t lot;
            lot.x0 = rect.x;
            lot.z0 = rect.y;
            lot.x1 = rect.x + rect.width;
            lot.z1 = rect.y + rect.height;
            lot.cx = rect.x + rect.width * 0.5f;
            lot.cz = rect.y + rect.height * 0.5f;
            lot.block_x = block_x;
            lot.block_z = block_z;
            lot.district = city->blocks[block_z][block_x].district;
            block_box_start = city->box_count;

            switch (city->blocks[block_z][block_x].type)
            {
            case BLOCK_HOUSES:
                gen_houses(city, &lot);
                break;
            case BLOCK_APARTMENTS:
                gen_apartments(city, &lot);
                break;
            case BLOCK_OFFICES:
                gen_offices(city, &lot);
                break;
            case BLOCK_TOWERS:
                gen_towers(city, &lot, 45.0f, 110.0f);
                break;
            case BLOCK_PARK:
                gen_park(city, &lot);
                break;
            case BLOCK_PLAZA:
                gen_plaza(city, &lot);
                break;
            case BLOCK_WAREHOUSES:
                gen_warehouses(city, &lot);
                break;
            case BLOCK_CONTAINERS:
                gen_containers(city, &lot);
                break;
            case BLOCK_FACTORY:
                gen_factory(city, &lot);
                break;
            case BLOCK_DINER:
                gen_diner(city, &lot);
                break;
            case BLOCK_HOSPITAL:
                gen_hospital(city, &lot);
                break;
            case BLOCK_SHOP:
                gen_shop(city, &lot,
                         lot.district == DISTRICT_ELM ? SPOT_SHOP_ELM : SPOT_SHOP_FOUNDRY);
                break;
            case BLOCK_GARAGE:
                gen_garage(city, &lot);
                break;
            case BLOCK_VANE:
                gen_vane(city, &lot);
                break;
            case BLOCK_TRUCK_YARD:
                gen_truck_yard(city, &lot);
                break;
            case BLOCK_TIDE_HQ:
                gen_tide_hq(city, &lot);
                break;
            case BLOCK_HIDEOUT:
                gen_hideout(city, &lot);
                break;
            case BLOCK_COMMONS:
                gen_commons(city, &lot);
                break;
            default:
                gen_plaza(city, &lot);
                break;
            }
            street_furniture(city, block_x, block_z);
            city_build_grid(city);
        }
    }
    waterfront(city);
    city_build_grid(city);
    /* Doors need the finished island; their rooms go in the grid too. */
    interiors_generate(city);
    traffic_lights(city);
    city_build_grid(city);
}

void city_generate(city_t *const city, const unsigned int seed)
{
    char layout[CITY_BLOCKS][CITY_BLOCKS + 1];
    city_layout_default(layout);
    city_generate_layout(city, seed, (const char (*)[CITY_BLOCKS + 1]) layout);
}
