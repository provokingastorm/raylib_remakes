/*
 * render.h
 * ----------------------------------------------------------------------------
 * World renderer.  Everything is drawn procedurally from primitives; there
 * are no image files.
 *
 * Layers, back to front
 *   sky (background.c), moon gate, rope rings and blade tracks, watchmen's
 *   sight cones, tiles (static ones cached in a render texture, crumbling
 *   tiles / drums / trap eyes drawn live), lanterns and charms, watchmen,
 *   blades, projectiles, the rope, the courier, particles, then an additive
 *   glow pass for lantern light.
 *
 * The game draws into a VIRTUAL_WIDTH x VIRTUAL_HEIGHT canvas, which
 * render_present scales into the window with letterboxing.
 * ----------------------------------------------------------------------------
 */

#ifndef RENDER_H
#define RENDER_H

#include <stdbool.h>

#include "entity.h"

typedef struct render_state_s
{
    bool            ready;
    RenderTexture2D canvas;         /* VIRTUAL_WIDTH x VIRTUAL_HEIGHT        */
    RenderTexture2D tile_cache;     /* WORLD_WIDTH x WORLD_HEIGHT            */
} render_state_t;

void render_init(game_t *game);
void render_shutdown(game_t *game);

/* Draws the stage (sky, tiles, objects, effects) below the HUD band. */
void render_world(game_t *game);

/* Draws the courier figure for an entity at its position (also used by the
 * title screen with a made up entity). */
void render_draw_courier(const game_t *game, const entity_t *player);

/* Scales the canvas into the window. */
void render_present(const game_t *game);

#endif /* RENDER_H */
