#include "demo_ui.h"

#include <math.h>

#define UI_CENTER_FACTOR 0.5f

ui_viewport ui_make_viewport(int design_width, int design_height, int window_width,
                             int window_height, bool round_offset)
{
    float scale = fminf((float)window_width / design_width,
                        (float)window_height / design_height);
    float scaled_width = design_width * scale;
    float scaled_height = design_height * scale;
    float offset_x = (window_width - scaled_width) * UI_CENTER_FACTOR;
    float offset_y = (window_height - scaled_height) * UI_CENTER_FACTOR;

    if (round_offset)
    {
        offset_x = floorf(offset_x);
        offset_y = floorf(offset_y);
    }

    return (ui_viewport){
        .camera = {.offset = {offset_x, offset_y}, .zoom = scale},
        .screen_bounds = {offset_x, offset_y, scaled_width, scaled_height}
    };
}

void ui_draw_panel(Rectangle bounds, const ui_panel_style *style)
{
    if (style->shadow_color.a != 0)
    {
        Rectangle shadow_bounds = bounds;
        shadow_bounds.x += style->shadow_offset.x;
        shadow_bounds.y += style->shadow_offset.y;
        DrawRectangleRounded(shadow_bounds, style->roundness,
                             style->corner_segments, style->shadow_color);
    }

    DrawRectangleRounded(bounds, style->roundness, style->corner_segments,
                         style->fill_color);

    if (style->outline_thickness > 0.0f)
    {
        DrawRectangleLinesEx(bounds, style->outline_thickness,
                             style->outline_color);
    }
}

void ui_draw_progress_fill(Rectangle bounds, int inset, float fraction,
                           int segment_stride, int segment_width, Color fill_color)
{
    if (inset < 0 || !(fraction > 0.0f))
    {
        return;
    }

    int fill_x = (int)(bounds.x + inset);
    int fill_y = (int)(bounds.y + inset);
    int fill_height = (int)(bounds.height - inset - inset);
    int filled_width = (int)((bounds.width - inset - inset) * fminf(fraction, 1.0f));
    if (filled_width <= 0 || fill_height <= 0)
    {
        return;
    }

    if (segment_stride == 0)
    {
        DrawRectangle(fill_x, fill_y, filled_width, fill_height, fill_color);
        return;
    }

    if (segment_width <= 0 || segment_width > segment_stride)
    {
        return;
    }

    for (int segment_x = 0; segment_x < filled_width; )
    {
        int remaining_width = filled_width - segment_x;
        int clipped_width = remaining_width < segment_width ? remaining_width : segment_width;
        DrawRectangle(fill_x + segment_x, fill_y, clipped_width, fill_height, fill_color);
        if (remaining_width <= segment_stride)
        {
            break;
        }
        segment_x += segment_stride;
    }
}
