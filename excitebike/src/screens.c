/*
 * screens.c
 * ----------------------------------------------------------------------------
 * Menus and cards (see screens.h).
 * ----------------------------------------------------------------------------
 */

#include "screens.h"

#include <math.h>
#include <stdio.h>

#include "petelib_text.h"

#include "audio.h"
#include "background.h"
#include "editor.h"
#include "game.h"
#include "hud.h"
#include "race.h"
#include "render.h"
#include "roster.h"
#include "save.h"
#include "tracks.h"

static const Color INK =
{
    14, 12, 20, 255
}
;
static const Color PAPER =
{
    244, 238, 226, 255
}
;
static const Color MUTED =
{
    160, 156, 170, 255
}
;
static const Color MENU_GOLD =
{
    255, 210, 90, 255
}
;
static const Color MENU_ORANGE =
{
    245, 130, 50, 255
}
;
static const Color PANEL =
{
    18, 16, 26, 230
}
;
static const Color EDGE =
{
    96, 90, 110, 255
}
;
static const Color LOCKED =
{
    110, 104, 118, 255
}
;

#define TITLE_ITEMS 5
#define PAUSE_ITEMS 3

static const char *const title_items[TITLE_ITEMS] =
{
    "CHAMPIONSHIP", "TIME TRIAL", "TRACK EDITOR",
                                                      "HOW TO RIDE", "QUIT"
                                                      }
                                                      ;

/* ========================================================================== */
/* Shared pieces                                                              */
/* ========================================================================== */

static int wrap_index(const int value, const int count)
{
    return ((value % count) + count) % count;
}

static void menu_sound(game_t *const game, const sfx_id_t sfx)
{
    audio_play(game, sfx, 0.0f);
}

static void dev_unlock_toggle(game_t *const game)
{
    if (!game->headless && IsKeyPressed(KEY_F2))
    {
        game->save.unlock_all = !game->save.unlock_all;
        menu_sound(game, SFX_MENU_CONFIRM);
    }
}

/* A strip of ground under a scrolling sky, for menu backdrops. */
static void draw_scenic_backdrop(const game_t *const game, const int venue_index,
                                 const float scroll)
{
    background_draw_sky(game, scroll, 0.0f);
    const venue_def_t *const venue = tracks_venue(venue_index);
    DrawRectangleRec((Rectangle)
    {
        0.0f, TRACK_SCREEN_Y, (float)VIRTUAL_WIDTH, 140.0f
    }
    ,
                     venue->soil_top);
    for (int stripe = 0; stripe < 3; ++stripe)
    {
        DrawRectangleRec((Rectangle)
        {
            0.0f, TRACK_SCREEN_Y + 48.0f + (float)stripe * 44.0f - 48.0f,
                                      (float)VIRTUAL_WIDTH, 2.0f
                                      }
                                      ,
                         render_shade(venue->soil_groove, 0.85f));
    }
    DrawRectangleRec((Rectangle)
    {
        0.0f, TRACK_SCREEN_Y + 140.0f, (float)VIRTUAL_WIDTH,
                                  (float)VIRTUAL_HEIGHT - TRACK_SCREEN_Y - 140.0f
                                  }
                                  ,
                     venue->soil_face);
    DrawRectangleGradientV(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, (Color)
    {
        0, 0, 0, 0
    }
    ,
                           (Color)
                           {
                               0, 0, 0, 120
                           }
                           );
}

static void draw_menu_list(const char *const *const items, const int count, const int selection,
                           const int center_x, const int top, const float time)
{
    for (int index = 0; index < count; ++index)
    {
        const bool selected = index == selection;
        const int y = top + index * 46;
        if (selected)
        {
            const float pulse = 0.5f + 0.5f * sinf(time * 6.0f);
            const int width = MeasureText(items[index], 30) + 60;
            DrawRectangleRounded(
                (Rectangle)
                {
                    (float)(center_x - width / 2), (float)(y - 6), (float)width, 42.0f
                }
                ,
                0.4f, 6, render_with_alpha(MENU_ORANGE, 0.25f + 0.2f * pulse));
        }
        pl_draw_text_centered(items[index], center_x, y, 30, selected ? PAPER : MUTED, 2, INK);
    }
}

static void draw_prompt(const game_t *const game, const char *const keyboard, const char *const pad)
{
    pl_draw_text_centered(game->input.using_gamepad ? pad : keyboard, VIRTUAL_WIDTH / 2,
                          VIRTUAL_HEIGHT - 40, 18, MUTED, 2, INK);
}

static void draw_color_chip(const int roster_id, const float x, const float y)
{
    const roster_entry_t *const entry = roster_get(roster_id);
    DrawRectangleRounded((Rectangle)
    {
        x, y, 22.0f, 22.0f
    }
    , 0.3f, 4, entry->jersey);
    DrawRectangleRounded((Rectangle)
    {
        x + 4.0f, y + 12.0f, 14.0f, 6.0f
    }
    , 0.3f, 4, entry->pants);
}

/* ========================================================================== */
/* Title                                                                      */
/* ========================================================================== */

void screens_init(game_t *const game)
{
    game->title_selection = 0;
    game->cup_cursor = 0;
    game->track_cursor = 0;
}

void screens_update_title(game_t *const game, const float delta_seconds)
{
    (void)delta_seconds;
    dev_unlock_toggle(game);
    if (game->show_controls)
    {
        if (input_pressed(game, INPUT_BUTTON_CONFIRM) || input_pressed(game, INPUT_BUTTON_BACK))
        {
            game->show_controls = false;
            menu_sound(game, SFX_MENU_BACK);
        }
        return;
    }
    if (input_pressed(game, INPUT_BUTTON_UP))
    {
        game->title_selection = wrap_index(game->title_selection - 1, TITLE_ITEMS);
        menu_sound(game, SFX_MENU_MOVE);
    }
    if (input_pressed(game, INPUT_BUTTON_DOWN))
    {
        game->title_selection = wrap_index(game->title_selection + 1, TITLE_ITEMS);
        menu_sound(game, SFX_MENU_MOVE);
    }
    if (input_pressed(game, INPUT_BUTTON_CONFIRM))
    {
        menu_sound(game, SFX_MENU_CONFIRM);
        switch (game->title_selection)
        {
        case 0:
            game_set_screen(game, GAME_SCREEN_CUP_SELECT);
            break;
        case 1:
            game_set_screen(game, GAME_SCREEN_TRACK_SELECT);
            break;
        case 2:
            editor_open_slots(game);
            break;
        case 3:
            game->show_controls = true;
            break;
        default:
            game->quit_requested = true;
            break;
        }
    }
}

static void draw_controls_panel(const game_t *const game)
{
    (void)game;
    const Rectangle panel =
    {
        190.0f, 110.0f, 900.0f, 500.0f
    }
    ;
    hud_draw_panel(panel, PANEL, EDGE);
    pl_draw_text_centered("HOW TO RIDE", VIRTUAL_WIDTH / 2, 130, 34, MENU_GOLD, 2, INK);
    /* Controls as a three column table (the font is proportional). */
    static const char *const controls[][3] =
    {
        {
            "THROTTLE", "Z / J / Space", "pad A or right trigger"
        }
        ,
        {
            "TURBO", "X / K / Shift", "pad X or right bumper"
        }
        ,
        {
            "LEAN", "Left / Right", "stick or d-pad"
        }
        ,
        {
            "CHANGE LANE", "Up / Down", "stick or d-pad"
        }
        ,
        {
            "PAUSE", "Esc / P", "Start"
        }
        ,
    }
    ;
    const int control_count = (int)(sizeof(controls) / sizeof(controls[0]));
    for (int row = 0; row < control_count; ++row)
    {
        const int y = 190 + row * 28;
        pl_draw_text_shadowed(controls[row][0], 230, y, 20, MENU_GOLD, 1, INK);
        pl_draw_text_shadowed(controls[row][1], 430, y, 20, PAPER, 1, INK);
        pl_draw_text_shadowed(controls[row][2], 650, y, 20, MUTED, 1, INK);
    }
    static const char *const lines[] =
    {
        "",
        "",
        "",
        "",
        "",
        "",
        "- Turbo is faster but heats the engine. Let it hit the red and it",
        "  cuts out for a few seconds. Air time and water cool it down.",
        "- In the air, lean to match the slope you will land on. A perfect",
        "  landing gives speed and cools the engine; a bad one throws you.",
        "- Hold Left on the ground for a wheelie: skim over ruts, but too",
        "  long and you loop out. Mud and water slow you; bales stop you.",
        "- Ram the back of another bike and you go down, not them.",
    }
    ;
    const int count = (int)(sizeof(lines) / sizeof(lines[0]));
    for (int index = 0; index < count; ++index)
    {
        pl_draw_text_shadowed(lines[index], 230, 190 + index * 28, 20, MUTED, 1, INK);
    }
    pl_draw_text_centered("press Enter to close", VIRTUAL_WIDTH / 2, 572, 18, MUTED, 1, INK);
}

void screens_draw_title(const game_t *const game)
{
    const float scroll = game->screen_time * 90.0f;
    draw_scenic_backdrop(game, 0, scroll);

    /* A rider wheelieing in place over the track. */
    rider_pose_t pose =
    {
        0
    }
    ;
    pose.wheelie = 0.35f + 0.12f * sinf(game->screen_time * 1.7f);
    pose.lean = -0.2f;
    pose.wheel_angle = game->screen_time * 30.0f;
    pose.alpha = 1.0f;
    pose.anim_time = game->screen_time;
    render_draw_rider_figure((Vector2)
    {
        860.0f, TRACK_SCREEN_Y + 92.0f
    }
    , &pose, ROSTER_PLAYER,
                             2.4f, WHITE);
    for (int clod = 0; clod < 24; ++clod)
    {
        const float t = fmodf(game->screen_time * 1.3f + (float)clod * 0.13f, 1.0f);
        const float x = 760.0f - t * 260.0f - background_hash(clod, 3) * 40.0f;
        const float y =
            TRACK_SCREEN_Y + 88.0f - sinf(t * 3.1f) * (60.0f + background_hash(clod, 5) * 50.0f);
        DrawRectangleV((Vector2)
        {
            x, y
        }
        , (Vector2)
        {
            5.0f, 5.0f
        }
        ,
                       render_with_alpha(tracks_venue(0)->soil_groove, 1.0f - t));
    }

    if (game->show_controls)
    {
        draw_controls_panel(game);
        return;
    }
    pl_draw_text_centered("ROOSTERTAIL", 400, 96, 92, MENU_ORANGE, 6, INK);
    pl_draw_text_centered("motocross on three lanes", 400, 196, 24, PAPER, 2, INK);
    draw_menu_list(title_items, TITLE_ITEMS, game->title_selection, 400, 256, game->screen_time);
    draw_prompt(game, "Up / Down to choose, Enter to confirm", "D-pad to choose, A to confirm");
}

/* ========================================================================== */
/* Championship picker                                                        */
/* ========================================================================== */

void screens_update_cup_select(game_t *const game, const float delta_seconds)
{
    (void)delta_seconds;
    dev_unlock_toggle(game);
    if (input_pressed(game, INPUT_BUTTON_LEFT))
    {
        game->cup_cursor = wrap_index(game->cup_cursor - 1, VENUE_COUNT);
        menu_sound(game, SFX_MENU_MOVE);
    }
    if (input_pressed(game, INPUT_BUTTON_RIGHT))
    {
        game->cup_cursor = wrap_index(game->cup_cursor + 1, VENUE_COUNT);
        menu_sound(game, SFX_MENU_MOVE);
    }
    if (input_pressed(game, INPUT_BUTTON_BACK))
    {
        menu_sound(game, SFX_MENU_BACK);
        game_set_screen(game, GAME_SCREEN_TITLE);
        return;
    }
    if (input_pressed(game, INPUT_BUTTON_CONFIRM))
    {
        if (save_venue_unlocked(&game->save, game->cup_cursor))
        {
            menu_sound(game, SFX_MENU_CONFIRM);
            game_start_cup(game, game->cup_cursor);
        }
        else
        {
            menu_sound(game, SFX_MENU_BACK);
        }
    }
}

static void draw_venue_thumbnail(const int venue_index, const Rectangle area)
{
    const venue_def_t *const venue = tracks_venue(venue_index);
    BeginScissorMode((int)area.x, (int)area.y, (int)area.width, (int)area.height);
    DrawRectangleGradientV((int)area.x, (int)area.y, (int)area.width, (int)(area.height * 0.7f),
                           venue->sky_top, venue->sky_bottom);
    const float ground_y = area.y + area.height * 0.7f;
    DrawRectangleRec((Rectangle)
    {
        area.x, ground_y, area.width, area.height * 0.3f
    }
    ,
                     venue->soil_top);
    DrawRectangleRec(
        (Rectangle)
        {
            area.x, ground_y + area.height * 0.22f, area.width, area.height * 0.08f
        }
        ,
        venue->soil_face);
    for (int hill = 0; hill < 6; ++hill)
    {
        const float x = area.x + (float)hill * area.width / 5.0f;
        const float h = 14.0f + background_hash(hill, venue_index * 7 + 1) * 34.0f;
        if (venue_index == 1)
        {
            render_fill_triangle((Vector2)
            {
                x, ground_y - h * 1.4f
            }
            ,
                                 (Vector2)
                                 {
                                     x - 14.0f, ground_y
                                 }
                                 , (Vector2)
                                 {
                                     x + 14.0f, ground_y
                                 }
                                 ,
                                 venue->mid_hills);
        }
        else
        {
            render_fill_quad((Vector2)
            {
                x - 20.0f, ground_y - h
            }
            ,
                             (Vector2)
                             {
                                 x + 20.0f, ground_y - h
                             }
                             , (Vector2)
                             {
                                 x + 34.0f, ground_y
                             }
                             ,
                             (Vector2)
                             {
                                 x - 34.0f, ground_y
                             }
                             , venue->mid_hills);
        }
    }
    const Vector2 sky_body =
    {
        area.x + area.width * 0.75f, area.y + area.height * 0.25f
    }
    ;
    DrawCircleV(sky_body, venue_index == 2 ? 10.0f : 18.0f, venue->celestial);
    EndScissorMode();
}

void screens_draw_cup_select(const game_t *const game)
{
    draw_scenic_backdrop(game, game->cup_cursor, game->screen_time * 40.0f);
    pl_draw_text_centered("CHAMPIONSHIP", VIRTUAL_WIDTH / 2, 70, 48, MENU_GOLD, 3, INK);
    pl_draw_text_centered(
        "three races per venue  -  points 10 7 5 3 2 1  -  top three unlocks the next",
        VIRTUAL_WIDTH / 2, 128, 18, PAPER, 2, INK);

    for (int venue_index = 0; venue_index < VENUE_COUNT; ++venue_index)
    {
        const venue_def_t *const venue = tracks_venue(venue_index);
        const bool selected = venue_index == game->cup_cursor;
        const bool unlocked = save_venue_unlocked(&game->save, venue_index);
        const Rectangle card =
        {
            110.0f + (float)venue_index * 360.0f,
                                 180.0f - (selected ? 10.0f : 0.0f), 340.0f, 420.0f
                                 }
                                 ;
        hud_draw_panel(card, PANEL, selected ? MENU_ORANGE : EDGE);
        draw_venue_thumbnail(
            venue_index, (Rectangle)
            {
                card.x + 14.0f, card.y + 14.0f, card.width - 28.0f, 150.0f
            }
            );
        pl_draw_text_shadowed(venue->name, (int)card.x + 20, (int)card.y + 180, 30,
                              unlocked ? PAPER : LOCKED, 2, INK);
        pl_draw_text_shadowed(venue->subtitle, (int)card.x + 20, (int)card.y + 216, 18, MUTED, 1,
                              INK);
        for (int race = 0; race < TRACKS_PER_VENUE; ++race)
        {
            const track_def_t *const def = tracks_get(venue_index * TRACKS_PER_VENUE + race);
            char line[64];
            snprintf(line, sizeof(line), "%d. %s", race + 1, def != NULL ? def->name : "?");
            pl_draw_text_shadowed(line, (int)card.x + 24, (int)card.y + 256 + race * 28, 20,
                                  unlocked ? PAPER : LOCKED, 1, INK);
        }
        char best[64];
        const int place = game->save.cup_best_place[venue_index];
        if (!unlocked)
        {
            snprintf(best, sizeof(best), "Locked: podium at %s first",
                     tracks_venue(venue_index - 1)->name);
        }
        else if (place > 0)
        {
            snprintf(best, sizeof(best), "Best finish: %s", race_ordinal(place));
        }
        else
        {
            snprintf(best, sizeof(best), "Not raced yet");
        }
        pl_draw_text_shadowed(best, (int)card.x + 20, (int)card.y + 376, 20,
                              place == 1 ? MENU_GOLD : (unlocked ? MUTED : LOCKED), 1, INK);
    }
    draw_prompt(game, "Left / Right to choose, Enter to race, Esc to go back",
                "D-pad to choose, A to race, B to go back");
}

/* ========================================================================== */
/* Time trial picker                                                          */
/* ========================================================================== */

void screens_update_track_select(game_t *const game, const float delta_seconds)
{
    (void)delta_seconds;
    dev_unlock_toggle(game);
    int venue_index = game->track_cursor / TRACKS_PER_VENUE;
    int row = game->track_cursor % TRACKS_PER_VENUE;
    bool moved = false;
    if (input_pressed(game, INPUT_BUTTON_LEFT))
    {
        venue_index = wrap_index(venue_index - 1, VENUE_COUNT);
        moved = true;
    }
    if (input_pressed(game, INPUT_BUTTON_RIGHT))
    {
        venue_index = wrap_index(venue_index + 1, VENUE_COUNT);
        moved = true;
    }
    if (input_pressed(game, INPUT_BUTTON_UP))
    {
        row = wrap_index(row - 1, TRACKS_PER_VENUE);
        moved = true;
    }
    if (input_pressed(game, INPUT_BUTTON_DOWN))
    {
        row = wrap_index(row + 1, TRACKS_PER_VENUE);
        moved = true;
    }
    if (moved)
    {
        game->track_cursor = venue_index * TRACKS_PER_VENUE + row;
        menu_sound(game, SFX_MENU_MOVE);
    }
    if (input_pressed(game, INPUT_BUTTON_BACK))
    {
        menu_sound(game, SFX_MENU_BACK);
        game_set_screen(game, GAME_SCREEN_TITLE);
        return;
    }
    if (input_pressed(game, INPUT_BUTTON_CONFIRM))
    {
        if (save_venue_unlocked(&game->save, venue_index))
        {
            menu_sound(game, SFX_MENU_CONFIRM);
            game_start_time_trial(game, game->track_cursor);
        }
        else
        {
            menu_sound(game, SFX_MENU_BACK);
        }
    }
}

void screens_draw_track_select(const game_t *const game)
{
    const int cursor_venue = game->track_cursor / TRACKS_PER_VENUE;
    draw_scenic_backdrop(game, cursor_venue, game->screen_time * 40.0f);
    pl_draw_text_centered("TIME TRIAL", VIRTUAL_WIDTH / 2, 70, 48, MENU_GOLD, 3, INK);
    pl_draw_text_centered("ride alone, three laps, beat your best", VIRTUAL_WIDTH / 2, 128, 18,
                          PAPER, 2, INK);

    for (int venue_index = 0; venue_index < VENUE_COUNT; ++venue_index)
    {
        const venue_def_t *const venue = tracks_venue(venue_index);
        const bool unlocked = save_venue_unlocked(&game->save, venue_index);
        const float left = 110.0f + (float)venue_index * 360.0f;
        pl_draw_text_shadowed(venue->name, (int)left + 10, 176, 26, unlocked ? PAPER : LOCKED, 2,
                              INK);
        for (int row = 0; row < TRACKS_PER_VENUE; ++row)
        {
            const int index = venue_index * TRACKS_PER_VENUE + row;
            const track_def_t *const def = tracks_get(index);
            const bool selected = index == game->track_cursor;
            const Rectangle card =
            {
                left, 214.0f + (float)row * 124.0f, 340.0f, 112.0f
            }
            ;
            hud_draw_panel(card, PANEL, selected ? MENU_ORANGE : EDGE);
            pl_draw_text_shadowed(def != NULL ? def->name : "?", (int)card.x + 16, (int)card.y + 12,
                                  24, unlocked ? PAPER : LOCKED, 2, INK);
            pl_draw_text_shadowed(def != NULL ? def->blurb : "", (int)card.x + 16, (int)card.y + 42,
                                  16, MUTED, 1, INK);
            char lap[24];
            char total[24];
            char line[80];
            if (game->save.best_lap[index] > 0.0f)
            {
                hud_format_time(game->save.best_lap[index], lap, sizeof(lap));
            }
            else
            {
                snprintf(lap, sizeof(lap), "--");
            }
            if (game->save.best_time[index] > 0.0f)
            {
                hud_format_time(game->save.best_time[index], total, sizeof(total));
            }
            else
            {
                snprintf(total, sizeof(total), "--");
            }
            snprintf(line, sizeof(line), "best lap %s   best run %s", lap, total);
            pl_draw_text_shadowed(unlocked ? line : "locked", (int)card.x + 16, (int)card.y + 76,
                                  18, unlocked ? MENU_GOLD : LOCKED, 1, INK);
        }
    }
    draw_prompt(game, "Arrows to choose, Enter to ride, Esc to go back",
                "D-pad to choose, A to ride, B to go back");
}

/* ========================================================================== */
/* Pause                                                                      */
/* ========================================================================== */

void screens_update_pause(game_t *const game)
{
    if (input_pressed(game, INPUT_BUTTON_PAUSE) || input_pressed(game, INPUT_BUTTON_BACK))
    {
        game->paused = false;
        menu_sound(game, SFX_MENU_BACK);
        return;
    }
    if (input_pressed(game, INPUT_BUTTON_UP))
    {
        game->pause_selection = wrap_index(game->pause_selection - 1, PAUSE_ITEMS);
        menu_sound(game, SFX_MENU_MOVE);
    }
    if (input_pressed(game, INPUT_BUTTON_DOWN))
    {
        game->pause_selection = wrap_index(game->pause_selection + 1, PAUSE_ITEMS);
        menu_sound(game, SFX_MENU_MOVE);
    }
    if (input_pressed(game, INPUT_BUTTON_CONFIRM))
    {
        menu_sound(game, SFX_MENU_CONFIRM);
        switch (game->pause_selection)
        {
        case 0:
            game->paused = false;
            break;
        case 1:
            game_restart_race(game);
            break;
        default:
            if (game->editor.testing)
            {
                editor_return_from_ride(game);
            }
            else
            {
                game_return_to_title(game);
            }
            break;
        }
    }
}

void screens_draw_pause(const game_t *const game)
{
    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, (Color)
    {
        0, 0, 0, 140
    }
    );
    hud_draw_panel((Rectangle)
    {
        440.0f, 200.0f, 400.0f, 260.0f
    }
    , PANEL, EDGE);
    pl_draw_text_centered("PAUSED", VIRTUAL_WIDTH / 2, 222, 40, MENU_GOLD, 2, INK);
    const char *const pause_items[PAUSE_ITEMS] =
    {
        "RESUME", game->race.practice ? "RIDE AGAIN" : "RESTART RACE",
        game->editor.testing ? "BACK TO EDITOR" : "QUIT TO TITLE"
    }
    ;
    draw_menu_list(pause_items, PAUSE_ITEMS, game->pause_selection, VIRTUAL_WIDTH / 2, 292,
                   game->time);
}

/* ========================================================================== */
/* Results                                                                    */
/* ========================================================================== */

static int results_option_count(const game_t *const game)
{
    return game->race.time_trial || game->editor.testing ? 2 : 1;
}

void screens_update_results(game_t *const game, const float delta_seconds)
{
    (void)delta_seconds;
    if (game->screen_time < 0.4f)
    {
        return;
    }
    const int options = results_option_count(game);
    if (input_pressed(game, INPUT_BUTTON_LEFT) || input_pressed(game, INPUT_BUTTON_UP))
    {
        game->results_selection = wrap_index(game->results_selection - 1, options);
        menu_sound(game, SFX_MENU_MOVE);
    }
    if (input_pressed(game, INPUT_BUTTON_RIGHT) || input_pressed(game, INPUT_BUTTON_DOWN))
    {
        game->results_selection = wrap_index(game->results_selection + 1, options);
        menu_sound(game, SFX_MENU_MOVE);
    }
    if (input_pressed(game, INPUT_BUTTON_CONFIRM))
    {
        menu_sound(game, SFX_MENU_CONFIRM);
        if (game->results_selection == 1)
        {
            game_restart_race(game);
        }
        else
        {
            game_results_continue(game);
        }
    }
}

void screens_draw_results(const game_t *const game)
{
    const race_state_t *const race = &game->race;
    const track_def_t *const def = tracks_get(race->track_index);
    const float slide = fminf(1.0f, game->screen_time * 4.0f);
    const float top = 100.0f + (1.0f - slide) * 60.0f;
    const Rectangle panel =
    {
        250.0f, top, 780.0f, 500.0f
    }
    ;
    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT,
                  (Color)
                  {
                      0, 0, 0, (unsigned char)(110.0f * slide)
                  }
                  );
    hud_draw_panel(panel, PANEL, EDGE);

    char title[96];
    snprintf(title, sizeof(title), "%s  -  %s", def != NULL ? def->name : "?",
             race->practice ? "PRACTICE" : (race->time_trial ? "TIME TRIAL" : "RESULTS"));
    pl_draw_text_centered(title, VIRTUAL_WIDTH / 2, (int)top + 18, 32, MENU_GOLD, 2, INK);

    const int header_y = (int)top + 70;
    pl_draw_text_shadowed("POS", 280, header_y, 16, MUTED, 1, INK);
    pl_draw_text_shadowed("RIDER", 380, header_y, 16, MUTED, 1, INK);
    pl_draw_text_shadowed("TIME", 650, header_y, 16, MUTED, 1, INK);
    pl_draw_text_shadowed("BEST LAP", 780, header_y, 16, MUTED, 1, INK);
    if (game->cup.active)
    {
        pl_draw_text_shadowed("PTS", 930, header_y, 16, MUTED, 1, INK);
    }

    const float winner_time = race->results[0].time;
    for (int index = 0; index < race->rider_count; ++index)
    {
        const race_result_t *const result = &race->results[index];
        const roster_entry_t *const entry = roster_get(result->roster_id);
        const int y = header_y + 34 + index * 46;
        const bool player = result->roster_id == ROSTER_PLAYER;
        if (player)
        {
            DrawRectangleRounded((Rectangle)
            {
                266.0f, (float)y - 8.0f, 748.0f, 40.0f
            }
            , 0.3f, 6,
                                 render_with_alpha(MENU_ORANGE, 0.22f));
        }
        pl_draw_text_shadowed(race_ordinal(result->place), 280, y, 24,
                              result->place == 1 ? MENU_GOLD : PAPER, 2, INK);
        draw_color_chip(result->roster_id, 350.0f, (float)y);
        char name[64];
        snprintf(name, sizeof(name), "#%d %s", entry->number, entry->name);
        pl_draw_text_shadowed(name, 382, y + 2, 22, PAPER, 1, INK);

        char time_text[24];
        char cell[40];
        if (index == 0 || race->time_trial)
        {
            hud_format_time(result->time, time_text, sizeof(time_text));
            snprintf(cell, sizeof(cell), "%s", time_text);
        }
        else
        {
            hud_format_time(result->time - winner_time, time_text, sizeof(time_text));
            snprintf(cell, sizeof(cell), "+%s%s", time_text, result->finished ? "" : "*");
        }
        pl_draw_text_shadowed(cell, 650, y + 2, 22, PAPER, 1, INK);
        if (result->best_lap > 0.0f)
        {
            hud_format_time(result->best_lap, time_text, sizeof(time_text));
            pl_draw_text_shadowed(time_text, 780, y + 2, 22, MUTED, 1, INK);
        }
        if (game->cup.active)
        {
            snprintf(cell, sizeof(cell), "+%d", result->points);
            pl_draw_text_shadowed(cell, 930, y + 2, 22, MENU_GOLD, 1, INK);
        }
    }

    int note_y = header_y + 34 + race->rider_count * 46 + 10;
    if (race->new_best_lap)
    {
        pl_draw_text_centered("NEW BEST LAP!", VIRTUAL_WIDTH / 2, note_y, 24, MENU_GOLD, 2, INK);
        note_y += 32;
    }
    if (race->new_best_time)
    {
        pl_draw_text_centered("NEW BEST TIME TRIAL!", VIRTUAL_WIDTH / 2, note_y, 24, MENU_GOLD, 2,
                              INK);
    }
    for (int index = 0; index < race->rider_count; ++index)
    {
        if (!race->results[index].finished)
        {
            pl_draw_text_shadowed("* still riding: estimated", 280, (int)(top + panel.height) - 70,
                                  16, MUTED, 1, INK);
            break;
        }
    }

    static const char *const cup_options[] =
    {
        "CONTINUE"
    }
    ;
    static const char *const trial_options[] =
    {
        "CONTINUE", "RIDE AGAIN"
    }
    ;
    static const char *const editor_options[] =
    {
        "EDITOR", "RIDE AGAIN"
    }
    ;
    const char *const *const options =
        game->editor.testing ? editor_options : (race->time_trial ? trial_options : cup_options);
    const int count = results_option_count(game);
    for (int option = 0; option < count; ++option)
    {
        const bool selected = option == game->results_selection;
        const int x = VIRTUAL_WIDTH / 2 + (count == 1 ? 0 : (option == 0 ? -110 : 110));
        const int y = (int)(top + panel.height) - 44;
        if (selected)
        {
            const int width = MeasureText(options[option], 24) + 40;
            DrawRectangleRounded(
                (Rectangle)
                {
                    (float)(x - width / 2), (float)y - 6.0f, (float)width, 36.0f
                }
                , 0.4f,
                6, render_with_alpha(MENU_ORANGE, 0.35f));
        }
        pl_draw_text_centered(options[option], x, y, 24, selected ? PAPER : MUTED, 2, INK);
    }
}

/* ========================================================================== */
/* Standings                                                                  */
/* ========================================================================== */

void screens_update_standings(game_t *const game, const float delta_seconds)
{
    (void)delta_seconds;
    if (game->screen_time > 0.4f && input_pressed(game, INPUT_BUTTON_CONFIRM))
    {
        menu_sound(game, SFX_MENU_CONFIRM);
        game_standings_continue(game);
    }
}

void screens_draw_standings(const game_t *const game)
{
    const cup_state_t *const cup = &game->cup;
    const venue_def_t *const venue = tracks_venue(cup->venue);
    draw_scenic_backdrop(game, cup->venue, game->screen_time * 30.0f);
    const Rectangle panel =
    {
        290.0f, 90.0f, 700.0f, 540.0f
    }
    ;
    hud_draw_panel(panel, PANEL, EDGE);

    char title[96];
    snprintf(title, sizeof(title), "%s CUP STANDINGS", venue->name);
    pl_draw_text_centered(title, VIRTUAL_WIDTH / 2, 110, 34, MENU_GOLD, 2, INK);
    snprintf(title, sizeof(title), "after race %d of %d", cup->race_index + 1, TRACKS_PER_VENUE);
    pl_draw_text_centered(title, VIRTUAL_WIDTH / 2, 152, 20, MUTED, 1, INK);

    int table[ROSTER_COUNT];
    game_cup_table(game, table);
    for (int index = 0; index < ROSTER_COUNT; ++index)
    {
        const int id = table[index];
        const roster_entry_t *const entry = roster_get(id);
        const int y = 200 + index * 52;
        if (id == ROSTER_PLAYER)
        {
            DrawRectangleRounded((Rectangle)
            {
                310.0f, (float)y - 8.0f, 660.0f, 44.0f
            }
            , 0.3f, 6,
                                 render_with_alpha(MENU_ORANGE, 0.22f));
        }
        pl_draw_text_shadowed(race_ordinal(index + 1), 330, y, 26, index == 0 ? MENU_GOLD : PAPER,
                              2, INK);
        draw_color_chip(id, 410.0f, (float)y + 2.0f);
        char name[64];
        snprintf(name, sizeof(name), "#%d %s", entry->number, entry->name);
        pl_draw_text_shadowed(name, 444, y + 2, 24, PAPER, 1, INK);
        char points[32];
        snprintf(points, sizeof(points), "+%d", cup->last_points[id]);
        pl_draw_text_shadowed(points, 780, y + 4, 20, MUTED, 1, INK);
        snprintf(points, sizeof(points), "%d", cup->points[id]);
        pl_draw_text_right_aligned(points, 940, y, 28, MENU_GOLD, 2, INK);
    }

    char footer[96];
    if (cup->race_index + 1 < TRACKS_PER_VENUE)
    {
        const track_def_t *const next =
            tracks_get(cup->venue * TRACKS_PER_VENUE + cup->race_index + 1);
        snprintf(footer, sizeof(footer), "Next: %s  -  press Enter",
                 next != NULL ? next->name : "?");
    }
    else
    {
        snprintf(footer, sizeof(footer), "Final standings  -  press Enter");
    }
    pl_draw_text_centered(footer, VIRTUAL_WIDTH / 2, 576, 22, PAPER, 2, INK);
}

/* ========================================================================== */
/* Trophy                                                                     */
/* ========================================================================== */

void screens_update_trophy(game_t *const game, const float delta_seconds)
{
    (void)delta_seconds;
    if (game->screen_time > 0.8f && input_pressed(game, INPUT_BUTTON_CONFIRM))
    {
        menu_sound(game, SFX_MENU_CONFIRM);
        game_return_to_title(game);
    }
}

static void draw_cup_trophy(const Vector2 base, const float scale, const float time)
{
    const Color gold =
    {
        250, 200, 70, 255
    }
    ;
    const Color dark =
    {
        190, 140, 40, 255
    }
    ;
    DrawRectangleRec(
        (Rectangle)
        {
            base.x - 22.0f * scale, base.y - 10.0f * scale, 44.0f * scale, 10.0f * scale
        }
        ,
        dark);
    DrawRectangleRec(
        (Rectangle)
        {
            base.x - 6.0f * scale, base.y - 30.0f * scale, 12.0f * scale, 20.0f * scale
        }
        ,
        gold);
    DrawCircleSector((Vector2)
    {
        base.x, base.y - 52.0f * scale
    }
    , 26.0f * scale, 0.0f, 180.0f, 16,
                     gold);
    DrawRectangleRec(
        (Rectangle)
        {
            base.x - 26.0f * scale, base.y - 66.0f * scale, 52.0f * scale, 14.0f * scale
        }
        ,
        gold);
    DrawRing((Vector2)
    {
        base.x - 28.0f * scale, base.y - 54.0f * scale
    }
    , 8.0f * scale,
             12.0f * scale, 90.0f, 270.0f, 10, dark);
    DrawRing((Vector2)
    {
        base.x + 28.0f * scale, base.y - 54.0f * scale
    }
    , 8.0f * scale,
             12.0f * scale, -90.0f, 90.0f, 10, dark);
    const float glint = fmodf(time * 0.7f, 1.0f);
    DrawCircleV((Vector2)
    {
        base.x - 14.0f * scale + glint * 28.0f * scale, base.y - 58.0f * scale
    }
    ,
                3.0f * scale, (Color)
                {
                    255, 255, 230, 200
                }
                );
}

void screens_draw_trophy(const game_t *const game)
{
    const cup_state_t *const cup = &game->cup;
    const venue_def_t *const venue = tracks_venue(cup->venue);
    draw_scenic_backdrop(game, cup->venue, game->screen_time * 20.0f);

    int table[ROSTER_COUNT];
    game_cup_table(game, table);

    /* Podium: second, first, third. */
    static const int podium_order[3] =
    {
        1, 0, 2
    }
    ;
    static const float podium_heights[3] =
    {
        90.0f, 130.0f, 60.0f
    }
    ;
    for (int column = 0; column < 3; ++column)
    {
        const int place = podium_order[column];
        const float center = 440.0f + (float)column * 200.0f;
        const float height = podium_heights[column];
        const float base_y = 600.0f;
        DrawRectangleRec((Rectangle)
        {
            center - 90.0f, base_y - height, 180.0f, height
        }
        ,
                         (Color)
                         {
                             236, 232, 224, 255
                         }
                         );
        DrawRectangleRec((Rectangle)
        {
            center - 90.0f, base_y - height, 180.0f, 8.0f
        }
        ,
                         (Color)
                         {
                             255, 255, 255, 255
                         }
                         );
        pl_draw_text_centered(race_ordinal(place + 1), (int)center, (int)(base_y - height + 24.0f),
                              36, (Color)
                              {
                                  60, 56, 70, 255
                              }
                              , 0, INK);
        rider_pose_t pose =
        {
            0
        }
        ;
        pose.alpha = 1.0f;
        pose.anim_time = game->screen_time;
        pose.wheelie = place == 0 ? 0.25f + 0.1f * sinf(game->screen_time * 2.0f) : 0.0f;
        pose.lean = place == 0 ? -0.5f : 0.0f;
        render_draw_rider_figure((Vector2)
        {
            center, base_y - height
        }
        , &pose, table[place], 1.9f,
                                 WHITE);
    }
    if (cup->final_place == 1)
    {
        draw_cup_trophy((Vector2)
        {
            640.0f, 336.0f
        }
        , 1.0f, game->screen_time);
    }

    char headline[96];
    if (cup->final_place == 1)
    {
        snprintf(headline, sizeof(headline), "%s CUP CHAMPION!", venue->name);
    }
    else
    {
        snprintf(headline, sizeof(headline), "You finished the %s Cup %s", venue->name,
                 race_ordinal(cup->final_place));
    }
    pl_draw_text_centered(headline, VIRTUAL_WIDTH / 2, 90, 46,
                          cup->final_place == 1 ? MENU_GOLD : PAPER, 3, INK);
    char line[96];
    snprintf(line, sizeof(line), "%d points", cup->points[ROSTER_PLAYER]);
    pl_draw_text_centered(line, VIRTUAL_WIDTH / 2, 148, 24, PAPER, 2, INK);
    if (cup->unlocked_next)
    {
        snprintf(line, sizeof(line), "%s is now open!", tracks_venue(cup->venue + 1)->name);
        pl_draw_text_centered(line, VIRTUAL_WIDTH / 2, 186, 26, MENU_ORANGE, 2, INK);
    }
    else if (cup->final_place > 3 && cup->venue + 1 < VENUE_COUNT &&
             !save_venue_unlocked(&game->save, cup->venue + 1))
    {
        pl_draw_text_centered("Finish on the podium to open the next venue", VIRTUAL_WIDTH / 2, 186,
                              22, MUTED, 2, INK);
    }
    draw_prompt(game, "Enter to return to the title", "A to return to the title");
}
