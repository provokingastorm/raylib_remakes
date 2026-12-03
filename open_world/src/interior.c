/*
 * interior.c
 * ----------------------------------------------------------------------------
 * Doors, rooms and the teleport between them (see interior.h).
 *
 * Each room style is a list of furniture items in room space (x across,
 * z away from the door, y up, the door in the middle of the z = 0 wall).
 * The same list builds the collision boxes when the city is generated and
 * the mesh when the renderer starts, so the two always agree.
 * ----------------------------------------------------------------------------
 */

#include "interior.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "camera.h"
#include "game.h"
#include "meshbuild.h"
#include "mission.h"
#include "raymath.h"

#define WALL_THICKNESS   0.3f
#define DOOR_WIDTH       1.5f
#define DOOR_HEIGHT      2.5f
#define DOOR_STAND       1.1f   /* door point, out from the wall          */
#define ARRIVE_STAND     3.0f   /* inside, past the exit door's reach    */
#define SPOT_CLEARANCE   5.0f   /* doors keep clear of shops and contacts */
#define MIN_FACE_LENGTH  5.0f
#define MIN_PIECE_HEIGHT 4.0f
#define COVER_LOW        0.6f   /* furniture this high .. COVER_HIGH is   */
#define COVER_HIGH       1.6f   /*   cover for people and for the player  */
#define MAX_ITEMS        96

/* ========================================================================== */
/* Room styles                                                                */
/* ========================================================================== */

typedef enum item_kind_e
{
    ITEM_SOLID = 0,   /* furniture: blocks people and bullets          */
    ITEM_DECOR,       /* rugs, cabinets on the wall: looks only        */
    ITEM_GLOW         /* lamps, screens, windows: emissive, looks only */
} item_kind_t;

typedef struct item_s
{
    item_kind_t kind;
    Vector3     min;
    Vector3     max;
    Color       color;
} item_t;

typedef struct item_list_s
{
    item_t items[MAX_ITEMS];
    int    count;
} item_list_t;

typedef struct style_s
{
    const char  *title;        /* HUD, inside                        */
    const char  *enter_text;   /* prompt outside                     */
    district_t   district;
    block_type_t blocks[2];    /* preferred block kinds, in order    */
    int          anchor_spot;  /* put the door near this spot, or -1 */
    float        width;        /* room size, inside the walls        */
    float        depth;
    float        height;
    Color        floor;
    Color        wall;
    Color        ceiling;
    Color        door;
    Color        sign;         /* glowing panel over the street door */
    void (*furnish)(item_list_t *list);
} style_t;

static void add(item_list_t *const list, const item_kind_t kind, const float x0, const float y0,
                const float z0, const float x1, const float y1, const float z1,
                const unsigned char r, const unsigned char g, const unsigned char b)
{
    if (list->count >= MAX_ITEMS)
    {
        return;
    }
    item_t *const item = &list->items[list->count++];
    item->kind = kind;
    item->min = CLITERAL(Vector3){ x0, y0, z0 };
    item->max = CLITERAL(Vector3){ x1, y1, z1 };
    item->color = CLITERAL(Color){ r, g, b, 255 };
}

/* Safehouse: 16 x 12, the door at x = 8. */
static void furnish_safehouse(item_list_t *const list)
{
    add(list, ITEM_DECOR, 1.5f, 0.0f, 4.2f, 6.2f, 0.02f, 9.8f, 150, 44, 48);         /* rug   */
    add(list, ITEM_SOLID, 4.2f, 0.0f, 4.8f, 5.2f, 0.45f, 9.2f, 70, 92, 112);         /* couch */
    add(list, ITEM_SOLID, 5.2f, 0.0f, 4.8f, 5.7f, 0.95f, 9.2f, 60, 78, 98);
    add(list, ITEM_SOLID, 4.2f, 0.0f, 4.5f, 5.7f, 0.7f, 4.8f, 60, 78, 98);
    add(list, ITEM_SOLID, 4.2f, 0.0f, 9.2f, 5.7f, 0.7f, 9.5f, 60, 78, 98);
    add(list, ITEM_SOLID, 2.4f, 0.0f, 5.8f, 3.4f, 0.42f, 8.2f, 120, 84, 56);         /* table */
    add(list, ITEM_SOLID, 0.2f, 0.0f, 5.2f, 0.8f, 0.55f, 8.8f, 50, 44, 40);          /* tv    */
    add(list, ITEM_GLOW, 0.35f, 0.8f, 5.6f, 0.45f, 1.9f, 8.4f, 90, 140, 200);
    add(list, ITEM_SOLID, 0.3f, 0.0f, 9.9f, 3.4f, 0.55f, 11.8f, 200, 196, 186);      /* bed   */
    add(list, ITEM_DECOR, 0.3f, 0.55f, 10.0f, 3.4f, 0.62f, 11.0f, 70, 110, 90);
    add(list, ITEM_SOLID, 0.3f, 0.0f, 11.6f, 3.4f, 1.1f, 11.8f, 110, 80, 60);
    add(list, ITEM_SOLID, 10.0f, 0.0f, 5.5f, 12.2f, 0.75f, 7.5f, 140, 100, 64);      /* dining */
    add(list, ITEM_SOLID, 10.4f, 0.0f, 4.7f, 10.9f, 0.5f, 5.2f, 100, 70, 50);
    add(list, ITEM_SOLID, 11.3f, 0.0f, 4.7f, 11.8f, 0.5f, 5.2f, 100, 70, 50);
    add(list, ITEM_SOLID, 10.4f, 0.0f, 7.8f, 10.9f, 0.5f, 8.3f, 100, 70, 50);
    add(list, ITEM_SOLID, 11.3f, 0.0f, 7.8f, 11.8f, 0.5f, 8.3f, 100, 70, 50);
    add(list, ITEM_SOLID, 14.7f, 0.0f, 3.0f, 15.8f, 0.95f, 9.6f, 200, 200, 196);     /* kitchen */
    add(list, ITEM_DECOR, 15.3f, 1.9f, 3.0f, 15.8f, 2.7f, 9.6f, 170, 150, 120);
    add(list, ITEM_SOLID, 14.7f, 0.0f, 10.0f, 15.8f, 2.0f, 11.6f, 220, 224, 228);
    add(list, ITEM_SOLID, 7.5f, 0.0f, 11.4f, 10.5f, 2.2f, 11.8f, 110, 80, 60);       /* books */
    add(list, ITEM_DECOR, 7.6f, 1.2f, 11.3f, 10.4f, 1.6f, 11.4f, 160, 60, 50);
    add(list, ITEM_SOLID, 13.4f, 0.0f, 0.4f, 14.0f, 1.2f, 1.0f, 60, 120, 70);        /* plant */
    add(list, ITEM_GLOW, 11.5f, 1.1f, 11.92f, 14.2f, 2.6f, 12.0f, 60, 80, 120);      /* window */
    add(list, ITEM_GLOW, 3.5f, 3.52f, 6.5f, 4.5f, 3.6f, 7.5f, 255, 220, 170);        /* lamps */
    add(list, ITEM_GLOW, 10.6f, 3.52f, 6.0f, 11.6f, 3.6f, 7.0f, 255, 220, 170);
    add(list, ITEM_GLOW, 7.5f, 3.52f, 1.6f, 8.5f, 3.6f, 2.4f, 255, 220, 170);
}

/* Office floor: 22 x 16, the lift at x = 11, a central aisle. */
static void furnish_offices(item_list_t *const list)
{
    static const float rows[3] = { 4.5f, 8.0f, 11.5f };
    static const float columns[4] = { 2.0f, 5.6f, 13.8f, 17.4f };
    for (int row = 0; row < 3; ++row)
    {
        for (int column = 0; column < 4; ++column)
        {
            const float x = columns[column];
            const float z = rows[row];
            add(list, ITEM_SOLID, x, 0.0f, z, x + 2.6f, 0.75f, z + 1.2f, 180, 170, 150);
            add(list, ITEM_GLOW, x + 1.0f, 0.75f, z + 0.85f, x + 1.7f, 1.2f, z + 0.92f, 120, 180,
                230);
            add(list, ITEM_SOLID, x + 1.0f, 0.0f, z - 0.8f, x + 1.6f, 0.55f, z - 0.2f, 40, 40, 48);
            add(list, ITEM_SOLID, x - 0.1f, 0.0f, z + 1.25f, x + 2.7f, 1.3f, z + 1.4f, 110, 124,
                140);
        }
    }
    add(list, ITEM_SOLID, 9.2f, 0.0f, 13.4f, 12.8f, 0.75f, 15.2f, 90, 70, 55);       /* meeting */
    add(list, ITEM_GLOW, 0.0f, 1.0f, 2.0f, 0.08f, 3.2f, 14.0f, 70, 90, 130);          /* windows */
    add(list, ITEM_GLOW, 21.92f, 1.0f, 2.0f, 22.0f, 3.2f, 14.0f, 70, 90, 130);
    add(list, ITEM_SOLID, 0.5f, 0.0f, 0.5f, 1.1f, 1.3f, 1.1f, 60, 120, 70);           /* plants */
    add(list, ITEM_SOLID, 20.9f, 0.0f, 0.5f, 21.5f, 1.3f, 1.1f, 60, 120, 70);
    add(list, ITEM_SOLID, 20.8f, 0.0f, 7.0f, 21.4f, 1.3f, 7.6f, 200, 220, 240);       /* cooler */
    for (int strip = 0; strip < 3; ++strip)
    {
        const float z = 3.8f + 4.0f * (float)strip;
        add(list, ITEM_GLOW, 3.0f, 3.72f, z, 19.0f, 3.8f, z + 0.3f, 230, 236, 255);
    }
}

/* Workshop: 24 x 18, tall, a car up on the lift. */
static void furnish_workshop(item_list_t *const list)
{
    add(list, ITEM_SOLID, 0.3f, 0.0f, 3.0f, 1.3f, 0.95f, 9.0f, 120, 100, 70);        /* benches */
    add(list, ITEM_SOLID, 0.3f, 0.0f, 10.0f, 1.3f, 0.95f, 15.0f, 120, 100, 70);
    add(list, ITEM_DECOR, 0.02f, 1.4f, 3.0f, 0.12f, 2.4f, 15.0f, 80, 80, 84);
    add(list, ITEM_SOLID, 8.5f, 0.0f, 7.2f, 9.0f, 3.2f, 7.7f, 200, 170, 40);         /* lift */
    add(list, ITEM_SOLID, 15.0f, 0.0f, 7.2f, 15.5f, 3.2f, 7.7f, 200, 170, 40);
    add(list, ITEM_SOLID, 8.5f, 0.0f, 12.3f, 9.0f, 3.2f, 12.8f, 200, 170, 40);
    add(list, ITEM_SOLID, 15.0f, 0.0f, 12.3f, 15.5f, 3.2f, 12.8f, 200, 170, 40);
    add(list, ITEM_DECOR, 8.5f, 1.5f, 7.3f, 15.5f, 1.7f, 7.6f, 200, 170, 40);        /* arms */
    add(list, ITEM_DECOR, 8.5f, 1.5f, 12.4f, 15.5f, 1.7f, 12.7f, 200, 170, 40);
    add(list, ITEM_DECOR, 9.6f, 1.7f, 8.2f, 14.4f, 2.5f, 11.8f, 150, 40, 40);        /* car */
    add(list, ITEM_DECOR, 10.8f, 2.5f, 8.6f, 13.2f, 3.2f, 11.4f, 120, 30, 30);
    add(list, ITEM_DECOR, 11.0f, 0.0f, 9.0f, 13.0f, 0.01f, 11.0f, 40, 40, 40);       /* stain */
    add(list, ITEM_SOLID, 17.5f, 0.0f, 13.0f, 18.7f, 1.2f, 14.2f, 150, 110, 60);     /* crates */
    add(list, ITEM_SOLID, 18.9f, 0.0f, 13.0f, 20.1f, 1.2f, 14.2f, 140, 104, 58);
    add(list, ITEM_DECOR, 18.2f, 1.2f, 13.3f, 19.4f, 2.4f, 14.5f, 150, 110, 60);
    add(list, ITEM_SOLID, 20.5f, 0.0f, 4.0f, 21.7f, 1.2f, 5.2f, 150, 110, 60);
    add(list, ITEM_SOLID, 4.0f, 0.0f, 13.5f, 5.2f, 1.2f, 14.7f, 140, 104, 58);
    add(list, ITEM_SOLID, 21.0f, 0.0f, 9.0f, 21.8f, 1.1f, 9.8f, 60, 90, 140);        /* barrels */
    add(list, ITEM_SOLID, 22.0f, 0.0f, 9.0f, 22.8f, 1.1f, 9.8f, 60, 90, 140);
    add(list, ITEM_SOLID, 21.5f, 0.0f, 10.0f, 22.3f, 1.1f, 10.8f, 150, 50, 40);
    add(list, ITEM_SOLID, 4.0f, 0.0f, 16.9f, 16.0f, 3.0f, 17.7f, 90, 92, 96);        /* racks */
    add(list, ITEM_DECOR, 4.3f, 1.0f, 16.8f, 15.7f, 1.5f, 16.9f, 170, 130, 70);
    add(list, ITEM_DECOR, 4.3f, 2.2f, 16.8f, 15.7f, 2.7f, 16.9f, 110, 120, 140);
    for (int lamp = 0; lamp < 6; ++lamp)
    {
        const float x = 5.0f + 7.0f * (float)(lamp % 3);
        const float z = lamp < 3 ? 5.0f : 13.0f;
        add(list, ITEM_GLOW, x, 5.4f, z, x + 1.2f, 5.5f, z + 0.6f, 255, 230, 180);
    }
    add(list, ITEM_GLOW, 4.0f, 5.92f, 8.5f, 20.0f, 6.0f, 9.5f, 200, 210, 230);      /* skylight */
}

/* Dockside bar: 18 x 14, low and dim. */
static void furnish_bar(item_list_t *const list)
{
    add(list, ITEM_SOLID, 3.0f, 0.0f, 9.8f, 15.0f, 1.1f, 10.8f, 90, 56, 36);         /* bar */
    add(list, ITEM_DECOR, 2.9f, 1.1f, 9.7f, 15.1f, 1.16f, 10.9f, 60, 36, 24);
    add(list, ITEM_SOLID, 3.0f, 0.0f, 13.3f, 15.0f, 2.4f, 13.9f, 70, 46, 30);        /* shelf */
    add(list, ITEM_GLOW, 3.4f, 1.3f, 13.2f, 14.6f, 1.7f, 13.3f, 120, 200, 140);      /* bottles */
    add(list, ITEM_GLOW, 6.5f, 2.5f, 13.85f, 11.5f, 3.1f, 13.95f, 255, 80, 170);     /* neon */
    for (int stool = 0; stool < 7; ++stool)
    {
        const float x = 3.8f + 1.6f * (float)stool;
        add(list, ITEM_SOLID, x, 0.0f, 8.6f, x + 0.5f, 0.75f, 9.1f, 150, 30, 30);
    }
    add(list, ITEM_SOLID, 2.5f, 0.0f, 3.5f, 3.7f, 0.75f, 4.7f, 80, 52, 34);          /* tables */
    add(list, ITEM_SOLID, 13.8f, 0.0f, 3.5f, 15.0f, 0.75f, 4.7f, 80, 52, 34);
    add(list, ITEM_SOLID, 0.2f, 0.0f, 2.5f, 0.9f, 0.9f, 7.5f, 110, 30, 30);          /* booth */
    add(list, ITEM_SOLID, 6.8f, 0.0f, 4.8f, 11.2f, 0.85f, 7.0f, 80, 50, 30);         /* pool */
    add(list, ITEM_DECOR, 7.0f, 0.85f, 5.0f, 11.0f, 0.88f, 6.8f, 30, 110, 60);
    add(list, ITEM_GLOW, 8.0f, 2.9f, 5.6f, 10.0f, 3.0f, 6.2f, 255, 230, 170);
    add(list, ITEM_GLOW, 16.6f, 0.0f, 6.0f, 17.6f, 1.6f, 7.0f, 255, 150, 60);       /* jukebox */
    add(list, ITEM_GLOW, 4.0f, 3.52f, 11.4f, 5.0f, 3.6f, 12.2f, 255, 190, 120);     /* lamps */
    add(list, ITEM_GLOW, 13.0f, 3.52f, 11.4f, 14.0f, 3.6f, 12.2f, 255, 190, 120);
    add(list, ITEM_GLOW, 8.5f, 3.52f, 1.5f, 9.5f, 3.6f, 2.3f, 255, 190, 120);
}

/* A walk-up apartment. The mission bomb sits on the side table. */
static void furnish_apartment(item_list_t *const list)
{
    add(list, ITEM_DECOR, 1.0f, 0.01f, 3.0f, 8.0f, 0.03f, 9.0f, 110, 72, 72);   /* rug */
    add(list, ITEM_SOLID, 1.0f, 0.0f, 4.0f, 5.5f, 0.45f, 8.5f, 62, 74, 88);    /* couch */
    add(list, ITEM_SOLID, 1.0f, 0.0f, 3.7f, 5.5f, 0.8f, 4.2f, 62, 74, 88);
    add(list, ITEM_SOLID, 6.5f, 0.0f, 6.0f, 9.0f, 0.42f, 7.2f, 92, 68, 48);  /* coffee table */
    add(list, ITEM_SOLID, 15.5f, 0.0f, 2.0f, 19.4f, 0.9f, 3.0f, 104, 96, 84); /* kitchen */
    add(list, ITEM_SOLID, 18.8f, 0.0f, 3.0f, 19.4f, 1.4f, 8.0f, 104, 96, 84);
    add(list, ITEM_GLOW, 19.0f, 1.0f, 3.5f, 19.2f, 1.8f, 7.5f, 100, 180, 220);
    add(list, ITEM_SOLID, 2.0f, 0.0f, 12.0f, 7.5f, 0.55f, 15.2f, 186, 178, 164); /* bed */
    add(list, ITEM_DECOR, 2.0f, 0.55f, 12.1f, 7.4f, 0.62f, 14.8f, 72, 96, 132);
    add(list, ITEM_SOLID, 10.8f, 0.0f, 8.0f, 13.6f, 0.82f, 10.2f, 72, 54, 42); /* bomb table */
    add(list, ITEM_SOLID, 14.8f, 0.0f, 12.2f, 19.3f, 0.75f, 13.0f, 118, 92, 64); /* shelves */
    add(list, ITEM_GLOW, 4.0f, 3.52f, 5.8f, 5.0f, 3.6f, 7.0f, 255, 216, 170);
    add(list, ITEM_GLOW, 15.0f, 3.52f, 8.0f, 16.0f, 3.6f, 9.2f, 255, 216, 170);
}

static const style_t styles[MAX_INTERIORS] = {
    { "Safehouse", "Go up to the safehouse", DISTRICT_ELM, { BLOCK_DINER, BLOCK_DINER },
      SPOT_SAFEHOUSE, 16.0f, 12.0f, 3.6f, { 150, 116, 84, 255 }, { 214, 200, 176, 255 },
      { 236, 230, 220, 255 }, { 96, 60, 40, 255 }, { 255, 200, 120, 255 }, furnish_safehouse },
    { "Halden Building, 14th floor", "Take the lift to the 14th floor", DISTRICT_SPIRE,
      { BLOCK_OFFICES, BLOCK_TOWERS }, -1, 22.0f, 16.0f, 3.8f, { 70, 80, 96, 255 },
      { 200, 204, 210, 255 }, { 226, 230, 236, 255 }, { 150, 156, 164, 255 },
      { 140, 200, 255, 255 }, furnish_offices },
    { "Foundry Row workshop", "Enter the workshop", DISTRICT_FOUNDRY,
      { BLOCK_WAREHOUSES, BLOCK_FACTORY }, -1, 24.0f, 18.0f, 6.0f, { 92, 92, 90, 255 },
      { 140, 132, 118, 255 }, { 70, 70, 74, 255 }, { 170, 110, 40, 255 }, { 255, 170, 60, 255 },
      furnish_workshop },
    { "The Brine Barrel", "Enter the Brine Barrel", DISTRICT_DOCKS,
      { BLOCK_WAREHOUSES, BLOCK_TRUCK_YARD }, -1, 18.0f, 14.0f, 3.6f, { 70, 50, 36, 255 },
      { 96, 70, 56, 255 }, { 60, 46, 38, 255 }, { 70, 40, 30, 255 }, { 255, 80, 170, 255 },
      furnish_bar },
    { "Apartment 3B", "Enter the apartment building", DISTRICT_SPIRE,
      { BLOCK_APARTMENTS, BLOCK_TOWERS }, -1, 20.0f, 16.0f, 3.6f, { 98, 88, 82, 255 },
      { 174, 158, 148, 255 }, { 218, 208, 198, 255 }, { 88, 58, 48, 255 }, { 255, 88, 62, 255 },
      furnish_apartment },
};

static void furnish(const int style, item_list_t *const list)
{
    list->count = 0;
    styles[style].furnish(list);
}

/* ========================================================================== */
/* Geometry helpers                                                           */
/* ========================================================================== */

static float flat_distance_sq(const Vector3 a, const Vector3 b)
{
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return dx * dx + dz * dz;
}

/* An axis aligned box against a wall: `along` is the offset along the wall
 * from `foot`, `out0 .. out1` the distance out from it along `normal`. */
static void wall_box(Vector3 *const min, Vector3 *const max, const Vector3 foot,
                     const Vector3 normal, const float along0, const float along1, const float y0,
                     const float y1, const float out0, const float out1)
{
    const bool along_x = fabsf(normal.z) > 0.5f;   /* the wall runs along x */
    const float a0 = along_x ? foot.x + along0 : foot.z + along0;
    const float a1 = along_x ? foot.x + along1 : foot.z + along1;
    const float o0 = (along_x ? foot.z : foot.x) + (along_x ? normal.z : normal.x) * out0;
    const float o1 = (along_x ? foot.z : foot.x) + (along_x ? normal.z : normal.x) * out1;
    const float lo = fminf(o0, o1);
    const float hi = fmaxf(o0, o1);
    *min = along_x ? CLITERAL(Vector3){ a0, foot.y + y0, lo } : CLITERAL(Vector3){ lo, foot.y + y0, a0 };
    *max = along_x ? CLITERAL(Vector3){ a1, foot.y + y1, hi } : CLITERAL(Vector3){ hi, foot.y + y1, a1 };
}

static Vector3 room_origin(const int index)
{
    return CLITERAL(Vector3){ INTERIOR_ZONE_X + INTERIOR_SPACING * (float)index, 0.0f,
                              INTERIOR_ZONE_Z };
}

static Vector3 to_world(const city_interior_t *const room, const Vector3 local)
{
    return CLITERAL(Vector3){ room->room_min.x + local.x, room->room_min.y + local.y,
                              room->room_min.z + local.z };
}

/* ========================================================================== */
/* Generation                                                                 */
/* ========================================================================== */

/* A face of a building piece where a door could go. */
typedef struct door_choice_s
{
    bool    found;
    float   score;
    Vector3 frame;
    Vector3 door;
    Vector3 normal;
} door_choice_t;

static bool clear_of_spots(const city_t *const city, const Vector3 point, const int anchor)
{
    for (int spot = 0; spot < SPOT_COUNT; ++spot)
    {
        if (spot != anchor && city->spot_valid[spot] &&
            flat_distance_sq(point, city->spots[spot]) < SPOT_CLEARANCE * SPOT_CLEARANCE)
        {
            return false;
        }
    }
    return true;
}

static void consider_faces(const city_t *const city, const city_piece_t *const piece,
                           const Rectangle lot, const int anchor, door_choice_t *const best)
{
    static const Vector3 normals[4] = {
        { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f, 1.0f }, { -1.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }
    };
    for (int face = 0; face < 4; ++face)
    {
        const Vector3 n = normals[face];
        const bool along_x = face < 2;
        const float length = along_x ? piece->max.x - piece->min.x : piece->max.z - piece->min.z;
        if (length < MIN_FACE_LENGTH)
        {
            continue;
        }
        Vector3 frame;
        frame.x = along_x ? (piece->min.x + piece->max.x) * 0.5f
                          : (n.x < 0.0f ? piece->min.x : piece->max.x);
        frame.z = along_x ? (n.z < 0.0f ? piece->min.z : piece->max.z)
                          : (piece->min.z + piece->max.z) * 0.5f;
        frame.y = CURB_HEIGHT;
        const Vector3 door = { frame.x + n.x * DOOR_STAND, CURB_HEIGHT, frame.z + n.z * DOOR_STAND };
        const Vector3 beyond = { frame.x + n.x * (DOOR_STAND + 1.6f), CURB_HEIGHT,
                                 frame.z + n.z * (DOOR_STAND + 1.6f) };
        if (city_on_road(door.x, door.z) || !city_point_free(city, door.x, door.z, 0.7f) ||
            !city_point_free(city, beyond.x, beyond.z, 0.5f) ||
            !clear_of_spots(city, door, anchor))
        {
            continue;
        }
        /* Near the anchor spot, or else as close to the street as it gets. */
        float score;
        if (anchor >= 0 && city->spot_valid[anchor])
        {
            score = sqrtf(flat_distance_sq(door, city->spots[anchor]));
        }
        else
        {
            const float to_x = fminf(door.x - lot.x, lot.x + lot.width - door.x);
            const float to_z = fminf(door.z - lot.y, lot.y + lot.height - door.z);
            score = fminf(to_x, to_z);
        }
        if (!best->found || score < best->score)
        {
            best->found = true;
            best->score = score;
            best->frame = frame;
            best->door = door;
            best->normal = n;
        }
    }
}

/* The door for one style: the first suitable block, best wall in it. */
static door_choice_t choose_door(const city_t *const city, const style_t *const style)
{
    for (int kind = 0; kind < 2; ++kind)
    {
        for (int block_z = 0; block_z < CITY_BLOCKS; ++block_z)
        {
            for (int block_x = 0; block_x < CITY_BLOCKS; ++block_x)
            {
                const city_block_t *const block = &city->blocks[block_z][block_x];
                const bool anywhere = style->anchor_spot >= 0;
                if (block->type != style->blocks[kind] ||
                    (!anywhere && block->district != style->district))
                {
                    continue;
                }
                const Rectangle lot = city_block_lot_rect(block_x, block_z);
                door_choice_t best;
                memset(&best, 0, sizeof(best));
                for (int index = 0; index < city->piece_count; ++index)
                {
                    const city_piece_t *const piece = &city->pieces[index];
                    const float cx = (piece->min.x + piece->max.x) * 0.5f;
                    const float cz = (piece->min.z + piece->max.z) * 0.5f;
                    if (piece->min.y > 0.5f || piece->max.y - piece->min.y < MIN_PIECE_HEIGHT ||
                        cx < lot.x || cx > lot.x + lot.width || cz < lot.y ||
                        cz > lot.y + lot.height)
                    {
                        continue;
                    }
                    consider_faces(city, piece, lot, style->anchor_spot, &best);
                }
                if (best.found)
                {
                    return best;
                }
            }
        }
    }
    door_choice_t none;
    memset(&none, 0, sizeof(none));
    return none;
}

/* The heist still needs a usable door when a custom layout has no Spire
 * apartments. Prefer a real building face anywhere in the city. */
static door_choice_t choose_door_any_building(const city_t *const city, const int anchor)
{
    door_choice_t best;
    memset(&best, 0, sizeof(best));
    for (int block_z = 0; block_z < CITY_BLOCKS; ++block_z)
    {
        for (int block_x = 0; block_x < CITY_BLOCKS; ++block_x)
        {
            const Rectangle lot = city_block_lot_rect(block_x, block_z);
            for (int index = 0; index < city->piece_count; ++index)
            {
                const city_piece_t *const piece = &city->pieces[index];
                const float cx = (piece->min.x + piece->max.x) * 0.5f;
                const float cz = (piece->min.z + piece->max.z) * 0.5f;
                if (piece->min.y > 0.5f || piece->max.y - piece->min.y < MIN_PIECE_HEIGHT ||
                    cx < lot.x || cx > lot.x + lot.width || cz < lot.y || cz > lot.y + lot.height)
                {
                    continue;
                }
                consider_faces(city, piece, lot, anchor, &best);
            }
        }
    }
    return best;
}

static bool fallback_door_clear_of_interiors(const city_t *const city, const Vector3 door)
{
    const float clearance = 2.5f;
    for (int index = 0; index < MAX_INTERIORS; ++index)
    {
        if (!city->interiors[index].valid)
        {
            continue;
        }
        if (flat_distance_sq(door, city->interiors[index].door) < clearance * clearance)
        {
            return false;
        }
    }
    return true;
}

/* Last resort for deliberately sparse custom maps: put a freestanding portal
 * on clear pavement close to the safehouse, which every story layout has. */
static door_choice_t choose_fallback_portal(const city_t *const city)
{
    door_choice_t choice;
    memset(&choice, 0, sizeof(choice));
    static const spot_t anchors[] =
    {
        SPOT_SAFEHOUSE, SPOT_DINER, SPOT_GARAGE, SPOT_VANE_PLAZA
    };
    static const Vector3 directions[4] =
    {
        { 1.0f, 0.0f, 0.0f }, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}
    };
    for (int anchor_index = 0; anchor_index < (int)(sizeof(anchors) / sizeof(anchors[0]));
         ++anchor_index)
    {
        const spot_t anchor_spot = anchors[anchor_index];
        if (!city->spot_valid[anchor_spot])
        {
            continue;
        }
        const Vector3 anchor = city->spots[anchor_spot];
        for (float radius = 8.0f; radius <= 40.0f; radius += 4.0f)
        {
            for (int direction = 0; direction < 4; ++direction)
            {
                const Vector3 offset = directions[direction];
                const Vector3 frame = { anchor.x + offset.x * radius, CURB_HEIGHT,
                                        anchor.z + offset.z * radius };
                const Vector3 normal = { -offset.x, 0.0f, -offset.z };
                const Vector3 door = { frame.x + normal.x * DOOR_STAND, CURB_HEIGHT,
                                       frame.z + normal.z * DOOR_STAND };
                const Vector3 beyond = { frame.x + normal.x * (DOOR_STAND + 1.6f), CURB_HEIGHT,
                                         frame.z + normal.z * (DOOR_STAND + 1.6f) };
                if (city_on_road(door.x, door.z) ||
                    !city_point_free(city, frame.x, frame.z, 0.25f) ||
                    !city_point_free(city, door.x, door.z, 0.7f) ||
                    !city_point_free(city, beyond.x, beyond.z, 0.5f) ||
                    !clear_of_spots(city, door, anchor_spot) ||
                    !fallback_door_clear_of_interiors(city, door))
                {
                    continue;
                }
                choice.found = true;
                choice.score = radius;
                choice.frame = frame;
                choice.door = door;
                choice.normal = normal;
                return choice;
            }
        }
    }
    return choice;
}

static void add_room_collision(city_t *const city, const city_interior_t *const room)
{
    const unsigned short wall = BOX_FLAG_SOLID | BOX_FLAG_SHOTS | BOX_FLAG_BUILDING;
    const Vector3 lo = room->room_min;
    const Vector3 hi = room->room_max;
    const float t = WALL_THICKNESS;
    city_add_box(city, CLITERAL(Vector3){ lo.x - t, lo.y - 0.5f, lo.z - t },
                 CLITERAL(Vector3){ hi.x + t, lo.y, hi.z + t }, wall);               /* floor   */
    city_add_box(city, CLITERAL(Vector3){ lo.x - t, hi.y, lo.z - t },
                 CLITERAL(Vector3){ hi.x + t, hi.y + t, hi.z + t }, wall);           /* ceiling */
    city_add_box(city, CLITERAL(Vector3){ lo.x - t, lo.y, lo.z - t },
                 CLITERAL(Vector3){ lo.x, hi.y, hi.z + t }, wall);                   /* west    */
    city_add_box(city, CLITERAL(Vector3){ hi.x, lo.y, lo.z - t },
                 CLITERAL(Vector3){ hi.x + t, hi.y, hi.z + t }, wall);               /* east    */
    city_add_box(city, CLITERAL(Vector3){ lo.x, lo.y, lo.z - t },
                 CLITERAL(Vector3){ hi.x, hi.y, lo.z }, wall);                       /* door    */
    city_add_box(city, CLITERAL(Vector3){ lo.x, lo.y, hi.z },
                 CLITERAL(Vector3){ hi.x, hi.y, hi.z + t }, wall);                   /* back    */

    item_list_t list;
    furnish(room->style, &list);
    for (int index = 0; index < list.count; ++index)
    {
        const item_t *const item = &list.items[index];
        if (item->kind != ITEM_SOLID)
        {
            continue;
        }
        const float height = item->max.y - item->min.y;
        unsigned short flags = BOX_FLAG_SOLID | BOX_FLAG_SHOTS;
        if (item->min.y < 0.01f && height >= COVER_LOW && height <= COVER_HIGH)
        {
            flags |= BOX_FLAG_COVER;
        }
        city_add_box(city, to_world(room, item->min), to_world(room, item->max), flags);
    }
}

void interiors_generate(city_t *const city)
{
    for (int index = 0; index < MAX_INTERIORS; ++index)
    {
        city_interior_t *const room = &city->interiors[index];
        memset(room, 0, sizeof(*room));
        const style_t *const style = &styles[index];
        door_choice_t choice = choose_door(city, style);
        if (!choice.found && index == INTERIOR_APARTMENT)
        {
            const int anchor = city->spot_valid[SPOT_VANE_PLAZA] ? SPOT_VANE_PLAZA : -1;
            choice = choose_door_any_building(city, anchor);
        }
        if (!choice.found && index == INTERIOR_APARTMENT)
        {
            choice = choose_fallback_portal(city);
        }
        if (!choice.found)
        {
            continue;   /* this level has no block for it */
        }
        room->valid = true;
        room->style = index;
        room->frame = choice.frame;
        room->door = choice.door;
        room->door_yaw = yaw_from_direction(-choice.normal.x, -choice.normal.z);
        room->room_min = room_origin(index);
        room->room_max = CLITERAL(Vector3){ room->room_min.x + style->width,
                                            room->room_min.y + style->height,
                                            room->room_min.z + style->depth };
        room->exit = CLITERAL(Vector3){ room->room_min.x + style->width * 0.5f, room->room_min.y,
                                        room->room_min.z + DOOR_STAND };
        room->exit_yaw = PI;   /* facing the exit door, on the z = min wall */
        if (index == INTERIOR_APARTMENT)
        {
            city->spots[SPOT_HEIST_APARTMENT] = room->door;
            city->spot_yaw[SPOT_HEIST_APARTMENT] = room->door_yaw;
            city->spot_valid[SPOT_HEIST_APARTMENT] = true;
        }
        add_room_collision(city, room);
    }
}

/* ========================================================================== */
/* Queries                                                                    */
/* ========================================================================== */

int interior_at(const city_t *const city, const Vector3 position)
{
    for (int index = 0; index < MAX_INTERIORS; ++index)
    {
        const city_interior_t *const room = &city->interiors[index];
        if (room->valid && position.x >= room->room_min.x - 1.0f &&
            position.x <= room->room_max.x + 1.0f && position.z >= room->room_min.z - 1.0f &&
            position.z <= room->room_max.z + 1.0f && position.y >= room->room_min.y - 2.0f &&
            position.y <= room->room_max.y + 2.0f)
        {
            return index;
        }
    }
    return -1;
}

const char *interior_title_at(const city_t *const city, const Vector3 position)
{
    const int index = interior_at(city, position);
    return index >= 0 ? styles[city->interiors[index].style].title : NULL;
}

Vector3 interior_map_position(const city_t *const city, const Vector3 position)
{
    const int index = interior_at(city, position);
    return index >= 0 ? city->interiors[index].door : position;
}

int interior_door_near(const game_t *const game, const Vector3 position, bool *const leaving,
                       bool *const usable, char *const prompt, const int prompt_size)
{
    const city_t *const city = &game->city;
    const float reach = INTERIOR_DOOR_RADIUS * INTERIOR_DOOR_RADIUS;
    for (int index = 0; index < MAX_INTERIORS; ++index)
    {
        const city_interior_t *const room = &city->interiors[index];
        if (!room->valid)
        {
            continue;
        }
        if (flat_distance_sq(position, room->exit) < reach &&
            fabsf(position.y - room->exit.y) < 1.5f)
        {
            *leaving = true;
            *usable = true;
            snprintf(prompt, (size_t)prompt_size, "Leave");
            return index;
        }
        if (flat_distance_sq(position, room->door) < reach &&
            fabsf(position.y - room->door.y) < 1.5f)
        {
            *leaving = false;
            *usable = game->heat.level == 0 ||
                      mission_bomb_targets_interior(game, index);
            snprintf(prompt, (size_t)prompt_size, "%s",
                     *usable ? styles[room->style].enter_text : "Locked: lose the police first");
            return index;
        }
    }
    return -1;
}

/* ========================================================================== */
/* The teleport                                                               */
/* ========================================================================== */

static void place(game_t *const game, const int slot, entity_t *const player, const Vector3 at,
                  const float yaw)
{
    player->position = at;
    player->prev_position = at;
    player->velocity = CLITERAL(Vector3){ 0.0f, 0.0f, 0.0f };
    player->yaw = yaw;
    player->prev_yaw = yaw;
    player->on_ground = true;
    player->in_cover = false;
    player->cover_box = -1;
    if (slot == game->local_slot)
    {
        game->camera.yaw = yaw;
        game->camera.pitch = -0.15f;
        camera_snap(game);
    }
    audio_play_at(game, SFX_DOOR, at, 0.8f, 0.1f);
}

bool interior_use_door(game_t *const game, const int slot, entity_t *const player)
{
    bool leaving = false;
    bool usable = false;
    char prompt[96];
    const int index =
        interior_door_near(game, player->position, &leaving, &usable, prompt, (int)sizeof(prompt));
    if (index < 0 || !usable)
    {
        return false;
    }
    const city_interior_t *const room = &game->city.interiors[index];
    if (leaving)
    {
        /* Out on the sidewalk, back to the wall. */
        place(game, slot, player, room->door, wrap_angle(room->door_yaw + PI));
    }
    else
    {
        const Vector3 arrive = { room->exit.x, room->exit.y, room->room_min.z + ARRIVE_STAND };
        place(game, slot, player, arrive, wrap_angle(room->exit_yaw + PI));
    }
    return true;
}

/* ========================================================================== */
/* Meshes                                                                     */
/* ========================================================================== */

static void mesh_box(mesh_builder_t *const builder, const Vector3 min, const Vector3 max,
                     const float mode, const Color color)
{
    const Vector3 base = { (min.x + max.x) * 0.5f, min.y, (min.z + max.z) * 0.5f };
    const Vector3 size = { max.x - min.x, max.y - min.y, max.z - min.z };
    mb_box(builder, base, size, 0.0f, mode, color, true, true);
}

/* A door set into a wall: frame, panel, a step, and a sign over it. */
static void mesh_door(mesh_builder_t *const builder, const Vector3 foot, const Vector3 normal,
                      const Color door, const Color sign, const bool outside)
{
    const float half = DOOR_WIDTH * 0.5f;
    const Color frame = { 50, 48, 46, 255 };
    Vector3 min;
    Vector3 max;
    wall_box(&min, &max, foot, normal, -half - 0.15f, half + 0.15f, 0.0f, DOOR_HEIGHT + 0.15f,
             0.0f, 0.08f);
    mesh_box(builder, min, max, MODE_LIT, frame);
    wall_box(&min, &max, foot, normal, -half, half, 0.0f, DOOR_HEIGHT, 0.0f, 0.12f);
    mesh_box(builder, min, max, MODE_LIT, door);
    wall_box(&min, &max, foot, normal, half - 0.3f, half - 0.18f, 1.05f, 1.15f, 0.12f, 0.2f);
    mesh_box(builder, min, max, MODE_LIT, CLITERAL(Color){ 200, 180, 120, 255 });   /* handle */
    if (outside)
    {
        wall_box(&min, &max, foot, normal, -half - 0.3f, half + 0.3f, -0.05f, 0.05f, 0.0f, 0.6f);
        mesh_box(builder, min, max, MODE_LIT, CLITERAL(Color){ 120, 118, 112, 255 }); /* step */
        /* A dark board with a lit strip: glow is bright, keep it small. */
        wall_box(&min, &max, foot, normal, -1.1f, 1.1f, DOOR_HEIGHT + 0.3f, DOOR_HEIGHT + 0.8f,
                 0.0f, 0.1f);
        mesh_box(builder, min, max, MODE_LIT, CLITERAL(Color){ 30, 28, 32, 255 });
        const Color dim = { (unsigned char)(sign.r / 2), (unsigned char)(sign.g / 2),
                            (unsigned char)(sign.b / 2), 255 };
        wall_box(&min, &max, foot, normal, -0.9f, 0.9f, DOOR_HEIGHT + 0.45f, DOOR_HEIGHT + 0.65f,
                 0.1f, 0.14f);
        mesh_box(builder, min, max, MODE_GLOW, dim);
    }
}

static void build_room(mesh_builder_t *const builder, const city_interior_t *const room)
{
    const style_t *const style = &styles[room->style];
    const Vector3 lo = room->room_min;
    const Vector3 hi = room->room_max;
    const float t = WALL_THICKNESS;
    mesh_box(builder, CLITERAL(Vector3){ lo.x - t, lo.y - 0.5f, lo.z - t },
             CLITERAL(Vector3){ hi.x + t, lo.y, hi.z + t }, MODE_LIT, style->floor);
    mesh_box(builder, CLITERAL(Vector3){ lo.x - t, hi.y, lo.z - t },
             CLITERAL(Vector3){ hi.x + t, hi.y + t, hi.z + t }, MODE_LIT, style->ceiling);
    mesh_box(builder, CLITERAL(Vector3){ lo.x - t, lo.y, lo.z - t },
             CLITERAL(Vector3){ lo.x, hi.y, hi.z + t }, MODE_LIT, style->wall);
    mesh_box(builder, CLITERAL(Vector3){ hi.x, lo.y, lo.z - t },
             CLITERAL(Vector3){ hi.x + t, hi.y, hi.z + t }, MODE_LIT, style->wall);
    mesh_box(builder, CLITERAL(Vector3){ lo.x, lo.y, lo.z - t },
             CLITERAL(Vector3){ hi.x, hi.y, lo.z }, MODE_LIT, style->wall);
    mesh_box(builder, CLITERAL(Vector3){ lo.x, lo.y, hi.z },
             CLITERAL(Vector3){ hi.x, hi.y, hi.z + t }, MODE_LIT, style->wall);
    /* Skirting, so the walls meet the floor. */
    const Color skirting = { (unsigned char)(style->wall.r * 0.6f),
                             (unsigned char)(style->wall.g * 0.6f),
                             (unsigned char)(style->wall.b * 0.6f), 255 };
    mesh_box(builder, CLITERAL(Vector3){ lo.x, lo.y, lo.z }, CLITERAL(Vector3){ lo.x + 0.04f, 0.12f, hi.z },
             MODE_LIT, skirting);
    mesh_box(builder, CLITERAL(Vector3){ hi.x - 0.04f, lo.y, lo.z }, CLITERAL(Vector3){ hi.x, 0.12f, hi.z },
             MODE_LIT, skirting);
    mesh_box(builder, CLITERAL(Vector3){ lo.x, lo.y, hi.z - 0.04f }, CLITERAL(Vector3){ hi.x, 0.12f, hi.z },
             MODE_LIT, skirting);

    item_list_t list;
    furnish(room->style, &list);
    for (int index = 0; index < list.count; ++index)
    {
        const item_t *const item = &list.items[index];
        mesh_box(builder, to_world(room, item->min), to_world(room, item->max),
                 item->kind == ITEM_GLOW ? MODE_GLOW : MODE_LIT, item->color);
    }

    /* The way out, on the near wall. */
    const Vector3 foot = { lo.x + (hi.x - lo.x) * 0.5f, lo.y, lo.z };
    mesh_door(builder, foot, CLITERAL(Vector3){ 0.0f, 0.0f, 1.0f }, style->door, style->sign,
              false);
    Vector3 min;
    Vector3 max;
    wall_box(&min, &max, foot, CLITERAL(Vector3){ 0.0f, 0.0f, 1.0f }, -0.5f, 0.5f,
             DOOR_HEIGHT + 0.2f, DOOR_HEIGHT + 0.45f, 0.0f, 0.06f);
    mesh_box(builder, min, max, MODE_GLOW, CLITERAL(Color){ 80, 230, 120, 255 });   /* exit sign */
}

void interior_build_meshes(game_t *const game)
{
    render_state_t *const render = &game->render;
    mesh_builder_t builder;
    mb_init(&builder);
    for (int index = 0; index < MAX_INTERIORS; ++index)
    {
        const city_interior_t *const room = &game->city.interiors[index];
        render->interior_has_room[index] = false;
        if (!room->valid)
        {
            continue;
        }
        build_room(&builder, room);
        render->interior_rooms[index] = mb_upload(&builder);
        render->interior_has_room[index] = true;
    }

    render->interior_has_doors = false;
    for (int index = 0; index < MAX_INTERIORS; ++index)
    {
        const city_interior_t *const room = &game->city.interiors[index];
        if (room->valid)
        {
            const Vector3 normal = { room->door.x - room->frame.x, 0.0f,
                                     room->door.z - room->frame.z };
            const Vector3 n = { normal.x / DOOR_STAND, 0.0f, normal.z / DOOR_STAND };
            const Vector3 foot = room->frame;   /* on the sidewalk */
            mesh_door(&builder, foot, n, styles[room->style].door, styles[room->style].sign, true);
            render->interior_has_doors = true;
        }
    }
    if (render->interior_has_doors)
    {
        render->interior_doors = mb_upload(&builder);
    }
    mb_free(&builder);
}

void interior_free_meshes(game_t *const game)
{
    render_state_t *const render = &game->render;
    for (int index = 0; index < MAX_INTERIORS; ++index)
    {
        if (render->interior_has_room[index])
        {
            UnloadMesh(render->interior_rooms[index]);
            render->interior_has_room[index] = false;
        }
    }
    if (render->interior_has_doors)
    {
        UnloadMesh(render->interior_doors);
        render->interior_has_doors = false;
    }
}

void interior_draw(game_t *const game)
{
    render_state_t *const render = &game->render;
    Material material = render->materials[RENDER_MATERIAL_PLAIN];
    material.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
    if (render->interior_has_doors)
    {
        DrawMesh(render->interior_doors, material, MatrixIdentity());
    }
    /* Only the room the camera is in: the others are walls away anyway. */
    const int inside = interior_at(&game->city, game->camera.view.position);
    if (inside >= 0 && render->interior_has_room[inside])
    {
        DrawMesh(render->interior_rooms[inside], material, MatrixIdentity());
    }
    Vector3 bomb;
    if (inside >= 0 && mission_bomb_position(game, &bomb) &&
        interior_at(&game->city, bomb) == inside)
    {
        const Vector3 device = { bomb.x, bomb.y + 0.2f, bomb.z };
        DrawCube(device, 0.75f, 0.4f, 0.55f, CLITERAL(Color){ 48, 46, 44, 255 });
        DrawCubeWires(device, 0.75f, 0.4f, 0.55f, CLITERAL(Color){ 120, 104, 88, 255 });
        const Color light = fmodf(game->time, 0.8f) < 0.4f ? RED : MAROON;
        DrawSphere(CLITERAL(Vector3){ bomb.x + 0.22f, bomb.y + 0.44f, bomb.z - 0.12f }, 0.08f,
                   light);
    }
}
