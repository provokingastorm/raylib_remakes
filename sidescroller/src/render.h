/*
 * render.h
 * ----------------------------------------------------------------------------
 * World renderer.  Draws one gameplay frame into the virtual canvas:
 *
 *   background (parallax, floor)
 *   shadows for everything that has one
 *   every entity, depth sorted by floor y (back to front)
 *   foreground layer
 *   debug overlay (F1)
 *
 * and scales the finished canvas into the window with letterboxing.
 * ----------------------------------------------------------------------------
 */

#ifndef RENDER_H
#define RENDER_H

#include "entity.h"

/* Draws the stage, shadows and depth sorted entities (no HUD). */
void render_world(game_t *game);

/* Converts a stage position to canvas pixels (includes camera shake). */
Vector2 render_world_to_screen(const game_t *game, float x, float y, float z);

/* Blits the virtual canvas to the window, scaled with letterboxing. */
void render_present(const game_t *game);

#endif /* RENDER_H */
