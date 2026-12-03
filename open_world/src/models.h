/*
 * models.h
 * ----------------------------------------------------------------------------
 * Procedural models for everything that moves, assembled each frame from
 * three unit meshes (cube, glowing cube, cylinder) with per-part transforms.
 *
 *   People    legs, torso, arms and head swing with a walk cycle driven by
 *             speed; arms come up to aim along the aim pitch; crouching
 *             folds the legs; the knocked down and the dead topple over in
 *             the direction they were hit.  Outfits (jacket, cap, bandana)
 *             and colors come from the entity.
 *   Vehicles  body, glasshouse and roof, cargo boxes for vans and trucks,
 *             wheels that spin and steer, head and tail lights, a police
 *             light bar that flashes, a taxi sign.
 *   Pickups   small spinning items.
 * ----------------------------------------------------------------------------
 */

#ifndef MODELS_H
#define MODELS_H

#include "entity.h"

void models_draw_human(const game_t *game, const entity_t *person);

/* An arm and gun out of a car window, for a seated shooter leaning out. */
void models_draw_window_gun(const game_t *game, const entity_t *person);
void models_draw_vehicle(const game_t *game, const entity_t *car);
void models_draw_pickup(const game_t *game, const entity_t *pickup);
void models_draw_grenade(const game_t *game, const entity_t *grenade);

#endif /* MODELS_H */
