/*
 * city.h
 * ----------------------------------------------------------------------------
 * The static city: blocks, buildings, props, collision boxes, named spots,
 * gang hideouts and the queries every other system makes against them.
 *
 * Layout
 *   A CITY_BLOCKS x CITY_BLOCKS grid of blocks separated by two lane roads.
 *   Each block's type comes from the text map in citygen.c; the generator
 *   fills it with buildings and props from a seeded RNG, so the city is the
 *   same on every run.  Past the outer ring road there is a promenade, a sea
 *   wall and the harbor.
 *
 * Three representations of the same city
 *   pieces   building volumes with a facade style and color (rendering)
 *   props    lamps, trees, crates, containers, cranes ... (rendering)
 *   boxes    axis aligned collision boxes with flags (physics, bullets,
 *            sight lines, AI cover, navigation).  Every solid piece and prop
 *            adds one or more boxes.
 *
 * Boxes are bucketed in a uniform grid (COLLISION_CELL meters) so a query
 * only looks at the cells it touches.
 * ----------------------------------------------------------------------------
 */

#ifndef CITY_H
#define CITY_H

#include <stdbool.h>

#include "raylib.h"
#include "config.h"

/* ========================================================================== */
/* Enumerations                                                               */
/* ========================================================================== */

typedef enum district_e
{
    DISTRICT_ELM = 0, /* Elm Heights: houses and walk-ups, home turf    */
    DISTRICT_SPIRE,   /* The Spire: downtown towers (Velvet Syndicate)  */
    DISTRICT_FOUNDRY, /* Foundry Row: factories (Cinder Crew)           */
    DISTRICT_DOCKS,   /* Saltmarsh Docks: the port (Tidewater Kings)    */
    DISTRICT_COUNT
}
district_t;

typedef enum block_type_e
{
    BLOCK_HOUSES = 0,
    BLOCK_APARTMENTS,
    BLOCK_OFFICES,
    BLOCK_TOWERS,
    BLOCK_PARK,
    BLOCK_PLAZA, /* parking lot with barriers                      */
    BLOCK_WAREHOUSES,
    BLOCK_CONTAINERS,
    BLOCK_FACTORY,
    BLOCK_DINER, /* the Lantern Diner and the safehouse            */
    BLOCK_HOSPITAL,
    BLOCK_SHOP,   /* Calder Hardware                                */
    BLOCK_GARAGE, /* Teo's garage                                   */
    BLOCK_VANE,   /* Vane Tower and its plaza                       */
    BLOCK_TRUCK_YARD,
    BLOCK_TIDE_HQ, /* Tidewater pier warehouse                       */
    BLOCK_HIDEOUT,
    BLOCK_COMMONS, /* Elm Commons park                               */
    BLOCK_TYPE_COUNT
}
block_type_t;

typedef enum facade_e
{
    FACADE_PLAIN = 0,  /* untextured (roofs, props, ground)              */
    FACADE_OFFICE,     /* glass curtain wall                             */
    FACADE_APARTMENT,  /* punched windows with sills                     */
    FACADE_INDUSTRIAL, /* corrugated panels, high strip windows          */
    FACADE_COUNT
}
facade_t;

typedef enum roof_e
{
    ROOF_FLAT = 0,
    ROOF_GABLE_X, /* ridge runs along X                             */
    ROOF_GABLE_Z
}
roof_t;

typedef enum prop_type_e
{
    PROP_LAMP = 0,
    PROP_TREE,
    PROP_BENCH,
    PROP_CRATE,
    PROP_BARRIER, /* concrete jersey barrier                        */
    PROP_BARREL,
    PROP_CONTAINER,
    PROP_CRANE, /* gantry crane over a container row              */
    PROP_STACK, /* factory chimney                                */
    PROP_TANK,
    PROP_FOUNTAIN,
    PROP_PLANTER,
    PROP_FENCE, /* chain link panel                               */
    PROP_AC_UNIT,
    PROP_WATER_TOWER,
    PROP_ANTENNA,
    PROP_SIGN,   /* glowing sign, `color` is the light             */
    PROP_BANNER, /* gang flag on a pole                            */
    PROP_DUMPSTER,
    PROP_BOLLARD,
    PROP_HEDGE,
    PROP_AWNING,
    PROP_PATH,   /* flat walkway slab (parks)                      */
    PROP_STRIPE, /* flat painted line (parking bays)               */
    PROP_GRASS,  /* flat lawn patch                                */
    PROP_TYPE_COUNT
}
prop_type_t;

typedef enum marker_kind_e
{
    MARKER_PARKING = 0, /* parked car slot                                */
    MARKER_GUARD,       /* guard post; data = group (see GUARD_GROUP_*)   */
    MARKER_SMOKE,       /* chimney top                                    */
    MARKER_KIND_COUNT
}
marker_kind_t;

/* Named places the missions, shops and respawns refer to. */
typedef enum spot_e
{
    SPOT_SAFEHOUSE = 0, /* where a new game starts                        */
    SPOT_DINER,         /* contact: Ines                                  */
    SPOT_HOSPITAL,      /* respawn                                        */
    SPOT_SHOP_ELM,
    SPOT_SHOP_FOUNDRY,
    SPOT_GARAGE,      /* contact: Teo                                   */
    SPOT_GARAGE_DROP, /* where stolen cars are delivered                */
    SPOT_COMMONS,
    SPOT_TRUCK_YARD,
    SPOT_TRUCK, /* the truck mission's parked truck               */
    SPOT_TIDE_HQ,
    SPOT_VANE_PLAZA,
    SPOT_HEIST_APARTMENT,
    SPOT_COUNT
}
spot_t;

/* Guard marker groups: hideouts use their index, spots use 100 + spot. */
#define GUARD_GROUP_SPOT(spot) (100 + (int)(spot))

/* ========================================================================== */
/* Box flags                                                                  */
/* ========================================================================== */

#define BOX_FLAG_SOLID (1u << 0)      /* blocks people and cars              */
#define BOX_FLAG_SHOTS (1u << 1)      /* blocks bullets and sight lines      */
#define BOX_FLAG_COVER (1u << 2)      /* low: AI can crouch behind it        */
#define BOX_FLAG_BUILDING (1u << 3)   /* a building (camera, minimap)        */
#define BOX_FLAG_WATER_WALL (1u << 4) /* sea wall: keeps cars on the island  */
#define BOX_FLAG_BREAKABLE (1u << 5)  /* street furniture: breakables.c      */

/* ========================================================================== */
/* Records                                                                    */
/* ========================================================================== */

typedef struct city_box_s
{
    Vector3 min;
    Vector3 max;
    unsigned short flags;
}
city_box_t;

typedef struct city_piece_s
{
    Vector3 min;
    Vector3 max;
    facade_t facade;
    Color color;
    roof_t roof;
    unsigned char uv_offset_u; /* whole window cells, varies lit windows  */
    unsigned char uv_offset_v;
    bool parapet;
}
city_piece_t;

typedef struct city_prop_s
{
    prop_type_t type;
    Vector3 position; /* base center                             */
    Vector3 size;     /* full extents before yaw                 */
    float yaw;
    Color color;
}
city_prop_t;

typedef struct city_marker_s
{
    marker_kind_t kind;
    int data;
    Vector3 position;
    float yaw;
}
city_marker_t;

typedef struct city_block_s
{
    block_type_t type;
    district_t district;
    char glyph;
}
city_block_t;

typedef struct city_hideout_s
{
    Vector3 center;
    float radius;
    district_t district;
    int block_x;
    int block_z;
}
city_hideout_t;

#define MAX_HIDEOUTS 9

/* Street furniture a car can knock over (breakables.c). */
typedef enum breakable_kind_e
{
    BREAKABLE_LAMP = 0,
    BREAKABLE_TREE,
    BREAKABLE_TRAFFIC_LIGHT,
    BREAKABLE_KIND_COUNT
}
breakable_kind_t;

typedef struct city_breakable_s
{
    breakable_kind_t kind;
    Vector3 base; /* foot, on the ground                       */
    float yaw;    /* a lamp's arm; a tree's turn               */
    Vector3 size; /* a tree's crown width (x) and height (y)   */
    Color color;  /* a tree's leaves                           */
    int box;      /* its collision box                         */
    int signal_node; /* traffic light's road intersection       */
    bool signal_east_west; /* traffic light's approach axis       */
}
city_breakable_t;

/* A door on the island and the room it leads to (interior.c). */
typedef struct city_interior_s
{
    bool valid;
    int style;        /* which room (interior.c's table)         */
    Vector3 door;     /* outside: where you stand to go in       */
    float door_yaw;   /* facing the wall                         */
    Vector3 frame;    /* the door's foot, on the wall            */
    Vector3 room_min; /* inside the walls, floor at room_min.y   */
    Vector3 room_max;
    Vector3 exit;     /* inside: where you stand to leave        */
    float exit_yaw;   /* facing the exit door                    */
}
city_interior_t;

typedef struct city_s
{
    city_block_t blocks[CITY_BLOCKS][CITY_BLOCKS]; /* [z][x]               */

    city_box_t boxes[MAX_CITY_BOXES];
    int box_count;
    city_piece_t pieces[MAX_CITY_PIECES];
    int piece_count;
    city_prop_t props[MAX_CITY_PROPS];
    int prop_count;
    Vector3 lamps[MAX_CITY_LAMPS]; /* bulb positions       */
    int lamp_breakable[MAX_CITY_LAMPS]; /* each lamp's post   */
    int lamp_count;
    int traffic_light_breakables[ROAD_NODES * ROAD_NODES][4]; /* two per approach axis */
    city_breakable_t breakables[MAX_CITY_BREAKABLES];
    int breakable_count;
    city_marker_t markers[MAX_CITY_MARKERS];
    int marker_count;

    Vector3 spots[SPOT_COUNT];
    float spot_yaw[SPOT_COUNT];
    bool spot_valid[SPOT_COUNT];

    city_hideout_t hideouts[MAX_HIDEOUTS];
    int hideout_count;

    city_interior_t interiors[MAX_INTERIORS];

    /* Collision grid: cell -> [cell_start, cell_start + cell_count) in refs. */
    int cell_start[COLLISION_GRID * COLLISION_GRID];
    int cell_count[COLLISION_GRID * COLLISION_GRID];
    int refs[MAX_COLLISION_REFS];
    int ref_count;

    unsigned int rng;
}
city_t;

typedef struct city_hit_s
{
    bool hit;
    float distance;
    Vector3 point;
    Vector3 normal;
    int box; /* -1 = the ground                         */
}
city_hit_t;

/* ========================================================================== */
/* Generation (citygen.c)                                                     */
/* ========================================================================== */

/* Builds the whole city from the text map and `seed`. */
void city_generate(city_t *city, unsigned int seed);
void city_generate_layout(city_t *city, unsigned int seed,
                          const char layout[CITY_BLOCKS][CITY_BLOCKS + 1]);

/* Glyph map row for verification printouts. */
const char *city_map_row(int row);

/* ========================================================================== */
/* Building helpers used by the generator (city.c)                            */
/* ========================================================================== */

int city_add_box(city_t *city, Vector3 min, Vector3 max, unsigned short flags);
int city_add_piece(city_t *city, Vector3 min, Vector3 max, facade_t facade, Color color,
                   roof_t roof);
int city_add_prop(city_t *city, prop_type_t type, Vector3 position, Vector3 size, float yaw,
                  Color color);
int city_add_marker(city_t *city, marker_kind_t kind, int data, Vector3 position, float yaw);
void city_set_spot(city_t *city, spot_t spot, Vector3 position, float yaw);

/* Fills the collision grid.  Call once after every box is added. */
void city_build_grid(city_t *city);

/* Deterministic generator RNG. */
unsigned int city_rand(city_t *city);
float city_randf(city_t *city, float min_value, float max_value);
int city_randi(city_t *city, int min_value, int max_value); /* inclusive */

/* ========================================================================== */
/* Queries (city.c)                                                           */
/* ========================================================================== */

const char *district_name(district_t district);

/* Block grid coordinates under a point; false on a road or off the grid. */
bool city_block_at(float x, float z, int *out_block_x, int *out_block_z);
district_t city_district_at(const city_t *city, float x, float z);

/* World rectangle of a block between its curbs / of its building lot. */
Rectangle city_block_curb_rect(int block_x, int block_z);
Rectangle city_block_lot_rect(int block_x, int block_z);

bool city_on_road(float x, float z);
bool city_on_land(float x, float z);

/* Height of the pavement: 0 on roads, CURB_HEIGHT on blocks and the
 * promenade, WATER_LEVEL in the harbor. */
float city_base_height(float x, float z);

/* Highest walkable surface under a circle whose feet are at `feet_y`: the
 * pavement, or the top of a solid box low enough to step onto. */
float city_ground_height(const city_t *city, float x, float z, float radius, float feet_y);

/* Boxes whose XZ footprint overlaps the rectangle.  Returns the count. */
int city_query_boxes(const city_t *city, float min_x, float min_z, float max_x, float max_z,
                     int *out_boxes, int max_out);

/* First box with any of `flag_mask` along the ray, or the ground.  `dir`
 * must be normalized. */
city_hit_t city_raycast(const city_t *city, Vector3 origin, Vector3 dir, float max_distance,
                        unsigned short flag_mask);

/* True when nothing with `flag_mask` sits between the points. */
bool city_line_clear(const city_t *city, Vector3 from, Vector3 to, unsigned short flag_mask);

/* True when a person-sized circle at (x, z) overlaps no solid box. */
bool city_point_free(const city_t *city, float x, float z, float radius);

#endif /* CITY_H */
