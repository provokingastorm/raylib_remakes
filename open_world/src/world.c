/*
 * world.c
 * ----------------------------------------------------------------------------
 * Pickups, grenades and ambient emitters (see world.h).
 * ----------------------------------------------------------------------------
 */

#include "world.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "petelib_random.h"

#include "audio.h"
#include "combat.h"
#include "game.h"
#include "netgame.h"
#include "human.h"
#include "particles.h"
#include "weapon.h"

#define PICKUP_RADIUS 1.4f
#define GRENADE_FUSE 2.3f
#define GRENADE_GRAVITY 18.0f
#define GRENADE_RADIUS 7.0f

entity_t *world_spawn_pickup(game_t *const game, const pickup_kind_t kind, const weapon_id_t weapon,
                             const int amount, const Vector3 position, const float lifetime)
{
    entity_t *const pickup = entity_spawn(game, ENTITY_KIND_PICKUP);
    if (pickup == NULL)
    {
        return NULL;
    }
    pickup->pickup_kind = kind;
    pickup->pickup_weapon = weapon;
    pickup->pickup_amount = amount;
    pickup->position = position;
    pickup->position.y =
        city_ground_height(&game->city, position.x, position.z, 0.2f, position.y + 0.5f);
    pickup->prev_position = pickup->position;
    pickup->lifetime = lifetime;
    pickup->max_lifetime = lifetime;
    pickup->angle = pl_random_float_range(0.0f, 6.28f);
    return pickup;
}

void world_spawn_starter_weapons(game_t *const game)
{
    if (game == NULL || game->net.role == NET_ROLE_CLIENT)
    {
        return;
    }
    const int spots[2] = {SPOT_TRUCK_YARD, SPOT_GARAGE};
    const weapon_id_t weapons[2] = {WEAPON_RIFLE, WEAPON_SHOTGUN};
    const float offsets[2][2] = {{2.5f, 1.5f}, {-2.5f, 1.5f}};
    for (int index = 0; index < 2; ++index)
    {
        Vector3 position = game->city.spot_valid[spots[index]]
                               ? game->city.spots[spots[index]]
                               : game->city.spots[SPOT_SAFEHOUSE];
        position.x += offsets[index][0];
        position.z += offsets[index][1];
        const weapon_def_t *const def = weapon_def(weapons[index]);
        world_spawn_pickup(game, PICKUP_WEAPON, weapons[index], def->mag_size + def->mag_size / 2,
                           position, 0.0f);
    }
}

const char *world_pickup_name(const entity_t *const pickup)
{
    switch (pickup->pickup_kind)
    {
    case PICKUP_CASH:
        return "Cash";
    case PICKUP_HEALTH:
        return "First aid";
    case PICKUP_ARMOR:
        return "Body armor";
    default:
        return weapon_def(pickup->pickup_weapon)->name;
    }
}

void world_drop_loot(game_t *const game, const entity_t *const victim)
{
    if (victim->faction == FACTION_PLAYER)
    {
        return;
    }
    const Vector3 at = victim->position;
    if (victim->weapon != WEAPON_NONE && victim->weapon != WEAPON_GRENADE)
    {
        const weapon_def_t *const def = weapon_def(victim->weapon);
        world_spawn_pickup(game, PICKUP_WEAPON, victim->weapon, def->mag_size + def->mag_size / 2,
                           CLITERAL(Vector3)
                           {
                               at.x + 0.5f, at.y, at.z
                           }
                           , 30.0f);
    }
    const bool rich = (victim->flags & ENTITY_FLAG_BOSS) != 0u;
    if (victim->faction != FACTION_POLICE && (rich || pl_random_chance(0.7f)))
    {
        const int cash = rich ? 500 : GetRandomValue(8, 60);
        world_spawn_pickup(game, PICKUP_CASH, WEAPON_NONE, cash,
                           CLITERAL(Vector3)
                           {
                               at.x - 0.4f, at.y, at.z + 0.4f
                           }
                           , 30.0f);
    }
    if (victim->faction != FACTION_NONE && pl_random_chance(0.12f))
    {
        world_spawn_pickup(game, PICKUP_HEALTH, WEAPON_NONE, 35,
                           CLITERAL(Vector3)
                           {
                               at.x, at.y, at.z - 0.6f
                           }
                           , 30.0f);
    }
}

void world_throw_grenade(game_t *const game, entity_t *const thrower, const Vector3 from,
                         const Vector3 velocity)
{
    entity_t *const grenade = entity_spawn(game, ENTITY_KIND_PROJECTILE);
    if (grenade == NULL)
    {
        return;
    }
    grenade->position = from;
    grenade->prev_position = from;
    grenade->velocity = velocity;
    grenade->fuse = GRENADE_FUSE;
    grenade->owner = entity_get_handle(game, thrower);
    grenade->spin = pl_random_float_range(6.0f, 12.0f);
    /* Everyone nearby gets a moment to scatter. */
    ai_notify_grenade(game, grenade);
}

static void collect(game_t *const game, entity_t *const player, entity_t *const pickup)
{
    char text[PARTICLE_TEXT_LENGTH];
    Color color =
    {
        255, 255, 255, 255
    }
    ;
    switch (pickup->pickup_kind)
    {
    case PICKUP_CASH:
        game_add_money(game, pickup->pickup_amount);
        snprintf(text, sizeof(text), "+$%d", pickup->pickup_amount);
        color = CLITERAL(Color)
        {
            120, 230, 120, 255
        }
        ;
        audio_play_at(game, SFX_CASH, pickup->position, 0.6f, 0.05f);
        break;
    case PICKUP_HEALTH:
        if (player->health >= player->max_health)
        {
            return;
        }
        player->health = fminf(player->max_health, player->health + (float)pickup->pickup_amount);
        snprintf(text, sizeof(text), "+%d HP", pickup->pickup_amount);
        color = CLITERAL(Color)
        {
            240, 90, 90, 255
        }
        ;
        audio_play_at(game, SFX_PICKUP, pickup->position, 0.6f, 0.05f);
        break;
    case PICKUP_ARMOR:
        if (player->armor >= MAX_ARMOR)
        {
            return;
        }
        player->armor = fminf(MAX_ARMOR, player->armor + (float)pickup->pickup_amount);
        snprintf(text, sizeof(text), "+%d ARMOR", pickup->pickup_amount);
        color = CLITERAL(Color)
        {
            120, 170, 255, 255
        }
        ;
        audio_play_at(game, SFX_PICKUP, pickup->position, 0.6f, 0.05f);
        break;
    default:
    {
        const weapon_id_t weapon = pickup->pickup_weapon;
        const bool fresh = !player->owned[weapon];
        const weapon_def_t *const def = weapon_def(weapon);
        if (!fresh && player->reserve[weapon] >= def->max_reserve)
        {
            return;
        }
        const int rounds = fresh ? pickup->pickup_amount - def->mag_size : pickup->pickup_amount;
        weapon_give(player, weapon, rounds);
        if (fresh)
        {
            player->mag[weapon] = def->mag_size;
            weapon_select(game, player, weapon);
        }
        snprintf(text, sizeof(text), "%s", weapon_def(weapon)->name);
        if (fresh)
        {
            char message[64];
            snprintf(message, sizeof(message), "Picked up the %s", weapon_def(weapon)->name);
            netgame_player_notice(game, player, message, CLITERAL(Color)
            {
                255, 230, 160, 255
            }
            );
        }
        color = CLITERAL(Color)
        {
            255, 220, 150, 255
        }
        ;
        audio_play_at(game, SFX_PICKUP, pickup->position, 0.6f, 0.05f);
        break;
    }
    }
    particles_text(
        game,
        CLITERAL(Vector3)
        {
            pickup->position.x, pickup->position.y + 1.2f, pickup->position.z
        }
        ,
        text, color);
    entity_destroy(pickup);
}

static void update_pickup(game_t *const game, entity_t *const pickup, const float dt)
{
    pickup->prev_position = pickup->position;
    pickup->angle += dt * 2.0f;
    pickup->age += dt;
    if (pickup->lifetime > 0.0f)
    {
        pickup->lifetime -= dt;
        if (pickup->lifetime <= 0.0f)
        {
            entity_destroy(pickup);
            return;
        }
    }
    entity_t *const player = game_nearest_player(game, pickup->position, true);
    if (player == NULL || !human_alive(player))
    {
        return;
    }
    const bool in_car = player->state == HUMAN_STATE_IN_VEHICLE;
    if (in_car && pickup->pickup_kind != PICKUP_CASH)
    {
        return;
    }
    const float radius = in_car ? 3.0f : PICKUP_RADIUS;
    const float dx = player->position.x - pickup->position.x;
    const float dz = player->position.z - pickup->position.z;
    if (dx * dx + dz * dz < radius * radius &&
        fabsf(player->position.y - pickup->position.y) < 2.0f && pickup->age > 0.3f)
    {
        collect(game, player, pickup);
    }
}

static void update_grenade(game_t *const game, entity_t *const grenade, const float dt)
{
    grenade->prev_position = grenade->position;
    grenade->velocity.y -= GRENADE_GRAVITY * dt;
    const Vector3 step =
    {
        grenade->velocity.x * dt, grenade->velocity.y * dt,
                           grenade->velocity.z * dt
                           }
                           ;
    const float length = sqrtf(step.x * step.x + step.y * step.y + step.z * step.z);
    if (length > 1.0e-5f)
    {
        const Vector3 dir =
        {
            step.x / length, step.y / length, step.z / length
        }
        ;
        const city_hit_t hit = city_raycast(&game->city, grenade->position, dir, length + 0.1f,
                                            BOX_FLAG_SOLID | BOX_FLAG_SHOTS);
        if (hit.hit)
        {
            /* Bounce off the surface, losing most of the energy. */
            const float into = grenade->velocity.x * hit.normal.x +
                               grenade->velocity.y * hit.normal.y +
                               grenade->velocity.z * hit.normal.z;
            grenade->velocity.x = (grenade->velocity.x - 2.0f * into * hit.normal.x) * 0.45f;
            grenade->velocity.y = (grenade->velocity.y - 2.0f * into * hit.normal.y) * 0.45f;
            grenade->velocity.z = (grenade->velocity.z - 2.0f * into * hit.normal.z) * 0.45f;
            grenade->position = CLITERAL(Vector3)
            {
                hit.point.x + hit.normal.x * 0.08f,
                                                   hit.point.y + hit.normal.y * 0.08f,
                                                   hit.point.z + hit.normal.z * 0.08f
                                                   }
                                                   ;
            grenade->spin *= 0.6f;
            if (fabsf(into) > 2.0f)
            {
                audio_play_at(game, SFX_CLINK, grenade->position, 0.5f, 0.2f);
            }
        }
        else
        {
            grenade->position.x += step.x;
            grenade->position.y += step.y;
            grenade->position.z += step.z;
        }
    }
    grenade->angle += grenade->spin * dt;
    grenade->fuse -= dt;
    if (grenade->fuse <= 0.0f)
    {
        combat_explosion(game,
                         CLITERAL(Vector3)
                         {
                             grenade->position.x, grenade->position.y + 0.3f,
                                            grenade->position.z
                                            }
                                            ,
                         GRENADE_RADIUS, weapon_def(WEAPON_GRENADE)->damage, grenade->owner);
        entity_destroy(grenade);
    }
}

/* Chimney smoke near the camera. */
void world_ambient(game_t *const game, const float dt)
{
    const Vector3 eye = game->camera.position;
    for (int index = 0; index < game->city.marker_count; ++index)
    {
        const city_marker_t *const marker = &game->city.markers[index];
        if (marker->kind != MARKER_SMOKE)
        {
            continue;
        }
        const float dx = marker->position.x - eye.x;
        const float dz = marker->position.z - eye.z;
        if (dx * dx + dz * dz > 320.0f * 320.0f)
        {
            continue;
        }
        const float phase = fmodf(game->time * 2.5f + (float)index * 0.37f, 1.0f);
        if (phase < dt * 2.5f)
        {
            entity_t *const puff = particles_smoke(game, marker->position, 0.55f, 3.5f);
            if (puff != NULL)
            {
                puff->lifetime = 9.0f;
                puff->max_lifetime = 9.0f;
                puff->velocity = CLITERAL(Vector3)
                {
                    1.2f, 2.2f, 0.6f
                }
                ;
                puff->size_growth = 0.9f;
            }
        }
    }
}

void world_update(game_t *const game, const float dt)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        if (entity->kind == ENTITY_KIND_PICKUP)
        {
            update_pickup(game, entity, dt);
        }
        else if (entity->kind == ENTITY_KIND_PROJECTILE)
        {
            update_grenade(game, entity, dt);
        }
    }
    world_ambient(game, dt);
}
