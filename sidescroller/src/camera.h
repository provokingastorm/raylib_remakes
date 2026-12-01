/*
 * camera.h
 * ----------------------------------------------------------------------------
 * Side scrolling camera.  Classic belt scroller rules:
 *   - follows the average x of the living players,
 *   - never scrolls backwards,
 *   - cannot pass `limit_x` (the next wave's lock point, set by level.c),
 *   - adds a decaying screen shake for heavy hits.
 * ----------------------------------------------------------------------------
 */

#ifndef CAMERA_H
#define CAMERA_H

#include <stdbool.h>

#include "entity.h"

typedef struct camera_state_s
{
    float   x;               /* left edge of the view in stage space          */
    float   limit_x;         /* farthest x the camera may reach right now     */
    bool    locked;          /* a wave is holding the camera in place         */
    float   shake_time;
    float   shake_strength;
    Vector2 shake_offset;    /* applied when drawing the world                */
} camera_state_t;

void camera_reset(game_t *game, float x);
void camera_update(game_t *game, float delta_seconds);

/* Starts (or strengthens) a screen shake. */
void camera_shake(game_t *game, float strength);

/* Left / right edges of what is visible, in stage space. */
float camera_left(const game_t *game);
float camera_right(const game_t *game);

#endif /* CAMERA_H */
