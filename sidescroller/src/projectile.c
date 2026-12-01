/*
 * projectile.c
 * ----------------------------------------------------------------------------
 * Bottles and shockwaves (see projectile.h).
 * ----------------------------------------------------------------------------
 */

#include "projectile.h"

#include <math.h>
#include <stddef.h>

#include "audio.h"
#include "camera.h"
#include "combat.h"
#include "game.h"
#include "particles.h"

#define BOTTLE_FLIGHT_SECONDS   0.62f   /* lobs are aimed to land in this time */
#define BOTTLE_RELEASE_HEIGHT   40.0f
#define BOTTLE_MIN_SPEED        80.0f
#define BOTTLE_MAX_SPEED        420.0f
#define BOTTLE_SPIN             14.0f
#define SHOCKWAVE_OFFSET        22.0f
#define SHOCKWAVE_DUST_CHANCE   0.35f
#define OFFSCREEN_KILL_MARGIN   120.0f

static void spawn_bottle(game_t *const game, entity_t *const owner)
{
    entity_t *const bottle = entity_spawn(game, ENTITY_KIND_PROJECTILE);
    if (bottle == NULL)
    {
        return;
    }
    bottle->projectile_type = PROJECTILE_BOTTLE;
    bottle->team = owner->team;
    bottle->owner = entity_get_handle(game, owner);
    bottle->flags |= ENTITY_FLAG_GRAVITY | ENTITY_FLAG_SHADOW;
    bottle->x = owner->x + (float)owner->facing * 12.0f * owner->scale;
    bottle->y = owner->y;
    bottle->z = owner->z + BOTTLE_RELEASE_HEIGHT * owner->scale;
    bottle->on_ground = false;
    bottle->radius = BOTTLE_RADIUS;
    bottle->damage = BOTTLE_DAMAGE;
    bottle->spin = BOTTLE_SPIN * (float)owner->facing;
    bottle->gravity_scale = 0.7f;

    /* Aim: pick vz so the arc lands after BOTTLE_FLIGHT_SECONDS, and vx so
     * it lands where the target is standing now. */
    const float gravity = GRAVITY * bottle->gravity_scale;
    const float flight = BOTTLE_FLIGHT_SECONDS;
    bottle->vz = (0.5f * gravity * flight * flight - bottle->z) / flight;

    float distance = 200.0f;
    const entity_t *const target = entity_from_handle(game, owner->ai_target);
    if (target != NULL)
    {
        distance = fabsf(target->x - bottle->x);
    }
    float speed = distance / flight;
    speed = speed < BOTTLE_MIN_SPEED ? BOTTLE_MIN_SPEED : speed;
    speed = speed > BOTTLE_MAX_SPEED ? BOTTLE_MAX_SPEED : speed;
    bottle->vx = (float)owner->facing * speed;
}

static void spawn_shockwave(game_t *const game, entity_t *const owner,
                            const int direction)
{
    entity_t *const wave = entity_spawn(game, ENTITY_KIND_PROJECTILE);
    if (wave == NULL)
    {
        return;
    }
    wave->projectile_type = PROJECTILE_SHOCKWAVE;
    wave->team = owner->team;
    wave->owner = entity_get_handle(game, owner);
    wave->x = owner->x + (float)direction * SHOCKWAVE_OFFSET * owner->scale;
    wave->y = owner->y;
    wave->z = 0.0f;
    wave->vx = (float)direction * SHOCKWAVE_SPEED;
    wave->facing = direction;
    wave->radius = SHOCKWAVE_RADIUS;
    wave->damage = SHOCKWAVE_DAMAGE;
    wave->lifetime = SHOCKWAVE_LIFETIME;
    wave->max_lifetime = SHOCKWAVE_LIFETIME;
}

void projectile_spawn_from(game_t *const game, entity_t *const owner,
                           const projectile_type_t type)
{
    switch (type)
    {
        case PROJECTILE_BOTTLE:
            spawn_bottle(game, owner);
            break;
        case PROJECTILE_SHOCKWAVE:
            spawn_shockwave(game, owner, -1);
            spawn_shockwave(game, owner, 1);
            break;
        default:
            break;
    }
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

static void shatter(game_t *const game, entity_t *const bottle)
{
    particles_spawn_shards(game, bottle->x, bottle->y, bottle->z, 8);
    audio_play(game, SFX_GLASS, 0.12f);
    entity_destroy(bottle);
}

static bool already_hit(game_t *const game, const entity_t *const projectile,
                        const entity_t *const target)
{
    const entity_handle_t handle = entity_get_handle(game, target);
    for (int index = 0; index < projectile->hit_target_count; ++index)
    {
        if (projectile->hit_targets[index].index == handle.index &&
            projectile->hit_targets[index].generation == handle.generation)
        {
            return true;
        }
    }
    return false;
}

/* Returns true when the projectile was used up by a hit. */
static bool collide(game_t *const game, entity_t *const projectile)
{
    const bool is_shockwave = projectile->projectile_type == PROJECTILE_SHOCKWAVE;
    const float depth = is_shockwave ? SHOCKWAVE_DEPTH : BOTTLE_DEPTH;

    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const target = &game->entities[index];
        if (!entity_has_flag(target, ENTITY_FLAG_FIGHTER) ||
            target->team == projectile->team ||
            !combat_is_hittable(target) ||
            already_hit(game, projectile, target))
        {
            continue;
        }
        const float reach = projectile->radius + target->radius * target->scale;
        if (fabsf(target->x - projectile->x) > reach ||
            fabsf(target->y - projectile->y) > depth)
        {
            continue;
        }
        const float body_top = target->z + target->height * target->scale;
        if (projectile->z + projectile->radius < target->z ||
            projectile->z - projectile->radius > body_top)
        {
            continue;
        }

        hit_desc_t hit;
        hit.source = entity_from_handle(game, projectile->owner);
        hit.damage = projectile->damage;
        hit.knockback = is_shockwave ? 200.0f : 110.0f;
        hit.launch = is_shockwave ? 280.0f : 0.0f;
        hit.hitstun = 0.4f;
        hit.hitstop = is_shockwave ? 0.08f : 0.05f;
        hit.direction = projectile->vx >= 0.0f ? 1 : -1;
        hit.knockdown = is_shockwave;
        hit.heavy = is_shockwave;
        hit.meter_gain = 0.0f;

        if (projectile->hit_target_count < MAX_HIT_TARGETS)
        {
            projectile->hit_targets[projectile->hit_target_count++] =
                entity_get_handle(game, target);
        }
        if (combat_deal_hit(game, target, &hit) && !is_shockwave)
        {
            return true;
        }
    }
    return false;
}

void projectile_update(game_t *const game, const float delta_seconds)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const projectile = &game->entities[index];
        if (!entity_is_live(projectile) ||
            projectile->kind != ENTITY_KIND_PROJECTILE)
        {
            continue;
        }

        projectile->angle += projectile->spin * delta_seconds;
        if (projectile->lifetime > 0.0f)
        {
            projectile->lifetime -= delta_seconds;
            if (projectile->lifetime <= 0.0f)
            {
                entity_destroy(projectile);
                continue;
            }
        }

        if (projectile->x < camera_left(game) - OFFSCREEN_KILL_MARGIN ||
            projectile->x > camera_right(game) + OFFSCREEN_KILL_MARGIN)
        {
            entity_destroy(projectile);
            continue;
        }

        if (collide(game, projectile))
        {
            shatter(game, projectile);
            continue;
        }

        if (projectile->projectile_type == PROJECTILE_BOTTLE &&
            projectile->just_landed)
        {
            shatter(game, projectile);
        }
        else if (projectile->projectile_type == PROJECTILE_SHOCKWAVE &&
                 fmodf(projectile->lifetime, 0.08f) < delta_seconds)
        {
            particles_spawn_dust(game, projectile->x, projectile->y, 1, 6.0f);
        }
    }
}

/* ========================================================================== */
/* Drawing                                                                    */
/* ========================================================================== */

static void draw_bottle(const entity_t *const bottle, const Vector2 screen)
{
    const float degrees = bottle->angle * RAD2DEG;
    const Rectangle outline = { screen.x, screen.y, 6.0f, 12.0f };
    const Rectangle glass = { screen.x, screen.y, 4.0f, 10.0f };
    const Rectangle label = { screen.x, screen.y + 1.0f, 4.0f, 3.0f };
    DrawRectanglePro(outline, (Vector2){ 3.0f, 6.0f }, degrees, COLOR_INK);
    DrawRectanglePro(glass, (Vector2){ 2.0f, 5.0f }, degrees,
                     (Color){ 70, 170, 90, 255 });
    DrawRectanglePro(label, (Vector2){ 2.0f, 0.0f }, degrees,
                     (Color){ 230, 220, 190, 255 });
}

static void draw_shockwave(const entity_t *const wave, const Vector2 screen)
{
    const float life = wave->max_lifetime > 0.0f
                           ? wave->lifetime / wave->max_lifetime
                           : 1.0f;
    const float height = 10.0f + 18.0f * life;
    const float flicker = sinf(wave->lifetime * 60.0f) * 3.0f;
    const float back = -(float)wave->facing * 14.0f;

    for (int layer = 0; layer < 3; ++layer)
    {
        const float shrink = (float)layer * 4.0f;
        const Color color = layer == 0   ? COLOR_INK
                            : layer == 1 ? COLOR_HOT
                                         : COLOR_SPARK;
        const Vector2 tip = { screen.x, screen.y - height - flicker + shrink };
        const Vector2 left = { screen.x - 9.0f + shrink * 0.5f, screen.y };
        const Vector2 right = { screen.x + 9.0f - shrink * 0.5f, screen.y };
        const Vector2 tail = { screen.x + back, screen.y - height * 0.4f + shrink };
        DrawTriangle(tip, left, right, color);
        DrawTriangle(tail, left, right, color);
        DrawTriangle(tip, right, left, color);
        DrawTriangle(tail, right, left, color);
    }
}

void projectile_draw(const entity_t *const projectile, const Vector2 screen)
{
    if (projectile->projectile_type == PROJECTILE_BOTTLE)
    {
        draw_bottle(projectile, screen);
    }
    else if (projectile->projectile_type == PROJECTILE_SHOCKWAVE)
    {
        draw_shockwave(projectile, screen);
    }
}
