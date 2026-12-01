/*
 * rival.h
 * ----------------------------------------------------------------------------
 * Rider AI on a petelib behavior tree.  The same brain rides for the player
 * in --verify and --capture (ENTITY_FLAG_AUTOPILOT, style "pro").
 *
 * The tree picks how to use the throttle and the lean; lane choice runs as
 * a separate steering pass afterwards, because it is a concern that applies
 * whatever the tree is doing.
 *
 *   root (priority)
 *     down          crashed or stalled: hands off
 *     fly           in the air: aim the wheels at the predicted landing
 *     line up       a lip is close: try coast / throttle / turbo in a
 *                   look-ahead simulation of bike_step and ride the best
 *     skim          ruts in this lane: hold a wheelie over them
 *     chase         stimulus "overtaken": turbo after whoever passed
 *     cool          engine past this rider's heat limit: throttle only
 *     cruise        random: "steady" throttle or "push" turbo for a while
 *
 * Styles (petelib) switch behaviors per personality: the rookie and the
 * strategist never chase, the pro never chases either.  The bully's lane
 * steering prefers to sit in front of whoever is right behind.
 * ----------------------------------------------------------------------------
 */

#ifndef RIVAL_H
#define RIVAL_H

#include "bike.h"
#include "entity.h"

/* Speed plans the look ahead compares. */
typedef enum rival_policy_e
{
    RIVAL_POLICY_COAST = 0,
    RIVAL_POLICY_THROTTLE,
    RIVAL_POLICY_TURBO,
    RIVAL_POLICY_COUNT
} rival_policy_t;

/* Builds the shared tree and styles (once). */
void rival_init(void);

/* Gives a rider a brain from the game's pool, set up for its roster style. */
void rival_attach(game_t *game, entity_t *rider);

/* Runs the brain for one step and writes the controls to apply. */
void rival_think(game_t *game, entity_t *rider, float delta_seconds,
                 bike_controls_t *out_controls);

/* Tells a rival it was just passed (posts the "overtaken" stimulus). */
void rival_notify_overtaken(game_t *game, entity_t *rider);

/* Scores one speed plan by simulating bike_step until the next rated landing
 * (higher is better).  Exposed for --verify's reports. */
float rival_score_policy(const track_state_t *track, const entity_t *rider,
                         rival_policy_t policy, landing_t *out_landing);

/* Name of the deepest running behavior (debug overlay). */
const char *rival_debug_state(const game_t *game, const entity_t *rider);

#endif /* RIVAL_H */
