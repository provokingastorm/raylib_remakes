/*
 * screens.h
 * ----------------------------------------------------------------------------
 * Every screen that is not the gameplay itself: title, character select,
 * pause overlay, stage clear tally, continue countdown and victory.  Each
 * screen has an update (input handling, transitions) and a draw.
 * ----------------------------------------------------------------------------
 */

#ifndef SCREENS_H
#define SCREENS_H

#include "entity.h"

void screens_update_title(game_t *game, float delta_seconds);
void screens_draw_title(game_t *game);

void screens_update_select(game_t *game, float delta_seconds);
void screens_draw_select(game_t *game);

/* Pause menu: resume or quit to title.  Only joined players can drive it. */
void screens_update_pause(game_t *game);
void screens_draw_pause(game_t *game);

void screens_update_stage_clear(game_t *game, float delta_seconds);
void screens_draw_stage_clear(game_t *game);

void screens_update_game_over(game_t *game, float delta_seconds);
void screens_draw_game_over(game_t *game);

void screens_update_victory(game_t *game, float delta_seconds);
void screens_draw_victory(game_t *game);

#endif /* SCREENS_H */
