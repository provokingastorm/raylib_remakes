/*
 * entity.c
 * ----------------------------------------------------------------------------
 * Fixed size pool of fat entities (see entity.h for the why).
 *
 * Slots are reused; each reuse bumps the slot's generation so handles held
 * by other entities (attack targets, projectile owners, AI targets) turn
 * into NULL instead of silently pointing at a stranger.
 * ----------------------------------------------------------------------------
 */

#include "entity.h"

#include <string.h>

#include "game.h"

entity_t *entity_spawn(game_t *const game, const entity_kind_t kind)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (entity->kind != ENTITY_KIND_NONE)
        {
            continue;
        }

        const unsigned int next_generation = entity->generation + 1u;
        memset(entity, 0, sizeof(*entity));
        entity->generation = next_generation;
        entity->kind = kind;

        /* Defaults that make a zeroed entity behave sensibly. */
        entity->facing = 1;
        entity->scale = 1.0f;
        entity->gravity_scale = 1.0f;
        entity->radius = DEFAULT_BODY_RADIUS;
        entity->height = DEFAULT_HURTBOX_HEIGHT;
        entity->damage_scale = 1.0f;
        entity->reach_scale = 1.0f;
        entity->attack_speed_scale = 1.0f;
        entity->brain_index = -1;
        entity->player_index = -1;
        entity->on_ground = true;
        entity->color = WHITE;
        entity->last_attacker = ENTITY_HANDLE_NONE;
        entity->ai_target = ENTITY_HANDLE_NONE;
        entity->owner = ENTITY_HANDLE_NONE;
        return entity;
    }
    return NULL;
}

void entity_destroy(entity_t *const entity)
{
    if (entity != NULL && entity->kind != ENTITY_KIND_NONE)
    {
        entity->flags |= ENTITY_FLAG_PENDING_DESTROY;
    }
}

/* Returns a slot to the pool, releasing its AI brain if it had one. */
static void free_slot(game_t *const game, entity_t *const entity)
{
    if (entity->brain_index >= 0 && entity->brain_index < MAX_BRAINS)
    {
        game->brain_used[entity->brain_index] = false;
    }
    entity->brain_index = -1;
    entity->kind = ENTITY_KIND_NONE;
    entity->flags = ENTITY_FLAG_NONE;
}

void entity_flush_destroyed(game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (entity->kind != ENTITY_KIND_NONE &&
            (entity->flags & ENTITY_FLAG_PENDING_DESTROY) != 0u)
        {
            free_slot(game, entity);
        }
    }
}

void entity_clear_all(game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (entity->kind != ENTITY_KIND_NONE)
        {
            free_slot(game, entity);
        }
    }
    for (int brain = 0; brain < MAX_BRAINS; ++brain)
    {
        game->brain_used[brain] = false;
    }
}

entity_handle_t entity_get_handle(const game_t *const game,
                                  const entity_t *const entity)
{
    if (entity == NULL || entity < game->entities ||
        entity >= game->entities + MAX_ENTITIES)
    {
        return ENTITY_HANDLE_NONE;
    }
    entity_handle_t handle;
    handle.index = (int)(entity - game->entities);
    handle.generation = entity->generation;
    return handle;
}

entity_t *entity_from_handle(game_t *const game, const entity_handle_t handle)
{
    if (handle.index < 0 || handle.index >= MAX_ENTITIES)
    {
        return NULL;
    }
    entity_t *const entity = &game->entities[handle.index];
    if (entity->generation != handle.generation || !entity_is_live(entity))
    {
        return NULL;
    }
    return entity;
}

bool entity_is_live(const entity_t *const entity)
{
    return entity != NULL && entity->kind != ENTITY_KIND_NONE &&
           (entity->flags & ENTITY_FLAG_PENDING_DESTROY) == 0u;
}

bool entity_has_flag(const entity_t *const entity, const unsigned int flag)
{
    return (entity->flags & flag) == flag;
}

int entity_count_wave_enemies(const game_t *const game)
{
    int count = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        /* Corpses still lying on the floor no longer hold the wave. */
        if (entity_is_live(entity) && entity->kind == ENTITY_KIND_ENEMY &&
            entity_has_flag(entity, ENTITY_FLAG_WAVE_MEMBER) &&
            entity->state != FIGHTER_STATE_DEAD)
        {
            ++count;
        }
    }
    return count;
}
