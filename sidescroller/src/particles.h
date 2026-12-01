/*
 * particles.h
 * ----------------------------------------------------------------------------
 * Particle effects.  Particles are ordinary fat entities
 * (ENTITY_KIND_PARTICLE), so they depth sort with everything else and use
 * the same physics (gravity, bounce) for free.
 * ----------------------------------------------------------------------------
 */

#ifndef PARTICLES_H
#define PARTICLES_H

#include <stdbool.h>

#include "entity.h"

void particles_spawn_hit(game_t *game, float x, float y, float z,
                         int direction, bool heavy);
void particles_spawn_dust(game_t *game, float x, float y, int count,
                          float spread);
void particles_spawn_debris(game_t *game, float x, float y, float z,
                            Color color, int count);
void particles_spawn_shards(game_t *game, float x, float y, float z,
                            int count);
void particles_spawn_ring(game_t *game, float x, float y, float z,
                          Color color, float size);
void particles_spawn_text(game_t *game, float x, float y, float z,
                          const char *text, Color color);

void particles_update(game_t *game, float delta_seconds);

void particles_draw(const entity_t *particle, Vector2 screen);

#endif /* PARTICLES_H */
