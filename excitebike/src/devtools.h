/*
 * devtools.h
 * ----------------------------------------------------------------------------
 * Developer tools that are not part of the game proper.
 *
 *   roostertail --verify
 *       Headless (no window, no audio).  For every track:
 *         - lint: text format, start straight, climbable faces, bales
 *         - jump table: where each lip lands at five approach speeds and
 *           how the landing rates (perfect aim), so gaps can be tuned
 *         - solo run: the AI autopilot rides a time trial; any crash fails
 *         - full race: autopilot player against the five rivals
 *       Exit code 0 only when every track lints clean and every solo run
 *       finishes without a crash.
 *
 *   roostertail --verify-track N
 *       Same, for track N (1-based) only.
 *
 *   roostertail --verify-custom N
 *       Same, for the track editor's slot N (roostertail_track_N.txt).
 *
 *   roostertail --capture <folder>
 *       Runs a scripted, deterministic session with a fixed 1/60 s step per
 *       frame: menus, races at all three venues ridden by the autopilot,
 *       pause, debug overlay, results, standings, the trophy, then the
 *       track editor (slots, jump preview, problems, painting, a piece,
 *       the autopilot check and a test ride back to the editor).  Saves PNG
 *       screenshots of the canvas into <folder>, prints a one line state
 *       summary per shot, then exits.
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
    int             verify_track;   /* -1 = all                              */
    int             verify_custom;  /* editor slot (0 based), -1 = none      */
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
