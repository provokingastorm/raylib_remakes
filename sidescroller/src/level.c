/*
 * level.c
 * ----------------------------------------------------------------------------
 * Stage data and the wave director (see level.h).
 *
 * Reading a wave row
 *   { ENEMY_PUNK, SPAWN_SIDE_RIGHT, 0.3f, 1.0f, 0.0f }
 *     type        which archetype
 *     side        LEFT / RIGHT walk in from beyond that edge,
 *                 DROP falls in at screen_fraction across the view
 *     depth       0 = back of the floor .. 1 = front
 *     delay       seconds after the wave locks the camera
 * ----------------------------------------------------------------------------
 */

#include "level.h"

#include <math.h>
#include <stddef.h>

#include "ai.h"
#include "audio.h"
#include "camera.h"
#include "fighter.h"
#include "game.h"
#include "items.h"

#define BOSS_BANNER_SECONDS 2.6f
#define COOP_EXTRA_FIRST_DELAY 1.2f
#define COOP_EXTRA_INTERVAL 1.6f
#define COOP_HEALTH_SCALE 0.35f
#define COOP_BOSS_HEALTH_SCALE 0.50f

/* ========================================================================== */
/* Stage table                                                                */
/* ========================================================================== */

static const stage_def_t stage_defs[STAGE_COUNT] =
{
    /* ---- Stage 1 -------------------------------------------------------- */
    {
        .name = "HARBOR DOCKS",
        .subtitle = "Night shift at pier nine",
        .theme = STAGE_THEME_DOCKS,
        .length = 3000.0f,
        .wave_count = 5,
        .waves =
        {
            {
                .lock_x = 0.0f, .spawn_count = 3, .spawns =
                {
                {
                    ENEMY_PUNK, SPAWN_SIDE_RIGHT, 0.30f, 1.0f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK, SPAWN_SIDE_RIGHT, 0.75f, 1.8f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK, SPAWN_SIDE_LEFT,  0.50f, 4.0f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 560.0f, .spawn_count = 4, .spawns =
                {
                {
                    ENEMY_PUNK,   SPAWN_SIDE_RIGHT, 0.20f, 0.0f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER, SPAWN_SIDE_RIGHT, 0.85f, 0.6f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,   SPAWN_SIDE_LEFT,  0.60f, 1.8f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,   SPAWN_SIDE_RIGHT, 0.50f, 3.5f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 1150.0f, .spawn_count = 5, .spawns =
                {
                {
                    ENEMY_SLASHER, SPAWN_SIDE_RIGHT, 0.30f, 0.0f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_DROP,  0.60f, 0.8f, 0.70f
                }
                ,
                {
                    ENEMY_SLASHER, SPAWN_SIDE_LEFT,  0.70f, 2.2f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_RIGHT, 0.50f, 3.2f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER,  SPAWN_SIDE_RIGHT, 0.90f, 4.5f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 1760.0f, .spawn_count = 3, .spawns =
                {
                {
                    ENEMY_BRUTE, SPAWN_SIDE_RIGHT, 0.50f, 0.0f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,  SPAWN_SIDE_LEFT,  0.25f, 1.2f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,  SPAWN_SIDE_RIGHT, 0.80f, 2.8f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 2360.0f, .spawn_count = 3, .spawns =
                {
                {
                    ENEMY_BOSS_DOCKS, SPAWN_SIDE_RIGHT, 0.50f, 0.6f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,       SPAWN_SIDE_LEFT,  0.30f, 5.0f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,       SPAWN_SIDE_LEFT,  0.80f, 9.0f, 0.0f
                }
                ,
            }
            }
            ,
        }
        ,
        .prop_count = 6,
        .props =
        {
            {
                PROP_CRATE,     420.0f,  0.25f, PICKUP_SODA
            }
            ,
            {
                PROP_BARREL,    900.0f,  0.80f, PICKUP_COIN
            }
            ,
            {
                PROP_CRATE,     1420.0f, 0.20f, PICKUP_NOODLES
            }
            ,
            {
                PROP_TRASH_CAN, 1620.0f, 0.85f, PICKUP_BATTERY
            }
            ,
            {
                PROP_BARREL,    2100.0f, 0.30f, PICKUP_SODA
            }
            ,
            {
                PROP_CRATE,     2260.0f, 0.75f, PICKUP_COIN
            }
            ,
        }
        ,
    }
    ,

    /* ---- Stage 2 -------------------------------------------------------- */
    {
        .name = "NIGHT MARKET",
        .subtitle = "Lanterns, noodles and knives",
        .theme = STAGE_THEME_MARKET,
        .length = 3400.0f,
        .wave_count = 5,
        .waves =
        {
            {
                .lock_x = 300.0f, .spawn_count = 4, .spawns =
                {
                {
                    ENEMY_SLASHER, SPAWN_SIDE_RIGHT, 0.30f, 0.0f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_RIGHT, 0.70f, 0.6f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER,  SPAWN_SIDE_LEFT,  0.50f, 2.0f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_RIGHT, 0.50f, 3.2f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 900.0f, .spawn_count = 5, .spawns =
                {
                {
                    ENEMY_PUNK,    SPAWN_SIDE_DROP,  0.40f, 0.0f, 0.30f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_DROP,  0.70f, 0.3f, 0.70f
                }
                ,
                {
                    ENEMY_SLASHER, SPAWN_SIDE_RIGHT, 0.50f, 1.6f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER,  SPAWN_SIDE_RIGHT, 0.90f, 2.6f, 0.0f
                }
                ,
                {
                    ENEMY_SLASHER, SPAWN_SIDE_LEFT,  0.20f, 3.6f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 1500.0f, .spawn_count = 4, .spawns =
                {
                {
                    ENEMY_BRUTE,  SPAWN_SIDE_LEFT,  0.50f, 0.0f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER, SPAWN_SIDE_RIGHT, 0.20f, 1.0f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER, SPAWN_SIDE_RIGHT, 0.80f, 2.0f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,   SPAWN_SIDE_RIGHT, 0.50f, 3.5f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 2100.0f, .spawn_count = 5, .spawns =
                {
                {
                    ENEMY_SLASHER, SPAWN_SIDE_RIGHT, 0.20f, 0.0f, 0.0f
                }
                ,
                {
                    ENEMY_SLASHER, SPAWN_SIDE_RIGHT, 0.80f, 0.4f, 0.0f
                }
                ,
                {
                    ENEMY_SLASHER, SPAWN_SIDE_LEFT,  0.50f, 1.2f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_LEFT,  0.30f, 2.5f, 0.0f
                }
                ,
                {
                    ENEMY_BRUTE,   SPAWN_SIDE_RIGHT, 0.60f, 4.0f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 2760.0f, .spawn_count = 1, .spawns =
                {
                {
                    ENEMY_BOSS_MARKET, SPAWN_SIDE_RIGHT, 0.50f, 0.6f, 0.0f
                }
                ,
            }
            }
            ,
        }
        ,
        .prop_count = 6,
        .props =
        {
            {
                PROP_CRATE,     520.0f,  0.80f, PICKUP_COIN
            }
            ,
            {
                PROP_TRASH_CAN, 720.0f,  0.20f, PICKUP_SODA
            }
            ,
            {
                PROP_BARREL,    1260.0f, 0.50f, PICKUP_NOODLES
            }
            ,
            {
                PROP_CRATE,     1820.0f, 0.85f, PICKUP_BATTERY
            }
            ,
            {
                PROP_TRASH_CAN, 2420.0f, 0.30f, PICKUP_SODA
            }
            ,
            {
                PROP_CRATE,     2620.0f, 0.70f, PICKUP_EXTRA_LIFE
            }
            ,
        }
        ,
    }
    ,

    /* ---- Stage 3 -------------------------------------------------------- */
    {
        .name = "SKYLINE ROOFTOPS",
        .subtitle = "The penthouse at the top",
        .theme = STAGE_THEME_ROOFTOPS,
        .length = 3800.0f,
        .wave_count = 6,
        .waves =
        {
            {
                .lock_x = 200.0f, .spawn_count = 4, .spawns =
                {
                {
                    ENEMY_PUNK,    SPAWN_SIDE_RIGHT, 0.20f, 0.0f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_RIGHT, 0.80f, 0.5f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER,  SPAWN_SIDE_RIGHT, 0.50f, 1.5f, 0.0f
                }
                ,
                {
                    ENEMY_SLASHER, SPAWN_SIDE_LEFT,  0.50f, 2.5f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 800.0f, .spawn_count = 4, .spawns =
                {
                {
                    ENEMY_BRUTE,   SPAWN_SIDE_RIGHT, 0.40f, 0.0f, 0.0f
                }
                ,
                {
                    ENEMY_SLASHER, SPAWN_SIDE_DROP,  0.70f, 1.0f, 0.50f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_LEFT,  0.20f, 2.0f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER,  SPAWN_SIDE_RIGHT, 0.90f, 3.0f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 1400.0f, .spawn_count = 6, .spawns =
                {
                {
                    ENEMY_PUNK,    SPAWN_SIDE_DROP,  0.30f, 0.0f, 0.20f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_DROP,  0.60f, 0.2f, 0.50f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_DROP,  0.90f, 0.4f, 0.80f
                }
                ,
                {
                    ENEMY_SLASHER, SPAWN_SIDE_RIGHT, 0.50f, 2.0f, 0.0f
                }
                ,
                {
                    ENEMY_SLASHER, SPAWN_SIDE_LEFT,  0.50f, 3.0f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER,  SPAWN_SIDE_RIGHT, 0.20f, 4.0f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 2050.0f, .spawn_count = 3, .spawns =
                {
                {
                    ENEMY_BRUTE,  SPAWN_SIDE_LEFT,  0.30f, 0.0f, 0.0f
                }
                ,
                {
                    ENEMY_BRUTE,  SPAWN_SIDE_RIGHT, 0.70f, 0.5f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER, SPAWN_SIDE_RIGHT, 0.50f, 2.5f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 2600.0f, .spawn_count = 6, .spawns =
                {
                {
                    ENEMY_SLASHER, SPAWN_SIDE_RIGHT, 0.20f, 0.0f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER,  SPAWN_SIDE_RIGHT, 0.80f, 0.5f, 0.0f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_LEFT,  0.50f, 1.5f, 0.0f
                }
                ,
                {
                    ENEMY_SLASHER, SPAWN_SIDE_DROP,  0.50f, 2.5f, 0.60f
                }
                ,
                {
                    ENEMY_PUNK,    SPAWN_SIDE_RIGHT, 0.40f, 3.5f, 0.0f
                }
                ,
                {
                    ENEMY_TOSSER,  SPAWN_SIDE_LEFT,  0.90f, 4.5f, 0.0f
                }
                ,
            }
            }
            ,
            {
                .lock_x = 3160.0f, .spawn_count = 1, .spawns =
                {
                {
                    ENEMY_BOSS_KINGPIN, SPAWN_SIDE_RIGHT, 0.50f, 0.6f, 0.0f
                }
                ,
            }
            }
            ,
        }
        ,
        .prop_count = 6,
        .props =
        {
            {
                PROP_TRASH_CAN, 420.0f,  0.80f, PICKUP_SODA
            }
            ,
            {
                PROP_CRATE,     1120.0f, 0.20f, PICKUP_BATTERY
            }
            ,
            {
                PROP_BARREL,    1720.0f, 0.85f, PICKUP_NOODLES
            }
            ,
            {
                PROP_CRATE,     2360.0f, 0.25f, PICKUP_COIN
            }
            ,
            {
                PROP_BARREL,    2500.0f, 0.80f, PICKUP_SODA
            }
            ,
            {
                PROP_CRATE,     2920.0f, 0.50f, PICKUP_NOODLES
            }
            ,
        }
        ,
    }
    ,
}
;

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

const stage_def_t *level_get_stage(const int stage_index)
{
    if (stage_index < 0 || stage_index >= STAGE_COUNT)
    {
        return &stage_defs[0];
    }
    return &stage_defs[stage_index];
}

float level_depth_to_y(const float depth_fraction)
{
    return FLOOR_TOP_Y + depth_fraction * (FLOOR_BOTTOM_Y - FLOOR_TOP_Y);
}

/* Extra punks per wave for co-op (one per player beyond the first). */
static int coop_extra_count(const game_t *const game)
{
    const int players = game_joined_player_count(game);
    return players > 1 ? players - 1 : 0;
}

/* ========================================================================== */
/* Spawning                                                                   */
/* ========================================================================== */

entity_t *level_spawn_enemy(game_t *const game, const enemy_type_t type, const spawn_side_t side,
                            const float depth_fraction, const float screen_fraction,
                            const bool wave_member)
{
    static int next_slot = 0;

    entity_t *const entity = entity_spawn(game, ENTITY_KIND_ENEMY);
    if (entity == NULL)
    {
        return NULL;
    }

    const int extra_players = game_joined_player_count(game) - 1;
    const bool is_boss = type >= ENEMY_BOSS_DOCKS;
    const float health_scale = 1.0f + (float)(extra_players > 0 ? extra_players : 0) *
                                          (is_boss ? COOP_BOSS_HEALTH_SCALE : COOP_HEALTH_SCALE);
    fighter_setup_enemy(entity, type, health_scale);

    entity->y = level_depth_to_y(depth_fraction);
    entity->ai_slot = next_slot++;
    switch (side)
    {
    case SPAWN_SIDE_LEFT:
        entity->x = camera_left(game) - OFFSCREEN_SPAWN_MARGIN;
        entity->facing = 1;
        entity->ai_entering = true;
        break;
    case SPAWN_SIDE_RIGHT:
        entity->x = camera_right(game) + OFFSCREEN_SPAWN_MARGIN;
        entity->facing = -1;
        entity->ai_entering = true;
        break;
    case SPAWN_SIDE_DROP:
    default:
        entity->x = camera_left(game) + 40.0f + screen_fraction * ((float)VIRTUAL_WIDTH - 80.0f);
        entity->z = RESPAWN_DROP_HEIGHT;
        entity->on_ground = false;
        entity->flags |= ENTITY_FLAG_CLAMP_TO_SCREEN;
        fighter_set_state(entity, FIGHTER_STATE_DROP_IN);
        break;
    }
    if (wave_member)
    {
        entity->flags |= ENTITY_FLAG_WAVE_MEMBER;
    }

    if (!ai_attach_brain(game, entity))
    {
        entity_destroy(entity); /* brain pool exhausted: skip this one */
        return NULL;
    }
    return entity;
}

void level_start_stage(game_t *const game, const int stage_index)
{
    const stage_def_t *const stage = level_get_stage(stage_index);
    level_state_t *const level = &game->level;

    entity_clear_all(game);

    level->stage_index = stage_index;
    level->next_wave = 0;
    level->wave_active = false;
    level->wave_time = 0.0f;
    level->extra_spawns_done = 0;
    level->intro_timer = STAGE_INTRO_SECONDS;
    level->go_timer = 0.0f;
    level->clear_timer = 0.0f;
    level->stage_cleared = false;
    level->boss_banner_timer = 0.0f;
    level->boss = ENTITY_HANDLE_NONE;
    for (int index = 0; index < MAX_SPAWNS_PER_WAVE; ++index)
    {
        level->spawned[index] = false;
    }

    camera_reset(game, 0.0f);
    game->camera.limit_x =
        stage->wave_count > 0 ? stage->waves[0].lock_x : stage->length - (float)VIRTUAL_WIDTH;

    for (int index = 0; index < stage->prop_count; ++index)
    {
        const prop_def_t *const prop = &stage->props[index];
        items_spawn_prop(game, prop->type, prop->x, level_depth_to_y(prop->depth_fraction),
                         prop->contents);
    }

    audio_play_music(game, audio_music_for_theme(stage->theme));
}

/* ========================================================================== */
/* Wave director                                                              */
/* ========================================================================== */

static void begin_wave(game_t *const game, const wave_def_t *const wave)
{
    level_state_t *const level = &game->level;
    level->wave_active = true;
    level->wave_time = 0.0f;
    level->extra_spawns_done = 0;
    level->go_timer = 0.0f;
    for (int index = 0; index < MAX_SPAWNS_PER_WAVE; ++index)
    {
        level->spawned[index] = false;
    }
    game->camera.locked = true;
    game->camera.limit_x = wave->lock_x;
}

/* When the boss falls, the rest of the gang gives up too. */
static void defeat_remaining_enemies(game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity) || entity->kind != ENTITY_KIND_ENEMY || entity->health <= 0)
        {
            continue;
        }
        entity->health = 0;
        entity->attack_id = ATTACK_NONE;
        fighter_set_state(entity, FIGHTER_STATE_KNOCKED);
        entity->vz = 200.0f;
        entity->z = entity->z > 1.0f ? entity->z : 1.0f;
        entity->on_ground = false;
        entity->vx = entity->x < game->camera.x + (float)VIRTUAL_WIDTH * 0.5f ? -120.0f : 120.0f;
    }
}

/* Spawns every timeline entry whose delay has passed. */
static bool run_wave_timeline(game_t *const game, const wave_def_t *const wave)
{
    level_state_t *const level = &game->level;
    bool all_spawned = true;

    for (int index = 0; index < wave->spawn_count; ++index)
    {
        if (level->spawned[index])
        {
            continue;
        }
        const spawn_def_t *const spawn = &wave->spawns[index];
        if (level->wave_time < spawn->delay)
        {
            all_spawned = false;
            continue;
        }
        entity_t *const enemy = level_spawn_enemy(
            game, spawn->type, spawn->side, spawn->depth_fraction, spawn->screen_fraction, true);
        level->spawned[index] = true;
        if (enemy != NULL && entity_has_flag(enemy, ENTITY_FLAG_BOSS))
        {
            level->boss = entity_get_handle(game, enemy);
            level->boss_banner_timer = BOSS_BANNER_SECONDS;
            audio_play(game, SFX_BOSS_ROAR, 0.0f);
        }
    }

    /* Co-op reinforcements, alternating sides. */
    const int extras = coop_extra_count(game);
    while (level->extra_spawns_done < extras)
    {
        const float delay =
            COOP_EXTRA_FIRST_DELAY + (float)level->extra_spawns_done * COOP_EXTRA_INTERVAL;
        if (level->wave_time < delay)
        {
            all_spawned = false;
            break;
        }
        const spawn_side_t side =
            (level->extra_spawns_done % 2) == 0 ? SPAWN_SIDE_LEFT : SPAWN_SIDE_RIGHT;
        level_spawn_enemy(game, ENEMY_PUNK, side, 0.2f + 0.3f * (float)level->extra_spawns_done,
                          0.5f, true);
        level->extra_spawns_done += 1;
    }
    return all_spawned;
}

static float decay(const float value, const float delta_seconds)
{
    return value > delta_seconds ? value - delta_seconds : 0.0f;
}

void level_update(game_t *const game, const float delta_seconds)
{
    const stage_def_t *const stage = level_get_stage(game->level.stage_index);
    level_state_t *const level = &game->level;

    level->intro_timer = decay(level->intro_timer, delta_seconds);
    level->go_timer = decay(level->go_timer, delta_seconds);
    level->boss_banner_timer = decay(level->boss_banner_timer, delta_seconds);

    if (level->stage_cleared)
    {
        level->clear_timer -= delta_seconds;
        if (level->clear_timer <= 0.0f)
        {
            game_set_screen(game, GAME_SCREEN_STAGE_CLEAR);
        }
        return;
    }

    /* Boss down: everyone else goes down with them. */
    entity_t *const boss = entity_from_handle(game, level->boss);
    if (boss != NULL && boss->health <= 0)
    {
        defeat_remaining_enemies(game);
    }

    if (!level->wave_active)
    {
        if (level->next_wave < stage->wave_count)
        {
            const wave_def_t *const wave = &stage->waves[level->next_wave];
            game->camera.limit_x = wave->lock_x;
            if (game->camera.x >= wave->lock_x - 0.5f)
            {
                begin_wave(game, wave);
            }
        }
        else
        {
            game->camera.limit_x = stage->length - (float)VIRTUAL_WIDTH;
        }
        return;
    }

    level->wave_time += delta_seconds;
    const wave_def_t *const wave = &stage->waves[level->next_wave];
    const bool all_spawned = run_wave_timeline(game, wave);
    if (!all_spawned || entity_count_wave_enemies(game) > 0)
    {
        return;
    }

    /* Wave cleared. */
    level->wave_active = false;
    game->camera.locked = false;
    level->next_wave += 1;
    if (level->next_wave >= stage->wave_count)
    {
        level->stage_cleared = true;
        level->clear_timer = STAGE_CLEAR_DELAY_SECONDS;
        audio_play(game, SFX_ONE_UP, 0.0f);
    }
    else
    {
        level->go_timer = GO_ARROW_SECONDS;
        game->camera.limit_x = stage->waves[level->next_wave].lock_x;
        audio_play(game, SFX_GO, 0.0f);
    }
}
