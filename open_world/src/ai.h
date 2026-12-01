/*
 * ai.h
 * ----------------------------------------------------------------------------
 * AI for people on foot, built on petelib's behavior trees.
 *
 * Two trees are built once and shared by everybody:
 *
 *   Combat tree (gang members and police)
 *     root (priority)
 *       evade          stimulus: a grenade landed nearby -> run
 *       combat         [COMBAT] (priority)
 *         reload       magazine empty -> reload, crouched if in cover
 *         retreat      badly hurt -> back off to safety   (cooldown 15 s)
 *         charge       close and visible -> rush in firing (enforcers)
 *         cover        a box between me and the threat -> hold it, peek,
 *                      fire bursts, duck; released if flanked
 *         strafe       target visible -> sidestep and fire bursts
 *         search       target lost -> go to the last known position
 *       investigate    [ALERT] heard shots -> go and look
 *       idle           [IDLE] (priority)
 *         guard        loiter around a post (hideouts, missions)
 *         wander       walk the sidewalks (patrols, gang walkers)
 *         stand
 *
 *   Civilian tree
 *     root (priority)
 *       flee           stimulus: gunfire / hurt / grenade -> run, then cower
 *       wander         walk the sidewalks, crossing at corners
 *       stand
 *
 * Styles customize the combat tree per character: grunts never charge,
 * enforcers charge and never retreat, bosses neither charge nor retreat.
 *
 * Perception runs every AI_THINK_INTERVAL: sight is range + field of view +
 * a line of sight raycast; hearing comes from combat.c via ai_notify_*.  A
 * spotted target is shared with allies nearby.
 * ----------------------------------------------------------------------------
 */

#ifndef AI_H
#define AI_H

#include <stdbool.h>

#include "petelib_behavior.h"
#include "entity.h"

typedef enum ai_style_e
{
    AI_STYLE_CIVILIAN = 0,
    AI_STYLE_GRUNT,
    AI_STYLE_ENFORCER,
    AI_STYLE_MARKSMAN,
    AI_STYLE_POLICE,
    AI_STYLE_BOSS,
    AI_STYLE_COUNT
} ai_style_t;

typedef struct ai_state_s
{
    pl_behavior_tree_t  combat_tree;
    pl_behavior_tree_t  civilian_tree;
    pl_behavior_style_t styles[AI_STYLE_COUNT];
    int                 node_charge;
    int                 node_retreat;
    int                 node_cover;
} ai_state_t;

/* Builds the trees and styles.  Call once at startup. */
void ai_init(game_t *game);

/* Gives a person a brain and a personality.  False when the pool is full
 * (the person then just stands there). */
bool ai_attach(game_t *game, entity_t *person, ai_style_t style);

/* Perception and behavior for every AI person. */
void ai_update_all(game_t *game, float delta_seconds);

/* Events from combat.c and world.c. */
void ai_notify_damage(game_t *game, entity_t *victim, entity_handle_t attacker, Vector3 from);
void ai_notify_noise(game_t *game, entity_t *listener, Vector3 position, entity_handle_t source);
void ai_notify_death(game_t *game, const entity_t *victim, entity_handle_t attacker);
void ai_notify_grenade(game_t *game, const entity_t *grenade);

/* Makes a combatant go after the player right away (missions, alarms). */
void ai_engage_player(game_t *game, entity_t *person, float reaction_seconds);

/* Name of the behavior the person is running (debug overlay). */
const char *ai_debug_state(const game_t *game, const entity_t *person);

/* Puts a person on a sidewalk loop around a block. */
void ai_start_walk(entity_t *person, int block_x, int block_z, int corner);

/* Sidewalk corner position for walkers. */
Vector3 ai_walk_corner(int block_x, int block_z, int corner);

#endif /* AI_H */
