/*
 * screens.c
 * ----------------------------------------------------------------------------
 * Title, stage select, pause, clear card and ending (see screens.h).
 * ----------------------------------------------------------------------------
 */

#include "screens.h"

#include <math.h>
#include <stdio.h>

#include "petelib_text.h"

#include "audio.h"
#include "background.h"
#include "game.h"
#include "hud.h"
#include "player.h"
#include "render.h"
#include "save.h"
#include "stages.h"

#define TITLE_ITEM_COUNT 4
#define PAUSE_ITEM_COUNT 4
#define CLEAR_ITEM_COUNT 3
#define SELECT_COLUMNS 4
#define CARD_WIDTH 275.0f
#define CARD_HEIGHT 148.0f
#define CARD_GAP_X 20.0f

static const Color INK =
{
    10, 8, 20, 255
}
;
static const Color PAPER =
{
    240, 232, 214, 255
}
;
static const Color MUTED =
{
    150, 146, 170, 255
}
;
static const Color VERMILION =
{
    214, 60, 56, 255
}
;

static const char *const title_items[TITLE_ITEM_COUNT] =
{
    "PLAY", "STAGE SELECT", "CONTROLS",
                                                           "QUIT"
                                                           }
                                                           ;
static const char *const pause_items[PAUSE_ITEM_COUNT] =
{
    "RESUME", "RESTART", "STAGE SELECT",
                                                           "TITLE"
                                                           }
                                                           ;
static const char *const clear_items[CLEAR_ITEM_COUNT] =
{
    "NEXT", "RETRY", "STAGES"
}
;

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

static Color with_alpha(const Color color, const float alpha)
{
    Color result = color;
    const float clamped = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
    result.a = (unsigned char)((float)color.a * clamped);
    return result;
}

static int wrap_index(const int value, const int count)
{
    return ((value % count) + count) % count;
}

/* Up / down moves a vertical menu; returns true when it moved. */
static bool menu_navigate(game_t *const game, int *const selection, const int count)
{
    int delta = 0;
    if (input_pressed(game, INPUT_BUTTON_UP))
    {
        delta = -1;
    }
    else if (input_pressed(game, INPUT_BUTTON_DOWN))
    {
        delta = 1;
    }
    if (delta == 0)
    {
        return false;
    }
    *selection = wrap_index(*selection + delta, count);
    audio_play(game, SFX_MENU_MOVE, 0.0f);
    return true;
}

static void draw_menu(const char *const *const items, const int count, const int selection,
                      const int center_x, const int top, const int spacing, const Color accent,
                      const float time)
{
    for (int index = 0; index < count; ++index)
    {
        const bool chosen = index == selection;
        const int y = top + index * spacing;
        const Color color = chosen ? accent : with_alpha(PAPER, 0.75f);
        pl_draw_text_centered(items[index], center_x, y, 30, color, 3, INK);
        if (chosen)
        {
            const int half = MeasureText(items[index], 30) / 2;
            const float bob = sinf(time * 6.0f) * 3.0f;
            hud_draw_lantern_icon(
                (Vector2)
                {
                    (float)(center_x - half - 26) + bob, (float)y + 14.0f
                }
                , 1.1f, true);
            hud_draw_lantern_icon(
                (Vector2)
                {
                    (float)(center_x + half + 26) - bob, (float)y + 14.0f
                }
                , 1.1f, true);
        }
    }
}

static void draw_panel(const Rectangle rect, const Color accent)
{
    DrawRectangleRounded(rect, 0.08f, 8, with_alpha(INK, 0.88f));
    DrawRectangleRoundedLinesEx(rect, 0.08f, 8, 2.0f, with_alpha(accent, 0.8f));
}

/* A strip of curved roof tiles across the bottom of menu screens. */
static void draw_roofline(const theme_t *const theme, const float top)
{
    DrawRectangleRec((Rectangle)
    {
        0.0f, top, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT - top
    }
    ,
                     theme->tile_inner);
    DrawRectangleRec((Rectangle)
    {
        0.0f, top, (float)VIRTUAL_WIDTH, 10.0f
    }
    , theme->tile_cap);
    for (float x = 4.0f; x < (float)VIRTUAL_WIDTH; x += 8.0f)
    {
        DrawCircleV((Vector2)
        {
            x, top + 10.0f
        }
        , 4.0f, theme->tile_cap);
    }
    DrawRectangleRec((Rectangle)
    {
        0.0f, top, (float)VIRTUAL_WIDTH, 2.0f
    }
    , PAPER);
}

/* ========================================================================== */
/* Title                                                                      */
/* ========================================================================== */

void screens_init(game_t *const game)
{
    player_setup_figure(&game->title_courier, (Vector2)
    {
        960.0f, 590.0f
    }
    , -1);
}

void screens_update_title(game_t *const game, const float delta_seconds)
{
    background_prepare(game, 0);
    player_animate_figure(&game->title_courier, delta_seconds);

    if (game->show_controls)
    {
        if (input_pressed(game, INPUT_BUTTON_CONFIRM) || input_pressed(game, INPUT_BUTTON_BACK))
        {
            game->show_controls = false;
            audio_play(game, SFX_MENU_BACK, 0.0f);
        }
        return;
    }

    menu_navigate(game, &game->title_selection, TITLE_ITEM_COUNT);
    if (input_pressed(game, INPUT_BUTTON_BACK))
    {
        game->quit_requested = true;
        return;
    }
    if (!input_pressed(game, INPUT_BUTTON_CONFIRM))
    {
        return;
    }
    audio_play(game, SFX_MENU_CONFIRM, 0.0f);
    switch (game->title_selection)
    {
    case 0:
        game_start_stage(game, save_next_stage(&game->save));
        break;
    case 1:
        game->select_cursor = save_next_stage(&game->save);
        game_set_screen(game, GAME_SCREEN_SELECT);
        break;
    case 2:
        game->show_controls = true;
        break;
    default:
        game->quit_requested = true;
        break;
    }
}

static void draw_controls(const game_t *const game)
{
    static const char *const rows[][2] =
    {
        {
            "Move", "Arrows / WASD / stick"
        }
        ,
        {
            "Jump (hold for height)", "Space / Z / K / A"
        }
        ,
        {
            "Wall jump", "Jump while touching a wall"
        }
        ,
        {
            "Rope (hold near a ring)", "X / J / Shift / X / RB"
        }
        ,
        {
            "Climb rope", "Up / Down while swinging"
        }
        ,
        {
            "Let go with a kick", "Jump while swinging"
        }
        ,
        {
            "Drop through beams", "Down + Jump"
        }
        ,
        {
            "Restart courtyard", "R / Y"
        }
        ,
        {
            "Pause", "Esc / P / Start"
        }
        ,
    }
    ;
    const int row_count = (int)(sizeof(rows) / sizeof(rows[0]));
    const theme_t *const theme = background_theme(0);
    const Rectangle panel =
    {
        300.0f, 150.0f, 680.0f, 90.0f + 40.0f * (float)row_count
    }
    ;
    draw_panel(panel, theme->accent);
    pl_draw_text_centered("CONTROLS", VIRTUAL_WIDTH / 2, 170, 30, theme->accent, 3, BLACK);
    for (int row = 0; row < row_count; ++row)
    {
        const int y = 222 + row * 40;
        pl_draw_text_shadowed(rows[row][0], 330, y, 20, PAPER, 2, BLACK);
        pl_draw_text_right_aligned(rows[row][1], 950, y, 20, MUTED, 2, BLACK);
    }
    const float pulse = 0.6f + 0.4f * sinf(game->time * 4.0f);
    pl_draw_text_centered("Light every lantern, then slip out through the moon gate.",
                          VIRTUAL_WIDTH / 2, (int)(panel.y + panel.height) + 16, 20,
                          with_alpha(PAPER, pulse), 2, BLACK);
}

void screens_draw_title(game_t *const game)
{
    const theme_t *const theme = background_theme(0);
    background_draw(game, 0.0f);
    draw_roofline(theme, 590.0f);
    render_draw_courier(game, &game->title_courier);

    /* Title with a brush-red underline. */
    const int title_x = 120;
    pl_draw_text_shadowed("MOONSTEP", title_x, 120, 100, PAPER, 5, INK);
    const int title_width = MeasureText("MOONSTEP", 100);
    DrawRectangleRounded((Rectangle)
    {
        (float)title_x, 230.0f, (float)title_width, 10.0f
    }
    , 1.0f, 8,
                         VERMILION);
    pl_draw_text_shadowed("A night courier relights the castle lanterns.", title_x, 258, 20,
                          with_alpha(PAPER, 0.85f), 2, INK);

    if (game->show_controls)
    {
        draw_controls(game);
        return;
    }

    draw_menu(title_items, TITLE_ITEM_COUNT, game->title_selection, title_x + title_width / 2, 340,
              52, theme->accent, game->time);

    char progress[64];
    snprintf(progress, sizeof(progress), "%d / %d courtyards cleared",
             save_cleared_count(&game->save), STAGE_COUNT);
    pl_draw_text_shadowed(progress, 20, VIRTUAL_HEIGHT - 34, 20, MUTED, 2, INK);
    pl_draw_text_right_aligned("F11 fullscreen", VIRTUAL_WIDTH - 20, VIRTUAL_HEIGHT - 34, 20, MUTED,
                               2, INK);
}

/* ========================================================================== */
/* Stage select                                                               */
/* ========================================================================== */

static Rectangle card_rect(const int stage_index)
{
    const int district = stage_index / SELECT_COLUMNS;
    const int column = stage_index % SELECT_COLUMNS;
    Rectangle rect;
    rect.x = 60.0f + (float)column * (CARD_WIDTH + CARD_GAP_X);
    rect.y = 128.0f + (float)district * 190.0f;
    rect.width = CARD_WIDTH;
    rect.height = CARD_HEIGHT;
    return rect;
}

void screens_update_select(game_t *const game, const float delta_seconds)
{
    (void)delta_seconds;
    int cursor = game->select_cursor;
    if (input_pressed(game, INPUT_BUTTON_LEFT))
    {
        cursor -= 1;
    }
    if (input_pressed(game, INPUT_BUTTON_RIGHT))
    {
        cursor += 1;
    }
    if (input_pressed(game, INPUT_BUTTON_UP))
    {
        cursor -= SELECT_COLUMNS;
    }
    if (input_pressed(game, INPUT_BUTTON_DOWN))
    {
        cursor += SELECT_COLUMNS;
    }
    cursor = wrap_index(cursor, STAGE_COUNT);
    if (cursor != game->select_cursor)
    {
        game->select_cursor = cursor;
        audio_play(game, SFX_MENU_MOVE, 0.0f);
    }
    background_prepare(game, stages_get(game->select_cursor)->district);

    if (IsKeyPressed(KEY_F2) && !game->headless)
    {
        game->save.unlock_all = !game->save.unlock_all;
        audio_play(game, SFX_MENU_CONFIRM, 0.0f);
    }
    if (input_pressed(game, INPUT_BUTTON_BACK))
    {
        audio_play(game, SFX_MENU_BACK, 0.0f);
        game_return_to_title(game);
        return;
    }
    if (input_pressed(game, INPUT_BUTTON_CONFIRM))
    {
        if (save_stage_unlocked(&game->save, game->select_cursor))
        {
            audio_play(game, SFX_MENU_CONFIRM, 0.0f);
            game_start_stage(game, game->select_cursor);
        }
        else
        {
            audio_play(game, SFX_WHIFF, 0.0f);
        }
    }
}

static void draw_card(const game_t *const game, const int stage_index)
{
    const stage_def_t *const stage = stages_get(stage_index);
    const theme_t *const theme = background_theme(stage->district);
    const stage_record_t *const record = &game->save.stages[stage_index];
    const bool unlocked = save_stage_unlocked(&game->save, stage_index);
    const bool chosen = stage_index == game->select_cursor;

    Rectangle rect = card_rect(stage_index);
    if (chosen)
    {
        rect.y -= 4.0f + sinf(game->time * 4.0f) * 2.0f;
    }
    DrawRectangleRounded(rect, 0.1f, 8, with_alpha(INK, 0.86f));
    DrawRectangleRec((Rectangle)
    {
        rect.x, rect.y + 8.0f, 6.0f, rect.height - 16.0f
    }
    ,
                     theme->accent);
    DrawRectangleRoundedLinesEx(rect, 0.1f, 8, chosen ? 3.0f : 1.0f,
                                chosen ? theme->accent : with_alpha(PAPER, 0.25f));

    char code[16];
    stages_code(stage_index, code, (int)sizeof(code));
    const int x = (int)rect.x + 20;
    const int y = (int)rect.y + 14;
    pl_draw_text_shadowed(code, x, y, 30, theme->accent, 2, BLACK);
    pl_draw_text_shadowed(stage->name, x, y + 38, 20, PAPER, 2, BLACK);

    if (!unlocked)
    {
        DrawRectangleRounded(rect, 0.1f, 8, with_alpha(INK, 0.6f));
        pl_draw_text_centered("LOCKED", (int)(rect.x + rect.width * 0.5f), (int)(rect.y + 100.0f),
                              20, MUTED, 2, BLACK);
        return;
    }

    char best[32];
    char time_text[16];
    if (record->cleared)
    {
        hud_format_time(record->best_time, time_text, (int)sizeof(time_text));
        snprintf(best, sizeof(best), "BEST %s", time_text);
    }
    else
    {
        snprintf(best, sizeof(best), "BEST --");
    }
    pl_draw_text_shadowed(best, x, y + 72, 20, record->cleared ? PAPER : MUTED, 2, BLACK);
    hud_format_time(stage->par_seconds, time_text, (int)sizeof(time_text));
    char par[32];
    snprintf(par, sizeof(par), "PAR %s", time_text);
    pl_draw_text_shadowed(par, x, y + 100, 10, MUTED, 1, BLACK);

    const bool sealed = record->cleared && record->best_time <= stage->par_seconds;
    hud_draw_seal((Vector2)
    {
        rect.x + rect.width - 34.0f, rect.y + 34.0f
    }
    , 18.0f, sealed);

    const int charms = stages_count_glyph(stage_index, '*');
    for (int charm = 0; charm < charms; ++charm)
    {
        hud_draw_charm_icon((Vector2)
        {
            rect.x + rect.width - 26.0f - (float)charm * 20.0f,
                                       rect.y + rect.height - 22.0f
                                       }
                                       ,
                            1.0f, charm < record->best_charms);
    }
}

void screens_draw_select(game_t *const game)
{
    const theme_t *const theme = background_theme(stages_get(game->select_cursor)->district);
    background_draw(game, 0.0f);
    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, with_alpha(INK, 0.35f));

    pl_draw_text_centered("CHOOSE A COURTYARD", VIRTUAL_WIDTH / 2, 30, 40, PAPER, 3, INK);
    for (int district = 0; district < DISTRICT_COUNT; ++district)
    {
        const Rectangle first = card_rect(district * SELECT_COLUMNS);
        pl_draw_text_shadowed(stages_district_name(district), (int)first.x, (int)first.y - 26, 20,
                              background_theme(district)->accent, 2, INK);
    }
    for (int stage = 0; stage < STAGE_COUNT; ++stage)
    {
        draw_card(game, stage);
    }

    const stage_def_t *const stage = stages_get(game->select_cursor);
    pl_draw_text_centered(stage->hint, VIRTUAL_WIDTH / 2, VIRTUAL_HEIGHT - 48, 20,
                          with_alpha(theme->accent, 0.9f), 2, INK);
    pl_draw_text_right_aligned(game->save.unlock_all ? "F2: all unlocked"
                                                     : "Enter: play   Esc: back",
                               VIRTUAL_WIDTH - 20, VIRTUAL_HEIGHT - 22, 10, MUTED, 1, INK);
}

/* ========================================================================== */
/* Pause                                                                      */
/* ========================================================================== */

void screens_update_pause(game_t *const game)
{
    menu_navigate(game, &game->pause_selection, PAUSE_ITEM_COUNT);
    if (input_pressed(game, INPUT_BUTTON_PAUSE) || input_pressed(game, INPUT_BUTTON_BACK))
    {
        game->paused = false;
        audio_play(game, SFX_MENU_BACK, 0.0f);
        return;
    }
    if (!input_pressed(game, INPUT_BUTTON_CONFIRM))
    {
        return;
    }
    audio_play(game, SFX_MENU_CONFIRM, 0.0f);
    switch (game->pause_selection)
    {
    case 0:
        game->paused = false;
        break;
    case 1:
        game->paused = false;
        level_restart_attempt(game);
        break;
    case 2:
        game->select_cursor = game->level.stage_index;
        entity_clear_all(game);
        game_set_screen(game, GAME_SCREEN_SELECT);
        break;
    default:
        game_return_to_title(game);
        break;
    }
}

void screens_draw_pause(const game_t *const game)
{
    const theme_t *const theme = background_theme(game->level.district);
    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, with_alpha(INK, 0.55f));
    const Rectangle panel =
    {
        (float)VIRTUAL_WIDTH * 0.5f - 200.0f, 210.0f, 400.0f, 300.0f
    }
    ;
    draw_panel(panel, theme->accent);
    pl_draw_text_centered("PAUSED", VIRTUAL_WIDTH / 2, 232, 40, PAPER, 3, BLACK);
    draw_menu(pause_items, PAUSE_ITEM_COUNT, game->pause_selection, VIRTUAL_WIDTH / 2, 300, 50,
              theme->accent, game->time);
}

/* ========================================================================== */
/* Clear card                                                                 */
/* ========================================================================== */

void screens_update_clear(game_t *const game, const float delta_seconds)
{
    (void)delta_seconds;
    if (game->screen_time < 0.4f)
    {
        return; /* let the card land before it takes input */
    }
    if (input_pressed(game, INPUT_BUTTON_LEFT))
    {
        game->clear_selection = wrap_index(game->clear_selection - 1, CLEAR_ITEM_COUNT);
        audio_play(game, SFX_MENU_MOVE, 0.0f);
    }
    if (input_pressed(game, INPUT_BUTTON_RIGHT))
    {
        game->clear_selection = wrap_index(game->clear_selection + 1, CLEAR_ITEM_COUNT);
        audio_play(game, SFX_MENU_MOVE, 0.0f);
    }
    if (input_pressed(game, INPUT_BUTTON_RESTART))
    {
        game->clear_selection = 1;
        game_start_stage(game, game->clear.stage_index);
        return;
    }
    if (input_pressed(game, INPUT_BUTTON_BACK))
    {
        game->select_cursor = game->clear.stage_index;
        entity_clear_all(game);
        game_set_screen(game, GAME_SCREEN_SELECT);
        return;
    }
    if (!input_pressed(game, INPUT_BUTTON_CONFIRM))
    {
        return;
    }
    audio_play(game, SFX_MENU_CONFIRM, 0.0f);
    switch (game->clear_selection)
    {
    case 0:
        if (game->clear.stage_index + 1 >= STAGE_COUNT)
        {
            entity_clear_all(game);
            game_set_screen(game, GAME_SCREEN_ENDING);
        }
        else
        {
            game_start_stage(game, game->clear.stage_index + 1);
        }
        break;
    case 1:
        game_start_stage(game, game->clear.stage_index);
        break;
    default:
        game->select_cursor = game->clear.stage_index;
        entity_clear_all(game);
        game_set_screen(game, GAME_SCREEN_SELECT);
        break;
    }
}

void screens_draw_clear(const game_t *const game)
{
    const clear_report_t *const report = &game->clear;
    const stage_def_t *const stage = stages_get(report->stage_index);
    const theme_t *const theme = background_theme(stage->district);
    const float slide = fminf(1.0f, game->screen_time * 4.0f);
    const float eased = 1.0f - (1.0f - slide) * (1.0f - slide);

    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, with_alpha(INK, 0.45f * eased));
    const Rectangle panel =
    {
        (float)VIRTUAL_WIDTH * 0.5f - 290.0f, 150.0f + (1.0f - eased) * 60.0f,
                              580.0f, 400.0f
                              }
                              ;
    draw_panel(panel, theme->accent);

    const int center = VIRTUAL_WIDTH / 2;
    const int top = (int)panel.y;
    pl_draw_text_centered("COURTYARD CLEAR", center, top + 22, 40, PAPER, 3, BLACK);
    char code[16];
    stages_code(report->stage_index, code, (int)sizeof(code));
    char heading[96];
    snprintf(heading, sizeof(heading), "%s  %s", code, stage->name);
    pl_draw_text_centered(heading, center, top + 70, 20, theme->accent, 2, BLACK);

    char time_text[16];
    char line[64];
    hud_format_time(report->time, time_text, (int)sizeof(time_text));
    pl_draw_text_centered(time_text, center, top + 104, 60, PAPER, 3, BLACK);
    if (report->new_best)
    {
        const float pulse = 0.6f + 0.4f * sinf(game->time * 8.0f);
        pl_draw_text_centered("NEW BEST", center, top + 170, 20, with_alpha(VERMILION, pulse), 2,
                              BLACK);
    }
    else
    {
        hud_format_time(report->best_time, time_text, (int)sizeof(time_text));
        snprintf(line, sizeof(line), "best %s", time_text);
        pl_draw_text_centered(line, center, top + 170, 20, MUTED, 2, BLACK);
    }

    /* Seal, charms, falls. */
    const float row_y = (float)top + 232.0f;
    hud_draw_seal((Vector2)
    {
        (float)center - 170.0f, row_y + 12.0f
    }
    , 22.0f, report->par_beaten);
    hud_format_time(stage->par_seconds, time_text, (int)sizeof(time_text));
    snprintf(line, sizeof(line), "par %s", time_text);
    pl_draw_text_centered(line, center - 170, (int)row_y + 42, 10, MUTED, 1, BLACK);

    for (int charm = 0; charm < report->charm_total; ++charm)
    {
        const float offset = ((float)charm - (float)(report->charm_total - 1) * 0.5f) * 24.0f;
        hud_draw_charm_icon((Vector2)
        {
            (float)center + offset, row_y + 12.0f
        }
        , 1.4f,
                            charm < report->charms);
    }
    snprintf(line, sizeof(line), "charms %d/%d", report->charms, report->charm_total);
    pl_draw_text_centered(line, center, (int)row_y + 42, 10, MUTED, 1, BLACK);

    snprintf(line, sizeof(line), "%d", report->deaths);
    pl_draw_text_centered(line, center + 170, (int)row_y, 30, PAPER, 2, BLACK);
    pl_draw_text_centered("falls", center + 170, (int)row_y + 42, 10, MUTED, 1, BLACK);

    /* Buttons. */
    for (int item = 0; item < CLEAR_ITEM_COUNT; ++item)
    {
        const bool chosen = item == game->clear_selection;
        const int x = center + (item - 1) * 170;
        const char *const label =
            (item == 0 && report->stage_index + 1 >= STAGE_COUNT) ? "FINISH" : clear_items[item];
        const Rectangle button =
        {
            (float)x - 70.0f, (float)top + 318.0f, 140.0f, 50.0f
        }
        ;
        DrawRectangleRounded(button, 0.3f, 8, chosen ? theme->accent : with_alpha(PAPER, 0.12f));
        pl_draw_text_centered(label, x, top + 332, 20, chosen ? INK : PAPER, 0, BLANK);
    }
}

/* ========================================================================== */
/* Ending                                                                     */
/* ========================================================================== */

void screens_update_ending(game_t *const game, const float delta_seconds)
{
    background_prepare(game, 2);
    player_animate_figure(&game->title_courier, delta_seconds);
    if (game->screen_time > 1.0f &&
        (input_pressed(game, INPUT_BUTTON_CONFIRM) || input_pressed(game, INPUT_BUTTON_BACK)))
    {
        audio_play(game, SFX_MENU_CONFIRM, 0.0f);
        game_return_to_title(game);
    }
}

void screens_draw_ending(game_t *const game)
{
    const theme_t *const theme = background_theme(2);
    background_draw(game, 0.0f);
    draw_roofline(theme, 590.0f);
    render_draw_courier(game, &game->title_courier);

    /* A ring of lit lanterns along the roof. */
    for (int index = 0; index < 12; ++index)
    {
        const float x = 80.0f + (float)index * 100.0f;
        const float sway = sinf(game->time * 1.5f + (float)index) * 3.0f;
        hud_draw_lantern_icon((Vector2)
        {
            x + sway, 560.0f
        }
        , 1.6f, true);
    }

    float total = 0.0f;
    int seals = 0;
    int charms = 0;
    int charm_total = 0;
    for (int stage = 0; stage < STAGE_COUNT; ++stage)
    {
        const stage_record_t *const record = &game->save.stages[stage];
        total += record->best_time;
        charms += record->best_charms;
        charm_total += stages_count_glyph(stage, '*');
        if (record->cleared && record->best_time <= stages_get(stage)->par_seconds)
        {
            ++seals;
        }
    }

    const float fade_in = fminf(1.0f, game->screen_time * 0.7f);
    pl_draw_text_centered("EVERY LANTERN BURNS AGAIN", VIRTUAL_WIDTH / 2, 120, 50,
                          with_alpha(PAPER, fade_in), 4, INK);
    pl_draw_text_centered("The castle wakes to a sky full of light,", VIRTUAL_WIDTH / 2, 200, 20,
                          with_alpha(PAPER, fade_in), 2, INK);
    pl_draw_text_centered("and nobody saw the courier come or go.", VIRTUAL_WIDTH / 2, 228, 20,
                          with_alpha(PAPER, fade_in), 2, INK);

    char time_text[16];
    char line[96];
    hud_format_time(total, time_text, (int)sizeof(time_text));
    snprintf(line, sizeof(line), "Total of best times  %s", time_text);
    pl_draw_text_centered(line, VIRTUAL_WIDTH / 2, 300, 30, with_alpha(theme->accent, fade_in), 3,
                          INK);
    snprintf(line, sizeof(line), "Moon seals %d / %d      Jade charms %d / %d", seals, STAGE_COUNT,
             charms, charm_total);
    pl_draw_text_centered(line, VIRTUAL_WIDTH / 2, 346, 20, with_alpha(PAPER, fade_in), 2, INK);

    if (game->screen_time > 1.0f)
    {
        const float pulse = 0.5f + 0.5f * sinf(game->time * 3.0f);
        pl_draw_text_centered("Press Enter", VIRTUAL_WIDTH / 2, 420, 20, with_alpha(MUTED, pulse),
                              2, INK);
    }
}
