/*
 * particles.h
 * ----------------------------------------------------------------------------
 * Short lived effects as fat entities (ENTITY_KIND_PARTICLE): muzzle flashes,
 * tracers, casings, impact dust and sparks, hit puffs, smoke, fire,
 * explosions, debris, glass and floating text.  Each spawner picks sensible
 * defaults; particles_update moves, fades and frees them.  When the pool is
 * nearly full, cosmetic spawns are skipped rather than starving gameplay.
 * ----------------------------------------------------------------------------
 */

#ifndef PARTICLES_H
#define PARTICLES_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"

entity_t *particle_spawn(game_t *game, particle_type_t type, Vector3 position, Vector3 velocity,
                         Color color, float size, float lifetime);

void particles_update(game_t *game, float delta_seconds);

void particles_tracer(game_t *game, Vector3 from, Vector3 to, Color color);
void particles_muzzle(game_t *game, Vector3 position, Vector3 direction);
void particles_shell(game_t *game, Vector3 position, Vector3 side);
void particles_impact(game_t *game, Vector3 point, Vector3 normal, bool flesh);
void particles_sparks(game_t *game, Vector3 point, Vector3 normal, int count);
void particles_glass(game_t *game, Vector3 point, int count);
/* A burst of leaves drifting down (a felled tree). */
void particles_leaves(game_t *game, Vector3 point, Color color, int count);
entity_t *particles_smoke(game_t *game, Vector3 position, float darkness, float size);
void particles_fire(game_t *game, Vector3 position, float size);
void particles_explosion(game_t *game, Vector3 position, float radius);
void particles_text(game_t *game, Vector3 position, const char *text, Color color);
void particles_ring(game_t *game, Vector3 position, Color color, float size);

#endif /* PARTICLES_H */
