/*
 * particles.h
 * ----------------------------------------------------------------------------
 * Short lived visual effects: dirt roost, dust, splashes, smoke, sparks,
 * bike debris, bale straw, confetti and floating words.  Particles are
 * ordinary fat entities (ENTITY_KIND_PARTICLE) living in the same x / z / h
 * world as the riders, so they are projected and depth sorted the same way.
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
entity_t *particles_spawn(game_t *game, particle_type_t type, float x, float z, float h, float vx,
                          float vz, float vh, Color color, float size, float lifetime);

/* ---- Bundles ------------------------------------------------------------ */

/* Dirt thrown back and up from a rider's rear wheel. */
void particles_roost(game_t *game, const entity_t *rider, Color color, int count);
void particles_dust(game_t *game, float x, float z, float h, int count, Color color,
                    float strength);
void particles_splash(game_t *game, float x, float z, float h, int count, Color color,
                      float forward_speed);
void particles_smoke(game_t *game, float x, float z, float h, Color color, float size);
void particles_sparks(game_t *game, float x, float z, float h, int count);
void particles_debris(game_t *game, float x, float z, float h, float forward_speed, Color color,
                      int count);
void particles_straw(game_t *game, float x, float z, float h, int count);
void particles_text(game_t *game, float x, float z, float h, const char *text, Color color);
void particles_confetti(game_t *game, float x, float z, float h, int count);

/* ---- Update and draw ---------------------------------------------------- */

void particles_update(game_t *game, float delta_seconds);

/* Draws the particles whose depth falls in one lane band (0 far .. 2 near);
 * band 3 draws text and anything in front of the track. */
void particles_draw_band(const game_t *game, int band);

#endif /* PARTICLES_H */
