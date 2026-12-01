/*
 * entity.c
 * ----------------------------------------------------------------------------
 * Fixed size pool of fat entities (see entity.h for the why).
 *
 * Slots are reused; each reuse bumps the slot's generation so handles held
 * elsewhere (the level's player handle, a guard's brain) turn into NULL
 * instead of silently pointing at a stranger.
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
        entity->half_width = 8.0f;
        entity->half_height = 8.0f;
        entity->radius = 8.0f;
        entity->brain_index = -1;
        entity->hook_anchor = -1;
        entity->travel_direction = 1;
        entity->color = WHITE;
        entity->size = 1.0f;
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

Rectangle entity_rect(const entity_t *const entity)
{
    Rectangle rect;
    rect.x = entity->x - entity->half_width;
    rect.y = entity->y - entity->half_height;
    rect.width = entity->half_width * 2.0f;
    rect.height = entity->half_height * 2.0f;
    return rect;
}

int entity_count_kind(const game_t *const game, const entity_kind_t kind)
{
    int count = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        if (entity_is_live(&game->entities[index]) &&
            game->entities[index].kind == kind)
        {
            ++count;
        }
    }
    return count;
}
