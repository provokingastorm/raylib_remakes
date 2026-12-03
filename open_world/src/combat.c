/*
 * combat.c
 * ----------------------------------------------------------------------------
 * Hit tests, damage, explosions, hostility and their side effects (see
 * combat.h).
 * ----------------------------------------------------------------------------
 */

#include "combat.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"

#include "ai.h"
#include "audio.h"
#include "game.h"
#include "breakables.h"
#include "netgame.h"
#include "heat.h"
#include "human.h"
#include "particles.h"
#include "vehicle.h"
#include "world.h"

/* ========================================================================== */
/* Raycast                                                                    */
/* ========================================================================== */

combat_hit_t combat_raycast(game_t *const game, const Vector3 origin, const Vector3 dir,
                            const float max_distance, const entity_t *const ignore)
{
    combat_hit_t result;
    memset(&result, 0, sizeof(result));
    result.box = -1;

    const city_hit_t world = city_raycast(&game->city, origin, dir, max_distance, BOX_FLAG_SHOTS);
    float best = world.hit ? world.distance : max_distance;
    if (world.hit)
    {
        result.hit = true;
        result.distance = world.distance;
        result.point = world.point;
        result.normal = world.normal;
        result.box = world.box;
    }

    const entity_t *const ignore_car = ignore != NULL && ignore->kind == ENTITY_KIND_HUMAN
                                           ? entity_from_handle_const(game, ignore->vehicle)
                                           : NULL;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity) || entity == ignore || entity == ignore_car)
        {
            continue;
        }
        if (entity->kind != ENTITY_KIND_HUMAN && entity->kind != ENTITY_KIND_VEHICLE)
        {
            continue;
        }
        /* Cheap reject: distance from the ray to the entity's center. */
        const Vector3 to =
        {
            entity->position.x - origin.x, entity->position.y + 0.9f - origin.y,
                             entity->position.z - origin.z
                             }
                             ;
        const float along = to.x * dir.x + to.y * dir.y + to.z * dir.z;
        if (along < -4.0f || along > best + 4.0f)
        {
            continue;
        }
        const Vector3 closest =
        {
            to.x - dir.x * along, to.y - dir.y * along,
                                  to.z - dir.z * along
                                  }
                                  ;
        const float miss = closest.x * closest.x + closest.y * closest.y + closest.z * closest.z;
        const float reach = entity->kind == ENTITY_KIND_VEHICLE ? 5.0f : 1.4f;
        if (miss > reach * reach)
        {
            continue;
        }

        float distance;
        if (entity->kind == ENTITY_KIND_HUMAN)
        {
            bool headshot;
            if (human_ray_hit(entity, origin, dir, best, &distance, &headshot) && distance < best)
            {
                best = distance;
                result.hit = true;
                result.distance = distance;
                result.point =
                    CLITERAL(Vector3)
                    {
                        origin.x + dir.x * distance, origin.y + dir.y * distance,
                                       origin.z + dir.z * distance
                                       }
                                       ;
                result.normal = CLITERAL(Vector3)
                {
                    -dir.x, -dir.y, -dir.z
                }
                ;
                result.entity = entity;
                result.box = -1;
                result.headshot = headshot;
            }
        }
        else
        {
            Vector3 normal;
            if (vehicle_ray_hit(entity, origin, dir, best, &distance, &normal) && distance < best)
            {
                best = distance;
                result.hit = true;
                result.distance = distance;
                result.point =
                    CLITERAL(Vector3)
                    {
                        origin.x + dir.x * distance, origin.y + dir.y * distance,
                                       origin.z + dir.z * distance
                                       }
                                       ;
                result.normal = normal;
                result.entity = entity;
                result.box = -1;
                result.headshot = false;
            }
        }
    }
    return result;
}

/* ========================================================================== */
/* Hostility                                                                  */
/* ========================================================================== */

static bool is_gang(const faction_t faction)
{
    return faction == FACTION_TIDEWATER || faction == FACTION_CINDER || faction == FACTION_VELVET;
}

bool combat_hostile(const game_t *const game, const entity_t *const a, const entity_t *const b)
{
    if (a == NULL || b == NULL || a == b || !human_alive(a) || !human_alive(b))
    {
        return false;
    }
    if ((b->flags & ENTITY_FLAG_PLAYER) == 0u)
    {
        return false; /* NPCs only ever fight the player */
    }
    if (a->faction == FACTION_POLICE)
    {
        return game->heat.level > 0;
    }
    if (is_gang(a->faction))
    {
        return (a->flags & ENTITY_FLAG_HOSTILE) != 0u || game->faction_anger[a->faction] > 0.0f;
    }
    return false;
}

/* ========================================================================== */
/* Damage                                                                     */
/* ========================================================================== */

static void report_crime(game_t *const game, const entity_t *const victim, const bool killed)
{
    if (victim->faction == FACTION_POLICE)
    {
        heat_crime(game, killed ? CRIME_COP_KILL : CRIME_COP_ASSAULT, victim->position);
    }
    else if (victim->faction == FACTION_NONE)
    {
        heat_crime(game, killed ? CRIME_MURDER : CRIME_ASSAULT, victim->position);
    }
}

void combat_damage_human(game_t *const game, entity_t *const victim, float amount,
                         const entity_handle_t attacker_handle, const Vector3 point,
                         const Vector3 direction, const bool headshot, const damage_kind_t kind)
{
    if (!human_alive(victim) || amount <= 0.0f)
    {
        return;
    }
    if ((victim->flags & ENTITY_FLAG_GOD) != 0u)
    {
        return;
    }
    entity_t *const attacker = entity_from_handle(game, attacker_handle);
    const bool by_player = attacker != NULL && (attacker->flags & ENTITY_FLAG_PLAYER) != 0u;
    const bool victim_is_player = (victim->flags & ENTITY_FLAG_PLAYER) != 0u;
    /* The crew never hurts each other (a grenade at your own feet still does). */
    if (by_player && victim_is_player && attacker != victim)
    {
        return;
    }

    if ((victim->flags & ENTITY_FLAG_ARMORED) != 0u)
    {
        amount *= 0.7f;
    }
    if (victim->armor > 0.0f && kind != DAMAGE_FALL)
    {
        const float absorbed = fminf(victim->armor, amount * 0.7f);
        victim->armor -= absorbed;
        amount -= absorbed;
    }
    victim->health -= amount;
    victim->hit_flash = 0.15f;
    if (attacker != NULL)
    {
        victim->last_attacker = attacker_handle;
    }

    if (victim_is_player)
    {
        const Vector3 from = attacker != NULL
                                 ? attacker->position
                                 : CLITERAL(Vector3)
                                 {
                                     point.x - direction.x * 5.0f, point.y,
                                                      point.z - direction.z * 5.0f
                                                      }
                                                      ;
        netgame_player_hurt(game, victim, from, fminf(3.0f, amount * 0.12f));
        audio_play_at(game, SFX_HURT, victim->position, 0.7f, 0.1f);
    }

    if (victim->health <= 0.0f)
    {
        if (victim->state == HUMAN_STATE_IN_VEHICLE)
        {
            vehicle_exit(game, victim);
        }
        human_kill(game, victim, direction);
        if (victim_is_player)
        {
            return;
        }
        world_drop_loot(game, victim);
        if (by_player)
        {
            game->progress.kills += 1;
            if (headshot)
            {
                game->progress.headshots += 1;
                particles_text(game,
                               CLITERAL(Vector3)
                               {
                                   victim->position.x, victim->position.y + 2.0f,
                                                  victim->position.z
                                                  }
                                                  ,
                               "HEADSHOT", CLITERAL(Color)
                               {
                                   255, 220, 120, 255
                               }
                               );
            }
            if (is_gang(victim->faction))
            {
                game->faction_anger[victim->faction] = FACTION_ANGER_SECONDS;
            }
            report_crime(game, victim, true);
        }
        audio_play_at(game, SFX_DEATH, victim->position, 0.6f, 0.15f);
        ai_notify_death(game, victim, attacker_handle);
        return;
    }

    if (by_player)
    {
        if (is_gang(victim->faction))
        {
            game->faction_anger[victim->faction] = FACTION_ANGER_SECONDS;
        }
        report_crime(game, victim, false);
    }
    ai_notify_damage(game, victim, attacker_handle,
                     attacker != NULL ? attacker->position
                                      : CLITERAL(Vector3)
                                      {
                                          point.x - direction.x * 10.0f, point.y,
                                                           point.z - direction.z * 10.0f
                                                           }
                                                           );
}

void combat_damage_vehicle(game_t *const game, entity_t *const vehicle, const float amount,
                           const entity_handle_t attacker_handle, const Vector3 point)
{
    if ((vehicle->flags & ENTITY_FLAG_WRECKED) != 0u || amount <= 0.0f)
    {
        return;
    }
    const entity_t *const driver = vehicle_driver(game, vehicle);
    if (driver != NULL && (driver->flags & ENTITY_FLAG_GOD) != 0u)
    {
        return;
    }
    if (vehicle->burn_timer > 0.0f)
    {
        return;
    }
    vehicle->health -= amount;
    vehicle->hit_flash = 0.4f;

    const vehicle_def_t *const def = vehicle_def(vehicle->model);
    const float damage_fraction = fminf(1.0f, amount / fmaxf(vehicle->max_health, 1.0f));
    const Vector3 offset =
    {
        point.x - vehicle->position.x, 0.0f, point.z - vehicle->position.z
    };
    const Vector3 forward = yaw_forward(vehicle->yaw);
    const float longitudinal = offset.x * forward.x + offset.z * forward.z;
    const bool front_hit = longitudinal > 0.0f;
    const float engine_damage = damage_fraction * (front_hit ? 0.48f : 0.24f);
    vehicle->engine_health = fmaxf(0.0f, vehicle->engine_health - engine_damage);

    const Vector3 right = yaw_right(vehicle->yaw);
    const float lateral = offset.x * right.x + offset.z * right.z;
    const float half_length = def->size.z * 0.32f;
    const float half_width = def->size.x * 0.34f;
    const float tire_forward = longitudinal >= 0.0f ? half_length : -half_length;
    const float tire_right = lateral >= 0.0f ? half_width : -half_width;
    const float tire_dx = longitudinal - tire_forward;
    const float tire_dz = lateral - tire_right;
    const float tire_distance = sqrtf(tire_dx * tire_dx + tire_dz * tire_dz);
    const float tire_radius = fmaxf(1.0f, def->size.x * 0.7f);
    if (tire_distance < tire_radius)
    {
        const int tire = (longitudinal >= 0.0f ? VEHICLE_TIRE_FRONT_LEFT : VEHICLE_TIRE_REAR_LEFT) +
                         (lateral >= 0.0f ? 1 : 0);
        const float proximity = 1.0f - tire_distance / tire_radius;
        vehicle->tire_health[tire] = fmaxf(
            0.0f, vehicle->tire_health[tire] - damage_fraction * 0.8f * proximity);
    }

    entity_t *const attacker = entity_from_handle(game, attacker_handle);
    if (attacker != NULL)
    {
        vehicle->last_attacker = attacker_handle;
        if ((attacker->flags & ENTITY_FLAG_PLAYER) != 0u && driver != NULL &&
            (driver->flags & ENTITY_FLAG_PLAYER) == 0u)
        {
            if (vehicle->model == VEHICLE_POLICE)
            {
                heat_crime(game, CRIME_COP_ASSAULT, vehicle->position);
            }
            if (driver->faction == FACTION_TIDEWATER || driver->faction == FACTION_CINDER ||
                driver->faction == FACTION_VELVET)
            {
                game->faction_anger[driver->faction] = FACTION_ANGER_SECONDS;
            }
        }
    }
    if (vehicle->health <= 0.0f)
    {
        vehicle_ignite(game, vehicle);
    }
}

void combat_explosion(game_t *const game, const Vector3 position, const float radius,
                      const float damage, const entity_handle_t attacker)
{
    particles_explosion(game, position, radius);
    audio_play_at(game, SFX_EXPLOSION, position, 1.0f, 0.1f);
    breakables_blast(game, position, radius * 0.7f);
    const float camera_distance =
        sqrtf((game->camera.position.x - position.x) * (game->camera.position.x - position.x) +
              (game->camera.position.z - position.z) * (game->camera.position.z - position.z));
    camera_shake(game, fmaxf(0.0f, 9.0f - camera_distance * 0.25f));

    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        if (entity->kind != ENTITY_KIND_HUMAN && entity->kind != ENTITY_KIND_VEHICLE)
        {
            continue;
        }
        const float dx = entity->position.x - position.x;
        const float dy = entity->position.y + 0.8f - position.y;
        const float dz = entity->position.z - position.z;
        const float distance = sqrtf(dx * dx + dy * dy + dz * dz);
        if (distance > radius)
        {
            continue;
        }
        const Vector3 center =
        {
            entity->position.x, entity->position.y + 0.8f,
                                 entity->position.z
                                 }
                                 ;
        if (!city_line_clear(&game->city, position, center, BOX_FLAG_SHOTS))
        {
            continue;
        }
        const float falloff = 1.0f - distance / radius;
        const float horizontal = sqrtf(dx * dx + dz * dz) + 0.01f;
        const Vector3 away =
        {
            dx / horizontal, 0.0f, dz / horizontal
        }
        ;
        if (entity->kind == ENTITY_KIND_HUMAN)
        {
            if (entity->state == HUMAN_STATE_IN_VEHICLE)
            {
                continue;
            }
            const float push = 4.0f + 10.0f * falloff;
            if (human_alive(entity) && (entity->flags & ENTITY_FLAG_GOD) == 0u)
            {
                human_knock(
                    game, entity,
                    CLITERAL(Vector3)
                    {
                        away.x * push, 3.0f + 4.0f * falloff, away.z * push
                    }
                    );
            }
            combat_damage_human(game, entity, damage * falloff, attacker, center, away, false,
                                DAMAGE_EXPLOSION);
        }
        else
        {
            entity->velocity.x += away.x * 8.0f * falloff;
            entity->velocity.z += away.z * 8.0f * falloff;
            entity->yaw_rate += pl_random_float_range(-3.0f, 3.0f) * falloff;
            combat_damage_vehicle(game, entity, damage * 1.3f * falloff, attacker, center);
        }
    }
    combat_gunfire(game, entity_from_handle(game, attacker), position, 90.0f);
}

/* ========================================================================== */
/* Noise                                                                      */
/* ========================================================================== */

void combat_gunfire(game_t *const game, entity_t *const shooter, const Vector3 position,
                    const float radius)
{
    const entity_handle_t source = entity_get_handle(game, shooter);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const person = &game->entities[index];
        if (!entity_is_live(person) || person->kind != ENTITY_KIND_HUMAN || person == shooter ||
            person->brain_index < 0 || !human_alive(person))
        {
            continue;
        }
        const float dx = person->position.x - position.x;
        const float dz = person->position.z - position.z;
        if (dx * dx + dz * dz > radius * radius)
        {
            continue;
        }
        ai_notify_noise(game, person, position, source);
    }
    if (shooter != NULL && (shooter->flags & ENTITY_FLAG_PLAYER) != 0u)
    {
        heat_crime(game, CRIME_GUNFIRE, position);
    }
}
