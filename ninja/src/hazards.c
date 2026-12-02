/*
 * hazards.c
 * ----------------------------------------------------------------------------
 * Blades, arrow traps and projectiles (see hazards.h).
 * ----------------------------------------------------------------------------
 */

#include "hazards.h"

#include <math.h>

#include "audio.h"
#include "game.h"
#include "level.h"
#include "particles.h"
#include "player.h"

#define ARROW_HALF_LENGTH 11.0f
#define ARROW_HALF_THICKNESS 2.5f
#define SHURIKEN_HALF_SIZE 5.0f
#define ARROW_SOUND_VOLUME 0.35f

/* ========================================================================== */
/* Blades                                                                     */
/* ========================================================================== */

void hazards_spawn_blade(game_t *const game, const int tile_x, const int tile_y,
                         const bool vertical)
{
    const level_state_t *const level = &game->level;
    entity_t *const blade = entity_spawn(game, ENTITY_KIND_BLADE);
    if (blade == NULL)
    {
        return;
    }
    blade->x = (float)(tile_x * TILE_SIZE) + (float)TILE_SIZE * 0.5f;
    blade->y = (float)(tile_y * TILE_SIZE) + (float)TILE_SIZE * 0.5f;
    blade->radius = BLADE_RADIUS;
    blade->axis_vertical = vertical;
    blade->flags |= ENTITY_FLAG_LETHAL;
    blade->travel_direction = 1;
    blade->anim_time = (float)(tile_x + tile_y) * 0.3f;

    /* The track runs to the nearest blocking tile in each direction. */
    const int step_x = vertical ? 0 : 1;
    const int step_y = vertical ? 1 : 0;
    int low = 0;
    while (!level_tile_blocks(level, tile_x - step_x * (low + 1), tile_y - step_y * (low + 1)) &&
           low < GRID_WIDTH)
    {
        ++low;
    }
    int high = 0;
    while (!level_tile_blocks(level, tile_x + step_x * (high + 1), tile_y + step_y * (high + 1)) &&
           high < GRID_WIDTH)
    {
        ++high;
    }
    const float center = vertical ? blade->y : blade->x;
    const float inset = (float)TILE_SIZE * 0.5f - BLADE_RADIUS; /* edge touches */
    blade->travel_min = center - (float)(low * TILE_SIZE) - inset;
    blade->travel_max = center + (float)(high * TILE_SIZE) + inset;
}

static void update_blade(entity_t *const blade, const float delta_seconds)
{
    blade->anim_time += delta_seconds;
    float *const position = blade->axis_vertical ? &blade->y : &blade->x;
    *position += (float)blade->travel_direction * BLADE_SPEED * delta_seconds;
    if (*position >= blade->travel_max)
    {
        *position = blade->travel_max;
        blade->travel_direction = -1;
    }
    else if (*position <= blade->travel_min)
    {
        *position = blade->travel_min;
        blade->travel_direction = 1;
    }
}

/* ========================================================================== */
/* Projectiles                                                                */
/* ========================================================================== */

entity_t *hazards_spawn_projectile(game_t *const game, const projectile_type_t type,
                                   const Vector2 position, const Vector2 velocity)
{
    entity_t *const projectile = entity_spawn(game, ENTITY_KIND_PROJECTILE);
    if (projectile == NULL)
    {
        return NULL;
    }
    projectile->projectile_type = type;
    projectile->x = position.x;
    projectile->y = position.y;
    projectile->vx = velocity.x;
    projectile->vy = velocity.y;
    projectile->flags |= ENTITY_FLAG_LETHAL;
    projectile->lifetime = PROJECTILE_LIFETIME;
    projectile->angle = atan2f(velocity.y, velocity.x);
    if (type == PROJECTILE_ARROW)
    {
        const bool horizontal = fabsf(velocity.x) >= fabsf(velocity.y);
        projectile->half_width = horizontal ? ARROW_HALF_LENGTH : ARROW_HALF_THICKNESS;
        projectile->half_height = horizontal ? ARROW_HALF_THICKNESS : ARROW_HALF_LENGTH;
    }
    else
    {
        projectile->half_width = SHURIKEN_HALF_SIZE;
        projectile->half_height = SHURIKEN_HALF_SIZE;
        projectile->spin = 18.0f;
    }
    return projectile;
}

static void update_projectile(game_t *const game, entity_t *const projectile,
                              const float delta_seconds)
{
    projectile->x += projectile->vx * delta_seconds;
    projectile->y += projectile->vy * delta_seconds;
    projectile->angle += projectile->spin * delta_seconds;
    projectile->anim_time += delta_seconds;
    projectile->lifetime -= delta_seconds;

    /* The tip is what hits the wall. */
    const float speed = sqrtf(projectile->vx * projectile->vx + projectile->vy * projectile->vy);
    const float reach = fmaxf(projectile->half_width, projectile->half_height);
    Vector2 tip =
    {
        projectile->x, projectile->y
    }
    ;
    if (speed > 0.0f)
    {
        tip.x += projectile->vx / speed * reach;
        tip.y += projectile->vy / speed * reach;
    }
    const int tile_x = (int)floorf(tip.x / (float)TILE_SIZE);
    const int tile_y = (int)floorf(tip.y / (float)TILE_SIZE);
    if (level_tile_blocks(&game->level, tile_x, tile_y) || projectile->lifetime <= 0.0f)
    {
        particles_sparks(game, tip, 4, (Color)
        {
            255, 220, 170, 255
        }
        );
        audio_play_volume(game, SFX_THUNK, 0.1f, 0.35f);
        entity_destroy(projectile);
    }
}

/* ========================================================================== */
/* Arrow traps                                                                */
/* ========================================================================== */

static Vector2 direction_vector(const direction_t direction)
{
    switch (direction)
    {
    case DIRECTION_UP:
        return (Vector2)
        {
            0.0f, -1.0f
        }
        ;
    case DIRECTION_DOWN:
        return (Vector2)
        {
            0.0f, 1.0f
        }
        ;
    case DIRECTION_LEFT:
        return (Vector2)
        {
            -1.0f, 0.0f
        }
        ;
    case DIRECTION_RIGHT:
    default:
        return (Vector2)
        {
            1.0f, 0.0f
        }
        ;
    }
}

static void fire_traps(game_t *const game, const float delta_seconds)
{
    const level_state_t *const level = &game->level;
    const float now = level->attempt_time;
    const float before = now - delta_seconds;
    if (now < ARROW_TRAP_GRACE_SECONDS || delta_seconds <= 0.0f)
    {
        return;
    }
    bool fired_any = false;
    for (int index = 0; index < level->trap_count; ++index)
    {
        const trap_t *const trap = &level->traps[index];
        const float cycle_before = floorf((before + trap->phase) / ARROW_TRAP_PERIOD);
        const float cycle_now = floorf((now + trap->phase) / ARROW_TRAP_PERIOD);
        if (cycle_now <= cycle_before)
        {
            continue;
        }
        const Vector2 direction = direction_vector(trap->direction);
        const Vector2 center =
        {
            (float)(trap->tile_x * TILE_SIZE) + (float)TILE_SIZE * 0.5f,
                                 (float)(trap->tile_y * TILE_SIZE) + (float)TILE_SIZE * 0.5f
                                 }
                                 ;
        const float offset = (float)TILE_SIZE * 0.5f + ARROW_HALF_LENGTH * 0.5f;
        const Vector2 muzzle =
        {
            center.x + direction.x * offset, center.y + direction.y * offset
        }
        ;
        hazards_spawn_projectile(game, PROJECTILE_ARROW, muzzle,
                                 (Vector2)
                                 {
                                     direction.x * ARROW_SPEED, direction.y * ARROW_SPEED
                                 }
                                 );
        particles_puff(game, muzzle, 2, (Color)
        {
            210, 200, 190, 110
        }
        );
        fired_any = true;
    }
    if (fired_any)
    {
        audio_play_volume(game, SFX_ARROW, 0.12f, ARROW_SOUND_VOLUME);
    }
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

static death_cause_t cause_for(const entity_t *const hazard)
{
    if (hazard->kind == ENTITY_KIND_BLADE)
    {
        return DEATH_BLADE;
    }
    return hazard->projectile_type == PROJECTILE_SHURIKEN ? DEATH_SHURIKEN : DEATH_ARROW;
}

void hazards_update(game_t *const game, const float delta_seconds)
{
    fire_traps(game, delta_seconds);

    entity_t *const player = player_get(game);
    const bool vulnerable = player != NULL && player->player_state == PLAYER_STATE_ALIVE;
    const Rectangle body = vulnerable ? entity_rect(player) : (Rectangle)
    {
        0
    }
    ;

    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        if (entity->kind == ENTITY_KIND_BLADE)
        {
            update_blade(entity, delta_seconds);
            if (vulnerable && level_rect_touches_circle(body, (Vector2)
            {
                entity->x, entity->y
            }
            ,
                                                        BLADE_KILL_RADIUS))
            {
                player_kill(game, cause_for(entity));
            }
        }
        else if (entity->kind == ENTITY_KIND_PROJECTILE)
        {
            update_projectile(game, entity, delta_seconds);
            if (vulnerable && entity_is_live(entity) &&
                CheckCollisionRecs(body, entity_rect(entity)))
            {
                player_kill(game, cause_for(entity));
                entity_destroy(entity);
            }
        }
    }
}
