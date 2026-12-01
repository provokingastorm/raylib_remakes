/*
 * physics.h
 * ----------------------------------------------------------------------------
 * 2.5D movement for every entity: integrate velocity, gravity on z, floor
 * landing and bounces, floor band and screen clamps, wall bounces for
 * knocked bodies, friction, and soft separation between enemies.
 * ----------------------------------------------------------------------------
 */

#ifndef PHYSICS_H
#define PHYSICS_H

#include "entity.h"

void physics_update(game_t *game, float delta_seconds);

#endif /* PHYSICS_H */
