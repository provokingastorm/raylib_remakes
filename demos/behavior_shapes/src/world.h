/*
 * world.h
 * ----------------------------------------------------------------------------
 * Simulation: spawning, the player, perception (behavior tags), movement,
 * grenades, and the steering helpers the behavior actions call.
 * ----------------------------------------------------------------------------
 */

#ifndef BEHAVIOR_SHAPES_WORLD_H
#define BEHAVIOR_SHAPES_WORLD_H

#include "game.h"

/* Clears the arena and spawns the player plus the starting agents. */
void world_reset(game_t *game);

/* Spawns an agent of `kind` at `position`; NULL when the arena is full. */
entity_t *world_spawn_agent(game_t *game, entity_kind_t kind, Vector2 position);

/* Advances the whole simulation (input already applied to the player). */
void world_update(game_t *game, float delta_seconds);

/* Player input: movement, clicks, whistle. */
void world_handle_input(game_t *game, float delta_seconds);

Vector2 world_player_position(game_t *game);
Vector2 world_clamp_to_arena(Vector2 point, float radius);
void world_spawn_grenade(game_t *game, Vector2 from, Vector2 to);
void world_hit_player(game_t *game);

/* Steering for behavior actions.  agent_move_to sets the velocity toward
 * `target` at speed * speed_scale and returns true once it has arrived. */
bool agent_move_to(entity_t *agent, Vector2 target, float speed_scale);
void agent_stop(entity_t *agent);
void agent_face(entity_t *agent, Vector2 point);

#endif /* BEHAVIOR_SHAPES_WORLD_H */
