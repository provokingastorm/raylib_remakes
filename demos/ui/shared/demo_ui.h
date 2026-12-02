#ifndef DEMO_UI_H
#define DEMO_UI_H

#include "raylib.h"

typedef struct ui_viewport
{
    Camera2D camera;
    Rectangle screen_bounds;
} ui_viewport;

typedef struct ui_panel_style
{
    Color fill_color;
    Color outline_color;
    Color shadow_color;
    Vector2 shadow_offset;
    float roundness;
    int corner_segments;
    float outline_thickness;
} ui_panel_style;

/* Use positive design dimensions. GetScreenWidth/Height supply window dimensions.
   round_offset aligns the origin to whole pixels for matching scissor bounds. */
ui_viewport ui_make_viewport(int design_width, int design_height, int window_width,
                             int window_height, bool round_offset);

/* The frame draws the body, outline and optional shadow; draw title chrome afterward.
   Roundness follows raylib's normalized convention (0 = square, 1 = fully rounded). */
void ui_draw_panel(Rectangle bounds, const ui_panel_style *style);

/* Fractions are clamped to [0, 1]. Nonpositive interiors draw nothing.
   Use zero segment stride for a solid fill, or stride >= segment_width > 0
   for a segmented fill. The final segment can be partial. */
void ui_draw_progress_fill(Rectangle bounds, int inset, float fraction,
                           int segment_stride, int segment_width, Color fill_color);

#endif
