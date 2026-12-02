/*
 * screens.c
 * ----------------------------------------------------------------------------
 * Title, character select, pause, stage clear, continue and victory
 * screens (see screens.h).
 * ----------------------------------------------------------------------------
 */

#include "screens.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "petelib_random.h"
#include "petelib_text.h"

#include "audio.h"
#include "background.h"
#include "game.h"
#include "player.h"
#include "rig.h"
#include "roster.h"

#define TITLE_DEMO_SECONDS 14.0f
#define CARD_X 14
#define CARD_Y 44
#define CARD_WIDTH 144
#define CARD_HEIGHT 236
#define CARD_GAP 12
#define STAGE_CLEAR_MIN_SECONDS 1.0f
#define VICTORY_MIN_SECONDS 2.0f
#define DEMO_GAME_OVER_SECONDS 2.0f

static const Color player_colors[MAX_PLAYERS] =
{
    {
        240, 80, 70, 255
    }
    ,
    {
        80, 150, 255, 255
    }
    ,
    {
        90, 220, 110, 255
    }
    ,
    {
        250, 210, 60, 255
    }
    ,
}
;

/* ========================================================================== */
/* Shared helpers                                                             */
/* ========================================================================== */

static Color fade(const Color color, const float alpha)
{
    Color result = color;
    result.a = (unsigned char)((float)color.a * alpha);
    return result;
}

static void centered(const char *const text, const int y, const int size, const Color color)
{
    pl_draw_text_centered(text, VIRTUAL_WIDTH / 2, y, size, color, size >= 20 ? 2 : 1,
                          COLOR_TEXT_SHADOW);
}

static bool blink(const game_t *const game, const float period)
{
    return fmodf(game->screen_time, period) < period * 0.65f;
}

/* Did any joined player's device press `button` this step? */
static bool any_joined_pressed(const game_t *const game, const input_button_t button)
{
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const player_slot_t *const player = &game->players[slot];
        if (player->joined && input_pressed(game, player->device, button))
        {
            return true;
        }
    }
    return false;
}

static bool confirm_pressed(const game_t *const game)
{
    return input_any_pressed(game, INPUT_BUTTON_START) != INPUT_DEVICE_NONE ||
           input_any_pressed(game, INPUT_BUTTON_ATTACK) != INPUT_DEVICE_NONE;
}

static void dim_screen(const float alpha)
{
    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, fade((Color)
    {
        10, 8, 18, 255
    }
    , alpha));
}

/* ========================================================================== */
/* Title                                                                      */
/* ========================================================================== */

void screens_update_title(game_t *const game, const float delta_seconds)
{
    game->title_idle_time += delta_seconds;

    input_device_t device = input_any_pressed(game, INPUT_BUTTON_START);
    if (device == INPUT_DEVICE_NONE)
    {
        device = input_any_pressed(game, INPUT_BUTTON_ATTACK);
    }
    if (device != INPUT_DEVICE_NONE)
    {
        audio_play(game, SFX_MENU_CONFIRM, 0.0f);
        game_join_player(game, device);
        game_set_screen(game, GAME_SCREEN_SELECT);
        return;
    }

    if (game->title_idle_time > TITLE_DEMO_SECONDS)
    {
        game_start_demo(game, GetRandomValue(0, STAGE_COUNT - 1));
    }
}

void screens_draw_title(game_t *const game)
{
    const float time = game->screen_time;
    background_draw(STAGE_THEME_DOCKS, time * 24.0f, time);
    DrawRectangleGradientV(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, (Color)
    {
        10, 8, 18, 120
    }
    ,
                           (Color)
                           {
                               10, 8, 18, 220
                           }
                           );

    /* Logo. */
    const float wobble = sinf(time * 2.0f) * 2.0f;
    pl_draw_text_centered("BACK ALLEY", VIRTUAL_WIDTH / 2, 34 + (int)wobble, 40, COLOR_GOLD, 4,
                          COLOR_INK);
    pl_draw_text_centered("BRAWL", VIRTUAL_WIDTH / 2, 78 - (int)wobble, 60, COLOR_HOT, 5,
                          COLOR_INK);
    centered("A FOUR PLAYER STREET BEAT 'EM UP", 146, 10, fade(COLOR_TEXT, 0.8f));

    /* The crew. */
    for (int fighter = 0; fighter < FIGHTER_COUNT; ++fighter)
    {
        const fighter_def_t *const def = roster_get_fighter((fighter_id_t)fighter);
        const Vector2 feet =
        {
            200.0f + (float)fighter * 80.0f, 296.0f
        }
        ;
        DrawEllipse((int)feet.x, (int)feet.y, 16.0f, 5.0f, COLOR_SHADOW);
        rig_draw_showcase(&def->look, feet, 1.5f, fighter < 2 ? 1 : -1,
                          time + (float)fighter * 0.7f, false);
    }

    if (blink(game, 1.0f))
    {
        centered("PRESS START", 176, 20, COLOR_TEXT);
    }
    centered("MOVE WASD  ATTACK J  JUMP K  SPECIAL L  DODGE SHIFT  RUN: DOUBLE TAP", 318, 10,
             fade(COLOR_TEXT, 0.7f));
    centered("2P: ARROWS + NUMPAD 1 2 3 0   GAMEPADS WELCOME   F11 FULLSCREEN", 332, 10,
             fade(COLOR_TEXT, 0.55f));
}

/* ========================================================================== */
/* Character select                                                           */
/* ========================================================================== */

/* Is `fighter` locked in by some other confirmed player? */
static bool locked_by_other(const game_t *const game, const fighter_id_t fighter,
                            const int slot_index)
{
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const player_slot_t *const other = &game->players[slot];
        if (slot != slot_index && other->joined && other->confirmed && other->fighter == fighter)
        {
            return true;
        }
    }
    return false;
}

static void move_cursor(game_t *const game, const int slot_index, const int step)
{
    player_slot_t *const slot = &game->players[slot_index];
    int fighter = (int)slot->fighter;
    for (int attempt = 0; attempt < FIGHTER_COUNT; ++attempt)
    {
        fighter = (fighter + step + FIGHTER_COUNT) % FIGHTER_COUNT;
        if (!locked_by_other(game, (fighter_id_t)fighter, slot_index))
        {
            slot->fighter = (fighter_id_t)fighter;
            audio_play(game, SFX_MENU_MOVE, 0.0f);
            return;
        }
    }
}

static bool device_joined(const game_t *const game, const input_device_t device)
{
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        if (game->players[slot].joined && game->players[slot].device == device)
        {
            return true;
        }
    }
    return false;
}

void screens_update_select(game_t *const game, const float delta_seconds)
{
    /* New players join by pressing attack or start on any free device. */
    for (int device = 0; device < INPUT_DEVICE_COUNT; ++device)
    {
        const input_device_t id = (input_device_t)device;
        if (!device_joined(game, id) && (input_pressed(game, id, INPUT_BUTTON_ATTACK) ||
                                         input_pressed(game, id, INPUT_BUTTON_START)))
        {
            if (game_join_player(game, id) >= 0)
            {
                audio_play(game, SFX_MENU_CONFIRM, 0.0f);
            }
            input_end_step(game); /* that press joined, it does not confirm */
            return;
        }
    }

    int joined = 0;
    int confirmed = 0;
    for (int slot_index = 0; slot_index < MAX_PLAYERS; ++slot_index)
    {
        player_slot_t *const slot = &game->players[slot_index];
        if (!slot->joined)
        {
            continue;
        }
        const input_device_t device = slot->device;

        if (!slot->confirmed)
        {
            if (input_pressed(game, device, INPUT_BUTTON_LEFT))
            {
                move_cursor(game, slot_index, -1);
            }
            if (input_pressed(game, device, INPUT_BUTTON_RIGHT))
            {
                move_cursor(game, slot_index, 1);
            }
            if ((input_pressed(game, device, INPUT_BUTTON_ATTACK) ||
                 input_pressed(game, device, INPUT_BUTTON_START)) &&
                !locked_by_other(game, slot->fighter, slot_index))
            {
                slot->confirmed = true;
                audio_play(game, SFX_MENU_CONFIRM, 0.0f);
            }
            else if (input_pressed(game, device, INPUT_BUTTON_DODGE))
            {
                slot->joined = false; /* leave the cabinet */
                audio_play(game, SFX_MENU_MOVE, 0.0f);
                continue;
            }
        }
        else if (input_pressed(game, device, INPUT_BUTTON_DODGE))
        {
            slot->confirmed = false;
            audio_play(game, SFX_MENU_MOVE, 0.0f);
        }

        ++joined;
        if (slot->confirmed)
        {
            ++confirmed;
        }
    }

    if (joined == 0)
    {
        game_return_to_title(game);
        return;
    }
    if (confirmed == joined)
    {
        game->select_start_timer += delta_seconds;
        if (game->select_start_timer >= SELECT_START_DELAY_SECONDS)
        {
            game_start_new_game(game);
        }
    }
    else
    {
        game->select_start_timer = 0.0f;
    }
}

/* Draws a 5 pip stat row. */
static void draw_stat(const char *const label, const int value, const int x, const int y,
                      const Color color)
{
    DrawText(label, x, y, 10, COLOR_TEXT);
    for (int pip = 0; pip < 5; ++pip)
    {
        const Color fill = pip < value ? color : (Color)
        {
            50, 40, 60, 255
        }
        ;
        DrawRectangle(x + 52 + pip * 14, y + 1, 11, 7, fill);
    }
}

/* Splits "First part. Second part." at the first period. */
static void draw_tagline(const char *const tagline, const int center_x, const int y)
{
    char first[48];
    const char *const split = strchr(tagline, '.');
    if (split == NULL)
    {
        pl_draw_text_centered(tagline, center_x, y, 10, COLOR_TEXT, 1, COLOR_TEXT_SHADOW);
        return;
    }
    size_t length = (size_t)(split - tagline) + 1u;
    if (length >= sizeof(first))
    {
        length = sizeof(first) - 1u;
    }
    memcpy(first, tagline, length);
    first[length] = '\0';
    const char *second = split + 1;
    while (*second == ' ')
    {
        ++second;
    }
    pl_draw_text_centered(first, center_x, y, 10, COLOR_TEXT, 1, COLOR_TEXT_SHADOW);
    pl_draw_text_centered(second, center_x, y + 11, 10, fade(COLOR_TEXT, 0.75f), 1,
                          COLOR_TEXT_SHADOW);
}

void screens_draw_select(game_t *const game)
{
    const float time = game->screen_time;
    DrawRectangleGradientV(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, (Color)
    {
        36, 20, 52, 255
    }
    ,
                           (Color)
                           {
                               12, 10, 20, 255
                           }
                           );
    for (int stripe = -2; stripe < 14; ++stripe)
    {
        const float x = fmodf((float)stripe * 60.0f + time * 20.0f, 840.0f) - 100.0f;
        DrawTriangle((Vector2)
        {
            x, 0.0f
        }
        , (Vector2)
        {
            x - 80.0f, (float)VIRTUAL_HEIGHT
        }
        ,
                     (Vector2)
                     {
                         x - 60.0f, (float)VIRTUAL_HEIGHT
                     }
                     , (Color)
                     {
                         255, 255, 255, 8
                     }
                     );
    }
    centered("CHOOSE YOUR FIGHTER", 12, 20, COLOR_GOLD);

    for (int fighter = 0; fighter < FIGHTER_COUNT; ++fighter)
    {
        const fighter_def_t *const def = roster_get_fighter((fighter_id_t)fighter);
        const int x = CARD_X + fighter * (CARD_WIDTH + CARD_GAP);
        const int center_x = x + CARD_WIDTH / 2;

        int owner = -1;
        for (int slot = 0; slot < MAX_PLAYERS; ++slot)
        {
            const player_slot_t *const player = &game->players[slot];
            if (player->joined && player->confirmed && player->fighter == (fighter_id_t)fighter)
            {
                owner = slot;
            }
        }

        Color card = def->hud_color;
        card.r = (unsigned char)(card.r / 4);
        card.g = (unsigned char)(card.g / 4);
        card.b = (unsigned char)(card.b / 4);
        DrawRectangle(x - 2, CARD_Y - 2, CARD_WIDTH + 4, CARD_HEIGHT + 4,
                      owner >= 0 ? player_colors[owner] : COLOR_INK);
        DrawRectangleGradientV(x, CARD_Y, CARD_WIDTH, CARD_HEIGHT, card,
                               (Color)
                               {
                                   14, 10, 20, 255
                               }
                               );

        const Vector2 feet =
        {
            (float)center_x, (float)CARD_Y + 128.0f
        }
        ;
        DrawEllipse((int)feet.x, (int)feet.y, 20.0f, 6.0f, COLOR_SHADOW);
        rig_draw_showcase(&def->look, feet, 2.0f, 1, time + (float)fighter, owner >= 0);

        pl_draw_text_centered(def->name, center_x, CARD_Y + 136, 20, def->hud_color, 2,
                              COLOR_TEXT_SHADOW);
        draw_tagline(def->tagline, center_x, CARD_Y + 160);
        draw_stat("POWER", def->stat_power, x + 10, CARD_Y + 186, def->hud_color);
        draw_stat("SPEED", def->stat_speed, x + 10, CARD_Y + 198, def->hud_color);
        draw_stat("RANGE", def->stat_range, x + 10, CARD_Y + 210, def->hud_color);
        pl_draw_text_centered(def->special_name, center_x, CARD_Y + 223, 10, COLOR_GOLD, 1,
                              COLOR_TEXT_SHADOW);

        /* Ready tag sits above the card so it never covers the pose. */
        if (owner >= 0)
        {
            char label[16];
            snprintf(label, sizeof(label), "%dP READY", owner + 1);
            const int width = MeasureText(label, 10) + 10;
            DrawRectangle(center_x - width / 2, CARD_Y - 16, width, 12, player_colors[owner]);
            DrawText(label, center_x - width / 2 + 5, CARD_Y - 15, 10, COLOR_INK);
        }
    }

    /* Cursors of players still choosing. */
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const player_slot_t *const player = &game->players[slot];
        if (!player->joined || player->confirmed)
        {
            continue;
        }
        const int x = CARD_X + (int)player->fighter * (CARD_WIDTH + CARD_GAP);
        const int bob = (int)(sinf(time * 8.0f) * 2.0f);
        char label[8];
        snprintf(label, sizeof(label), "%dP", slot + 1);
        DrawRectangleLinesEx((Rectangle)
        {
            (float)x - 3.0f, (float)CARD_Y - 3.0f,
                                          (float)CARD_WIDTH + 6.0f, (float)CARD_HEIGHT + 6.0f
                                          }
                                          ,
                             2.0f, player_colors[slot]);
        DrawRectangle(x + slot * 30, CARD_Y - 16 + bob, 26, 12, player_colors[slot]);
        DrawText(label, x + slot * 30 + 6, CARD_Y - 15 + bob, 10, COLOR_INK);
    }

    /* Seat list. */
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const player_slot_t *const player = &game->players[slot];
        const int x = 14 + slot * 156;
        char line[40];
        if (player->joined)
        {
            snprintf(line, sizeof(line), "%dP  %s", slot + 1, input_device_name(player->device));
            DrawText(line, x, 290, 10, player_colors[slot]);
        }
        else if (blink(game, 1.0f))
        {
            snprintf(line, sizeof(line), "%dP  PRESS ATTACK", slot + 1);
            DrawText(line, x, 290, 10, fade(COLOR_TEXT, 0.5f));
        }
    }
    centered("LEFT / RIGHT CHOOSE    ATTACK CONFIRM    DODGE BACK", 318, 10,
             fade(COLOR_TEXT, 0.75f));
    centered("MORE PLAYERS: PRESS ATTACK ON KEYS B OR A GAMEPAD", 332, 10, fade(COLOR_TEXT, 0.55f));
}

/* ========================================================================== */
/* Pause                                                                      */
/* ========================================================================== */

void screens_update_pause(game_t *const game)
{
    if (any_joined_pressed(game, INPUT_BUTTON_UP) || any_joined_pressed(game, INPUT_BUTTON_DOWN))
    {
        game->pause_selection = 1 - game->pause_selection;
        audio_play(game, SFX_MENU_MOVE, 0.0f);
    }
    if (any_joined_pressed(game, INPUT_BUTTON_DODGE))
    {
        game->paused = false;
        return;
    }
    if (any_joined_pressed(game, INPUT_BUTTON_ATTACK) ||
        any_joined_pressed(game, INPUT_BUTTON_START))
    {
        audio_play(game, SFX_MENU_CONFIRM, 0.0f);
        if (game->pause_selection == 0)
        {
            game->paused = false;
        }
        else
        {
            game_return_to_title(game);
        }
    }
}

void screens_draw_pause(game_t *const game)
{
    dim_screen(0.6f);
    centered("PAUSED", 110, 40, COLOR_GOLD);
    const char *const options[2] =
    {
        "RESUME", "QUIT TO TITLE"
    }
    ;
    for (int option = 0; option < 2; ++option)
    {
        const bool selected = game->pause_selection == option;
        char line[32];
        snprintf(line, sizeof(line), selected ? "> %s <" : "%s", options[option]);
        centered(line, 170 + option * 24, 20, selected ? COLOR_TEXT : fade(COLOR_TEXT, 0.5f));
    }
    centered("ATTACK + JUMP + DIRECTION: AIR ATTACKS (DOWN = DIVE KICK)", 250, 10,
             fade(COLOR_TEXT, 0.7f));
    centered("SPECIAL COSTS A METER BAR, OR A LITTLE HEALTH WHEN EMPTY", 264, 10,
             fade(COLOR_TEXT, 0.7f));
    centered("LAND A HIT, THEN PRESS SPECIAL TO CANCEL INTO IT", 278, 10, fade(COLOR_TEXT, 0.7f));
}

/* ========================================================================== */
/* Stage clear                                                                */
/* ========================================================================== */

void screens_update_stage_clear(game_t *const game, const float delta_seconds)
{
    (void)delta_seconds;
    const bool skip =
        game->screen_time > STAGE_CLEAR_MIN_SECONDS && confirm_pressed(game) && !game->demo_mode;
    if (skip || game->screen_time >= STAGE_CLEAR_SCREEN_SECONDS)
    {
        if (game->demo_mode)
        {
            game_return_to_title(game);
            return;
        }
        game_advance_stage(game);
    }
}

void screens_draw_stage_clear(game_t *const game)
{
    dim_screen(fminf(0.7f, game->screen_time * 1.5f));
    char line[48];
    snprintf(line, sizeof(line), "STAGE %d CLEAR!", game->level.stage_index + 1);
    centered(line, 90, 40, COLOR_GOLD);
    centered(level_get_stage(game->level.stage_index)->name, 136, 20, COLOR_TEXT);

    int row = 0;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const player_slot_t *const player = &game->players[slot];
        if (!player->joined)
        {
            continue;
        }
        snprintf(line, sizeof(line), "%dP %-5s %07d", slot + 1,
                 roster_get_fighter(player->fighter)->name, player->score);
        centered(line, 176 + row * 22, 20, player_colors[slot]);
        ++row;
    }
}

/* ========================================================================== */
/* Game over / continue                                                       */
/* ========================================================================== */

void screens_update_game_over(game_t *const game, const float delta_seconds)
{
    if (game->demo_mode)
    {
        if (game->screen_time > DEMO_GAME_OVER_SECONDS)
        {
            game_return_to_title(game);
        }
        return;
    }

    game->continue_timer -= delta_seconds;
    if (game->continue_timer <= 0.0f)
    {
        game_return_to_title(game);
        return;
    }

    /* Faster countdown when someone mashes. */
    if (any_joined_pressed(game, INPUT_BUTTON_ATTACK) &&
        !any_joined_pressed(game, INPUT_BUTTON_START))
    {
        game->continue_timer = floorf(game->continue_timer);
    }
    if (any_joined_pressed(game, INPUT_BUTTON_START))
    {
        for (int slot = 0; slot < MAX_PLAYERS; ++slot)
        {
            player_slot_t *const player = &game->players[slot];
            if (!player->joined)
            {
                continue;
            }
            player->lives = STARTING_LIVES;
            player->out = false;
            player->score = 0;
            player->respawn_timer = 0.05f;
        }
        audio_play(game, SFX_MENU_CONFIRM, 0.0f);
        game_set_screen(game, GAME_SCREEN_PLAYING);
    }
}

void screens_draw_game_over(game_t *const game)
{
    dim_screen(0.65f);
    if (game->demo_mode)
    {
        centered("GAME OVER", 140, 40, COLOR_HOT);
        return;
    }
    centered("CONTINUE?", 90, 40, COLOR_GOLD);
    char number[8];
    snprintf(number, sizeof(number), "%d", (int)game->continue_timer);
    centered(number, 150, 60, COLOR_TEXT);
    if (blink(game, 0.8f))
    {
        centered("PRESS START", 236, 20, COLOR_TEXT);
    }
}

/* ========================================================================== */
/* Victory                                                                    */
/* ========================================================================== */

void screens_update_victory(game_t *const game, const float delta_seconds)
{
    (void)delta_seconds;
    if (game->screen_time > VICTORY_MIN_SECONDS && confirm_pressed(game))
    {
        game_return_to_title(game);
    }
}

void screens_draw_victory(game_t *const game)
{
    const float time = game->screen_time;
    background_draw(STAGE_THEME_ROOFTOPS, 3200.0f + time * 6.0f, time);
    dim_screen(0.35f);
    centered("THE CITY IS YOURS", 40, 40, COLOR_GOLD);
    centered("The Grime Gang is finished. For tonight.", 88, 10, COLOR_TEXT);

    int shown = 0;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const player_slot_t *const player = &game->players[slot];
        if (!player->joined)
        {
            continue;
        }
        const fighter_def_t *const def = roster_get_fighter(player->fighter);
        const float x = 170.0f + (float)shown * 100.0f;
        const Vector2 feet =
        {
            x, 290.0f
        }
        ;
        DrawEllipse((int)feet.x, (int)feet.y, 18.0f, 5.0f, COLOR_SHADOW);
        rig_draw_showcase(&def->look, feet, 1.8f, 1, time + (float)slot, true);
        char line[24];
        snprintf(line, sizeof(line), "%07d", player->score);
        pl_draw_text_centered(line, (int)x, 300, 10, player_colors[slot], 1, COLOR_TEXT_SHADOW);
        ++shown;
    }
    if (time > VICTORY_MIN_SECONDS && blink(game, 1.0f))
    {
        centered("THANKS FOR PLAYING - PRESS START", 330, 10, COLOR_TEXT);
    }
}
