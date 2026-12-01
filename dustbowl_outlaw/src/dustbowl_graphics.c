/*
 * dustbowl_graphics.c
 * ----------------------------------------------------------------------------
 * Rendering for Dustbowl Outlaw.  Reads the game state, never changes it.
 * ----------------------------------------------------------------------------
 */

#include <math.h>
#include <stdbool.h>

#include "raylib.h"
#include "raymath.h"

#include "petelib.h"

#include "dustbowl_graphics.h"

/* ========================================================================== */
/* Configuration: window                                                      */
/* ========================================================================== */

#define GAME_TITLE_TEXT              "DUSTBOWL OUTLAW"

/* ========================================================================== */
/* Configuration: generic math helpers                                        */
/* ========================================================================== */

#define BORDER_SIDES_PER_AXIS        2.0f
#define SECONDS_PER_MINUTE           60
#define BLINK_PHASE_COUNT            2

/* ========================================================================== */
/* Configuration: world                                                       */
/* ========================================================================== */

#define FENCE_POST_SPACING           64.0f
#define FENCE_POST_WIDTH             10
#define FENCE_POST_HEIGHT            30
#define FENCE_RAIL_THICKNESS         5.0f

/* Ground decoration: every tile gets a hash used to pick shade and details.  */
#define TILE_HASH_PRIME_X            73856093u
#define TILE_HASH_PRIME_Y            19349663u
#define TILE_HASH_MIX_MULTIPLIER     0x45d9f3bu
#define TILE_HASH_SHIFT              15
#define TILE_SHADE_VARIANT_COUNT     3u
#define TILE_DETAIL_SHIFT            8
#define TILE_DETAIL_MODULO           7u
#define TILE_DETAIL_PEBBLE_VALUE     0u
#define TILE_DETAIL_GRASS_VALUE      1u
#define TILE_DETAIL_POSITION_SHIFT   4
#define PEBBLE_RADIUS                3.0f
#define PEBBLE_SECOND_OFFSET         6.0f
#define GRASS_TUFT_BLADE_COUNT       3
#define GRASS_TUFT_BLADE_SPACING     4.0f
#define GRASS_TUFT_BLADE_HEIGHT      9.0f
#define GRASS_TUFT_BLADE_THICKNESS   1.5f

/* ========================================================================== */
/* Configuration: colors (western palette)                                    */
/* ========================================================================== */

#define COLOR_OUTSIDE_WORLD          CLITERAL(Color){  84,  52,  28, 255 }
#define COLOR_SAND_LIGHT             CLITERAL(Color){ 226, 196, 141, 255 }
#define COLOR_SAND_MEDIUM            CLITERAL(Color){ 218, 186, 131, 255 }
#define COLOR_SAND_DARK              CLITERAL(Color){ 208, 174, 118, 255 }
#define COLOR_PEBBLE                 CLITERAL(Color){ 160, 134,  96, 255 }
#define COLOR_GRASS_TUFT             CLITERAL(Color){ 150, 140,  70, 255 }
#define COLOR_SHADOW                 CLITERAL(Color){   0,   0,   0,  70 }
#define COLOR_FENCE_WOOD             CLITERAL(Color){ 126,  86,  48, 255 }
#define COLOR_FENCE_WOOD_DARK        CLITERAL(Color){  84,  54,  28, 255 }
#define COLOR_CACTUS                 CLITERAL(Color){  86, 140,  70, 255 }
#define COLOR_CACTUS_DARK            CLITERAL(Color){  54,  98,  48, 255 }
#define COLOR_CACTUS_SPINE           CLITERAL(Color){ 240, 232, 190, 255 }
#define COLOR_CACTUS_FLOWER          CLITERAL(Color){ 230,  90, 140, 255 }
#define COLOR_ROCK                   CLITERAL(Color){ 156, 146, 134, 255 }
#define COLOR_ROCK_DARK              CLITERAL(Color){ 110, 102,  92, 255 }
#define COLOR_BARREL                 CLITERAL(Color){ 136,  88,  46, 255 }
#define COLOR_BARREL_LID             CLITERAL(Color){ 160, 110,  62, 255 }
#define COLOR_BARREL_BAND            CLITERAL(Color){  62,  62,  66, 255 }
#define COLOR_PLAYER_SHIRT           CLITERAL(Color){  62,  96, 146, 255 }
#define COLOR_PLAYER_VEST            CLITERAL(Color){ 112,  72,  42, 255 }
#define COLOR_PLAYER_BOOTS           CLITERAL(Color){  72,  44,  26, 255 }
#define COLOR_PLAYER_HAT             CLITERAL(Color){ 176, 124,  66, 255 }
#define COLOR_PLAYER_HAT_CROWN       CLITERAL(Color){ 150, 102,  52, 255 }
#define COLOR_PLAYER_HAT_BAND        CLITERAL(Color){  92,  40,  30, 255 }
#define COLOR_SKIN                   CLITERAL(Color){ 236, 190, 150, 255 }
#define COLOR_BANDANA_RED            CLITERAL(Color){ 192,  42,  38, 255 }
#define COLOR_GUN_WOOD               CLITERAL(Color){ 124,  78,  38, 255 }
#define COLOR_GUN_METAL              CLITERAL(Color){  52,  52,  58, 255 }
#define COLOR_BANDIT_COAT            CLITERAL(Color){  58,  52,  58, 255 }
#define COLOR_BANDIT_HAT             CLITERAL(Color){  34,  30,  30, 255 }
#define COLOR_BANDIT_HAT_BAND        CLITERAL(Color){ 150,  40,  34, 255 }
#define COLOR_SNAKE_BODY             CLITERAL(Color){ 108, 126,  58, 255 }
#define COLOR_SNAKE_PATTERN          CLITERAL(Color){ 164, 140,  64, 255 }
#define COLOR_SNAKE_RATTLE           CLITERAL(Color){ 220, 200, 150, 255 }
#define COLOR_SNAKE_EYE              CLITERAL(Color){ 232,  44,  32, 255 }
#define COLOR_WHISKEY_GLASS          CLITERAL(Color){ 196, 122,  34, 255 }
#define COLOR_WHISKEY_LABEL          CLITERAL(Color){ 240, 224, 180, 255 }
#define COLOR_WHISKEY_CORK           CLITERAL(Color){ 150, 110,  70, 255 }
#define COLOR_PICKUP_GLOW            CLITERAL(Color){ 255, 220, 120,  70 }
#define COLOR_PISTOL_STEEL           CLITERAL(Color){ 120, 120, 130, 255 }
#define COLOR_HUD_BULLET_LEAD        CLITERAL(Color){ 150, 150, 160, 255 }
#define COLOR_PLAYER_PELLET          CLITERAL(Color){ 255, 232, 150, 255 }
#define COLOR_ENEMY_BULLET           CLITERAL(Color){ 236,  74,  52, 255 }
#define COLOR_MUZZLE_FLASH_OUTER     CLITERAL(Color){ 255, 170,  60, 255 }
#define COLOR_MUZZLE_FLASH_INNER     CLITERAL(Color){ 255, 244, 190, 255 }
#define COLOR_HIT_FLASH              CLITERAL(Color){ 255, 255, 255, 255 }
#define COLOR_SUN_TINT               CLITERAL(Color){ 255, 170,  80,  22 }
#define COLOR_VIGNETTE               CLITERAL(Color){  40,  18,   6, 150 }
#define COLOR_VIGNETTE_CLEAR         CLITERAL(Color){  40,  18,   6,   0 }
#define COLOR_HUD_PANEL              CLITERAL(Color){  30,  20,  14, 230 }
#define COLOR_HUD_BORDER             CLITERAL(Color){ 132,  88,  44, 255 }
#define COLOR_HUD_HEALTH_FILL        CLITERAL(Color){ 200,  52,  44, 255 }
#define COLOR_HUD_TEXT               CLITERAL(Color){ 250, 235, 200, 255 }
#define COLOR_HUD_TEXT_SHADOW        CLITERAL(Color){  30,  18,  10, 255 }
#define COLOR_HUD_SHELL_BODY         CLITERAL(Color){ 196,  56,  44, 255 }
#define COLOR_HUD_SHELL_EMPTY        CLITERAL(Color){  90,  70,  56, 255 }
#define COLOR_HUD_RELOAD_FILL        CLITERAL(Color){ 232, 190,  80, 255 }
#define COLOR_CROSSHAIR              CLITERAL(Color){ 255, 244, 214, 255 }
#define COLOR_CROSSHAIR_RELOADING    CLITERAL(Color){ 160, 140, 120, 255 }
#define COLOR_OVERLAY_DIM            CLITERAL(Color){   0,   0,   0, 150 }

/* ========================================================================== */
/* Configuration: player                                                      */
/* ========================================================================== */

#define PLAYER_BLINK_FREQUENCY       24.0f

/* Player drawing metrics. */
#define PLAYER_SHADOW_OFFSET_Y       11.0f
#define PLAYER_SHADOW_RADIUS_X       16.0f
#define PLAYER_SHADOW_RADIUS_Y       7.0f
#define PLAYER_FOOT_SPREAD           7.0f
#define PLAYER_FOOT_BASE_OFFSET_Y    13.0f
#define PLAYER_FOOT_SWING            4.0f
#define PLAYER_FOOT_RADIUS           5.0f
#define PLAYER_VEST_RADIUS_FACTOR    0.7f

/* Hat / face metrics are shared by the player and the bandits. */
#define FACE_OFFSET_Y                (-3.0f)
#define FACE_RADIUS                  9.0f
#define BANDANA_START_ANGLE_DEGREES  10.0f
#define BANDANA_END_ANGLE_DEGREES    170.0f
#define BANDANA_SEGMENT_COUNT        12
#define HAT_BRIM_OFFSET_Y            (-7.0f)
#define HAT_BRIM_RADIUS_X            18.0f
#define HAT_BRIM_RADIUS_Y            12.0f
#define HAT_CROWN_OFFSET_Y           (-10.0f)
#define HAT_CROWN_RADIUS             8.0f
#define HAT_BAND_INNER_RADIUS        6.0f
#define HAT_BAND_OUTER_RADIUS        8.5f
#define HAT_BAND_SEGMENT_COUNT       16

/* ========================================================================== */
/* Configuration: shotgun                                                     */
/* ========================================================================== */

/* Shotgun drawing metrics. */
#define GUN_STOCK_THICKNESS          9.0f
#define GUN_BARREL_THICKNESS         6.0f
#define GUN_REAR_HAND_DISTANCE       14.0f
#define GUN_FRONT_HAND_DISTANCE      32.0f
#define GUN_HAND_RADIUS              4.5f
#define MUZZLE_FLASH_OUTER_RADIUS    16.0f
#define MUZZLE_FLASH_INNER_RADIUS    8.0f

/* ========================================================================== */
/* Configuration: old frontier pistol                                         */
/* ========================================================================== */

/* Pistol visuals (shared by the in-hand gun and the ground pickup). */
#define PISTOL_GRIP_LENGTH           8.0f
#define PISTOL_GRIP_THICKNESS        6.0f
#define PISTOL_GRIP_ANGLE_DEGREES    110.0f  /* grip angle relative to barrel  */
#define PISTOL_CYLINDER_RADIUS       4.0f
#define PISTOL_BARREL_THICKNESS      3.5f
#define PISTOL_HAND_DISTANCE         10.0f
#define PISTOL_PICKUP_ANGLE_DEGREES  (-20.0f)

/* ========================================================================== */
/* Configuration: enemies                                                     */
/* ========================================================================== */

/* Bandit: ranged outlaw that keeps its distance and shoots. */
#define BANDIT_GUN_START_OFFSET      8.0f
#define BANDIT_GUN_THICKNESS         5.0f

/* Rattlesnake: fast melee enemy. */
#define SNAKE_SEGMENT_COUNT          5
#define SNAKE_SEGMENT_SPACING        8.0f
#define SNAKE_WAVE_PHASE_STEP        0.9f
#define SNAKE_WAVE_AMPLITUDE         4.0f
#define SNAKE_SEGMENT_TAPER          0.12f
#define SNAKE_EYE_SPREAD             4.0f
#define SNAKE_EYE_FORWARD_OFFSET     4.0f
#define SNAKE_EYE_RADIUS             1.8f
#define SNAKE_RATTLE_RADIUS          3.0f

/* ========================================================================== */
/* Configuration: pickups                                                     */
/* ========================================================================== */

#define PICKUP_BOB_AMPLITUDE         3.0f
#define PICKUP_GLOW_RADIUS           20.0f
#define PICKUP_BODY_WIDTH            12.0f
#define PICKUP_BODY_HEIGHT           16.0f
#define PICKUP_NECK_WIDTH            5.0f
#define PICKUP_NECK_HEIGHT           7.0f
#define PICKUP_LABEL_WIDTH           8.0f
#define PICKUP_LABEL_HEIGHT          6.0f
#define PICKUP_ROUNDNESS             0.4f
#define PICKUP_ROUNDED_SEGMENTS      6

/* ========================================================================== */
/* Configuration: props (obstacles scattered across the plains)               */
/* ========================================================================== */

#define PROP_SHADOW_OFFSET_Y         9.0f
#define CACTUS_ARM_COUNT             2
#define CACTUS_ARM_RADIUS_FACTOR     0.55f
#define CACTUS_ARM_DISTANCE_FACTOR   0.95f
#define CACTUS_INNER_RADIUS_FACTOR   0.8f
#define CACTUS_SPINE_COUNT           8
#define CACTUS_SPINE_RADIUS          1.4f
#define CACTUS_FLOWER_RADIUS         3.5f
#define ROCK_HIGHLIGHT_FACTOR        0.7f
#define ROCK_HIGHLIGHT_OFFSET        0.18f
#define BARREL_LID_RADIUS_FACTOR     0.78f
#define BARREL_BAND_INNER_FACTOR     0.62f
#define BARREL_BAND_OUTER_FACTOR     0.74f
#define BARREL_BAND_SEGMENT_COUNT    20

/* ========================================================================== */
/* Configuration: HUD                                                         */
/* ========================================================================== */

#define HUD_MARGIN                   20
#define HUD_FONT_SIZE                20
#define HUD_SMALL_FONT_SIZE          16
#define HUD_TITLE_FONT_SIZE          72
#define HUD_SUBTITLE_FONT_SIZE       26
#define HUD_TEXT_SHADOW_OFFSET       2
#define HUD_ROW_SPACING              12
#define HEALTH_BAR_WIDTH             320
#define HEALTH_BAR_HEIGHT            30
#define HEALTH_BAR_BORDER            3
#define RELOAD_BAR_HEIGHT            10
#define RELOAD_BLINK_FREQUENCY       4.0f
#define CROSSHAIR_RADIUS             12.0f
#define CROSSHAIR_TICK_LENGTH        7.0f
#define CROSSHAIR_DOT_RADIUS         2.0f
#define CROSSHAIR_LINE_THICKNESS     2.0f
#define VIGNETTE_SIZE                170
#define TITLE_LINE_SPACING           38
#define TITLE_Y                      150
#define TITLE_SUBTITLE_Y             240
#define TITLE_CONTROLS_Y             330
#define GAME_OVER_TITLE_Y            210
#define GAME_OVER_STATS_Y            330
#define GAME_OVER_PROMPT_Y           450
#define HUD_RIGHT_TEXT_ROWS_Y        HUD_MARGIN

/* ========================================================================== */
/* Drawing: helpers                                                           */
/* ========================================================================== */

/* HUD text helpers: petelib's shadowed text in this game's shadow style, so
 * it stays readable on the sand. */
static void draw_text_shadowed(const char *const text, const int x, const int y,
                               const int font_size, const Color color)
{
    pl_draw_text_shadowed(text, x, y, font_size, color,
                          HUD_TEXT_SHADOW_OFFSET, COLOR_HUD_TEXT_SHADOW);
}

static void draw_text_centered(const char *const text, const int center_x,
                               const int y, const int font_size,
                               const Color color)
{
    pl_draw_text_centered(text, center_x, y, font_size, color,
                          HUD_TEXT_SHADOW_OFFSET, COLOR_HUD_TEXT_SHADOW);
}

static void draw_text_right_aligned(const char *const text, const int right_x,
                                    const int y, const int font_size,
                                    const Color color)
{
    pl_draw_text_right_aligned(text, right_x, y, font_size, color,
                               HUD_TEXT_SHADOW_OFFSET, COLOR_HUD_TEXT_SHADOW);
}

/* Soft ellipse shadow drawn under characters and props. */
static void draw_ground_shadow(const Vector2 position, const float offset_y,
                               const float radius_x, const float radius_y)
{
    DrawEllipse((int)position.x, (int)(position.y + offset_y), radius_x,
                radius_y, COLOR_SHADOW);
}

/* ========================================================================== */
/* Drawing: world                                                             */
/* ========================================================================== */

/* Cheap deterministic hash so each tile always looks the same. */
static unsigned int hash_tile_coordinates(const int tile_x, const int tile_y)
{
    unsigned int hash = ((unsigned int)tile_x * TILE_HASH_PRIME_X) ^
                        ((unsigned int)tile_y * TILE_HASH_PRIME_Y);
    hash ^= hash >> TILE_HASH_SHIFT;
    hash *= TILE_HASH_MIX_MULTIPLIER;
    hash ^= hash >> TILE_HASH_SHIFT;
    return hash;
}

/* Draws the desert floor: only the tiles visible in the camera are drawn. */
static void draw_ground(const Camera2D *const camera)
{
    const Vector2 view_top_left =
        GetScreenToWorld2D((Vector2){ 0.0f, 0.0f }, *camera);
    const Vector2 view_bottom_right = GetScreenToWorld2D(
        (Vector2){ (float)SCREEN_WIDTH, (float)SCREEN_HEIGHT }, *camera);

    const int first_tile_x =
        (int)fmaxf(0.0f, floorf(view_top_left.x / (float)TILE_SIZE));
    const int first_tile_y =
        (int)fmaxf(0.0f, floorf(view_top_left.y / (float)TILE_SIZE));
    const int last_tile_x =
        (int)fminf((float)(WORLD_WIDTH_TILES - 1),
                   floorf(view_bottom_right.x / (float)TILE_SIZE));
    const int last_tile_y =
        (int)fminf((float)(WORLD_HEIGHT_TILES - 1),
                   floorf(view_bottom_right.y / (float)TILE_SIZE));

    for (int tile_y = first_tile_y; tile_y <= last_tile_y; ++tile_y)
    {
        for (int tile_x = first_tile_x; tile_x <= last_tile_x; ++tile_x)
        {
            const unsigned int hash = hash_tile_coordinates(tile_x, tile_y);
            const int pixel_x = tile_x * TILE_SIZE;
            const int pixel_y = tile_y * TILE_SIZE;

            /* Pick one of three sand shades for a subtle patchwork look. */
            Color tile_color = COLOR_SAND_LIGHT;
            const unsigned int shade = hash % TILE_SHADE_VARIANT_COUNT;
            if (shade == 1u)
            {
                tile_color = COLOR_SAND_MEDIUM;
            }
            else if (shade == 2u)
            {
                tile_color = COLOR_SAND_DARK;
            }
            DrawRectangle(pixel_x, pixel_y, TILE_SIZE, TILE_SIZE, tile_color);

            /* Optional detail: pebbles or a dry grass tuft. */
            const unsigned int detail =
                (hash >> TILE_DETAIL_SHIFT) % TILE_DETAIL_MODULO;
            const float detail_x =
                (float)pixel_x +
                (float)((hash >> TILE_DETAIL_POSITION_SHIFT) % TILE_SIZE);
            const float detail_y =
                (float)pixel_y +
                (float)((hash >> (TILE_DETAIL_POSITION_SHIFT + 6)) % TILE_SIZE);

            if (detail == TILE_DETAIL_PEBBLE_VALUE)
            {
                DrawCircleV((Vector2){ detail_x, detail_y }, PEBBLE_RADIUS,
                            COLOR_PEBBLE);
                DrawCircleV((Vector2){ detail_x + PEBBLE_SECOND_OFFSET,
                                       detail_y + PEBBLE_SECOND_OFFSET * HALF },
                            PEBBLE_RADIUS * HALF, COLOR_PEBBLE);
            }
            else if (detail == TILE_DETAIL_GRASS_VALUE)
            {
                for (int blade = 0; blade < GRASS_TUFT_BLADE_COUNT; ++blade)
                {
                    const float blade_x =
                        detail_x + (float)blade * GRASS_TUFT_BLADE_SPACING;
                    const float lean = (float)(blade - 1);
                    DrawLineEx((Vector2){ blade_x, detail_y },
                               (Vector2){ blade_x + lean,
                                          detail_y - GRASS_TUFT_BLADE_HEIGHT },
                               GRASS_TUFT_BLADE_THICKNESS, COLOR_GRASS_TUFT);
                }
            }
        }
    }
}

/* Wooden fence around the arena and a dark strip behind it. */
static void draw_world_fence(void)
{
    /* Dark strip along the four world edges (unplayable area). */
    DrawRectangle(0, 0, (int)WORLD_WIDTH_PIXELS, (int)WORLD_BORDER_THICKNESS,
                  COLOR_OUTSIDE_WORLD);
    DrawRectangle(0, (int)(WORLD_HEIGHT_PIXELS - WORLD_BORDER_THICKNESS),
                  (int)WORLD_WIDTH_PIXELS, (int)WORLD_BORDER_THICKNESS,
                  COLOR_OUTSIDE_WORLD);
    DrawRectangle(0, 0, (int)WORLD_BORDER_THICKNESS, (int)WORLD_HEIGHT_PIXELS,
                  COLOR_OUTSIDE_WORLD);
    DrawRectangle((int)(WORLD_WIDTH_PIXELS - WORLD_BORDER_THICKNESS), 0,
                  (int)WORLD_BORDER_THICKNESS, (int)WORLD_HEIGHT_PIXELS,
                  COLOR_OUTSIDE_WORLD);

    /* Horizontal and vertical rails along the playable boundary. */
    const Rectangle rail_rectangle = {
        WORLD_BORDER_THICKNESS, WORLD_BORDER_THICKNESS,
        WORLD_WIDTH_PIXELS - WORLD_BORDER_THICKNESS * BORDER_SIDES_PER_AXIS,
        WORLD_HEIGHT_PIXELS - WORLD_BORDER_THICKNESS * BORDER_SIDES_PER_AXIS
    };
    DrawRectangleLinesEx(rail_rectangle, FENCE_RAIL_THICKNESS,
                         COLOR_FENCE_WOOD_DARK);

    /* Posts every FENCE_POST_SPACING pixels along all four sides. */
    const float left = rail_rectangle.x;
    const float top = rail_rectangle.y;
    const float right = rail_rectangle.x + rail_rectangle.width;
    const float bottom = rail_rectangle.y + rail_rectangle.height;

    for (float x = left; x <= right; x += FENCE_POST_SPACING)
    {
        DrawRectangle((int)x - FENCE_POST_WIDTH / 2,
                      (int)top - FENCE_POST_HEIGHT / 2, FENCE_POST_WIDTH,
                      FENCE_POST_HEIGHT, COLOR_FENCE_WOOD);
        DrawRectangle((int)x - FENCE_POST_WIDTH / 2,
                      (int)bottom - FENCE_POST_HEIGHT / 2, FENCE_POST_WIDTH,
                      FENCE_POST_HEIGHT, COLOR_FENCE_WOOD);
    }
    for (float y = top; y <= bottom; y += FENCE_POST_SPACING)
    {
        DrawRectangle((int)left - FENCE_POST_WIDTH / 2,
                      (int)y - FENCE_POST_HEIGHT / 2, FENCE_POST_WIDTH,
                      FENCE_POST_HEIGHT, COLOR_FENCE_WOOD);
        DrawRectangle((int)right - FENCE_POST_WIDTH / 2,
                      (int)y - FENCE_POST_HEIGHT / 2, FENCE_POST_WIDTH,
                      FENCE_POST_HEIGHT, COLOR_FENCE_WOOD);
    }
}

static void draw_cactus(const prop_t *const prop)
{
    const Vector2 center = prop->position;
    const float radius = prop->radius;

    /* Two arms poking out to the sides. */
    for (int arm_index = 0; arm_index < CACTUS_ARM_COUNT; ++arm_index)
    {
        const float side = (arm_index == 0) ? -1.0f : 1.0f;
        const Vector2 arm_center = {
            center.x + side * radius * CACTUS_ARM_DISTANCE_FACTOR, center.y
        };
        DrawCircleV(arm_center, radius * CACTUS_ARM_RADIUS_FACTOR,
                    COLOR_CACTUS_DARK);
        DrawCircleV(arm_center,
                    radius * CACTUS_ARM_RADIUS_FACTOR * CACTUS_INNER_RADIUS_FACTOR,
                    COLOR_CACTUS);
    }

    /* Main body: dark outline plus lighter fill. */
    DrawCircleV(center, radius, COLOR_CACTUS_DARK);
    DrawCircleV(center, radius * CACTUS_INNER_RADIUS_FACTOR, COLOR_CACTUS);

    /* Spines evenly spread around the body. */
    for (int spine_index = 0; spine_index < CACTUS_SPINE_COUNT; ++spine_index)
    {
        const float angle = FULL_CIRCLE_RADIANS * (float)spine_index /
                            (float)CACTUS_SPINE_COUNT;
        const Vector2 spine_position = Vector2Add(
            center, Vector2Scale(pl_vector2_from_angle(angle),
                                 radius * CACTUS_INNER_RADIUS_FACTOR * HALF));
        DrawCircleV(spine_position, CACTUS_SPINE_RADIUS, COLOR_CACTUS_SPINE);
    }

    /* A pink flower on top for color. */
    DrawCircleV(center, CACTUS_FLOWER_RADIUS, COLOR_CACTUS_FLOWER);
}

static void draw_rock(const prop_t *const prop)
{
    DrawCircleV(prop->position, prop->radius, COLOR_ROCK_DARK);
    const Vector2 highlight_center = {
        prop->position.x - prop->radius * ROCK_HIGHLIGHT_OFFSET,
        prop->position.y - prop->radius * ROCK_HIGHLIGHT_OFFSET
    };
    DrawCircleV(highlight_center, prop->radius * ROCK_HIGHLIGHT_FACTOR,
                COLOR_ROCK);
}

static void draw_barrel(const prop_t *const prop)
{
    DrawCircleV(prop->position, prop->radius, COLOR_BARREL);
    DrawRing(prop->position, prop->radius * BARREL_BAND_INNER_FACTOR,
             prop->radius * BARREL_BAND_OUTER_FACTOR, 0.0f, 360.0f,
             BARREL_BAND_SEGMENT_COUNT, COLOR_BARREL_BAND);
    DrawCircleV(prop->position, prop->radius * BARREL_LID_RADIUS_FACTOR * HALF,
                COLOR_BARREL_LID);
}

static void draw_props(const game_t *const game)
{
    for (int index = 0; index < game->prop_count; ++index)
    {
        const prop_t *const prop = &game->props[index];
        draw_ground_shadow(prop->position, PROP_SHADOW_OFFSET_Y,
                           prop->radius, prop->radius * HALF);
        switch (prop->type)
        {
            case PROP_TYPE_CACTUS: draw_cactus(prop); break;
            case PROP_TYPE_ROCK:   draw_rock(prop);   break;
            case PROP_TYPE_BARREL: draw_barrel(prop); break;
            default:                                  break;
        }
    }
}

/* Old frontier pistol: angled wooden grip, steel cylinder, long barrel.
 * `cylinder_position` is where the barrel starts; it points along the angle. */
static void draw_pistol_shape(const Vector2 cylinder_position,
                              const float angle_degrees)
{
    DrawRectanglePro(
        (Rectangle){ cylinder_position.x, cylinder_position.y,
                     PISTOL_GRIP_LENGTH, PISTOL_GRIP_THICKNESS },
        (Vector2){ 0.0f, PISTOL_GRIP_THICKNESS * HALF },
        angle_degrees + PISTOL_GRIP_ANGLE_DEGREES, COLOR_GUN_WOOD);
    DrawRectanglePro(
        (Rectangle){ cylinder_position.x, cylinder_position.y,
                     PISTOL_BARREL_LENGTH, PISTOL_BARREL_THICKNESS },
        (Vector2){ 0.0f, PISTOL_BARREL_THICKNESS * HALF }, angle_degrees,
        COLOR_GUN_METAL);
    DrawCircleV(cylinder_position, PISTOL_CYLINDER_RADIUS, COLOR_PISTOL_STEEL);
}

static void draw_whiskey_pickup(const Vector2 center)
{
    const Rectangle body = {
            center.x - PICKUP_BODY_WIDTH * HALF,
            center.y - PICKUP_BODY_HEIGHT * HALF + PICKUP_NECK_HEIGHT * HALF,
            PICKUP_BODY_WIDTH, PICKUP_BODY_HEIGHT
        };
        DrawRectangleRounded(body, PICKUP_ROUNDNESS, PICKUP_ROUNDED_SEGMENTS,
                             COLOR_WHISKEY_GLASS);
        DrawRectangleV(
            (Vector2){ center.x - PICKUP_NECK_WIDTH * HALF,
                       body.y - PICKUP_NECK_HEIGHT },
            (Vector2){ PICKUP_NECK_WIDTH, PICKUP_NECK_HEIGHT },
            COLOR_WHISKEY_GLASS);
        DrawRectangleV(
            (Vector2){ center.x - PICKUP_NECK_WIDTH * HALF,
                       body.y - PICKUP_NECK_HEIGHT },
            (Vector2){ PICKUP_NECK_WIDTH, PICKUP_NECK_HEIGHT * HALF },
            COLOR_WHISKEY_CORK);
        DrawRectangleV(
            (Vector2){ center.x - PICKUP_LABEL_WIDTH * HALF,
                       body.y + PICKUP_BODY_HEIGHT * HALF -
                           PICKUP_LABEL_HEIGHT * HALF },
            (Vector2){ PICKUP_LABEL_WIDTH, PICKUP_LABEL_HEIGHT },
            COLOR_WHISKEY_LABEL);
}

/* Pistol lying on the ground, centered on `center`. */
static void draw_pistol_pickup(const Vector2 center)
{
    const Vector2 barrel_direction =
        pl_vector2_from_angle(PISTOL_PICKUP_ANGLE_DEGREES * DEG2RAD);
    const Vector2 cylinder_position = Vector2Subtract(
        center, Vector2Scale(barrel_direction, PISTOL_BARREL_LENGTH * HALF));
    draw_pistol_shape(cylinder_position, PISTOL_PICKUP_ANGLE_DEGREES);
}

/* Pickups glow softly and bob up and down so they stand out on the sand. */
static void draw_pickups(const game_t *const game)
{
    for (int index = 0; index < MAX_PICKUPS; ++index)
    {
        const pickup_t *const pickup = &game->pickups[index];
        if (!pickup->is_active)
        {
            continue;
        }

        const float bob = sinf(pickup->bob_time_seconds) * PICKUP_BOB_AMPLITUDE;
        const Vector2 center = { pickup->position.x, pickup->position.y + bob };

        draw_ground_shadow(pickup->position, PICKUP_RADIUS, PICKUP_RADIUS,
                           PICKUP_RADIUS * HALF);
        DrawCircleV(center, PICKUP_GLOW_RADIUS, COLOR_PICKUP_GLOW);

        if (pickup->type == PICKUP_TYPE_PISTOL)
        {
            draw_pistol_pickup(center);
        }
        else
        {
            draw_whiskey_pickup(center);
        }
    }
}

/* ========================================================================== */
/* Drawing: characters                                                        */
/* ========================================================================== */

/* Draws a cowboy style hat (brim, crown, band) centered on `center`. */
static void draw_hat(const Vector2 center, const Color brim_color,
                     const Color crown_color, const Color band_color)
{
    DrawEllipse((int)center.x, (int)(center.y + HAT_BRIM_OFFSET_Y),
                HAT_BRIM_RADIUS_X, HAT_BRIM_RADIUS_Y, brim_color);
    const Vector2 crown_center = { center.x, center.y + HAT_CROWN_OFFSET_Y };
    DrawCircleV(crown_center, HAT_CROWN_RADIUS, crown_color);
    DrawRing(crown_center, HAT_BAND_INNER_RADIUS, HAT_BAND_OUTER_RADIUS, 0.0f,
             360.0f, HAT_BAND_SEGMENT_COUNT, band_color);
}

/* Draws the face with a red bandana covering the lower half. */
static void draw_face_with_bandana(const Vector2 center)
{
    const Vector2 face_center = { center.x, center.y + FACE_OFFSET_Y };
    DrawCircleV(face_center, FACE_RADIUS, COLOR_SKIN);
    DrawCircleSector(face_center, FACE_RADIUS, BANDANA_START_ANGLE_DEGREES,
                     BANDANA_END_ANGLE_DEGREES, BANDANA_SEGMENT_COUNT,
                     COLOR_BANDANA_RED);
}

static void draw_player(const player_t *const player)
{
    /* Blink while invulnerable so hits are easy to read. */
    const bool is_blink_hidden =
        player->invulnerable_remaining_seconds > 0.0f &&
        ((int)(player->invulnerable_remaining_seconds *
               PLAYER_BLINK_FREQUENCY) % BLINK_PHASE_COUNT) == 0;
    if (is_blink_hidden)
    {
        return;
    }

    const Vector2 position = player->position;
    const Vector2 aim_direction =
        pl_vector2_from_angle(player->aim_angle_radians);

    draw_ground_shadow(position, PLAYER_SHADOW_OFFSET_Y, PLAYER_SHADOW_RADIUS_X,
                       PLAYER_SHADOW_RADIUS_Y);

    /* Boots swing back and forth while walking. */
    const float foot_swing =
        sinf(player->walk_cycle_radians) * PLAYER_FOOT_SWING;
    DrawCircleV((Vector2){ position.x - PLAYER_FOOT_SPREAD,
                           position.y + PLAYER_FOOT_BASE_OFFSET_Y + foot_swing },
                PLAYER_FOOT_RADIUS, COLOR_PLAYER_BOOTS);
    DrawCircleV((Vector2){ position.x + PLAYER_FOOT_SPREAD,
                           position.y + PLAYER_FOOT_BASE_OFFSET_Y - foot_swing },
                PLAYER_FOOT_RADIUS, COLOR_PLAYER_BOOTS);

    /* Blue shirt body with a brown leather vest on top. */
    DrawCircleV(position, PLAYER_RADIUS, COLOR_PLAYER_SHIRT);
    DrawCircleV(position, PLAYER_RADIUS * PLAYER_VEST_RADIUS_FACTOR,
                COLOR_PLAYER_VEST);

    const float rotation_degrees = player->aim_angle_radians * RAD2DEG;
    const float gun_start_distance =
        get_equipped_weapon(player)->gun_start_offset -
        player->gun_recoil_offset_pixels;
    const Vector2 gun_start = Vector2Add(
        position, Vector2Scale(aim_direction, gun_start_distance));

    if (player->equipped_weapon == WEAPON_TYPE_PISTOL)
    {
        /* Pistol held out in one hand. */
        draw_pistol_shape(gun_start, rotation_degrees);
        DrawCircleV(Vector2Add(position, Vector2Scale(aim_direction,
                                                      PISTOL_HAND_DISTANCE)),
                    GUN_HAND_RADIUS, COLOR_SKIN);
    }
    else
    {
        /* Shotgun: wooden stock at the back, metal barrel at the front. */
        const Vector2 barrel_start = Vector2Add(
            gun_start, Vector2Scale(aim_direction, GUN_STOCK_LENGTH));

        DrawRectanglePro(
            (Rectangle){ gun_start.x, gun_start.y, GUN_STOCK_LENGTH,
                         GUN_STOCK_THICKNESS },
            (Vector2){ 0.0f, GUN_STOCK_THICKNESS * HALF }, rotation_degrees,
            COLOR_GUN_WOOD);
        DrawRectanglePro(
            (Rectangle){ barrel_start.x, barrel_start.y, GUN_BARREL_LENGTH,
                         GUN_BARREL_THICKNESS },
            (Vector2){ 0.0f, GUN_BARREL_THICKNESS * HALF }, rotation_degrees,
            COLOR_GUN_METAL);

        /* Two hands gripping the shotgun. */
        DrawCircleV(Vector2Add(position, Vector2Scale(aim_direction,
                                                      GUN_REAR_HAND_DISTANCE)),
                    GUN_HAND_RADIUS, COLOR_SKIN);
        DrawCircleV(Vector2Add(position, Vector2Scale(aim_direction,
                                                      GUN_FRONT_HAND_DISTANCE)),
                    GUN_HAND_RADIUS, COLOR_SKIN);
    }

    /* Head on top of everything else. */
    draw_face_with_bandana(position);
    draw_hat(position, COLOR_PLAYER_HAT, COLOR_PLAYER_HAT_CROWN,
             COLOR_PLAYER_HAT_BAND);

    /* Muzzle flash right after firing. */
    if (player->muzzle_flash_remaining_seconds > 0.0f)
    {
        const Vector2 muzzle = get_player_muzzle_position(player);
        DrawCircleV(muzzle, MUZZLE_FLASH_OUTER_RADIUS,
                    COLOR_MUZZLE_FLASH_OUTER);
        DrawCircleV(muzzle, MUZZLE_FLASH_INNER_RADIUS,
                    COLOR_MUZZLE_FLASH_INNER);
    }
}

static void draw_bandit(const enemy_t *const enemy)
{
    const Vector2 position = enemy->position;
    const Vector2 facing_direction =
        pl_vector2_from_angle(enemy->facing_angle_radians);
    const bool is_flashing = enemy->hit_flash_remaining_seconds > 0.0f;

    draw_ground_shadow(position, PLAYER_SHADOW_OFFSET_Y, PLAYER_SHADOW_RADIUS_X,
                       PLAYER_SHADOW_RADIUS_Y);

    /* Dark duster coat, or pure white for a frame when hit. */
    DrawCircleV(position, BANDIT_RADIUS,
                is_flashing ? COLOR_HIT_FLASH : COLOR_BANDIT_COAT);

    /* Pistol pointing at the player. */
    const Vector2 gun_start = Vector2Add(
        position, Vector2Scale(facing_direction, BANDIT_GUN_START_OFFSET));
    DrawRectanglePro(
        (Rectangle){ gun_start.x, gun_start.y, BANDIT_GUN_LENGTH,
                     BANDIT_GUN_THICKNESS },
        (Vector2){ 0.0f, BANDIT_GUN_THICKNESS * HALF },
        enemy->facing_angle_radians * RAD2DEG, COLOR_GUN_METAL);

    draw_face_with_bandana(position);
    draw_hat(position, COLOR_BANDIT_HAT, COLOR_BANDIT_HAT, COLOR_BANDIT_HAT_BAND);
}

static void draw_snake(const enemy_t *const enemy)
{
    const bool is_flashing = enemy->hit_flash_remaining_seconds > 0.0f;
    const Vector2 forward = pl_vector2_from_angle(enemy->facing_angle_radians);
    const Vector2 side = pl_vector2_perpendicular(forward);

    draw_ground_shadow(enemy->position, SNAKE_RADIUS, SNAKE_RADIUS,
                       SNAKE_RADIUS * HALF);

    /* Draw from the tail up to the head so the head ends up on top. */
    for (int segment = SNAKE_SEGMENT_COUNT - 1; segment >= 0; --segment)
    {
        const float segment_distance = (float)segment;
        const float wave =
            sinf(enemy->animation_time_seconds * SNAKE_WIGGLE_FREQUENCY -
                 segment_distance * SNAKE_WAVE_PHASE_STEP) *
            SNAKE_WAVE_AMPLITUDE * segment_distance;
        const Vector2 segment_position = Vector2Add(
            Vector2Subtract(enemy->position,
                            Vector2Scale(forward, segment_distance *
                                                      SNAKE_SEGMENT_SPACING)),
            Vector2Scale(side, wave));
        const float segment_radius =
            SNAKE_RADIUS * (1.0f - segment_distance * SNAKE_SEGMENT_TAPER);
        const Color base_color =
            (segment % 2 == 0) ? COLOR_SNAKE_BODY : COLOR_SNAKE_PATTERN;

        DrawCircleV(segment_position, segment_radius,
                    is_flashing ? COLOR_HIT_FLASH : base_color);

        /* Rattle on the very last segment. */
        if (segment == SNAKE_SEGMENT_COUNT - 1)
        {
            DrawCircleV(segment_position, SNAKE_RATTLE_RADIUS,
                        COLOR_SNAKE_RATTLE);
        }
    }

    /* Two red eyes on the head. */
    const Vector2 eye_center = Vector2Add(
        enemy->position, Vector2Scale(forward, SNAKE_EYE_FORWARD_OFFSET));
    DrawCircleV(Vector2Add(eye_center, Vector2Scale(side, SNAKE_EYE_SPREAD)),
                SNAKE_EYE_RADIUS, COLOR_SNAKE_EYE);
    DrawCircleV(Vector2Subtract(eye_center, Vector2Scale(side, SNAKE_EYE_SPREAD)),
                SNAKE_EYE_RADIUS, COLOR_SNAKE_EYE);
}

static void draw_enemies(const game_t *const game)
{
    for (int index = 0; index < MAX_ENEMIES; ++index)
    {
        const enemy_t *const enemy = &game->enemies[index];
        if (!enemy->is_active)
        {
            continue;
        }
        if (enemy->type == ENEMY_TYPE_BANDIT)
        {
            draw_bandit(enemy);
        }
        else
        {
            draw_snake(enemy);
        }
    }
}

/* Draws one bullet pool with a shared radius and color. */
static void draw_bullet_pool(const bullet_t *const bullets, const int count,
                             const float radius, const Color color)
{
    for (int index = 0; index < count; ++index)
    {
        if (bullets[index].is_active)
        {
            DrawCircleV(bullets[index].position, radius, color);
        }
    }
}

static void draw_particles(const game_t *const game)
{
    for (int index = 0; index < MAX_PARTICLES; ++index)
    {
        const particle_t *const particle = &game->particles[index];
        if (!particle->is_active)
        {
            continue;
        }
        /* Particles fade out and shrink as they age. */
        const float life_ratio =
            particle->life_remaining_seconds / particle->life_total_seconds;
        DrawCircleV(particle->position, particle->size_pixels * life_ratio,
                    Fade(particle->color, life_ratio));
    }
}

/* ========================================================================== */
/* Drawing: HUD and screens                                                   */
/* ========================================================================== */

static void draw_health_bar(const player_t *const player)
{
    const int bar_x = HUD_MARGIN;
    const int bar_y = HUD_MARGIN;

    /* Frame and background. */
    DrawRectangle(bar_x - HEALTH_BAR_BORDER, bar_y - HEALTH_BAR_BORDER,
                  HEALTH_BAR_WIDTH + HEALTH_BAR_BORDER * 2,
                  HEALTH_BAR_HEIGHT + HEALTH_BAR_BORDER * 2, COLOR_HUD_BORDER);
    DrawRectangle(bar_x, bar_y, HEALTH_BAR_WIDTH, HEALTH_BAR_HEIGHT,
                  COLOR_HUD_PANEL);

    /* Fill proportional to the remaining health. */
    const float health_ratio =
        (float)player->health / (float)PLAYER_MAX_HEALTH;
    DrawRectangle(bar_x, bar_y, (int)((float)HEALTH_BAR_WIDTH * health_ratio),
                  HEALTH_BAR_HEIGHT, COLOR_HUD_HEALTH_FILL);

    const char *const label =
        TextFormat("HEALTH  %d / %d", player->health, PLAYER_MAX_HEALTH);
    draw_text_centered(label, bar_x + HEALTH_BAR_WIDTH / 2,
                       bar_y + (HEALTH_BAR_HEIGHT - HUD_SMALL_FONT_SIZE) / 2,
                       HUD_SMALL_FONT_SIZE, COLOR_HUD_TEXT);
}

/* One icon per round in the equipped weapon, its name, and a reload bar. */
static void draw_ammo_display(const player_t *const player)
{
    const weapon_definition_t *const weapon = get_equipped_weapon(player);
    const int rounds_loaded = player->rounds_loaded[player->equipped_weapon];
    const int row_y =
        HUD_MARGIN + HEALTH_BAR_HEIGHT + HEALTH_BAR_BORDER + HUD_ROW_SPACING;
    const int icon_top_height =
        weapon->hud_icon_height - weapon->hud_icon_base_height;
    /* Red plastic shotgun shell hull, or the grey lead tip of a bullet.
     * (Kept out of the weapon table: MSVC rejects Color literals there.) */
    const Color icon_top_color =
        (player->equipped_weapon == WEAPON_TYPE_PISTOL) ? COLOR_HUD_BULLET_LEAD
                                                        : COLOR_HUD_SHELL_BODY;

    for (int round_index = 0; round_index < weapon->max_rounds; ++round_index)
    {
        const int icon_x =
            HUD_MARGIN +
            round_index * (weapon->hud_icon_width + weapon->hud_icon_gap);
        const bool is_loaded = round_index < rounds_loaded;

        DrawRectangle(icon_x, row_y, weapon->hud_icon_width, icon_top_height,
                      is_loaded ? icon_top_color : COLOR_HUD_SHELL_EMPTY);
        DrawRectangle(icon_x, row_y + icon_top_height, weapon->hud_icon_width,
                      weapon->hud_icon_base_height,
                      is_loaded ? COLOR_BRASS : COLOR_HUD_SHELL_EMPTY);
    }

    /* Weapon name to the right of the icons, with a swap hint if useful. */
    const bool can_swap = player->is_weapon_owned[WEAPON_TYPE_SHOTGUN] &&
                          player->is_weapon_owned[WEAPON_TYPE_PISTOL];
    const char *const weapon_label =
        can_swap ? TextFormat("%s  [Q]", weapon->display_name)
                 : weapon->display_name;
    const int label_x =
        HUD_MARGIN +
        weapon->max_rounds * (weapon->hud_icon_width + weapon->hud_icon_gap) +
        HUD_ROW_SPACING;
    draw_text_shadowed(weapon_label, label_x,
                       row_y + (weapon->hud_icon_height - HUD_SMALL_FONT_SIZE) / 2,
                       HUD_SMALL_FONT_SIZE, COLOR_HUD_TEXT);

    const int reload_row_y = row_y + weapon->hud_icon_height + HUD_ROW_SPACING;
    if (player->is_reloading)
    {
        const float progress =
            1.0f - player->reload_remaining_seconds / weapon->reload_seconds;
        DrawRectangle(HUD_MARGIN, reload_row_y, HEALTH_BAR_WIDTH,
                      RELOAD_BAR_HEIGHT, COLOR_HUD_PANEL);
        DrawRectangle(HUD_MARGIN, reload_row_y,
                      (int)((float)HEALTH_BAR_WIDTH * progress),
                      RELOAD_BAR_HEIGHT, COLOR_HUD_RELOAD_FILL);
        draw_text_shadowed("RELOADING...", HUD_MARGIN,
                           reload_row_y + RELOAD_BAR_HEIGHT + HUD_ROW_SPACING / 2,
                           HUD_SMALL_FONT_SIZE, COLOR_HUD_TEXT);
    }
}

static void draw_score_display(const game_t *const game)
{
    const int total_seconds = (int)game->survival_time_seconds;
    const char *const time_text =
        TextFormat("SURVIVED  %02d:%02d", total_seconds / SECONDS_PER_MINUTE,
                   total_seconds % SECONDS_PER_MINUTE);
    const char *const kills_text =
        TextFormat("OUTLAWS DOWNED  %d", game->enemies_defeated);

    draw_text_right_aligned(kills_text, SCREEN_WIDTH - HUD_MARGIN,
                            HUD_RIGHT_TEXT_ROWS_Y, HUD_FONT_SIZE, COLOR_HUD_TEXT);
    draw_text_right_aligned(time_text, SCREEN_WIDTH - HUD_MARGIN,
                            HUD_RIGHT_TEXT_ROWS_Y + HUD_FONT_SIZE + HUD_ROW_SPACING,
                            HUD_FONT_SIZE, COLOR_HUD_TEXT);
}

/* Custom crosshair that replaces the system mouse cursor. */
static void draw_crosshair(const player_t *const player)
{
    const Vector2 mouse = GetMousePosition();
    const Color color =
        player->is_reloading ? COLOR_CROSSHAIR_RELOADING : COLOR_CROSSHAIR;

    DrawRing(mouse, CROSSHAIR_RADIUS - CROSSHAIR_LINE_THICKNESS, CROSSHAIR_RADIUS,
             0.0f, 360.0f, HAT_BAND_SEGMENT_COUNT, color);
    DrawCircleV(mouse, CROSSHAIR_DOT_RADIUS, color);

    const Vector2 tick_offsets[] = {
        { 0.0f, -1.0f }, { 0.0f, 1.0f }, { -1.0f, 0.0f }, { 1.0f, 0.0f }
    };
    for (int tick_index = 0; tick_index < ARRAY_LENGTH(tick_offsets);
         ++tick_index)
    {
        const Vector2 direction = tick_offsets[tick_index];
        DrawLineEx(
            Vector2Add(mouse, Vector2Scale(direction, CROSSHAIR_RADIUS)),
            Vector2Add(mouse, Vector2Scale(direction, CROSSHAIR_RADIUS +
                                                          CROSSHAIR_TICK_LENGTH)),
            CROSSHAIR_LINE_THICKNESS, color);
    }
}

/* Warm sun tint plus dark vignette to sell the dusty western mood. */
static void draw_atmosphere_overlay(void)
{
    DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_SUN_TINT);

    DrawRectangleGradientV(0, 0, SCREEN_WIDTH, VIGNETTE_SIZE, COLOR_VIGNETTE,
                           COLOR_VIGNETTE_CLEAR);
    DrawRectangleGradientV(0, SCREEN_HEIGHT - VIGNETTE_SIZE, SCREEN_WIDTH,
                           VIGNETTE_SIZE, COLOR_VIGNETTE_CLEAR, COLOR_VIGNETTE);
    DrawRectangleGradientH(0, 0, VIGNETTE_SIZE, SCREEN_HEIGHT, COLOR_VIGNETTE,
                           COLOR_VIGNETTE_CLEAR);
    DrawRectangleGradientH(SCREEN_WIDTH - VIGNETTE_SIZE, 0, VIGNETTE_SIZE,
                           SCREEN_HEIGHT, COLOR_VIGNETTE_CLEAR, COLOR_VIGNETTE);
}

static void draw_title_screen(void)
{
    static const char *const control_lines[] = {
        "WASD / ARROWS  -  Move",
        "MOUSE  -  Aim",
        "LEFT CLICK  -  Fire",
        "R  -  Reload",
        "Q / MOUSE WHEEL  -  Switch weapon",
        "Bandits may drop an old frontier pistol (12-round clip)",
    };

    DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_OVERLAY_DIM);
    draw_text_centered(GAME_TITLE_TEXT, SCREEN_WIDTH / 2, TITLE_Y,
                       HUD_TITLE_FONT_SIZE, COLOR_PLAYER_HAT);
    draw_text_centered("Survive the plains, partner.", SCREEN_WIDTH / 2,
                       TITLE_SUBTITLE_Y, HUD_SUBTITLE_FONT_SIZE, COLOR_HUD_TEXT);

    for (int line_index = 0; line_index < ARRAY_LENGTH(control_lines);
         ++line_index)
    {
        draw_text_centered(control_lines[line_index], SCREEN_WIDTH / 2,
                           TITLE_CONTROLS_Y + line_index * TITLE_LINE_SPACING,
                           HUD_FONT_SIZE, COLOR_HUD_TEXT);
    }

    draw_text_centered("Press ENTER to ride into town", SCREEN_WIDTH / 2,
                       TITLE_CONTROLS_Y +
                           ARRAY_LENGTH(control_lines) * TITLE_LINE_SPACING +
                           TITLE_LINE_SPACING,
                       HUD_SUBTITLE_FONT_SIZE, COLOR_HUD_RELOAD_FILL);
}

static void draw_game_over_screen(const game_t *const game)
{
    const int total_seconds = (int)game->survival_time_seconds;

    DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_OVERLAY_DIM);
    draw_text_centered("BOOT HILL BOUND", SCREEN_WIDTH / 2, GAME_OVER_TITLE_Y,
                       HUD_TITLE_FONT_SIZE, COLOR_BANDANA_RED);
    draw_text_centered(TextFormat("Outlaws downed: %d", game->enemies_defeated),
                       SCREEN_WIDTH / 2, GAME_OVER_STATS_Y,
                       HUD_SUBTITLE_FONT_SIZE, COLOR_HUD_TEXT);
    draw_text_centered(TextFormat("Survived: %02d:%02d",
                                  total_seconds / SECONDS_PER_MINUTE,
                                  total_seconds % SECONDS_PER_MINUTE),
                       SCREEN_WIDTH / 2, GAME_OVER_STATS_Y + TITLE_LINE_SPACING,
                       HUD_SUBTITLE_FONT_SIZE, COLOR_HUD_TEXT);
    draw_text_centered("Press ENTER to saddle up again", SCREEN_WIDTH / 2,
                       GAME_OVER_PROMPT_Y, HUD_SUBTITLE_FONT_SIZE,
                       COLOR_HUD_RELOAD_FILL);
}

/* ========================================================================== */
/* Drawing: top level                                                         */
/* ========================================================================== */

void draw_game(const game_t *const game)
{
    /* The render camera is the aiming camera plus the screen shake offset. */
    Camera2D render_camera = game->camera;
    render_camera.target = Vector2Add(render_camera.target, game->shake_offset);

    ClearBackground(COLOR_OUTSIDE_WORLD);

    BeginMode2D(render_camera);
    draw_ground(&render_camera);
    draw_world_fence();
    draw_props(game);
    draw_pickups(game);
    draw_enemies(game);
    if (game->state != GAME_STATE_TITLE)
    {
        draw_player(&game->player);
    }
    draw_bullet_pool(game->enemy_bullets, MAX_ENEMY_BULLETS,
                     ENEMY_BULLET_RADIUS, COLOR_ENEMY_BULLET);
    draw_bullet_pool(game->player_bullets, MAX_PLAYER_BULLETS,
                     PLAYER_PELLET_RADIUS, COLOR_PLAYER_PELLET);
    draw_particles(game);
    EndMode2D();

    draw_atmosphere_overlay();

    if (game->state == GAME_STATE_TITLE)
    {
        draw_title_screen();
    }
    else
    {
        draw_health_bar(&game->player);
        draw_ammo_display(&game->player);
        draw_score_display(game);
        if (game->state == GAME_STATE_GAME_OVER)
        {
            draw_game_over_screen(game);
        }
    }

    draw_crosshair(&game->player);
}
