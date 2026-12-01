/*
 * devtools.h
 * ----------------------------------------------------------------------------
 * Developer tools that are not part of the game proper.
 *
 *   moonstep --verify
 *       Headless (no window, no audio).  Runs the solver on every stage and
 *       prints whether a route exists that lights every lantern and reaches
 *       the gate, then replays that route in the full simulation (guards,
 *       arrows, blades, crumbling tiles active) and reports how it went.
 *       Exit code 0 only when every stage has a route.
 *
 *   moonstep --verify-stage N
 *       Same, for stage N (1-based) only.
 *
 *   moonstep --capture <folder>
 *       Runs a scripted, deterministic session with a fixed 1/60 s step per
 *       frame: title, stage select, several stages played by the solver's
 *       bot (invincible), pause, debug overlay, clear card and ending.
 *       Saves PNG screenshots of the canvas into <folder>, prints a one
 *       line state summary per shot, then exits.
 * ----------------------------------------------------------------------------
 */

#ifndef DEVTOOLS_H
#define DEVTOOLS_H

#include <stdbool.h>

#include "entity.h"

typedef enum devtools_mode_e
{
    DEVTOOLS_MODE_NONE = 0,
    DEVTOOLS_MODE_VERIFY,
    DEVTOOLS_MODE_CAPTURE
} devtools_mode_t;

typedef struct capture_state_s
{
    devtools_mode_t mode;
    int             verify_stage;   /* -1 = all                              */
    char            folder[260];
    int             frame;
    int             next_event;
} capture_state_t;

/* Reads command line flags. */
devtools_mode_t devtools_parse_args(int argc, char **argv, capture_state_t *capture);

/* --verify: returns the process exit code. */
int devtools_run_verify(game_t *game, const capture_state_t *capture);

/* --capture: call once after game_init. */
void devtools_begin_capture(game_t *game);

/* Advances the capture script after a frame was drawn.  Returns false once
 * the script is finished and the program should exit. */
bool devtools_capture_after_frame(game_t *game, capture_state_t *capture);

#endif /* DEVTOOLS_H */
