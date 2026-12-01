/*
 * ai.h
 * ----------------------------------------------------------------------------
 * Enemy AI built on petelib's Halo 2 style behavior trees.
 *
 * One shared tree drives every enemy.  Each enemy type gets a behavior
 * *style* generated from its roster entry, which disables the branches it
 * has no moves for (a punk has no charge, a tosser has no slam, ...).
 *
 *   root (PRIORITY)
 *     incapacitated     being hit / knocked down: stand still
 *     enter_screen      walk in from off screen
 *     summon            boss calls for backup at health thresholds
 *     slam              boss shockwave when players are close
 *     charge            long horizontal rush when lined up
 *     throw             lob a bottle when lined up at range
 *     melee             swing when in reach (needs an attack token)
 *     approach          close in on the target (needs an attack token)
 *     keep_distance     ranged enemies back off to throwing range
 *     surround          circle the target at a respectful distance
 *     idle
 *
 * Attack tokens keep the fight readable: only a few enemies may close in on
 * the players at once (ATTACK_TOKENS_BASE + extra players); the rest
 * surround and wait their turn.  Bosses ignore tokens.
 * ----------------------------------------------------------------------------
 */

#ifndef AI_H
#define AI_H

#include <stdbool.h>

#include "entity.h"

/* Builds the shared behavior tree and one style per enemy type.  Safe to
 * call more than once. */
void ai_init(void);

/* Gives an enemy a behavior tree actor from the brain pool. */
bool ai_attach_brain(game_t *game, entity_t *entity);

/* Ticks every enemy's behavior tree, which writes its intent. */
void ai_update(game_t *game, float delta_seconds);

/* Name of the deepest running behavior (debug overlay). */
const char *ai_debug_behavior_name(const game_t *game, const entity_t *entity);

#endif /* AI_H */
