/*
 * fighter.h
 * ----------------------------------------------------------------------------
 * The shared fighter state machine.  Players and enemies are both
 * "fighters": the same states, the same movement, the same attack
 * handling.  The only difference is who writes the entity's intent fields
 * (player.c from input, ai.c from behavior trees).
 *
 *            +--------- attack / special ---------+
 *            |                                    v
 *   IDLE <-> WALK <-> RUN ---- jump ----> JUMP -> ATTACK (air)
 *    ^                                            |
 *    |            hit                             | land
 *    +-- HURT <------- any ----------> KNOCKED ---+--> DOWN --> GETUP
 *                                         |                 \
 *                                         +-- no health ----> DEAD
 * ----------------------------------------------------------------------------
 */

#ifndef FIGHTER_H
#define FIGHTER_H

#include <stdbool.h>

#include "entity.h"

/* Copies stats from the roster into a freshly spawned entity. */
void fighter_setup_player(entity_t *entity, fighter_id_t fighter);
void fighter_setup_enemy(entity_t *entity, enemy_type_t type,
                         float health_scale);

/* Advances every fighter by one step. */
void fighter_update(game_t *game, float delta_seconds);

void fighter_set_state(entity_t *entity, fighter_state_t state);

/* Starts an attack immediately (resets hit lists, applies costs). */
void fighter_start_attack(game_t *game, entity_t *entity, attack_id_t attack);

/* IDLE, WALK or RUN: free to move or start something new. */
bool fighter_is_actionable(const entity_t *entity);

/* Not downed, not dead, not dropping in: a valid target for enemies. */
bool fighter_is_targetable(const entity_t *entity);

void fighter_face_toward(entity_t *entity, float target_x);

#endif /* FIGHTER_H */
