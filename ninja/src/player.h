/*
 * player.h
 * ----------------------------------------------------------------------------
 * The courier: turns input (or the solver's bot) into movement, reacts to
 * movement events with sounds and particles, and handles dying, restarting
 * and stepping out through the moon gate.  The scarf is a little verlet
 * rope that trails behind and shows off momentum.
 * ----------------------------------------------------------------------------
 */

#ifndef PLAYER_H
#define PLAYER_H

#include "entity.h"

/* Creates the courier at the stage's start point. */
void player_spawn(game_t *game);

void player_update(game_t *game, float delta_seconds);

/* Scatters the courier; the attempt restarts after DEATH_RESTART_SECONDS. */
void player_kill(game_t *game, death_cause_t cause);

/* Freezes the courier in the gate while the clear card comes up. */
void player_begin_exit(game_t *game, entity_t *player);

/* The courier entity, or NULL. */
entity_t *player_get(game_t *game);

/* Where the scarf is tied (also where the rope leaves the hand). */
Vector2 player_neck(const entity_t *player);
Vector2 player_hand(const entity_t *player);

/* A stand-alone courier figure for menus: placed with its feet at `feet`,
 * then animated (breathing, scarf in the wind) without any physics. */
void player_setup_figure(entity_t *figure, Vector2 feet, int facing);
void player_animate_figure(entity_t *figure, float delta_seconds);

#endif /* PLAYER_H */
