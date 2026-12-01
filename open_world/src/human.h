/*
 * human.h
 * ----------------------------------------------------------------------------
 * Everything people have in common, whoever controls them: spawning and
 * dressing, walking and running, jumping and crouching, colliding with the
 * city and each other, being knocked flying, dying, and the shape bullets
 * test against.
 *
 * Controllers (player.c, ai.c, crowd.c) only ever write the ctl_* fields;
 * human_update_all turns them into motion, so the player and every NPC
 * obey exactly the same physics.
 *
 * Hit shape: a head sphere on top of a vertical body cylinder.  It shrinks
 * when crouching, and lying bodies are a low sphere.
 * ----------------------------------------------------------------------------
 */

#ifndef HUMAN_H
#define HUMAN_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"

/* Spawns a person standing at `position`, dressed and given health for
 * their faction.  No brain and no weapon yet. */
entity_t *human_spawn(game_t *game, faction_t faction, Vector3 position, float yaw);

/* Hands a person a weapon with a full magazine and infinite reserve. */
void human_arm(entity_t *person, weapon_id_t weapon);

/* Movement, collisions, falls and weapons for every person. */
void human_update_all(game_t *game, float delta_seconds);

/* Sends a person tumbling with this velocity. */
void human_knock(game_t *game, entity_t *person, Vector3 velocity);

/* Puts a person on the ground for good. */
void human_kill(game_t *game, entity_t *person, Vector3 direction);

bool  human_alive(const entity_t *person);
bool  human_can_act(const entity_t *person);    /* alive, on foot, upright  */
float human_height(const entity_t *person);
Vector3 human_eye(const entity_t *person);
Vector3 human_chest(const entity_t *person);

/* Local avoidance for walkers: the nav grid knows nothing about cars, so
 * when the next step would walk into one, turn along its side instead.
 * `dir` is a unit XZ direction; the result is too. */
Vector2 human_steer_around_cars(const game_t *game, const entity_t *person, Vector2 dir);

/* Ray against the person's hit shape. */
bool human_ray_hit(const entity_t *person, Vector3 origin, Vector3 dir, float max_distance,
                   float *out_distance, bool *out_headshot);

/* Human readable role for the debug overlay and the HUD. */
const char *faction_name(faction_t faction);
Color faction_color(faction_t faction);

#endif /* HUMAN_H */
