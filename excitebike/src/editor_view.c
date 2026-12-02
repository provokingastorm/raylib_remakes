/*
 * editor_view.c
 * ----------------------------------------------------------------------------
 * Drawing for the track editor and its slot list (see editor.h for the
 * layout).  Reads editor and game state only; every change goes through
 * editor.c.
 * ----------------------------------------------------------------------------
 */

#include "editor.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "petelib_text.h"

#include "background.h"
#include "game.h"
#include "hud.h"
#include "render.h"
#include "tracks.h"

static const Color ED_INK =
{
    14, 12, 20, 255
}
;
static const Color ED_PAPER =
{
    244, 238, 226, 255
}
;
static const Color ED_MUTED =
{
    160, 156, 170, 255
}
;
static const Color ED_DIM =
{
    104, 100, 118, 255
}
;
static const Color ED_GOLD =
{
    255, 210, 90, 255
}
;
static const Color ED_ORANGE =
{
    245, 130, 50, 255
}
;
static const Color ED_PANEL =
{
    16, 14, 24, 255
}
;
static const Color ED_STRIP =
{
    24, 22, 34, 255
}
;
static const Color ED_EDGE =
{
    96, 90, 110, 255
}
;
static const Color ED_SELECT =
{
    90, 200, 255, 255
}
;
static const Color ED_BAD =
{
    255, 86, 76, 255
}
;
static const Color ED_WARN =
{
    255, 176, 64, 255
}
;
static const Color ED_GOOD =
{
    120, 232, 140, 255
}
;
static const Color ED_STRAW =
{
    226, 194, 104, 255
}
;

static const Color JUMP_PERFECT =
{
    120, 255, 140, 255
}
;
static const Color JUMP_CLEAN =
{
    130, 200, 255, 255
}
;
static const Color JUMP_ROUGH =
{
    255, 180, 70, 255
}
;
static const Color JUMP_CRASH =
{
    255, 80, 70, 255
}
;
static const Color JUMP_HOP =
{
    200, 200, 214, 255
}
;

static const char *const lane_labels[LANE_COUNT] =
{
    "FAR", "MID", "NEAR"
}
;

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

static Color surface_color(const venue_def_t *const venue, const int surface)
{
    switch (surface)
    {
    case SURFACE_MUD:
        return venue->mud;
    case SURFACE_ROUGH:
        return venue->rocks;
    case SURFACE_WATER:
        return venue->water;
    case SURFACE_BALE:
        return ED_STRAW;
    default:
        return render_shade(venue->soil_top, 0.45f);
    }
}

static Color jump_color(const bike_jump_t *const jump)
{
    if (jump->crashed)
    {
        return JUMP_CRASH;
    }
    if (!jump->landed)
    {
        return ED_DIM;
    }
    switch (jump->landing)
    {
    case LANDING_PERFECT:
        return JUMP_PERFECT;
    case LANDING_CLEAN:
        return JUMP_CLEAN;
    case LANDING_ROUGH:
        return JUMP_ROUGH;
    default:
        return JUMP_HOP;
    }
}

static const char *jump_word(const bike_jump_t *const jump)
{
    if (jump->crashed)
    {
        return jump->crash_cause == CRASH_CASED ? "CASED" : "CRASH";
    }
    if (!jump->landed)
    {
        return "STILL FLYING";
    }
    switch (jump->landing)
    {
    case LANDING_PERFECT:
        return "PERFECT";
    case LANDING_CLEAN:
        return "CLEAN";
    case LANDING_ROUGH:
        return "ROUGH";
    default:
        return "HOP";
    }
}

static int visible_first_cell(const editor_state_t *const editor)
{
    return (int)floorf(editor->view_x / CELL_WIDTH) - 1;
}

static int visible_cell_count(void)
{
    return (int)((float)VIRTUAL_WIDTH / CELL_WIDTH) + 3;
}

static float profile_y(const float units)
{
    return (float)EDITOR_PROFILE_BASE - units * (float)EDITOR_PROFILE_UNIT;
}

/* Height of a cell boundary in units (wrapped). */
static float boundary_units(const game_t *const game, const int boundary)
{
    const track_state_t *const track = &game->track;
    const int wrapped = ((boundary % track->cell_count) + track->cell_count) % track->cell_count;
    return track->heights[wrapped] / HEIGHT_UNIT;
}

static int total_problems(const editor_state_t *const editor)
{
    return editor->problem_count + (editor->jumps_current ? editor->bad_jumps : 0);
}

/* A quad lying on the ground over [x0, x1] between two depths. */
static void ground_quad(const game_t *const game, const float x0, const float x1, const float z0,
                        const float z1, const Color color)
{
    const float h0 = track_height_at(&game->track, x0);
    const float h1 = track_height_at(&game->track, x1);
    render_fill_quad(render_project(game, x0, z0, h0), render_project(game, x1, z0, h1),
                     render_project(game, x1, z1, h1), render_project(game, x0, z1, h0), color);
}

static void ground_outline(const game_t *const game, const float x0, const float x1, const float z0,
                           const float z1, const float thick, const Color color)
{
    const float h0 = track_height_at(&game->track, x0);
    const float h1 = track_height_at(&game->track, x1);
    const Vector2 a = render_project(game, x0, z0, h0);
    const Vector2 b = render_project(game, x1, z0, h1);
    const Vector2 c = render_project(game, x1, z1, h1);
    const Vector2 d = render_project(game, x0, z1, h0);
    DrawLineEx(a, b, thick, color);
    DrawLineEx(b, c, thick, color);
    DrawLineEx(c, d, thick, color);
    DrawLineEx(d, a, thick, color);
}

static void draw_badge(const char *const text, const int x, const int y, const int size,
                       const Color fill, const Color ink)
{
    const int width = MeasureText(text, size) + 16;
    DrawRectangleRounded((Rectangle)
    {
        (float)x, (float)y, (float)width, (float)size + 8.0f
    }
    , 0.4f,
                         6, fill);
    DrawText(text, x + 8, y + 4, size, ink);
}

static void draw_x(const Vector2 at, const float size, const float thick, const Color color)
{
    DrawLineEx((Vector2)
    {
        at.x - size, at.y - size
    }
    , (Vector2)
    {
        at.x + size, at.y + size
    }
    , thick,
               color);
    DrawLineEx((Vector2)
    {
        at.x - size, at.y + size
    }
    , (Vector2)
    {
        at.x + size, at.y - size
    }
    , thick,
               color);
}

/* ========================================================================== */
/* Preview overlays                                                           */
/* ========================================================================== */

static void draw_cursor_and_selection(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    const int first =
        (int)floorf((game->render.camera_x - TRACK_DEPTH * DEPTH_SHEAR) / CELL_WIDTH) - 1;
    const int last = first + visible_cell_count() + 4;
    for (int cell = first; cell <= last; ++cell)
    {
        if (editor_in_selection(editor, cell))
        {
            const float x0 = (float)cell * CELL_WIDTH;
            ground_quad(game, x0, x0 + CELL_WIDTH, 2.0f, TRACK_DEPTH - 2.0f,
                        render_with_alpha(ED_SELECT, 0.22f));
        }
    }

    const float x0 = (float)editor->cursor * CELL_WIDTH;
    const float x1 = x0 + CELL_WIDTH;
    const float lane_z = track_lane_depth(editor->lane);
    const float pulse = 0.5f + 0.5f * sinf(game->time * 5.0f);
    ground_quad(game, x0, x1, 2.0f, TRACK_DEPTH - 2.0f, render_with_alpha(WHITE, 0.10f));
    ground_quad(game, x0, x1, lane_z - LANE_SPACING * 0.45f, lane_z + LANE_SPACING * 0.45f,
                render_with_alpha(ED_GOLD, 0.25f + 0.15f * pulse));
    ground_outline(game, x0, x1, lane_z - LANE_SPACING * 0.45f, lane_z + LANE_SPACING * 0.45f, 2.0f,
                   ED_GOLD);
}

static void draw_jump_arc(const game_t *const game, const bike_jump_t *const jump,
                          const float offset_x, const float thick, const Color color,
                          const bool label, const float speed)
{
    if (!jump->flew || jump->point_count < 2)
    {
        return;
    }
    const float z = track_lane_depth(1);
    Vector2 previous = render_project(game, jump->points[0].x + offset_x, z, jump->points[0].y);
    for (int index = 1; index < jump->point_count; ++index)
    {
        const Vector2 point =
            render_project(game, jump->points[index].x + offset_x, z, jump->points[index].y);
        DrawLineEx(previous, point, thick, color);
        previous = point;
    }
    if (jump->crashed)
    {
        draw_x(previous, 5.0f, 2.5f, color);
    }
    else
    {
        DrawCircleV(previous, thick + 2.0f, color);
        DrawCircleLinesV(previous, thick + 2.0f, ED_INK);
    }
    if (label)
    {
        char text[32];
        snprintf(text, sizeof(text), "%.0f %s", speed, jump_word(jump));
        pl_draw_text_centered(text, (int)previous.x, (int)previous.y - 26, 14, color, 1, ED_INK);
    }
}

static void draw_lips_and_jumps(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    const track_state_t *const track = &game->track;
    const float camera_x = game->render.camera_x;
    const float lap = floorf(camera_x / track->length);
    for (int repeat = -1; repeat <= 1; ++repeat)
    {
        const float base = (lap + (float)repeat) * track->length;
        for (int index = 0; index < track->lip_count; ++index)
        {
            const track_lip_t *const lip = &track->lips[index];
            const float x = base + lip->x;
            if (x < camera_x - 900.0f || x > camera_x + (float)VIRTUAL_WIDTH + 40.0f)
            {
                continue;
            }
            const Vector2 at = render_project(game, x, 0.0f, lip->height);
            render_fill_triangle((Vector2)
            {
                at.x - 5.0f, at.y - 12.0f
            }
            ,
                                 (Vector2)
                                 {
                                     at.x + 5.0f, at.y - 12.0f
                                 }
                                 ,
                                 (Vector2)
                                 {
                                     at.x, at.y - 3.0f
                                 }
                                 , ED_PAPER);

            const editor_lip_t *const flown = &editor->lips[index];
            if (editor->jump_view == EDITOR_JUMPS_OFF || flown->revision != editor->revision)
            {
                continue;
            }
            if (editor->jump_view == EDITOR_JUMPS_ALL)
            {
                for (int speed = 0; speed < EDITOR_JUMP_SPEEDS; ++speed)
                {
                    draw_jump_arc(game, &flown->jumps[speed], base, 2.0f,
                                  render_with_alpha(jump_color(&flown->jumps[speed]), 0.9f), false,
                                  editor_jump_speeds[speed]);
                }
            }
            else
            {
                const int speed = editor->jump_view == EDITOR_JUMPS_THROTTLE ? 2 : 4;
                draw_jump_arc(game, &flown->jumps[speed], base, 3.0f,
                              jump_color(&flown->jumps[speed]), true, editor_jump_speeds[speed]);
            }
        }
    }
}

static void draw_problem_marker(const game_t *const game, const int cell, const int lane,
                                const Color color, const char *const glyph)
{
    const track_state_t *const track = &game->track;
    const float camera_x = game->render.camera_x;
    const float lap = floorf(camera_x / track->length);
    for (int repeat = -1; repeat <= 1; ++repeat)
    {
        const float x = (lap + (float)repeat) * track->length + ((float)cell + 0.5f) * CELL_WIDTH;
        if (x < camera_x - 100.0f || x > camera_x + (float)VIRTUAL_WIDTH + 40.0f)
        {
            continue;
        }
        const float z = lane >= 0 ? track_lane_depth(lane) : track_lane_depth(1);
        const Vector2 at = render_project(game, x, z, track_height_at(track, x) + 36.0f);
        DrawCircleV(at, 10.0f, color);
        DrawCircleLinesV(at, 10.0f, ED_INK);
        pl_draw_text_centered(glyph, (int)at.x, (int)at.y - 8, 16, ED_INK, 0, ED_INK);
    }
}

static void draw_problems(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    const int listed =
        editor->problem_count < EDITOR_MAX_PROBLEMS ? editor->problem_count : EDITOR_MAX_PROBLEMS;
    for (int index = 0; index < listed; ++index)
    {
        const track_problem_t *const problem = &editor->problems[index];
        draw_problem_marker(game, problem->cell, problem->lane,
                            problem->kind == TRACK_PROBLEM_BUSY_START ? ED_WARN : ED_BAD, "!");
    }
    for (int lip = 0; lip < game->track.lip_count; ++lip)
    {
        if (editor->lips[lip].revision == editor->revision && !editor->lips[lip].any_clean)
        {
            draw_problem_marker(game, (int)(game->track.lips[lip].x / CELL_WIDTH), -1, ED_WARN,
                                "?");
        }
    }
    const editor_check_t *const check = &editor->check;
    if (check->done && check->revision == editor->revision)
    {
        for (int index = 0; index < check->mark_count; ++index)
        {
            const track_state_t *const track = &game->track;
            const float lap = floorf(game->render.camera_x / track->length);
            for (int repeat = -1; repeat <= 1; ++repeat)
            {
                const float x = (lap + (float)repeat) * track->length +
                                ((float)check->marks[index].cell + 0.5f) * CELL_WIDTH;
                const Vector2 at =
                    render_project(game, x, track_lane_depth(check->marks[index].lane),
                                   track_height_at(track, x) + 4.0f);
                draw_x(at, 9.0f, 4.0f, ED_INK);
                draw_x(at, 8.0f, 2.5f, ED_BAD);
            }
        }
    }
}

/* The first few problems, top left of the preview. */
static void draw_problem_list(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    const int total = total_problems(editor);
    if (total == 0)
    {
        return;
    }
    char lines[4][96];
    int count = 0;
    const int listed =
        editor->problem_count < EDITOR_MAX_PROBLEMS ? editor->problem_count : EDITOR_MAX_PROBLEMS;
    for (int index = 0; index < listed && count < 4; ++index)
    {
        track_problem_text(&editor->problems[index], lines[count++], 96);
    }
    for (int lip = 0; lip < game->track.lip_count && count < 4 && editor->jumps_current; ++lip)
    {
        if (!editor->lips[lip].any_clean)
        {
            snprintf(lines[count++], 96, "cell %d: no speed lands this jump cleanly",
                     (int)(game->track.lips[lip].x / CELL_WIDTH));
        }
    }
    const float height = 30.0f + 20.0f * (float)count + (total > count ? 18.0f : 0.0f);
    const int top = editor->jump_view == EDITOR_JUMPS_OFF ? 42 : 74;
    hud_draw_panel((Rectangle)
    {
        10.0f, (float)top, 440.0f, height
    }
    , (Color)
    {
        20, 10, 14, 215
    }
    ,
                   render_with_alpha(ED_BAD, 0.8f));
    char title[48];
    snprintf(title, sizeof(title), "%d PROBLEM%s  (N visits the next)", total,
             total == 1 ? "" : "S");
    pl_draw_text_shadowed(title, 22, top + 8, 16, ED_BAD, 1, ED_INK);
    for (int index = 0; index < count; ++index)
    {
        pl_draw_text_shadowed(lines[index], 22, top + 30 + index * 20, 15, ED_PAPER, 1, ED_INK);
    }
    if (total > count)
    {
        char more[32];
        snprintf(more, sizeof(more), "...and %d more", total - count);
        pl_draw_text_shadowed(more, 22, top + 30 + count * 20, 14, ED_MUTED, 1, ED_INK);
    }
}

static void draw_jump_legend(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    if (editor->jump_view == EDITOR_JUMPS_OFF)
    {
        return;
    }
    const Rectangle area =
    {
        10.0f, 42.0f, 560.0f, 26.0f
    }
    ;
    hud_draw_panel(area, (Color)
    {
        12, 10, 18, 200
    }
    , render_with_alpha(ED_EDGE, 0.7f));
    const char *const mode = editor->jump_view == EDITOR_JUMPS_ALL        ? "JUMPS 300-540"
                             : editor->jump_view == EDITOR_JUMPS_THROTTLE ? "JUMPS AT 430"
                                                                          : "JUMPS AT 540";
    pl_draw_text_shadowed(mode, (int)area.x + 10, (int)area.y + 6, 14, ED_PAPER, 1, ED_INK);
    static const char *const words[] =
    {
        "PERFECT", "CLEAN", "ROUGH", "CRASH"
    }
    ;
    const Color colors[] =
    {
        JUMP_PERFECT, JUMP_CLEAN, JUMP_ROUGH, JUMP_CRASH
    }
    ;
    int x = (int)area.x + 24 + MeasureText(mode, 14);
    for (int index = 0; index < 4; ++index)
    {
        DrawCircle(x + 5, (int)area.y + 13, 5.0f, colors[index]);
        pl_draw_text_shadowed(words[index], x + 14, (int)area.y + 6, 14, colors[index], 1, ED_INK);
        x += MeasureText(words[index], 14) + 30;
    }
    if (!editor->jumps_current)
    {
        pl_draw_text_shadowed("flying...", x, (int)area.y + 6, 14, ED_MUTED, 1, ED_INK);
    }
}

/* ========================================================================== */
/* Top bar                                                                    */
/* ========================================================================== */

static void draw_top_bar(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    const custom_track_t *const track = &editor->track;
    DrawRectangle(0, 0, VIRTUAL_WIDTH, EDITOR_TOP_BAR_HEIGHT, (Color)
    {
        12, 10, 18, 240
    }
    );
    DrawRectangle(0, EDITOR_TOP_BAR_HEIGHT - 1, VIRTUAL_WIDTH, 1, render_with_alpha(ED_EDGE, 0.8f));
    pl_draw_text_shadowed("TRACK EDITOR", 14, 9, 20, ED_ORANGE, 1, ED_INK);
    char text[96];
    snprintf(text, sizeof(text), "SLOT %d", editor->slot + 1);
    pl_draw_text_shadowed(text, 186, 12, 16, ED_MUTED, 1, ED_INK);

    /* Name (click or F2 to rename). */
    const Rectangle name_rect = EDITOR_NAME_RECT;
    const bool name_hover = CheckCollisionPointRec(editor->mouse, name_rect);
    if (editor->renaming)
    {
        DrawRectangleRounded(name_rect, 0.3f, 6, (Color)
        {
            40, 36, 56, 255
        }
        );
        DrawRectangleRoundedLinesEx(name_rect, 0.3f, 6, 2.0f, ED_GOLD);
        pl_draw_text_shadowed(editor->rename_buffer, (int)name_rect.x + 10, 9, 20, ED_PAPER, 1,
                              ED_INK);
        if (fmodf(game->time, 1.0f) < 0.6f)
        {
            const int caret = (int)name_rect.x + 12 + MeasureText(editor->rename_buffer, 20);
            DrawRectangle(caret, 8, 2, 20, ED_GOLD);
        }
    }
    else
    {
        if (name_hover)
        {
            DrawRectangleRounded(name_rect, 0.3f, 6, (Color)
            {
                255, 255, 255, 18
            }
            );
        }
        pl_draw_text_shadowed(track->name, (int)name_rect.x + 10, 8, 22, ED_PAPER, 1, ED_INK);
    }

    /* Venue and laps. */
    const venue_def_t *const venue = tracks_venue(track->venue);
    const Rectangle venue_rect = EDITOR_VENUE_RECT;
    if (CheckCollisionPointRec(editor->mouse, venue_rect))
    {
        DrawRectangleRounded(venue_rect, 0.3f, 6, (Color)
        {
            255, 255, 255, 18
        }
        );
    }
    DrawCircle((int)venue_rect.x + 14, 18, 7.0f, venue->celestial);
    DrawCircleLines((int)venue_rect.x + 14, 18, 7.0f, venue->sky_top);
    pl_draw_text_shadowed(venue->name, (int)venue_rect.x + 28, 10, 18, ED_PAPER, 1, ED_INK);
    pl_draw_text_shadowed("V", (int)(venue_rect.x + venue_rect.width) - 14, 12, 14, ED_DIM, 1,
                          ED_INK);

    const Rectangle laps_rect = EDITOR_LAPS_RECT;
    if (CheckCollisionPointRec(editor->mouse, laps_rect))
    {
        DrawRectangleRounded(laps_rect, 0.3f, 6, (Color)
        {
            255, 255, 255, 18
        }
        );
    }
    snprintf(text, sizeof(text), "%d LAP%s", track->laps, track->laps == 1 ? "" : "S");
    pl_draw_text_shadowed(text, (int)laps_rect.x + 8, 10, 18, ED_PAPER, 1, ED_INK);
    pl_draw_text_shadowed("L", (int)(laps_rect.x + laps_rect.width) - 14, 12, 14, ED_DIM, 1,
                          ED_INK);

    snprintf(text, sizeof(text), "%d cells  ~%.0f s a lap", track->cell_count,
             custom_lap_seconds(track));
    pl_draw_text_shadowed(text, 892, 12, 16, ED_MUTED, 1, ED_INK);

    /* Saved state and problems, right aligned. */
    const int problems = total_problems(editor);
    if (problems > 0)
    {
        snprintf(text, sizeof(text), "%d PROBLEM%s", problems, problems == 1 ? "" : "S");
    }
    else
    {
        snprintf(text, sizeof(text), "%s", editor->jumps_current ? "RIDEABLE" : "CHECKING");
    }
    const int badge_width = MeasureText(text, 16) + 16;
    draw_badge(text, VIRTUAL_WIDTH - 12 - badge_width, 6, 16,
               problems > 0 ? ED_BAD : (editor->jumps_current ? ED_GOOD : ED_DIM), ED_INK);
    const char *const saved = editor->dirty ? "UNSAVED" : "SAVED";
    pl_draw_text_right_aligned(saved, VIRTUAL_WIDTH - 24 - badge_width, 12, 14,
                               editor->dirty ? ED_GOLD : ED_DIM, 1, ED_INK);
}

/* ========================================================================== */
/* Overview                                                                   */
/* ========================================================================== */

static void draw_overview(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    const track_state_t *const track = &game->track;
    const venue_def_t *const venue = tracks_venue(track->venue);
    const Rectangle area =
    {
        (float)EDITOR_OVERVIEW_LEFT, (float)EDITOR_OVERVIEW_TOP,
                             (float)EDITOR_OVERVIEW_WIDTH, (float)EDITOR_OVERVIEW_HEIGHT
                             }
                             ;
    DrawRectangleRec(area, ED_STRIP);
    const int count = track->cell_count;
    const float cell_width = area.width / (float)count;
    const float bottom = area.y + area.height;
    for (int cell = 0; cell < count; ++cell)
    {
        const float x = area.x + (float)cell * cell_width;
        const float units = fmaxf(track->heights[cell], track->heights[cell + 1]) / HEIGHT_UNIT;
        const float bar = 3.0f + units * (area.height - 10.0f) / (float)CUSTOM_MAX_HEIGHT;
        DrawRectangleRec((Rectangle)
        {
            x, bottom - bar, cell_width + 0.6f, bar
        }
        ,
                         render_shade(venue->soil_top, 0.8f));
        for (int lane = 0; lane < LANE_COUNT; ++lane)
        {
            const int surface = track->surfaces[lane][cell];
            if (surface != SURFACE_DIRT)
            {
                DrawRectangleRec(
                    (Rectangle)
                    {
                        x, area.y + 2.0f + (float)lane * 3.0f, cell_width + 0.6f, 2.0f
                    }
                    ,
                    surface_color(venue, surface));
            }
        }
    }
    /* Problem ticks. */
    const int listed =
        editor->problem_count < EDITOR_MAX_PROBLEMS ? editor->problem_count : EDITOR_MAX_PROBLEMS;
    for (int index = 0; index < listed; ++index)
    {
        const float x = area.x + ((float)editor->problems[index].cell + 0.5f) * cell_width;
        DrawRectangleRec((Rectangle)
        {
            x - 1.0f, area.y - 3.0f, 3.0f, 6.0f
        }
        , ED_BAD);
    }
    for (int lip = 0; lip < track->lip_count && editor->jumps_current; ++lip)
    {
        if (!editor->lips[lip].any_clean)
        {
            const float x = area.x + track->lips[lip].x / track->length * area.width;
            DrawRectangleRec((Rectangle)
            {
                x - 1.0f, area.y - 3.0f, 3.0f, 6.0f
            }
            , ED_WARN);
        }
    }

    /* The part of the lap in view (split where it crosses the start). */
    const float view_left = editor->view_x / track->length;
    const float view_width = (float)VIRTUAL_WIDTH / track->length;
    const float start = view_left - floorf(view_left);
    const Color frame = render_with_alpha(WHITE, 0.75f);
    const float first_width = fminf(view_width, 1.0f - start);
    DrawRectangleLinesEx((Rectangle)
    {
        area.x + start * area.width, area.y - 1.0f,
                                      first_width * area.width, area.height + 2.0f
                                      }
                                      ,
                         1.0f, frame);
    if (view_width > first_width)
    {
        DrawRectangleLinesEx((Rectangle)
        {
            area.x, area.y - 1.0f,
                                          (view_width - first_width) * area.width,
                                          area.height + 2.0f
                                          }
                                          ,
                             1.0f, frame);
    }
    const float cursor = ((float)editor_wrap_cell(editor, editor->cursor) + 0.5f) * cell_width;
    DrawRectangleRec((Rectangle)
    {
        area.x + cursor - 1.0f, area.y - 4.0f, 3.0f, area.height + 8.0f
    }
    ,
                     ED_GOLD);
    DrawRectangleRec((Rectangle)
    {
        area.x - 2.0f, area.y, 2.0f, area.height
    }
    , ED_PAPER);
}

/* ========================================================================== */
/* Profile                                                                    */
/* ========================================================================== */

static void draw_profile(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    const track_state_t *const track = &game->track;
    const venue_def_t *const venue = tracks_venue(track->venue);
    const float top = (float)EDITOR_PROFILE_TOP - 4.0f;
    const float base = (float)EDITOR_PROFILE_BASE;
    const float height = base - top + 4.0f;
    DrawRectangleRec((Rectangle)
    {
        0.0f, top, (float)VIRTUAL_WIDTH, height
    }
    , ED_STRIP);

    /* Height grid. */
    for (int units = 0; units <= CUSTOM_MAX_HEIGHT; ++units)
    {
        const float y = profile_y((float)units);
        DrawRectangleRec((Rectangle)
        {
            0.0f, y, (float)VIRTUAL_WIDTH, 1.0f
        }
        ,
                         (Color)
                         {
                             255, 255, 255, (unsigned char)(units % 4 == 0 ? 22 : 8)
                         }
                         );
    }

    const int first = visible_first_cell(editor);
    const int count = visible_cell_count();
    for (int step = 0; step < count; ++step)
    {
        const int cell = first + step;
        const int wrapped = editor_wrap_cell(editor, cell);
        const float x = editor_cell_screen_x(editor, cell);
        if (wrapped < START_STRAIGHT_CELLS || wrapped >= track->cell_count - START_STRAIGHT_CELLS)
        {
            DrawRectangleRec((Rectangle)
            {
                x, top, CELL_WIDTH, height
            }
            ,
                             (Color)
                             {
                                 120, 232, 140, 14
                             }
                             );
        }
        if (editor_in_selection(editor, cell))
        {
            DrawRectangleRec((Rectangle)
            {
                x, top, CELL_WIDTH, height
            }
            ,
                             render_with_alpha(ED_SELECT, 0.22f));
        }
        DrawRectangleRec((Rectangle)
        {
            x, top, 1.0f, height
        }
        ,
                         (Color)
                         {
                             255, 255, 255, (unsigned char)(wrapped % 8 == 0 ? 30 : 10)
                         }
                         );
        if (wrapped % 8 == 0)
        {
            char label[16];
            snprintf(label, sizeof(label), "%d", wrapped);
            DrawText(label, (int)x + 3, (int)top + 2, 10, ED_DIM);
        }
        if (wrapped == 0)
        {
            for (int square = 0; square < (int)(height / 6.0f); ++square)
            {
                DrawRectangleRec((Rectangle)
                {
                    x - 3.0f + (float)(square % 2) * 3.0f,
                                              top + (float)square * 6.0f, 3.0f, 6.0f
                                              }
                                              ,
                                 ED_PAPER);
            }
        }
    }

    /* Ground: fill, then the riding line coloured by how it rides. */
    for (int step = 0; step < count; ++step)
    {
        const int cell = first + step;
        const float x = editor_cell_screen_x(editor, cell);
        const float y0 = profile_y(boundary_units(game, cell));
        const float y1 = profile_y(boundary_units(game, cell + 1));
        render_fill_quad((Vector2)
        {
            x, y0
        }
        , (Vector2)
        {
            x + CELL_WIDTH, y1
        }
        ,
                         (Vector2)
                         {
                             x + CELL_WIDTH, base
                         }
                         , (Vector2)
                         {
                             x, base
                         }
                         ,
                         render_with_alpha(venue->soil_face, 0.85f));
    }
    for (int step = 0; step < count; ++step)
    {
        const int cell = first + step;
        const float x = editor_cell_screen_x(editor, cell);
        const float y0 = profile_y(boundary_units(game, cell));
        const float y1 = profile_y(boundary_units(game, cell + 1));
        const float slope = track_cell_slope(track, cell);
        Color line = render_mix(venue->soil_top, WHITE, 0.25f);
        float thick = 2.0f;
        if (slope > MAX_CLIMB_SLOPE)
        {
            line = ED_BAD;
            thick = 4.0f;
        }
        else if (slope > CASE_SLOPE)
        {
            line = ED_WARN;
            thick = 3.0f;
        }
        DrawLineEx((Vector2)
        {
            x, y0
        }
        , (Vector2)
        {
            x + CELL_WIDTH, y1
        }
        , thick, line);
        DrawCircleV((Vector2)
        {
            x, y0
        }
        , 2.0f, render_with_alpha(ED_PAPER, 0.5f));
    }

    /* Lips. */
    const float lap_length = track->length;
    const float lap = floorf(editor->view_x / lap_length);
    for (int repeat = 0; repeat <= 1; ++repeat)
    {
        for (int index = 0; index < track->lip_count; ++index)
        {
            const float x =
                (lap + (float)repeat) * lap_length + track->lips[index].x - editor->view_x;
            if (x < -10.0f || x > (float)VIRTUAL_WIDTH + 10.0f)
            {
                continue;
            }
            const float y = profile_y(track->lips[index].height / HEIGHT_UNIT);
            render_fill_triangle((Vector2)
            {
                x - 5.0f, y - 13.0f
            }
            , (Vector2)
            {
                x + 5.0f, y - 13.0f
            }
            ,
                                 (Vector2)
                                 {
                                     x, y - 4.0f
                                 }
                                 , ED_PAPER);
        }
    }

    /* Cursor: column and the handle on its left edge. */
    const float cursor_x = editor_cell_screen_x(editor, editor->cursor);
    DrawRectangleLinesEx((Rectangle)
    {
        cursor_x, top, CELL_WIDTH, height
    }
    , 1.0f,
                         render_with_alpha(ED_GOLD, 0.6f));
    const float cursor_units = boundary_units(game, editor->cursor);
    const Vector2 handle =
    {
        cursor_x, profile_y(cursor_units)
    }
    ;
    DrawPoly(handle, 4, 8.0f, 0.0f, ED_INK);
    DrawPoly(handle, 4, 6.0f, 0.0f, ED_GOLD);
    char label[16];
    snprintf(label, sizeof(label), "%.0f", cursor_units);
    pl_draw_text_centered(label, (int)handle.x, (int)handle.y - 28, 16, ED_GOLD, 1, ED_INK);

    /* Where a click would put the ground. */
    const Vector2 mouse = editor->mouse;
    if (editor->drag == EDITOR_DRAG_NONE && !editor->show_help && mouse.y >= top &&
        mouse.y <= base + 4.0f)
    {
        const int boundary = (int)floorf((mouse.x + editor->view_x) / CELL_WIDTH + 0.5f);
        float units = floorf((base - mouse.y) / (float)EDITOR_PROFILE_UNIT + 0.5f);
        units = fmaxf(0.0f, fminf((float)CUSTOM_MAX_HEIGHT, units));
        const Vector2 ghost =
        {
            editor_cell_screen_x(editor, boundary), profile_y(units)
        }
        ;
        DrawCircleLinesV(ghost, 6.0f, render_with_alpha(WHITE, 0.8f));
        DrawLineEx((Vector2)
        {
            ghost.x, profile_y(boundary_units(game, boundary))
        }
        , ghost, 1.0f,
                   render_with_alpha(WHITE, 0.35f));
    }

    /* Height scale, over everything at the left edge. */
    DrawRectangleRec((Rectangle)
    {
        0.0f, top, 22.0f, height
    }
    , render_with_alpha(ED_PANEL, 0.85f));
    for (int units = 0; units <= CUSTOM_MAX_HEIGHT; units += 4)
    {
        char scale[8];
        snprintf(scale, sizeof(scale), "%d", units);
        DrawText(scale, 4, (int)profile_y((float)units) - 5, 10, ED_DIM);
    }
}

/* ========================================================================== */
/* Lanes                                                                      */
/* ========================================================================== */

static void draw_surface_cell(const venue_def_t *const venue, const int surface, const float x,
                              const float y, const float height)
{
    const Rectangle cell =
    {
        x + 1.0f, y + 1.0f, CELL_WIDTH - 2.0f, height - 2.0f
    }
    ;
    DrawRectangleRec(cell, surface_color(venue, surface));
    switch (surface)
    {
    case SURFACE_MUD:
        DrawEllipse((int)(x + 10.0f), (int)(y + height * 0.5f), 5.0f, 3.0f,
                    render_shade(venue->mud, 0.7f));
        DrawEllipse((int)(x + 22.0f), (int)(y + height * 0.6f), 4.0f, 2.0f,
                    render_shade(venue->mud, 0.7f));
        break;
    case SURFACE_ROUGH:
        for (int stone = 0; stone < 3; ++stone)
        {
            DrawCircle((int)(x + 7.0f + (float)stone * 9.0f),
                       (int)(y + 6.0f + (float)(stone % 2) * 7.0f), 2.5f,
                       render_shade(venue->rocks, 0.6f));
        }
        break;
    case SURFACE_WATER:
        DrawLineEx((Vector2)
        {
            x + 4.0f, y + height * 0.5f
        }
        ,
                   (Vector2)
                   {
                       x + 14.0f, y + height * 0.4f
                   }
                   , 1.5f,
                   render_mix(venue->water, WHITE, 0.5f));
        DrawLineEx((Vector2)
        {
            x + 16.0f, y + height * 0.55f
        }
        ,
                   (Vector2)
                   {
                       x + 28.0f, y + height * 0.45f
                   }
                   , 1.5f,
                   render_mix(venue->water, WHITE, 0.5f));
        break;
    case SURFACE_BALE:
        DrawRectangleRec((Rectangle)
        {
            x + 9.0f, y + 1.0f, 2.0f, height - 2.0f
        }
        ,
                         (Color)
                         {
                             120, 80, 40, 255
                         }
                         );
        DrawRectangleRec((Rectangle)
        {
            x + 21.0f, y + 1.0f, 2.0f, height - 2.0f
        }
        ,
                         (Color)
                         {
                             120, 80, 40, 255
                         }
                         );
        break;
    default:
        break;
    }
}

static void draw_lanes(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    const track_state_t *const track = &game->track;
    const venue_def_t *const venue = tracks_venue(track->venue);
    const int first = visible_first_cell(editor);
    const int count = visible_cell_count();
    const float row_height = (float)EDITOR_LANE_HEIGHT;
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        const float y = (float)EDITOR_LANES_TOP + (float)lane * row_height;
        DrawRectangleRec((Rectangle)
        {
            0.0f, y, (float)VIRTUAL_WIDTH, row_height - 1.0f
        }
        , ED_STRIP);
        for (int step = 0; step < count; ++step)
        {
            const int cell = first + step;
            const float x = editor_cell_screen_x(editor, cell);
            const int wrapped = editor_wrap_cell(editor, cell);
            draw_surface_cell(venue, track->surfaces[lane][wrapped], x, y, row_height - 1.0f);
            if (editor_in_selection(editor, cell))
            {
                DrawRectangleRec((Rectangle)
                {
                    x, y, CELL_WIDTH, row_height - 1.0f
                }
                ,
                                 render_with_alpha(ED_SELECT, 0.3f));
            }
        }
    }

    /* Bales on slopes. */
    const int listed =
        editor->problem_count < EDITOR_MAX_PROBLEMS ? editor->problem_count : EDITOR_MAX_PROBLEMS;
    for (int index = 0; index < listed; ++index)
    {
        const track_problem_t *const problem = &editor->problems[index];
        if (problem->kind != TRACK_PROBLEM_BALE_ON_SLOPE &&
            problem->kind != TRACK_PROBLEM_BALE_WALL)
        {
            continue;
        }
        for (int step = 0; step < count; ++step)
        {
            const int cell = first + step;
            if (editor_wrap_cell(editor, cell) != problem->cell)
            {
                continue;
            }
            const int lane_first = problem->lane >= 0 ? problem->lane : 0;
            const int lane_last = problem->lane >= 0 ? problem->lane : LANE_COUNT - 1;
            const float y = (float)EDITOR_LANES_TOP + (float)lane_first * row_height;
            const float h = (float)(lane_last - lane_first + 1) * row_height - 1.0f;
            DrawRectangleLinesEx(
                (Rectangle)
                {
                    editor_cell_screen_x(editor, cell), y, CELL_WIDTH, h
                }
                , 2.0f, ED_BAD);
        }
    }

    /* Cursor. */
    const float cursor_x = editor_cell_screen_x(editor, editor->cursor);
    DrawRectangleRec((Rectangle)
    {
        cursor_x, (float)EDITOR_LANES_TOP, CELL_WIDTH,
                                  row_height * (float)LANE_COUNT
                                  }
                                  ,
                     (Color)
                     {
                         255, 255, 255, 20
                     }
                     );
    DrawRectangleLinesEx(
        (Rectangle)
        {
            cursor_x - 1.0f,
                     (float)EDITOR_LANES_TOP + (float)editor->lane * row_height - 1.0f,
                     CELL_WIDTH + 2.0f, row_height + 1.0f
                     }
                     ,
        2.0f, ED_GOLD);

    /* Lane names. */
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        const float y = (float)EDITOR_LANES_TOP + (float)lane * row_height;
        const bool selected = lane == editor->lane;
        DrawRectangleRec((Rectangle)
        {
            0.0f, y, 46.0f, row_height - 1.0f
        }
        ,
                         render_with_alpha(ED_PANEL, 0.9f));
        if (selected)
        {
            DrawRectangleRec((Rectangle)
            {
                0.0f, y, 3.0f, row_height - 1.0f
            }
            , ED_GOLD);
        }
        DrawText(lane_labels[lane], 8, (int)y + 6, 10, selected ? ED_GOLD : ED_DIM);
    }
}

/* ========================================================================== */
/* Toolbar and status                                                         */
/* ========================================================================== */

static bool button_active(const editor_state_t *const editor, const editor_button_t *const button)
{
    return button->command == EDITOR_CMD_BRUSH && button->argument == editor->brush;
}

static void draw_toolbar(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    const venue_def_t *const venue = tracks_venue(game->track.venue);
    int count = 0;
    const editor_button_t *const list = editor_buttons(&count);
    for (int index = 0; index < count; ++index)
    {
        const editor_button_t *const button = &list[index];
        const Rectangle rect = button->rect;
        const bool active = button_active(editor, button);
        const bool hover = CheckCollisionPointRec(editor->mouse, rect) && !editor->show_help;
        Color fill =
        {
            32, 30, 44, 255
        }
        ;
        if (active)
        {
            fill = render_mix(fill, ED_GOLD, 0.30f);
        }
        else if (hover)
        {
            fill = render_mix(fill, WHITE, 0.10f);
        }
        DrawRectangleRounded(rect, 0.25f, 6, fill);
        DrawRectangleRoundedLinesEx(rect, 0.25f, 6, active ? 2.0f : 1.0f,
                                    active ? ED_GOLD : render_with_alpha(ED_EDGE, 0.8f));
        DrawText(button->key, (int)rect.x + 4, (int)rect.y + 3, 10, ED_DIM);

        char label[32];
        snprintf(label, sizeof(label), "%s", button->label);
        if (button->command == EDITOR_CMD_JUMP_VIEW)
        {
            static const char *const modes[EDITOR_JUMPS_COUNT] =
            {
                "ALL", "430", "540", "OFF"
            }
            ;
            snprintf(label, sizeof(label), "JUMPS %s", modes[editor->jump_view]);
        }
        if (button->command == EDITOR_CMD_BRUSH)
        {
            const Rectangle swatch =
            {
                rect.x + 6.0f, rect.y + 13.0f, 16.0f, 14.0f
            }
            ;
            DrawRectangleRec(swatch, surface_color(venue, button->argument));
            DrawRectangleLinesEx(swatch, 1.0f, ED_INK);
            pl_draw_text_shadowed(label, (int)rect.x + 27, (int)rect.y + 14, 12,
                                  active ? ED_PAPER : ED_MUTED, 1, ED_INK);
            continue;
        }
        const int size = button->command == EDITOR_CMD_PIECE ? 20 : 16;
        pl_draw_text_centered(label, (int)(rect.x + rect.width * 0.5f),
                              (int)(rect.y + rect.height * 0.5f) - size / 2 + 2, size,
                              hover ? ED_PAPER : ED_MUTED, 1, ED_INK);
    }

    /* The piece between its arrows. */
    char piece[40];
    snprintf(piece, sizeof(piece), "%s", editor_piece_name(editor->piece));
    pl_draw_text_centered(piece, 485, EDITOR_TOOLBAR_TOP + 4, 16, ED_PAPER, 1, ED_INK);
    DrawText("PIECE", 470, EDITOR_TOOLBAR_TOP + 22, 10, ED_DIM);
}

static void draw_status(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    const int y = EDITOR_STATUS_TOP + 4;
    if (editor->message_time > 0.0f)
    {
        const float fade = fminf(1.0f, editor->message_time * 2.0f);
        pl_draw_text_shadowed(editor->message, 16, y, 16,
                              render_with_alpha(editor->message_bad ? ED_BAD : ED_GOLD, fade), 1,
                              ED_INK);
    }
    else
    {
        pl_draw_text_shadowed("Drag the profile to shape the ground   Drag a lane to paint   "
                              "Shift+drag selects   H every key",
                              16, y, 15, ED_DIM, 1, ED_INK);
    }
    const int cell = editor_wrap_cell(editor, editor->cursor);
    char readout[96];
    snprintf(readout, sizeof(readout), "CELL %d/%d   %s   HEIGHT %.0f   SLOPE %+.2f", cell,
             editor->track.cell_count, lane_labels[editor->lane], boundary_units(game, cell),
             track_cell_slope(&game->track, cell));
    pl_draw_text_right_aligned(readout, VIRTUAL_WIDTH - 16, y + 1, 15, ED_MUTED, 1, ED_INK);
}

/* ========================================================================== */
/* Help                                                                       */
/* ========================================================================== */

static void draw_help(void)
{
    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, (Color)
    {
        0, 0, 0, 150
    }
    );
    const Rectangle panel =
    {
        110.0f, 60.0f, 1060.0f, 600.0f
    }
    ;
    hud_draw_panel(panel, (Color)
    {
        18, 16, 26, 245
    }
    , ED_EDGE);
    pl_draw_text_centered("TRACK EDITOR KEYS", VIRTUAL_WIDTH / 2, 76, 30, ED_GOLD, 2, ED_INK);

    static const char *const keys_left[][2] =
    {
        {
            "Left / Right, A / D", "move the cursor (Ctrl: 8 cells)"
        }
        ,
        {
            "Shift + move", "select cells"
        }
        ,
        {
            "Up / Down, W / S", "pick the lane"
        }
        ,
        {
            "R / F", "raise / lower the ground"
        }
        ,
        {
            "G", "level the cursor cell or selection"
        }
        ,
        {
            "1 2 3 4 5", "paint dirt, mud, ruts, water, bale"
        }
        ,
        {
            "Shift + 1..5", "paint across all three lanes"
        }
        ,
        {
            "Q / E, P", "choose a piece, place it"
        }
        ,
        {
            "I or Insert", "add a flat cell"
        }
        ,
        {
            "Delete / Backspace", "remove cells"
        }
        ,
        {
            "Ctrl + C / X / V", "copy, cut, paste cells"
        }
        ,
        {
            "Ctrl + Z / Y", "undo / redo"
        }
        ,
        {
            "Ctrl + A", "select the whole lap"
        }
        ,
    }
    ;
    static const char *const keys_right[][2] =
    {
        {
            "Profile: drag", "draw the ground"
        }
        ,
        {
            "Profile: right drag", "hold one height (tables)"
        }
        ,
        {
            "Lanes: drag", "paint with the brush"
        }
        ,
        {
            "Lanes: right drag", "clear back to dirt"
        }
        ,
        {
            "Wheel, overview", "scroll, jump anywhere"
        }
        ,
        {
            "J", "jump flights: all / 430 / 540 / off"
        }
        ,
        {
            "N", "visit the next problem"
        }
        ,
        {
            "C", "autopilot check lap"
        }
        ,
        {
            "V / L / F2", "venue, laps, rename"
        }
        ,
        {
            "F5", "ride from the cursor"
        }
        ,
        {
            "F6 / F7 / F8", "time trial, race, watch the AI"
        }
        ,
        {
            "Ctrl + S / E", "save, export as tracks.c code"
        }
        ,
        {
            "Esc", "back to the slots (saves)"
        }
        ,
    }
    ;
    const int rows = (int)(sizeof(keys_left) / sizeof(keys_left[0]));
    for (int row = 0; row < rows; ++row)
    {
        const int y = 132 + row * 34;
        pl_draw_text_shadowed(keys_left[row][0], 140, y, 18, ED_GOLD, 1, ED_INK);
        pl_draw_text_shadowed(keys_left[row][1], 340, y, 18, ED_PAPER, 1, ED_INK);
        pl_draw_text_shadowed(keys_right[row][0], 660, y, 18, ED_GOLD, 1, ED_INK);
        pl_draw_text_shadowed(keys_right[row][1], 860, y, 18, ED_PAPER, 1, ED_INK);
    }
    pl_draw_text_centered("Every jump is flown at five speeds as you build.  Green lands perfect, "
                          "blue clean, orange rough, red crashes.",
                          VIRTUAL_WIDTH / 2, 584, 16, ED_MUTED, 1, ED_INK);
    pl_draw_text_centered("H or Esc closes this", VIRTUAL_WIDTH / 2, 622, 16, ED_DIM, 1, ED_INK);
}

/* ========================================================================== */
/* Editor screen                                                              */
/* ========================================================================== */

void editor_draw(game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    render_world(game);
    draw_cursor_and_selection(game);
    draw_lips_and_jumps(game);
    draw_problems(game);
    draw_problem_list(game);
    draw_jump_legend(game);
    draw_top_bar(game);

    DrawRectangle(0, EDITOR_PANEL_TOP, VIRTUAL_WIDTH, VIRTUAL_HEIGHT - EDITOR_PANEL_TOP, ED_PANEL);
    DrawRectangle(0, EDITOR_PANEL_TOP, VIRTUAL_WIDTH, 2, render_with_alpha(ED_ORANGE, 0.7f));
    draw_overview(game);
    draw_profile(game);
    draw_lanes(game);
    draw_toolbar(game);
    draw_status(game);
    if (editor->show_help)
    {
        draw_help();
    }
}

/* ========================================================================== */
/* Slot list                                                                  */
/* ========================================================================== */

static void draw_thumbnail(const custom_track_t *const track, const Rectangle area)
{
    const venue_def_t *const venue = tracks_venue(track->venue);
    DrawRectangleGradientV((int)area.x, (int)area.y, (int)area.width, (int)area.height,
                           venue->sky_top, venue->sky_bottom);
    const int count = track->cell_count > 0 ? track->cell_count : 1;
    const float cell_width = area.width / (float)count;
    const float bottom = area.y + area.height;
    for (int cell = 0; cell < track->cell_count; ++cell)
    {
        const float x = area.x + (float)cell * cell_width;
        const float bar =
            6.0f + (float)track->heights[cell] * (area.height - 20.0f) / (float)CUSTOM_MAX_HEIGHT;
        DrawRectangleRec((Rectangle)
        {
            x, bottom - bar, cell_width + 0.6f, bar
        }
        , venue->soil_top);
        for (int lane = 0; lane < LANE_COUNT; ++lane)
        {
            if (track->surfaces[lane][cell] != SURFACE_DIRT)
            {
                DrawRectangleRec(
                    (Rectangle)
                    {
                        x, bottom - 5.0f + (float)lane, cell_width + 0.6f, 1.5f
                    }
                    ,
                    surface_color(venue, track->surfaces[lane][cell]));
            }
        }
    }
}

static Rectangle slot_rect(const int slot)
{
    const float width = 380.0f;
    const float height = 210.0f;
    const float gap = 24.0f;
    const float left = ((float)VIRTUAL_WIDTH - (3.0f * width + 2.0f * gap)) * 0.5f;
    return (Rectangle)
    {
        left + (float)(slot % 3) * (width + gap),
                        168.0f + (float)(slot / 3) * (height + gap), width, height
                        }
                        ;
}

static void draw_new_menu(const game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, (Color)
    {
        0, 0, 0, 140
    }
    );
    const Rectangle panel =
    {
        370.0f, 150.0f, 540.0f, 500.0f
    }
    ;
    hud_draw_panel(panel, (Color)
    {
        18, 16, 26, 245
    }
    , ED_EDGE);
    char title[48];
    snprintf(title, sizeof(title), "NEW TRACK IN SLOT %d", editor->slot_cursor + 1);
    pl_draw_text_centered(title, VIRTUAL_WIDTH / 2, 166, 28, ED_GOLD, 2, ED_INK);
    pl_draw_text_centered("start blank, or from one of the built-in tracks", VIRTUAL_WIDTH / 2, 202,
                          16, ED_MUTED, 1, ED_INK);
    for (int item = 0; item <= TRACK_COUNT; ++item)
    {
        const int y = 234 + item * 40;
        const bool selected = item == editor->new_cursor;
        if (selected)
        {
            DrawRectangleRounded(
                (Rectangle)
                {
                    panel.x + 30.0f, (float)y - 6.0f, panel.width - 60.0f, 34.0f
                }
                , 0.4f,
                6, render_with_alpha(ED_ORANGE, 0.3f));
        }
        char text[64];
        if (item == 0)
        {
            snprintf(text, sizeof(text), "BLANK TRACK");
        }
        else
        {
            const track_def_t *const def = tracks_get(item - 1);
            snprintf(text, sizeof(text), "COPY  %s  (%s)", def->name,
                     tracks_venue(def->venue)->name);
        }
        pl_draw_text_centered(text, VIRTUAL_WIDTH / 2, y, item == 0 ? 22 : 18,
                              selected ? ED_PAPER : ED_MUTED, 1, ED_INK);
    }
}

void editor_draw_slots(game_t *const game)
{
    const editor_state_t *const editor = &game->editor;
    background_draw_sky(game, game->screen_time * 40.0f, 0.0f);
    DrawRectangleGradientV(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, (Color)
    {
        8, 6, 14, 120
    }
    ,
                           (Color)
                           {
                               8, 6, 14, 220
                           }
                           );
    pl_draw_text_centered("TRACK EDITOR", VIRTUAL_WIDTH / 2, 36, 60, ED_ORANGE, 4, ED_INK);
    pl_draw_text_centered("Shape the ground, paint the lanes, then ride it.", VIRTUAL_WIDTH / 2,
                          108, 22, ED_PAPER, 2, ED_INK);
    pl_draw_text_centered("Tracks are saved as roostertail_track_1.txt .. _6.txt next to the game.",
                          VIRTUAL_WIDTH / 2, 136, 16, ED_MUTED, 1, ED_INK);

    for (int slot = 0; slot < CUSTOM_SLOT_COUNT; ++slot)
    {
        const Rectangle rect = slot_rect(slot);
        const bool selected = slot == editor->slot_cursor;
        hud_draw_panel(rect, (Color)
        {
            18, 16, 26, 235
        }
        , selected ? ED_GOLD : ED_EDGE);
        if (selected)
        {
            const float pulse = 0.5f + 0.5f * sinf(game->screen_time * 5.0f);
            DrawRectangleRoundedLinesEx(
                (Rectangle)
                {
                    rect.x - 3.0f, rect.y - 3.0f, rect.width + 6.0f, rect.height + 6.0f
                }
                ,
                0.08f, 6, 2.0f, render_with_alpha(ED_GOLD, 0.4f + 0.4f * pulse));
        }
        char text[96];
        snprintf(text, sizeof(text), "SLOT %d", slot + 1);
        pl_draw_text_shadowed(text, (int)rect.x + 16, (int)rect.y + 12, 16, ED_GOLD, 1, ED_INK);
        if (!editor->slot_used[slot])
        {
            pl_draw_text_centered("EMPTY", (int)(rect.x + rect.width * 0.5f), (int)rect.y + 74, 34,
                                  ED_DIM, 2, ED_INK);
            pl_draw_text_centered("Enter to start a new track", (int)(rect.x + rect.width * 0.5f),
                                  (int)rect.y + 122, 18, selected ? ED_PAPER : ED_DIM, 1, ED_INK);
            continue;
        }
        const custom_track_t *const track = &editor->slot_tracks[slot];
        pl_draw_text_shadowed(track->name, (int)rect.x + 16, (int)rect.y + 34, 26, ED_PAPER, 2,
                              ED_INK);
        snprintf(text, sizeof(text), "%s   %d cells   ~%.0f s a lap",
                 tracks_venue(track->venue)->name, track->cell_count, custom_lap_seconds(track));
        pl_draw_text_shadowed(text, (int)rect.x + 16, (int)rect.y + 66, 16, ED_MUTED, 1, ED_INK);
        draw_thumbnail(track, (Rectangle)
        {
            rect.x + 14.0f, rect.y + 96.0f, rect.width - 28.0f,
                                           rect.height - 110.0f
                                           }
                                           );
    }

    const char *prompt = "Enter edit   R ride   Del clear   Esc back";
    if (game->input.using_gamepad)
    {
        prompt = "A edit   Y ride   B back";
    }
    if (!editor->slot_used[editor->slot_cursor])
    {
        prompt = game->input.using_gamepad ? "A new track   B back" : "Enter new track   Esc back";
    }
    pl_draw_text_centered(prompt, VIRTUAL_WIDTH / 2, VIRTUAL_HEIGHT - 50, 20, ED_MUTED, 2, ED_INK);

    if (editor->slot_mode == EDITOR_SLOTS_NEW)
    {
        draw_new_menu(game);
    }
    else if (editor->slot_mode == EDITOR_SLOTS_CONFIRM_CLEAR)
    {
        DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, (Color)
        {
            0, 0, 0, 140
        }
        );
        const Rectangle panel =
        {
            340.0f, 270.0f, 600.0f, 170.0f
        }
        ;
        hud_draw_panel(panel, (Color)
        {
            30, 14, 18, 245
        }
        , ED_BAD);
        char text[96];
        snprintf(text, sizeof(text), "CLEAR SLOT %d?", editor->slot_cursor + 1);
        pl_draw_text_centered(text, VIRTUAL_WIDTH / 2, 290, 30, ED_BAD, 2, ED_INK);
        pl_draw_text_centered(editor->slot_tracks[editor->slot_cursor].name, VIRTUAL_WIDTH / 2, 334,
                              22, ED_PAPER, 1, ED_INK);
        pl_draw_text_centered("Del or Enter deletes its file for good.   Esc keeps it.",
                              VIRTUAL_WIDTH / 2, 386, 18, ED_MUTED, 1, ED_INK);
    }
}
