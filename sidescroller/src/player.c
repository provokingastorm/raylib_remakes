/*
 * player.c
 * ----------------------------------------------------------------------------
 * Player system (see player.h).
 *
 * A slot whose device is INPUT_DEVICE_NONE is a bot: the attract demo on the
 * title screen (and the screenshot capture tool) use a tiny autopilot that
 * writes the same intent fields a human's gamepad would.
 * ----------------------------------------------------------------------------
 */

#include "player.h"

#include <math.h>
#include <stdio.h>

#include "petelib_random.h"

#include "audio.h"
#include "camera.h"
#include "combat.h"
#include "fighter.h"
#include "game.h"
#include "level.h"
#include "particles.h"
#include "roster.h"

#define DEAD_LINGER_SECONDS     1.2f
#define RESPAWN_SCREEN_INSET    90.0f
#define BOT_ATTACK_DEPTH        8.0f
#define BOT_ATTACK_DISTANCE     26.0f
#define BOT_SPECIAL_CROWD       2
#define BOT_CROWD_RADIUS        70.0f

/* ========================================================================== */
/* Spawning                                                                   */
/* ========================================================================== */

entity_t *player_spawn(game_t *const game, const int slot_index, const float x,
                       const float y)
{
    player_slot_t *const slot = &game->players[slot_index];
    entity_t *const entity = entity_spawn(game, ENTITY_KIND_PLAYER);
    if (entity == NULL)
    {
        return NULL;
    }
    fighter_setup_player(entity, slot->fighter);
    entity->player_index = slot_index;
    entity->x = x;
    entity->y = y;
    entity->facing = 1;
    slot->entity = entity_get_handle(game, entity);
    slot->respawn_timer = 0.0f;
    return entity;
}

void player_spawn_all(game_t *const game)
{
    int spawned = 0;
    for (int slot_index = 0; slot_index < MAX_PLAYERS; ++slot_index)
    {
        const player_slot_t *const slot = &game->players[slot_index];
        if (!slot->joined || slot->out)
        {
            continue;
        }
        const float x = camera_left(game) + PLAYER_START_X +
                        (float)spawned * PLAYER_START_SPACING;
        const float y = level_depth_to_y(0.25f + 0.18f * (float)spawned);
        player_spawn(game, slot_index, x, y);
        ++spawned;
    }
}

/* Drops a fresh fighter in from above after a lost life. */
static void respawn(game_t *const game, const int slot_index)
{
    const float x = camera_left(game) + RESPAWN_SCREEN_INSET +
                    (float)slot_index * PLAYER_START_SPACING;
    entity_t *const entity =
        player_spawn(game, slot_index, x, level_depth_to_y(0.5f));
    if (entity == NULL)
    {
        return;
    }
    entity->z = RESPAWN_DROP_HEIGHT;
    entity->on_ground = false;
    entity->invulnerable_time = RESPAWN_INVULNERABLE_SECONDS;
    fighter_set_state(entity, FIGHTER_STATE_DROP_IN);
}

/* ========================================================================== */
/* Controllers                                                                */
/* ========================================================================== */

/* Human: copy the virtual pad into intent.  Presses become short buffers so
 * an attack pressed a few frames early still comes out. */
static void apply_device_input(const game_t *const game,
                               const input_device_t device,
                               entity_t *const entity)
{
    const input_pad_t *const pad = &game->input.pads[device];
    entity->intent_move_x = pad->move.x;
    entity->intent_move_y = pad->move.y;
    entity->intent_run = pad->run;
    entity->intent_face = 0;

    if (pad->pressed[INPUT_BUTTON_ATTACK])
    {
        entity->intent_attack_buffer = INPUT_BUFFER_SECONDS;
    }
    if (pad->pressed[INPUT_BUTTON_JUMP])
    {
        entity->intent_jump_buffer = INPUT_BUFFER_SECONDS;
    }
    if (pad->pressed[INPUT_BUTTON_SPECIAL])
    {
        entity->intent_special_buffer = INPUT_BUFFER_SECONDS;
    }
    if (pad->pressed[INPUT_BUTTON_DODGE])
    {
        entity->intent_dodge_buffer = INPUT_BUFFER_SECONDS;
    }
}

/* Nearest living enemy, weighting depth distance double. */
static entity_t *find_nearest_enemy(game_t *const game,
                                    const entity_t *const from,
                                    int *const out_crowd)
{
    entity_t *best = NULL;
    float best_distance = 1.0e9f;
    int crowd = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const other = &game->entities[index];
        if (!entity_is_live(other) || other->kind != ENTITY_KIND_ENEMY ||
            !fighter_is_targetable(other) || other->ai_entering)
        {
            continue;
        }
        const float dx = fabsf(other->x - from->x);
        const float dy = fabsf(other->y - from->y) * 2.0f;
        const float distance = dx + dy;
        if (distance < BOT_CROWD_RADIUS)
        {
            ++crowd;
        }
        if (distance < best_distance)
        {
            best_distance = distance;
            best = other;
        }
    }
    *out_crowd = crowd;
    return best;
}

/* Bot: walk toward the nearest enemy, line up, mash the string, use the
 * special when crowded, walk right when the screen is clear. */
static void apply_autopilot(game_t *const game, entity_t *const entity)
{
    entity->intent_move_x = 0.0f;
    entity->intent_move_y = 0.0f;
    entity->intent_run = false;
    entity->intent_face = 0;

    int crowd = 0;
    const entity_t *const enemy = find_nearest_enemy(game, entity, &crowd);
    if (enemy == NULL)
    {
        /* Nothing to fight: head right to scroll the stage. */
        entity->intent_move_x = 1.0f;
        entity->intent_run = game->level.go_timer > 0.0f;
        const float middle = level_depth_to_y(0.5f);
        entity->intent_move_y = (middle - entity->y) / 30.0f;
        return;
    }

    const float side = entity->x < enemy->x ? -1.0f : 1.0f;
    const float goal_x = enemy->x + side * BOT_ATTACK_DISTANCE * 0.8f;
    const float dx = goal_x - entity->x;
    const float dy = enemy->y - entity->y;
    const bool lined_up = fabsf(dy) < BOT_ATTACK_DEPTH;
    const bool close = fabsf(enemy->x - entity->x) < BOT_ATTACK_DISTANCE +
                                                         enemy->radius;

    if (!close || !lined_up)
    {
        entity->intent_move_x = fmaxf(-1.0f, fminf(1.0f, dx / 20.0f));
        entity->intent_move_y = fmaxf(-1.0f, fminf(1.0f, dy / 10.0f));
    }
    entity->intent_face = enemy->x > entity->x ? 1 : -1;

    if (close && lined_up)
    {
        const bool crowded = crowd >= BOT_SPECIAL_CROWD &&
                             entity->special_meter >= SPECIAL_METER_COST;
        if (crowded && pl_random_chance(0.05f))
        {
            entity->intent_special_buffer = INPUT_BUFFER_SECONDS;
        }
        else if (pl_random_chance(0.35f))
        {
            entity->intent_attack_buffer = INPUT_BUFFER_SECONDS;
        }
    }
    else if (lined_up && fabsf(dx) < 90.0f && pl_random_chance(0.01f))
    {
        entity->intent_jump_buffer = INPUT_BUFFER_SECONDS;
    }
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

void player_update(game_t *const game, const float delta_seconds)
{
    for (int slot_index = 0; slot_index < MAX_PLAYERS; ++slot_index)
    {
        player_slot_t *const slot = &game->players[slot_index];
        if (!slot->joined)
        {
            continue;
        }

        entity_t *const entity = entity_from_handle(game, slot->entity);
        if (entity == NULL)
        {
            /* Waiting to respawn. */
            if (!slot->out && slot->respawn_timer > 0.0f)
            {
                slot->respawn_timer -= delta_seconds;
                if (slot->respawn_timer <= 0.0f)
                {
                    respawn(game, slot_index);
                }
            }
            continue;
        }

        if (slot->device == INPUT_DEVICE_NONE)
        {
            apply_autopilot(game, entity);
            if (game->demo_invincible && entity->health < entity->max_health / 2)
            {
                entity->health = entity->max_health;
            }
        }
        else
        {
            apply_device_input(game, slot->device, entity);
        }

        if (entity->combo_timer > 0.0f)
        {
            entity->combo_timer -= delta_seconds;
            if (entity->combo_timer <= 0.0f)
            {
                entity->combo_count = 0;
            }
        }

        /* Lost a life. */
        if (entity->state == FIGHTER_STATE_DEAD &&
            entity->state_time >= DEAD_LINGER_SECONDS)
        {
            slot->lives -= 1;
            entity_destroy(entity);
            slot->entity = ENTITY_HANDLE_NONE;
            if (slot->lives > 0)
            {
                slot->respawn_timer = RESPAWN_DELAY_SECONDS;
            }
            else
            {
                slot->lives = 0;
                slot->out = true;
            }
        }
    }
}

/* ========================================================================== */
/* Queries and scoring                                                        */
/* ========================================================================== */

entity_t *player_get_entity(game_t *const game, const int slot_index)
{
    if (slot_index < 0 || slot_index >= MAX_PLAYERS ||
        !game->players[slot_index].joined)
    {
        return NULL;
    }
    return entity_from_handle(game, game->players[slot_index].entity);
}

void player_add_score(game_t *const game, const entity_t *const player_entity,
                      const int points)
{
    if (player_entity == NULL || player_entity->kind != ENTITY_KIND_PLAYER ||
        player_entity->player_index < 0 || points <= 0)
    {
        return;
    }
    player_slot_t *const slot = &game->players[player_entity->player_index];
    const int before = slot->score / EXTRA_LIFE_SCORE_STEP;
    slot->score += points;
    const int after = slot->score / EXTRA_LIFE_SCORE_STEP;
    if (after > before)
    {
        slot->lives += 1;
        audio_play(game, SFX_ONE_UP, 0.0f);
        particles_spawn_text(game, player_entity->x, player_entity->y,
                             player_entity->z + 64.0f, "1UP", COLOR_GOLD);
    }
}

void player_on_hit_landed(game_t *const game, entity_t *const player_entity,
                          const float meter_gain)
{
    (void)game;
    player_entity->combo_count += 1;
    player_entity->combo_timer = COMBO_TIMEOUT_SECONDS;
    player_entity->special_meter += meter_gain;
    if (player_entity->special_meter > SPECIAL_METER_MAX)
    {
        player_entity->special_meter = SPECIAL_METER_MAX;
    }
}

bool player_any_in_game(const game_t *const game)
{
    for (int slot_index = 0; slot_index < MAX_PLAYERS; ++slot_index)
    {
        const player_slot_t *const slot = &game->players[slot_index];
        if (slot->joined && !slot->out)
        {
            return true;
        }
    }
    return false;
}

float player_average_x(game_t *const game, const float fallback)
{
    float total = 0.0f;
    int count = 0;
    for (int slot_index = 0; slot_index < MAX_PLAYERS; ++slot_index)
    {
        const entity_t *const entity = player_get_entity(game, slot_index);
        if (entity != NULL && entity->state != FIGHTER_STATE_DEAD)
        {
            total += entity->x;
            ++count;
        }
    }
    return count > 0 ? total / (float)count : fallback;
}
