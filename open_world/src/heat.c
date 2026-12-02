/*
 * heat.c
 * ----------------------------------------------------------------------------
 * Witnesses, heat levels, dispatching and evasion (see heat.h).
 * ----------------------------------------------------------------------------
 */

#include "heat.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"

#include "ai.h"
#include "audio.h"
#include "crowd.h"
#include "game.h"
#include "human.h"
#include "traffic.h"
#include "weapon.h"

#define POLICE_WITNESS_RADIUS 45.0f
#define CIVILIAN_REPORT_DELAY 7.0f
#define DISPATCH_INTERVAL 7.0f

void heat_reset(game_t *const game)
{
    memset(&game->heat, 0, sizeof(game->heat));
}

/* Is any officer close enough, with a clear view, to see `position`? */
static bool police_witness(game_t *const game, const Vector3 position)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const officer = &game->entities[index];
        if (!entity_is_live(officer) || officer->kind != ENTITY_KIND_HUMAN ||
            officer->faction != FACTION_POLICE || !human_alive(officer))
        {
            continue;
        }
        const float dx = officer->position.x - position.x;
        const float dz = officer->position.z - position.z;
        const float distance_sq = dx * dx + dz * dz;
        if (distance_sq > POLICE_WITNESS_RADIUS * POLICE_WITNESS_RADIUS)
        {
            continue;
        }
        const Vector3 eye =
        {
            officer->position.x, officer->position.y + 1.5f,
                              officer->position.z
                              }
                              ;
        const Vector3 at =
        {
            position.x, position.y + 1.0f, position.z
        }
        ;
        if (distance_sq < 15.0f * 15.0f || city_line_clear(&game->city, eye, at, BOX_FLAG_SHOTS))
        {
            return true;
        }
    }
    return false;
}

static bool civilian_witness(game_t *const game, const Vector3 position)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const person = &game->entities[index];
        if (!entity_is_live(person) || person->kind != ENTITY_KIND_HUMAN ||
            person->faction != FACTION_NONE || !human_alive(person))
        {
            continue;
        }
        const float dx = person->position.x - position.x;
        const float dz = person->position.z - position.z;
        if (dx * dx + dz * dz < HEAT_WITNESS_RADIUS * HEAT_WITNESS_RADIUS)
        {
            return true;
        }
    }
    return false;
}

void heat_raise_to(game_t *const game, const int level)
{
    heat_state_t *const heat = &game->heat;
    const int clamped = level > HEAT_MAX_LEVEL ? HEAT_MAX_LEVEL : level;
    if (clamped <= heat->level)
    {
        return;
    }
    const bool started = heat->level == 0;
    heat->level = clamped;
    heat->flash = 1.5f;
    heat->evade_timer = 0.0f;
    heat->dispatch_timer = started ? 3.0f : 1.0f;
    const entity_t *const player = game_nearest_player_const(game, heat->last_seen, true);
    if (player != NULL)
    {
        heat->last_seen = player->position;
    }
    audio_play(game, SFX_HEAT_UP, 0.0f);
}

void heat_crime(game_t *const game, const crime_t crime, const Vector3 position)
{
    heat_state_t *const heat = &game->heat;
    if (heat->level == 0)
    {
        /* So the heat lands on whoever in the crew did it. */
        heat->last_seen = position;
    }
    const int level = heat->level;
    switch (crime)
    {
    case CRIME_COP_ASSAULT:
        heat_raise_to(game, level < 1 ? 1 : level);
        heat_player_seen(game, position);
        break;
    case CRIME_COP_KILL:
        heat_raise_to(game, (level < 1 ? 1 : level) + 1);
        heat_player_seen(game, position);
        break;
    case CRIME_MURDER:
        if (police_witness(game, position))
        {
            heat_raise_to(game, level + 1);
            heat_player_seen(game, position);
        }
        else if (level == 0 && civilian_witness(game, position) && heat->report_timer <= 0.0f)
        {
            heat->report_timer = CIVILIAN_REPORT_DELAY;
            heat->report_level = 1;
        }
        break;
    case CRIME_ASSAULT:
        if (police_witness(game, position))
        {
            heat_raise_to(game, 1);
            heat_player_seen(game, position);
        }
        else if (level == 0 && civilian_witness(game, position) && heat->report_timer <= 0.0f &&
                 pl_random_chance(0.4f))
        {
            heat->report_timer = CIVILIAN_REPORT_DELAY * 1.5f;
            heat->report_level = 1;
        }
        break;
    case CRIME_GUNFIRE:
    case CRIME_CAR_THEFT:
    default:
        if (police_witness(game, position))
        {
            heat_raise_to(game, 1);
            heat_player_seen(game, position);
        }
        break;
    }
}

void heat_player_seen(game_t *const game, const Vector3 position)
{
    heat_state_t *const heat = &game->heat;
    if (heat->level <= 0)
    {
        return;
    }
    heat->last_seen = position;
    heat->evade_timer = 0.0f;
    heat->seen_this_step = true;
}

/* Counts the response already on the streets. */
static void count_units(game_t *const game, int *const out_foot, int *const out_cars)
{
    int foot = 0;
    int cars = 0;
    const entity_t *const player = game_nearest_player_const(game, game->heat.last_seen, true);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        if (entity->kind == ENTITY_KIND_VEHICLE && entity->model == VEHICLE_POLICE &&
            (entity->drive_mode == DRIVE_CHASE || entity->drive_mode == DRIVE_RESPOND))
        {
            ++cars;
        }
        else if (entity->kind == ENTITY_KIND_HUMAN && entity->faction == FACTION_POLICE &&
                 entity->state == HUMAN_STATE_ACTIVE && human_alive(entity) && player != NULL)
        {
            const float dx = entity->position.x - player->position.x;
            const float dz = entity->position.z - player->position.z;
            if (dx * dx + dz * dz < 110.0f * 110.0f)
            {
                ++foot;
            }
        }
    }
    *out_foot = foot;
    *out_cars = cars;
}

static void dispatch(game_t *const game, const entity_t *const player)
{
    heat_state_t *const heat = &game->heat;
    int foot;
    int cars;
    count_units(game, &foot, &cars);
    const int want_foot = heat->level >= 1 ? 2 + heat->level : 0;
    const int want_cars = heat->level >= 2 ? (heat->level == 2 ? 2 : 4) : 0;

    if (cars < want_cars)
    {
        traffic_spawn_police_response(game, heat->last_seen, heat->level);
        return;
    }
    if (foot < want_foot && player->state == HUMAN_STATE_ACTIVE)
    {
        Vector3 spot;
        if (!crowd_find_spawn_point(game, heat->last_seen, 40.0f, 70.0f, true, &spot))
        {
            return;
        }
        for (int count = 0; count < 2; ++count)
        {
            const Vector3 at =
            {
                spot.x + (float)count * 0.9f, spot.y, spot.z
            }
            ;
            const weapon_id_t weapon = heat->level >= 3 ? WEAPON_RIFLE : WEAPON_PISTOL;
            entity_t *const officer =
                crowd_spawn_combatant(game, FACTION_POLICE, at, weapon, AI_STYLE_POLICE);
            if (officer == NULL)
            {
                break;
            }
            if (heat->level >= 3)
            {
                officer->flags |= ENTITY_FLAG_ARMORED;
            }
            officer->target = entity_get_handle(game, player);
            officer->target_last_known = heat->last_seen;
            officer->target_unseen = 1.0f;
        }
    }
}

void heat_update(game_t *const game, const float dt)
{
    heat_state_t *const heat = &game->heat;
    /* The heat is the crew's; the police work from wherever they last saw
     * any of you. */
    const entity_t *const player = game_nearest_player_const(game, heat->last_seen, true);
    heat->flash = fmaxf(0.0f, heat->flash - dt);

    if (heat->report_timer > 0.0f)
    {
        heat->report_timer -= dt;
        if (heat->report_timer <= 0.0f)
        {
            heat_raise_to(game, heat->report_level);
            hud_notify(game, "Someone called the police", CLITERAL(Color)
            {
                120, 160, 255, 255
            }
            );
        }
    }

    if (heat->level <= 0 || player == NULL || !human_alive(player))
    {
        heat->seen_this_step = false;
        return;
    }

    if (!heat->seen_this_step)
    {
        const float dx = player->position.x - heat->last_seen.x;
        const float dz = player->position.z - heat->last_seen.z;
        const bool far_away = dx * dx + dz * dz > 120.0f * 120.0f;
        heat->evade_timer += dt * (far_away ? 2.0f : 1.0f);
    }
    heat->seen_this_step = false;
    heat->evade_needed = HEAT_EVADE_BASE + HEAT_EVADE_PER_LEVEL * (float)heat->level;
    if (heat->evade_timer > heat->evade_needed)
    {
        heat->level = 0;
        heat->evade_timer = 0.0f;
        traffic_stand_down_police(game);
        hud_notify(game, "You lost the police", CLITERAL(Color)
        {
            140, 200, 255, 255
        }
        );
        audio_play(game, SFX_HEAT_CLEAR, 0.0f);
        return;
    }

    heat->dispatch_timer -= dt;
    if (heat->dispatch_timer <= 0.0f)
    {
        heat->dispatch_timer = DISPATCH_INTERVAL / (float)heat->level;
        dispatch(game, player);
    }
}
