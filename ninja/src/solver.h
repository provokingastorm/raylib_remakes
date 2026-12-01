/*
 * solver.h
 * ----------------------------------------------------------------------------
 * Stage solver and input bot (developer tool).
 *
 * solver_solve_stage searches for a sequence of controller inputs that
 * lights every lantern of the loaded stage and then reaches the moon gate,
 * using the very same movement_step the player gets.  It is a weighted A*
 * over "macro actions": one of a few stick / jump / rope combinations held
 * for SOLVER_FRAMES_PER_ACTION fixed steps.  A search state is a snapshot
 * of the movement fields plus the set of lanterns lit; states are
 * deduplicated on a quantized version of that snapshot.
 *
 * The search sees only static geometry: spikes kill, but guards, blades
 * and arrows are ignored and crumbling tiles never fall.  So a solution
 * proves the layout is completable, and `--verify` then replays it in the
 * full simulation to report whether the moving hazards got in the way.
 * With `include_charms` every jade charm must be collected as well, which
 * proves the optional pickups are reachable too.
 *
 * A found solution can drive the courier as a bot (solver_bot_t), which
 * the --capture script uses to film stages being played.
 * ----------------------------------------------------------------------------
 */

#ifndef SOLVER_H
#define SOLVER_H

#include <stdbool.h>

#include "entity.h"
#include "movement.h"

#define SOLVER_FRAMES_PER_ACTION   6
#define SOLVER_MAX_ACTIONS         4096

typedef struct solver_bot_s
{
    bool          active;
    int           action_count;
    int           frame;            /* steps of input already handed out    */
    unsigned char actions[SOLVER_MAX_ACTIONS];
} solver_bot_t;

typedef struct solver_result_s
{
    bool      solved;
    int       segments_done;        /* goals collected (+1 for the gate)    */
    int       segment_total;
    int       action_count;
    long long nodes;                /* states generated                     */
    float     seconds;              /* length of the solution               */
    char      failure[160];
} solver_result_t;

/* Solves the stage currently loaded in `game` (call right after
 * level_load_stage).  On success the actions are written into `bot`
 * (which is left inactive). */
bool solver_solve_stage(game_t *game, solver_bot_t *bot, solver_result_t *result,
                        bool include_charms);

/* Fills held buttons / stick from the active bot and advances it one step.
 * Returns false (and leaves `input` alone) when no bot is active. */
bool solver_bot_input(game_t *game, move_input_t *input);

#endif /* SOLVER_H */
