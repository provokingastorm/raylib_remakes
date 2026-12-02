/*
 * hud.c
 * ----------------------------------------------------------------------------
 * In game HUD (see hud.h).  Everything is drawn in virtual canvas pixels.
 * ----------------------------------------------------------------------------
 */

#include "hud.h"

#include <math.h>
#include <stdio.h>

#include "petelib_text.h"

#include "fighter.h"
#include "game.h"
#include "player.h"
#include "roster.h"

#define PANEL_X 6
#define PANEL_Y 6
#define PANEL_WIDTH 152
#define PANEL_HEIGHT 34
#define PANEL_GAP 5
#define HEALTH_BAR_WIDTH 104
#define HEALTH_BAR_HEIGHT 6
#define METER_PIP_WIDTH 32
#define METER_PIP_GAP 3
#define TRAIL_SPEED 60.0f /* hp per second the red trail catches up */
#define BOSS_BAR_WIDTH 300
#define BOSS_BAR_Y 338

/* The red "recent damage" trail behind each health bar.  Pure presentation,
 * so it lives here rather than in the simulation. */
static float health_trail[MAX_PLAYERS];
static float boss_trail;

static Color fade(const Color color, const float alpha)
{
    Color result = color;
    result.a = (unsigned char)((float)color.a * alpha);
    return result;
}

static void text(const char *const string, const int x, const int y, const int size,
                 const Color color)
{
    pl_draw_text_shadowed(string, x, y, size, color, 1, COLOR_TEXT_SHADOW);
}

/* A health bar with a trailing damage indicator. */
static void draw_bar(const int x, const int y, const int width, const int height,
                     const float fraction, const float trail_fraction, const Color fill)
{
    DrawRectangle(x - 1, y - 1, width + 2, height + 2, COLOR_INK);
    DrawRectangle(x, y, width, height, COLOR_HEALTH_BACK);
    DrawRectangle(x, y, (int)((float)width * trail_fraction), height, (Color)
    {
        240, 70, 60, 255
    }
    );
    DrawRectangle(x, y, (int)((float)width * fraction), height, fill);
    DrawRectangle(x, y, (int)((float)width * fraction), 1, (Color)
    {
        255, 255, 255, 80
    }
    );
}

static void draw_player_panel(game_t *const game, const int slot_index, const float delta_seconds)
{
    const player_slot_t *const slot = &game->players[slot_index];
    const int x = PANEL_X + slot_index * (PANEL_WIDTH + PANEL_GAP);
    const int y = PANEL_Y;
    const bool blink = fmodf(game->time, 1.0f) < 0.6f;

    if (!slot->joined)
    {
        if (!game->demo_mode && blink)
        {
            text("PRESS START", x + 4, y + 4, 10, fade(COLOR_TEXT, 0.7f));
        }
        return;
    }

    const fighter_def_t *const def = roster_get_fighter(slot->fighter);
    DrawRectangle(x, y, PANEL_WIDTH, PANEL_HEIGHT, (Color)
    {
        20, 16, 28, 170
    }
    );
    DrawRectangle(x, y, 3, PANEL_HEIGHT, def->hud_color);

    char line[32];
    text(def->name, x + 7, y + 3, 10, def->hud_color);
    snprintf(line, sizeof(line), "x%d", slot->lives);
    text(line, x + 7 + MeasureText(def->name, 10) + 6, y + 3, 10, COLOR_TEXT);
    snprintf(line, sizeof(line), "%07d", slot->score);
    pl_draw_text_right_aligned(line, x + PANEL_WIDTH - 4, y + 3, 10, COLOR_TEXT, 1,
                               COLOR_TEXT_SHADOW);

    const entity_t *const entity = player_get_entity(game, slot_index);
    if (entity == NULL)
    {
        const char *const message = slot->out ? "PRESS START" : "GET READY";
        if (blink)
        {
            text(message, x + 7, y + 17, 10, slot->out ? COLOR_GOLD : COLOR_TEXT);
        }
        health_trail[slot_index] = 0.0f;
        return;
    }

    const float fraction = (float)entity->health / (float)entity->max_health;
    float *const trail = &health_trail[slot_index];
    if (*trail < fraction)
    {
        *trail = fraction;
    }
    else
    {
        *trail -= (TRAIL_SPEED / (float)entity->max_health) * delta_seconds;
        if (*trail < fraction)
        {
            *trail = fraction;
        }
    }
    const Color fill = fraction < 0.3f ? COLOR_HEALTH_LOW : COLOR_HEALTH;
    draw_bar(x + 7, y + 16, HEALTH_BAR_WIDTH, HEALTH_BAR_HEIGHT, fraction, *trail, fill);

    /* Special meter: one pip per bar, filling left to right. */
    for (int pip = 0; pip < (int)SPECIAL_METER_MAX; ++pip)
    {
        const int pip_x = x + 7 + pip * (METER_PIP_WIDTH + METER_PIP_GAP);
        const float filled = entity->special_meter - (float)pip;
        DrawRectangle(pip_x - 1, y + 25, METER_PIP_WIDTH + 2, 5, COLOR_INK);
        DrawRectangle(pip_x, y + 26, METER_PIP_WIDTH, 3, COLOR_HEALTH_BACK);
        if (filled >= 1.0f)
        {
            const bool pulse = fmodf(game->time * 4.0f, 1.0f) < 0.5f;
            DrawRectangle(pip_x, y + 26, METER_PIP_WIDTH, 3,
                          pulse ? COLOR_METER : (Color)
                          {
                              180, 240, 255, 255
                          }
                          );
        }
        else if (filled > 0.0f)
        {
            DrawRectangle(pip_x, y + 26, (int)((float)METER_PIP_WIDTH * filled), 3,
                          fade(COLOR_METER, 0.6f));
        }
    }

    /* Combo counter under the panel. */
    if (entity->combo_count >= 2)
    {
        snprintf(line, sizeof(line), "%d HITS", entity->combo_count);
        const float pop = entity->combo_timer > COMBO_TIMEOUT_SECONDS - 0.1f ? 1.0f : 0.0f;
        text(line, x + 7, y + PANEL_HEIGHT + 3 - (int)pop, 20,
             entity->combo_count >= 10 ? COLOR_GOLD : COLOR_TEXT);
    }
}

static void draw_boss_bar(game_t *const game, const float delta_seconds)
{
    const entity_t *const boss = entity_from_handle(game, game->level.boss);
    if (boss == NULL)
    {
        boss_trail = 1.0f;
        return;
    }
    const float fraction = (float)boss->health / (float)boss->max_health;
    if (boss_trail < fraction)
    {
        boss_trail = fraction;
    }
    boss_trail -= 0.25f * delta_seconds;
    if (boss_trail < fraction)
    {
        boss_trail = fraction;
    }

    const int x = (VIRTUAL_WIDTH - BOSS_BAR_WIDTH) / 2;
    text(roster_get_name(boss), x, BOSS_BAR_Y - 12, 10, COLOR_HOT);
    draw_bar(x, BOSS_BAR_Y, BOSS_BAR_WIDTH, 7, fraction, boss_trail, (Color)
    {
        240, 150, 40, 255
    }
    );
}

static void draw_banners(game_t *const game)
{
    const level_state_t *const level = &game->level;
    const stage_def_t *const stage = level_get_stage(level->stage_index);

    /* Stage title card slides in from the left. */
    if (level->intro_timer > 0.0f)
    {
        const float shown = STAGE_INTRO_SECONDS - level->intro_timer;
        const float slide = fminf(1.0f, shown * 4.0f);
        const float out = level->intro_timer < 0.4f ? level->intro_timer / 0.4f : 1.0f;
        const int center = (int)((float)VIRTUAL_WIDTH * 0.5f * slide);
        char line[32];
        snprintf(line, sizeof(line), "STAGE %d", level->stage_index + 1);
        DrawRectangle(0, 120, VIRTUAL_WIDTH, 64, fade((Color)
        {
            20, 16, 28, 200
        }
        , out));
        pl_draw_text_centered(line, center, 126, 20, fade(COLOR_GOLD, out), 2, COLOR_TEXT_SHADOW);
        pl_draw_text_centered(stage->name, center, 148, 20, fade(COLOR_TEXT, out), 2,
                              COLOR_TEXT_SHADOW);
        pl_draw_text_centered(stage->subtitle, center, 170, 10, fade(COLOR_TEXT, out * 0.8f), 1,
                              COLOR_TEXT_SHADOW);
    }

    /* Boss warning. */
    if (level->boss_banner_timer > 0.0f)
    {
        const entity_t *const boss = entity_from_handle(game, level->boss);
        const bool flash = fmodf(level->boss_banner_timer, 0.4f) < 0.2f;
        DrawRectangle(0, 110, VIRTUAL_WIDTH, 50, (Color)
        {
            120, 20, 20, 150
        }
        );
        pl_draw_text_centered("WARNING", VIRTUAL_WIDTH / 2, 116, 20, flash ? COLOR_TEXT : COLOR_HOT,
                              2, COLOR_TEXT_SHADOW);
        if (boss != NULL)
        {
            pl_draw_text_centered(roster_get_name(boss), VIRTUAL_WIDTH / 2, 140, 10, COLOR_GOLD, 1,
                                  COLOR_TEXT_SHADOW);
        }
    }

    /* GO -> once a wave is cleared. */
    if (level->go_timer > 0.0f && !level->wave_active && fmodf(level->go_timer, 0.5f) < 0.32f)
    {
        const int x = VIRTUAL_WIDTH - 86;
        const int y = 150;
        pl_draw_text_shadowed("GO", x, y, 20, COLOR_GOLD, 2, COLOR_TEXT_SHADOW);
        DrawTriangle((Vector2)
        {
            (float)x + 34.0f, (float)y - 2.0f
        }
        ,
                     (Vector2)
                     {
                         (float)x + 34.0f, (float)y + 22.0f
                     }
                     ,
                     (Vector2)
                     {
                         (float)x + 56.0f, (float)y + 10.0f
                     }
                     , COLOR_GOLD);
    }

    /* Stage clear flourish while the last enemies blink out. */
    if (level->stage_cleared)
    {
        pl_draw_text_centered("ALL CLEAR!", VIRTUAL_WIDTH / 2, 140, 20, COLOR_GOLD, 2,
                              COLOR_TEXT_SHADOW);
    }
}

void hud_draw(game_t *const game)
{
    const float delta_seconds = GetFrameTime();
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        draw_player_panel(game, slot, delta_seconds);
    }
    draw_boss_bar(game, delta_seconds);
    draw_banners(game);

    if (game->demo_mode)
    {
        if (fmodf(game->time, 1.2f) < 0.8f)
        {
            pl_draw_text_centered("DEMO  -  PRESS START", VIRTUAL_WIDTH / 2, 316, 10, COLOR_TEXT, 1,
                                  COLOR_TEXT_SHADOW);
        }
    }
}
