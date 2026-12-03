/*
 * render.h
 * ----------------------------------------------------------------------------
 * Drawing: the arena of shapes on the left and, on the right, a live view of
 * the selected agent's behavior tree (active path, style switches,
 * cooldowns, tags and stimuli).
 * ----------------------------------------------------------------------------
 */

#ifndef BEHAVIOR_SHAPES_RENDER_H
#define BEHAVIOR_SHAPES_RENDER_H

#include "game.h"

void render_frame(game_t *game);

#endif /* BEHAVIOR_SHAPES_RENDER_H */
