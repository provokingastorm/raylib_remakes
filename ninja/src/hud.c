/*
 * hud.c
 * ----------------------------------------------------------------------------
 * Heads up display (see hud.h).
 * ----------------------------------------------------------------------------
 */

#include "hud.h"

#include <math.h>
#include <stdio.h>

#include "petelib_text.h"

#include "background.h"
#include "game.h"
#include "stages.h"

static const Color HUD_INK =
{
    10, 8, 20, 255
}
;
static const Color HUD_PAPER =
{
    238, 230, 212, 255
}
;
static const Color HUD_MUTED =
{
    150, 146, 170, 255
}
;

static Color with_alpha(const Color color, const float alpha)
{
    Color result = color;
    const float clamped = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
    result.a = (unsigned char)((float)color.a * clamped);
    return result;
}

void hud_format_time(const float seconds, char *const buffer, const int buffer_size)
{
    const float clamped = seconds < 0.0f ? 0.0f : (seconds > 5999.0f ? 5999.0f : seconds);
    const int whole = (int)clamped;
    const int hundredths = (int)((clamped - (float)whole) * 100.0f);
    if (whole >= 60)
    {
        snprintf(buffer, (size_t)buffer_size, "%d:%02d.%02d", whole / 60, whole % 60, hundredths);
    }
    else
    {
        snprintf(buffer, (size_t)buffer_size, "%d.%02d", whole, hundredths);
    }
}

void hud_draw_lantern_icon(const Vector2 center, const float scale, const bool lit)
{
    const Color paper = lit ? (Color)
    {
        255, 178, 90, 255
    }
    : (Color)
    {
        90, 82, 96, 255
    }
    ;
    if (lit)
    {
        DrawCircleV(center, 11.0f * scale, (Color)
        {
            255, 150, 60, 50
        }
        );
    }
    DrawEllipse((int)center.x, (int)center.y, 6.0f * scale, 8.0f * scale, paper);
    DrawRectangleRec((Rectangle)
    {
        center.x - 4.0f * scale, center.y - 10.0f * scale, 8.0f * scale,
                                  2.5f * scale
                                  }
                                  ,
                     HUD_INK);
    DrawRectangleRec(
        (Rectangle)
        {
            center.x - 4.0f * scale, center.y + 7.5f * scale, 8.0f * scale, 2.5f * scale
        }
        ,
        HUD_INK);
    if (lit)
    {
        DrawEllipse((int)center.x, (int)center.y, 3.0f * scale, 5.0f * scale,
                    (Color)
                    {
                        255, 236, 170, 255
                    }
                    );
    }
}

void hud_draw_charm_icon(const Vector2 center, const float scale, const bool taken)
{
    const Color jade = taken ? (Color)
    {
        92, 204, 150, 255
    }
    : (Color)
    {
        60, 70, 80, 255
    }
    ;
    DrawCircleV(center, 7.0f * scale, jade);
    DrawRectangleRec(
        (Rectangle)
        {
            center.x - 2.0f * scale, center.y - 2.0f * scale, 4.0f * scale, 4.0f * scale
        }
        ,
        HUD_INK);
}

void hud_draw_seal(const Vector2 center, const float radius, const bool earned)
{
    if (earned)
    {
        DrawCircleV(center, radius, (Color)
        {
            196, 40, 50, 255
        }
        );
        DrawRing(center, radius * 0.72f, radius * 0.82f, 0.0f, 360.0f, 32,
                 (Color)
                 {
                     255, 220, 200, 255
                 }
                 );
        DrawCircleV((Vector2)
        {
            center.x + radius * 0.18f, center.y - radius * 0.1f
        }
        ,
                    radius * 0.42f, (Color)
                    {
                        255, 220, 200, 255
                    }
                    );
        DrawCircleV((Vector2)
        {
            center.x + radius * 0.34f, center.y - radius * 0.2f
        }
        ,
                    radius * 0.38f, (Color)
                    {
                        196, 40, 50, 255
                    }
                    );
    }
    else
    {
        DrawRing(center, radius * 0.86f, radius, 0.0f, 360.0f, 32, (Color)
        {
            120, 110, 130, 160
        }
        );
    }
}

static void draw_band(const game_t *const game)
{
    const level_state_t *const level = &game->level;
    const theme_t *const theme = background_theme(level->district);
    const stage_def_t *const stage = stages_get(level->stage_index);

    DrawRectangleGradientV(0, 0, VIRTUAL_WIDTH, HUD_HEIGHT, (Color)
    {
        18, 14, 30, 255
    }
    , HUD_INK);
    DrawRectangle(0, HUD_HEIGHT - 2, VIRTUAL_WIDTH, 2, with_alpha(theme->accent, 0.7f));

    /* Stage code and name. */
    char code[16];
    stages_code(level->stage_index, code, (int)sizeof(code));
    pl_draw_text_shadowed(code, 18, 14, 20, theme->accent, 2, BLACK);
    pl_draw_text_shadowed(stage->name, 18 + MeasureText(code, 20) + 14, 14, 20, HUD_PAPER, 2,
                          BLACK);

    /* Lanterns. */
    const float spacing = 26.0f;
    const float first =
        (float)VIRTUAL_WIDTH * 0.5f - spacing * (float)(level->lantern_total - 1) * 0.5f;
    for (int index = 0; index < level->lantern_total; ++index)
    {
        hud_draw_lantern_icon((Vector2)
        {
            first + spacing * (float)index, 24.0f
        }
        , 1.2f,
                              index < level->lanterns_lit);
    }
    if (level->gate_open && level->lantern_total > 0)
    {
        const float pulse = 0.6f + 0.4f * sinf(game->time * 5.0f);
        pl_draw_text_centered("TO THE GATE", VIRTUAL_WIDTH / 2,
                              32 + (level->lantern_total > 0 ? 6 : 0), 10,
                              with_alpha((Color)
                              {
                                  210, 228, 255, 255
                              }
                              , pulse), 1, BLACK);
    }

    /* Clock, par, charms, falls (right aligned, right to left). */
    char clock[32];
    const float shown = level->cleared ? level->clear_time : level->attempt_time;
    hud_format_time(shown, clock, (int)sizeof(clock));
    const bool under_par = shown <= stage->par_seconds;
    pl_draw_text_right_aligned(clock, VIRTUAL_WIDTH - 18, 10, 30,
                               under_par ? HUD_PAPER : (Color)
                               {
                                   255, 150, 130, 255
                               }
                               , 2, BLACK);

    char par[32];
    char par_time[16];
    hud_format_time(stage->par_seconds, par_time, (int)sizeof(par_time));
    snprintf(par, sizeof(par), "PAR %s", par_time);
    const int clock_width = MeasureText(clock, 30);
    int cursor = VIRTUAL_WIDTH - 18 - clock_width - 18;
    pl_draw_text_right_aligned(par, cursor, 18, 10, HUD_MUTED, 1, BLACK);
    cursor -= MeasureText(par, 10) + 24;

    char falls[24];
    snprintf(falls, sizeof(falls), "FALLS %d", level->deaths);
    pl_draw_text_right_aligned(falls, cursor, 16, 20, HUD_MUTED, 2, BLACK);
    cursor -= MeasureText(falls, 20) + 24;

    for (int index = level->charm_total - 1; index >= 0; --index)
    {
        hud_draw_charm_icon((Vector2)
        {
            (float)cursor - 8.0f, 25.0f
        }
        , 1.1f,
                            index < level->charms_taken);
        cursor -= 22;
    }
}

static void draw_hint(const game_t *const game)
{
    const level_state_t *const level = &game->level;
    const stage_def_t *const stage = stages_get(level->stage_index);
    if (level->hint_timer <= 0.0f || stage->hint == NULL || stage->hint[0] == '\0')
    {
        return;
    }
    const float alpha =
        fminf(1.0f, level->hint_timer) * fminf(1.0f, (6.0f - level->hint_timer) * 3.0f);
    const int width = MeasureText(stage->hint, 20) + 40;
    const int x = VIRTUAL_WIDTH / 2 - width / 2;
    const int y = VIRTUAL_HEIGHT - 64;
    DrawRectangleRounded((Rectangle)
    {
        (float)x, (float)y, (float)width, 36.0f
    }
    , 0.4f, 8,
                         with_alpha(HUD_INK, 0.75f * alpha));
    pl_draw_text_centered(stage->hint, VIRTUAL_WIDTH / 2, y + 8, 20, with_alpha(HUD_PAPER, alpha),
                          2, with_alpha(BLACK, alpha));
}

void hud_draw(const game_t *const game)
{
    draw_band(game);
    draw_hint(game);
}
