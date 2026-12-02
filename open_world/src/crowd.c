/*
 * crowd.c
 * ----------------------------------------------------------------------------
 * Ambient population around the player (see crowd.h).
 * ----------------------------------------------------------------------------
 */

#include "crowd.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"

#include "game.h"
#include "human.h"
#include "turf.h"
#include "weapon.h"

#define SPAWN_INTERVAL 0.35f
#define SPAWN_ATTEMPTS 12

faction_t district_gang(const district_t district)
{
    switch (district)
    {
    case DISTRICT_DOCKS:
        return FACTION_TIDEWATER;
    case DISTRICT_FOUNDRY:
        return FACTION_CINDER;
    case DISTRICT_SPIRE:
        return FACTION_VELVET;
    default:
        return FACTION_NONE;
    }
}

static bool point_in_one_view(const Vector3 eye, const Vector3 forward, const Vector3 point)
{
    const float dx = point.x - eye.x;
    const float dy = point.y + 1.0f - eye.y;
    const float dz = point.z - eye.z;
    const float distance = sqrtf(dx * dx + dy * dy + dz * dz);
    if (distance < 1.0f)
    {
        return true;
    }
    if (distance > 200.0f)
    {
        return false;
    }
    const float dot = (dx * forward.x + dy * forward.y + dz * forward.z) / distance;
    return dot > 0.45f;
}

/* On anyone's screen: the local camera, or a co-op client's. */
bool crowd_point_in_view(const game_t *const game, const Vector3 point)
{
    if (point_in_one_view(game->camera.position, game->camera.forward, point))
    {
        return true;
    }
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const player_slot_t *const seat = &game->players[slot];
        if (seat->active && seat->remote &&
            point_in_one_view(seat->cmd.view_position, seat->cmd.view_forward, point))
        {
            return true;
        }
    }
    return false;
}

/* A point on some block's sidewalk loop. */
static Vector3 random_sidewalk_point(const Vector3 around, const float max_radius,
                                     int *const out_block_x, int *const out_block_z,
                                     int *const out_next_corner)
{
    const float angle = pl_random_float_range(0.0f, 2.0f * PI);
    const float radius = pl_random_float_range(0.0f, max_radius);
    const float x = around.x + sinf(angle) * radius;
    const float z = around.z + cosf(angle) * radius;
    int block_x = (int)floorf(x / BLOCK_PITCH);
    int block_z = (int)floorf(z / BLOCK_PITCH);
    block_x = block_x < 0 ? 0 : (block_x >= CITY_BLOCKS ? CITY_BLOCKS - 1 : block_x);
    block_z = block_z < 0 ? 0 : (block_z >= CITY_BLOCKS ? CITY_BLOCKS - 1 : block_z);
    const int corner = GetRandomValue(0, 3);
    const Vector3 a = ai_walk_corner(block_x, block_z, corner);
    const Vector3 b = ai_walk_corner(block_x, block_z, corner + 1);
    const float t = pl_random_float_range(0.1f, 0.9f);
    *out_block_x = block_x;
    *out_block_z = block_z;
    *out_next_corner = (corner + 1) & 3;
    return CLITERAL(Vector3)
    {
        a.x + (b.x - a.x) * t, CURB_HEIGHT, a.z + (b.z - a.z) * t
    }
    ;
}

bool crowd_find_spawn_point(game_t *const game, const Vector3 around, const float min_radius,
                            const float max_radius, const bool out_of_view,
                            Vector3 *const out_position)
{
    for (int attempt = 0; attempt < SPAWN_ATTEMPTS * 2; ++attempt)
    {
        const float angle = pl_random_float_range(0.0f, 2.0f * PI);
        const float radius = pl_random_float_range(min_radius, max_radius);
        const Vector3 guess =
        {
            around.x + sinf(angle) * radius, CURB_HEIGHT,
                                around.z + cosf(angle) * radius
                                }
                                ;
        if (!city_on_land(guess.x, guess.z))
        {
            continue;
        }
        const Vector3 point = nav_nearest_walkable(&game->nav, guess, 6.0f);
        if (!nav_walkable(&game->nav, point.x, point.z) ||
            !city_point_free(&game->city, point.x, point.z, HUMAN_RADIUS))
        {
            continue;
        }
        if (out_of_view && attempt < SPAWN_ATTEMPTS && crowd_point_in_view(game, point))
        {
            continue;
        }
        *out_position = point;
        return true;
    }
    return false;
}

entity_t *crowd_spawn_civilian(game_t *const game, const Vector3 position)
{
    entity_t *const person =
        human_spawn(game, FACTION_NONE, position, pl_random_float_range(-PI, PI));
    if (person == NULL)
    {
        return NULL;
    }
    if (!ai_attach(game, person, AI_STYLE_CIVILIAN))
    {
        entity_destroy(person);
        return NULL;
    }
    return person;
}

entity_t *crowd_spawn_combatant(game_t *const game, const faction_t faction, const Vector3 position,
                                const weapon_id_t weapon, const ai_style_t style)
{
    entity_t *const person = human_spawn(game, faction, position, pl_random_float_range(-PI, PI));
    if (person == NULL)
    {
        return NULL;
    }
    if (!ai_attach(game, person, style))
    {
        entity_destroy(person);
        return NULL;
    }
    human_arm(person, weapon);
    return person;
}

/* ========================================================================== */
/* Population                                                                 */
/* ========================================================================== */

typedef struct census_s
{
    int civilians;
    int walkers;
    int patrol_police;
}
census_t;

static bool is_ambient(const entity_t *const person)
{
    return (person->flags & (ENTITY_FLAG_MISSION | ENTITY_FLAG_HIDEOUT | ENTITY_FLAG_PLAYER)) == 0u;
}

static census_t take_census(game_t *const game, const Vector3 center, const float dt)
{
    census_t census =
    {
        0, 0, 0
    }
    ;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const person = &game->entities[index];
        if (!entity_is_live(person) || person->kind != ENTITY_KIND_HUMAN)
        {
            continue;
        }
        const float nearest = game_nearest_player_distance(game, person->position);
        const float distance_sq = nearest * nearest;

        /* Bodies fade away. */
        if (person->state == HUMAN_STATE_DEAD && (person->flags & ENTITY_FLAG_PLAYER) == 0u)
        {
            const bool far = distance_sq > 70.0f * 70.0f;
            if (person->death_timer > CORPSE_SECONDS ||
                (far && person->death_timer > 4.0f && !crowd_point_in_view(game, person->position)))
            {
                if ((person->flags & ENTITY_FLAG_MISSION) == 0u ||
                    person->death_timer > CORPSE_SECONDS)
                {
                    entity_destroy(person);
                }
            }
            continue;
        }
        if (!is_ambient(person) || person->state == HUMAN_STATE_IN_VEHICLE)
        {
            continue;
        }
        if (distance_sq > CROWD_DESPAWN * CROWD_DESPAWN)
        {
            entity_destroy(person);
            continue;
        }
        /* Count only the crowd around the player being filled in. */
        const float cx = person->position.x - center.x;
        const float cz = person->position.z - center.z;
        if (cx * cx + cz * cz > CROWD_DESPAWN * CROWD_DESPAWN)
        {
            continue;
        }
        if (person->faction == FACTION_NONE)
        {
            ++census.civilians;
        }
        else if ((person->flags & ENTITY_FLAG_WALKER) != 0u)
        {
            ++census.walkers;
        }
        else if (person->faction == FACTION_POLICE)
        {
            ++census.patrol_police;
        }
    }
    (void)dt;
    return census;
}

static void spawn_civilian_near(game_t *const game, const Vector3 center)
{
    for (int attempt = 0; attempt < SPAWN_ATTEMPTS; ++attempt)
    {
        int block_x;
        int block_z;
        int corner;
        const Vector3 point =
            random_sidewalk_point(center, CROWD_SPAWN_MAX, &block_x, &block_z, &corner);
        const float dx = point.x - center.x;
        const float dz = point.z - center.z;
        const float distance_sq = dx * dx + dz * dz;
        if (distance_sq < CROWD_SPAWN_MIN * CROWD_SPAWN_MIN ||
            distance_sq > CROWD_SPAWN_MAX * CROWD_SPAWN_MAX)
        {
            continue;
        }
        if (crowd_point_in_view(game, point) && distance_sq < 90.0f * 90.0f)
        {
            continue;
        }
        const district_t district = city_district_at(&game->city, point.x, point.z);
        if ((district == DISTRICT_DOCKS || district == DISTRICT_FOUNDRY) && pl_random_chance(0.55f))
        {
            return; /* the industrial districts are quieter */
        }
        if (!city_point_free(&game->city, point.x, point.z, HUMAN_RADIUS))
        {
            continue;
        }
        entity_t *const person = crowd_spawn_civilian(game, point);
        if (person != NULL)
        {
            ai_start_walk(person, block_x, block_z, corner);
        }
        return;
    }
}

static void spawn_walkers_near(game_t *const game, const Vector3 center, const bool police)
{
    for (int attempt = 0; attempt < SPAWN_ATTEMPTS; ++attempt)
    {
        int block_x;
        int block_z;
        int corner;
        const Vector3 point =
            random_sidewalk_point(center, CROWD_SPAWN_MAX, &block_x, &block_z, &corner);
        const float dx = point.x - center.x;
        const float dz = point.z - center.z;
        const float distance_sq = dx * dx + dz * dz;
        if (distance_sq < CROWD_SPAWN_MIN * CROWD_SPAWN_MIN ||
            distance_sq > CROWD_SPAWN_MAX * CROWD_SPAWN_MAX || crowd_point_in_view(game, point))
        {
            continue;
        }
        const district_t district = game->city.blocks[block_z][block_x].district;
        faction_t faction = FACTION_POLICE;
        if (!police)
        {
            faction = district_gang(district);
            if (faction == FACTION_NONE || turf_district_liberated(game, district))
            {
                return;
            }
        }
        else if (district != DISTRICT_SPIRE && district != DISTRICT_ELM)
        {
            return;
        }
        const int walk_dir = GetRandomValue(0, 1) == 0 ? 1 : -1;
        for (int count = 0; count < 2; ++count)
        {
            weapon_id_t weapon = WEAPON_PISTOL;
            ai_style_t style = AI_STYLE_GRUNT;
            if (police)
            {
                style = AI_STYLE_POLICE;
            }
            else if (faction == FACTION_CINDER)
            {
                weapon = count == 0 ? WEAPON_SMG : WEAPON_SHOTGUN;
                style = count == 0 ? AI_STYLE_GRUNT : AI_STYLE_ENFORCER;
            }
            else if (faction == FACTION_VELVET)
            {
                weapon = WEAPON_SMG;
            }
            else
            {
                weapon = count == 0 ? WEAPON_PISTOL : WEAPON_SHOTGUN;
                style = count == 0 ? AI_STYLE_GRUNT : AI_STYLE_ENFORCER;
            }
            const Vector3 at =
            {
                point.x + (float)count * 0.8f, point.y,
                                 point.z + (float)count * 0.4f
                                 }
                                 ;
            entity_t *const person = crowd_spawn_combatant(game, faction, at, weapon, style);
            if (person == NULL)
            {
                return;
            }
            if (!police)
            {
                person->flags |= ENTITY_FLAG_WALKER;
            }
            ai_start_walk(person, block_x, block_z, corner);
            person->walk_dir = walk_dir;
        }
        return;
    }
}

void crowd_update(game_t *const game, const float dt)
{
    crowd_state_t *const crowd = &game->crowd;
    /* Like traffic: each round fills in around one member of the crew. */
    const entity_t *player = NULL;
    for (int tries = 0; tries <= MAX_PLAYERS && player == NULL; ++tries)
    {
        player = game_slot_player_const(game, crowd->anchor_slot);
        if (player == NULL)
        {
            crowd->anchor_slot = (crowd->anchor_slot + 1) % MAX_PLAYERS;
        }
    }
    if (player == NULL)
    {
        return;
    }
    const Vector3 center = player->position;
    const census_t census = take_census(game, center, dt);

    crowd->spawn_timer -= dt;
    if (crowd->spawn_timer > 0.0f)
    {
        return;
    }
    const int crew = game_player_count(game);
    crowd->spawn_timer = SPAWN_INTERVAL / (float)(crew > 0 ? crew : 1);
    crowd->anchor_slot = (crowd->anchor_slot + 1) % MAX_PLAYERS; /* next round: someone else */

    const float night = game_night_factor(game);
    const int civilian_target =
        (int)((float)CROWD_TARGET_DAY + (float)(CROWD_TARGET_NIGHT - CROWD_TARGET_DAY) * night);
    if (census.civilians < civilian_target)
    {
        spawn_civilian_near(game, center);
    }
    if (census.walkers < GANG_WALKER_TARGET && pl_random_chance(0.35f))
    {
        spawn_walkers_near(game, center, false);
    }
    if (census.patrol_police < 2 && game->heat.level == 0 && pl_random_chance(0.08f))
    {
        spawn_walkers_near(game, center, true);
    }
}

void crowd_clear_ambient(game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const person = &game->entities[index];
        if (!entity_is_live(person) || person->kind != ENTITY_KIND_HUMAN)
        {
            continue;
        }
        if (is_ambient(person) && person->state != HUMAN_STATE_IN_VEHICLE)
        {
            entity_destroy(person);
        }
    }
}
