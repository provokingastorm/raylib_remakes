/*
 * hud.h
 * ----------------------------------------------------------------------------
 * Heads up display over the race: position and laps on the left, the lap
 * map in the middle (every rider as a dot along one lap), the clock, and
 * the engine heat gauge and speed on the right.  Also the start lights,
 * the "blocked" lane arrow and the debug overlay.
 * ----------------------------------------------------------------------------
 */

#ifndef HUD_H
#define HUD_H

#include "entity.h"

void hud_draw(const game_t *game);

/* "1:02.45" style time. */
void hud_format_time(float seconds, char *buffer, int buffer_size);

/* A rounded panel with a thin edge (also used by the menus). */
void hud_draw_panel(Rectangle bounds, Color fill, Color edge);

#endif /* HUD_H */
