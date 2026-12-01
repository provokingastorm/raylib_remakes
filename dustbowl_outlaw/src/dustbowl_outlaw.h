/*
 * dustbowl_outlaw.h
 * ----------------------------------------------------------------------------
 * Configuration and types shared by the game logic (dustbowl_outlaw.c) and
 * the renderer (dustbowl_graphics.c).  Drawing-only tuning values live in
 * dustbowl_graphics.c.
 * ----------------------------------------------------------------------------
 */

#ifndef DUSTBOWL_OUTLAW_H
#define DUSTBOWL_OUTLAW_H

#include <stdbool.h>

#include "raylib.h"

/* ========================================================================== */
/* Configuration: window                                                      */
/* ========================================================================== */

#define SCREEN_WIDTH                 1280
#define SCREEN_HEIGHT                720
#define TARGET_FRAMES_PER_SECOND     60
#define WINDOW_TITLE                 "Dustbowl Outlaw"
#define MAX_FRAME_TIME_SECONDS       0.05f   /* clamps huge frame spikes       */

/* Bump when game_t changes meaning without changing size, so a hot reload
 * starts a fresh game instead of misreading the old state. */
#define DUSTBOWL_STATE_VERSION       1

/* ========================================================================== */
/* Configuration: generic math helpers                                        */
/* ========================================================================== */

#define HALF                         0.5f
#define FULL_CIRCLE_RADIANS          (2.0f * PI)
#define HALF_CIRCLE_RADIANS          PI
#define QUARTER_CIRCLE_RADIANS       (PI * 0.5f)
#define SMALL_DISTANCE_EPSILON       0.0001f

/* ========================================================================== */
/* Configuration: world                                                       */
/* ========================================================================== */

#define TILE_SIZE                    64
#define WORLD_WIDTH_TILES            60
#define WORLD_HEIGHT_TILES           40
#define WORLD_WIDTH_PIXELS           ((float)(WORLD_WIDTH_TILES * TILE_SIZE))
#define WORLD_HEIGHT_PIXELS          ((float)(WORLD_HEIGHT_TILES * TILE_SIZE))
#define WORLD_BORDER_THICKNESS       48.0f   /* unplayable strip behind fence  */

/* ========================================================================== */
/* Configuration: colors (western palette)                                    */
/* ========================================================================== */

#define COLOR_DUST                   CLITERAL(Color){ 230, 205, 160, 255 }
#define COLOR_BLOOD                  CLITERAL(Color){ 150,  30,  28, 255 }
#define COLOR_BRASS                  CLITERAL(Color){ 214, 170,  70, 255 }

/* ========================================================================== */
/* Configuration: player                                                      */
/* ========================================================================== */

#define PLAYER_RADIUS                16.0f
#define PLAYER_MOVE_SPEED            250.0f
#define PLAYER_MAX_HEALTH            100
#define PLAYER_INVULNERABLE_SECONDS  0.45f
#define PLAYER_HIT_KNOCKBACK_SPEED   280.0f
#define PLAYER_KNOCKBACK_DECAY       9.0f
#define PLAYER_WALK_CYCLE_SPEED      14.0f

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
#define GUN_BARREL_LENGTH            28.0f
#define GUN_TOTAL_LENGTH             (GUN_STOCK_LENGTH + GUN_BARREL_LENGTH)
#define GUN_RECOIL_VISUAL_PIXELS     9.0f
#define GUN_RECOIL_RECOVERY_SPEED    70.0f
#define MUZZLE_FLASH_SECONDS         0.06f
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
#define PISTOL_BARREL_LENGTH         17.0f
#define PISTOL_TOTAL_LENGTH          PISTOL_BARREL_LENGTH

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
#define BANDIT_GUN_LENGTH            24.0f

/* Rattlesnake: fast melee enemy. */
#define SNAKE_RADIUS                 11.0f
#define SNAKE_MAX_HEALTH             14
#define SNAKE_MOVE_SPEED             175.0f
#define SNAKE_CONTACT_DAMAGE         12
#define SNAKE_WIGGLE_FREQUENCY       9.0f
#define SNAKE_WIGGLE_SIDE_SPEED      0.55f   /* fraction of move speed         */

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

#define SHELL_ICON_WIDTH             16
#define SHELL_ICON_HEIGHT            34
#define SHELL_ICON_GAP               6
#define SHELL_BASE_HEIGHT            10
#define BULLET_ICON_WIDTH            12
#define BULLET_ICON_HEIGHT           26
#define BULLET_ICON_GAP              5
#define BULLET_CASE_HEIGHT           17      /* brass part below the lead tip  */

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

/* Static tuning data for one weapon; see weapon_definitions in
 * dustbowl_outlaw.c. */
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
/* Shared game helpers (defined in dustbowl_outlaw.c)                         */
/* ========================================================================== */

/* Static tuning data for every weapon, indexed by weapon_type_t. */
extern const weapon_definition_t weapon_definitions[WEAPON_TYPE_COUNT];

const weapon_definition_t *get_equipped_weapon(const player_t *player);

/* World position of the end of the barrel (muzzle). */
Vector2 get_player_muzzle_position(const player_t *player);

#endif /* DUSTBOWL_OUTLAW_H */
