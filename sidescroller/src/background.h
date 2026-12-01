/*
 * background.h
 * ----------------------------------------------------------------------------
 * Procedural stage backdrops.  Each theme is a stack of parallax layers
 * built from a deterministic hash, so the same stage always looks the same
 * without any image files:
 *
 *   sky gradient -> far skyline -> mid buildings / set dressing -> floor
 *   ... entities ...
 *   foreground posts (scroll faster than the floor)
 * ----------------------------------------------------------------------------
 */

#ifndef BACKGROUND_H
#define BACKGROUND_H

#include "level.h"

void background_draw(stage_theme_t theme, float camera_x, float time);
void background_draw_foreground(stage_theme_t theme, float camera_x,
                                float time);

#endif /* BACKGROUND_H */
