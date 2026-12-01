/*
 * guard.h
 * ----------------------------------------------------------------------------
 * Night watchmen.  A watchman patrols a floor carrying a lantern pole; its
 * light is a sight cone that walls block.  When the courier stands in the
 * light the watchman shouts, winds up and throws a shuriken, again and
 * again while the courier stays visible.  Out of sight, it searches for a
 * moment, then goes back to its rounds.
 *
 * Touching a watchman from the side is fatal; landing on its hat knocks it
 * out for the rest of the attempt and bounces the courier up.
 *
 * Behavior tree (petelib, Halo 2 style), one shared tree for all guards:
 *
 *   root (PRIORITY)
 *   |- knocked_out              relevant while stomped; lies there
 *   |- engage (SEQUENCE_LOOP)   relevant while the courier is seen or
 *   |  |- windup                  remembered
 *   |  |- throw
 *   |  '- recover
 *   |- search                   stimulus LOST_SIGHT; looks both ways
 *   '- patrol (SEQUENCE_LOOP)
 *      |- walk                  until a wall, ledge or spikes
 *      '- turn                  pause, then face the other way
 * ----------------------------------------------------------------------------
 */

#ifndef GUARD_H
#define GUARD_H

#include <stdbool.h>

#include "entity.h"

/* Builds the shared behavior tree.  Call once at startup. */
void guard_init(void);

/* A watchman standing on the tile below (tile_x, tile_y). */
void guard_spawn(game_t *game, int tile_x, int tile_y);

void guard_update(game_t *game, float delta_seconds);

/* Eye position and the cone's center direction (for drawing). */
Vector2 guard_eye(const entity_t *guard);

/* Name of the deepest running behavior (debug overlay). */
const char *guard_debug_state(const game_t *game, const entity_t *guard);

#endif /* GUARD_H */
