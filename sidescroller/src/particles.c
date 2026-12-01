/*
 * particles.c
 * ----------------------------------------------------------------------------
 * Hit sparks, dust, debris, glass, impact rings and floating text (see
 * particles.h).  Spawners are best effort: when the entity pool is full the
 * effect is simply skipped.
 * ----------------------------------------------------------------------------
 */

#include "particles.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"

#include "game.h"

#define SPARK_LIFETIME      0.18f
#define RING_LIFETIME       0.22f
#define DUST_LIFETIME       0.45f
#define DEBRIS_LIFETIME     1.10f
#define SHARD_LIFETIME      0.80f
#define TEXT_LIFETIME       0.90f
#define TEXT_RISE_SPEED     40.0f
#define FADE_FRACTION       0.35f   /* last part of a life spent fading     */

static entity_t *spawn_particle(game_t *const game, const particle_type_t type,
                                const float x, const float y, const float z,
                                const float lifetime)
{
    entity_t *const particle = entity_spawn(game, ENTITY_KIND_PARTICLE);
    if (particle == NULL)
    {
        return NULL;
    }
    particle->particle_type = type;
    particle->x = x;
    particle->y = y;
    particle->z = z;
    particle->on_ground = z <= 0.0f;
    particle->lifetime = lifetime;
    particle->max_lifetime = lifetime;
    particle->gravity_scale = 1.0f;
    return particle;
}

void particles_spawn_hit(game_t *const game, const float x, const float y,
                         const float z, const int direction, const bool heavy)
{
    const int count = heavy ? 10 : 6;
    const float speed = heavy ? 320.0f : 230.0f;
    for (int index = 0; index < count; ++index)
    {
        entity_t *const spark = spawn_particle(game, PARTICLE_SPARK, x, y, z,
                                               SPARK_LIFETIME *
                                                   pl_random_float_range(0.6f, 1.2f));
        if (spark == NULL)
        {
            return;
        }
        const float angle = pl_random_float_range(-1.1f, 1.1f);
        spark->vx = cosf(angle) * speed * (float)direction *
                    pl_random_float_range(0.4f, 1.0f);
        spark->vz = sinf(angle) * speed * pl_random_float_range(0.4f, 1.0f);
        spark->color = index % 3 == 0 ? COLOR_TEXT : COLOR_SPARK;
        spark->size = heavy ? 2.0f : 1.5f;
    }
    particles_spawn_ring(game, x, y, z, heavy ? COLOR_HOT : COLOR_TEXT,
                         heavy ? 18.0f : 11.0f);
}

void particles_spawn_dust(game_t *const game, const float x, const float y,
                          const int count, const float spread)
{
    for (int index = 0; index < count; ++index)
    {
        entity_t *const dust =
            spawn_particle(game, PARTICLE_DUST,
                           x + pl_random_float_range(-spread, spread) * 0.5f,
                           y + pl_random_float_range(-2.0f, 2.0f), 1.0f,
                           DUST_LIFETIME * pl_random_float_range(0.7f, 1.2f));
        if (dust == NULL)
        {
            return;
        }
        dust->vx = pl_random_float_range(-spread, spread) * 2.0f;
        dust->vz = pl_random_float_range(10.0f, 30.0f);
        dust->size = pl_random_float_range(2.0f, 4.0f);
        dust->color = (Color){ 200, 190, 175, 170 };
    }
}

void particles_spawn_debris(game_t *const game, const float x, const float y,
                            const float z, const Color color, const int count)
{
    for (int index = 0; index < count; ++index)
    {
        entity_t *const chunk =
            spawn_particle(game, PARTICLE_DEBRIS, x, y, z,
                           DEBRIS_LIFETIME * pl_random_float_range(0.8f, 1.2f));
        if (chunk == NULL)
        {
            return;
        }
        chunk->flags |= ENTITY_FLAG_GRAVITY | ENTITY_FLAG_FRICTION |
                        ENTITY_FLAG_CLAMP_TO_FLOOR;
        chunk->vx = pl_random_float_range(-150.0f, 150.0f);
        chunk->vy = pl_random_float_range(-30.0f, 30.0f);
        chunk->vz = pl_random_float_range(120.0f, 320.0f);
        chunk->bounce = 0.4f;
        chunk->size = pl_random_float_range(2.0f, 5.0f);
        chunk->spin = pl_random_float_range(-14.0f, 14.0f);
        chunk->color = color;
    }
}

void particles_spawn_shards(game_t *const game, const float x, const float y,
                            const float z, const int count)
{
    for (int index = 0; index < count; ++index)
    {
        entity_t *const shard =
            spawn_particle(game, PARTICLE_SHARD, x, y, z > 2.0f ? z : 2.0f,
                           SHARD_LIFETIME * pl_random_float_range(0.7f, 1.2f));
        if (shard == NULL)
        {
            return;
        }
        shard->flags |= ENTITY_FLAG_GRAVITY | ENTITY_FLAG_FRICTION |
                        ENTITY_FLAG_CLAMP_TO_FLOOR;
        shard->vx = pl_random_float_range(-120.0f, 120.0f);
        shard->vy = pl_random_float_range(-25.0f, 25.0f);
        shard->vz = pl_random_float_range(80.0f, 220.0f);
        shard->bounce = 0.3f;
        shard->size = pl_random_float_range(1.5f, 3.0f);
        shard->spin = pl_random_float_range(-20.0f, 20.0f);
        shard->color = index % 2 == 0 ? (Color){ 120, 210, 140, 255 }
                                      : (Color){ 210, 250, 220, 255 };
    }
}

void particles_spawn_ring(game_t *const game, const float x, const float y,
                          const float z, const Color color, const float size)
{
    entity_t *const ring = spawn_particle(game, PARTICLE_RING, x, y + 0.5f, z,
                                          RING_LIFETIME);
    if (ring != NULL)
    {
        ring->color = color;
        ring->size = size;
    }
}

void particles_spawn_text(game_t *const game, const float x, const float y,
                          const float z, const char *const text,
                          const Color color)
{
    entity_t *const label = spawn_particle(game, PARTICLE_TEXT, x, y + 1.0f, z,
                                           TEXT_LIFETIME);
    if (label == NULL)
    {
        return;
    }
    label->vz = TEXT_RISE_SPEED;
    label->color = color;
    strncpy(label->text, text, PARTICLE_TEXT_LENGTH - 1);
    label->text[PARTICLE_TEXT_LENGTH - 1] = '\0';
}

void particles_update(game_t *const game, const float delta_seconds)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const particle = &game->entities[index];
        if (!entity_is_live(particle) || particle->kind != ENTITY_KIND_PARTICLE)
        {
            continue;
        }
        particle->lifetime -= delta_seconds;
        if (particle->lifetime <= 0.0f)
        {
            entity_destroy(particle);
            continue;
        }
        if (!particle->on_ground)
        {
            particle->angle += particle->spin * delta_seconds;
        }
        /* Dust drifts up and slows; sparks slow down fast. */
        if (particle->particle_type == PARTICLE_DUST ||
            particle->particle_type == PARTICLE_SPARK)
        {
            const float drag = 1.0f - 6.0f * delta_seconds;
            particle->vx *= drag;
            particle->vz *= drag;
        }
    }
}

/* 1 for most of the life, fading to 0 at the end. */
static float fade_of(const entity_t *const particle)
{
    if (particle->max_lifetime <= 0.0f)
    {
        return 1.0f;
    }
    const float life = particle->lifetime / particle->max_lifetime;
    return life > FADE_FRACTION ? 1.0f : life / FADE_FRACTION;
}

void particles_draw(const entity_t *const particle, const Vector2 screen)
{
    const float fade = fade_of(particle);
    const float life = particle->max_lifetime > 0.0f
                           ? particle->lifetime / particle->max_lifetime
                           : 1.0f;
    Color color = particle->color;
    color.a = (unsigned char)((float)color.a * fade);

    switch (particle->particle_type)
    {
        case PARTICLE_SPARK:
        {
            const Vector2 tail = { screen.x - particle->vx * 0.03f,
                                   screen.y + particle->vz * 0.03f };
            DrawLineEx(tail, screen, particle->size, color);
            break;
        }
        case PARTICLE_RING:
        {
            const float radius = particle->size * (1.2f - life);
            DrawRing(screen, radius * 0.75f, radius, 0.0f, 360.0f, 20, color);
            break;
        }
        case PARTICLE_DUST:
        {
            const float radius = particle->size * (1.6f - life * 0.6f);
            DrawCircleV(screen, radius, color);
            break;
        }
        case PARTICLE_DEBRIS:
        case PARTICLE_SHARD:
        {
            const Rectangle chunk = { screen.x, screen.y, particle->size,
                                      particle->size *
                                          (particle->particle_type ==
                                                   PARTICLE_SHARD
                                               ? 0.6f
                                               : 1.0f) };
            DrawRectanglePro(chunk,
                             (Vector2){ chunk.width * 0.5f, chunk.height * 0.5f },
                             particle->angle * RAD2DEG, color);
            break;
        }
        case PARTICLE_TEXT:
        {
            const int width = MeasureText(particle->text, 10);
            Color shadow = COLOR_TEXT_SHADOW;
            shadow.a = (unsigned char)((float)shadow.a * fade);
            DrawText(particle->text, (int)screen.x - width / 2 + 1,
                     (int)screen.y + 1, 10, shadow);
            DrawText(particle->text, (int)screen.x - width / 2, (int)screen.y, 10,
                     color);
            break;
        }
        default:
            break;
    }
}
