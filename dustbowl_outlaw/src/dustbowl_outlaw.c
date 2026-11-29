/*
 * dustbowl_outlaw.c
 * ----------------------------------------------------------------------------
 * A small Nuclear Throne inspired top-down shooter with a Wild West theme,
 * written in C99 on top of raylib (4.0 or newer; developed against 5.0).
 *
 * You are a lone cowboy armed with a pump shotgun.  Outlaws and rattlesnakes
 * pour in from every direction across the dusty plains.  Survive as long as you
 * can and gun down as many as possible.
 *
 * Controls
 *   W A S D / arrow keys ..... move
 *   mouse .................... aim
 *   left mouse button ........ fire (hold for repeated fire)
 *   R ........................ reload
 *   Q / mouse wheel .......... switch weapon (once you own the pistol)
 *   ENTER .................... start / restart
 *   ESC ...................... quit
 *
 * Gameplay rules
 *   - The player has 100 health.
 *   - The shotgun holds 10 shells.  Each shell fires a spread of pellets.
 *   - Defeated bandits may drop an old frontier pistol.  It holds 12 rounds
 *     in a clip and fires single, accurate, hard-hitting shots.
 *   - When the magazine is empty the weapon reloads automatically.
 *   - Whiskey bottles dropped by defeated enemies restore some health.
 *
 * Code conventions
 *   - snake_case for every identifier we define (raylib's own API keeps its
 *     PascalCase names, we cannot change those).
 *   - No magic numbers: every tunable value is a #define near the top.
 *   - const is used on every variable that is never reassigned.
 *   - C has no references, so "pass by reference" is expressed with
 *     `const T *const` (read only) and `T *const` (mutable) pointers.  Tiny
 *     value types (Vector2, Color, int, float) are passed by value.
 *   - All visuals are drawn from raylib primitives, so no asset files needed.
 *
 * Build
 *   Linux  : gcc -std=c99 -Wall -Wextra -o dustbowl_outlaw dustbowl_outlaw.c \
 *                -lraylib -lm -lpthread -ldl -lrt -lX11
 *   macOS  : clang -std=c99 -o dustbowl_outlaw dustbowl_outlaw.c \
 *                -lraylib -framework IOKit -framework Cocoa -framework OpenGL
 *   Windows (MinGW): gcc -std=c99 -o dustbowl_outlaw.exe dustbowl_outlaw.c \
 *                -lraylib -lopengl32 -lgdi32 -lwinmm
 * ----------------------------------------------------------------------------
 */

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <time.h>

#include "raylib.h"
#include "raymath.h"

/* ========================================================================== */
/* Configuration: window                                                      */
/* ========================================================================== */

#define SCREEN_WIDTH                 1280
#define SCREEN_HEIGHT                720
#define TARGET_FRAMES_PER_SECOND     60
#define WINDOW_TITLE                 "Dustbowl Outlaw"
#define GAME_TITLE_TEXT              "DUSTBOWL OUTLAW"
#define MAX_FRAME_TIME_SECONDS       0.05f   /* clamps huge frame spikes       */

/* ========================================================================== */
/* Configuration: generic math helpers                                        */
/* ========================================================================== */

#define HALF                         0.5f
#define FULL_CIRCLE_RADIANS          (2.0f * PI)
#define HALF_CIRCLE_RADIANS          PI
#define QUARTER_CIRCLE_RADIANS       (PI * 0.5f)
#define BORDER_SIDES_PER_AXIS        2.0f
#define RANDOM_RESOLUTION            10000
#define SMALL_DISTANCE_EPSILON       0.0001f
#define SECONDS_PER_MINUTE           60
#define BLINK_PHASE_COUNT            2

/* ========================================================================== */
/* Configuration: world                                                       */
/* ========================================================================== */

#define TILE_SIZE                    64
#define WORLD_WIDTH_TILES            60
#define WORLD_HEIGHT_TILES           40
#define WORLD_WIDTH_PIXELS           ((float)(WORLD_WIDTH_TILES * TILE_SIZE))
#define WORLD_HEIGHT_PIXELS          ((float)(WORLD_HEIGHT_TILES * TILE_SIZE))
#define WORLD_BORDER_THICKNESS       48.0f   /* unplayable strip behind fence  */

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
#define COLOR_DUST                   CLITERAL(Color){ 230, 205, 160, 255 }
#define COLOR_BLOOD                  CLITERAL(Color){ 150,  30,  28, 255 }
#define COLOR_BRASS                  CLITERAL(Color){ 214, 170,  70, 255 }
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

#define PLAYER_RADIUS                16.0f
#define PLAYER_MOVE_SPEED            250.0f
#define PLAYER_MAX_HEALTH            100
#define PLAYER_INVULNERABLE_SECONDS  0.45f
#define PLAYER_BLINK_FREQUENCY       24.0f
#define PLAYER_HIT_KNOCKBACK_SPEED   280.0f
#define PLAYER_KNOCKBACK_DECAY       9.0f
#define PLAYER_WALK_CYCLE_SPEED      14.0f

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

#define SHOTGUN_MAX_SHELLS           6      /* shots before a reload is needed */
#define SHOTGUN_PELLETS_PER_SHOT     7
#define SHOTGUN_SPREAD_RADIANS       0.30f
#define SHOTGUN_PELLET_SPEED         950.0f
#define SHOTGUN_PELLET_SPEED_JITTER  0.15f   /* +/- fraction of base speed     */
#define SHOTGUN_PELLET_LIFETIME      0.42f
#define SHOTGUN_PELLET_DAMAGE        6
#define SHOTGUN_FIRE_COOLDOWN        0.38f
#define SHOTGUN_RELOAD_SECONDS       1.5f
#define SHOTGUN_RECOIL_KNOCKBACK     150.0f
#define PLAYER_PELLET_RADIUS         3.5f
#define PLAYER_PELLET_KNOCKBACK      60.0f   /* impulse each pellet gives      */

/* Shotgun drawing metrics. */
#define GUN_START_OFFSET             6.0f
#define GUN_STOCK_LENGTH             16.0f
#define GUN_STOCK_THICKNESS          9.0f
#define GUN_BARREL_LENGTH            28.0f
#define GUN_BARREL_THICKNESS         6.0f
#define GUN_TOTAL_LENGTH             (GUN_STOCK_LENGTH + GUN_BARREL_LENGTH)
#define GUN_REAR_HAND_DISTANCE       14.0f
#define GUN_FRONT_HAND_DISTANCE      32.0f
#define GUN_HAND_RADIUS              4.5f
#define GUN_RECOIL_VISUAL_PIXELS     9.0f
#define GUN_RECOIL_RECOVERY_SPEED    70.0f
#define MUZZLE_FLASH_SECONDS         0.06f
#define MUZZLE_FLASH_OUTER_RADIUS    16.0f
#define MUZZLE_FLASH_INNER_RADIUS    8.0f
#define WEAPON_SWAP_COOLDOWN_SECONDS 0.15f   /* brief pause after switching    */

/* ========================================================================== */
/* Configuration: old frontier pistol                                         */
/* ========================================================================== */

#define PISTOL_MAX_ROUNDS            12      /* rounds in one clip             */
#define PISTOL_BULLETS_PER_SHOT      1
#define PISTOL_SPREAD_RADIANS        0.05f
#define PISTOL_BULLET_SPEED          1150.0f
#define PISTOL_BULLET_SPEED_JITTER   0.03f
#define PISTOL_BULLET_LIFETIME       0.6f
#define PISTOL_BULLET_DAMAGE         15
#define PISTOL_BULLET_KNOCKBACK      110.0f
#define PISTOL_FIRE_COOLDOWN         0.2f
#define PISTOL_RELOAD_SECONDS        1.2f
#define PISTOL_RECOIL_KNOCKBACK      45.0f
#define PISTOL_RECOIL_VISUAL_PIXELS  4.0f
#define PISTOL_SHAKE_ON_FIRE         3.0f
#define PISTOL_DROP_CHANCE           0.35f   /* per bandit kill, until owned   */

/* Pistol visuals (shared by the in-hand gun and the ground pickup). */
#define PISTOL_START_OFFSET          9.0f
#define PISTOL_GRIP_LENGTH           8.0f
#define PISTOL_GRIP_THICKNESS        6.0f
#define PISTOL_GRIP_ANGLE_DEGREES    110.0f  /* grip angle relative to barrel  */
#define PISTOL_CYLINDER_RADIUS       4.0f
#define PISTOL_BARREL_LENGTH         17.0f
#define PISTOL_BARREL_THICKNESS      3.5f
#define PISTOL_TOTAL_LENGTH          PISTOL_BARREL_LENGTH
#define PISTOL_HAND_DISTANCE         10.0f
#define PISTOL_PICKUP_ANGLE_DEGREES  (-20.0f)

/* ========================================================================== */
/* Configuration: bullets                                                     */
/* ========================================================================== */

#define MAX_PLAYER_BULLETS           256
#define MAX_ENEMY_BULLETS            128
#define ENEMY_BULLET_RADIUS          5.0f
#define ENEMY_BULLET_SPEED           340.0f
#define ENEMY_BULLET_LIFETIME        2.4f
#define ENEMY_BULLET_DAMAGE          10

/* ========================================================================== */
/* Configuration: enemies                                                     */
/* ========================================================================== */

#define MAX_ENEMIES                  48
#define ENEMY_HIT_FLASH_SECONDS      0.08f
#define ENEMY_KNOCKBACK_DECAY        9.0f
#define ENEMY_SEPARATION_FACTOR      HALF

/* Bandit: ranged outlaw that keeps its distance and shoots. */
#define BANDIT_RADIUS                15.0f
#define BANDIT_MAX_HEALTH            30
#define BANDIT_MOVE_SPEED            105.0f
#define BANDIT_STRAFE_SPEED_FACTOR   0.6f
#define BANDIT_PREFERRED_DISTANCE_MIN 230.0f
#define BANDIT_PREFERRED_DISTANCE_MAX 380.0f
#define BANDIT_FIRE_RANGE            520.0f
#define BANDIT_FIRE_INTERVAL         1.7f
#define BANDIT_FIRE_INTERVAL_JITTER  0.6f
#define BANDIT_AIM_ERROR_RADIANS     0.12f
#define BANDIT_FIRST_SHOT_DELAY_MAX  1.5f
#define BANDIT_GUN_START_OFFSET      8.0f
#define BANDIT_GUN_LENGTH            24.0f
#define BANDIT_GUN_THICKNESS         5.0f

/* Rattlesnake: fast melee enemy. */
#define SNAKE_RADIUS                 11.0f
#define SNAKE_MAX_HEALTH             14
#define SNAKE_MOVE_SPEED             175.0f
#define SNAKE_CONTACT_DAMAGE         12
#define SNAKE_WIGGLE_FREQUENCY       9.0f
#define SNAKE_WIGGLE_SIDE_SPEED      0.55f   /* fraction of move speed         */
#define SNAKE_SEGMENT_COUNT          5
#define SNAKE_SEGMENT_SPACING        8.0f
#define SNAKE_WAVE_PHASE_STEP        0.9f
#define SNAKE_WAVE_AMPLITUDE         4.0f
#define SNAKE_SEGMENT_TAPER          0.12f
#define SNAKE_EYE_SPREAD             4.0f
#define SNAKE_EYE_FORWARD_OFFSET     4.0f
#define SNAKE_EYE_RADIUS             1.8f
#define SNAKE_RATTLE_RADIUS          3.0f

/* Spawning and difficulty ramp. */
#define SPAWN_INTERVAL_START         1.6f
#define SPAWN_INTERVAL_MIN           0.45f
#define SPAWN_INTERVAL_DECAY_PER_SEC 0.012f
#define SPAWN_FIRST_DELAY_SECONDS    1.0f
#define SPAWN_DISTANCE_MIN           780.0f  /* just outside the screen        */
#define SPAWN_DISTANCE_MAX           980.0f
#define SPAWN_ATTEMPTS               16
#define SPAWN_EDGE_MARGIN            80.0f
#define BANDIT_CHANCE_BASE           0.20f
#define BANDIT_CHANCE_GROWTH_PER_SEC 0.004f
#define BANDIT_CHANCE_MAX            0.60f

/* ========================================================================== */
/* Configuration: pickups                                                     */
/* ========================================================================== */

#define MAX_PICKUPS                  16
#define PICKUP_DROP_CHANCE           0.18f
#define PICKUP_HEAL_AMOUNT           20
#define PICKUP_RADIUS                12.0f
#define PICKUP_BOB_SPEED             4.0f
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

#define MAX_PROPS                    90
#define PROP_PLACEMENT_ATTEMPTS      400
#define PROP_EDGE_MARGIN             120.0f
#define PROP_CLEAR_RADIUS_AT_SPAWN   220.0f
#define CACTUS_RADIUS                20.0f
#define ROCK_RADIUS                  24.0f
#define BARREL_RADIUS                17.0f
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
/* Configuration: particles and camera                                        */
/* ========================================================================== */

#define MAX_PARTICLES                600
#define PARTICLE_DRAG                3.0f
#define HIT_PARTICLE_COUNT           6
#define PROP_HIT_PARTICLE_COUNT      3
#define DEATH_DUST_PARTICLE_COUNT    14
#define DEATH_BLOOD_PARTICLE_COUNT   8
#define MUZZLE_SMOKE_PARTICLE_COUNT  8
#define MUZZLE_SMOKE_CONE_RADIANS    0.7f
#define PLAYER_HIT_PARTICLE_COUNT    10
#define BURST_MIN_SPEED              40.0f
#define BURST_MAX_SPEED              190.0f
#define BURST_MIN_LIFETIME           0.25f
#define BURST_MAX_LIFETIME           0.6f
#define BURST_PARTICLE_SIZE          3.0f
#define SMOKE_MIN_SPEED              60.0f
#define SMOKE_MAX_SPEED              220.0f
#define SMOKE_MIN_LIFETIME           0.2f
#define SMOKE_MAX_LIFETIME           0.45f
#define SMOKE_PARTICLE_SIZE          4.0f
#define SHELL_CASING_SPEED           150.0f
#define SHELL_CASING_LIFETIME        0.5f
#define SHELL_CASING_SIZE            3.0f
#define SHELL_CASING_EJECT_ANGLE     QUARTER_CIRCLE_RADIANS

#define CAMERA_FOLLOW_SMOOTHING      8.0f
#define CAMERA_LOOKAHEAD_FACTOR      0.25f
#define SHAKE_DECAY_PER_SECOND       40.0f
#define SHAKE_ON_FIRE                7.0f
#define SHAKE_ON_PLAYER_HIT          12.0f
#define SHAKE_ON_ENEMY_DEATH         2.5f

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
#define SHELL_ICON_WIDTH             16
#define SHELL_ICON_HEIGHT            34
#define SHELL_ICON_GAP               6
#define SHELL_BASE_HEIGHT            10
#define BULLET_ICON_WIDTH            12
#define BULLET_ICON_HEIGHT           26
#define BULLET_ICON_GAP              5
#define BULLET_CASE_HEIGHT           17      /* brass part below the lead tip  */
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

#define ARRAY_LENGTH(array)          ((int)(sizeof(array) / sizeof((array)[0])))

/* ========================================================================== */
/* Types                                                                      */
/* ========================================================================== */

/* Top level state machine of the whole program. */
typedef enum game_state_e
{
    GAME_STATE_TITLE,
    GAME_STATE_PLAYING,
    GAME_STATE_GAME_OVER
} game_state_t;

typedef enum enemy_type_e
{
    ENEMY_TYPE_BANDIT,
    ENEMY_TYPE_SNAKE
} enemy_type_t;

typedef enum prop_type_e
{
    PROP_TYPE_CACTUS,
    PROP_TYPE_ROCK,
    PROP_TYPE_BARREL,
    PROP_TYPE_COUNT
} prop_type_t;

typedef enum weapon_type_e
{
    WEAPON_TYPE_SHOTGUN,
    WEAPON_TYPE_PISTOL,
    WEAPON_TYPE_COUNT
} weapon_type_t;

typedef enum pickup_type_e
{
    PICKUP_TYPE_WHISKEY,
    PICKUP_TYPE_PISTOL
} pickup_type_t;

/* Static tuning data for one weapon; see weapon_definitions below. */
typedef struct weapon_definition_s
{
    const char *display_name;
    int   max_rounds;
    int   projectiles_per_shot;
    float spread_radians;
    float projectile_speed;
    float projectile_speed_jitter;        /* +/- fraction of base speed       */
    float projectile_lifetime_seconds;
    int   projectile_damage;
    float projectile_knockback;
    float fire_cooldown_seconds;
    float reload_seconds;
    float recoil_knockback;
    float recoil_visual_pixels;
    float screen_shake_on_fire;
    float gun_start_offset;               /* distance from body to gun start  */
    float gun_total_length;               /* gun start to muzzle              */
    int   hud_icon_width;
    int   hud_icon_height;
    int   hud_icon_gap;
    int   hud_icon_base_height;
} weapon_definition_t;

/* The cowboy controlled by the player. */
typedef struct player_s
{
    Vector2       position;
    Vector2       knockback_velocity;     /* decays over time (recoil, hits)  */
    float         aim_angle_radians;      /* direction towards the mouse      */
    int           health;
    weapon_type_t equipped_weapon;
    bool          is_weapon_owned[WEAPON_TYPE_COUNT];
    int           rounds_loaded[WEAPON_TYPE_COUNT];
    float   fire_cooldown_remaining_seconds;
    bool    is_reloading;
    float   reload_remaining_seconds;
    float   invulnerable_remaining_seconds;
    float   walk_cycle_radians;           /* drives the foot animation        */
    float   gun_recoil_offset_pixels;     /* visual only: gun slides back     */
    float   muzzle_flash_remaining_seconds;
} player_t;

/* One pellet / bullet.  Both bullet pools use the same struct. */
typedef struct bullet_s
{
    bool    is_active;
    Vector2 position;
    Vector2 velocity;
    float   life_remaining_seconds;
    int     damage;                       /* player bullets only              */
    float   knockback;                    /* player bullets only              */
} bullet_t;

typedef struct enemy_s
{
    bool         is_active;
    enemy_type_t type;
    Vector2      position;
    Vector2      knockback_velocity;
    float        facing_angle_radians;
    int          health;
    float        attack_cooldown_remaining_seconds;
    float        hit_flash_remaining_seconds;
    float        animation_time_seconds;
    float        strafe_direction;        /* +1 or -1, bandits only           */
} enemy_t;

typedef struct pickup_s
{
    bool          is_active;
    pickup_type_t type;
    Vector2       position;
    float   bob_time_seconds;
} pickup_t;

typedef struct prop_s
{
    prop_type_t type;
    Vector2     position;
    float       radius;
} prop_t;

typedef struct particle_s
{
    bool    is_active;
    Vector2 position;
    Vector2 velocity;
    float   life_remaining_seconds;
    float   life_total_seconds;
    float   size_pixels;
    Color   color;
} particle_t;

/* Describes one burst of particles so call sites stay short and readable. */
typedef struct particle_burst_config_s
{
    int   particle_count;
    Color color;
    float direction_radians;
    float cone_radians;                   /* FULL_CIRCLE_RADIANS = all around */
    float min_speed;
    float max_speed;
    float min_lifetime_seconds;
    float max_lifetime_seconds;
    float size_pixels;
} particle_burst_config_t;

/* Everything the game needs lives in this single struct. */
typedef struct game_s
{
    game_state_t state;
    player_t     player;
    bullet_t     player_bullets[MAX_PLAYER_BULLETS];
    bullet_t     enemy_bullets[MAX_ENEMY_BULLETS];
    enemy_t      enemies[MAX_ENEMIES];
    pickup_t     pickups[MAX_PICKUPS];
    prop_t       props[MAX_PROPS];
    int          prop_count;
    particle_t   particles[MAX_PARTICLES];
    Camera2D     camera;                  /* clean camera used for aiming     */
    Vector2      shake_offset;            /* added only when rendering        */
    float        shake_magnitude;
    float        enemy_spawn_timer_seconds;
    float        survival_time_seconds;
    int          enemies_defeated;
} game_t;

/* ========================================================================== */
/* Weapon table                                                               */
/* ========================================================================== */

static const weapon_definition_t weapon_definitions[WEAPON_TYPE_COUNT] = {
    [WEAPON_TYPE_SHOTGUN] = {
        .display_name = "SHOTGUN",
        .max_rounds = SHOTGUN_MAX_SHELLS,
        .projectiles_per_shot = SHOTGUN_PELLETS_PER_SHOT,
        .spread_radians = SHOTGUN_SPREAD_RADIANS,
        .projectile_speed = SHOTGUN_PELLET_SPEED,
        .projectile_speed_jitter = SHOTGUN_PELLET_SPEED_JITTER,
        .projectile_lifetime_seconds = SHOTGUN_PELLET_LIFETIME,
        .projectile_damage = SHOTGUN_PELLET_DAMAGE,
        .projectile_knockback = PLAYER_PELLET_KNOCKBACK,
        .fire_cooldown_seconds = SHOTGUN_FIRE_COOLDOWN,
        .reload_seconds = SHOTGUN_RELOAD_SECONDS,
        .recoil_knockback = SHOTGUN_RECOIL_KNOCKBACK,
        .recoil_visual_pixels = GUN_RECOIL_VISUAL_PIXELS,
        .screen_shake_on_fire = SHAKE_ON_FIRE,
        .gun_start_offset = GUN_START_OFFSET,
        .gun_total_length = GUN_TOTAL_LENGTH,
        .hud_icon_width = SHELL_ICON_WIDTH,
        .hud_icon_height = SHELL_ICON_HEIGHT,
        .hud_icon_gap = SHELL_ICON_GAP,
        .hud_icon_base_height = SHELL_BASE_HEIGHT
    },
    [WEAPON_TYPE_PISTOL] = {
        .display_name = "FRONTIER PISTOL",
        .max_rounds = PISTOL_MAX_ROUNDS,
        .projectiles_per_shot = PISTOL_BULLETS_PER_SHOT,
        .spread_radians = PISTOL_SPREAD_RADIANS,
        .projectile_speed = PISTOL_BULLET_SPEED,
        .projectile_speed_jitter = PISTOL_BULLET_SPEED_JITTER,
        .projectile_lifetime_seconds = PISTOL_BULLET_LIFETIME,
        .projectile_damage = PISTOL_BULLET_DAMAGE,
        .projectile_knockback = PISTOL_BULLET_KNOCKBACK,
        .fire_cooldown_seconds = PISTOL_FIRE_COOLDOWN,
        .reload_seconds = PISTOL_RELOAD_SECONDS,
        .recoil_knockback = PISTOL_RECOIL_KNOCKBACK,
        .recoil_visual_pixels = PISTOL_RECOIL_VISUAL_PIXELS,
        .screen_shake_on_fire = PISTOL_SHAKE_ON_FIRE,
        .gun_start_offset = PISTOL_START_OFFSET,
        .gun_total_length = PISTOL_TOTAL_LENGTH,
        .hud_icon_width = BULLET_ICON_WIDTH,
        .hud_icon_height = BULLET_ICON_HEIGHT,
        .hud_icon_gap = BULLET_ICON_GAP,
        .hud_icon_base_height = BULLET_CASE_HEIGHT
    }
};

static const weapon_definition_t *get_equipped_weapon(
    const player_t *const player)
{
    return &weapon_definitions[player->equipped_weapon];
}

/* ========================================================================== */
/* Small utility helpers                                                      */
/* ========================================================================== */

/* Returns a random float in [min_value, max_value]. */
static float random_float_range(const float min_value, const float max_value)
{
    const float fraction =
        (float)GetRandomValue(0, RANDOM_RESOLUTION) / (float)RANDOM_RESOLUTION;
    return min_value + fraction * (max_value - min_value);
}

/* Returns true with the given probability (0.0 .. 1.0). */
static bool random_chance(const float probability)
{
    return random_float_range(0.0f, 1.0f) < probability;
}

/* Unit vector pointing in the direction of an angle in radians. */
static Vector2 vector2_from_angle(const float angle_radians)
{
    return (Vector2){ cosf(angle_radians), sinf(angle_radians) };
}

/* Unit vector rotated 90 degrees clockwise (screen space) from the input. */
static Vector2 vector2_perpendicular(const Vector2 direction)
{
    return (Vector2){ -direction.y, direction.x };
}

/* Returns the normalized vector, or a zero vector when the input is ~zero. */
static Vector2 vector2_safe_normalize(const Vector2 vector)
{
    const float length = Vector2Length(vector);
    if (length < SMALL_DISTANCE_EPSILON)
    {
        return (Vector2){ 0.0f, 0.0f };
    }
    return Vector2Scale(vector, 1.0f / length);
}

/* True when a world position (grown by margin) is inside the fenced area. */
static bool is_position_inside_playable_area(const Vector2 position,
                                             const float margin)
{
    const float min_x = WORLD_BORDER_THICKNESS + margin;
    const float min_y = WORLD_BORDER_THICKNESS + margin;
    const float max_x = WORLD_WIDTH_PIXELS - WORLD_BORDER_THICKNESS - margin;
    const float max_y = WORLD_HEIGHT_PIXELS - WORLD_BORDER_THICKNESS - margin;
    return position.x >= min_x && position.x <= max_x &&
           position.y >= min_y && position.y <= max_y;
}

/* Keeps a circle of the given radius inside the fenced area. */
static void clamp_circle_to_playable_area(Vector2 *const position,
                                          const float radius)
{
    const float min_x = WORLD_BORDER_THICKNESS + radius;
    const float min_y = WORLD_BORDER_THICKNESS + radius;
    const float max_x = WORLD_WIDTH_PIXELS - WORLD_BORDER_THICKNESS - radius;
    const float max_y = WORLD_HEIGHT_PIXELS - WORLD_BORDER_THICKNESS - radius;
    position->x = Clamp(position->x, min_x, max_x);
    position->y = Clamp(position->y, min_y, max_y);
}

/* Pushes a moving circle out of every solid prop it overlaps. */
static void push_circle_out_of_props(Vector2 *const position,
                                     const float radius,
                                     const prop_t *const props,
                                     const int prop_count)
{
    for (int prop_index = 0; prop_index < prop_count; ++prop_index)
    {
        const prop_t *const prop = &props[prop_index];
        const Vector2 offset = Vector2Subtract(*position, prop->position);
        const float distance = Vector2Length(offset);
        const float minimum_distance = radius + prop->radius;

        if (distance < minimum_distance)
        {
            /* If centers coincide exactly, pick an arbitrary push direction. */
            const Vector2 push_direction =
                (distance > SMALL_DISTANCE_EPSILON)
                    ? Vector2Scale(offset, 1.0f / distance)
                    : (Vector2){ 1.0f, 0.0f };
            *position = Vector2Add(
                prop->position, Vector2Scale(push_direction, minimum_distance));
        }
    }
}

/* Reduces a velocity towards zero using a simple linear decay. */
static Vector2 decay_velocity(const Vector2 velocity,
                              const float decay_per_second,
                              const float delta_seconds)
{
    const float keep_factor = Clamp(1.0f - decay_per_second * delta_seconds,
                                    0.0f, 1.0f);
    return Vector2Scale(velocity, keep_factor);
}

/* Draws text with a drop shadow so it stays readable on the sand. */
static void draw_text_shadowed(const char *const text, const int x, const int y,
                               const int font_size, const Color color)
{
    DrawText(text, x + HUD_TEXT_SHADOW_OFFSET, y + HUD_TEXT_SHADOW_OFFSET,
             font_size, COLOR_HUD_TEXT_SHADOW);
    DrawText(text, x, y, font_size, color);
}

/* Draws shadowed text horizontally centered on center_x. */
static void draw_text_centered(const char *const text, const int center_x,
                               const int y, const int font_size,
                               const Color color)
{
    const int text_width = MeasureText(text, font_size);
    draw_text_shadowed(text, center_x - (int)((float)text_width * HALF), y,
                       font_size, color);
}

/* Draws shadowed text whose right edge sits at right_x. */
static void draw_text_right_aligned(const char *const text, const int right_x,
                                    const int y, const int font_size,
                                    const Color color)
{
    const int text_width = MeasureText(text, font_size);
    draw_text_shadowed(text, right_x - text_width, y, font_size, color);
}

/* Soft ellipse shadow drawn under characters and props. */
static void draw_ground_shadow(const Vector2 position, const float offset_y,
                               const float radius_x, const float radius_y)
{
    DrawEllipse((int)position.x, (int)(position.y + offset_y), radius_x,
                radius_y, COLOR_SHADOW);
}

/* ========================================================================== */
/* Object pools: find a free slot                                             */
/* ========================================================================== */

static bullet_t *find_inactive_bullet(bullet_t *const bullets, const int count)
{
    for (int index = 0; index < count; ++index)
    {
        if (!bullets[index].is_active)
        {
            return &bullets[index];
        }
    }
    return NULL;
}

static enemy_t *find_inactive_enemy(enemy_t *const enemies, const int count)
{
    for (int index = 0; index < count; ++index)
    {
        if (!enemies[index].is_active)
        {
            return &enemies[index];
        }
    }
    return NULL;
}

static pickup_t *find_inactive_pickup(pickup_t *const pickups, const int count)
{
    for (int index = 0; index < count; ++index)
    {
        if (!pickups[index].is_active)
        {
            return &pickups[index];
        }
    }
    return NULL;
}

static particle_t *find_inactive_particle(particle_t *const particles,
                                          const int count)
{
    for (int index = 0; index < count; ++index)
    {
        if (!particles[index].is_active)
        {
            return &particles[index];
        }
    }
    return NULL;
}

/* ========================================================================== */
/* Particles                                                                  */
/* ========================================================================== */

/* Emits a burst of particles described by the config. */
static void spawn_particle_burst(game_t *const game, const Vector2 origin,
                                 const particle_burst_config_t *const config)
{
    for (int index = 0; index < config->particle_count; ++index)
    {
        particle_t *const particle =
            find_inactive_particle(game->particles, MAX_PARTICLES);
        if (particle == NULL)
        {
            return; /* pool exhausted, silently skip the remaining particles */
        }

        const float angle =
            config->direction_radians +
            random_float_range(-config->cone_radians * HALF,
                               config->cone_radians * HALF);
        const float speed =
            random_float_range(config->min_speed, config->max_speed);
        const float lifetime = random_float_range(config->min_lifetime_seconds,
                                                  config->max_lifetime_seconds);

        particle->is_active = true;
        particle->position = origin;
        particle->velocity = Vector2Scale(vector2_from_angle(angle), speed);
        particle->life_remaining_seconds = lifetime;
        particle->life_total_seconds = lifetime;
        particle->size_pixels = config->size_pixels;
        particle->color = config->color;
    }
}

/* Dust / blood burst that flies out in every direction. */
static void spawn_radial_burst(game_t *const game, const Vector2 origin,
                               const int count, const Color color)
{
    const particle_burst_config_t config = {
        .particle_count = count,
        .color = color,
        .direction_radians = 0.0f,
        .cone_radians = FULL_CIRCLE_RADIANS,
        .min_speed = BURST_MIN_SPEED,
        .max_speed = BURST_MAX_SPEED,
        .min_lifetime_seconds = BURST_MIN_LIFETIME,
        .max_lifetime_seconds = BURST_MAX_LIFETIME,
        .size_pixels = BURST_PARTICLE_SIZE
    };
    spawn_particle_burst(game, origin, &config);
}

/* Gun smoke that sprays forward out of the barrel. */
static void spawn_muzzle_smoke(game_t *const game, const Vector2 origin,
                               const float aim_angle_radians)
{
    const particle_burst_config_t config = {
        .particle_count = MUZZLE_SMOKE_PARTICLE_COUNT,
        .color = COLOR_DUST,
        .direction_radians = aim_angle_radians,
        .cone_radians = MUZZLE_SMOKE_CONE_RADIANS,
        .min_speed = SMOKE_MIN_SPEED,
        .max_speed = SMOKE_MAX_SPEED,
        .min_lifetime_seconds = SMOKE_MIN_LIFETIME,
        .max_lifetime_seconds = SMOKE_MAX_LIFETIME,
        .size_pixels = SMOKE_PARTICLE_SIZE
    };
    spawn_particle_burst(game, origin, &config);
}

/* A single brass shell casing ejected sideways from the shotgun. */
static void spawn_shell_casing(game_t *const game, const Vector2 origin,
                               const float aim_angle_radians)
{
    const particle_burst_config_t config = {
        .particle_count = 1,
        .color = COLOR_BRASS,
        .direction_radians = aim_angle_radians + SHELL_CASING_EJECT_ANGLE,
        .cone_radians = MUZZLE_SMOKE_CONE_RADIANS,
        .min_speed = SHELL_CASING_SPEED * HALF,
        .max_speed = SHELL_CASING_SPEED,
        .min_lifetime_seconds = SHELL_CASING_LIFETIME * HALF,
        .max_lifetime_seconds = SHELL_CASING_LIFETIME,
        .size_pixels = SHELL_CASING_SIZE
    };
    spawn_particle_burst(game, origin, &config);
}

static void update_particles(game_t *const game, const float delta_seconds)
{
    for (int index = 0; index < MAX_PARTICLES; ++index)
    {
        particle_t *const particle = &game->particles[index];
        if (!particle->is_active)
        {
            continue;
        }

        particle->life_remaining_seconds -= delta_seconds;
        if (particle->life_remaining_seconds <= 0.0f)
        {
            particle->is_active = false;
            continue;
        }

        particle->position = Vector2Add(
            particle->position, Vector2Scale(particle->velocity, delta_seconds));
        particle->velocity =
            decay_velocity(particle->velocity, PARTICLE_DRAG, delta_seconds);
    }
}

/* ========================================================================== */
/* Enemy helpers                                                              */
/* ========================================================================== */

static float get_enemy_radius(const enemy_t *const enemy)
{
    return (enemy->type == ENEMY_TYPE_BANDIT) ? BANDIT_RADIUS : SNAKE_RADIUS;
}

static void add_screen_shake(game_t *const game, const float magnitude)
{
    if (magnitude > game->shake_magnitude)
    {
        game->shake_magnitude = magnitude;
    }
}

/* Chooses a spawn spot just outside the visible area and activates an enemy. */
static void spawn_enemy(game_t *const game)
{
    enemy_t *const enemy = find_inactive_enemy(game->enemies, MAX_ENEMIES);
    if (enemy == NULL)
    {
        return; /* arena is full */
    }

    /* Try several random angles until one lands inside the fenced area. */
    Vector2 spawn_position = { 0.0f, 0.0f };
    bool found_spawn_position = false;
    for (int attempt = 0; attempt < SPAWN_ATTEMPTS && !found_spawn_position;
         ++attempt)
    {
        const float angle = random_float_range(0.0f, FULL_CIRCLE_RADIANS);
        const float distance =
            random_float_range(SPAWN_DISTANCE_MIN, SPAWN_DISTANCE_MAX);
        const Vector2 candidate = Vector2Add(
            game->player.position,
            Vector2Scale(vector2_from_angle(angle), distance));

        if (is_position_inside_playable_area(candidate, SPAWN_EDGE_MARGIN))
        {
            spawn_position = candidate;
            found_spawn_position = true;
        }
    }
    if (!found_spawn_position)
    {
        return;
    }

    /* Bandits become more common the longer the player survives. */
    const float bandit_chance =
        fminf(BANDIT_CHANCE_MAX,
              BANDIT_CHANCE_BASE +
                  BANDIT_CHANCE_GROWTH_PER_SEC * game->survival_time_seconds);
    const bool is_bandit = random_chance(bandit_chance);

    *enemy = (enemy_t){ 0 };
    enemy->is_active = true;
    enemy->type = is_bandit ? ENEMY_TYPE_BANDIT : ENEMY_TYPE_SNAKE;
    enemy->position = spawn_position;
    enemy->health = is_bandit ? BANDIT_MAX_HEALTH : SNAKE_MAX_HEALTH;
    enemy->strafe_direction = random_chance(HALF) ? 1.0f : -1.0f;
    enemy->attack_cooldown_remaining_seconds =
        random_float_range(0.0f, BANDIT_FIRST_SHOT_DELAY_MAX);
}

/* Fires one enemy bullet from the enemy towards the player. */
static void fire_enemy_bullet(game_t *const game, const enemy_t *const enemy)
{
    bullet_t *const bullet =
        find_inactive_bullet(game->enemy_bullets, MAX_ENEMY_BULLETS);
    if (bullet == NULL)
    {
        return;
    }

    const Vector2 to_player =
        Vector2Subtract(game->player.position, enemy->position);
    const float aim_angle =
        atan2f(to_player.y, to_player.x) +
        random_float_range(-BANDIT_AIM_ERROR_RADIANS, BANDIT_AIM_ERROR_RADIANS);
    const Vector2 direction = vector2_from_angle(aim_angle);

    bullet->is_active = true;
    bullet->position = Vector2Add(
        enemy->position,
        Vector2Scale(direction, BANDIT_RADIUS + BANDIT_GUN_LENGTH * HALF));
    bullet->velocity = Vector2Scale(direction, ENEMY_BULLET_SPEED);
    bullet->life_remaining_seconds = ENEMY_BULLET_LIFETIME;
}

/* ========================================================================== */
/* Player damage / death                                                      */
/* ========================================================================== */

static void damage_player(game_t *const game, const int damage_amount,
                          const Vector2 damage_source_position)
{
    player_t *const player = &game->player;
    if (player->invulnerable_remaining_seconds > 0.0f || player->health <= 0)
    {
        return;
    }

    player->health -= damage_amount;
    player->invulnerable_remaining_seconds = PLAYER_INVULNERABLE_SECONDS;

    /* Shove the player away from whatever hurt them. */
    const Vector2 away_direction = vector2_safe_normalize(
        Vector2Subtract(player->position, damage_source_position));
    player->knockback_velocity = Vector2Add(
        player->knockback_velocity,
        Vector2Scale(away_direction, PLAYER_HIT_KNOCKBACK_SPEED));

    add_screen_shake(game, SHAKE_ON_PLAYER_HIT);
    spawn_radial_burst(game, player->position, PLAYER_HIT_PARTICLE_COUNT,
                       COLOR_BLOOD);

    if (player->health <= 0)
    {
        player->health = 0;
        game->state = GAME_STATE_GAME_OVER;
    }
}

/* Places a pickup of the given type on the ground (if the pool has room). */
static void spawn_pickup(game_t *const game, const pickup_type_t type,
                         const Vector2 position)
{
    pickup_t *const pickup = find_inactive_pickup(game->pickups, MAX_PICKUPS);
    if (pickup == NULL)
    {
        return;
    }
    pickup->is_active = true;
    pickup->type = type;
    pickup->position = position;
    pickup->bob_time_seconds = random_float_range(0.0f, FULL_CIRCLE_RADIANS);
}

static bool is_pickup_type_on_ground(const game_t *const game,
                                     const pickup_type_t type)
{
    for (int index = 0; index < MAX_PICKUPS; ++index)
    {
        if (game->pickups[index].is_active && game->pickups[index].type == type)
        {
            return true;
        }
    }
    return false;
}

/* Marks an enemy dead, spawns effects and maybe drops a pickup. */
static void kill_enemy(game_t *const game, enemy_t *const enemy)
{
    enemy->is_active = false;
    game->enemies_defeated += 1;

    spawn_radial_burst(game, enemy->position, DEATH_DUST_PARTICLE_COUNT,
                       COLOR_DUST);
    spawn_radial_burst(game, enemy->position, DEATH_BLOOD_PARTICLE_COUNT,
                       COLOR_BLOOD);
    add_screen_shake(game, SHAKE_ON_ENEMY_DEATH);

    /* Bandits carry pistols: one may drop until the player owns one. */
    const bool can_drop_pistol =
        enemy->type == ENEMY_TYPE_BANDIT &&
        !game->player.is_weapon_owned[WEAPON_TYPE_PISTOL] &&
        !is_pickup_type_on_ground(game, PICKUP_TYPE_PISTOL);
    if (can_drop_pistol && random_chance(PISTOL_DROP_CHANCE))
    {
        spawn_pickup(game, PICKUP_TYPE_PISTOL, enemy->position);
    }
    else if (random_chance(PICKUP_DROP_CHANCE))
    {
        spawn_pickup(game, PICKUP_TYPE_WHISKEY, enemy->position);
    }
}

/* ========================================================================== */
/* Game setup                                                                 */
/* ========================================================================== */

static void reset_player(player_t *const player)
{
    *player = (player_t){ 0 };
    player->position =
        (Vector2){ WORLD_WIDTH_PIXELS * HALF, WORLD_HEIGHT_PIXELS * HALF };
    player->health = PLAYER_MAX_HEALTH;
    player->equipped_weapon = WEAPON_TYPE_SHOTGUN;
    player->is_weapon_owned[WEAPON_TYPE_SHOTGUN] = true;
    for (int weapon = 0; weapon < WEAPON_TYPE_COUNT; ++weapon)
    {
        player->rounds_loaded[weapon] = weapon_definitions[weapon].max_rounds;
    }
}

/* Scatters cacti, rocks and barrels, keeping the player spawn area clear. */
static void generate_props(game_t *const game)
{
    const Vector2 world_center =
        { WORLD_WIDTH_PIXELS * HALF, WORLD_HEIGHT_PIXELS * HALF };
    game->prop_count = 0;

    for (int attempt = 0;
         attempt < PROP_PLACEMENT_ATTEMPTS && game->prop_count < MAX_PROPS;
         ++attempt)
    {
        const Vector2 candidate = {
            random_float_range(WORLD_BORDER_THICKNESS + PROP_EDGE_MARGIN,
                               WORLD_WIDTH_PIXELS - WORLD_BORDER_THICKNESS -
                                   PROP_EDGE_MARGIN),
            random_float_range(WORLD_BORDER_THICKNESS + PROP_EDGE_MARGIN,
                               WORLD_HEIGHT_PIXELS - WORLD_BORDER_THICKNESS -
                                   PROP_EDGE_MARGIN)
        };
        if (Vector2Distance(candidate, world_center) < PROP_CLEAR_RADIUS_AT_SPAWN)
        {
            continue;
        }

        const prop_type_t type =
            (prop_type_t)GetRandomValue(0, PROP_TYPE_COUNT - 1);
        float radius = CACTUS_RADIUS;
        if (type == PROP_TYPE_ROCK)
        {
            radius = ROCK_RADIUS;
        }
        else if (type == PROP_TYPE_BARREL)
        {
            radius = BARREL_RADIUS;
        }

        prop_t *const prop = &game->props[game->prop_count];
        prop->type = type;
        prop->position = candidate;
        prop->radius = radius;
        game->prop_count += 1;
    }
}

/* Resets everything for a fresh run (also used once at program start). */
static void reset_game(game_t *const game)
{
    memset(game, 0, sizeof(*game));
    reset_player(&game->player);
    generate_props(game);

    game->state = GAME_STATE_PLAYING;
    game->enemy_spawn_timer_seconds = SPAWN_FIRST_DELAY_SECONDS;

    game->camera.offset =
        (Vector2){ SCREEN_WIDTH * HALF, SCREEN_HEIGHT * HALF };
    game->camera.target = game->player.position;
    game->camera.rotation = 0.0f;
    game->camera.zoom = 1.0f;
}

/* ========================================================================== */
/* Weapon logic                                                               */
/* ========================================================================== */

/* World position of the end of the barrel (muzzle). */
static Vector2 get_player_muzzle_position(const player_t *const player)
{
    const weapon_definition_t *const weapon = get_equipped_weapon(player);
    const float distance = weapon->gun_start_offset -
                           player->gun_recoil_offset_pixels +
                           weapon->gun_total_length;
    return Vector2Add(
        player->position,
        Vector2Scale(vector2_from_angle(player->aim_angle_radians), distance));
}

static void begin_reload(player_t *const player)
{
    const weapon_definition_t *const weapon = get_equipped_weapon(player);
    if (player->is_reloading ||
        player->rounds_loaded[player->equipped_weapon] >= weapon->max_rounds)
    {
        return;
    }
    player->is_reloading = true;
    player->reload_remaining_seconds = weapon->reload_seconds;
}

/* Switches weapons; an unfinished reload is abandoned. */
static void equip_weapon(player_t *const player, const weapon_type_t weapon)
{
    player->equipped_weapon = weapon;
    player->is_reloading = false;
    player->reload_remaining_seconds = 0.0f;
    player->gun_recoil_offset_pixels = 0.0f;
    player->fire_cooldown_remaining_seconds = WEAPON_SWAP_COOLDOWN_SECONDS;
}

/* Equips the next weapon the player owns (does nothing with only one). */
static void cycle_equipped_weapon(player_t *const player)
{
    for (int step = 1; step < WEAPON_TYPE_COUNT; ++step)
    {
        const weapon_type_t candidate =
            (weapon_type_t)(((int)player->equipped_weapon + step) %
                            WEAPON_TYPE_COUNT);
        if (player->is_weapon_owned[candidate])
        {
            equip_weapon(player, candidate);
            return;
        }
    }
}

/* Spawns the equipped weapon's projectiles and applies recoil and effects. */
static void fire_equipped_weapon(game_t *const game)
{
    player_t *const player = &game->player;
    const weapon_definition_t *const weapon = get_equipped_weapon(player);
    const Vector2 muzzle_position = get_player_muzzle_position(player);

    for (int projectile_index = 0;
         projectile_index < weapon->projectiles_per_shot; ++projectile_index)
    {
        bullet_t *const bullet =
            find_inactive_bullet(game->player_bullets, MAX_PLAYER_BULLETS);
        if (bullet == NULL)
        {
            break;
        }

        const float spread_offset =
            random_float_range(-weapon->spread_radians * HALF,
                               weapon->spread_radians * HALF);
        const float speed =
            weapon->projectile_speed *
            (1.0f + random_float_range(-weapon->projectile_speed_jitter,
                                       weapon->projectile_speed_jitter));
        const Vector2 direction =
            vector2_from_angle(player->aim_angle_radians + spread_offset);

        bullet->is_active = true;
        bullet->position = muzzle_position;
        bullet->velocity = Vector2Scale(direction, speed);
        bullet->life_remaining_seconds = weapon->projectile_lifetime_seconds;
        bullet->damage = weapon->projectile_damage;
        bullet->knockback = weapon->projectile_knockback;
    }

    /* Recoil pushes the cowboy backwards. */
    const Vector2 recoil_direction =
        vector2_from_angle(player->aim_angle_radians + HALF_CIRCLE_RADIANS);
    player->knockback_velocity = Vector2Add(
        player->knockback_velocity,
        Vector2Scale(recoil_direction, weapon->recoil_knockback));

    player->gun_recoil_offset_pixels = weapon->recoil_visual_pixels;
    player->muzzle_flash_remaining_seconds = MUZZLE_FLASH_SECONDS;

    spawn_muzzle_smoke(game, muzzle_position, player->aim_angle_radians);
    spawn_shell_casing(game, player->position, player->aim_angle_radians);
    add_screen_shake(game, weapon->screen_shake_on_fire);
}

/* ========================================================================== */
/* Update: player                                                             */
/* ========================================================================== */

static void update_player(game_t *const game, const float delta_seconds)
{
    player_t *const player = &game->player;

    /* --- aiming: the cowboy faces the mouse cursor in world space --- */
    const Vector2 mouse_world =
        GetScreenToWorld2D(GetMousePosition(), game->camera);
    const Vector2 to_mouse = Vector2Subtract(mouse_world, player->position);
    player->aim_angle_radians = atan2f(to_mouse.y, to_mouse.x);

    /* --- movement input --- */
    Vector2 input_direction = { 0.0f, 0.0f };
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP))    { input_direction.y -= 1.0f; }
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN))  { input_direction.y += 1.0f; }
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))  { input_direction.x -= 1.0f; }
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) { input_direction.x += 1.0f; }

    const bool is_moving = Vector2LengthSqr(input_direction) > 0.0f;
    const Vector2 move_direction = vector2_safe_normalize(input_direction);

    /* Total velocity is the input velocity plus any knockback. */
    const Vector2 total_velocity = Vector2Add(
        Vector2Scale(move_direction, PLAYER_MOVE_SPEED),
        player->knockback_velocity);
    player->position = Vector2Add(
        player->position, Vector2Scale(total_velocity, delta_seconds));
    player->knockback_velocity = decay_velocity(
        player->knockback_velocity, PLAYER_KNOCKBACK_DECAY, delta_seconds);

    push_circle_out_of_props(&player->position, PLAYER_RADIUS, game->props,
                             game->prop_count);
    clamp_circle_to_playable_area(&player->position, PLAYER_RADIUS);

    /* --- animation and timers --- */
    if (is_moving)
    {
        player->walk_cycle_radians += PLAYER_WALK_CYCLE_SPEED * delta_seconds;
    }
    player->fire_cooldown_remaining_seconds =
        fmaxf(0.0f, player->fire_cooldown_remaining_seconds - delta_seconds);
    player->invulnerable_remaining_seconds =
        fmaxf(0.0f, player->invulnerable_remaining_seconds - delta_seconds);
    player->muzzle_flash_remaining_seconds =
        fmaxf(0.0f, player->muzzle_flash_remaining_seconds - delta_seconds);
    player->gun_recoil_offset_pixels =
        fmaxf(0.0f, player->gun_recoil_offset_pixels -
                        GUN_RECOIL_RECOVERY_SPEED * delta_seconds);

    /* --- weapon switching --- */
    if (IsKeyPressed(KEY_Q) || GetMouseWheelMove() != 0.0f)
    {
        cycle_equipped_weapon(player);
    }

    const weapon_definition_t *const weapon = get_equipped_weapon(player);
    int *const rounds_loaded = &player->rounds_loaded[player->equipped_weapon];

    /* --- reloading --- */
    if (IsKeyPressed(KEY_R))
    {
        begin_reload(player);
    }

    if (player->is_reloading)
    {
        player->reload_remaining_seconds -= delta_seconds;
        if (player->reload_remaining_seconds <= 0.0f)
        {
            player->is_reloading = false;
            *rounds_loaded = weapon->max_rounds;
        }
        return; /* cannot fire while reloading */
    }

    /* --- shooting --- */
    const bool wants_to_fire = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    if (wants_to_fire && player->fire_cooldown_remaining_seconds <= 0.0f)
    {
        if (*rounds_loaded > 0)
        {
            fire_equipped_weapon(game);
            *rounds_loaded -= 1;
            player->fire_cooldown_remaining_seconds =
                weapon->fire_cooldown_seconds;

            /* Automatically start reloading after the last round. */
            if (*rounds_loaded == 0)
            {
                begin_reload(player);
            }
        }
        else
        {
            begin_reload(player);
        }
    }
}

/* ========================================================================== */
/* Update: enemies                                                            */
/* ========================================================================== */

static void update_enemy(game_t *const game, enemy_t *const enemy,
                         const float delta_seconds)
{
    const player_t *const player = &game->player;
    const float radius = get_enemy_radius(enemy);

    const Vector2 to_player = Vector2Subtract(player->position, enemy->position);
    const float distance_to_player = Vector2Length(to_player);
    const Vector2 direction_to_player = vector2_safe_normalize(to_player);
    const Vector2 side_direction = vector2_perpendicular(direction_to_player);

    enemy->animation_time_seconds += delta_seconds;
    enemy->facing_angle_radians = atan2f(to_player.y, to_player.x);
    enemy->hit_flash_remaining_seconds =
        fmaxf(0.0f, enemy->hit_flash_remaining_seconds - delta_seconds);

    Vector2 desired_velocity = { 0.0f, 0.0f };

    if (enemy->type == ENEMY_TYPE_BANDIT)
    {
        /* Bandits keep a comfortable shooting distance and circle-strafe. */
        if (distance_to_player > BANDIT_PREFERRED_DISTANCE_MAX)
        {
            desired_velocity =
                Vector2Scale(direction_to_player, BANDIT_MOVE_SPEED);
        }
        else if (distance_to_player < BANDIT_PREFERRED_DISTANCE_MIN)
        {
            desired_velocity =
                Vector2Scale(direction_to_player, -BANDIT_MOVE_SPEED);
        }
        else
        {
            desired_velocity = Vector2Scale(
                side_direction,
                enemy->strafe_direction * BANDIT_MOVE_SPEED *
                    BANDIT_STRAFE_SPEED_FACTOR);
        }

        enemy->attack_cooldown_remaining_seconds -= delta_seconds;
        if (enemy->attack_cooldown_remaining_seconds <= 0.0f &&
            distance_to_player <= BANDIT_FIRE_RANGE)
        {
            fire_enemy_bullet(game, enemy);
            enemy->attack_cooldown_remaining_seconds =
                BANDIT_FIRE_INTERVAL +
                random_float_range(0.0f, BANDIT_FIRE_INTERVAL_JITTER);
        }
    }
    else
    {
        /* Snakes slither straight at the player with a sideways wiggle. */
        const float wiggle =
            sinf(enemy->animation_time_seconds * SNAKE_WIGGLE_FREQUENCY);
        desired_velocity = Vector2Add(
            Vector2Scale(direction_to_player, SNAKE_MOVE_SPEED),
            Vector2Scale(side_direction,
                         wiggle * SNAKE_MOVE_SPEED * SNAKE_WIGGLE_SIDE_SPEED));

        if (distance_to_player < radius + PLAYER_RADIUS)
        {
            damage_player(game, SNAKE_CONTACT_DAMAGE, enemy->position);
        }
    }

    /* Apply movement plus knockback from shotgun hits. */
    const Vector2 total_velocity =
        Vector2Add(desired_velocity, enemy->knockback_velocity);
    enemy->position = Vector2Add(
        enemy->position, Vector2Scale(total_velocity, delta_seconds));
    enemy->knockback_velocity = decay_velocity(
        enemy->knockback_velocity, ENEMY_KNOCKBACK_DECAY, delta_seconds);

    /* Gentle separation so enemies do not stack on top of each other. */
    for (int other_index = 0; other_index < MAX_ENEMIES; ++other_index)
    {
        const enemy_t *const other = &game->enemies[other_index];
        if (other == enemy || !other->is_active)
        {
            continue;
        }
        const Vector2 offset = Vector2Subtract(enemy->position, other->position);
        const float distance = Vector2Length(offset);
        const float minimum_distance = radius + get_enemy_radius(other);
        if (distance < minimum_distance && distance > SMALL_DISTANCE_EPSILON)
        {
            const float overlap = minimum_distance - distance;
            const Vector2 push =
                Vector2Scale(Vector2Scale(offset, 1.0f / distance),
                             overlap * ENEMY_SEPARATION_FACTOR);
            enemy->position = Vector2Add(enemy->position, push);
        }
    }

    push_circle_out_of_props(&enemy->position, radius, game->props,
                             game->prop_count);
    clamp_circle_to_playable_area(&enemy->position, radius);
}

static void update_enemies(game_t *const game, const float delta_seconds)
{
    for (int index = 0; index < MAX_ENEMIES; ++index)
    {
        enemy_t *const enemy = &game->enemies[index];
        if (enemy->is_active)
        {
            update_enemy(game, enemy, delta_seconds);
        }
    }
}

/* Spawns enemies on a timer that gets shorter the longer the player lives. */
static void update_enemy_spawning(game_t *const game, const float delta_seconds)
{
    game->enemy_spawn_timer_seconds -= delta_seconds;
    if (game->enemy_spawn_timer_seconds > 0.0f)
    {
        return;
    }

    spawn_enemy(game);
    game->enemy_spawn_timer_seconds =
        fmaxf(SPAWN_INTERVAL_MIN,
              SPAWN_INTERVAL_START -
                  SPAWN_INTERVAL_DECAY_PER_SEC * game->survival_time_seconds);
}

/* ========================================================================== */
/* Update: bullets and collisions                                             */
/* ========================================================================== */

/* Moves every bullet in a pool, expiring them on timeout, fence or props. */
static void update_bullet_pool(game_t *const game, bullet_t *const bullets,
                               const int bullet_count, const float delta_seconds)
{
    for (int index = 0; index < bullet_count; ++index)
    {
        bullet_t *const bullet = &bullets[index];
        if (!bullet->is_active)
        {
            continue;
        }

        bullet->position = Vector2Add(
            bullet->position, Vector2Scale(bullet->velocity, delta_seconds));
        bullet->life_remaining_seconds -= delta_seconds;

        bool should_deactivate = bullet->life_remaining_seconds <= 0.0f ||
            !is_position_inside_playable_area(bullet->position, 0.0f);

        for (int prop_index = 0;
             prop_index < game->prop_count && !should_deactivate; ++prop_index)
        {
            const prop_t *const prop = &game->props[prop_index];
            if (CheckCollisionPointCircle(bullet->position, prop->position,
                                          prop->radius))
            {
                spawn_radial_burst(game, bullet->position,
                                   PROP_HIT_PARTICLE_COUNT, COLOR_DUST);
                should_deactivate = true;
            }
        }

        if (should_deactivate)
        {
            bullet->is_active = false;
        }
    }
}

/* Player pellets versus enemies. */
static void resolve_player_bullet_hits(game_t *const game)
{
    for (int bullet_index = 0; bullet_index < MAX_PLAYER_BULLETS; ++bullet_index)
    {
        bullet_t *const bullet = &game->player_bullets[bullet_index];
        if (!bullet->is_active)
        {
            continue;
        }

        for (int enemy_index = 0; enemy_index < MAX_ENEMIES; ++enemy_index)
        {
            enemy_t *const enemy = &game->enemies[enemy_index];
            if (!enemy->is_active)
            {
                continue;
            }
            const float hit_distance =
                PLAYER_PELLET_RADIUS + get_enemy_radius(enemy);
            if (!CheckCollisionCircles(bullet->position, PLAYER_PELLET_RADIUS,
                                       enemy->position, hit_distance))
            {
                continue;
            }

            /* The pellet is consumed and damages the enemy. */
            bullet->is_active = false;
            enemy->health -= bullet->damage;
            enemy->hit_flash_remaining_seconds = ENEMY_HIT_FLASH_SECONDS;
            enemy->knockback_velocity = Vector2Add(
                enemy->knockback_velocity,
                Vector2Scale(vector2_safe_normalize(bullet->velocity),
                             bullet->knockback));
            spawn_radial_burst(game, bullet->position, HIT_PARTICLE_COUNT,
                               COLOR_BLOOD);

            if (enemy->health <= 0)
            {
                kill_enemy(game, enemy);
            }
            break; /* one pellet can only hit one enemy */
        }
    }
}

/* Enemy bullets versus the player. */
static void resolve_enemy_bullet_hits(game_t *const game)
{
    for (int index = 0; index < MAX_ENEMY_BULLETS; ++index)
    {
        bullet_t *const bullet = &game->enemy_bullets[index];
        if (!bullet->is_active)
        {
            continue;
        }
        if (CheckCollisionCircles(bullet->position, ENEMY_BULLET_RADIUS,
                                  game->player.position, PLAYER_RADIUS))
        {
            bullet->is_active = false;
            damage_player(game, ENEMY_BULLET_DAMAGE, bullet->position);
        }
    }
}

/* ========================================================================== */
/* Update: pickups, camera, master update                                     */
/* ========================================================================== */

static void update_pickups(game_t *const game, const float delta_seconds)
{
    player_t *const player = &game->player;
    for (int index = 0; index < MAX_PICKUPS; ++index)
    {
        pickup_t *const pickup = &game->pickups[index];
        if (!pickup->is_active)
        {
            continue;
        }
        pickup->bob_time_seconds += delta_seconds * PICKUP_BOB_SPEED;

        if (!CheckCollisionCircles(pickup->position, PICKUP_RADIUS,
                                   player->position, PLAYER_RADIUS))
        {
            continue;
        }

        if (pickup->type == PICKUP_TYPE_PISTOL)
        {
            /* Grab the pistol with a full clip and draw it right away. */
            player->is_weapon_owned[WEAPON_TYPE_PISTOL] = true;
            player->rounds_loaded[WEAPON_TYPE_PISTOL] = PISTOL_MAX_ROUNDS;
            equip_weapon(player, WEAPON_TYPE_PISTOL);
            pickup->is_active = false;
        }
        else if (player->health < PLAYER_MAX_HEALTH)
        {
            /* Whiskey is only collected when it would actually help. */
            player->health =
                (int)fminf((float)PLAYER_MAX_HEALTH,
                           (float)(player->health + PICKUP_HEAL_AMOUNT));
            pickup->is_active = false;
        }
    }
}

/* Smooth follow camera with mouse look-ahead and screen shake. */
static void update_camera(game_t *const game, const float delta_seconds)
{
    const Vector2 screen_center =
        { SCREEN_WIDTH * HALF, SCREEN_HEIGHT * HALF };
    const Vector2 mouse_offset_from_center =
        Vector2Subtract(GetMousePosition(), screen_center);
    const Vector2 desired_target = Vector2Add(
        game->player.position,
        Vector2Scale(mouse_offset_from_center, CAMERA_LOOKAHEAD_FACTOR));

    const float follow_amount =
        Clamp(CAMERA_FOLLOW_SMOOTHING * delta_seconds, 0.0f, 1.0f);
    game->camera.target =
        Vector2Lerp(game->camera.target, desired_target, follow_amount);

    /* Never show the empty space outside of the world. */
    const float half_view_width = SCREEN_WIDTH * HALF / game->camera.zoom;
    const float half_view_height = SCREEN_HEIGHT * HALF / game->camera.zoom;
    game->camera.target.x = Clamp(game->camera.target.x, half_view_width,
                                  WORLD_WIDTH_PIXELS - half_view_width);
    game->camera.target.y = Clamp(game->camera.target.y, half_view_height,
                                  WORLD_HEIGHT_PIXELS - half_view_height);

    /* Screen shake decays linearly and is applied only while rendering. */
    game->shake_magnitude = fmaxf(
        0.0f, game->shake_magnitude - SHAKE_DECAY_PER_SECOND * delta_seconds);
    game->shake_offset = (Vector2){
        random_float_range(-1.0f, 1.0f) * game->shake_magnitude,
        random_float_range(-1.0f, 1.0f) * game->shake_magnitude
    };
}

static void update_playing(game_t *const game, const float delta_seconds)
{
    game->survival_time_seconds += delta_seconds;

    update_player(game, delta_seconds);
    update_enemy_spawning(game, delta_seconds);
    update_enemies(game, delta_seconds);
    update_bullet_pool(game, game->player_bullets, MAX_PLAYER_BULLETS,
                       delta_seconds);
    update_bullet_pool(game, game->enemy_bullets, MAX_ENEMY_BULLETS,
                       delta_seconds);
    resolve_player_bullet_hits(game);
    resolve_enemy_bullet_hits(game);
    update_pickups(game, delta_seconds);
}

static void update_game(game_t *const game, const float delta_seconds)
{
    switch (game->state)
    {
        case GAME_STATE_TITLE:
            if (IsKeyPressed(KEY_ENTER))
            {
                reset_game(game);
            }
            break;

        case GAME_STATE_PLAYING:
            update_playing(game, delta_seconds);
            break;

        case GAME_STATE_GAME_OVER:
            /* Let effects finish playing while the overlay is shown. */
            if (IsKeyPressed(KEY_ENTER))
            {
                reset_game(game);
            }
            break;
    }

    update_particles(game, delta_seconds);
    update_camera(game, delta_seconds);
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
            center, Vector2Scale(vector2_from_angle(angle),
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
        vector2_from_angle(PISTOL_PICKUP_ANGLE_DEGREES * DEG2RAD);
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
    const Vector2 aim_direction = vector2_from_angle(player->aim_angle_radians);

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
        vector2_from_angle(enemy->facing_angle_radians);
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
    const Vector2 forward = vector2_from_angle(enemy->facing_angle_radians);
    const Vector2 side = vector2_perpendicular(forward);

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

static void draw_game(const game_t *const game)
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

/* ========================================================================== */
/* Program entry point                                                        */
/* ========================================================================== */

int main(void)
{
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, WINDOW_TITLE);
    SetTargetFPS(TARGET_FRAMES_PER_SECOND);
    SetRandomSeed((unsigned int)time(NULL));
    HideCursor(); /* we draw our own crosshair */

    /* The game struct is large, so keep it in static storage (zeroed). */
    static game_t game;
    reset_game(&game);
    game.state = GAME_STATE_TITLE; /* show the title screen first */

    while (!WindowShouldClose())
    {
        /* Clamp the frame time so a stall never teleports entities. */
        const float delta_seconds =
            fminf(GetFrameTime(), MAX_FRAME_TIME_SECONDS);

        update_game(&game, delta_seconds);

        BeginDrawing();
        draw_game(&game);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
