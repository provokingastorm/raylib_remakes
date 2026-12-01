/*
 * screens.h
 * ----------------------------------------------------------------------------
 * Every screen that is not the stage itself: the title (with a controls
 * panel), the stage select grid, the pause menu, the clear card shown when
 * the courier steps through the gate, and the ending.
 *
 * Each screen has an update (reads input, changes flow) and a draw (only
 * draws).  Draw functions run inside the canvas render texture.
 * ----------------------------------------------------------------------------
 */

#ifndef SCREENS_H
#define SCREENS_H

#include "entity.h"

void screens_init(game_t *game);

void screens_update_title(game_t *game, float delta_seconds);
void screens_draw_title(game_t *game);

void screens_update_select(game_t *game, float delta_seconds);
void screens_draw_select(game_t *game);

void screens_update_pause(game_t *game);
void screens_draw_pause(const game_t *game);

void screens_update_clear(game_t *game, float delta_seconds);
void screens_draw_clear(const game_t *game);

void screens_update_ending(game_t *game, float delta_seconds);
void screens_draw_ending(game_t *game);

#endif /* SCREENS_H */
