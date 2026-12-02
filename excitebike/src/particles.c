/*
 * particles.c
 * ----------------------------------------------------------------------------
 * Visual effects (see particles.h).
 * ----------------------------------------------------------------------------
 */

#include "particles.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"
#include "petelib_text.h"

#include "game.h"
#include "render.h"
#include "track.h"

#define BAND_EDGE_FAR 48.0f
#define BAND_EDGE_NEAR 92.0f

static const Color CONFETTI_COLORS[] =
{
    {
        255, 214, 64, 255
    }
    ,
    {
        240, 90, 70, 255
    }
    ,
    {
        90, 200, 255, 255
    }
    ,
    {
        140, 230, 120, 255
    }
    ,
    {
        255, 255, 255, 255
    }
    ,
    {
        230, 120, 230, 255
    }
    ,
}
;
#define CONFETTI_COLOR_COUNT ((int)(sizeof(CONFETTI_COLORS) / sizeof(CONFETTI_COLORS[0])))

static float random_range(const float low, const float high)
{
    return pl_random_float_range(low, high);
}

static Color vary(const Color color, const float amount)
{
    return render_shade(color, 1.0f + random_range(-amount, amount));
}

/* ========================================================================== */
/* Spawning                                                                   */
/* ========================================================================== */

entity_t *particles_spawn(game_t *const game, const particle_type_t type, const float x,
                          const float z, const float h, const float vx, const float vz,
                          const float vh, const Color color, const float size, const float lifetime)
{
    entity_t *const particle = entity_spawn(game, ENTITY_KIND_PARTICLE);
    if (particle == NULL)
    {
        return NULL;
    }
    particle->particle_type = type;
    particle->x = x;
    particle->z = z;
    particle->h = h;
    particle->vx = vx;
    particle->vz = vz;
    particle->vh = vh;
    particle->color = color;
    particle->size = size;
    particle->lifetime = lifetime;
    particle->max_lifetime = lifetime;
    return particle;
}

void particles_roost(game_t *const game, const entity_t *const rider, const Color color,
                     const int count)
{
    const float rear_x = rider->x - WHEEL_BASE * 0.5f - 6.0f;
    const float power = rider->speed / THROTTLE_SPEED;
    for (int index = 0; index < count; ++index)
    {
        entity_t *const clod = particles_spawn(
            game, PARTICLE_CLOD, rear_x, rider->z + random_range(-6.0f, 6.0f), rider->h + 3.0f,
            -random_range(60.0f, 220.0f) * power, random_range(-25.0f, 25.0f),
            random_range(90.0f, 260.0f) * (0.6f + 0.4f * power), vary(color, 0.15f),
            random_range(2.0f, 4.0f), random_range(0.5f, 0.8f));
        if (clod != NULL)
        {
            clod->flags |= ENTITY_FLAG_GRAVITY;
            clod->gravity = GRAVITY;
        }
    }
    if (pl_random_chance(0.35f))
    {
        entity_t *const puff = particles_spawn(
            game, PARTICLE_DUST, rear_x - 8.0f, rider->z, rider->h + 4.0f,
            -random_range(20.0f, 60.0f), random_range(-10.0f, 10.0f), random_range(10.0f, 40.0f),
            render_mix(color, WHITE, 0.35f), random_range(5.0f, 9.0f), random_range(0.5f, 0.8f));
        if (puff != NULL)
        {
            puff->drag = 2.0f;
        }
    }
}

void particles_dust(game_t *const game, const float x, const float z, const float h,
                    const int count, const Color color, const float strength)
{
    const Color light = render_mix(color, WHITE, 0.3f);
    for (int index = 0; index < count; ++index)
    {
        entity_t *const puff = particles_spawn(
            game, PARTICLE_DUST, x + random_range(-16.0f, 16.0f), z + random_range(-14.0f, 14.0f),
            h + random_range(0.0f, 6.0f), random_range(-70.0f, 70.0f) * strength,
            random_range(-30.0f, 30.0f) * strength, random_range(20.0f, 80.0f) * strength,
            vary(light, 0.08f), random_range(6.0f, 11.0f) * (0.7f + 0.3f * strength),
            random_range(0.5f, 0.9f));
        if (puff != NULL)
        {
            puff->drag = 2.5f;
        }
    }
}

void particles_splash(game_t *const game, const float x, const float z, const float h,
                      const int count, const Color color, const float forward_speed)
{
    for (int index = 0; index < count; ++index)
    {
        entity_t *const drop = particles_spawn(
            game, PARTICLE_DROP, x + random_range(-10.0f, 10.0f), z + random_range(-10.0f, 10.0f),
            h + 2.0f, forward_speed * 0.3f + random_range(-120.0f, 120.0f),
            random_range(-60.0f, 60.0f), random_range(140.0f, 320.0f),
            render_mix(color, WHITE, random_range(0.0f, 0.4f)), random_range(1.8f, 3.6f),
            random_range(0.5f, 0.8f));
        if (drop != NULL)
        {
            drop->flags |= ENTITY_FLAG_GRAVITY;
            drop->gravity = GRAVITY;
        }
    }
}

void particles_smoke(game_t *const game, const float x, const float z, const float h,
                     const Color color, const float size)
{
    entity_t *const puff =
        particles_spawn(game, PARTICLE_SMOKE, x + random_range(-3.0f, 3.0f), z, h,
                        random_range(-40.0f, 10.0f), random_range(-6.0f, 6.0f),
                        random_range(25.0f, 60.0f), color, 4.0f * size, random_range(0.7f, 1.1f));
    if (puff != NULL)
    {
        puff->drag = 1.0f;
        puff->spin = 9.0f * size; /* growth rate */
    }
}

void particles_sparks(game_t *const game, const float x, const float z, const float h,
                      const int count)
{
    for (int index = 0; index < count; ++index)
    {
        const Color color =
            pl_random_chance(0.5f) ? (Color)
            {
                255, 236, 160, 255
            }
            : (Color)
            {
                255, 170, 70, 255
            }
            ;
        entity_t *const spark =
            particles_spawn(game, PARTICLE_SPARK, x, z + random_range(-6.0f, 6.0f), h,
                            random_range(-160.0f, 320.0f), random_range(-40.0f, 40.0f),
                            random_range(60.0f, 300.0f), color, 1.0f, random_range(0.25f, 0.5f));
        if (spark != NULL)
        {
            spark->flags |= ENTITY_FLAG_GLOW;
            spark->gravity = GRAVITY * 0.5f;
        }
    }
}

void particles_debris(game_t *const game, const float x, const float z, const float h,
                      const float forward_speed, const Color color, const int count)
{
    for (int index = 0; index < count; ++index)
    {
        const Color piece = index % 2 == 0 ? color : (Color)
        {
            60, 62, 70, 255
        }
        ;
        entity_t *const chunk =
            particles_spawn(game, PARTICLE_DEBRIS, x, z + random_range(-8.0f, 8.0f), h,
                            forward_speed * 0.5f + random_range(-80.0f, 160.0f),
                            random_range(-80.0f, 80.0f), random_range(150.0f, 380.0f), piece,
                            random_range(4.0f, 8.0f), random_range(1.4f, 2.0f));
        if (chunk != NULL)
        {
            chunk->flags |= ENTITY_FLAG_GRAVITY;
            chunk->gravity = GRAVITY;
            chunk->spin = random_range(-12.0f, 12.0f);
        }
    }
}

void particles_straw(game_t *const game, const float x, const float z, const float h,
                     const int count)
{
    for (int index = 0; index < count; ++index)
    {
        const Color straw = render_mix((Color)
        {
            232, 200, 110, 255
        }
        , (Color)
        {
            196, 160, 80, 255
        }
        ,
                                       random_range(0.0f, 1.0f));
        entity_t *const bit = particles_spawn(
            game, PARTICLE_STRAW, x + random_range(-8.0f, 8.0f), z + random_range(-14.0f, 14.0f),
            h + random_range(0.0f, 16.0f), random_range(-60.0f, 220.0f),
            random_range(-60.0f, 60.0f), random_range(80.0f, 300.0f), straw,
            random_range(6.0f, 10.0f), random_range(1.0f, 1.6f));
        if (bit != NULL)
        {
            bit->flags |= ENTITY_FLAG_GRAVITY;
            bit->gravity = 600.0f;
            bit->drag = 1.2f;
            bit->spin = random_range(-10.0f, 10.0f);
            bit->angle = random_range(0.0f, 6.28f);
        }
    }
}

void particles_text(game_t *const game, const float x, const float z, const float h,
                    const char *const text, const Color color)
{
    entity_t *const label =
        particles_spawn(game, PARTICLE_TEXT, x, z, h, 0.0f, 0.0f, 55.0f, color, 1.0f, 1.3f);
    if (label != NULL)
    {
        label->drag = 1.5f;
        strncpy(label->text, text, PARTICLE_TEXT_LENGTH - 1);
        label->text[PARTICLE_TEXT_LENGTH - 1] = '\0';
    }
}

void particles_confetti(game_t *const game, const float x, const float z, const float h,
                        const int count)
{
    for (int index = 0; index < count; ++index)
    {
        entity_t *const bit = particles_spawn(
            game, PARTICLE_CONFETTI, x + random_range(-260.0f, 260.0f),
            z + random_range(-60.0f, 60.0f), h + random_range(0.0f, 120.0f),
            random_range(-90.0f, 90.0f), random_range(-20.0f, 20.0f), random_range(60.0f, 260.0f),
            CONFETTI_COLORS[index % CONFETTI_COLOR_COUNT], random_range(4.0f, 7.0f),
            random_range(2.2f, 3.4f));
        if (bit != NULL)
        {
            bit->flags |= ENTITY_FLAG_GRAVITY;
            bit->gravity = 240.0f;
            bit->drag = 1.4f;
            bit->spin = random_range(-9.0f, 9.0f);
            bit->angle = random_range(0.0f, 6.28f);
        }
    }
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

static void settle_on_ground(const track_state_t *const track, entity_t *const particle)
{
    const float ground = track_height_at(track, particle->x);
    if (particle->h >= ground)
    {
        return;
    }
    particle->h = ground;
    switch (particle->particle_type)
    {
    case PARTICLE_DEBRIS:
        particle->vh = -particle->vh * 0.4f;
        particle->vx *= 0.6f;
        particle->vz *= 0.6f;
        particle->spin *= 0.5f;
        if (particle->vh < 30.0f)
        {
            particle->vh = 0.0f;
            particle->vx *= 0.8f;
        }
        break;
    case PARTICLE_CLOD:
    case PARTICLE_DROP:
        particle->vx = 0.0f;
        particle->vz = 0.0f;
        particle->vh = 0.0f;
        if (particle->lifetime > 0.25f)
        {
            particle->lifetime = 0.25f;
        }
        break;
    default:
        particle->vx = 0.0f;
        particle->vz = 0.0f;
        particle->vh = 0.0f;
        particle->spin = 0.0f;
        break;
    }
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
        const float keep = 1.0f - particle->drag * delta_seconds;
        const float damping = keep > 0.0f ? keep : 0.0f;
        particle->vx *= damping;
        particle->vz *= damping;
        particle->vh *= damping;
        particle->vh -= particle->gravity * delta_seconds;
        particle->x += particle->vx * delta_seconds;
        particle->z += particle->vz * delta_seconds;
        particle->h += particle->vh * delta_seconds;

        switch (particle->particle_type)
        {
        case PARTICLE_DUST:
            particle->size += 10.0f * delta_seconds;
            break;
        case PARTICLE_SMOKE:
            particle->size += particle->spin * delta_seconds;
            break;
        default:
            particle->angle += particle->spin * delta_seconds;
            break;
        }
        if (entity_has_flag(particle, ENTITY_FLAG_GRAVITY))
        {
            settle_on_ground(&game->track, particle);
        }
    }
}

/* ========================================================================== */
/* Draw                                                                       */
/* ========================================================================== */

static int band_of(const entity_t *const particle)
{
    if (particle->particle_type == PARTICLE_TEXT || particle->z > TRACK_DEPTH)
    {
        return 3;
    }
    if (particle->z < BAND_EDGE_FAR)
    {
        return 0;
    }
    return particle->z < BAND_EDGE_NEAR ? 1 : 2;
}

static void draw_particle(const game_t *const game, const entity_t *const particle)
{
    const Vector2 at = render_project(game, particle->x, particle->z, particle->h);
    const float life =
        particle->max_lifetime > 0.0f ? particle->lifetime / particle->max_lifetime : 1.0f;
    const float size = particle->size;
    switch (particle->particle_type)
    {
    case PARTICLE_CLOD:
        DrawRectangleV((Vector2)
        {
            at.x - size * 0.5f, at.y - size * 0.5f
        }
        , (Vector2)
        {
            size, size
        }
        ,
                       render_with_alpha(particle->color, life * 1.6f));
        break;
    case PARTICLE_DUST:
        DrawCircleV(at, size, render_with_alpha(particle->color, life * 0.45f));
        break;
    case PARTICLE_DROP:
        DrawCircleV(at, size, render_with_alpha(particle->color, life * 1.5f));
        break;
    case PARTICLE_SMOKE:
        DrawCircleV(at, size,
                    render_with_alpha(particle->color, life * (float)particle->color.a / 255.0f));
        break;
    case PARTICLE_SPARK:
    {
        const Vector2 tail =
        {
            at.x - particle->vx * 0.03f, at.y + particle->vh * 0.03f
        }
        ;
        DrawLineEx(tail, at, 2.0f, render_with_alpha(particle->color, life * 1.5f));
        break;
    }
    case PARTICLE_DEBRIS:
        DrawRectanglePro((Rectangle)
        {
            at.x, at.y, size * 1.4f, size * 0.7f
        }
        ,
                         (Vector2)
                         {
                             size * 0.7f, size * 0.35f
                         }
                         , particle->angle * 57.3f,
                         render_with_alpha(particle->color, life * 2.0f));
        break;
    case PARTICLE_STRAW:
        DrawRectanglePro((Rectangle)
        {
            at.x, at.y, size, 1.6f
        }
        , (Vector2)
        {
            size * 0.5f, 0.8f
        }
        ,
                         particle->angle * 57.3f, render_with_alpha(particle->color, life * 2.0f));
        break;
    case PARTICLE_CONFETTI:
    {
        const float flutter = fabsf(cosf(particle->angle * 1.7f)) * 0.8f + 0.2f;
        DrawRectanglePro((Rectangle)
        {
            at.x, at.y, size, size * 0.6f * flutter
        }
        ,
                         (Vector2)
                         {
                             size * 0.5f, size * 0.3f * flutter
                         }
                         , particle->angle * 57.3f,
                         render_with_alpha(particle->color, life * 2.5f));
        break;
    }
    case PARTICLE_TEXT:
    {
        const float age = particle->max_lifetime - particle->lifetime;
        const float pop = age < 0.15f ? 1.0f + (0.15f - age) * 3.0f : 1.0f;
        const int font = (int)(30.0f * pop);
        pl_draw_text_centered(particle->text, (int)at.x, (int)at.y - font / 2, font,
                              render_with_alpha(particle->color, life * 2.0f), 3,
                              render_with_alpha(BLACK, life * 1.2f));
        break;
    }
    default:
        break;
    }
}

void particles_draw_band(const game_t *const game, const int band)
{
    for (int pass = 0; pass < 2; ++pass)
    {
        const bool glow_pass = pass == 1;
        if (glow_pass)
        {
            BeginBlendMode(BLEND_ADDITIVE);
        }
        for (int index = 0; index < MAX_ENTITIES; ++index)
        {
            const entity_t *const particle = &game->entities[index];
            if (!entity_is_live(particle) || particle->kind != ENTITY_KIND_PARTICLE ||
                band_of(particle) != band ||
                entity_has_flag(particle, ENTITY_FLAG_GLOW) != glow_pass)
            {
                continue;
            }
            draw_particle(game, particle);
        }
        if (glow_pass)
        {
            EndBlendMode();
        }
    }
}
