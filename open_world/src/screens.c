/*
 * screens.c
 * ----------------------------------------------------------------------------
 * Title, pause, map, shop, death and ending (see screens.h).
 * ----------------------------------------------------------------------------
 */

#include "screens.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "raymath.h"

#include "audio.h"
#include "crowd.h"
#include "game.h"
#include "netgame.h"
#include "human.h"
#include "interior.h"
#include "mission.h"
#include "player.h"
#include "save.h"
#include "turf.h"
#include "weapon.h"

/* ========================================================================== */
/* Shared                                                                     */
/* ========================================================================== */

static Color fade(const Color color, const float alpha)
{
    const float a = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
    return CLITERAL(Color)
    {
        color.r, color.g, color.b, (unsigned char)((float)color.a * a)
    }
    ;
}

static void ui_rect(const float x, const float y, const float w, const float h, const Color color)
{
    const float s = render_ui_scale();
    DrawRectangleRec(CLITERAL(Rectangle)
    {
        x * s, y * s, w * s, h * s
    }
    , color);
}

/* Moves a menu cursor with up/down; returns true when it moved. */
static bool menu_navigate(game_t *const game, int *const selection, const int count)
{
    if (input_pressed(game, INPUT_BUTTON_UP))
    {
        *selection = (*selection + count - 1) % count;
        audio_play(game, SFX_MENU_MOVE, 0.0f);
        return true;
    }
    if (input_pressed(game, INPUT_BUTTON_DOWN))
    {
        *selection = (*selection + 1) % count;
        audio_play(game, SFX_MENU_MOVE, 0.0f);
        return true;
    }
    return false;
}

/* Mouse hover over a list of rows; returns the hovered row or -1. */
static int menu_hover(const game_t *const game, const float x, const float y, const float width,
                      const float row_height, const int count)
{
    const Vector2 mouse = game->input.mouse_ui;
    if (mouse.x < x || mouse.x > x + width || mouse.y < y)
    {
        return -1;
    }
    const int row = (int)((mouse.y - y) / row_height);
    return row < count ? row : -1;
}

static void draw_menu(const char *const *items, const int count, const int selection,
                      const float cx, const float y, const bool *const disabled)
{
    for (int index = 0; index < count; ++index)
    {
        const bool selected = index == selection;
        const bool off = disabled != NULL && disabled[index];
        const Color color = off        ? CLITERAL(Color)
        {
            120, 120, 120, 200
        }
                            : selected ? CLITERAL(Color)
                            {
                                255, 210, 90, 255
                            }
                                       : CLITERAL(Color)
                                       {
                                           230, 230, 230, 230
                                       }
                                       ;
        if (selected)
        {
            ui_rect(cx - 170.0f, y + (float)index * 44.0f - 6.0f, 340.0f, 38.0f,
                    fade(BLACK, 0.45f));
        }
        hud_text_centered(items[index], cx, y + (float)index * 44.0f, 26.0f, color);
    }
}

static void draw_controls(const game_t *const game)
{
    const float width = render_ui_width();
    const float cx = width * 0.5f;
    ui_rect(cx - 360.0f, 120.0f, 720.0f, 480.0f, fade(BLACK, 0.82f));
    hud_text_centered("CONTROLS", cx, 136.0f, 32.0f, CLITERAL(Color)
    {
        255, 210, 90, 255
    }
    );
    static const char *const keyboard[][2] =
    {
        {
            "Move / drive", "W A S D"
        }
        ,
        {
            "Look", "Mouse"
        }
        ,
        {
            "Aim / fire", "Right / left mouse"
        }
        ,
        {
            "Sprint", "Left Shift"
        }
        ,
        {
            "Jump / handbrake", "Space"
        }
        ,
        {
            "Crouch", "C"
        }
        ,
        {
            "Reload", "R"
        }
        ,
        {
            "Weapons", "1-5, wheel, Q"
        }
        ,
        {
            "Enter / exit / talk / shop", "E"
        }
        ,
        {
            "Horn", "H"
        }
        ,
        {
            "Map", "M or Tab"
        }
        ,
        {
            "Pause", "Esc"
        }
        ,
        {
            "Debug overlay", "F1"
        }
        ,
        {
            "Fullscreen", "F11"
        }
        ,
    }
    ;
    static const char *const pad[][2] =
    {
        {
            "Move / steer", "Left stick"
        }
        ,
        {
            "Look", "Right stick"
        }
        ,
        {
            "Aim / fire", "LT / RT"
        }
        ,
        {
            "Sprint", "Left stick click"
        }
        ,
        {
            "Jump / handbrake", "A"
        }
        ,
        {
            "Crouch", "B"
        }
        ,
        {
            "Reload", "X"
        }
        ,
        {
            "Weapons", "LB / RB"
        }
        ,
        {
            "Enter / exit / talk / shop", "Y"
        }
        ,
        {
            "Horn", "Right stick click"
        }
        ,
        {
            "Map", "Back"
        }
        ,
        {
            "Pause", "Start"
        }
        ,
        {
            "Drive", "RT gas, LT brake"
        }
        ,
        {
            "", ""
        }
        ,
    }
    ;
    const bool gamepad = game->input.using_gamepad;
    for (int row = 0; row < 14; ++row)
    {
        const char *const action = gamepad ? pad[row][0] : keyboard[row][0];
        const char *const binding = gamepad ? pad[row][1] : keyboard[row][1];
        hud_text_right(action, cx - 10.0f, 186.0f + (float)row * 28.0f, 20.0f,
                       CLITERAL(Color)
                       {
                           200, 200, 200, 230
                       }
                       );
        hud_text(binding, cx + 10.0f, 186.0f + (float)row * 28.0f, 20.0f, WHITE);
    }
    hud_text_centered("Back to close", cx, 580.0f, 16.0f, CLITERAL(Color)
    {
        180, 180, 180, 200
    }
    );
}

/* ========================================================================== */
/* Title                                                                      */
/* ========================================================================== */

typedef enum title_item_e
{
    TITLE_CONTINUE = 0,
    TITLE_NEW,
    TITLE_HOST,
    TITLE_JOIN,
    TITLE_CONTROLS,
    TITLE_QUIT,
    TITLE_ITEM_COUNT
}
title_item_t;

#define TITLE_MENU_Y 326.0f
#define COOP_FILE_NAME "port_calder_coop.txt"

/* The last address and name typed into the join form. */
static void coop_load(game_t *const game)
{
    static bool loaded = false;
    if (loaded)
    {
        return;
    }
    loaded = true;
    snprintf(game->join_address, sizeof(game->join_address), "127.0.0.1");
    snprintf(game->join_name, sizeof(game->join_name), "%s", game->net.name);
    if (game->headless || !FileExists(COOP_FILE_NAME))
    {
        return;
    }
    char *const text = LoadFileText(COOP_FILE_NAME);
    if (text == NULL)
    {
        return;
    }
    char address[64] =
    {
        0
    }
    ;
    char name[PLAYER_NAME_LENGTH] =
    {
        0
    }
    ;
    if (sscanf(text, "%63[^\n]\n%15[^\n]", address, name) >= 1)
    {
        snprintf(game->join_address, sizeof(game->join_address), "%s", address);
        if (name[0] != '\0')
        {
            snprintf(game->join_name, sizeof(game->join_name), "%s", name);
            snprintf(game->net.name, sizeof(game->net.name), "%s", name);
        }
    }
    UnloadFileText(text);
}

static void coop_save(const game_t *const game)
{
    if (game->headless || game->scripted_input)
    {
        return;
    }
    char text[128];
    snprintf(text, sizeof(text), "%s\n%s\n", game->join_address, game->join_name);
    SaveFileText(COOP_FILE_NAME, text);
}

/* Host: play your own story with the door open. */
static void start_hosting(game_t *const game)
{
    if (game->progress.has_save)
    {
        game_continue(game);
    }
    else
    {
        game_new(game);
    }
    if (!netgame_host_start(game, NET_DEFAULT_PORT))
    {
        char reason[128];
        snprintf(reason, sizeof(reason), "%s", game->net.status);
        game_return_to_title(game);
        snprintf(game->net.status, sizeof(game->net.status), "%s", reason);
    }
}

static void edit_text(char *const text, const int capacity)
{
    int length = (int)strlen(text);
    for (int key = GetCharPressed(); key > 0; key = GetCharPressed())
    {
        if (key >= 32 && key < 127 && length < capacity - 1)
        {
            text[length++] = (char)key;
            text[length] = '\0';
        }
    }
    if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && length > 0)
    {
        text[length - 1] = '\0';
    }
}

static void join_update(game_t *const game)
{
    const float cx = render_ui_width() * 0.5f;
    if (game->join_field == 0)
    {
        edit_text(game->join_address, (int)sizeof(game->join_address));
    }
    else if (game->join_field == 1)
    {
        edit_text(game->join_name, (int)sizeof(game->join_name));
    }
    else
    {
        while (GetCharPressed() > 0)
        {
        }
    }
    if (IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_DOWN))
    {
        game->join_field = (game->join_field + 1) % 4;
        audio_play(game, SFX_MENU_MOVE, 0.0f);
    }
    if (IsKeyPressed(KEY_UP))
    {
        game->join_field = (game->join_field + 3) % 4;
        audio_play(game, SFX_MENU_MOVE, 0.0f);
    }
    const int hovered = menu_hover(game, cx - 260.0f, 330.0f - 8.0f, 520.0f, 56.0f, 4);
    if (hovered >= 0 && game->input.mouse_clicked)
    {
        game->join_field = hovered;
    }
    const bool back = IsKeyPressed(KEY_ESCAPE) ||
                      (game->join_field == 3 &&
                       (IsKeyPressed(KEY_ENTER) || (game->input.mouse_clicked && hovered == 3)));
    if (back)
    {
        game->join_open = false;
        audio_play(game, SFX_MENU_BACK, 0.0f);
        return;
    }
    const bool join = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) ||
                      (game->input.mouse_clicked && hovered == 2);
    if (!join || game->join_field == 3)
    {
        return;
    }
    if (game->join_name[0] == '\0')
    {
        snprintf(game->join_name, sizeof(game->join_name), "Player");
    }
    audio_play(game, SFX_MENU_CONFIRM, 0.0f);
    coop_save(game);
    snprintf(game->net.name, sizeof(game->net.name), "%s", game->join_name);
    game->join_open = false;
    netgame_join(game, game->join_address, game->join_name);
}

static void join_draw(game_t *const game)
{
    const float cx = render_ui_width() * 0.5f;
    hud_text_centered("JOIN A CO-OP GAME", cx, 270.0f, 30.0f,
                      CLITERAL(Color)
                      {
                          140, 220, 255, 255
                      }
                      );
    const char *const labels[2] =
    {
        "Host address", "Your name"
    }
    ;
    const char *const values[2] =
    {
        game->join_address, game->join_name
    }
    ;
    const bool blink = fmodf(game->time, 1.0f) < 0.5f;
    for (int field = 0; field < 4; ++field)
    {
        const float y = 330.0f + (float)field * 56.0f;
        const bool selected = game->join_field == field;
        if (field < 2)
        {
            ui_rect(cx - 260.0f, y - 8.0f, 520.0f, 48.0f, fade(BLACK, selected ? 0.7f : 0.45f));
            hud_text(labels[field], cx - 250.0f, y, 16.0f, CLITERAL(Color)
            {
                180, 180, 180, 220
            }
            );
            char line[96];
            snprintf(line, sizeof(line), "%s%s", values[field], selected && blink ? "_" : "");
            hud_text(line, cx - 250.0f, y + 16.0f, 22.0f,
                     selected ? CLITERAL(Color)
                     {
                         255, 210, 90, 255
                     }
                     : WHITE);
        }
        else
        {
            if (selected)
            {
                ui_rect(cx - 170.0f, y - 6.0f, 340.0f, 38.0f, fade(BLACK, 0.45f));
            }
            hud_text_centered(field == 2 ? "Join" : "Back", cx, y, 26.0f,
                              selected ? CLITERAL(Color)
                              {
                                  255, 210, 90, 255
                              }
                                       : CLITERAL(Color)
                                       {
                                           230, 230, 230, 230
                                       }
                                       );
        }
    }
    hud_text_centered("Type the host's address (add :port if not 27960). Tab moves, Enter joins.",
                      cx, 560.0f, 16.0f, CLITERAL(Color)
                      {
                          200, 200, 200, 200
                      }
                      );
}

static void title_update(game_t *const game)
{
    coop_load(game);
    if (game->net.role == NET_ROLE_CLIENT)
    {
        /* Connecting: only "cancel". */
        if (input_pressed(game, INPUT_BUTTON_BACK) || input_pressed(game, INPUT_BUTTON_CONFIRM) ||
            game->input.mouse_clicked)
        {
            netgame_stop(game, "Cancelled");
            audio_play(game, SFX_MENU_BACK, 0.0f);
        }
        return;
    }
    if (game->join_open)
    {
        join_update(game);
        return;
    }
    if (game->show_controls)
    {
        if (input_pressed(game, INPUT_BUTTON_BACK) || input_pressed(game, INPUT_BUTTON_CONFIRM) ||
            game->input.mouse_clicked)
        {
            game->show_controls = false;
            audio_play(game, SFX_MENU_BACK, 0.0f);
        }
        return;
    }
    const bool has_save = game->progress.has_save;
    menu_navigate(game, &game->title_selection, TITLE_ITEM_COUNT);
    if (!has_save && game->title_selection == TITLE_CONTINUE)
    {
        game->title_selection = TITLE_NEW;
    }
    const float cx = render_ui_width() * 0.5f;
    const int hovered =
        menu_hover(game, cx - 170.0f, TITLE_MENU_Y - 6.0f, 340.0f, 44.0f, TITLE_ITEM_COUNT);
    if (hovered >= 0 && (has_save || hovered != TITLE_CONTINUE))
    {
        game->title_selection = hovered;
    }
    const bool confirm =
        input_pressed(game, INPUT_BUTTON_CONFIRM) || (game->input.mouse_clicked && hovered >= 0);
    if (!confirm)
    {
        return;
    }
    audio_play(game, SFX_MENU_CONFIRM, 0.0f);
    game->net.status[0] = '\0';
    switch (game->title_selection)
    {
    case TITLE_CONTINUE:
        game_continue(game);
        break;
    case TITLE_NEW:
        game_new(game);
        break;
    case TITLE_HOST:
        start_hosting(game);
        break;
    case TITLE_JOIN:
        game->join_open = true;
        game->join_field = 0;
        while (GetCharPressed() > 0)
        {
        }
        break;
    case TITLE_CONTROLS:
        game->show_controls = true;
        break;
    default:
        game->quit_requested = true;
        break;
    }
}

static void title_draw(game_t *const game)
{
    const float width = render_ui_width();
    const float cx = width * 0.5f;
    ui_rect(0.0f, 0.0f, width, UI_HEIGHT, fade(BLACK, 0.25f));
    hud_text_centered("PORT CALDER", cx, 150.0f, 96.0f, CLITERAL(Color)
    {
        255, 214, 120, 255
    }
    );
    if (!game->join_open)
    {
        hud_text_centered("three crews, one island, and you", cx, 262.0f, 24.0f,
                          CLITERAL(Color)
                          {
                              230, 230, 230, 220
                          }
                          );
    }
    if (game->show_controls)
    {
        draw_controls(game);
        return;
    }
    if (game->net.role == NET_ROLE_CLIENT)
    {
        hud_text_centered(game->net.status, cx, 380.0f, 26.0f,
                          CLITERAL(Color)
                          {
                              140, 220, 255, 255
                          }
                          );
        hud_text_centered("Press confirm or click to cancel", cx, 430.0f, 18.0f,
                          CLITERAL(Color)
                          {
                              200, 200, 200, 200
                          }
                          );
        return;
    }
    if (game->join_open)
    {
        join_draw(game);
        return;
    }
    static const char *const items[TITLE_ITEM_COUNT] =
    {
        "Continue",   "New Game", "Host Co-op",
                                                         "Join Co-op", "Controls", "Quit"
                                                         }
                                                         ;
    bool disabled[TITLE_ITEM_COUNT] =
    {
        !game->progress.has_save, false, false, false, false, false
    }
    ;
    draw_menu(items, TITLE_ITEM_COUNT, game->title_selection, cx, TITLE_MENU_Y, disabled);
    if (game->progress.has_save)
    {
        char line[96];
        snprintf(line, sizeof(line), "Saved: %d of %d missions, $%d", game->progress.missions_done,
                 MISSION_COUNT, game->progress.money);
        hud_text_centered(line, cx, 600.0f, 18.0f, CLITERAL(Color)
        {
            200, 200, 200, 200
        }
        );
    }
    if (game->net.status[0] != '\0')
    {
        hud_text_centered(game->net.status, cx, 630.0f, 18.0f,
                          CLITERAL(Color)
                          {
                              255, 160, 120, 230
                          }
                          );
    }
    hud_text_centered("an original game in C and raylib", cx, UI_HEIGHT - 34.0f, 14.0f,
                      CLITERAL(Color)
                      {
                          180, 180, 180, 160
                      }
                      );
}

/* ========================================================================== */
/* Pause                                                                      */
/* ========================================================================== */

static void pause_update(game_t *const game)
{
    if (game->show_controls)
    {
        if (input_pressed(game, INPUT_BUTTON_BACK) || input_pressed(game, INPUT_BUTTON_CONFIRM) ||
            game->input.mouse_clicked)
        {
            game->show_controls = false;
        }
        return;
    }
    if (input_pressed(game, INPUT_BUTTON_PAUSE) || input_pressed(game, INPUT_BUTTON_BACK))
    {
        game->paused = false;
        input_capture_mouse(game, true);
        audio_play(game, SFX_MENU_BACK, 0.0f);
        return;
    }
    menu_navigate(game, &game->pause_selection, PAUSE_ITEM_COUNT);
    const float cx = render_ui_width() * 0.5f;
    const int hovered =
        menu_hover(game, cx - 170.0f, 300.0f - 6.0f, 340.0f, 44.0f, PAUSE_ITEM_COUNT);
    if (hovered >= 0)
    {
        game->pause_selection = hovered;
    }
    const bool confirm =
        input_pressed(game, INPUT_BUTTON_CONFIRM) || (game->input.mouse_clicked && hovered >= 0);
    if (!confirm)
    {
        return;
    }
    audio_play(game, SFX_MENU_CONFIRM, 0.0f);
    switch (game->pause_selection)
    {
    case PAUSE_RESUME:
        game->paused = false;
        input_capture_mouse(game, true);
        break;
    case PAUSE_MAP:
        game->paused = false;
        game_set_screen(game, GAME_SCREEN_MAP);
        break;
    case PAUSE_CONTROLS:
        game->show_controls = true;
        break;
    default:
        game_return_to_title(game);
        break;
    }
}

static void pause_draw(game_t *const game)
{
    const float width = render_ui_width();
    const float cx = width * 0.5f;
    ui_rect(0.0f, 0.0f, width, UI_HEIGHT, fade(BLACK, 0.55f));
    if (game->show_controls)
    {
        draw_controls(game);
        return;
    }
    hud_text_centered("PAUSED", cx, 200.0f, 56.0f, WHITE);
    const char *const items[PAUSE_ITEM_COUNT] =
    {
        "Resume", "Map", "Controls",
                                                  game->net.role == NET_ROLE_CLIENT
                                                      ? "Leave the game"
                                                      : "Save and quit"
                                                      }
                                                      ;
    draw_menu(items, PAUSE_ITEM_COUNT, game->pause_selection, cx, 300.0f, NULL);
    char line[128];
    snprintf(line, sizeof(line), "Story %d/%d   Hideouts %d/%d   Kills %d",
             game->progress.missions_done, MISSION_COUNT,
             turf_cleared_in_district(game, DISTRICT_DOCKS) +
                 turf_cleared_in_district(game, DISTRICT_FOUNDRY) +
                 turf_cleared_in_district(game, DISTRICT_SPIRE),
             game->city.hideout_count, game->progress.kills);
    hud_text_centered(line, cx, 520.0f, 18.0f, CLITERAL(Color)
    {
        200, 200, 200, 220
    }
    );
    if (game->net.role == NET_ROLE_HOST)
    {
        hud_text_centered(game->net.join_text, cx, 552.0f, 18.0f,
                          CLITERAL(Color)
                          {
                              140, 220, 255, 230
                          }
                          );
        hud_text_centered(
            "The city keeps moving while you are paused: your crew is still out there.", cx, 578.0f,
            16.0f, CLITERAL(Color)
            {
                180, 180, 180, 200
            }
            );
    }
    else if (game->net.role == NET_ROLE_CLIENT)
    {
        hud_text_centered("The city keeps moving while you are paused.", cx, 552.0f, 16.0f,
                          CLITERAL(Color)
                          {
                              180, 180, 180, 200
                          }
                          );
    }
}

/* ========================================================================== */
/* Map                                                                        */
/* ========================================================================== */

static Camera2D map_camera(const game_t *const game)
{
    Camera2D camera;
    const float scale = render_ui_scale();
    camera.target = game->map_cursor;
    camera.offset =
        CLITERAL(Vector2)
        {
            (float)GetScreenWidth() * 0.5f, (float)GetScreenHeight() * 0.5f
        }
        ;
    camera.rotation = 0.0f;
    camera.zoom = game->map_zoom * scale;
    return camera;
}

static void map_update(game_t *const game, const float dt)
{
    if (input_pressed(game, INPUT_BUTTON_MAP) || input_pressed(game, INPUT_BUTTON_BACK) ||
        input_pressed(game, INPUT_BUTTON_PAUSE))
    {
        game_set_screen(game, GAME_SCREEN_PLAYING);
        return;
    }
    const float speed = 260.0f / game->map_zoom * dt;
    game->map_cursor.x += game->input.move.x * speed;
    game->map_cursor.y -= game->input.move.y * speed;
    if (input_pressed(game, INPUT_BUTTON_WEAPON_PREV) || IsKeyDown(KEY_EQUAL))
    {
        game->map_zoom = fminf(4.0f, game->map_zoom * (IsKeyDown(KEY_EQUAL) ? 1.0f + dt : 1.25f));
    }
    if (input_pressed(game, INPUT_BUTTON_WEAPON_NEXT) || IsKeyDown(KEY_MINUS))
    {
        game->map_zoom = fmaxf(0.6f, game->map_zoom / (IsKeyDown(KEY_MINUS) ? 1.0f + dt : 1.25f));
    }
    game->map_cursor.x = fmaxf(LAND_MIN, fminf(LAND_MAX, game->map_cursor.x));
    game->map_cursor.y = fmaxf(LAND_MIN, fminf(LAND_MAX, game->map_cursor.y));

    Vector2 target = game->map_cursor;
    bool place = input_pressed(game, INPUT_BUTTON_CONFIRM);
    if (!game->headless && game->input.mouse_clicked)
    {
        target = GetScreenToWorld2D(GetMousePosition(), map_camera(game));
        place = true;
    }
    if (place)
    {
        const Vector3 point =
        {
            target.x, 0.0f, target.y
        }
        ;
        const float dx = point.x - game->waypoint.x;
        const float dz = point.z - game->waypoint.z;
        if (game->has_waypoint && dx * dx + dz * dz < 15.0f * 15.0f)
        {
            game->has_waypoint = false;
        }
        else
        {
            game->has_waypoint = true;
            game->waypoint = point;
        }
        audio_play(game, SFX_MENU_CONFIRM, 0.0f);
    }
}

static void map_icon(const Camera2D camera, const Vector3 where, const Color color,
                     const char *const label)
{
    const Vector2 at = GetWorldToScreen2D(CLITERAL(Vector2)
    {
        where.x, where.z
    }
    , camera);
    const float s = render_ui_scale();
    DrawCircleV(at, 13.0f * s, BLACK);
    DrawCircleV(at, 11.0f * s, color);
    const int size = (int)(18.0f * s);
    DrawText(label, (int)(at.x - (float)MeasureText(label, size) * 0.5f),
             (int)(at.y - (float)size * 0.45f), size, BLACK);
}

static void map_draw(game_t *const game)
{
    const Camera2D camera = map_camera(game);
    const float ppm = camera.zoom;
    BeginMode2D(camera);
    hud_draw_map(game, ppm, true);
    const entity_t *const player = game_player_const(game);
    const Vector3 here =
        player != NULL ? interior_map_position(&game->city, player->position) : Vector3Zero();
    Vector3 objective;
    const bool has_objective = mission_objective_position(game, &objective);
    if (player != NULL && has_objective)
    {
        hud_draw_route(game, here, objective, 4.0f / ppm,
                       CLITERAL(Color)
                       {
                           255, 210, 70, 230
                       }
                       );
    }
    else if (player != NULL && game->has_waypoint)
    {
        hud_draw_route(game, here, game->waypoint, 4.0f / ppm,
                       CLITERAL(Color)
                       {
                           190, 120, 255, 230
                       }
                       );
    }
    /* Cursor cross. */
    DrawLineEx(CLITERAL(Vector2)
    {
        game->map_cursor.x - 8.0f / ppm, game->map_cursor.y
    }
    ,
               CLITERAL(Vector2)
               {
                   game->map_cursor.x + 8.0f / ppm, game->map_cursor.y
               }
               , 2.0f / ppm,
               WHITE);
    DrawLineEx(CLITERAL(Vector2)
    {
        game->map_cursor.x, game->map_cursor.y - 8.0f / ppm
    }
    ,
               CLITERAL(Vector2)
               {
                   game->map_cursor.x, game->map_cursor.y + 8.0f / ppm
               }
               , 2.0f / ppm,
               WHITE);
    EndMode2D();

    map_icon(camera, game->city.spots[SPOT_DINER], CLITERAL(Color)
    {
        255, 200, 60, 255
    }
    , "I");
    map_icon(camera, game->city.spots[SPOT_GARAGE], CLITERAL(Color)
    {
        255, 200, 60, 255
    }
    , "T");
    map_icon(camera, game->city.spots[SPOT_SHOP_ELM], CLITERAL(Color)
    {
        80, 220, 110, 255
    }
    , "$");
    map_icon(camera, game->city.spots[SPOT_SHOP_FOUNDRY], CLITERAL(Color)
    {
        80, 220, 110, 255
    }
    ,
             "$");
    map_icon(camera, game->city.spots[SPOT_HOSPITAL], CLITERAL(Color)
    {
        240, 240, 240, 255
    }
    , "+");
    /* The rest of the crew, by initial. */
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const entity_t *const mate = game_slot_player_const(game, slot);
        if (mate == NULL || slot == game->local_slot)
        {
            continue;
        }
        const char initial[2] =
        {
            game->players[slot].name[0] != '\0' ? game->players[slot].name[0]
                                                                      : '?',
                                  '\0'
                                  }
                                  ;
        map_icon(camera, mate->position, game->players[slot].color, initial);
    }
    if (game->has_waypoint)
    {
        map_icon(camera, game->waypoint, CLITERAL(Color)
        {
            190, 120, 255, 255
        }
        , "W");
    }
    if (has_objective)
    {
        map_icon(camera, objective, CLITERAL(Color)
        {
            255, 220, 70, 255
        }
        , "!");
    }
    if (player != NULL)
    {
        const Vector2 at =
            GetWorldToScreen2D(CLITERAL(Vector2)
            {
                here.x, here.z
            }
            , camera);
        const float s = render_ui_scale();
        DrawCircleV(at, 9.0f * s, BLACK);
        DrawCircleV(at, 7.0f * s, WHITE);
        const Vector3 face = yaw_forward(player->yaw);
        DrawLineEx(at, CLITERAL(Vector2)
        {
            at.x + face.x * 18.0f * s, at.y + face.z * 18.0f * s
        }
        ,
                   3.0f * s, WHITE);
    }

    /* District names over their areas. */
    static const struct
    {
        district_t district;
        float x;
        float z;
    }
    labels[] =
    {
        {
            DISTRICT_ELM, 96.0f, 220.0f
        }
        ,
        {
            DISTRICT_SPIRE, 320.0f, 140.0f
        }
        ,
        {
            DISTRICT_FOUNDRY, 540.0f, 220.0f
        }
        ,
        {
            DISTRICT_DOCKS, 320.0f, 560.0f
        }
        ,
    }
    ;
    for (int index = 0; index < 4; ++index)
    {
        const Vector2 at =
            GetWorldToScreen2D(CLITERAL(Vector2)
            {
                labels[index].x, labels[index].z
            }
            , camera);
        const float s = render_ui_scale();
        hud_text_centered(district_name(labels[index].district), at.x / s, at.y / s, 22.0f,
                          fade(WHITE, 0.85f));
    }

    /* Legend. */
    const float width = render_ui_width();
    const float panel_x = width - 340.0f;
    ui_rect(panel_x, 20.0f, 320.0f, 250.0f, fade(BLACK, 0.7f));
    hud_text("PORT CALDER", panel_x + 16.0f, 32.0f, 24.0f, CLITERAL(Color)
    {
        255, 210, 90, 255
    }
    );
    float y = 70.0f;
    for (int district = DISTRICT_SPIRE; district < DISTRICT_COUNT; ++district)
    {
        const faction_t gang = district_gang((district_t)district);
        char line[96];
        const int cleared = turf_cleared_in_district(game, (district_t)district);
        const int total = turf_hideouts_in_district(game, (district_t)district);
        snprintf(line, sizeof(line), "%s", district_name((district_t)district));
        hud_text(line, panel_x + 16.0f, y, 18.0f, WHITE);
        snprintf(line, sizeof(line), cleared >= total ? "liberated" : "%s  %d/%d",
                 faction_name(gang), cleared, total);
        hud_text(line, panel_x + 30.0f, y + 20.0f, 16.0f,
                 cleared >= total ? CLITERAL(Color)
                 {
                     120, 230, 120, 255
                 }
                 : faction_color(gang));
        y += 48.0f;
    }
    hud_text("I/T contacts   $ shop   + hospital", panel_x + 16.0f, y + 4.0f, 14.0f,
             CLITERAL(Color)
             {
                 200, 200, 200, 220
             }
             );
    hud_text("Click / confirm: set waypoint", panel_x + 16.0f, y + 24.0f, 14.0f,
             CLITERAL(Color)
             {
                 200, 200, 200, 220
             }
             );
    hud_text("Wheel / + -: zoom   M: close", panel_x + 16.0f, y + 44.0f, 14.0f,
             CLITERAL(Color)
             {
                 200, 200, 200, 220
             }
             );
}

/* ========================================================================== */
/* Shop                                                                       */
/* ========================================================================== */

typedef enum shop_kind_e
{
    SHOP_WEAPON = 0,
    SHOP_AMMO,
    SHOP_ARMOR,
    SHOP_HEALTH,
    SHOP_EXIT
}
shop_kind_t;

typedef struct shop_item_s
{
    const char *label;
    shop_kind_t kind;
    weapon_id_t weapon;
    int price;
    int amount;
    int unlock; /* story missions needed                  */
}
shop_item_t;

static const shop_item_t shop_items[] =
{
    {
        "Wasp SMG", SHOP_WEAPON, WEAPON_SMG, 900, 90, 0
    }
    ,
    {
        "SMG ammo (90)", SHOP_AMMO, WEAPON_SMG, 120, 90, 0
    }
    ,
    {
        "Breaker 12 shotgun", SHOP_WEAPON, WEAPON_SHOTGUN, 1400, 18, 1
    }
    ,
    {
        "Shotgun shells (18)", SHOP_AMMO, WEAPON_SHOTGUN, 140, 18, 1
    }
    ,
    {
        "Lancer AR", SHOP_WEAPON, WEAPON_RIFLE, 2600, 75, 3
    }
    ,
    {
        "Rifle ammo (75)", SHOP_AMMO, WEAPON_RIFLE, 200, 75, 3
    }
    ,
    {
        "Grenades (3)", SHOP_WEAPON, WEAPON_GRENADE, 300, 3, 2
    }
    ,
    {
        "Pistol ammo (36)", SHOP_AMMO, WEAPON_PISTOL, 60, 36, 0
    }
    ,
    {
        "Body armor", SHOP_ARMOR, WEAPON_NONE, 350, 100, 0
    }
    ,
    {
        "First aid", SHOP_HEALTH, WEAPON_NONE, 150, 100, 0
    }
    ,
    {
        "Leave", SHOP_EXIT, WEAPON_NONE, 0, 0, 0
    }
    ,
}
;

#define SHOP_ITEM_COUNT ((int)(sizeof(shop_items) / sizeof(shop_items[0])))

/* Why an item cannot be bought right now, or NULL. */
static const char *shop_block(const game_t *const game, const entity_t *const player,
                              const shop_item_t *const item)
{
    if (item->kind == SHOP_EXIT)
    {
        return NULL;
    }
    if (game->progress.missions_done < item->unlock)
    {
        return "locked";
    }
    if (game->progress.money < item->price)
    {
        return "can't afford";
    }
    switch (item->kind)
    {
    case SHOP_WEAPON:
        if (item->weapon != WEAPON_GRENADE && player->owned[item->weapon])
        {
            return "owned";
        }
        if (item->weapon == WEAPON_GRENADE &&
            player->mag[WEAPON_GRENADE] >= weapon_def(WEAPON_GRENADE)->max_reserve)
        {
            return "full";
        }
        return NULL;
    case SHOP_AMMO:
        if (!player->owned[item->weapon])
        {
            return "no gun";
        }
        if (player->reserve[item->weapon] >= weapon_def(item->weapon)->max_reserve)
        {
            return "full";
        }
        return NULL;
    case SHOP_ARMOR:
        return player->armor >= MAX_ARMOR ? "full" : NULL;
    case SHOP_HEALTH:
        return player->health >= player->max_health ? "full" : NULL;
    default:
        return NULL;
    }
}

static void shop_update(game_t *const game)
{
    entity_t *const player = game_player(game);
    if (player == NULL || input_pressed(game, INPUT_BUTTON_BACK) ||
        input_pressed(game, INPUT_BUTTON_PAUSE))
    {
        save_write(game);
        game_set_screen(game, GAME_SCREEN_PLAYING);
        return;
    }
    menu_navigate(game, &game->shop_selection, SHOP_ITEM_COUNT);
    const float cx = render_ui_width() * 0.5f;
    const int hovered = menu_hover(game, cx - 300.0f, 150.0f, 600.0f, 38.0f, SHOP_ITEM_COUNT);
    if (hovered >= 0)
    {
        game->shop_selection = hovered;
    }
    const bool confirm =
        input_pressed(game, INPUT_BUTTON_CONFIRM) || (game->input.mouse_clicked && hovered >= 0);
    if (!confirm)
    {
        return;
    }
    const shop_item_t *const item = &shop_items[game->shop_selection];
    if (item->kind == SHOP_EXIT)
    {
        save_write(game);
        game_set_screen(game, GAME_SCREEN_PLAYING);
        return;
    }
    if (shop_block(game, player, item) != NULL)
    {
        audio_play(game, SFX_EMPTY, 0.0f);
        return;
    }
    if (game->net.role == NET_ROLE_CLIENT)
    {
        /* The host checks the order and hands over the goods. */
        netgame_client_buy(game, game->shop_selection);
    }
    else
    {
        screens_shop_buy(game, player, game->shop_selection);
    }
    audio_play(game, SFX_CASH, 0.0f);
}

bool screens_shop_buy(game_t *const game, entity_t *const player, const int index)
{
    if (index < 0 || index >= SHOP_ITEM_COUNT || player == NULL || !human_alive(player))
    {
        return false;
    }
    const shop_item_t *const item = &shop_items[index];
    if (shop_block(game, player, item) != NULL)
    {
        return false;
    }
    game_add_money(game, -item->price);
    switch (item->kind)
    {
    case SHOP_WEAPON:
    case SHOP_AMMO:
        weapon_give(player, item->weapon, item->amount);
        if (item->kind == SHOP_WEAPON && item->weapon != WEAPON_GRENADE)
        {
            const weapon_def_t *const def = weapon_def(item->weapon);
            player->mag[item->weapon] = def->mag_size;
            weapon_select(game, player, item->weapon);
        }
        break;
    case SHOP_ARMOR:
        player->armor = MAX_ARMOR;
        break;
    case SHOP_HEALTH:
        player->health = player->max_health;
        break;
    default:
        break;
    }
    return true;
}

static void shop_draw(game_t *const game)
{
    const entity_t *const player = game_player_const(game);
    const float width = render_ui_width();
    const float cx = width * 0.5f;
    ui_rect(0.0f, 0.0f, width, UI_HEIGHT, fade(BLACK, 0.6f));
    ui_rect(cx - 320.0f, 60.0f, 640.0f, 600.0f, fade(CLITERAL(Color)
    {
        20, 30, 24, 255
    }
    , 0.92f));
    hud_text_centered("CALDER HARDWARE", cx, 80.0f, 34.0f, CLITERAL(Color)
    {
        90, 230, 120, 255
    }
    );
    char line[96];
    snprintf(line, sizeof(line), "$%d", game->progress.money);
    hud_text_centered(line, cx, 118.0f, 22.0f, CLITERAL(Color)
    {
        120, 230, 120, 255
    }
    );
    for (int index = 0; index < SHOP_ITEM_COUNT; ++index)
    {
        const shop_item_t *const item = &shop_items[index];
        const float y = 150.0f + (float)index * 38.0f;
        const bool selected = index == game->shop_selection;
        const char *const block = player != NULL ? shop_block(game, player, item) : "locked";
        if (selected)
        {
            ui_rect(cx - 300.0f, y - 4.0f, 600.0f, 34.0f, fade(WHITE, 0.12f));
        }
        const Color color = block != NULL ? CLITERAL(Color)
        {
            140, 140, 140, 220
        }
                            : selected    ? CLITERAL(Color)
                            {
                                255, 220, 120, 255
                            }
                                          : WHITE;
        hud_text(item->label, cx - 280.0f, y, 22.0f, color);
        if (item->kind != SHOP_EXIT)
        {
            snprintf(line, sizeof(line), "$%d", item->price);
            hud_text_right(line, cx + 150.0f, y, 22.0f, color);
            if (block != NULL)
            {
                hud_text_right(block, cx + 285.0f, y + 3.0f, 16.0f,
                               CLITERAL(Color)
                               {
                                   220, 140, 120, 220
                               }
                               );
            }
        }
    }
    hud_text_centered("Up / down to choose, confirm to buy, back to leave", cx, 620.0f, 16.0f,
                      CLITERAL(Color)
                      {
                          190, 190, 190, 220
                      }
                      );
}

/* ========================================================================== */
/* Death and ending overlays                                                  */
/* ========================================================================== */

static void death_draw(game_t *const game)
{
    const float width = render_ui_width();
    const float shown = 4.0f - game->death_timer;
    const float alpha = fminf(1.0f, shown * 1.2f);
    ui_rect(0.0f, 0.0f, width, UI_HEIGHT, fade(CLITERAL(Color)
    {
        60, 0, 0, 255
    }
    , alpha * 0.45f));
    hud_text_centered("FLATLINED", width * 0.5f, UI_HEIGHT * 0.38f, 84.0f,
                      fade(CLITERAL(Color)
                      {
                          235, 60, 50, 255
                      }
                      , alpha));
    hud_text_centered("Saint Agnes will patch you up. For a fee.", width * 0.5f,
                      UI_HEIGHT * 0.38f + 96.0f, 22.0f, fade(WHITE, alpha));
}

static void ending_draw(game_t *const game)
{
    const float width = render_ui_width();
    const float cx = width * 0.5f;
    const float alpha = fminf(1.0f, game->ending_timer * 0.8f);
    ui_rect(0.0f, 0.0f, width, UI_HEIGHT, fade(BLACK, alpha * 0.8f));
    hud_text_centered("PORT CALDER IS FREE", cx, 120.0f, 56.0f,
                      fade(CLITERAL(Color)
                      {
                          255, 210, 90, 255
                      }
                      , alpha));
    char line[128];
    const progress_t *const p = &game->progress;
    const int accuracy = p->shots > 0 ? (int)(100.0f * (float)p->hits / (float)p->shots) : 0;
    snprintf(line, sizeof(line), "Kills %d    Headshots %d    Accuracy %d%%", p->kills,
             p->headshots, accuracy);
    hud_text_centered(line, cx, 220.0f, 24.0f, fade(WHITE, alpha));
    snprintf(line, sizeof(line), "Cars taken %d    Trips to Saint Agnes %d    Cash $%d",
             p->cars_stolen, p->deaths, p->money);
    hud_text_centered(line, cx, 256.0f, 24.0f, fade(WHITE, alpha));
    snprintf(line, sizeof(line), "Time on the streets %d min", (int)(p->play_seconds / 60.0f));
    hud_text_centered(line, cx, 292.0f, 24.0f, fade(WHITE, alpha));
    hud_text_centered("Ines, Teo, and everyone in Elm Heights say thank you.", cx, 360.0f, 22.0f,
                      fade(CLITERAL(Color)
                      {
                          220, 220, 200, 255
                      }
                      , alpha));
    hud_text_centered("The hideouts that still stand are yours to clear.", cx, 392.0f, 22.0f,
                      fade(CLITERAL(Color)
                      {
                          220, 220, 200, 255
                      }
                      , alpha));
    hud_text_centered("Press confirm to keep playing", cx, 500.0f, 20.0f,
                      fade(CLITERAL(Color)
                      {
                          200, 200, 200, 255
                      }
                      , alpha));
}

/* ========================================================================== */
/* Entry points                                                               */
/* ========================================================================== */

void screens_update(game_t *const game, const float dt)
{
    switch (game->screen)
    {
    case GAME_SCREEN_TITLE:
        title_update(game);
        break;
    case GAME_SCREEN_MAP:
        map_update(game, dt);
        break;
    case GAME_SCREEN_SHOP:
        shop_update(game);
        break;
    default:
        if (game->paused)
        {
            pause_update(game);
        }
        else if (game->ending_timer > 0.0f)
        {
            game->ending_timer += dt;
            if (game->ending_timer > 2.0f &&
                (input_pressed(game, INPUT_BUTTON_CONFIRM) || game->input.mouse_clicked ||
                 game->ending_timer > 30.0f))
            {
                game->ending_timer = 0.0f;
            }
        }
        break;
    }
}

void screens_draw(game_t *const game)
{
    switch (game->screen)
    {
    case GAME_SCREEN_TITLE:
        title_draw(game);
        break;
    case GAME_SCREEN_MAP:
        map_draw(game);
        break;
    case GAME_SCREEN_SHOP:
        shop_draw(game);
        break;
    default:
        if (game->death_timer > 0.0f)
        {
            death_draw(game);
        }
        if (game->ending_timer > 0.0f)
        {
            ending_draw(game);
        }
        if (game->paused)
        {
            pause_draw(game);
        }
        break;
    }
}
