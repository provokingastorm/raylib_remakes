/*
 * particles.c
 * ----------------------------------------------------------------------------
 * Effect spawners and the particle step (see particles.h).
 * ----------------------------------------------------------------------------
 */

#include "particles.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "petelib_random.h"

#include "game.h"
#include "netgame.h"

/* At most this many particles alive (the pool needs room for the rest). */
#define MAX_PARTICLES 1100

/* Hosting: the same call is replayed on every client near it. */
static void record(game_t *const game, const net_event_kind_t kind, const Vector3 a,
                   const Vector3 b, const Color color, const int count, const float value,
                   const char *const text)
{
    if (!netgame_recording(game))
    {
        return;
    }
    net_event_t event;
    memset(&event, 0, sizeof(event));
    event.kind = (unsigned char)kind;
    event.shooter = -1;
    event.a = a;
    event.b = b;
    event.color = color;
    event.count = count;
    event.value = value;
    if (text != NULL)
    {
        snprintf(event.text, sizeof(event.text), "%s", text);
    }
    netgame_record(game, &event);
}

entity_t *particle_spawn(game_t *const game, const particle_type_t type, const Vector3 position,
                         const Vector3 velocity, const Color color, const float size,
                         const float lifetime)
{
    /* hud.particle_count is recounted every step by particles_update. */
    if (game->headless)
    {
        return NULL;
    }
    if (game->hud.particle_count > MAX_PARTICLES)
    {
        return NULL;
    }
    entity_t *const particle = entity_spawn(game, ENTITY_KIND_PARTICLE);
    if (particle == NULL)
    {
        return NULL;
    }
    particle->particle_type = type;
    particle->position = position;
    particle->prev_position = position;
    particle->velocity = velocity;
    particle->color = color;
    particle->size = size;
    particle->lifetime = lifetime;
    particle->max_lifetime = lifetime;
    game->hud.particle_count += 1;
    return particle;
}

static Vector3 random_direction(void)
{
    const float yaw = pl_random_float_range(0.0f, 2.0f * PI);
    const float y = pl_random_float_range(-1.0f, 1.0f);
    const float r = sqrtf(1.0f - y * y);
    return CLITERAL(Vector3)
    {
        cosf(yaw) * r, y, sinf(yaw) * r
    }
    ;
}

void particles_update(game_t *const game, const float dt)
{
    int count = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const particle = &game->entities[index];
        if (!entity_is_live(particle) || particle->kind != ENTITY_KIND_PARTICLE)
        {
            continue;
        }
        particle->prev_position = particle->position;
        particle->lifetime -= dt;
        particle->age += dt;
        if (particle->lifetime <= 0.0f)
        {
            entity_destroy(particle);
            continue;
        }
        ++count;
        if (particle->particle_type == PARTICLE_TRACER)
        {
            continue;
        }
        particle->velocity.y -= particle->gravity * dt;
        if (particle->drag > 0.0f)
        {
            const float keep = expf(-particle->drag * dt);
            particle->velocity.x *= keep;
            particle->velocity.y *= keep;
            particle->velocity.z *= keep;
        }
        particle->position.x += particle->velocity.x * dt;
        particle->position.y += particle->velocity.y * dt;
        particle->position.z += particle->velocity.z * dt;
        particle->size += particle->size_growth * dt;
        particle->angle += particle->spin * dt;

        if ((particle->flags & ENTITY_FLAG_GRAVITY) != 0u)
        {
            const float ground = city_base_height(particle->position.x, particle->position.z);
            if (particle->position.y < ground + 0.02f)
            {
                particle->position.y = ground + 0.02f;
                particle->velocity.y = fabsf(particle->velocity.y) * 0.3f;
                particle->velocity.x *= 0.5f;
                particle->velocity.z *= 0.5f;
                particle->spin *= 0.5f;
            }
        }
    }
    game->hud.particle_count = count;
}

void particles_tracer(game_t *const game, const Vector3 from, const Vector3 to, const Color color)
{
    record(game, NET_EVENT_TRACER, from, to, color, 0, 0.0f, NULL);
    entity_t *const tracer = particle_spawn(
        game, PARTICLE_TRACER, from, CLITERAL(Vector3)
        {
            0.0f, 0.0f, 0.0f
        }
        , color, 0.03f, 0.07f);
    if (tracer != NULL)
    {
        tracer->end = to;
        tracer->flags |= ENTITY_FLAG_GLOW;
    }
}

void particles_muzzle(game_t *const game, const Vector3 position, const Vector3 direction)
{
    record(game, NET_EVENT_MUZZLE, position, direction, WHITE, 0, 0.0f, NULL);
    entity_t *const flash = particle_spawn(
        game, PARTICLE_FLASH,
        CLITERAL(Vector3)
        {
            position.x + direction.x * 0.15f, position.y + direction.y * 0.15f,
                           position.z + direction.z * 0.15f
                           }
                           ,
        CLITERAL(Vector3)
        {
            0.0f, 0.0f, 0.0f
        }
        , CLITERAL(Color)
        {
            255, 200, 110, 255
        }
        ,
        pl_random_float_range(0.35f, 0.5f), 0.05f);
    if (flash != NULL)
    {
        flash->flags |= ENTITY_FLAG_GLOW;
        flash->angle = pl_random_float_range(0.0f, 6.28f);
    }
}

void particles_shell(game_t *const game, const Vector3 position, const Vector3 side)
{
    record(game, NET_EVENT_SHELL, position, side, WHITE, 0, 0.0f, NULL);
    entity_t *const shell =
        particle_spawn(game, PARTICLE_SHELL, position,
                       CLITERAL(Vector3)
                       {
                           side.x * 2.0f + pl_random_float_range(-0.4f, 0.4f),
                                          pl_random_float_range(2.0f, 3.0f),
                                          side.z * 2.0f + pl_random_float_range(-0.4f, 0.4f)
                                          }
                                          ,
                       CLITERAL(Color)
                       {
                           210, 170, 70, 255
                       }
                       , 0.05f, 1.2f);
    if (shell != NULL)
    {
        shell->gravity = 14.0f;
        shell->spin = 20.0f;
        shell->flags |= ENTITY_FLAG_GRAVITY;
    }
}

void particles_impact(game_t *const game, const Vector3 point, const Vector3 normal,
                      const bool flesh)
{
    record(game, NET_EVENT_IMPACT, point, normal, WHITE, flesh ? 1 : 0, 0.0f, NULL);
    if (flesh)
    {
        for (int index = 0; index < 4; ++index)
        {
            const Vector3 dir = random_direction();
            entity_t *const puff = particle_spawn(
                game, PARTICLE_HIT, point,
                CLITERAL(Vector3)
                {
                    normal.x * 1.5f + dir.x, normal.y * 1.5f + dir.y + 0.5f,
                                   normal.z * 1.5f + dir.z
                                   }
                                   ,
                CLITERAL(Color)
                {
                    150, 20, 24, 255
                }
                , pl_random_float_range(0.08f, 0.16f), 0.45f);
            if (puff != NULL)
            {
                puff->gravity = 6.0f;
                puff->drag = 2.0f;
                puff->size_growth = 0.25f;
            }
        }
        return;
    }
    for (int index = 0; index < 3; ++index)
    {
        const Vector3 dir = random_direction();
        entity_t *const dust = particle_spawn(
            game, PARTICLE_DUST, point,
            CLITERAL(Vector3)
            {
                normal.x * 2.0f + dir.x * 0.8f,
                               normal.y * 2.0f + dir.y * 0.8f + 0.3f,
                               normal.z * 2.0f + dir.z * 0.8f
                               }
                               ,
            CLITERAL(Color)
            {
                190, 180, 160, 200
            }
            , pl_random_float_range(0.12f, 0.22f), 0.6f);
        if (dust != NULL)
        {
            dust->drag = 3.0f;
            dust->gravity = 1.0f;
            dust->size_growth = 0.6f;
        }
    }
    const bool recording = game->net.in_world_step; /* the sparks ride along */
    game->net.in_world_step = false;
    particles_sparks(game, point, normal, 2);
    game->net.in_world_step = recording;
}

void particles_sparks(game_t *const game, const Vector3 point, const Vector3 normal,
                      const int count)
{
    record(game, NET_EVENT_SPARKS, point, normal, WHITE, count, 0.0f, NULL);
    const int total = count > 24 ? 24 : count;
    for (int index = 0; index < total; ++index)
    {
        const Vector3 dir = random_direction();
        const float speed = pl_random_float_range(3.0f, 8.0f);
        entity_t *const spark = particle_spawn(
            game, PARTICLE_SPARK, point,
            CLITERAL(Vector3)
            {
                (normal.x + dir.x * 0.7f) * speed, (normal.y + dir.y * 0.7f) * speed,
                               (normal.z + dir.z * 0.7f) * speed
                               }
                               ,
            CLITERAL(Color)
            {
                255, 200, 90, 255
            }
            , 0.04f, pl_random_float_range(0.15f, 0.4f));
        if (spark != NULL)
        {
            spark->gravity = 12.0f;
            spark->flags |= ENTITY_FLAG_GLOW;
        }
    }
}

void particles_glass(game_t *const game, const Vector3 point, const int count)
{
    record(game, NET_EVENT_GLASS, point, CLITERAL(Vector3)
    {
        0.0f, 0.0f, 0.0f
    }
    , WHITE, count, 0.0f,
           NULL);
    for (int index = 0; index < count; ++index)
    {
        const Vector3 dir = random_direction();
        entity_t *const shard = particle_spawn(
            game, PARTICLE_GLASS, point,
            CLITERAL(Vector3)
            {
                dir.x * 3.0f, fabsf(dir.y) * 3.0f + 1.0f, dir.z * 3.0f
            }
            ,
            CLITERAL(Color)
            {
                190, 220, 230, 220
            }
            , pl_random_float_range(0.04f, 0.09f), 1.5f);
        if (shard != NULL)
        {
            shard->gravity = 14.0f;
            shard->spin = pl_random_float_range(-14.0f, 14.0f);
            shard->flags |= ENTITY_FLAG_GRAVITY;
        }
    }
}

void particles_leaves(game_t *const game, const Vector3 point, const Color color, const int count)
{
    record(game, NET_EVENT_LEAVES, point, CLITERAL(Vector3){ 0.0f, 0.0f, 0.0f }, color, count,
           0.0f, NULL);
    for (int index = 0; index < count; ++index)
    {
        const Vector3 dir = random_direction();
        const Vector3 at = { point.x + dir.x * 1.2f, point.y + dir.y * 0.8f, point.z + dir.z * 1.2f };
        const float tint = pl_random_float_range(0.8f, 1.15f);
        const Color leaf = { (unsigned char)fminf(255.0f, (float)color.r * tint),
                             (unsigned char)fminf(255.0f, (float)color.g * tint),
                             (unsigned char)fminf(255.0f, (float)color.b * tint), 235 };
        entity_t *const bit = particle_spawn(
            game, PARTICLE_GLASS, at,
            CLITERAL(Vector3){ dir.x * 2.0f, fabsf(dir.y) * 1.5f + 0.5f, dir.z * 2.0f }, leaf,
            pl_random_float_range(0.08f, 0.14f), pl_random_float_range(2.0f, 3.2f));
        if (bit != NULL)
        {
            bit->gravity = 2.5f;   /* leaves drift */
            bit->drag = 1.2f;
            bit->spin = pl_random_float_range(-6.0f, 6.0f);
            bit->flags |= ENTITY_FLAG_GRAVITY;
        }
    }
}

entity_t *particles_smoke(game_t *const game, const Vector3 position, const float darkness,
                          const float size)
{
    const unsigned char shade = (unsigned char)(200.0f - darkness * 170.0f);
    entity_t *const puff = particle_spawn(
        game, PARTICLE_SMOKE, position,
        CLITERAL(Vector3)
        {
            pl_random_float_range(-0.4f, 0.4f), pl_random_float_range(1.0f, 2.0f),
                           pl_random_float_range(-0.4f, 0.4f)
                           }
                           ,
        CLITERAL(Color)
        {
            shade, shade, shade, 170
        }
        , size * pl_random_float_range(0.5f, 0.8f),
        pl_random_float_range(1.6f, 2.6f));
    if (puff != NULL)
    {
        puff->size_growth = size * 0.8f;
        puff->drag = 0.4f;
        puff->angle = pl_random_float_range(0.0f, 6.28f);
        puff->spin = pl_random_float_range(-0.6f, 0.6f);
    }
    return puff;
}

void particles_fire(game_t *const game, const Vector3 position, const float size)
{
    entity_t *const flame = particle_spawn(
        game, PARTICLE_FIRE,
        CLITERAL(Vector3)
        {
            position.x + pl_random_float_range(-0.4f, 0.4f) * size, position.y,
                           position.z + pl_random_float_range(-0.4f, 0.4f) * size
                           }
                           ,
        CLITERAL(Vector3)
        {
            pl_random_float_range(-0.3f, 0.3f), pl_random_float_range(1.5f, 3.0f),
                           pl_random_float_range(-0.3f, 0.3f)
                           }
                           ,
        CLITERAL(Color)
        {
            255, (unsigned char)GetRandomValue(110, 190), 40, 255
        }
        ,
        size * pl_random_float_range(0.5f, 0.9f), pl_random_float_range(0.35f, 0.6f));
    if (flame != NULL)
    {
        flame->flags |= ENTITY_FLAG_GLOW;
        flame->size_growth = -size * 0.6f;
        flame->angle = pl_random_float_range(0.0f, 6.28f);
    }
}

void particles_explosion(game_t *const game, const Vector3 position, const float radius)
{
    record(game, NET_EVENT_EXPLOSION, position, CLITERAL(Vector3)
    {
        0.0f, 0.0f, 0.0f
    }
    , WHITE, 0,
           radius, NULL);
    const bool recording = game->net.in_world_step; /* one event covers it all */
    game->net.in_world_step = false;
    entity_t *const core =
        particle_spawn(game, PARTICLE_FLASH, position, CLITERAL(Vector3)
        {
            0.0f, 0.0f, 0.0f
        }
        ,
                       CLITERAL(Color)
                       {
                           255, 220, 150, 255
                       }
                       , radius * 0.9f, 0.25f);
    if (core != NULL)
    {
        core->flags |= ENTITY_FLAG_GLOW;
        core->size_growth = radius * 2.0f;
    }
    for (int index = 0; index < 22; ++index)
    {
        const Vector3 dir = random_direction();
        entity_t *const flame = particle_spawn(
            game, PARTICLE_FIRE, position,
            CLITERAL(Vector3)
            {
                dir.x * radius * 1.4f, fabsf(dir.y) * radius * 1.2f + 1.0f,
                               dir.z * radius * 1.4f
                               }
                               ,
            CLITERAL(Color)
            {
                255, (unsigned char)GetRandomValue(100, 200), 40, 255
            }
            ,
            pl_random_float_range(0.8f, 1.6f), pl_random_float_range(0.4f, 0.8f));
        if (flame != NULL)
        {
            flame->flags |= ENTITY_FLAG_GLOW;
            flame->drag = 3.0f;
            flame->size_growth = 0.8f;
        }
    }
    for (int index = 0; index < 12; ++index)
    {
        entity_t *const puff = particles_smoke(game, position, 0.85f, radius * 0.5f);
        if (puff != NULL)
        {
            const Vector3 dir = random_direction();
            puff->velocity =
                CLITERAL(Vector3)
                {
                    dir.x * 3.0f, fabsf(dir.y) * 3.0f + 1.5f, dir.z * 3.0f
                }
                ;
            puff->lifetime = puff->max_lifetime = pl_random_float_range(2.5f, 4.0f);
        }
    }
    for (int index = 0; index < 10; ++index)
    {
        const Vector3 dir = random_direction();
        entity_t *const chunk = particle_spawn(
            game, PARTICLE_DEBRIS, position,
            CLITERAL(Vector3)
            {
                dir.x * 9.0f, fabsf(dir.y) * 9.0f + 3.0f, dir.z * 9.0f
            }
            ,
            CLITERAL(Color)
            {
                40, 36, 34, 255
            }
            , pl_random_float_range(0.12f, 0.3f), 2.5f);
        if (chunk != NULL)
        {
            chunk->gravity = 16.0f;
            chunk->spin = pl_random_float_range(-10.0f, 10.0f);
            chunk->flags |= ENTITY_FLAG_GRAVITY;
        }
    }
    particles_sparks(game, position, CLITERAL(Vector3)
    {
        0.0f, 1.0f, 0.0f
    }
    , 16);
    particles_ring(game,
                   CLITERAL(Vector3)
                   {
                       position.x, city_base_height(position.x, position.z) + 0.05f,
                                      position.z
                                      }
                                      ,
                   CLITERAL(Color)
                   {
                       255, 170, 80, 200
                   }
                   , radius);
    game->net.in_world_step = recording;
}

void particles_text(game_t *const game, const Vector3 position, const char *const text,
                    const Color color)
{
    record(game, NET_EVENT_TEXT, position, CLITERAL(Vector3)
    {
        0.0f, 0.0f, 0.0f
    }
    , color, 0, 0.0f,
           text);
    entity_t *const label = particle_spawn(
        game, PARTICLE_TEXT, position, CLITERAL(Vector3)
        {
            0.0f, 0.9f, 0.0f
        }
        , color, 1.0f, 1.4f);
    if (label != NULL)
    {
        snprintf(label->text, sizeof(label->text), "%s", text);
    }
}

void particles_ring(game_t *const game, const Vector3 position, const Color color, const float size)
{
    record(game, NET_EVENT_RING, position, CLITERAL(Vector3)
    {
        0.0f, 0.0f, 0.0f
    }
    , color, 0, size,
           NULL);
    entity_t *const ring =
        particle_spawn(game, PARTICLE_RING, position, CLITERAL(Vector3)
        {
            0.0f, 0.0f, 0.0f
        }
        , color,
                       size * 0.2f, 0.5f);
    if (ring != NULL)
    {
        ring->size_growth = size * 2.0f;
        ring->flags |= ENTITY_FLAG_GLOW;
    }
}
