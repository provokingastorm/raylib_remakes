/*
 * projectile.h
 * ----------------------------------------------------------------------------
 * Projectiles: thrown bottles (lobbed arcs that shatter on the floor) and
 * boss shockwaves (roll along the floor).  They are fat entities with
 * ENTITY_KIND_PROJECTILE; this system spawns, moves, collides and draws
 * them.
 * ----------------------------------------------------------------------------
 */

#ifndef PROJECTILE_H
#define PROJECTILE_H

#include "entity.h"

/* Releases the projectile an attack carries, from `owner`'s hand. */
void projectile_spawn_from(game_t *game, entity_t *owner,
                           projectile_type_t type);

void projectile_update(game_t *game, float delta_seconds);

void projectile_draw(const entity_t *projectile, Vector2 screen);

#endif /* PROJECTILE_H */
