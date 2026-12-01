/*
 * turf.c
 * ----------------------------------------------------------------------------
 * Hideout crews, clearing and liberation (see turf.h).
 * ----------------------------------------------------------------------------
 */

#include "turf.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "petelib_random.h"

#include "ai.h"
#include "audio.h"
#include "crowd.h"
#include "game.h"
#include "human.h"
#include "save.h"

#define DISTRICT_BONUS 2500

int turf_group(const int hideout)
{
    return 1000 + hideout;
}

int turf_hideouts_in_district(const game_t *const game, const district_t district)
{
    int count = 0;
    for (int index = 0; index < game->city.hideout_count; ++index)
    {
        if (game->city.hideouts[index].district == district)
        {
            ++count;
        }
    }
    return count;
}

int turf_cleared_in_district(const game_t *const game, const district_t district)
{
    int count = 0;
    for (int index = 0; index < game->city.hideout_count; ++index)
    {
        if (game->city.hideouts[index].district == district &&
            game->progress.hideout_cleared[index])
        {
            ++count;
        }
    }
    return count;
}

bool turf_district_liberated(const game_t *const game, const district_t district)
{
    const int total = turf_hideouts_in_district(game, district);
    return total > 0 && turf_cleared_in_district(game, district) >= total;
}

static weapon_id_t crew_weapon(const faction_t faction, const int slot)
{
    switch (faction)
    {
        case FACTION_TIDEWATER:
            return slot % 3 == 0 ? WEAPON_SHOTGUN : WEAPON_PISTOL;
        case FACTION_CINDER:
            return slot % 3 == 0 ? WEAPON_SHOTGUN : WEAPON_SMG;
        case FACTION_VELVET:
            return slot % 3 == 0 ? WEAPON_RIFLE : WEAPON_SMG;
        default:
            return WEAPON_PISTOL;
    }
}

static void spawn_crew(game_t *const game, const int hideout_index)
{
    const city_hideout_t *const hideout = &game->city.hideouts[hideout_index];
    const faction_t faction = district_gang(hideout->district);
    int count = 0;
    for (int index = 0; index < game->city.marker_count; ++index)
    {
        const city_marker_t *const marker = &game->city.markers[index];
        if (marker->kind != MARKER_GUARD || marker->data != hideout_index)
        {
            continue;
        }
        const weapon_id_t weapon = crew_weapon(faction, count);
        const ai_style_t style = weapon == WEAPON_SHOTGUN ? AI_STYLE_ENFORCER
                                 : weapon == WEAPON_RIFLE ? AI_STYLE_MARKSMAN
                                                          : AI_STYLE_GRUNT;
        entity_t *const guard = crowd_spawn_combatant(game, faction, marker->position, weapon, style);
        if (guard == NULL)
        {
            break;
        }
        guard->flags |= ENTITY_FLAG_HIDEOUT;
        guard->group = turf_group(hideout_index);
        guard->home = marker->position;
        guard->home_radius = 3.0f;
        ++count;
    }
    /* The lieutenant holds the middle. */
    entity_t *const boss = crowd_spawn_combatant(game, faction, hideout->center,
                                                 faction == FACTION_TIDEWATER ? WEAPON_SHOTGUN
                                                                              : WEAPON_RIFLE,
                                                 AI_STYLE_BOSS);
    if (boss != NULL)
    {
        boss->flags |= ENTITY_FLAG_HIDEOUT | ENTITY_FLAG_ARMORED;
        boss->group = turf_group(hideout_index);
        boss->max_health = LIEUTENANT_HEALTH;
        boss->health = LIEUTENANT_HEALTH;
        boss->home = hideout->center;
        boss->home_radius = 5.0f;
        ++count;
    }
    game->turf.spawned[hideout_index] = true;
    game->turf.alive[hideout_index] = count;
    game->turf.alarmed[hideout_index] = false;
}

static void despawn_crew(game_t *const game, const int hideout_index)
{
    const int group = turf_group(hideout_index);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const person = &game->entities[index];
        if (entity_is_live(person) && person->kind == ENTITY_KIND_HUMAN && person->group == group &&
            human_alive(person))
        {
            entity_destroy(person);
        }
    }
    game->turf.spawned[hideout_index] = false;
}

void turf_reset(game_t *const game)
{
    for (int index = 0; index < game->city.hideout_count; ++index)
    {
        if (game->turf.spawned[index])
        {
            despawn_crew(game, index);
        }
    }
    memset(&game->turf, 0, sizeof(game->turf));
}

static void alarm_crew(game_t *const game, const int hideout_index)
{
    const int group = turf_group(hideout_index);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const person = &game->entities[index];
        if (entity_is_live(person) && person->kind == ENTITY_KIND_HUMAN && person->group == group)
        {
            person->flags |= ENTITY_FLAG_HOSTILE;
        }
    }
    game->turf.alarmed[hideout_index] = true;
}

static void clear_hideout(game_t *const game, const int hideout_index)
{
    const city_hideout_t *const hideout = &game->city.hideouts[hideout_index];
    game->progress.hideout_cleared[hideout_index] = true;
    game->turf.spawned[hideout_index] = false;
    const district_t district = hideout->district;
    const faction_t gang = district_gang(district);
    char message[96];
    snprintf(message, sizeof(message), "%s hideout cleared (%d/%d)", faction_name(gang),
             turf_cleared_in_district(game, district), turf_hideouts_in_district(game, district));
    hud_banner(game, "HIDEOUT CLEARED", message, faction_color(gang));
    game_add_money(game, HIDEOUT_REWARD);
    audio_play(game, SFX_MISSION_PASSED, 0.0f);
    if (turf_district_liberated(game, district))
    {
        snprintf(message, sizeof(message), "%s is free of the %s  +$%d", district_name(district),
                 faction_name(gang), DISTRICT_BONUS);
        hud_notify(game, message, CLITERAL(Color){ 255, 220, 120, 255 });
        game_add_money(game, DISTRICT_BONUS);
    }
    game->faction_anger[gang] = 0.0f;
    save_write(game);
}

void turf_update(game_t *const game, const float dt)
{
    (void)dt;
    for (int index = 0; index < game->city.hideout_count; ++index)
    {
        if (game->progress.hideout_cleared[index])
        {
            continue;
        }
        const city_hideout_t *const hideout = &game->city.hideouts[index];
        const entity_t *const player = game_nearest_player_const(game, hideout->center, false);
        if (player == NULL)
        {
            return;
        }
        const float dx = player->position.x - hideout->center.x;
        const float dz = player->position.z - hideout->center.z;
        const float distance = sqrtf(dx * dx + dz * dz);

        if (!game->turf.spawned[index])
        {
            if (distance < HIDEOUT_SPAWN_RADIUS && human_alive(player))
            {
                spawn_crew(game, index);
            }
            continue;
        }
        if (distance > HIDEOUT_DESPAWN_RADIUS)
        {
            despawn_crew(game, index);
            continue;
        }
        if (!game->turf.alarmed[index] && distance < hideout->radius + 4.0f &&
            player->state == HUMAN_STATE_ACTIVE)
        {
            alarm_crew(game, index);
        }

        /* Count the survivors. */
        const int group = turf_group(index);
        int alive = 0;
        bool any_hostile = false;
        for (int other = 0; other < MAX_ENTITIES; ++other)
        {
            const entity_t *const person = &game->entities[other];
            if (entity_is_live(person) && person->kind == ENTITY_KIND_HUMAN &&
                person->group == group && human_alive(person))
            {
                ++alive;
                any_hostile = any_hostile || (person->flags & ENTITY_FLAG_HOSTILE) != 0u;
            }
        }
        if (any_hostile && !game->turf.alarmed[index])
        {
            alarm_crew(game, index);
        }
        game->turf.alive[index] = alive;
        if (alive == 0)
        {
            clear_hideout(game, index);
        }
    }
}
