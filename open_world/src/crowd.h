/*
 * crowd.h
 * ----------------------------------------------------------------------------
 * The people of Port Calder.
 *
 * The city is far too big to simulate everyone, so the crowd manager keeps
 * a bubble of life around the player: civilians strolling the sidewalks
 * (fewer at night, fewer in the docks and the foundry), gang foot patrols in
 * districts whose hideouts still stand, and pairs of beat cops downtown.
 * People are spawned out of view between CROWD_SPAWN_MIN and _MAX meters
 * away and quietly removed past CROWD_DESPAWN.  Bodies are cleared after a
 * while.  Anyone flagged ENTITY_FLAG_MISSION or ENTITY_FLAG_HIDEOUT belongs
 * to another system and is left alone.
 *
 * The spawn helpers here are shared with heat.c, turf.c and mission.c.
 * ----------------------------------------------------------------------------
 */

#ifndef CROWD_H
#define CROWD_H

#include <stdbool.h>

#include "raylib.h"
#include "ai.h"
#include "city.h"
#include "entity.h"

typedef struct crowd_state_s
{
    float spawn_timer;
    int   anchor_slot;   /* whose surroundings get filled next */
} crowd_state_t;

void crowd_update(game_t *game, float delta_seconds);

/* Removes every ambient person (keeps mission and hideout people). */
void crowd_clear_ambient(game_t *game);

entity_t *crowd_spawn_civilian(game_t *game, Vector3 position);

/* An armed person with a brain.  Gang members get their gang's look. */
entity_t *crowd_spawn_combatant(game_t *game, faction_t faction, Vector3 position,
                                weapon_id_t weapon, ai_style_t style);

/* A walkable spot between min and max meters from `around`, preferably out
 * of the camera's view.  False when none was found. */
bool crowd_find_spawn_point(game_t *game, Vector3 around, float min_radius, float max_radius,
                            bool out_of_view, Vector3 *out_position);

/* Roughly: is this point on screen? */
bool crowd_point_in_view(const game_t *game, Vector3 point);

/* The gang that runs a district (FACTION_NONE for Elm Heights). */
faction_t district_gang(district_t district);

#endif /* CROWD_H */
