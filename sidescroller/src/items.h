/*
 * items.h
 * ----------------------------------------------------------------------------
 * Items system: pickups (food, coins, meter batteries, extra lives) and the
 * breakable props that hide them (crates, barrels, trash cans).
 * ----------------------------------------------------------------------------
 */

#ifndef ITEMS_H
#define ITEMS_H

#include "entity.h"

entity_t *items_spawn_pickup(game_t *game, pickup_type_t type, float x,
                             float y, float z);

entity_t *items_spawn_prop(game_t *game, prop_type_t type, float x, float y,
                           pickup_type_t contents);

/* Called by combat when a prop's health reaches zero. */
void items_break_prop(game_t *game, entity_t *prop);

/* Collection by players and pickup expiry. */
void items_update(game_t *game, float delta_seconds);

void items_draw_pickup(const entity_t *pickup, Vector2 screen, float time);
void items_draw_prop(const entity_t *prop, Vector2 screen);

/* Shared with the HUD so pickup names match. */
const char *items_pickup_name(pickup_type_t type);

#endif /* ITEMS_H */
