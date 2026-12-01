/*
 * hud.h
 * ----------------------------------------------------------------------------
 * The ink band above the courtyard: stage code and name on the left, one
 * lantern icon per lantern in the middle, the clock against par, charms
 * and falls on the right.  Also draws the teaching hint at the bottom of
 * the screen when a stage opens.
 * ----------------------------------------------------------------------------
 */

#ifndef HUD_H
#define HUD_H

#include "entity.h"

void hud_draw(const game_t *game);

/* "12.34" style clock text. */
void hud_format_time(float seconds, char *buffer, int buffer_size);

/* Small paper lantern icon (HUD, stage select). */
void hud_draw_lantern_icon(Vector2 center, float scale, bool lit);

/* Small jade charm icon. */
void hud_draw_charm_icon(Vector2 center, float scale, bool taken);

/* Round moon seal awarded for beating par. */
void hud_draw_seal(Vector2 center, float radius, bool earned);

#endif /* HUD_H */
