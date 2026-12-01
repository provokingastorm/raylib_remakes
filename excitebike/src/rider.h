/*
 * rider.h
 * ----------------------------------------------------------------------------
 * Riders in a race: where controls come from (pad or AI), bike_step and
 * what its events mean for the race (sound, dust, crashes, remounting,
 * laps), and contact between bikes.
 *
 * Order within rider_update_all
 *   1. controls for every rider (input, or rival_think)
 *   2. lane changes into an occupied lane are refused
 *   3. bike_step and event reactions
 *   4. crash tumbles and remounting
 *   5. laps and the finish line
 *   6. bike to bike contact (rear ending crashes the rider behind)
 * ----------------------------------------------------------------------------
 */

#ifndef RIDER_H
#define RIDER_H

#include <stdbool.h>

#include "bike.h"
#include "entity.h"

/* Creates a rider on the grid. */
entity_t *rider_spawn(game_t *game, int roster_id, int grid_slot, float x, int lane,
                      bool is_player);

/* Steps every rider.  While `frozen` (intro, countdown) bikes do not move
 * but engines may rev. */
void rider_update_all(game_t *game, float delta_seconds, bool frozen);

/* Reads the virtual pad into bike controls. */
void rider_controls_from_input(const game_t *game, bike_controls_t *out_controls);

/* Short reason for a crash ("CASED IT"). */
const char *rider_crash_text(crash_cause_t cause);

/* Knocks a rider off right now, with the usual effects (--capture). */
void rider_force_crash(game_t *game, entity_t *rider, crash_cause_t cause);

#endif /* RIDER_H */
