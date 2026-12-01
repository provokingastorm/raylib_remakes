/*
 * devtools.h
 * ----------------------------------------------------------------------------
 * Developer tools that are not part of the game proper.
 *
 *   sidescroller --capture <folder>
 *
 * runs a scripted, deterministic session (title, character select, bots
 * fighting through every stage and a boss) with a fixed 1/60 s step per
 * frame, saves PNG screenshots of the virtual canvas into <folder> and
 * prints a one line state summary per shot, then exits.  Handy for checking
 * that a change still renders and plays without sitting at the keyboard.
 * ----------------------------------------------------------------------------
 */

#ifndef DEVTOOLS_H
#define DEVTOOLS_H

#include <stdbool.h>

#include "entity.h"

typedef struct capture_state_s
{
    bool enabled;
    char folder[260];
    int  frame;
    int  next_event;
} capture_state_t;

/* Reads command line flags.  Returns true when capture mode was asked for. */
bool devtools_parse_args(int argc, char **argv, capture_state_t *capture);

/* Advances the capture script after a frame was drawn.  Returns false once
 * the script is finished and the program should exit. */
bool devtools_capture_after_frame(game_t *game, capture_state_t *capture);

#endif /* DEVTOOLS_H */
