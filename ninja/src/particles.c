/*
 * particles.c
 * ----------------------------------------------------------------------------
 * Particle bundles, motion and drawing (see particles.h).
 * ----------------------------------------------------------------------------
 */

#include "particles.h"

#include <math.h>
#include <string.h>

#include "petelib_math.h"
#include "petelib_random.h"
#include "petelib_text.h"

#include "game.h"

#define PI_F 3.14159265f

static Color fade(const Color color, const float alpha)
{
    Color result = color;
    const float clamped = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
    result.a = (unsigned char)((float)color.a * clamped);
    return result;
}

static Vector2 random_velocity(const float min_speed, const float max_speed)
{
    const float angle = pl_random_float_range(0.0f, 2.0f * PI_F);
    const Vector2 direction = pl_vector2_from_angle(angle);
    const float speed = pl_random_float_range(min_speed, max_speed);
    return (Vector2)
    {
        direction.x * speed, direction.y * speed
    }
    ;
}

entity_t *particles_spawn(game_t *const game, const particle_type_t type, const Vector2 position,
                          const Vector2 velocity, const Color color, const float size,
                          const float lifetime)
{
    entity_t *const particle = entity_spawn(game, ENTITY_KIND_PARTICLE);
    if (particle == NULL)
    {
        return NULL;
    }
    particle->particle_type = type;
    particle->x = position.x;
    particle->y = position.y;
    particle->vx = velocity.x;
    particle->vy = velocity.y;
    particle->color = color;
    particle->size = size;
    particle->lifetime = lifetime;
    particle->max_lifetime = lifetime;
    particle->angle = pl_random_float_range(0.0f, 2.0f * PI_F);
    particle->drag = 0.0f;
    particle->gravity = 0.0f;
    return particle;
}

/* ========================================================================== */
/* Bundles                                                                    */
/* ========================================================================== */

void particles_dust(game_t *const game, const Vector2 position, const int count, const Color color)
{
    for (int index = 0; index < count; ++index)
    {
        Vector2 velocity = random_velocity(20.0f, 70.0f);
        velocity.y = -fabsf(velocity.y) * 0.6f;
        entity_t *const dust =
            particles_spawn(game, PARTICLE_DUST, position, velocity, color,
                            pl_random_float_range(3.0f, 6.0f), pl_random_float_range(0.25f, 0.45f));
        if (dust != NULL)
        {
            dust->drag = 3.0f;
        }
    }
}

void particles_puff(game_t *const game, const Vector2 position, const int count, const Color color)
{
    for (int index = 0; index < count; ++index)
    {
        entity_t *const smoke =
            particles_spawn(game, PARTICLE_SMOKE, position, random_velocity(10.0f, 50.0f), color,
                            pl_random_float_range(5.0f, 9.0f), pl_random_float_range(0.35f, 0.6f));
        if (smoke != NULL)
        {
            smoke->drag = 2.5f;
            smoke->gravity = -30.0f;
        }
    }
}

void particles_sparks(game_t *const game, const Vector2 position, const int count,
                      const Color color)
{
    for (int index = 0; index < count; ++index)
    {
        entity_t *const spark =
            particles_spawn(game, PARTICLE_SPARK, position, random_velocity(80.0f, 260.0f), color,
                            2.0f, pl_random_float_range(0.12f, 0.28f));
        if (spark != NULL)
        {
            spark->drag = 4.0f;
            spark->gravity = 400.0f;
            spark->flags |= ENTITY_FLAG_GLOW;
        }
    }
}

void particles_ring(game_t *const game, const Vector2 position, const Color color,
                    const float radius)
{
    particles_spawn(game, PARTICLE_RING, position, (Vector2)
    {
        0.0f, 0.0f
    }
    , color, radius, 0.4f);
}

void particles_stars(game_t *const game, const Vector2 position, const int count)
{
    for (int index = 0; index < count; ++index)
    {
        Vector2 velocity = random_velocity(40.0f, 120.0f);
        velocity.y -= 60.0f;
        entity_t *const star =
            particles_spawn(game, PARTICLE_STAR, position, velocity, (Color)
            {
                255, 240, 190, 255
            }
            ,
                            pl_random_float_range(3.0f, 5.0f), pl_random_float_range(0.5f, 0.8f));
        if (star != NULL)
        {
            star->drag = 2.0f;
            star->gravity = 120.0f;
            star->spin = pl_random_float_range(-6.0f, 6.0f);
        }
    }
}

void particles_text(game_t *const game, const Vector2 position, const char *const text,
                    const Color color)
{
    entity_t *const label = particles_spawn(game, PARTICLE_TEXT, position,
                                            (Vector2)
                                            {
                                                0.0f, -36.0f
                                            }
                                            , color, 20.0f, 1.2f);
    if (label != NULL)
    {
        strncpy(label->text, text, PARTICLE_TEXT_LENGTH - 1);
        label->text[PARTICLE_TEXT_LENGTH - 1] = '\0';
        label->drag = 1.5f;
    }
}

void particles_ember(game_t *const game, const Vector2 position)
{
    const Vector2 velocity =
    {
        pl_random_float_range(-12.0f, 12.0f),
                               pl_random_float_range(-50.0f, -25.0f)
                               }
                               ;
    entity_t *const ember =
        particles_spawn(game, PARTICLE_EMBER, position, velocity, (Color)
        {
            255, 170, 80, 255
        }
        ,
                        pl_random_float_range(1.2f, 2.2f), pl_random_float_range(0.8f, 1.4f));
    if (ember != NULL)
    {
        ember->flags |= ENTITY_FLAG_GLOW;
        ember->spin = pl_random_float_range(2.0f, 5.0f); /* sway rate */
    }
}

void particles_lantern_lit(game_t *const game, const Vector2 position)
{
    for (int index = 0; index < 14; ++index)
    {
        entity_t *const ember =
            particles_spawn(game, PARTICLE_EMBER, position, random_velocity(40.0f, 140.0f),
                            (Color)
                            {
                                255, 190, 100, 255
                            }
                            , pl_random_float_range(1.5f, 2.8f),
                            pl_random_float_range(0.5f, 1.0f));
        if (ember != NULL)
        {
            ember->drag = 2.5f;
            ember->gravity = -40.0f;
            ember->flags |= ENTITY_FLAG_GLOW;
        }
    }
    particles_ring(game, position, (Color)
    {
        255, 200, 120, 230
    }
    , 34.0f);
}

void particles_charm_taken(game_t *const game, const Vector2 position)
{
    particles_stars(game, position, 7);
    particles_ring(game, position, (Color)
    {
        140, 240, 190, 230
    }
    , 24.0f);
}

void particles_tile_debris(game_t *const game, const Vector2 tile_center)
{
    for (int index = 0; index < 9; ++index)
    {
        const Vector2 position =
        {
            tile_center.x + pl_random_float_range(-12.0f, 12.0f),
                                   tile_center.y + pl_random_float_range(-12.0f, 12.0f)
                                   }
                                   ;
        Vector2 velocity = random_velocity(20.0f, 90.0f);
        velocity.y = fabsf(velocity.y) * 0.3f;
        entity_t *const chunk = particles_spawn(
            game, PARTICLE_DEBRIS, position, velocity, (Color)
            {
                150, 132, 118, 255
            }
            ,
            pl_random_float_range(4.0f, 8.0f), pl_random_float_range(0.7f, 1.1f));
        if (chunk != NULL)
        {
            chunk->gravity = 900.0f;
            chunk->spin = pl_random_float_range(-8.0f, 8.0f);
        }
    }
    particles_puff(game, tile_center, 4, (Color)
    {
        190, 175, 160, 120
    }
    );
}

void particles_death_burst(game_t *const game, const Vector2 position, const Vector2 velocity)
{
    static const Color cloth[3] =
    {
        {
            52, 58, 104, 255
        }
        , /* indigo coat  */
        {
            30, 32, 58, 255
        }
        ,  /* dark hood    */
        {
            214, 52, 64, 255
        }
        , /* red scarf    */
    }
    ;
    for (int index = 0; index < 18; ++index)
    {
        Vector2 kick = random_velocity(90.0f, 320.0f);
        kick.x += velocity.x * 0.35f;
        kick.y += velocity.y * 0.35f - 120.0f;
        entity_t *const scrap =
            particles_spawn(game, PARTICLE_SCRAP, position, kick, cloth[index % 3],
                            pl_random_float_range(4.0f, 8.0f), pl_random_float_range(0.7f, 1.2f));
        if (scrap != NULL)
        {
            scrap->gravity = 700.0f;
            scrap->drag = 1.2f;
            scrap->spin = pl_random_float_range(-12.0f, 12.0f);
        }
    }
    particles_puff(game, position, 6, (Color)
    {
        210, 210, 235, 150
    }
    );
    particles_ring(game, position, (Color)
    {
        255, 120, 120, 200
    }
    , 40.0f);
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

void particles_update(game_t *const game, const float delta_seconds)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const particle = &game->entities[index];
        if (!entity_is_live(particle) || particle->kind != ENTITY_KIND_PARTICLE)
        {
            continue;
        }
        particle->anim_time += delta_seconds;
        particle->lifetime -= delta_seconds;
        if (particle->lifetime <= 0.0f)
        {
            entity_destroy(particle);
            continue;
        }
        const float keep = fmaxf(0.0f, 1.0f - particle->drag * delta_seconds);
        particle->vx *= keep;
        particle->vy *= keep;
        particle->vy += particle->gravity * delta_seconds;
        particle->x += particle->vx * delta_seconds;
        particle->y += particle->vy * delta_seconds;
        if (particle->particle_type == PARTICLE_EMBER)
        {
            particle->x += sinf(particle->anim_time * particle->spin) * 12.0f * delta_seconds;
        }
        else
        {
            particle->angle += particle->spin * delta_seconds;
        }
    }
}

/* ========================================================================== */
/* Draw                                                                       */
/* ========================================================================== */

static void draw_star_shape(const Vector2 center, const float size, const float angle,
                            const Color color)
{
    for (int arm = 0; arm < 2; ++arm)
    {
        const Vector2 direction = pl_vector2_from_angle(angle + (float)arm * PI_F * 0.5f);
        const Vector2 a =
        {
            center.x - direction.x * size, center.y - direction.y * size
        }
        ;
        const Vector2 b =
        {
            center.x + direction.x * size, center.y + direction.y * size
        }
        ;
        DrawLineEx(a, b, 2.0f, color);
    }
    DrawCircleV(center, size * 0.35f, color);
}

static void draw_particle(const entity_t *const particle)
{
    const float life =
        particle->max_lifetime > 0.0f ? particle->lifetime / particle->max_lifetime : 1.0f;
    const float age = 1.0f - life;
    const Vector2 position =
    {
        particle->x, particle->y
    }
    ;

    switch (particle->particle_type)
    {
    case PARTICLE_DUST:
        DrawCircleV(position, particle->size * (0.6f + 0.8f * age), fade(particle->color, life));
        break;
    case PARTICLE_SPARK:
    {
        const Vector2 tail =
        {
            particle->x - particle->vx * 0.03f,
                               particle->y - particle->vy * 0.03f
                               }
                               ;
        DrawLineEx(tail, position, particle->size, fade(particle->color, life));
        break;
    }
    case PARTICLE_EMBER:
        DrawCircleV(position, particle->size, fade(particle->color, life));
        break;
    case PARTICLE_SCRAP:
    case PARTICLE_DEBRIS:
    {
        const float width = particle->size;
        const float height = particle->particle_type == PARTICLE_SCRAP ? particle->size * 0.55f
                                                                       : particle->size * 0.8f;
        const Rectangle rect =
        {
            particle->x, particle->y, width, height
        }
        ;
        DrawRectanglePro(rect, (Vector2)
        {
            width * 0.5f, height * 0.5f
        }
        ,
                         particle->angle * (180.0f / PI_F),
                         fade(particle->color, fminf(1.0f, life * 2.0f)));
        break;
    }
    case PARTICLE_SMOKE:
        DrawCircleV(position, particle->size * (1.0f + 1.6f * age),
                    fade(particle->color, life * 0.8f));
        break;
    case PARTICLE_RING:
    {
        const float radius = particle->size * (0.25f + 0.75f * sqrtf(age));
        const float thickness = 1.0f + 3.0f * life;
        DrawRing(position, fmaxf(0.0f, radius - thickness), radius, 0.0f, 360.0f, 36,
                 fade(particle->color, life));
        break;
    }
    case PARTICLE_PETAL:
    {
        const Rectangle rect =
        {
            particle->x, particle->y, particle->size, particle->size * 0.6f
        }
        ;
        DrawRectanglePro(rect, (Vector2)
        {
            particle->size * 0.5f, particle->size * 0.3f
        }
        ,
                         particle->angle * (180.0f / PI_F),
                         fade(particle->color, fminf(1.0f, life * 3.0f)));
        break;
    }
    case PARTICLE_STAR:
        draw_star_shape(position, particle->size * (0.6f + 0.4f * life), particle->angle,
                        fade(particle->color, life));
        break;
    case PARTICLE_TEXT:
    {
        const float alpha = fminf(1.0f, life * 2.5f);
        pl_draw_text_centered(particle->text, (int)particle->x, (int)particle->y,
                              (int)particle->size, fade(particle->color, alpha), 2,
                              fade((Color)
                              {
                                  10, 8, 20, 255
                              }
                              , alpha * 0.8f));
        break;
    }
    default:
        break;
    }
}

void particles_draw(const game_t *const game, const bool behind_tiles)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const particle = &game->entities[index];
        if (!entity_is_live(particle) || particle->kind != ENTITY_KIND_PARTICLE)
        {
            continue;
        }
        if (entity_has_flag(particle, ENTITY_FLAG_BEHIND_TILES) != behind_tiles)
        {
            continue;
        }
        draw_particle(particle);
    }
}

void particles_draw_glow(const game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const particle = &game->entities[index];
        if (!entity_is_live(particle) || particle->kind != ENTITY_KIND_PARTICLE ||
            !entity_has_flag(particle, ENTITY_FLAG_GLOW))
        {
            continue;
        }
        const float life =
            particle->max_lifetime > 0.0f ? particle->lifetime / particle->max_lifetime : 1.0f;
        DrawCircleV((Vector2)
        {
            particle->x, particle->y
        }
        , particle->size * 4.0f,
                    fade((Color)
                    {
                        255, 150, 60, 70
                    }
                    , life));
    }
}
