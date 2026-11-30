/*
 * petelib.h
 * ----------------------------------------------------------------------------
 * Small C99 utility library shared by the raylib remakes.  It sits on top of
 * raylib and below the games: math, randomness and text drawing helpers that
 * are not tied to any one game.
 *
 * Conventions (same as the games)
 *   - Every public identifier is snake_case with a `pl_` prefix.
 *   - Tiny value types (Vector2, Color, int, float) are passed by value.
 *   - No game specific constants: anything tunable is a parameter.
 * ----------------------------------------------------------------------------
 */

#ifndef PETELIB_H
#define PETELIB_H

#include <stdbool.h>

#include "raylib.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ========================================================================== */
/* Random                                                                     */
/* ========================================================================== */

/* Returns a random float in [min_value, max_value] using raylib's RNG. */
float pl_random_float_range(float min_value, float max_value);

/* Returns true with the given probability (0.0 .. 1.0). */
bool pl_random_chance(float probability);

/* ========================================================================== */
/* Math                                                                       */
/* ========================================================================== */

/* Unit vector pointing in the direction of an angle in radians. */
Vector2 pl_vector2_from_angle(float angle_radians);

/* Unit vector rotated 90 degrees clockwise (screen space) from the input. */
Vector2 pl_vector2_perpendicular(Vector2 direction);

/* Returns the normalized vector, or a zero vector when the input is ~zero. */
Vector2 pl_vector2_safe_normalize(Vector2 vector);

/* Reduces a velocity towards zero using a simple linear decay. */
Vector2 pl_decay_velocity(Vector2 velocity, float decay_per_second,
                          float delta_seconds);

/* ========================================================================== */
/* Text                                                                       */
/* ========================================================================== */

/* Draws text with a drop shadow offset by shadow_offset pixels. */
void pl_draw_text_shadowed(const char *text, int x, int y, int font_size,
                           Color color, int shadow_offset, Color shadow_color);

/* Draws shadowed text horizontally centered on center_x. */
void pl_draw_text_centered(const char *text, int center_x, int y,
                           int font_size, Color color, int shadow_offset,
                           Color shadow_color);

/* Draws shadowed text whose right edge sits at right_x. */
void pl_draw_text_right_aligned(const char *text, int right_x, int y,
                                int font_size, Color color, int shadow_offset,
                                Color shadow_color);

#ifdef __cplusplus
}
#endif

#endif /* PETELIB_H */
