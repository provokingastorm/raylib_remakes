/*
 * entity.c
 * ----------------------------------------------------------------------------
 * Fixed size pool of fat entities (see entity.h for the why).
 *
 * Slots are reused; each reuse bumps the slot's generation so handles held
 * elsewhere (a vehicle's driver, an AI's target, the camera) turn into NULL
 * instead of silently pointing at a stranger.
 * ----------------------------------------------------------------------------
 */

#include "entity.h"

#include <math.h>
#include <string.h>

#include "game.h"

entity_t *entity_spawn(game_t *const game, const entity_kind_t kind)
{
    /* Start the search where the last one ended so freed slots near the
     * front are not hammered and handles stay unique for longer. */
    /* A co-op client's own entities (particles) live above the slots it
     * mirrors from the host. */
    const bool client = game->net.role == NET_ROLE_CLIENT;
    const int first = client ? MAX_SIM_ENTITIES : 0;
    const int span = client ? MAX_LOCAL_ENTITIES : MAX_SIM_ENTITIES;
    if (game->next_entity_slot < first || game->next_entity_slot >= first + span)
    {
        game->next_entity_slot = first;
    }
    for (int count = 0; count < span; ++count)
    {
        const int index = first + (game->next_entity_slot - first + count) % span;
        entity_t *const entity = &game->entities[index];
        if (entity->kind != ENTITY_KIND_NONE)
        {
            continue;
        }
        game->next_entity_slot = index + 1;

        const unsigned int next_generation = entity->generation + 1u;
        memset(entity, 0, sizeof(*entity));
        entity->generation = next_generation;
        entity->kind = kind;

        /* Defaults that make a zeroed entity behave sensibly. */
        entity->brain_index = -1;
        entity->cover_box = -1;
        entity->walk_block = -1;
        entity->route_from = -1;
        entity->route_to = -1;
        entity->route_next = -1;
        entity->parking_slot = -1;
        entity->district_lock = -1;
        entity->target = ENTITY_HANDLE_NONE;
        entity->vehicle = ENTITY_HANDLE_NONE;
        entity->vehicle_action_target = ENTITY_HANDLE_NONE;
        entity->owner = ENTITY_HANDLE_NONE;
        entity->last_attacker = ENTITY_HANDLE_NONE;
        for (int seat = 0; seat <= MAX_SEATS; ++seat)
        {
            entity->occupants[seat] = ENTITY_HANDLE_NONE;
        }
        entity->color = WHITE;
        entity->size = 1.0f;
        entity->accuracy = 1.0f;
        entity->on_ground = true;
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
    if (game->net.role == NET_ROLE_HOST && entity->kind != ENTITY_KIND_PARTICLE)
    {
        netgame_entity_freed(game, (int)(entity - game->entities), entity->generation);
    }
    if (entity->brain_index >= 0 && entity->brain_index < MAX_BRAINS)
    {
        pl_behavior_actor_stop(&game->brains[entity->brain_index]);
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
        if (entity->kind != ENTITY_KIND_NONE && (entity->flags & ENTITY_FLAG_PENDING_DESTROY) != 0u)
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

entity_handle_t entity_get_handle(const game_t *const game, const entity_t *const entity)
{
    if (entity == NULL || entity < game->entities || entity >= game->entities + MAX_ENTITIES)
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

const entity_t *entity_from_handle_const(const game_t *const game, const entity_handle_t handle)
{
    if (handle.index < 0 || handle.index >= MAX_ENTITIES)
    {
        return NULL;
    }
    const entity_t *const entity = &game->entities[handle.index];
    if (entity->generation != handle.generation || !entity_is_live(entity))
    {
        return NULL;
    }
    return entity;
}

bool entity_handle_equals(const entity_handle_t a, const entity_handle_t b)
{
    return a.index == b.index && a.generation == b.generation;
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

int entity_count_kind(const game_t *const game, const entity_kind_t kind)
{
    int count = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        if (entity_is_live(&game->entities[index]) && game->entities[index].kind == kind)
        {
            ++count;
        }
    }
    return count;
}

bool entity_attach_brain(game_t *const game, entity_t *const entity)
{
    for (int brain = 0; brain < MAX_BRAINS; ++brain)
    {
        if (!game->brain_used[brain])
        {
            game->brain_used[brain] = true;
            entity->brain_index = brain;
            return true;
        }
    }
    return false;
}

Vector3 entity_lerp_position(const entity_t *const entity, const float alpha)
{
    const Vector3 a = entity->prev_position;
    const Vector3 b = entity->position;
    /* A teleport (respawn, entering a car) should not smear across the city. */
    const float dx = b.x - a.x;
    const float dz = b.z - a.z;
    if (dx * dx + dz * dz > 25.0f)
    {
        return b;
    }
    return CLITERAL(Vector3)
    {
        a.x + (b.x - a.x) * alpha, a.y + (b.y - a.y) * alpha,
                              a.z + (b.z - a.z) * alpha
                              }
                              ;
}

float entity_lerp_yaw(const entity_t *const entity, const float alpha)
{
    return entity->prev_yaw + wrap_angle(entity->yaw - entity->prev_yaw) * alpha;
}

Vector3 yaw_forward(const float yaw)
{
    return CLITERAL(Vector3)
    {
        sinf(yaw), 0.0f, cosf(yaw)
    }
    ;
}

Vector3 yaw_right(const float yaw)
{
    return CLITERAL(Vector3)
    {
        -cosf(yaw), 0.0f, sinf(yaw)
    }
    ;
}

float yaw_from_direction(const float x, const float z)
{
    return atan2f(x, z);
}

float wrap_angle(float angle)
{
    while (angle > PI)
    {
        angle -= 2.0f * PI;
    }
    while (angle < -PI)
    {
        angle += 2.0f * PI;
    }
    return angle;
}
