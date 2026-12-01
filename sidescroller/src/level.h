/*
 * level.h
 * ----------------------------------------------------------------------------
 * Stage data and the wave director.
 *
 * A stage is a long strip of floor split into "arenas".  Each wave has a
 * lock point: when the camera reaches it the camera stops, the wave's
 * enemies arrive on a timeline (from the left, from the right, or dropping
 * from above) and the camera stays locked until every wave member is down.
 * The final wave of every stage is its boss.
 * ----------------------------------------------------------------------------
 */

#ifndef LEVEL_H
#define LEVEL_H

#include <stdbool.h>

#include "entity.h"

#define MAX_SPAWNS_PER_WAVE   10
#define MAX_WAVES_PER_STAGE   8
#define MAX_PROPS_PER_STAGE   16
#define STAGE_COUNT           3

typedef enum stage_theme_e
{
    STAGE_THEME_DOCKS = 0,
    STAGE_THEME_MARKET,
    STAGE_THEME_ROOFTOPS,
    STAGE_THEME_COUNT
} stage_theme_t;

typedef enum spawn_side_e
{
    SPAWN_SIDE_LEFT = 0,
    SPAWN_SIDE_RIGHT,
    SPAWN_SIDE_DROP          /* falls in from above the screen               */
} spawn_side_t;

typedef struct spawn_def_s
{
    enemy_type_t type;
    spawn_side_t side;
    float        depth_fraction;  /* 0 = back of the floor, 1 = front        */
    float        delay;           /* seconds after the wave starts           */
    float        screen_fraction; /* DROP only: 0 = left edge, 1 = right     */
} spawn_def_t;

typedef struct wave_def_s
{
    float       lock_x;           /* camera x where this wave begins         */
    int         spawn_count;
    spawn_def_t spawns[MAX_SPAWNS_PER_WAVE];
} wave_def_t;

typedef struct prop_def_s
{
    prop_type_t   type;
    float         x;
    float         depth_fraction;
    pickup_type_t contents;
} prop_def_t;

typedef struct stage_def_s
{
    const char   *name;
    const char   *subtitle;
    stage_theme_t theme;
    float         length;         /* stage width in pixels                   */
    int           wave_count;
    wave_def_t    waves[MAX_WAVES_PER_STAGE];
    int           prop_count;
    prop_def_t    props[MAX_PROPS_PER_STAGE];
} stage_def_t;

/* Runtime state of the stage being played. */
typedef struct level_state_s
{
    int             stage_index;
    int             next_wave;        /* index of the wave not yet started   */
    bool            wave_active;
    float           wave_time;
    bool            spawned[MAX_SPAWNS_PER_WAVE];
    int             extra_spawns_done;/* bonus punks for co-op               */
    float           intro_timer;      /* stage title banner                  */
    float           go_timer;         /* "GO ->" arrow after a wave          */
    float           clear_timer;      /* counts down after the boss falls    */
    bool            stage_cleared;
    float           boss_banner_timer;
    entity_handle_t boss;
} level_state_t;

const stage_def_t *level_get_stage(int stage_index);

/* Clears the world and builds stage `stage_index` (props, camera, timers).
 * Players are placed by the caller (game.c). */
void level_start_stage(game_t *game, int stage_index);

/* Runs the wave director: triggers waves, spawns enemies, detects clears. */
void level_update(game_t *game, float delta_seconds);

/* Spawns one enemy entering from `side`.  Used by waves and boss summons. */
entity_t *level_spawn_enemy(game_t *game, enemy_type_t type, spawn_side_t side,
                            float depth_fraction, float screen_fraction,
                            bool wave_member);

/* Converts a 0..1 depth fraction into a floor y. */
float level_depth_to_y(float depth_fraction);

#endif /* LEVEL_H */
