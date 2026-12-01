/*
 * particles.h
 * ----------------------------------------------------------------------------
 * Short lived visual effects.  Particles are ordinary fat entities
 * (ENTITY_KIND_PARTICLE) so they share the pool and its handles; this
 * module spawns them in useful bundles, moves them and draws them.
 *
 * Nothing in the simulation depends on particles, so a full pool simply
 * means some effects are skipped.
 * ----------------------------------------------------------------------------
 */

#ifndef PARTICLES_H
#define PARTICLES_H

#include <stdbool.h>

#include "entity.h"

/* One particle; returns NULL when the pool is full. */
entity_t *particles_spawn(game_t *game, particle_type_t type, Vector2 position,
                          Vector2 velocity, Color color, float size, float lifetime);

/* ---- Bundles ------------------------------------------------------------ */

void particles_dust(game_t *game, Vector2 position, int count, Color color);
void particles_puff(game_t *game, Vector2 position, int count, Color color);
void particles_sparks(game_t *game, Vector2 position, int count, Color color);
void particles_ring(game_t *game, Vector2 position, Color color, float radius);
void particles_stars(game_t *game, Vector2 position, int count);
void particles_text(game_t *game, Vector2 position, const char *text, Color color);
void particles_lantern_lit(game_t *game, Vector2 position);
void particles_charm_taken(game_t *game, Vector2 position);
void particles_tile_debris(game_t *game, Vector2 tile_center);
void particles_death_burst(game_t *game, Vector2 position, Vector2 velocity);

/* Lit lanterns breathe embers; call with the lantern's position. */
void particles_ember(game_t *game, Vector2 position);

/* ---- Update and draw ---------------------------------------------------- */

void particles_update(game_t *game, float delta_seconds);

/* Draws the particles on one side of the tile layer. */
void particles_draw(const game_t *game, bool behind_tiles);

/* Additive glow for particles flagged ENTITY_FLAG_GLOW. */
void particles_draw_glow(const game_t *game);

#endif /* PARTICLES_H */
