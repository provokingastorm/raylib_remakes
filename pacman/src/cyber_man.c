/* ============================================================================
 * CYBER-MAN 2077
 * ----------------------------------------------------------------------------
 * A Pac-Man style arcade game with a neon cyberpunk look, written in C99 on
 * top of raylib.
 *
 * Controls
 *   Arrow keys / WASD ... steer the player
 *   P ................... pause / resume
 *   ENTER / SPACE ....... start the game / return to the title screen
 *   ESC ................. quit
 *
 * Build
 *   Windows (MinGW-w64):
 *     gcc cyber_man.c -o cyber_man.exe -std=c99 -O2 -lraylib -lopengl32 -lgdi32 -lwinmm
 *   Linux:
 *     gcc cyber_man.c -o cyber_man -std=c99 -O2 -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
 *   macOS:
 *     clang cyber_man.c -o cyber_man -std=c99 -O2 -lraylib \
 *           -framework IOKit -framework Cocoa -framework OpenGL
 *
 * Code conventions used in this file
 *   - snake_case for every identifier we define (UPPER_SNAKE_CASE for macros
 *     and enum values, `_type` suffix for typedef names).
 *   - No magic numbers: every tunable value is a #define. Only 0, 1 and -1
 *     appear literally, where they carry an obvious structural meaning
 *     (loop starts, "next / previous", array bases, "no value").
 *   - C has no references, so "pass by reference" is expressed with pointers.
 *     Read-only data is passed as `const T *const`, mutable data as `T *const`.
 *   - Everything that can be const is const.
 *   - All sizes are derived from TILE_SIZE_PIXELS. Lower it if the window is
 *     too tall for your monitor.
 * ========================================================================== */

#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>

#include "raylib.h"

#if defined(PL_GAME_MODULE_BUILDING)
#include "petelib_game_module.h"
#endif

/* ============================================================================
 * CONFIGURATION: WINDOW AND LAYOUT
 * ========================================================================== */

#define WINDOW_TITLE_TEXT "CYBER-MAN 2077"
#define TARGET_FRAMES_PER_SECOND 60
#define MAX_FRAME_DELTA_SECONDS 0.05f

#define TILE_SIZE_PIXELS 28
#define TILE_SIZE_PIXELS_FLOAT ((float)TILE_SIZE_PIXELS)
#define MAZE_COLUMN_COUNT 19
#define MAZE_ROW_COUNT 21
#define MAZE_WIDTH_PIXELS (MAZE_COLUMN_COUNT * TILE_SIZE_PIXELS)
#define MAZE_HEIGHT_PIXELS (MAZE_ROW_COUNT * TILE_SIZE_PIXELS)

#define WINDOW_SIDE_MARGIN_PIXELS 40
#define WINDOW_SIDE_COUNT 2
#define HUD_TOP_HEIGHT_PIXELS 88
#define HUD_BOTTOM_HEIGHT_PIXELS 56
#define WINDOW_WIDTH_PIXELS (MAZE_WIDTH_PIXELS + WINDOW_SIDE_COUNT * WINDOW_SIDE_MARGIN_PIXELS)
#define WINDOW_HEIGHT_PIXELS (HUD_TOP_HEIGHT_PIXELS + MAZE_HEIGHT_PIXELS + HUD_BOTTOM_HEIGHT_PIXELS)
#define MAZE_ORIGIN_X_PIXELS WINDOW_SIDE_MARGIN_PIXELS
#define MAZE_ORIGIN_Y_PIXELS HUD_TOP_HEIGHT_PIXELS

/* Tunnel (wrap-around corridor) location inside the maze template below. */
#define TUNNEL_ROW_INDEX 9
#define TUNNEL_LEFT_LAST_COLUMN 3
#define TUNNEL_RIGHT_FIRST_COLUMN 15

/* Tile where the "READY!" / "GAME OVER" banners are centered. */
#define BANNER_TILE_COLUMN 9
#define BANNER_TILE_ROW 11

/* ============================================================================
 * CONFIGURATION: MAZE TEMPLATE CHARACTERS
 * ========================================================================== */

#define MAZE_CHAR_WALL '#'
#define MAZE_CHAR_PELLET '.'
#define MAZE_CHAR_POWER_PELLET 'o'
#define MAZE_CHAR_EMPTY ' '
#define MAZE_CHAR_GHOST_DOOR '-'
#define MAZE_CHAR_PLAYER_SPAWN 'P'
#define MAZE_CHAR_BLINKY_SPAWN 'R'
#define MAZE_CHAR_PINKY_SPAWN 'M'
#define MAZE_CHAR_INKY_SPAWN 'C'
#define MAZE_CHAR_CLYDE_SPAWN 'Y'

/* ============================================================================
 * CONFIGURATION: GAMEPLAY RULES
 * ========================================================================== */

#define INITIAL_LIFE_COUNT 3
#define EXTRA_LIFE_SCORE_THRESHOLD_POINTS 10000
#define PELLET_SCORE_POINTS 10
#define POWER_PELLET_SCORE_POINTS 50
#define GHOST_EATEN_BASE_SCORE_POINTS 200
#define GHOST_EATEN_SCORE_MULTIPLIER 2
#define GHOST_EATEN_MAX_SCORE_POINTS 1600

/* Speeds are expressed in tiles per second. */
#define PLAYER_BASE_SPEED_TILES_PER_SECOND 7.5f
#define GHOST_BASE_SPEED_TILES_PER_SECOND 7.0f
#define GHOST_FRIGHTENED_SPEED_TILES_PER_SECOND 4.5f
#define GHOST_TUNNEL_SPEED_TILES_PER_SECOND 3.5f
#define GHOST_EATEN_SPEED_TILES_PER_SECOND 14.0f
#define GHOST_LEAVING_SPEED_TILES_PER_SECOND 4.0f
#define LEVEL_SPEED_BONUS_PER_LEVEL 0.04f
#define LEVEL_SPEED_BONUS_MAX 0.40f

/* Phase durations. */
#define READY_PHASE_DURATION_SECONDS 2.5f
#define PLAYER_DEATH_DURATION_SECONDS 1.8f
#define LEVEL_COMPLETE_DURATION_SECONDS 2.2f
#define LEVEL_COMPLETE_FLASH_RATE_HZ 6.0f

/* Frightened ("power pellet") mode. */
#define FRIGHTENED_BASE_DURATION_SECONDS 6.0f
#define FRIGHTENED_DECREASE_PER_LEVEL_SECONDS 0.5f
#define FRIGHTENED_MINIMUM_DURATION_SECONDS 1.5f
#define FRIGHTENED_WARNING_DURATION_SECONDS 2.0f
#define FRIGHTENED_WARNING_FLASH_RATE_HZ 5.0f

/* How long each ghost waits inside the house before leaving. */
#define PINKY_RELEASE_DELAY_SECONDS 1.0f
#define INKY_RELEASE_DELAY_SECONDS 4.0f
#define CLYDE_RELEASE_DELAY_SECONDS 7.0f

/* Scatter / chase schedule. */
#define MODE_SCHEDULE_ENTRY_COUNT 8
#define SCATTER_LONG_DURATION_SECONDS 7.0f
#define SCATTER_SHORT_DURATION_SECONDS 5.0f
#define CHASE_DURATION_SECONDS 20.0f
#define MODE_DURATION_INFINITE_SECONDS 1.0e9f

/* Ghost targeting parameters. */
#define PINKY_LOOKAHEAD_TILES 4
#define INKY_PIVOT_LOOKAHEAD_TILES 2
#define INKY_VECTOR_DOUBLING_FACTOR 2
#define CLYDE_SHY_DISTANCE_TILES 8
#define COLLISION_DISTANCE_TILES 0.65f

/* Floating score popups. */
#define MAX_SCORE_POPUP_COUNT 8
#define SCORE_POPUP_DURATION_SECONDS 1.0f
#define SCORE_POPUP_RISE_PIXELS_PER_SECOND 40.0f

/* ============================================================================
 * CONFIGURATION: MATH HELPERS
 * ========================================================================== */

#define ONE_HALF 0.5f
#define RADIUS_TO_DIAMETER_FACTOR 2.0f
#define FULL_CIRCLE_DEGREES 360.0f
#define ANGLE_RIGHT_DEGREES 0.0f
#define ANGLE_DOWN_DEGREES 90.0f
#define ANGLE_LEFT_DEGREES 180.0f
#define ANGLE_UP_DEGREES 270.0f
#define TEXT_CENTER_DIVISOR 2

/* Integer hash constants (used for the procedural skyline). */
#define HASH_MULTIPLIER_ONE 2246822519u
#define HASH_MULTIPLIER_TWO 3266489917u
#define HASH_SHIFT_BITS 15
#define HASH_WINDOW_X_SALT 374761393u
#define HASH_WINDOW_Y_SALT 668265263u

/* ============================================================================
 * CONFIGURATION: COLORS (CYBERPUNK PALETTE)
 * ========================================================================== */

#define COLOR_BACKGROUND_TOP CLITERAL(Color) \
    { \
     8, 2, 28, 255 \
    }
#define COLOR_BACKGROUND_BOTTOM CLITERAL(Color) \
    { \
     30, 4, 58, 255 \
    }
#define COLOR_MAZE_FLOOR CLITERAL(Color) \
    { \
     3, 1, 12, 255 \
    }
#define COLOR_WALL_FILL CLITERAL(Color) \
    { \
     14, 8, 38, 255 \
    }
#define COLOR_SKYLINE_BUILDING CLITERAL(Color) \
    { \
     12, 6, 34, 255 \
    }
#define COLOR_SCANLINE CLITERAL(Color) \
    { \
     0, 0, 0, 255 \
    }
#define COLOR_NEON_CYAN CLITERAL(Color) \
    { \
     0, 238, 255, 255 \
    }
#define COLOR_NEON_MAGENTA CLITERAL(Color) \
    { \
     255, 30, 190, 255 \
    }
#define COLOR_NEON_YELLOW CLITERAL(Color) \
    { \
     255, 238, 40, 255 \
    }
#define COLOR_NEON_RED CLITERAL(Color) \
    { \
     255, 45, 70, 255 \
    }
#define COLOR_NEON_ORANGE CLITERAL(Color) \
    { \
     255, 150, 30, 255 \
    }
#define COLOR_NEON_PURPLE CLITERAL(Color) \
    { \
     150, 70, 255, 255 \
    }
#define COLOR_NEON_WHITE CLITERAL(Color) \
    { \
     235, 250, 255, 255 \
    }
#define COLOR_FRIGHTENED_BODY CLITERAL(Color) \
    { \
     30, 50, 255, 255 \
    }
#define COLOR_FRIGHTENED_FACE CLITERAL(Color) \
    { \
     255, 220, 200, 255 \
    }
#define COLOR_PUPIL CLITERAL(Color) \
    { \
     20, 20, 140, 255 \
    }
#define COLOR_HUD_HINT CLITERAL(Color) \
    { \
     140, 120, 200, 255 \
    }
#define COLOR_OVERLAY_DIM CLITERAL(Color) \
    { \
     2, 0, 10, 255 \
    }

/* ============================================================================
 * CONFIGURATION: DRAWING PARAMETERS
 * ========================================================================== */

/* Background grid and skyline. */
#define GRID_SPACING_PIXELS TILE_SIZE_PIXELS
#define GRID_SPACING_PIXELS_FLOAT TILE_SIZE_PIXELS_FLOAT
#define GRID_SCROLL_SPEED_PIXELS_PER_SECOND 18.0f
#define GRID_LINE_ALPHA 0.16f
#define SKYLINE_MIN_BUILDING_WIDTH_PIXELS 18
#define SKYLINE_BUILDING_WIDTH_VARIATION 26
#define SKYLINE_MIN_BUILDING_HEIGHT_PIXELS 12
#define SKYLINE_BUILDING_HEIGHT_VARIATION 30
#define SKYLINE_HEIGHT_HASH_SHIFT 8
#define SKYLINE_ROOF_LINE_ALPHA 0.55f
#define SKYLINE_WINDOW_SIZE_PIXELS 3
#define SKYLINE_WINDOW_STEP_PIXELS 7
#define SKYLINE_WINDOW_MARGIN_PIXELS 4
#define SKYLINE_WINDOW_LIT_DIVISOR 7u
#define SKYLINE_WINDOW_LIT_THRESHOLD 2u
#define SKYLINE_WINDOW_BLINK_DIVISOR 11u
#define SKYLINE_WINDOW_BLINK_RATE_HZ 1.5f
#define SKYLINE_WINDOW_ALPHA 0.75f

/* Walls. */
#define WALL_GLOW_OUTER_THICKNESS_PIXELS 7.0f
#define WALL_GLOW_OUTER_ALPHA 0.10f
#define WALL_GLOW_MID_THICKNESS_PIXELS 4.0f
#define WALL_GLOW_MID_ALPHA 0.25f
#define WALL_CORE_THICKNESS_PIXELS 2.0f
#define WALL_PULSE_SPEED 2.0f
#define WALL_PULSE_MIN_BRIGHTNESS 0.78f
#define GHOST_DOOR_THICKNESS_PIXELS 4.0f
#define GHOST_DOOR_INSET_PIXELS 3.0f
#define GHOST_DOOR_PULSE_SPEED 5.0f
#define GHOST_DOOR_MIN_ALPHA 0.5f

/* Pellets. */
#define PELLET_RADIUS_TILE_FRACTION 0.10f
#define PELLET_GLOW_RADIUS_FACTOR 2.6f
#define PELLET_GLOW_ALPHA 0.25f
#define POWER_PELLET_RADIUS_TILE_FRACTION 0.26f
#define POWER_PELLET_PULSE_AMPLITUDE_FRACTION 0.06f
#define POWER_PELLET_PULSE_SPEED 7.0f
#define POWER_PELLET_GLOW_RADIUS_FACTOR 2.2f
#define POWER_PELLET_GLOW_ALPHA 0.35f

/* Glow helper. */
#define GLOW_LAYER_COUNT 4
#define GLOW_MAX_SPREAD_PIXELS 10.0f
#define GLOW_BASE_ALPHA 0.30f

/* Player. */
#define PLAYER_RADIUS_TILE_FRACTION 0.42f
#define PLAYER_CIRCLE_SEGMENTS 40
#define PLAYER_MAX_MOUTH_HALF_ANGLE_DEGREES 42.0f
#define PLAYER_MOUTH_RADIANS_PER_TILE 9.0f
#define PLAYER_GLOW_INTENSITY 1.0f
#define PLAYER_INITIAL_DIRECTION DIRECTION_LEFT
#define PLAYER_TRAIL_LENGTH 10
#define PLAYER_TRAIL_SAMPLE_INTERVAL_SECONDS 0.022f
#define PLAYER_TRAIL_START_ALPHA 0.45f
#define PLAYER_TRAIL_RADIUS_SCALE 0.8f
#define DEATH_FINAL_MOUTH_ANGLE_DEGREES 180.0f
#define DEATH_RING_MAX_EXTRA_RADIUS_PIXELS 46.0f
#define DEATH_RING_THICKNESS_PIXELS 3.0f
#define DEATH_RING_SEGMENTS 48
#define DEATH_ANIMATION_END_PROGRESS 0.985f

/* Ghosts. */
#define GHOST_INITIAL_DIRECTION DIRECTION_LEFT
#define GHOST_RADIUS_TILE_FRACTION 0.44f
#define GHOST_HEAD_SEGMENTS 32
#define GHOST_SKIRT_HEIGHT_FACTOR 0.62f
#define GHOST_SCALLOP_COUNT 3
#define GHOST_SCALLOP_WIGGLE_PIXELS 1.5f
#define GHOST_SCALLOP_WIGGLE_SPEED 12.0f
#define GHOST_SCALLOP_WIGGLE_PHASE_STEP 2.1f
#define GHOST_GLOW_INTENSITY 0.9f
#define GHOST_HOLOGRAM_LINE_COUNT 3
#define GHOST_HOLOGRAM_LINE_SPACING_FACTOR 0.45f
#define GHOST_HOLOGRAM_LINE_ALPHA 0.30f
#define GHOST_HOUSE_BOB_SPEED 6.0f
#define GHOST_HOUSE_BOB_AMPLITUDE_PIXELS 2.5f
#define GHOST_EYE_SPACING_FACTOR 0.38f
#define GHOST_EYE_HEIGHT_FACTOR 0.22f
#define GHOST_EYE_RADIUS_FACTOR 0.30f
#define GHOST_PUPIL_RADIUS_FACTOR 0.15f
#define GHOST_PUPIL_OFFSET_FACTOR 0.14f
#define FRIGHTENED_EYE_RADIUS_FACTOR 0.12f
#define FRIGHTENED_MOUTH_SEGMENT_COUNT 6
#define FRIGHTENED_MOUTH_HALF_WIDTH_FACTOR 0.60f
#define FRIGHTENED_MOUTH_HEIGHT_FACTOR 0.40f
#define FRIGHTENED_MOUTH_AMPLITUDE_FACTOR 0.14f
#define FRIGHTENED_MOUTH_LINE_THICKNESS_PIXELS 1.6f
#define ZIGZAG_PERIOD 2

/* Overlays and HUD. */
#define TEXT_GLOW_OFFSET_PIXELS 1
#define TEXT_GLOW_ALPHA 0.35f
#define TITLE_GLITCH_OFFSET_PIXELS 3
#define TITLE_GLITCH_JITTER_RATE_HZ 9.0f
#define TITLE_GLITCH_JITTER_EXTRA_PIXELS 4
#define TITLE_GLITCH_BURST_THRESHOLD 0.92f
#define TITLE_GLITCH_NOISE_RATE_HZ 3.0f
#define TITLE_BLINK_RATE_HZ 1.6f
#define TITLE_OVERLAY_ALPHA 0.80f
#define TITLE_MAIN_FONT_SIZE 54
#define TITLE_SUBTITLE_FONT_SIZE 34
#define TITLE_PROMPT_FONT_SIZE 20
#define TITLE_INFO_FONT_SIZE 16
#define TITLE_MAIN_Y_FRACTION 0.20f
#define TITLE_SUBTITLE_Y_OFFSET_PIXELS 64
#define TITLE_PROMPT_Y_OFFSET_PIXELS 190
#define TITLE_INFO_Y_OFFSET_PIXELS 40
#define TITLE_INFO_LINE_SPACING_PIXELS 26
#define BANNER_FONT_SIZE 26
#define BANNER_PADDING_PIXELS 10
#define BANNER_PADDING_SIDE_COUNT 2
#define TITLE_INFO_THIRD_LINE_INDEX 2
#define BANNER_PLATE_ALPHA 0.85f
#define BANNER_SUBTEXT_FONT_SIZE 16
#define BANNER_SUBTEXT_OFFSET_PIXELS 34
#define HUD_LABEL_FONT_SIZE 14
#define HUD_VALUE_FONT_SIZE 24
#define HUD_LABEL_Y_PIXELS 8
#define HUD_VALUE_Y_PIXELS 24
#define HUD_SIDE_PADDING_PIXELS 8
#define HUD_HINT_FONT_SIZE 14
#define HUD_BOTTOM_ICON_RADIUS_PIXELS 9.0f
#define HUD_BOTTOM_ICON_SPACING_PIXELS 26
#define HUD_BOTTOM_ICON_MOUTH_DEGREES 32.0f
#define HUD_BOTTOM_CENTER_Y_OFFSET_PIXELS 28
#define HUD_BOTTOM_HINT_Y_OFFSET_PIXELS 20
#define POPUP_FONT_SIZE 16
#define PAUSE_OVERLAY_ALPHA 0.65f

/* Post processing. */
#define SCANLINE_SPACING_PIXELS 3
#define SCANLINE_THICKNESS_PIXELS 1
#define SCANLINE_ALPHA 0.20f
#define VIGNETTE_WIDTH_PIXELS 60
#define VIGNETTE_ALPHA 0.55f

/* ============================================================================
 * TYPES
 * ========================================================================== */

/* The order UP, LEFT, DOWN, RIGHT is also the classic ghost tie-break order. */
typedef enum
{
    DIRECTION_NONE = 0,
    DIRECTION_UP,
    DIRECTION_LEFT,
    DIRECTION_DOWN,
    DIRECTION_RIGHT,
    DIRECTION_COUNT
}
direction_type;

typedef enum
{
    TILE_EMPTY = 0,
    TILE_WALL,
    TILE_PELLET,
    TILE_POWER_PELLET,
    TILE_GHOST_DOOR
}
tile_type;

typedef enum
{
    GHOST_IDENTITY_BLINKY = 0, /* red:     chases the player directly      */
    GHOST_IDENTITY_PINKY,      /* magenta: ambushes ahead of the player    */
    GHOST_IDENTITY_INKY,       /* cyan:    flanks using Blinky as a pivot  */
    GHOST_IDENTITY_CLYDE,      /* orange:  chases, but gets shy up close   */
    GHOST_IDENTITY_COUNT
}
ghost_identity_type;

typedef enum
{
    GHOST_STATE_IN_HOUSE = 0,  /* waiting (bobbing) inside the house       */
    GHOST_STATE_LEAVING_HOUSE, /* walking out through the door             */
    GHOST_STATE_SCATTER,       /* heading for its home corner              */
    GHOST_STATE_CHASE,         /* hunting the player                       */
    GHOST_STATE_FRIGHTENED,    /* blue, random movement, edible            */
    GHOST_STATE_EATEN          /* eyes only, racing back to the house      */
}
ghost_state_type;

typedef enum
{
    GHOST_MODE_SCATTER = 0,
    GHOST_MODE_CHASE
}
ghost_mode_type;

typedef enum
{
    GAME_PHASE_TITLE = 0,
    GAME_PHASE_READY,
    GAME_PHASE_PLAYING,
    GAME_PHASE_PLAYER_DYING,
    GAME_PHASE_LEVEL_COMPLETE,
    GAME_PHASE_GAME_OVER
}
game_phase_type;

typedef enum
{
    ALIGN_LEFT = 0,
    ALIGN_CENTER,
    ALIGN_RIGHT
}
text_alignment_type;

typedef struct
{
    int column;
    int row;
}
tile_position_type;

/* Shared movement state: an actor sits on `tile` and is `move_progress`
 * (0..1) of the way to the neighbouring tile in `current_direction`. */
typedef struct
{
    tile_position_type tile;
    direction_type current_direction;
    float move_progress;
}
actor_type;

typedef struct
{
    actor_type actor;
    direction_type desired_direction; /* buffered steering input          */
    direction_type facing_direction;  /* last direction actually moved in */
    float mouth_phase_radians;
    float trail_sample_timer_seconds;
    Vector2 trail_positions[PLAYER_TRAIL_LENGTH];
}
player_type;

typedef struct
{
    actor_type actor;
    ghost_identity_type identity;
    ghost_state_type state;
    float release_timer_seconds;
    bool is_reverse_pending;
}
ghost_type;

typedef struct
{
    Vector2 position_pixels;
    int points;
    float remaining_seconds;
}
score_popup_type;

typedef struct
{
    ghost_mode_type mode;
    float duration_seconds;
}
mode_schedule_entry_type;

typedef struct
{
    tile_type maze_tiles[MAZE_ROW_COUNT][MAZE_COLUMN_COUNT];
    int remaining_pellet_count;

    tile_position_type player_spawn_tile;
    tile_position_type ghost_spawn_tiles[GHOST_IDENTITY_COUNT];
    tile_position_type ghost_house_center_tile;
    tile_position_type ghost_house_exit_tile;

    player_type player;
    ghost_type ghosts[GHOST_IDENTITY_COUNT];

    game_phase_type phase;
    float phase_timer_seconds;
    bool is_paused;

    ghost_mode_type global_ghost_mode;
    int mode_schedule_index;
    float mode_timer_seconds;
    float frightened_timer_seconds;
    int next_ghost_eaten_score_points;

    int score_points;
    int high_score_points;
    int lives_remaining;
    int level_number;
    bool is_extra_life_awarded;

    score_popup_type score_popups[MAX_SCORE_POPUP_COUNT];
    float animation_clock_seconds;
}
game_state_type;

/* ============================================================================
 * STATIC DATA TABLES
 * ========================================================================== */

/* Maze layout. Every row must be exactly MAZE_COLUMN_COUNT characters wide.
 *   '#' wall      '.' pellet      'o' power pellet   ' ' empty floor
 *   '-' ghost door   'P' player spawn
 *   'R','M','C','Y' spawn tiles of Blinky, Pinky, Inky and Clyde
 * Row 9 is the wrap-around tunnel. */
static const char *const maze_template_rows[MAZE_ROW_COUNT] =
{
    "###################", "#........#........#", "#o##.###.#.###.##o#", "#.................#",
    "#.##.#.#####.#.##.#", "#....#...#...#....#", "####.### # ###.####", "####.#   R   #.####",
    "####.# ##-## #.####", "    .  #CMY#  .    ", "####.# ##### #.####", "####.#       #.####",
    "####.# ##### #.####", "#........#........#", "#.##.###.#.###.##.#", "#o.#.....P.....#.o#",
    "##.#.#.#####.#.#.##", "#....#...#...#....#", "#.######.#.######.#", "#.................#",
    "###################"
}
;

/* Indexed by direction_type. */
static const int direction_column_deltas[DIRECTION_COUNT] =
{
    0, 0, -1, 0, 1
}
;
static const int direction_row_deltas[DIRECTION_COUNT] =
{
    0, -1, 0, 1, 0
}
;

static const direction_type opposite_directions[DIRECTION_COUNT] =
{
    DIRECTION_NONE, DIRECTION_DOWN,
                                                                     DIRECTION_RIGHT, DIRECTION_UP,
                                                                     DIRECTION_LEFT
                                                                     }
                                                                     ;

static const float direction_facing_angles_degrees[DIRECTION_COUNT] =
{
    ANGLE_RIGHT_DEGREES, ANGLE_UP_DEGREES, ANGLE_LEFT_DEGREES, ANGLE_DOWN_DEGREES,
    ANGLE_RIGHT_DEGREES
}
;

static const float ghost_release_delays_seconds[GHOST_IDENTITY_COUNT] =
{
    [GHOST_IDENTITY_BLINKY] = 0.0f,
    [GHOST_IDENTITY_PINKY] = PINKY_RELEASE_DELAY_SECONDS,
    [GHOST_IDENTITY_INKY] = INKY_RELEASE_DELAY_SECONDS,
    [GHOST_IDENTITY_CLYDE] = CLYDE_RELEASE_DELAY_SECONDS
}
;

/* The last entry never expires, so the game ends in permanent chase mode. */
static const mode_schedule_entry_type mode_schedule[MODE_SCHEDULE_ENTRY_COUNT] =
{
    {
        GHOST_MODE_SCATTER, SCATTER_LONG_DURATION_SECONDS
    }
    ,
    {
        GHOST_MODE_CHASE, CHASE_DURATION_SECONDS
    }
    ,
    {
        GHOST_MODE_SCATTER, SCATTER_LONG_DURATION_SECONDS
    }
    ,
    {
        GHOST_MODE_CHASE, CHASE_DURATION_SECONDS
    }
    ,
    {
        GHOST_MODE_SCATTER, SCATTER_SHORT_DURATION_SECONDS
    }
    ,
    {
        GHOST_MODE_CHASE, CHASE_DURATION_SECONDS
    }
    ,
    {
        GHOST_MODE_SCATTER, SCATTER_SHORT_DURATION_SECONDS
    }
    ,
    {
        GHOST_MODE_CHASE, MODE_DURATION_INFINITE_SECONDS
    }
}
;

/* ============================================================================
 * GENERIC MATH / UTILITY HELPERS
 * ========================================================================== */

/* Linear interpolation between two floats. */
static float lerp_float(const float start_value, const float end_value, const float blend_factor)
{
    return start_value + (end_value - start_value) * blend_factor;
}

/* Component-wise linear interpolation between two colors. */
static Color lerp_color(const Color start_color, const Color end_color, const float blend_factor)
{
    return CLITERAL(
        Color)
        {
            (unsigned char)lerp_float((float)start_color.r, (float)end_color.r, blend_factor),
                (unsigned char)lerp_float((float)start_color.g, (float)end_color.g, blend_factor),
                (unsigned char)lerp_float((float)start_color.b, (float)end_color.b, blend_factor),
                (unsigned char)lerp_float((float)start_color.a, (float)end_color.a, blend_factor)
                }
                ;
}

/* Wraps a column index so the tunnel connects the left and right edges. */
static int wrap_column_index(const int column_index)
{
    const int wrapped_column_index = column_index % MAZE_COLUMN_COUNT;
    return (wrapped_column_index < 0) ? (wrapped_column_index + MAZE_COLUMN_COUNT)
                                      : wrapped_column_index;
}

/* Cheap integer hash used to generate a stable pseudo-random skyline. */
static unsigned int hash_unsigned(const unsigned int input_value)
{
    unsigned int mixed_value = input_value * HASH_MULTIPLIER_ONE;
    mixed_value ^= mixed_value >> HASH_SHIFT_BITS;
    mixed_value *= HASH_MULTIPLIER_TWO;
    mixed_value ^= mixed_value >> HASH_SHIFT_BITS;
    return mixed_value;
}

/* Square wave: true for the first half of every period. Used for blinking. */
static bool is_flash_on(const float time_seconds, const float rate_hz)
{
    return fmodf(time_seconds * rate_hz, 1.0f) < ONE_HALF;
}

/* ============================================================================
 * TILE HELPERS
 * ========================================================================== */

static bool is_same_tile(const tile_position_type first_tile, const tile_position_type second_tile)
{
    return (first_tile.column == second_tile.column) && (first_tile.row == second_tile.row);
}

/* Neighbouring tile one step away; the column wraps through the tunnel. */
static tile_position_type get_neighbor_tile_wrapped(const tile_position_type origin_tile,
                                                    const direction_type direction)
{
    tile_position_type neighbor_tile;
    neighbor_tile.column =
        wrap_column_index(origin_tile.column + direction_column_deltas[direction]);
    neighbor_tile.row = origin_tile.row + direction_row_deltas[direction];
    return neighbor_tile;
}

/* Tile `step_count` steps away WITHOUT wrapping (used for AI target tiles,
 * which are allowed to lie outside the maze). */
static tile_position_type get_tile_offset_in_direction(const tile_position_type origin_tile,
                                                       const direction_type direction,
                                                       const int step_count)
{
    tile_position_type offset_tile;
    offset_tile.column = origin_tile.column + direction_column_deltas[direction] * step_count;
    offset_tile.row = origin_tile.row + direction_row_deltas[direction] * step_count;
    return offset_tile;
}

static tile_type get_tile_type(const game_state_type *const game, const tile_position_type tile)
{
    if ((tile.row < 0) || (tile.row >= MAZE_ROW_COUNT))
    {
        return TILE_WALL;
    }
    return game->maze_tiles[tile.row][wrap_column_index(tile.column)];
}

/* Only ghosts that are entering or leaving the house may use the door. */
static bool is_tile_walkable(const game_state_type *const game, const tile_position_type tile,
                             const bool can_pass_ghost_door)
{
    const tile_type tile_kind = get_tile_type(game, tile);
    if (tile_kind == TILE_WALL)
    {
        return false;
    }
    if (tile_kind == TILE_GHOST_DOOR)
    {
        return can_pass_ghost_door;
    }
    return true;
}

static bool is_direction_open(const game_state_type *const game, const tile_position_type from_tile,
                              const direction_type direction, const bool can_pass_ghost_door)
{
    const tile_position_type neighbor_tile = get_neighbor_tile_wrapped(from_tile, direction);
    return is_tile_walkable(game, neighbor_tile, can_pass_ghost_door);
}

static bool is_tile_in_tunnel(const tile_position_type tile)
{
    return (tile.row == TUNNEL_ROW_INDEX) &&
           ((tile.column <= TUNNEL_LEFT_LAST_COLUMN) || (tile.column >= TUNNEL_RIGHT_FIRST_COLUMN));
}

/* True for walls and for anything outside the maze (so border walls get no
 * glowing outline on their outer side). */
static bool is_wall_or_outside(const game_state_type *const game, const int column_index,
                               const int row_index)
{
    if ((column_index < 0) || (column_index >= MAZE_COLUMN_COUNT) || (row_index < 0) ||
        (row_index >= MAZE_ROW_COUNT))
    {
        return true;
    }
    return game->maze_tiles[row_index][column_index] == TILE_WALL;
}

/* ============================================================================
 * ACTOR HELPERS (movement math shared by the player and the ghosts)
 * ========================================================================== */

/* Actor center in tile units, measured from the maze's top-left corner. May
 * lie slightly outside [0, MAZE_COLUMN_COUNT) while crossing the tunnel. */
static Vector2 get_actor_position_in_tiles(const actor_type *const actor)
{
    Vector2 position_in_tiles;
    position_in_tiles.x =
        (float)actor->tile.column + ONE_HALF +
        (float)direction_column_deltas[actor->current_direction] * actor->move_progress;
    position_in_tiles.y =
        (float)actor->tile.row + ONE_HALF +
        (float)direction_row_deltas[actor->current_direction] * actor->move_progress;
    return position_in_tiles;
}

/* Converts a position in tile units to screen pixels. */
static Vector2 tile_units_to_pixels(const Vector2 position_in_tiles)
{
    Vector2 position_in_pixels;
    position_in_pixels.x =
        (float)MAZE_ORIGIN_X_PIXELS + position_in_tiles.x * TILE_SIZE_PIXELS_FLOAT;
    position_in_pixels.y =
        (float)MAZE_ORIGIN_Y_PIXELS + position_in_tiles.y * TILE_SIZE_PIXELS_FLOAT;
    return position_in_pixels;
}

static Vector2 get_tile_center_pixels(const tile_position_type tile)
{
    const Vector2 center_in_tiles =
    {
        (float)tile.column + ONE_HALF, (float)tile.row + ONE_HALF
    }
    ;
    return tile_units_to_pixels(center_in_tiles);
}

static Vector2 get_actor_center_pixels(const actor_type *const actor)
{
    return tile_units_to_pixels(get_actor_position_in_tiles(actor));
}

/* The tile the actor is closest to right now (used for pellet pickup). */
static tile_position_type get_actor_nearest_tile(const actor_type *const actor)
{
    if ((actor->current_direction != DIRECTION_NONE) && (actor->move_progress >= ONE_HALF))
    {
        return get_neighbor_tile_wrapped(actor->tile, actor->current_direction);
    }
    return actor->tile;
}

/* Euclidean distance in tiles, taking the tunnel wrap into account. */
static float get_actor_distance_in_tiles(const actor_type *const first_actor,
                                         const actor_type *const second_actor)
{
    const Vector2 first_position = get_actor_position_in_tiles(first_actor);
    const Vector2 second_position = get_actor_position_in_tiles(second_actor);
    const float direct_horizontal_distance = fabsf(first_position.x - second_position.x);
    const float wrapped_horizontal_distance = (float)MAZE_COLUMN_COUNT - direct_horizontal_distance;
    const float horizontal_distance = (wrapped_horizontal_distance < direct_horizontal_distance)
                                          ? wrapped_horizontal_distance
                                          : direct_horizontal_distance;
    const float vertical_distance = first_position.y - second_position.y;
    return sqrtf(horizontal_distance * horizontal_distance + vertical_distance * vertical_distance);
}

/* Moves the actor toward the next tile center, spending from the distance
 * budget. Returns true when the actor lands exactly on a new tile center
 * (the caller then makes its steering decision); false when the budget ran
 * out mid-tile. The actor must have a direction other than DIRECTION_NONE. */
static bool advance_actor_until_tile_center(actor_type *const actor,
                                            float *const distance_budget_tiles)
{
    const float distance_to_next_tile = 1.0f - actor->move_progress;

    if (*distance_budget_tiles < distance_to_next_tile)
    {
        actor->move_progress += *distance_budget_tiles;
        *distance_budget_tiles = 0.0f;
        return false;
    }

    *distance_budget_tiles -= distance_to_next_tile;
    actor->tile = get_neighbor_tile_wrapped(actor->tile, actor->current_direction);
    actor->move_progress = 0.0f;
    return true;
}

/* Instantly turns the actor around between two tile centers without any
 * visual jump: the "from" and "to" tiles swap and the progress is mirrored. */
static void reverse_actor_mid_tile(actor_type *const actor)
{
    if (actor->current_direction == DIRECTION_NONE)
    {
        return;
    }
    actor->tile = get_neighbor_tile_wrapped(actor->tile, actor->current_direction);
    actor->move_progress = 1.0f - actor->move_progress;
    actor->current_direction = opposite_directions[actor->current_direction];
}

/* ============================================================================
 * SCORE, SPEED AND TIMING HELPERS
 * ========================================================================== */

static ghost_state_type get_ghost_state_for_mode(const ghost_mode_type mode)
{
    return (mode == GHOST_MODE_CHASE) ? GHOST_STATE_CHASE : GHOST_STATE_SCATTER;
}

/* Ghosts in these states roam the maze and can be affected by mode changes. */
static bool is_ghost_state_roaming(const ghost_state_type state)
{
    return (state == GHOST_STATE_SCATTER) || (state == GHOST_STATE_CHASE) ||
           (state == GHOST_STATE_FRIGHTENED);
}

/* Speed multiplier that grows slowly with the level number. */
static float get_level_speed_multiplier(const int level_number)
{
    const float level_bonus = LEVEL_SPEED_BONUS_PER_LEVEL * (float)(level_number - 1);
    const float capped_bonus =
        (level_bonus > LEVEL_SPEED_BONUS_MAX) ? LEVEL_SPEED_BONUS_MAX : level_bonus;
    return 1.0f + capped_bonus;
}

static float get_frightened_duration_seconds(const int level_number)
{
    const float duration_seconds =
        FRIGHTENED_BASE_DURATION_SECONDS -
        FRIGHTENED_DECREASE_PER_LEVEL_SECONDS * (float)(level_number - 1);
    return (duration_seconds < FRIGHTENED_MINIMUM_DURATION_SECONDS)
               ? FRIGHTENED_MINIMUM_DURATION_SECONDS
               : duration_seconds;
}

static void add_score_points(game_state_type *const game, const int points)
{
    game->score_points += points;

    if (game->score_points > game->high_score_points)
    {
        game->high_score_points = game->score_points;
    }
    if (!game->is_extra_life_awarded && (game->score_points >= EXTRA_LIFE_SCORE_THRESHOLD_POINTS))
    {
        game->is_extra_life_awarded = true;
        game->lives_remaining += 1;
    }
}

/* Shows a short-lived floating number (e.g. the 200 / 400 / 800 ghost chain). */
static void spawn_score_popup(game_state_type *const game, const Vector2 position_pixels,
                              const int points)
{
    score_popup_type *free_slot = &game->score_popups[0];

    for (int popup_index = 0; popup_index < MAX_SCORE_POPUP_COUNT; ++popup_index)
    {
        if (game->score_popups[popup_index].remaining_seconds <= 0.0f)
        {
            free_slot = &game->score_popups[popup_index];
            break;
        }
    }

    free_slot->position_pixels = position_pixels;
    free_slot->points = points;
    free_slot->remaining_seconds = SCORE_POPUP_DURATION_SECONDS;
}

static void update_score_popups(game_state_type *const game, const float delta_seconds)
{
    for (int popup_index = 0; popup_index < MAX_SCORE_POPUP_COUNT; ++popup_index)
    {
        score_popup_type *const popup = &game->score_popups[popup_index];
        if (popup->remaining_seconds > 0.0f)
        {
            popup->remaining_seconds -= delta_seconds;
            popup->position_pixels.y -= SCORE_POPUP_RISE_PIXELS_PER_SECOND * delta_seconds;
        }
    }
}

/* ============================================================================
 * MAZE LOADING AND GAME RESET
 * ========================================================================== */

/* Fills the tile grid from the text template and records all spawn tiles. */
static void load_maze(game_state_type *const game)
{
    game->remaining_pellet_count = 0;

    for (int row_index = 0; row_index < MAZE_ROW_COUNT; ++row_index)
    {
        for (int column_index = 0; column_index < MAZE_COLUMN_COUNT; ++column_index)
        {
            const char template_character = maze_template_rows[row_index][column_index];
            const tile_position_type current_tile =
            {
                column_index, row_index
            }
            ;
            tile_type tile_kind = TILE_EMPTY;

            switch (template_character)
            {
            case MAZE_CHAR_WALL:
                tile_kind = TILE_WALL;
                break;
            case MAZE_CHAR_PELLET:
                tile_kind = TILE_PELLET;
                game->remaining_pellet_count += 1;
                break;
            case MAZE_CHAR_POWER_PELLET:
                tile_kind = TILE_POWER_PELLET;
                game->remaining_pellet_count += 1;
                break;
            case MAZE_CHAR_GHOST_DOOR:
                tile_kind = TILE_GHOST_DOOR;
                game->ghost_house_exit_tile.column = column_index;
                game->ghost_house_exit_tile.row = row_index - 1;
                break;
            case MAZE_CHAR_PLAYER_SPAWN:
                game->player_spawn_tile = current_tile;
                break;
            case MAZE_CHAR_BLINKY_SPAWN:
                game->ghost_spawn_tiles[GHOST_IDENTITY_BLINKY] = current_tile;
                break;
            case MAZE_CHAR_PINKY_SPAWN:
                game->ghost_spawn_tiles[GHOST_IDENTITY_PINKY] = current_tile;
                game->ghost_house_center_tile = current_tile;
                break;
            case MAZE_CHAR_INKY_SPAWN:
                game->ghost_spawn_tiles[GHOST_IDENTITY_INKY] = current_tile;
                break;
            case MAZE_CHAR_CLYDE_SPAWN:
                game->ghost_spawn_tiles[GHOST_IDENTITY_CLYDE] = current_tile;
                break;
            default:
                break;
            }

            game->maze_tiles[row_index][column_index] = tile_kind;
        }
    }
}

/* Restarts the scatter / chase schedule from the beginning. */
static void reset_global_mode(game_state_type *const game)
{
    game->mode_schedule_index = 0;
    game->global_ghost_mode = mode_schedule[0].mode;
    game->mode_timer_seconds = mode_schedule[0].duration_seconds;
    game->frightened_timer_seconds = 0.0f;
    game->next_ghost_eaten_score_points = GHOST_EATEN_BASE_SCORE_POINTS;
}

/* Puts the player and all ghosts back on their spawn tiles. */
static void reset_actors_to_spawn_positions(game_state_type *const game)
{
    player_type *const player = &game->player;

    player->actor.tile = game->player_spawn_tile;
    player->actor.current_direction = PLAYER_INITIAL_DIRECTION;
    player->actor.move_progress = 0.0f;
    player->desired_direction = PLAYER_INITIAL_DIRECTION;
    player->facing_direction = PLAYER_INITIAL_DIRECTION;
    player->mouth_phase_radians = 0.0f;
    player->trail_sample_timer_seconds = 0.0f;

    const Vector2 player_spawn_center = get_actor_center_pixels(&player->actor);
    for (int trail_index = 0; trail_index < PLAYER_TRAIL_LENGTH; ++trail_index)
    {
        player->trail_positions[trail_index] = player_spawn_center;
    }

    reset_global_mode(game);

    for (int ghost_index = 0; ghost_index < GHOST_IDENTITY_COUNT; ++ghost_index)
    {
        ghost_type *const ghost = &game->ghosts[ghost_index];

        ghost->identity = (ghost_identity_type)ghost_index;
        ghost->actor.tile = game->ghost_spawn_tiles[ghost_index];
        ghost->actor.move_progress = 0.0f;
        ghost->is_reverse_pending = false;
        ghost->release_timer_seconds = ghost_release_delays_seconds[ghost_index];

        if (ghost_index == GHOST_IDENTITY_BLINKY)
        {
            /* Blinky starts outside the house, already on patrol. */
            ghost->state = get_ghost_state_for_mode(game->global_ghost_mode);
            ghost->actor.current_direction = GHOST_INITIAL_DIRECTION;
        }
        else
        {
            ghost->state = GHOST_STATE_IN_HOUSE;
            ghost->actor.current_direction = DIRECTION_NONE;
        }
    }
}

static void begin_ready_phase(game_state_type *const game)
{
    game->phase = GAME_PHASE_READY;
    game->phase_timer_seconds = READY_PHASE_DURATION_SECONDS;
    game->is_paused = false;
}

/* Loads a fresh maze for the current level_number. */
static void start_new_level(game_state_type *const game)
{
    load_maze(game);
    reset_actors_to_spawn_positions(game);

    for (int popup_index = 0; popup_index < MAX_SCORE_POPUP_COUNT; ++popup_index)
    {
        game->score_popups[popup_index].remaining_seconds = 0.0f;
    }

    begin_ready_phase(game);
}

static void start_new_game(game_state_type *const game)
{
    game->score_points = 0;
    game->lives_remaining = INITIAL_LIFE_COUNT;
    game->level_number = 1;
    game->is_extra_life_awarded = false;
    start_new_level(game);
}

/* One-time setup. Loads the maze so the title screen has something to show. */
static void initialize_game_state(game_state_type *const game)
{
    game->high_score_points = 0;
    game->score_points = 0;
    game->lives_remaining = INITIAL_LIFE_COUNT;
    game->level_number = 1;
    game->animation_clock_seconds = 0.0f;
    load_maze(game);
    reset_actors_to_spawn_positions(game);
    game->phase = GAME_PHASE_TITLE;
}

/* ============================================================================
 * GHOST ARTIFICIAL INTELLIGENCE
 * ========================================================================== */

/* Each ghost retreats to its own corner while in scatter mode. */
static tile_position_type get_scatter_corner_tile(const ghost_identity_type identity)
{
    tile_position_type corner_tile;

    switch (identity)
    {
    case GHOST_IDENTITY_BLINKY:
        corner_tile.column = MAZE_COLUMN_COUNT - 2;
        corner_tile.row = 0;
        break;
    case GHOST_IDENTITY_PINKY:
        corner_tile.column = 1;
        corner_tile.row = 0;
        break;
    case GHOST_IDENTITY_INKY:
        corner_tile.column = MAZE_COLUMN_COUNT - 2;
        corner_tile.row = MAZE_ROW_COUNT - 1;
        break;
    case GHOST_IDENTITY_CLYDE:
    default:
        corner_tile.column = 1;
        corner_tile.row = MAZE_ROW_COUNT - 1;
        break;
    }
    return corner_tile;
}

/* Chase-mode target tile; this is what gives each ghost its personality. */
static tile_position_type get_chase_target_tile(const game_state_type *const game,
                                                const ghost_type *const ghost)
{
    const actor_type *const player_actor = &game->player.actor;
    const tile_position_type player_tile = player_actor->tile;
    const direction_type player_direction = (player_actor->current_direction != DIRECTION_NONE)
                                                ? player_actor->current_direction
                                                : game->player.facing_direction;

    switch (ghost->identity)
    {
    case GHOST_IDENTITY_PINKY:
        return get_tile_offset_in_direction(player_tile, player_direction, PINKY_LOOKAHEAD_TILES);

    case GHOST_IDENTITY_INKY:
    {
        /* Take the tile just ahead of the player, then double the vector
         * from Blinky to that tile. */
        const tile_position_type pivot_tile =
            get_tile_offset_in_direction(player_tile, player_direction, INKY_PIVOT_LOOKAHEAD_TILES);
        const tile_position_type blinky_tile = game->ghosts[GHOST_IDENTITY_BLINKY].actor.tile;
        tile_position_type target_tile;
        target_tile.column = blinky_tile.column +
                             (pivot_tile.column - blinky_tile.column) * INKY_VECTOR_DOUBLING_FACTOR;
        target_tile.row =
            blinky_tile.row + (pivot_tile.row - blinky_tile.row) * INKY_VECTOR_DOUBLING_FACTOR;
        return target_tile;
    }

    case GHOST_IDENTITY_CLYDE:
    {
        /* Chases from afar, but runs home once he gets too close. */
        const int column_difference = ghost->actor.tile.column - player_tile.column;
        const int row_difference = ghost->actor.tile.row - player_tile.row;
        const int distance_squared =
            column_difference * column_difference + row_difference * row_difference;
        const int shy_distance_squared = CLYDE_SHY_DISTANCE_TILES * CLYDE_SHY_DISTANCE_TILES;
        return (distance_squared > shy_distance_squared) ? player_tile
                                                         : get_scatter_corner_tile(ghost->identity);
    }

    case GHOST_IDENTITY_BLINKY:
    default:
        return player_tile;
    }
}

/* Breadth-first search outward from the house center. Returns the direction
 * that leads an eaten ghost home along the shortest path (the door counts as
 * walkable). Guarantees the eyes never get trapped by greedy steering. */
static direction_type choose_direction_toward_house_by_path(const game_state_type *const game,
                                                            const tile_position_type from_tile)
{
    enum
    {
        UNREACHED_DISTANCE = -1,
        QUEUE_CAPACITY = MAZE_ROW_COUNT * MAZE_COLUMN_COUNT
    }
    ;

    int distance_field[MAZE_ROW_COUNT][MAZE_COLUMN_COUNT];
    tile_position_type search_queue[QUEUE_CAPACITY];
    int queue_head_index = 0;
    int queue_tail_index = 0;

    for (int row_index = 0; row_index < MAZE_ROW_COUNT; ++row_index)
    {
        for (int column_index = 0; column_index < MAZE_COLUMN_COUNT; ++column_index)
        {
            distance_field[row_index][column_index] = UNREACHED_DISTANCE;
        }
    }

    const tile_position_type house_tile = game->ghost_house_center_tile;
    distance_field[house_tile.row][house_tile.column] = 0;
    search_queue[queue_tail_index++] = house_tile;

    while (queue_head_index < queue_tail_index)
    {
        const tile_position_type current_tile = search_queue[queue_head_index++];
        const int current_distance = distance_field[current_tile.row][current_tile.column];

        for (int direction_index = DIRECTION_UP; direction_index < DIRECTION_COUNT;
             ++direction_index)
        {
            const tile_position_type neighbor_tile =
                get_neighbor_tile_wrapped(current_tile, (direction_type)direction_index);
            if (!is_tile_walkable(game, neighbor_tile, true))
            {
                continue;
            }
            if (distance_field[neighbor_tile.row][neighbor_tile.column] != UNREACHED_DISTANCE)
            {
                continue;
            }
            distance_field[neighbor_tile.row][neighbor_tile.column] = current_distance + 1;
            search_queue[queue_tail_index++] = neighbor_tile;
        }
    }

    direction_type best_direction = DIRECTION_NONE;
    int best_distance = INT_MAX;

    for (int direction_index = DIRECTION_UP; direction_index < DIRECTION_COUNT; ++direction_index)
    {
        const tile_position_type neighbor_tile =
            get_neighbor_tile_wrapped(from_tile, (direction_type)direction_index);
        if (!is_tile_walkable(game, neighbor_tile, true))
        {
            continue;
        }
        const int neighbor_distance = distance_field[neighbor_tile.row][neighbor_tile.column];
        if ((neighbor_distance != UNREACHED_DISTANCE) && (neighbor_distance < best_distance))
        {
            best_distance = neighbor_distance;
            best_direction = (direction_type)direction_index;
        }
    }
    return best_direction;
}

/* Picks the direction a ghost takes when it reaches a tile center.
 *   - eaten:      shortest path home
 *   - frightened: random legal direction
 *   - otherwise:  the legal direction whose next tile is closest to the
 *                 ghost's target (never reversing, ties broken UP, LEFT,
 *                 DOWN, RIGHT) - the classic arcade rule. */
static direction_type choose_ghost_direction(const game_state_type *const game,
                                             const ghost_type *const ghost)
{
    const actor_type *const actor = &ghost->actor;

    if (ghost->state == GHOST_STATE_EATEN)
    {
        return choose_direction_toward_house_by_path(game, actor->tile);
    }

    const bool can_pass_ghost_door = (ghost->state == GHOST_STATE_LEAVING_HOUSE);
    const direction_type forbidden_direction = (actor->current_direction == DIRECTION_NONE)
                                                   ? DIRECTION_NONE
                                                   : opposite_directions[actor->current_direction];

    tile_position_type target_tile = actor->tile;
    if (ghost->state == GHOST_STATE_LEAVING_HOUSE)
    {
        target_tile = game->ghost_house_exit_tile;
    }
    else if (ghost->state == GHOST_STATE_SCATTER)
    {
        target_tile = get_scatter_corner_tile(ghost->identity);
    }
    else if (ghost->state == GHOST_STATE_CHASE)
    {
        target_tile = get_chase_target_tile(game, ghost);
    }

    direction_type legal_directions[DIRECTION_COUNT];
    int legal_direction_count = 0;
    direction_type best_direction = DIRECTION_NONE;
    int best_distance_squared = INT_MAX;

    for (int direction_index = DIRECTION_UP; direction_index < DIRECTION_COUNT; ++direction_index)
    {
        const direction_type candidate_direction = (direction_type)direction_index;
        if (candidate_direction == forbidden_direction)
        {
            continue;
        }
        if (!is_direction_open(game, actor->tile, candidate_direction, can_pass_ghost_door))
        {
            continue;
        }

        legal_directions[legal_direction_count++] = candidate_direction;

        const tile_position_type next_tile =
            get_neighbor_tile_wrapped(actor->tile, candidate_direction);
        const int column_difference = next_tile.column - target_tile.column;
        const int row_difference = next_tile.row - target_tile.row;
        const int distance_squared =
            column_difference * column_difference + row_difference * row_difference;

        if (distance_squared < best_distance_squared)
        {
            best_distance_squared = distance_squared;
            best_direction = candidate_direction;
        }
    }

    if ((ghost->state == GHOST_STATE_FRIGHTENED) && (legal_direction_count > 0))
    {
        return legal_directions[GetRandomValue(0, legal_direction_count - 1)];
    }

    /* Dead end: the only way out is back where we came from. */
    if ((best_direction == DIRECTION_NONE) && (forbidden_direction != DIRECTION_NONE) &&
        is_direction_open(game, actor->tile, forbidden_direction, can_pass_ghost_door))
    {
        return forbidden_direction;
    }
    return best_direction;
}

/* Called every time a ghost lands on a tile center: handles state changes
 * tied to specific tiles, pending reversals, and picks the next direction. */
static void handle_ghost_arrival(game_state_type *const game, ghost_type *const ghost)
{
    actor_type *const actor = &ghost->actor;

    if ((ghost->state == GHOST_STATE_LEAVING_HOUSE) &&
        is_same_tile(actor->tile, game->ghost_house_exit_tile))
    {
        /* Made it outside: join the current global mode. */
        ghost->state = get_ghost_state_for_mode(game->global_ghost_mode);
    }
    else if ((ghost->state == GHOST_STATE_EATEN) &&
             is_same_tile(actor->tile, game->ghost_house_center_tile))
    {
        /* Revived: forget the incoming direction so it may head straight up. */
        ghost->state = GHOST_STATE_LEAVING_HOUSE;
        actor->current_direction = DIRECTION_NONE;
    }

    if (ghost->is_reverse_pending && is_ghost_state_roaming(ghost->state) &&
        (actor->current_direction != DIRECTION_NONE))
    {
        ghost->is_reverse_pending = false;
        actor->current_direction = opposite_directions[actor->current_direction];
        return;
    }

    actor->current_direction = choose_ghost_direction(game, ghost);
}

static float get_ghost_speed_tiles_per_second(const game_state_type *const game,
                                              const ghost_type *const ghost)
{
    switch (ghost->state)
    {
    case GHOST_STATE_EATEN:
        return GHOST_EATEN_SPEED_TILES_PER_SECOND;
    case GHOST_STATE_LEAVING_HOUSE:
        return GHOST_LEAVING_SPEED_TILES_PER_SECOND;
    case GHOST_STATE_FRIGHTENED:
        return GHOST_FRIGHTENED_SPEED_TILES_PER_SECOND;
    default:
        break;
    }

    if (is_tile_in_tunnel(ghost->actor.tile))
    {
        return GHOST_TUNNEL_SPEED_TILES_PER_SECOND;
    }
    return GHOST_BASE_SPEED_TILES_PER_SECOND * get_level_speed_multiplier(game->level_number);
}

static void update_ghost(game_state_type *const game, ghost_type *const ghost,
                         const float delta_seconds)
{
    actor_type *const actor = &ghost->actor;

    if (ghost->state == GHOST_STATE_IN_HOUSE)
    {
        ghost->release_timer_seconds -= delta_seconds;
        if (ghost->release_timer_seconds <= 0.0f)
        {
            ghost->state = GHOST_STATE_LEAVING_HOUSE;
            actor->current_direction = DIRECTION_NONE;
        }
        return;
    }

    float distance_budget_tiles = get_ghost_speed_tiles_per_second(game, ghost) * delta_seconds;

    while (distance_budget_tiles > 0.0f)
    {
        if (actor->current_direction == DIRECTION_NONE)
        {
            actor->current_direction = choose_ghost_direction(game, ghost);
            if (actor->current_direction == DIRECTION_NONE)
            {
                break;
            }
        }

        const bool has_arrived = advance_actor_until_tile_center(actor, &distance_budget_tiles);
        if (!has_arrived)
        {
            break;
        }
        handle_ghost_arrival(game, ghost);
    }
}

/* ============================================================================
 * PLAYER UPDATE
 * ========================================================================== */

/* Buffers the most recent steering key press. */
static void read_player_input(player_type *const player)
{
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W))
    {
        player->desired_direction = DIRECTION_UP;
    }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A))
    {
        player->desired_direction = DIRECTION_LEFT;
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S))
    {
        player->desired_direction = DIRECTION_DOWN;
    }
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D))
    {
        player->desired_direction = DIRECTION_RIGHT;
    }
}

/* Records the player's recent positions for the neon light trail. */
static void update_player_trail(player_type *const player, const float delta_seconds)
{
    player->trail_sample_timer_seconds += delta_seconds;
    if (player->trail_sample_timer_seconds < PLAYER_TRAIL_SAMPLE_INTERVAL_SECONDS)
    {
        return;
    }
    player->trail_sample_timer_seconds = 0.0f;

    for (int trail_index = PLAYER_TRAIL_LENGTH - 1; trail_index > 0; --trail_index)
    {
        player->trail_positions[trail_index] = player->trail_positions[trail_index - 1];
    }
    player->trail_positions[0] = get_actor_center_pixels(&player->actor);
}

static void update_player(game_state_type *const game, const float delta_seconds)
{
    player_type *const player = &game->player;
    actor_type *const actor = &player->actor;

    read_player_input(player);

    /* Reversing is allowed at any moment, even between two tiles. */
    if ((actor->current_direction != DIRECTION_NONE) &&
        (player->desired_direction == opposite_directions[actor->current_direction]))
    {
        reverse_actor_mid_tile(actor);
    }

    const float initial_distance_budget_tiles = PLAYER_BASE_SPEED_TILES_PER_SECOND *
                                                get_level_speed_multiplier(game->level_number) *
                                                delta_seconds;
    float distance_budget_tiles = initial_distance_budget_tiles;

    while (distance_budget_tiles > 0.0f)
    {
        if (actor->current_direction == DIRECTION_NONE)
        {
            /* Standing still against a wall: start moving if a turn opens up. */
            const bool can_start_moving =
                (player->desired_direction != DIRECTION_NONE) &&
                is_direction_open(game, actor->tile, player->desired_direction, false);
            if (!can_start_moving)
            {
                break;
            }
            actor->current_direction = player->desired_direction;
        }

        player->facing_direction = actor->current_direction;

        const bool has_arrived = advance_actor_until_tile_center(actor, &distance_budget_tiles);
        if (!has_arrived)
        {
            break;
        }

        /* At a tile center: take the buffered turn if possible, otherwise keep
         * going, otherwise stop at the wall. */
        const bool can_turn =
            (player->desired_direction != DIRECTION_NONE) &&
            is_direction_open(game, actor->tile, player->desired_direction, false);
        if (can_turn)
        {
            actor->current_direction = player->desired_direction;
        }
        else if (!is_direction_open(game, actor->tile, actor->current_direction, false))
        {
            actor->current_direction = DIRECTION_NONE;
        }
    }

    const float distance_moved_tiles = initial_distance_budget_tiles - distance_budget_tiles;
    player->mouth_phase_radians += distance_moved_tiles * PLAYER_MOUTH_RADIANS_PER_TILE;
}

/* ============================================================================
 * GAMEPLAY RULES
 * ========================================================================== */

/* Power pellet: every roaming ghost turns blue, reverses and becomes edible. */
static void trigger_frightened_mode(game_state_type *const game)
{
    game->frightened_timer_seconds = get_frightened_duration_seconds(game->level_number);
    game->next_ghost_eaten_score_points = GHOST_EATEN_BASE_SCORE_POINTS;

    for (int ghost_index = 0; ghost_index < GHOST_IDENTITY_COUNT; ++ghost_index)
    {
        ghost_type *const ghost = &game->ghosts[ghost_index];
        if (is_ghost_state_roaming(ghost->state))
        {
            ghost->state = GHOST_STATE_FRIGHTENED;
            ghost->is_reverse_pending = true;
        }
    }
}

static void update_frightened_timer(game_state_type *const game, const float delta_seconds)
{
    if (game->frightened_timer_seconds <= 0.0f)
    {
        return;
    }

    game->frightened_timer_seconds -= delta_seconds;
    if (game->frightened_timer_seconds > 0.0f)
    {
        return;
    }

    game->frightened_timer_seconds = 0.0f;
    for (int ghost_index = 0; ghost_index < GHOST_IDENTITY_COUNT; ++ghost_index)
    {
        ghost_type *const ghost = &game->ghosts[ghost_index];
        if (ghost->state == GHOST_STATE_FRIGHTENED)
        {
            ghost->state = get_ghost_state_for_mode(game->global_ghost_mode);
        }
    }
}

/* Advances the scatter / chase schedule (paused while ghosts are frightened). */
static void update_global_mode(game_state_type *const game, const float delta_seconds)
{
    if (game->frightened_timer_seconds > 0.0f)
    {
        return;
    }

    game->mode_timer_seconds -= delta_seconds;
    if (game->mode_timer_seconds > 0.0f)
    {
        return;
    }

    if ((game->mode_schedule_index + 1) < MODE_SCHEDULE_ENTRY_COUNT)
    {
        game->mode_schedule_index += 1;
    }
    game->global_ghost_mode = mode_schedule[game->mode_schedule_index].mode;
    game->mode_timer_seconds = mode_schedule[game->mode_schedule_index].duration_seconds;

    for (int ghost_index = 0; ghost_index < GHOST_IDENTITY_COUNT; ++ghost_index)
    {
        ghost_type *const ghost = &game->ghosts[ghost_index];
        if ((ghost->state == GHOST_STATE_SCATTER) || (ghost->state == GHOST_STATE_CHASE))
        {
            ghost->state = get_ghost_state_for_mode(game->global_ghost_mode);
            ghost->is_reverse_pending = true;
        }
    }
}

/* Eats whatever pellet lies under the player. */
static void consume_pellet_under_player(game_state_type *const game)
{
    const tile_position_type nearest_tile = get_actor_nearest_tile(&game->player.actor);
    tile_type *const tile_cell =
        &game->maze_tiles[nearest_tile.row][wrap_column_index(nearest_tile.column)];

    if (*tile_cell == TILE_PELLET)
    {
        *tile_cell = TILE_EMPTY;
        game->remaining_pellet_count -= 1;
        add_score_points(game, PELLET_SCORE_POINTS);
    }
    else if (*tile_cell == TILE_POWER_PELLET)
    {
        *tile_cell = TILE_EMPTY;
        game->remaining_pellet_count -= 1;
        add_score_points(game, POWER_PELLET_SCORE_POINTS);
        trigger_frightened_mode(game);
    }
}

/* Player vs. ghost contact: eat frightened ghosts, die to the others. */
static void resolve_ghost_collisions(game_state_type *const game)
{
    for (int ghost_index = 0; ghost_index < GHOST_IDENTITY_COUNT; ++ghost_index)
    {
        ghost_type *const ghost = &game->ghosts[ghost_index];

        if (!is_ghost_state_roaming(ghost->state))
        {
            continue;
        }
        if (get_actor_distance_in_tiles(&game->player.actor, &ghost->actor) >
            COLLISION_DISTANCE_TILES)
        {
            continue;
        }

        if (ghost->state == GHOST_STATE_FRIGHTENED)
        {
            ghost->state = GHOST_STATE_EATEN;
            ghost->is_reverse_pending = false;

            add_score_points(game, game->next_ghost_eaten_score_points);
            spawn_score_popup(game, get_actor_center_pixels(&ghost->actor),
                              game->next_ghost_eaten_score_points);

            const int multiplied_score =
                game->next_ghost_eaten_score_points * GHOST_EATEN_SCORE_MULTIPLIER;
            game->next_ghost_eaten_score_points = (multiplied_score > GHOST_EATEN_MAX_SCORE_POINTS)
                                                      ? GHOST_EATEN_MAX_SCORE_POINTS
                                                      : multiplied_score;
        }
        else
        {
            game->phase = GAME_PHASE_PLAYER_DYING;
            game->phase_timer_seconds = PLAYER_DEATH_DURATION_SECONDS;
            return;
        }
    }
}

static void update_playing(game_state_type *const game, const float delta_seconds)
{
    update_global_mode(game, delta_seconds);
    update_frightened_timer(game, delta_seconds);

    update_player(game, delta_seconds);
    update_player_trail(&game->player, delta_seconds);

    for (int ghost_index = 0; ghost_index < GHOST_IDENTITY_COUNT; ++ghost_index)
    {
        update_ghost(game, &game->ghosts[ghost_index], delta_seconds);
    }

    consume_pellet_under_player(game);
    if (game->remaining_pellet_count <= 0)
    {
        game->phase = GAME_PHASE_LEVEL_COMPLETE;
        game->phase_timer_seconds = LEVEL_COMPLETE_DURATION_SECONDS;
        return;
    }

    resolve_ghost_collisions(game);
}

/* Top-level state machine: one branch per game phase. */
static void update_game(game_state_type *const game, const float delta_seconds)
{
    const bool is_confirm_pressed = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE);

    game->animation_clock_seconds += delta_seconds;
    update_score_popups(game, delta_seconds);

    switch (game->phase)
    {
    case GAME_PHASE_TITLE:
        if (is_confirm_pressed)
        {
            start_new_game(game);
        }
        break;

    case GAME_PHASE_READY:
        game->phase_timer_seconds -= delta_seconds;
        if (game->phase_timer_seconds <= 0.0f)
        {
            game->phase = GAME_PHASE_PLAYING;
        }
        break;

    case GAME_PHASE_PLAYING:
        if (IsKeyPressed(KEY_P))
        {
            game->is_paused = !game->is_paused;
        }
        if (!game->is_paused)
        {
            update_playing(game, delta_seconds);
        }
        break;

    case GAME_PHASE_PLAYER_DYING:
        game->phase_timer_seconds -= delta_seconds;
        if (game->phase_timer_seconds <= 0.0f)
        {
            game->lives_remaining -= 1;
            if (game->lives_remaining > 0)
            {
                reset_actors_to_spawn_positions(game);
                begin_ready_phase(game);
            }
            else
            {
                game->phase = GAME_PHASE_GAME_OVER;
            }
        }
        break;

    case GAME_PHASE_LEVEL_COMPLETE:
        game->phase_timer_seconds -= delta_seconds;
        if (game->phase_timer_seconds <= 0.0f)
        {
            game->level_number += 1;
            start_new_level(game);
        }
        break;

    case GAME_PHASE_GAME_OVER:
        if (is_confirm_pressed)
        {
            game->phase = GAME_PHASE_TITLE;
        }
        break;
    }
}

/* ============================================================================
 * DRAWING HELPERS
 * ========================================================================== */

/* Soft additive halo made of a few stacked translucent circles. */
static void draw_glow_circle(const Vector2 center_pixels, const float core_radius_pixels,
                             const Color glow_color, const float intensity)
{
    BeginBlendMode(BLEND_ADDITIVE);
    for (int layer_index = 1; layer_index <= GLOW_LAYER_COUNT; ++layer_index)
    {
        const float layer_ratio = (float)layer_index / (float)GLOW_LAYER_COUNT;
        const float layer_radius = core_radius_pixels + GLOW_MAX_SPREAD_PIXELS * layer_ratio;
        const float layer_alpha = intensity * GLOW_BASE_ALPHA * (1.0f - layer_ratio);
        DrawCircleV(center_pixels, layer_radius, Fade(glow_color, layer_alpha));
    }
    EndBlendMode();
}

/* Text with a faint additive halo. */
static void draw_neon_text(const char *const text, const int anchor_x_pixels,
                           const int top_y_pixels, const int font_size_pixels,
                           const Color text_color, const text_alignment_type alignment)
{
    const int text_width_pixels = MeasureText(text, font_size_pixels);
    const int alignment_shift_pixels = (alignment == ALIGN_CENTER)
                                           ? (text_width_pixels / TEXT_CENTER_DIVISOR)
                                       : (alignment == ALIGN_RIGHT) ? text_width_pixels
                                                                    : 0;
    const int left_x_pixels = anchor_x_pixels - alignment_shift_pixels;
    const Color halo_color = Fade(text_color, TEXT_GLOW_ALPHA);

    BeginBlendMode(BLEND_ADDITIVE);
    DrawText(text, left_x_pixels - TEXT_GLOW_OFFSET_PIXELS, top_y_pixels, font_size_pixels,
             halo_color);
    DrawText(text, left_x_pixels + TEXT_GLOW_OFFSET_PIXELS, top_y_pixels, font_size_pixels,
             halo_color);
    DrawText(text, left_x_pixels, top_y_pixels - TEXT_GLOW_OFFSET_PIXELS, font_size_pixels,
             halo_color);
    DrawText(text, left_x_pixels, top_y_pixels + TEXT_GLOW_OFFSET_PIXELS, font_size_pixels,
             halo_color);
    EndBlendMode();

    DrawText(text, left_x_pixels, top_y_pixels, font_size_pixels, text_color);
}

/* Centered title text with a chromatic-aberration "glitch" effect. */
static void draw_glitch_text(const char *const text, const int center_x_pixels,
                             const int top_y_pixels, const int font_size_pixels,
                             const float clock_seconds)
{
    const int text_width_pixels = MeasureText(text, font_size_pixels);
    const int left_x_pixels = center_x_pixels - text_width_pixels / TEXT_CENTER_DIVISOR;

    /* Every so often the color channels split further apart for a moment. */
    const float noise_wave =
        sinf(floorf(clock_seconds * TITLE_GLITCH_NOISE_RATE_HZ) * TITLE_GLITCH_JITTER_RATE_HZ);
    const int jitter_pixels =
        (noise_wave > TITLE_GLITCH_BURST_THRESHOLD) ? TITLE_GLITCH_JITTER_EXTRA_PIXELS : 0;
    const int channel_offset_pixels = TITLE_GLITCH_OFFSET_PIXELS + jitter_pixels;

    BeginBlendMode(BLEND_ADDITIVE);
    DrawText(text, left_x_pixels - channel_offset_pixels, top_y_pixels, font_size_pixels,
             COLOR_NEON_CYAN);
    DrawText(text, left_x_pixels + channel_offset_pixels, top_y_pixels, font_size_pixels,
             COLOR_NEON_MAGENTA);
    EndBlendMode();

    DrawText(text, left_x_pixels, top_y_pixels, font_size_pixels, COLOR_NEON_WHITE);
}

static Color get_ghost_body_color(const ghost_identity_type identity)
{
    switch (identity)
    {
    case GHOST_IDENTITY_BLINKY:
        return COLOR_NEON_RED;
    case GHOST_IDENTITY_PINKY:
        return COLOR_NEON_MAGENTA;
    case GHOST_IDENTITY_INKY:
        return COLOR_NEON_CYAN;
    case GHOST_IDENTITY_CLYDE:
    default:
        return COLOR_NEON_ORANGE;
    }
}

/* ============================================================================
 * DRAWING: BACKGROUND
 * ========================================================================== */

/* Procedural night-city silhouette along the bottom edge of the top HUD. */
static void draw_city_skyline(const float clock_seconds)
{
    int building_left_x_pixels = 0;
    unsigned int building_index = 0;

    while (building_left_x_pixels < WINDOW_WIDTH_PIXELS)
    {
        const unsigned int building_hash = hash_unsigned(building_index);
        const int building_width_pixels = SKYLINE_MIN_BUILDING_WIDTH_PIXELS +
                                          (int)(building_hash % SKYLINE_BUILDING_WIDTH_VARIATION);
        const int building_height_pixels =
            SKYLINE_MIN_BUILDING_HEIGHT_PIXELS +
            (int)((building_hash >> SKYLINE_HEIGHT_HASH_SHIFT) % SKYLINE_BUILDING_HEIGHT_VARIATION);
        const int building_top_y_pixels = HUD_TOP_HEIGHT_PIXELS - building_height_pixels;
        const Color roof_color = (building_hash & 1u) ? COLOR_NEON_CYAN : COLOR_NEON_MAGENTA;

        DrawRectangle(building_left_x_pixels, building_top_y_pixels, building_width_pixels,
                      building_height_pixels, COLOR_SKYLINE_BUILDING);
        DrawRectangle(building_left_x_pixels, building_top_y_pixels, building_width_pixels, 1,
                      Fade(roof_color, SKYLINE_ROOF_LINE_ALPHA));

        /* Lit windows; a few of them blink. */
        for (int window_y_pixels = building_top_y_pixels + SKYLINE_WINDOW_MARGIN_PIXELS;
             window_y_pixels + SKYLINE_WINDOW_SIZE_PIXELS < HUD_TOP_HEIGHT_PIXELS;
             window_y_pixels += SKYLINE_WINDOW_STEP_PIXELS)
        {
            for (int window_x_pixels = building_left_x_pixels + SKYLINE_WINDOW_MARGIN_PIXELS;
                 window_x_pixels + SKYLINE_WINDOW_SIZE_PIXELS <
                 building_left_x_pixels + building_width_pixels;
                 window_x_pixels += SKYLINE_WINDOW_STEP_PIXELS)
            {
                const unsigned int window_hash = hash_unsigned(
                    building_hash + (unsigned int)window_x_pixels * HASH_WINDOW_X_SALT +
                    (unsigned int)window_y_pixels * HASH_WINDOW_Y_SALT);
                const bool is_lit =
                    (window_hash % SKYLINE_WINDOW_LIT_DIVISOR) < SKYLINE_WINDOW_LIT_THRESHOLD;
                const bool is_blinking = (window_hash % SKYLINE_WINDOW_BLINK_DIVISOR) == 0u;
                if (is_lit &&
                    (!is_blinking || is_flash_on(clock_seconds, SKYLINE_WINDOW_BLINK_RATE_HZ)))
                {
                    const Color window_color =
                        (window_hash & 1u) ? COLOR_NEON_YELLOW : COLOR_NEON_CYAN;
                    DrawRectangle(window_x_pixels, window_y_pixels, SKYLINE_WINDOW_SIZE_PIXELS,
                                  SKYLINE_WINDOW_SIZE_PIXELS,
                                  Fade(window_color, SKYLINE_WINDOW_ALPHA));
                }
            }
        }

        building_left_x_pixels += building_width_pixels;
        building_index += 1u;
    }
}

static void draw_background(const float clock_seconds)
{
    DrawRectangleGradientV(0, 0, WINDOW_WIDTH_PIXELS, WINDOW_HEIGHT_PIXELS, COLOR_BACKGROUND_TOP,
                           COLOR_BACKGROUND_BOTTOM);
    draw_city_skyline(clock_seconds);

    /* Slowly scrolling synthwave grid. */
    const int scroll_offset_pixels =
        (int)fmodf(clock_seconds * GRID_SCROLL_SPEED_PIXELS_PER_SECOND, GRID_SPACING_PIXELS_FLOAT);
    const Color grid_color = Fade(COLOR_NEON_PURPLE, GRID_LINE_ALPHA);

    BeginBlendMode(BLEND_ADDITIVE);
    for (int line_x_pixels = 0; line_x_pixels <= WINDOW_WIDTH_PIXELS;
         line_x_pixels += GRID_SPACING_PIXELS)
    {
        DrawLine(line_x_pixels, 0, line_x_pixels, WINDOW_HEIGHT_PIXELS, grid_color);
    }
    for (int line_y_pixels = -GRID_SPACING_PIXELS; line_y_pixels <= WINDOW_HEIGHT_PIXELS;
         line_y_pixels += GRID_SPACING_PIXELS)
    {
        const int scrolled_y_pixels = line_y_pixels + scroll_offset_pixels;
        DrawLine(0, scrolled_y_pixels, WINDOW_WIDTH_PIXELS, scrolled_y_pixels, grid_color);
    }
    EndBlendMode();
}

/* ============================================================================
 * DRAWING: MAZE
 * ========================================================================== */

/* One glowing line segment: wide faint halo, mid halo, thin bright core. */
static void draw_neon_edge(const Vector2 start_pixels, const Vector2 end_pixels,
                           const Color base_color, const float brightness)
{
    DrawLineEx(start_pixels, end_pixels, WALL_GLOW_OUTER_THICKNESS_PIXELS,
               Fade(base_color, WALL_GLOW_OUTER_ALPHA * brightness));
    DrawLineEx(start_pixels, end_pixels, WALL_GLOW_MID_THICKNESS_PIXELS,
               Fade(base_color, WALL_GLOW_MID_ALPHA * brightness));
    DrawLineEx(start_pixels, end_pixels, WALL_CORE_THICKNESS_PIXELS, Fade(base_color, brightness));
}

static void draw_maze_walls(const game_state_type *const game)
{
    const float clock_seconds = game->animation_clock_seconds;
    const bool is_flashing_white =
        (game->phase == GAME_PHASE_LEVEL_COMPLETE) &&
        is_flash_on(game->phase_timer_seconds, LEVEL_COMPLETE_FLASH_RATE_HZ);
    const float pulse_ratio = ONE_HALF + ONE_HALF * sinf(clock_seconds * WALL_PULSE_SPEED);
    const float brightness = lerp_float(WALL_PULSE_MIN_BRIGHTNESS, 1.0f, pulse_ratio);

    /* Pass 1: dark filled wall blocks. */
    for (int row_index = 0; row_index < MAZE_ROW_COUNT; ++row_index)
    {
        for (int column_index = 0; column_index < MAZE_COLUMN_COUNT; ++column_index)
        {
            if (game->maze_tiles[row_index][column_index] == TILE_WALL)
            {
                DrawRectangle(MAZE_ORIGIN_X_PIXELS + column_index * TILE_SIZE_PIXELS,
                              MAZE_ORIGIN_Y_PIXELS + row_index * TILE_SIZE_PIXELS, TILE_SIZE_PIXELS,
                              TILE_SIZE_PIXELS, COLOR_WALL_FILL);
            }
        }
    }

    /* Pass 2: neon outlines, only where a wall borders open space. Colors
     * blend from cyan (top) to magenta (bottom). */
    BeginBlendMode(BLEND_ADDITIVE);
    for (int row_index = 0; row_index < MAZE_ROW_COUNT; ++row_index)
    {
        const float row_ratio = (float)row_index / (float)(MAZE_ROW_COUNT - 1);
        const Color edge_color = is_flashing_white
                                     ? COLOR_NEON_WHITE
                                     : lerp_color(COLOR_NEON_CYAN, COLOR_NEON_MAGENTA, row_ratio);

        for (int column_index = 0; column_index < MAZE_COLUMN_COUNT; ++column_index)
        {
            if (game->maze_tiles[row_index][column_index] != TILE_WALL)
            {
                continue;
            }

            const float left_x = (float)(MAZE_ORIGIN_X_PIXELS + column_index * TILE_SIZE_PIXELS);
            const float top_y = (float)(MAZE_ORIGIN_Y_PIXELS + row_index * TILE_SIZE_PIXELS);
            const float right_x = left_x + TILE_SIZE_PIXELS_FLOAT;
            const float bottom_y = top_y + TILE_SIZE_PIXELS_FLOAT;

            if (!is_wall_or_outside(game, column_index, row_index - 1))
            {
                draw_neon_edge((Vector2)
                {
                    left_x, top_y
                }
                , (Vector2)
                {
                    right_x, top_y
                }
                , edge_color,
                               brightness);
            }
            if (!is_wall_or_outside(game, column_index, row_index + 1))
            {
                draw_neon_edge((Vector2)
                {
                    left_x, bottom_y
                }
                , (Vector2)
                {
                    right_x, bottom_y
                }
                ,
                               edge_color, brightness);
            }
            if (!is_wall_or_outside(game, column_index - 1, row_index))
            {
                draw_neon_edge((Vector2)
                {
                    left_x, top_y
                }
                , (Vector2)
                {
                    left_x, bottom_y
                }
                ,
                               edge_color, brightness);
            }
            if (!is_wall_or_outside(game, column_index + 1, row_index))
            {
                draw_neon_edge((Vector2)
                {
                    right_x, top_y
                }
                , (Vector2)
                {
                    right_x, bottom_y
                }
                ,
                               edge_color, brightness);
            }
        }
    }

    /* Ghost door: a pulsing magenta laser gate. */
    const float door_pulse_ratio =
        ONE_HALF + ONE_HALF * sinf(clock_seconds * GHOST_DOOR_PULSE_SPEED);
    const float door_alpha = lerp_float(GHOST_DOOR_MIN_ALPHA, 1.0f, door_pulse_ratio);
    for (int row_index = 0; row_index < MAZE_ROW_COUNT; ++row_index)
    {
        for (int column_index = 0; column_index < MAZE_COLUMN_COUNT; ++column_index)
        {
            if (game->maze_tiles[row_index][column_index] != TILE_GHOST_DOOR)
            {
                continue;
            }
            const float door_center_y =
                (float)(MAZE_ORIGIN_Y_PIXELS + row_index * TILE_SIZE_PIXELS) +
                TILE_SIZE_PIXELS_FLOAT * ONE_HALF;
            const float door_left_x =
                (float)(MAZE_ORIGIN_X_PIXELS + column_index * TILE_SIZE_PIXELS) +
                GHOST_DOOR_INSET_PIXELS;
            const float door_right_x =
                (float)(MAZE_ORIGIN_X_PIXELS + (column_index + 1) * TILE_SIZE_PIXELS) -
                GHOST_DOOR_INSET_PIXELS;
            DrawLineEx((Vector2)
            {
                door_left_x, door_center_y
            }
            ,
                       (Vector2)
                       {
                           door_right_x, door_center_y
                       }
                       , GHOST_DOOR_THICKNESS_PIXELS,
                       Fade(COLOR_NEON_MAGENTA, door_alpha));
        }
    }
    EndBlendMode();
}

static void draw_pellets(const game_state_type *const game)
{
    const float pellet_radius = TILE_SIZE_PIXELS_FLOAT * PELLET_RADIUS_TILE_FRACTION;
    const float pulse_wave = sinf(game->animation_clock_seconds * POWER_PELLET_PULSE_SPEED);
    const float power_pellet_radius =
        TILE_SIZE_PIXELS_FLOAT *
        (POWER_PELLET_RADIUS_TILE_FRACTION + POWER_PELLET_PULSE_AMPLITUDE_FRACTION * pulse_wave);

    /* Pass 1: glows (additive). */
    BeginBlendMode(BLEND_ADDITIVE);
    for (int row_index = 0; row_index < MAZE_ROW_COUNT; ++row_index)
    {
        for (int column_index = 0; column_index < MAZE_COLUMN_COUNT; ++column_index)
        {
            const tile_type tile_kind = game->maze_tiles[row_index][column_index];
            const tile_position_type tile =
            {
                column_index, row_index
            }
            ;
            if (tile_kind == TILE_PELLET)
            {
                DrawCircleV(get_tile_center_pixels(tile), pellet_radius * PELLET_GLOW_RADIUS_FACTOR,
                            Fade(COLOR_NEON_CYAN, PELLET_GLOW_ALPHA));
            }
            else if (tile_kind == TILE_POWER_PELLET)
            {
                DrawCircleV(get_tile_center_pixels(tile),
                            power_pellet_radius * POWER_PELLET_GLOW_RADIUS_FACTOR,
                            Fade(COLOR_NEON_MAGENTA, POWER_PELLET_GLOW_ALPHA));
            }
        }
    }
    EndBlendMode();

    /* Pass 2: solid cores. */
    for (int row_index = 0; row_index < MAZE_ROW_COUNT; ++row_index)
    {
        for (int column_index = 0; column_index < MAZE_COLUMN_COUNT; ++column_index)
        {
            const tile_type tile_kind = game->maze_tiles[row_index][column_index];
            const tile_position_type tile =
            {
                column_index, row_index
            }
            ;
            if (tile_kind == TILE_PELLET)
            {
                DrawCircleV(get_tile_center_pixels(tile), pellet_radius, COLOR_NEON_WHITE);
            }
            else if (tile_kind == TILE_POWER_PELLET)
            {
                DrawCircleV(get_tile_center_pixels(tile), power_pellet_radius, COLOR_NEON_MAGENTA);
            }
        }
    }
}

static void draw_maze(const game_state_type *const game)
{
    DrawRectangle(MAZE_ORIGIN_X_PIXELS, MAZE_ORIGIN_Y_PIXELS, MAZE_WIDTH_PIXELS, MAZE_HEIGHT_PIXELS,
                  COLOR_MAZE_FLOOR);
    draw_maze_walls(game);
    draw_pellets(game);
}

/* ============================================================================
 * DRAWING: PLAYER
 * ========================================================================== */

/* Fading afterimage behind the player. */
static void draw_player_trail(const player_type *const player)
{
    const float player_radius = TILE_SIZE_PIXELS_FLOAT * PLAYER_RADIUS_TILE_FRACTION;

    BeginBlendMode(BLEND_ADDITIVE);
    for (int trail_index = 1; trail_index < PLAYER_TRAIL_LENGTH; ++trail_index)
    {
        const float age_ratio = (float)trail_index / (float)PLAYER_TRAIL_LENGTH;
        const float fade_ratio = 1.0f - age_ratio;
        DrawCircleV(player->trail_positions[trail_index],
                    player_radius * PLAYER_TRAIL_RADIUS_SCALE * fade_ratio,
                    Fade(COLOR_NEON_YELLOW, PLAYER_TRAIL_START_ALPHA * fade_ratio));
    }
    EndBlendMode();
}

static void draw_player(const player_type *const player)
{
    const float player_radius = TILE_SIZE_PIXELS_FLOAT * PLAYER_RADIUS_TILE_FRACTION;
    const Vector2 center_pixels = get_actor_center_pixels(&player->actor);
    const float mouth_half_angle =
        fabsf(sinf(player->mouth_phase_radians)) * PLAYER_MAX_MOUTH_HALF_ANGLE_DEGREES;
    const float facing_angle = direction_facing_angles_degrees[player->facing_direction];

    draw_player_trail(player);
    draw_glow_circle(center_pixels, player_radius, COLOR_NEON_YELLOW, PLAYER_GLOW_INTENSITY);
    DrawCircleSector(center_pixels, player_radius, facing_angle + mouth_half_angle,
                     facing_angle + FULL_CIRCLE_DEGREES - mouth_half_angle, PLAYER_CIRCLE_SEGMENTS,
                     COLOR_NEON_YELLOW);
}

/* Death animation: the mouth opens until nothing is left, and a glitchy
 * shock-wave ring expands outward. */
static void draw_player_death(const game_state_type *const game)
{
    const float player_radius = TILE_SIZE_PIXELS_FLOAT * PLAYER_RADIUS_TILE_FRACTION;
    const Vector2 center_pixels = get_actor_center_pixels(&game->player.actor);
    const float progress_ratio = 1.0f - game->phase_timer_seconds / PLAYER_DEATH_DURATION_SECONDS;

    if (progress_ratio < DEATH_ANIMATION_END_PROGRESS)
    {
        const float mouth_half_angle = progress_ratio * DEATH_FINAL_MOUTH_ANGLE_DEGREES;
        DrawCircleSector(center_pixels, player_radius, ANGLE_UP_DEGREES + mouth_half_angle,
                         ANGLE_UP_DEGREES + FULL_CIRCLE_DEGREES - mouth_half_angle,
                         PLAYER_CIRCLE_SEGMENTS, COLOR_NEON_YELLOW);
    }

    const float ring_radius = player_radius + progress_ratio * DEATH_RING_MAX_EXTRA_RADIUS_PIXELS;
    BeginBlendMode(BLEND_ADDITIVE);
    DrawRing(center_pixels, ring_radius, ring_radius + DEATH_RING_THICKNESS_PIXELS, 0.0f,
             FULL_CIRCLE_DEGREES, DEATH_RING_SEGMENTS,
             Fade(COLOR_NEON_YELLOW, 1.0f - progress_ratio));
    EndBlendMode();
}

/* ============================================================================
 * DRAWING: GHOSTS
 * ========================================================================== */

static void draw_ghost_eye(const Vector2 eye_center_pixels, const float eye_radius_pixels,
                           const direction_type look_direction)
{
    const float pupil_offset_pixels =
        eye_radius_pixels * (GHOST_PUPIL_OFFSET_FACTOR / GHOST_EYE_RADIUS_FACTOR);
    const Vector2 pupil_center =
    {
        eye_center_pixels.x + (float)direction_column_deltas[look_direction] * pupil_offset_pixels,
        eye_center_pixels.y + (float)direction_row_deltas[look_direction] * pupil_offset_pixels
    }
    ;

    DrawCircleV(eye_center_pixels, eye_radius_pixels, COLOR_NEON_WHITE);
    DrawCircleV(pupil_center,
                eye_radius_pixels * (GHOST_PUPIL_RADIUS_FACTOR / GHOST_EYE_RADIUS_FACTOR),
                COLOR_PUPIL);
}

/* Dome head + rectangular skirt + wiggling scalloped hem + hologram lines. */
static void draw_ghost_body(const Vector2 center_pixels, const float radius_pixels,
                            const Color body_color, const float clock_seconds)
{
    const float skirt_height = radius_pixels * GHOST_SKIRT_HEIGHT_FACTOR;
    const float scallop_radius = radius_pixels / (float)GHOST_SCALLOP_COUNT;

    /* Angles 180..360 degrees sweep the upper half of the circle. */
    DrawCircleSector(center_pixels, radius_pixels, ANGLE_LEFT_DEGREES, FULL_CIRCLE_DEGREES,
                     GHOST_HEAD_SEGMENTS, body_color);
    DrawRectangleV((Vector2)
    {
        center_pixels.x - radius_pixels, center_pixels.y
    }
    ,
                   (Vector2)
                   {
                       radius_pixels * RADIUS_TO_DIAMETER_FACTOR, skirt_height
                   }
                   ,
                   body_color);

    for (int scallop_index = 0; scallop_index < GHOST_SCALLOP_COUNT; ++scallop_index)
    {
        const float wiggle_pixels = sinf(clock_seconds * GHOST_SCALLOP_WIGGLE_SPEED +
                                         (float)scallop_index * GHOST_SCALLOP_WIGGLE_PHASE_STEP) *
                                    GHOST_SCALLOP_WIGGLE_PIXELS;
        const Vector2 scallop_center =
        {
            center_pixels.x - radius_pixels + scallop_radius +
                                             (float)scallop_index * scallop_radius *
                                                 RADIUS_TO_DIAMETER_FACTOR,
                                         center_pixels.y + skirt_height + wiggle_pixels
                                         }
                                         ;
        DrawCircleV(scallop_center, scallop_radius, body_color);
    }

    /* Thin dark horizontal lines give a holographic, scanned look. */
    for (int line_index = 0; line_index < GHOST_HOLOGRAM_LINE_COUNT; ++line_index)
    {
        const float line_y = center_pixels.y +
                             radius_pixels * GHOST_HOLOGRAM_LINE_SPACING_FACTOR * (float)line_index;
        DrawRectangleV((Vector2)
        {
            center_pixels.x - radius_pixels, line_y
        }
        ,
                       (Vector2)
                       {
                           radius_pixels * RADIUS_TO_DIAMETER_FACTOR, 1.0f
                       }
                       ,
                       Fade(COLOR_SCANLINE, GHOST_HOLOGRAM_LINE_ALPHA));
    }
}

/* Scared face: two pale dots and a zig-zag mouth. */
static void draw_frightened_face(const Vector2 center_pixels, const float radius_pixels)
{
    const float eye_radius = radius_pixels * FRIGHTENED_EYE_RADIUS_FACTOR;
    const float eye_offset_x = radius_pixels * GHOST_EYE_SPACING_FACTOR;
    const float eye_y = center_pixels.y - radius_pixels * GHOST_EYE_HEIGHT_FACTOR;

    DrawCircleV((Vector2)
    {
        center_pixels.x - eye_offset_x, eye_y
    }
    , eye_radius,
                COLOR_FRIGHTENED_FACE);
    DrawCircleV((Vector2)
    {
        center_pixels.x + eye_offset_x, eye_y
    }
    , eye_radius,
                COLOR_FRIGHTENED_FACE);

    const float mouth_half_width = radius_pixels * FRIGHTENED_MOUTH_HALF_WIDTH_FACTOR;
    const float mouth_base_y = center_pixels.y + radius_pixels * FRIGHTENED_MOUTH_HEIGHT_FACTOR;
    const float mouth_amplitude = radius_pixels * FRIGHTENED_MOUTH_AMPLITUDE_FACTOR;
    const float segment_width =
        (mouth_half_width * RADIUS_TO_DIAMETER_FACTOR) / (float)FRIGHTENED_MOUTH_SEGMENT_COUNT;

    for (int segment_index = 0; segment_index < FRIGHTENED_MOUTH_SEGMENT_COUNT; ++segment_index)
    {
        const bool is_start_high = (segment_index % ZIGZAG_PERIOD) == 0;
        const Vector2 segment_start =
        {
            center_pixels.x - mouth_half_width + (float)segment_index * segment_width,
            mouth_base_y + (is_start_high ? -mouth_amplitude : mouth_amplitude)
        }
        ;
        const Vector2 segment_end =
        {
            segment_start.x + segment_width,
                                      mouth_base_y +
                                          (is_start_high ? mouth_amplitude : -mouth_amplitude)
                                          }
                                          ;
        DrawLineEx(segment_start, segment_end, FRIGHTENED_MOUTH_LINE_THICKNESS_PIXELS,
                   COLOR_FRIGHTENED_FACE);
    }
}

static void draw_ghost(const game_state_type *const game, const ghost_type *const ghost)
{
    const float clock_seconds = game->animation_clock_seconds;
    const float radius_pixels = TILE_SIZE_PIXELS_FLOAT * GHOST_RADIUS_TILE_FRACTION;
    Vector2 center_pixels = get_actor_center_pixels(&ghost->actor);

    if (ghost->state == GHOST_STATE_IN_HOUSE)
    {
        center_pixels.y += sinf(clock_seconds * GHOST_HOUSE_BOB_SPEED + (float)ghost->identity) *
                           GHOST_HOUSE_BOB_AMPLITUDE_PIXELS;
    }

    const bool is_eaten = (ghost->state == GHOST_STATE_EATEN);
    const bool is_frightened = (ghost->state == GHOST_STATE_FRIGHTENED);
    const bool is_warning_flash =
        is_frightened && (game->frightened_timer_seconds <= FRIGHTENED_WARNING_DURATION_SECONDS) &&
        is_flash_on(clock_seconds, FRIGHTENED_WARNING_FLASH_RATE_HZ);

    if (!is_eaten)
    {
        const Color glow_color =
            is_frightened ? COLOR_NEON_CYAN : get_ghost_body_color(ghost->identity);
        const Color body_color = is_warning_flash ? COLOR_NEON_WHITE
                                 : is_frightened  ? COLOR_FRIGHTENED_BODY
                                                  : get_ghost_body_color(ghost->identity);
        draw_glow_circle(center_pixels, radius_pixels, glow_color, GHOST_GLOW_INTENSITY);
        draw_ghost_body(center_pixels, radius_pixels, body_color, clock_seconds);
    }

    if (is_frightened)
    {
        draw_frightened_face(center_pixels, radius_pixels);
    }
    else
    {
        const float eye_radius = radius_pixels * GHOST_EYE_RADIUS_FACTOR;
        const float eye_offset_x = radius_pixels * GHOST_EYE_SPACING_FACTOR;
        const float eye_y = center_pixels.y - radius_pixels * GHOST_EYE_HEIGHT_FACTOR;
        draw_ghost_eye((Vector2)
        {
            center_pixels.x - eye_offset_x, eye_y
        }
        , eye_radius,
                       ghost->actor.current_direction);
        draw_ghost_eye((Vector2)
        {
            center_pixels.x + eye_offset_x, eye_y
        }
        , eye_radius,
                       ghost->actor.current_direction);
    }
}

/* ============================================================================
 * DRAWING: HUD AND OVERLAYS
 * ========================================================================== */

static void draw_life_icon(const Vector2 center_pixels)
{
    DrawCircleSector(center_pixels, HUD_BOTTOM_ICON_RADIUS_PIXELS,
                     ANGLE_RIGHT_DEGREES + HUD_BOTTOM_ICON_MOUTH_DEGREES,
                     FULL_CIRCLE_DEGREES - HUD_BOTTOM_ICON_MOUTH_DEGREES, PLAYER_CIRCLE_SEGMENTS,
                     COLOR_NEON_YELLOW);
}

static void draw_hud(const game_state_type *const game)
{
    const int left_anchor_x_pixels = MAZE_ORIGIN_X_PIXELS + HUD_SIDE_PADDING_PIXELS;
    const int center_anchor_x_pixels = WINDOW_WIDTH_PIXELS / TEXT_CENTER_DIVISOR;
    const int right_anchor_x_pixels =
        MAZE_ORIGIN_X_PIXELS + MAZE_WIDTH_PIXELS - HUD_SIDE_PADDING_PIXELS;

    /* Top row: score, high score, level. */
    draw_neon_text("SCORE", left_anchor_x_pixels, HUD_LABEL_Y_PIXELS, HUD_LABEL_FONT_SIZE,
                   COLOR_NEON_CYAN, ALIGN_LEFT);
    draw_neon_text(TextFormat("%06d", game->score_points), left_anchor_x_pixels, HUD_VALUE_Y_PIXELS,
                   HUD_VALUE_FONT_SIZE, COLOR_NEON_WHITE, ALIGN_LEFT);

    draw_neon_text("HI-SCORE", center_anchor_x_pixels, HUD_LABEL_Y_PIXELS, HUD_LABEL_FONT_SIZE,
                   COLOR_NEON_MAGENTA, ALIGN_CENTER);
    draw_neon_text(TextFormat("%06d", game->high_score_points), center_anchor_x_pixels,
                   HUD_VALUE_Y_PIXELS, HUD_VALUE_FONT_SIZE, COLOR_NEON_WHITE, ALIGN_CENTER);

    draw_neon_text("SECTOR", right_anchor_x_pixels, HUD_LABEL_Y_PIXELS, HUD_LABEL_FONT_SIZE,
                   COLOR_NEON_YELLOW, ALIGN_RIGHT);
    draw_neon_text(TextFormat("%02d", game->level_number), right_anchor_x_pixels,
                   HUD_VALUE_Y_PIXELS, HUD_VALUE_FONT_SIZE, COLOR_NEON_WHITE, ALIGN_RIGHT);

    /* Bottom row: remaining lives and a control hint. */
    const int bottom_row_top_y_pixels = MAZE_ORIGIN_Y_PIXELS + MAZE_HEIGHT_PIXELS;
    for (int life_index = 0; life_index < game->lives_remaining; ++life_index)
    {
        const Vector2 icon_center =
        {
            (float)(left_anchor_x_pixels + HUD_BOTTOM_ICON_SPACING_PIXELS * life_index) +
                HUD_BOTTOM_ICON_RADIUS_PIXELS,
            (float)(bottom_row_top_y_pixels + HUD_BOTTOM_CENTER_Y_OFFSET_PIXELS)
        }
        ;
        draw_life_icon(icon_center);
    }
    draw_neon_text("ARROWS / WASD: MOVE    P: PAUSE", right_anchor_x_pixels,
                   bottom_row_top_y_pixels + HUD_BOTTOM_HINT_Y_OFFSET_PIXELS, HUD_HINT_FONT_SIZE,
                   COLOR_HUD_HINT, ALIGN_RIGHT);
}

static void draw_score_popups(const game_state_type *const game)
{
    for (int popup_index = 0; popup_index < MAX_SCORE_POPUP_COUNT; ++popup_index)
    {
        const score_popup_type *const popup = &game->score_popups[popup_index];
        if (popup->remaining_seconds <= 0.0f)
        {
            continue;
        }
        const float fade_ratio = popup->remaining_seconds / SCORE_POPUP_DURATION_SECONDS;
        draw_neon_text(TextFormat("%d", popup->points), (int)popup->position_pixels.x,
                       (int)popup->position_pixels.y - POPUP_FONT_SIZE / TEXT_CENTER_DIVISOR,
                       POPUP_FONT_SIZE, Fade(COLOR_NEON_CYAN, fade_ratio), ALIGN_CENTER);
    }
}

/* Centered message with a dark plate behind it, placed under the ghost house. */
static void draw_banner(const char *const main_text, const Color main_color,
                        const char *const sub_text)
{
    const Vector2 banner_center =
        get_tile_center_pixels((tile_position_type)
        {
            BANNER_TILE_COLUMN, BANNER_TILE_ROW
        }
        );
    const int text_width_pixels = MeasureText(main_text, BANNER_FONT_SIZE);
    const int plate_height_pixels =
        BANNER_FONT_SIZE + BANNER_PADDING_PIXELS * BANNER_PADDING_SIDE_COUNT;
    const int plate_width_pixels =
        text_width_pixels + BANNER_PADDING_PIXELS * BANNER_PADDING_SIDE_COUNT;
    const int plate_top_y_pixels = (int)banner_center.y - plate_height_pixels / TEXT_CENTER_DIVISOR;

    DrawRectangle((int)banner_center.x - plate_width_pixels / TEXT_CENTER_DIVISOR,
                  plate_top_y_pixels, plate_width_pixels, plate_height_pixels,
                  Fade(COLOR_MAZE_FLOOR, BANNER_PLATE_ALPHA));
    draw_neon_text(main_text, (int)banner_center.x, plate_top_y_pixels + BANNER_PADDING_PIXELS,
                   BANNER_FONT_SIZE, main_color, ALIGN_CENTER);

    if (sub_text != NULL)
    {
        draw_neon_text(sub_text, (int)banner_center.x,
                       plate_top_y_pixels + plate_height_pixels + BANNER_SUBTEXT_OFFSET_PIXELS -
                           BANNER_SUBTEXT_FONT_SIZE,
                       BANNER_SUBTEXT_FONT_SIZE, COLOR_NEON_WHITE, ALIGN_CENTER);
    }
}

static void draw_title_overlay(const game_state_type *const game)
{
    const float clock_seconds = game->animation_clock_seconds;
    const int center_x_pixels = WINDOW_WIDTH_PIXELS / TEXT_CENTER_DIVISOR;
    const int title_y_pixels =
        MAZE_ORIGIN_Y_PIXELS + (int)((float)MAZE_HEIGHT_PIXELS * TITLE_MAIN_Y_FRACTION);

    DrawRectangle(MAZE_ORIGIN_X_PIXELS, MAZE_ORIGIN_Y_PIXELS, MAZE_WIDTH_PIXELS, MAZE_HEIGHT_PIXELS,
                  Fade(COLOR_OVERLAY_DIM, TITLE_OVERLAY_ALPHA));

    draw_glitch_text("CYBER-MAN", center_x_pixels, title_y_pixels, TITLE_MAIN_FONT_SIZE,
                     clock_seconds);
    draw_neon_text("2077", center_x_pixels, title_y_pixels + TITLE_SUBTITLE_Y_OFFSET_PIXELS,
                   TITLE_SUBTITLE_FONT_SIZE, COLOR_NEON_MAGENTA, ALIGN_CENTER);

    if (is_flash_on(clock_seconds, TITLE_BLINK_RATE_HZ))
    {
        draw_neon_text("PRESS ENTER TO JACK IN", center_x_pixels,
                       title_y_pixels + TITLE_PROMPT_Y_OFFSET_PIXELS, TITLE_PROMPT_FONT_SIZE,
                       COLOR_NEON_CYAN, ALIGN_CENTER);
    }

    const int info_y_pixels =
        title_y_pixels + TITLE_PROMPT_Y_OFFSET_PIXELS + TITLE_INFO_Y_OFFSET_PIXELS;
    draw_neon_text("EAT THE DATA SHARDS", center_x_pixels, info_y_pixels, TITLE_INFO_FONT_SIZE,
                   COLOR_NEON_WHITE, ALIGN_CENTER);
    draw_neon_text("OVERCLOCK TO HACK THE GHOSTS", center_x_pixels,
                   info_y_pixels + TITLE_INFO_LINE_SPACING_PIXELS, TITLE_INFO_FONT_SIZE,
                   COLOR_NEON_MAGENTA, ALIGN_CENTER);
    draw_neon_text("ARROWS / WASD TO MOVE", center_x_pixels,
                   info_y_pixels + TITLE_INFO_LINE_SPACING_PIXELS * TITLE_INFO_THIRD_LINE_INDEX,
                   TITLE_INFO_FONT_SIZE, COLOR_HUD_HINT, ALIGN_CENTER);
}

/* CRT-style scanlines and edge vignette over the whole frame. */
static void draw_post_processing(void)
{
    const Color scanline_color = Fade(COLOR_SCANLINE, SCANLINE_ALPHA);
    for (int line_y_pixels = 0; line_y_pixels < WINDOW_HEIGHT_PIXELS;
         line_y_pixels += SCANLINE_SPACING_PIXELS)
    {
        DrawRectangle(0, line_y_pixels, WINDOW_WIDTH_PIXELS, SCANLINE_THICKNESS_PIXELS,
                      scanline_color);
    }

    const Color vignette_dark = Fade(COLOR_SCANLINE, VIGNETTE_ALPHA);
    const Color vignette_clear = Fade(COLOR_SCANLINE, 0.0f);
    DrawRectangleGradientH(0, 0, VIGNETTE_WIDTH_PIXELS, WINDOW_HEIGHT_PIXELS, vignette_dark,
                           vignette_clear);
    DrawRectangleGradientH(WINDOW_WIDTH_PIXELS - VIGNETTE_WIDTH_PIXELS, 0, VIGNETTE_WIDTH_PIXELS,
                           WINDOW_HEIGHT_PIXELS, vignette_clear, vignette_dark);
}

/* Draws one complete frame for the current game phase. */
static void draw_game(const game_state_type *const game)
{
    draw_background(game->animation_clock_seconds);
    draw_maze(game);

    const bool are_ghosts_visible = (game->phase != GAME_PHASE_PLAYER_DYING) &&
                                    (game->phase != GAME_PHASE_LEVEL_COMPLETE) &&
                                    (game->phase != GAME_PHASE_GAME_OVER);

    if (game->phase == GAME_PHASE_PLAYER_DYING)
    {
        draw_player_death(game);
    }
    else if (game->phase != GAME_PHASE_GAME_OVER)
    {
        draw_player(&game->player);
    }

    if (are_ghosts_visible)
    {
        for (int ghost_index = 0; ghost_index < GHOST_IDENTITY_COUNT; ++ghost_index)
        {
            draw_ghost(game, &game->ghosts[ghost_index]);
        }
    }

    draw_score_popups(game);

    switch (game->phase)
    {
    case GAME_PHASE_TITLE:
        draw_title_overlay(game);
        break;
    case GAME_PHASE_READY:
        draw_banner("READY!", COLOR_NEON_YELLOW, NULL);
        break;
    case GAME_PHASE_PLAYING:
        if (game->is_paused)
        {
            DrawRectangle(MAZE_ORIGIN_X_PIXELS, MAZE_ORIGIN_Y_PIXELS, MAZE_WIDTH_PIXELS,
                          MAZE_HEIGHT_PIXELS, Fade(COLOR_OVERLAY_DIM, PAUSE_OVERLAY_ALPHA));
            draw_banner("PAUSED", COLOR_NEON_CYAN, "PRESS P TO RESUME");
        }
        break;
    case GAME_PHASE_LEVEL_COMPLETE:
        draw_banner("SECTOR CLEARED", COLOR_NEON_CYAN, NULL);
        break;
    case GAME_PHASE_GAME_OVER:
        draw_banner("GAME OVER", COLOR_NEON_RED, "PRESS ENTER TO REBOOT");
        break;
    case GAME_PHASE_PLAYER_DYING:
    default:
        break;
    }

    draw_hud(game);
    draw_post_processing();
}

/* ============================================================================
 * ENTRY POINT
 * ========================================================================== */

#if !defined(PL_GAME_MODULE_BUILDING)
int main(void)
{
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(WINDOW_WIDTH_PIXELS, WINDOW_HEIGHT_PIXELS, WINDOW_TITLE_TEXT);
    SetTargetFPS(TARGET_FRAMES_PER_SECOND);
    SetRandomSeed((unsigned int)time(NULL));

    game_state_type game_state =
    {
        0
    }
    ;
    initialize_game_state(&game_state);

    while (!WindowShouldClose())
    {
        /* Clamp the step so a long stall (window drag, breakpoint) cannot
         * teleport actors through walls. */
        const float frame_time_seconds = GetFrameTime();
        const float delta_seconds = (frame_time_seconds > MAX_FRAME_DELTA_SECONDS)
                                        ? MAX_FRAME_DELTA_SECONDS
                                        : frame_time_seconds;

        update_game(&game_state, delta_seconds);

        BeginDrawing();
        ClearBackground(COLOR_MAZE_FLOOR);
        draw_game(&game_state);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
#else
static bool module_configure(int argc, char **argv, void *memory, pl_game_module_config_t *config)
{
    (void)argc;
    (void)argv;
    (void)memory;
    config->windowed = true;
    config->width = WINDOW_WIDTH_PIXELS;
    config->height = WINDOW_HEIGHT_PIXELS;
    config->target_fps = TARGET_FRAMES_PER_SECOND;
    config->window_flags = FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT;
    snprintf(config->title, sizeof(config->title), "%s", WINDOW_TITLE_TEXT);
    return true;
}
static bool module_init(void *memory)
{
    SetRandomSeed((unsigned int)time(NULL));
    initialize_game_state((game_state_type *)memory);
    return true;
}
static bool module_frame(void *memory, float delta_seconds)
{
    game_state_type *game = (game_state_type *)memory;
    const float dt =
        delta_seconds > MAX_FRAME_DELTA_SECONDS ? MAX_FRAME_DELTA_SECONDS : delta_seconds;
    update_game(game, dt);
    BeginDrawing();
    ClearBackground(COLOR_MAZE_FLOOR);
    draw_game(game);
    EndDrawing();
    return true;
}
static void module_shutdown(void *memory)
{
    (void)memory;
}
static int module_exit_code(const void *memory)
{
    (void)memory;
    return 0;
}
static const pl_game_module_api_t game_api =
{
    PL_GAME_MODULE_API_VERSION,
                                               1,
                                               sizeof(game_state_type),
                                               module_configure,
                                               module_init,
                                               module_frame,
                                               module_shutdown,
                                               module_exit_code
                                               }
                                               ;
PL_GAME_MODULE_DEFINE_ENTRY(&game_api)
#endif
