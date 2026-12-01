/*
 * player.h
 * ----------------------------------------------------------------------------
 * Player system: maps each joined slot's input device onto its fighter's
 * intent, and owns the arcade rules around the fighter (lives, respawns,
 * score, combo counter, extra lives).
 * ----------------------------------------------------------------------------
 */

#ifndef PLAYER_H
#define PLAYER_H

#include <stdbool.h>

#include "entity.h"

/* Spawns the fighter for slot `slot_index` at a stage position. */
entity_t *player_spawn(game_t *game, int slot_index, float x, float y);

/* Spawns every joined player at the start of a stage. */
void player_spawn_all(game_t *game);

/* Input -> intent, respawn timers, combo timers. */
void player_update(game_t *game, float delta_seconds);

/* Returns the slot's fighter, or NULL when it has none right now. */
entity_t *player_get_entity(game_t *game, int slot_index);

/* Adds score to the slot that owns `player_entity` (ignored for NULL or
 * non player entities). */
void player_add_score(game_t *game, const entity_t *player_entity, int points);

/* Called by combat when a player fighter lands a hit. */
void player_on_hit_landed(game_t *game, entity_t *player_entity,
                          float meter_gain);

/* True while at least one player still has a fighter or lives left. */
bool player_any_in_game(const game_t *game);

/* Average x of living players; returns `fallback` when there are none. */
float player_average_x(game_t *game, float fallback);

#endif /* PLAYER_H */
