/*
 * screens.h
 * ----------------------------------------------------------------------------
 * Every screen that is not the race itself: the title (with the riding
 * guide), the championship and time trial pickers, the pause menu, the
 * results card, the championship standings and the trophy ceremony.
 *
 * Each screen has an update (input, called once per fixed step) and a draw
 * (called once per rendered frame into the canvas).
 * ----------------------------------------------------------------------------
 */

#ifndef SCREENS_H
#define SCREENS_H

#include "entity.h"

void screens_init(game_t *game);

void screens_update_title(game_t *game, float delta_seconds);
void screens_draw_title(const game_t *game);

void screens_update_cup_select(game_t *game, float delta_seconds);
void screens_draw_cup_select(const game_t *game);

void screens_update_track_select(game_t *game, float delta_seconds);
void screens_draw_track_select(const game_t *game);

void screens_update_pause(game_t *game);
void screens_draw_pause(const game_t *game);

void screens_update_results(game_t *game, float delta_seconds);
void screens_draw_results(const game_t *game);

void screens_update_standings(game_t *game, float delta_seconds);
void screens_draw_standings(const game_t *game);

void screens_update_trophy(game_t *game, float delta_seconds);
void screens_draw_trophy(const game_t *game);

#endif /* SCREENS_H */
