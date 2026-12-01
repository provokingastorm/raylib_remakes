/*
 * dustbowl_graphics.h
 * ----------------------------------------------------------------------------
 * Rendering for Dustbowl Outlaw: world, characters, effects, HUD and the
 * title / game over screens.  Everything is drawn from raylib primitives.
 * ----------------------------------------------------------------------------
 */

#ifndef DUSTBOWL_GRAPHICS_H
#define DUSTBOWL_GRAPHICS_H

#include "dustbowl_outlaw.h"

/* Draws one complete frame.  Call between BeginDrawing and EndDrawing. */
void draw_game(const game_t *game);

#endif /* DUSTBOWL_GRAPHICS_H */
