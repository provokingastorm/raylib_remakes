/*
 * physics.c
 * ----------------------------------------------------------------------------
 * 2.5D movement (see physics.h).  Physics never decides gameplay outcomes;
 * it only moves things and reports landings through `just_landed` and
 * `landing_speed`, which the fighter state machine reacts to.
 * ----------------------------------------------------------------------------
 */

#include "physics.h"

#include <math.h>

#include "camera.h"
#include "game.h"

#define LANDING_SPEED_FOR_BOUNCE   60.0f
#define SEPARATION_RANGE_SCALE     1.6f

/* Moves a value toward zero by `amount` without crossing it. */
static float approach_zero(const float value, const float amount)
{
    if (value > amount)
    {
        return value - amount;
    }
    if (value < -amount)
    {
        return value + amount;
    }
    return 0.0f;
}

/* Gravity, landing and bouncing on the z axis. */
static void integrate_height(entity_t *const entity, const float delta_seconds)
{
    if (!entity_has_flag(entity, ENTITY_FLAG_GRAVITY))
    {
        return;
    }

    const bool was_airborne = !entity->on_ground;
    if (entity->z > 0.0f || entity->vz > 0.0f)
    {
        entity->vz -= GRAVITY * entity->gravity_scale * delta_seconds;
        entity->on_ground = false;
    }

    if (entity->z <= 0.0f && (entity->vz <= 0.0f || !entity->on_ground))
    {
        const float fall_speed = -entity->vz;
        entity->z = 0.0f;
        if (entity->bounce > 0.0f && fall_speed > LANDING_SPEED_FOR_BOUNCE)
        {
            entity->vz = fall_speed * entity->bounce; /* stays airborne */
            entity->on_ground = false;
            return;
        }
        entity->vz = 0.0f;
        entity->on_ground = true;
        if (was_airborne)
        {
            entity->just_landed = true;
            entity->landing_speed = fall_speed;
        }
    }
}

/* Keeps fighters on the floor band, inside the stage and, when flagged,
 * inside the camera view.  Knocked bodies bounce off the screen edges. */
static void apply_bounds(const game_t *const game, entity_t *const entity,
                         const float stage_length)
{
    if (entity_has_flag(entity, ENTITY_FLAG_CLAMP_TO_FLOOR))
    {
        if (entity->y < FLOOR_TOP_Y)
        {
            entity->y = FLOOR_TOP_Y;
            entity->vy = entity->vy < 0.0f ? 0.0f : entity->vy;
        }
        if (entity->y > FLOOR_BOTTOM_Y)
        {
            entity->y = FLOOR_BOTTOM_Y;
            entity->vy = entity->vy > 0.0f ? 0.0f : entity->vy;
        }
    }

    if (!entity_has_flag(entity, ENTITY_FLAG_FIGHTER))
    {
        return;
    }

    float left = SCREEN_EDGE_MARGIN;
    float right = stage_length - SCREEN_EDGE_MARGIN;
    if (entity_has_flag(entity, ENTITY_FLAG_CLAMP_TO_SCREEN))
    {
        const float view_left = camera_left(game) + SCREEN_EDGE_MARGIN;
        const float view_right = camera_right(game) - SCREEN_EDGE_MARGIN;
        left = view_left > left ? view_left : left;
        right = view_right < right ? view_right : right;
    }

    const bool is_knocked = entity->state == FIGHTER_STATE_KNOCKED;
    if (entity->x < left)
    {
        entity->x = left;
        if (entity->vx < 0.0f)
        {
            entity->vx = is_knocked ? -entity->vx * WALL_BOUNCE_FACTOR : 0.0f;
        }
    }
    if (entity->x > right)
    {
        entity->x = right;
        if (entity->vx > 0.0f)
        {
            entity->vx = is_knocked ? -entity->vx * WALL_BOUNCE_FACTOR : 0.0f;
        }
    }
}

/* Can this entity be nudged by crowd separation right now? */
static bool wants_separation(const entity_t *const entity)
{
    return entity_is_live(entity) &&
           entity_has_flag(entity, ENTITY_FLAG_SEPARATE) &&
           entity->on_ground && entity->state != FIGHTER_STATE_KNOCKED &&
           entity->state != FIGHTER_STATE_DEAD &&
           entity->state != FIGHTER_STATE_DOWN;
}

/* Soft push between enemies so a crowd spreads out instead of stacking
 * into one sprite.  Depth counts double so they also line up in rows. */
static void separate_crowd(game_t *const game, const float delta_seconds)
{
    for (int first = 0; first < MAX_ENTITIES; ++first)
    {
        entity_t *const a = &game->entities[first];
        if (!wants_separation(a))
        {
            continue;
        }
        for (int second = first + 1; second < MAX_ENTITIES; ++second)
        {
            entity_t *const b = &game->entities[second];
            if (!wants_separation(b))
            {
                continue;
            }

            const float dx = b->x - a->x;
            const float dy = (b->y - a->y) * SEPARATION_DEPTH_WEIGHT;
            const float range = (a->radius * a->scale + b->radius * b->scale) *
                                SEPARATION_RANGE_SCALE;
            const float distance_squared = dx * dx + dy * dy;
            if (distance_squared >= range * range)
            {
                continue;
            }

            const float distance = sqrtf(distance_squared);
            float push_x = 1.0f;
            float push_y = 0.0f;
            if (distance > 0.001f)
            {
                push_x = dx / distance;
                push_y = dy / distance;
            }
            const float overlap = 1.0f - distance / range;
            const float push = SEPARATION_SPEED * overlap * delta_seconds;
            a->x -= push_x * push;
            a->y -= push_y * push * 0.5f;
            b->x += push_x * push;
            b->y += push_y * push * 0.5f;
        }
    }
}

void physics_update(game_t *const game, const float delta_seconds)
{
    const float stage_length = level_get_stage(game->level.stage_index)->length;

    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        /* Frozen fighters keep their landing flag until they thaw. */
        if (entity_has_flag(entity, ENTITY_FLAG_FIGHTER) &&
            entity->hitstop_time > 0.0f)
        {
            continue;
        }

        entity->just_landed = false;
        entity->x += entity->vx * delta_seconds;
        entity->y += entity->vy * delta_seconds;
        entity->z += entity->vz * delta_seconds;
        integrate_height(entity, delta_seconds);

        if (entity_has_flag(entity, ENTITY_FLAG_FRICTION) && entity->on_ground)
        {
            const float slow = GROUND_FRICTION * delta_seconds;
            entity->vx = approach_zero(entity->vx, slow);
            entity->vy = approach_zero(entity->vy, slow);
        }

        apply_bounds(game, entity, stage_length);
    }

    separate_crowd(game, delta_seconds);
}
