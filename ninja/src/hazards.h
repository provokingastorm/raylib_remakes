/*
 * hazards.h
 * ----------------------------------------------------------------------------
 * Everything in a courtyard that kills on touch and moves: blades sliding
 * back and forth on straight tracks, arrow traps (tiles that fire on a
 * fixed rhythm), and the arrows and shuriken in flight.
 *
 * Arrow traps are stateless: whether a trap fires this step is worked out
 * from the stage clock and the trap's phase, so every attempt at a stage
 * sees exactly the same rhythm.
 * ----------------------------------------------------------------------------
 */

#ifndef HAZARDS_H
#define HAZARDS_H

#include <stdbool.h>

#include "entity.h"

/* A blade centered on the tile, sliding along x (or y when `vertical`)
 * between the nearest walls. */
void hazards_spawn_blade(game_t *game, int tile_x, int tile_y, bool vertical);

/* Launches an arrow or shuriken. */
entity_t *hazards_spawn_projectile(game_t *game, projectile_type_t type, Vector2 position,
                                   Vector2 velocity);

/* Fires traps, moves blades and projectiles, kills the courier on contact. */
void hazards_update(game_t *game, float delta_seconds);

#endif /* HAZARDS_H */
