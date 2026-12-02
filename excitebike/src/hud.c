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

#include "game.h"
#include "race.h"
#include "render.h"
#include "rival.h"
#include "roster.h"
#include "track.h"
#include "tracks.h"

static const Color HUD_INK =
{
    14, 12, 20, 255
}
;
static const Color HUD_PAPER =
{
    244, 238, 226, 255
}
;
static const Color HUD_MUTED =
{
    160, 156, 170, 255
}
;
static const Color HUD_GOLD =
{
    255, 210, 90, 255
}
;

#define LAP_MAP_LEFT 430.0f
#define LAP_MAP_RIGHT 850.0f
#define LAP_MAP_Y 40.0f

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

void hud_draw_panel(const Rectangle bounds, const Color fill, const Color edge)
{
    DrawRectangleRounded(bounds, 0.18f, 6, fill);
    DrawRectangleRoundedLinesEx(bounds, 0.18f, 6, 2.0f, edge);
}

/* ========================================================================== */
/* Pieces                                                                     */
/* ========================================================================== */

static void draw_position(const game_t *const game, const entity_t *const player)
{
    const race_state_t *const race = &game->race;
    char text[32];
    if (race->practice)
    {
        pl_draw_text_shadowed("TEST", 22, 12, 30, HUD_GOLD, 2, HUD_INK);
    }
    else if (race->time_trial)
    {
        pl_draw_text_shadowed("SOLO", 22, 12, 30, HUD_GOLD, 2, HUD_INK);
    }
    else
    {
        pl_draw_text_shadowed(race_ordinal(player->place), 22, 6, 40, HUD_PAPER, 3, HUD_INK);
        snprintf(text, sizeof(text), "/%d", race->rider_count);
        pl_draw_text_shadowed(text, 98, 22, 20, HUD_MUTED, 2, HUD_INK);
    }
    const int lap =
        player->laps_done + 1 > game->track.laps ? game->track.laps : player->laps_done + 1;
    snprintf(text, sizeof(text), "LAP %d/%d", lap < 1 ? 1 : lap, game->track.laps);
    pl_draw_text_shadowed(text, 150, 10, 22, HUD_PAPER, 2, HUD_INK);

    char clock[24];
    hud_format_time(race->clock, clock, sizeof(clock));
    pl_draw_text_shadowed(clock, 150, 36, 20, HUD_MUTED, 2, HUD_INK);

    if (player->best_lap > 0.0f)
    {
        char best[24];
        hud_format_time(player->best_lap, best, sizeof(best));
        snprintf(text, sizeof(text), "BEST %s", best);
        pl_draw_text_shadowed(text, 270, 36, 16, HUD_MUTED, 2, HUD_INK);
    }
}

static void draw_lap_map(const game_t *const game)
{
    const track_state_t *const track = &game->track;
    const float width = LAP_MAP_RIGHT - LAP_MAP_LEFT;

    /* The track's profile, squashed into a strip. */
    const int samples = 140;
    float highest = 1.0f;
    for (int cell = 0; cell < track->cell_count; ++cell)
    {
        highest = fmaxf(highest, track->heights[cell]);
    }
    const Color ground = (Color)
    {
        90, 84, 96, 255
    }
    ;
    for (int sample = 0; sample < samples; ++sample)
    {
        const float x0 = LAP_MAP_LEFT + width * (float)sample / (float)samples;
        const float x1 = LAP_MAP_LEFT + width * (float)(sample + 1) / (float)samples;
        const float h0 = track_height_at(track, track->length * (float)sample / (float)samples);
        const float h1 =
            track_height_at(track, track->length * (float)(sample + 1) / (float)samples);
        render_fill_quad((Vector2)
        {
            x0, LAP_MAP_Y - h0 / highest * 16.0f
        }
        ,
                         (Vector2)
                         {
                             x1, LAP_MAP_Y - h1 / highest * 16.0f
                         }
                         ,
                         (Vector2)
                         {
                             x1, LAP_MAP_Y + 2.0f
                         }
                         , (Vector2)
                         {
                             x0, LAP_MAP_Y + 2.0f
                         }
                         ,
                         ground);
    }
    DrawRectangleRec((Rectangle)
    {
        LAP_MAP_LEFT, LAP_MAP_Y + 2.0f, width, 2.0f
    }
    , HUD_MUTED);
    DrawRectangleRec((Rectangle)
    {
        LAP_MAP_LEFT - 2.0f, LAP_MAP_Y - 22.0f, 3.0f, 28.0f
    }
    , HUD_PAPER);

    /* Riders, player last so it sits on top. */
    const entity_t *player = NULL;
    for (int slot = 0; slot < game->race.rider_count; ++slot)
    {
        const entity_t *const rider = race_rider_const(game, slot);
        if (rider == NULL)
        {
            continue;
        }
        if (entity_has_flag(rider, ENTITY_FLAG_PLAYER))
        {
            player = rider;
            continue;
        }
        const float x = LAP_MAP_LEFT + width * track_lap_fraction(track, fmaxf(rider->x, 0.0f));
        DrawCircleV((Vector2)
        {
            x, LAP_MAP_Y + 10.0f
        }
        , 5.0f, roster_get(rider->roster_id)->jersey);
        DrawCircleLinesV((Vector2)
        {
            x, LAP_MAP_Y + 10.0f
        }
        , 5.0f, HUD_INK);
    }
    if (player != NULL)
    {
        const float x = LAP_MAP_LEFT + width * track_lap_fraction(track, fmaxf(player->x, 0.0f));
        render_fill_triangle(
            (Vector2)
            {
                x - 8.0f, LAP_MAP_Y + 20.0f
            }
            , (Vector2)
            {
                x + 8.0f, LAP_MAP_Y + 20.0f
            }
            ,
            (Vector2)
            {
                x, LAP_MAP_Y + 6.0f
            }
            , roster_get(player->roster_id)->jersey);
    }
}

static void draw_gauges(const game_t *const game, const entity_t *const player)
{
    /* Heat: twelve segments, green to red. */
    const float left = 930.0f;
    const float top = 12.0f;
    const int segments = 12;
    const float segment_width = 18.0f;
    const bool stalled = player->stall_timer > 0.0f;
    const bool warning = player->heat > HEAT_WARNING;
    const bool flash = fmodf(game->time * 6.0f, 1.0f) < 0.5f;
    pl_draw_text_shadowed("HEAT", (int)left, (int)top, 16,
                          (warning && flash) || stalled ? (Color)
                          {
                              255, 90, 70, 255
                          }
                          : HUD_MUTED,
                          2, HUD_INK);
    for (int segment = 0; segment < segments; ++segment)
    {
        const float fraction = (float)segment / (float)(segments - 1);
        const Color hot = fraction < 0.5f
                              ? render_mix((Color)
                              {
                                  90, 210, 110, 255
                              }
                              ,
                                           (Color)
                                           {
                                               250, 210, 60, 255
                                           }
                                           , fraction * 2.0f)
                              : render_mix((Color)
                              {
                                  250, 210, 60, 255
                              }
                              ,
                                           (Color)
                                           {
                                               240, 60, 50, 255
                                           }
                                           , (fraction - 0.5f) * 2.0f);
        const bool lit = player->heat * (float)segments > (float)segment + 0.05f;
        const Rectangle box =
        {
            left + 52.0f + (float)segment * (segment_width + 3.0f), top + 2.0f,
                                segment_width, 14.0f
                                }
                                ;
        DrawRectangleRec(box, lit ? hot : (Color)
        {
            40, 38, 48, 255
        }
        );
    }
    if (stalled)
    {
        pl_draw_text_shadowed("ENGINE OVERHEATED", (int)left + 52, (int)top + 22, 18,
                              flash ? (Color)
                              {
                                  255, 90, 70, 255
                              }
                              : HUD_PAPER, 2, HUD_INK);
    }
    else
    {
        char speed[32];
        snprintf(speed, sizeof(speed), "%3d KM/H", (int)(player->speed * 0.3f));
        pl_draw_text_shadowed(speed, (int)left + 52, (int)top + 22, 22, HUD_PAPER, 2, HUD_INK);
        if (player->ctl_turbo && player->on_ground)
        {
            pl_draw_text_shadowed("TURBO", (int)left + 180, (int)top + 24, 18, HUD_GOLD, 2,
                                  HUD_INK);
        }
    }
}

static void draw_start_lights(const game_t *const game)
{
    const race_state_t *const race = &game->race;
    const bool counting = race->phase == RACE_PHASE_COUNTDOWN;
    const bool just_started = race->phase == RACE_PHASE_RUNNING && race->clock < 0.9f;
    if (!counting && !just_started)
    {
        return;
    }
    const float center = (float)VIRTUAL_WIDTH * 0.5f;
    const Rectangle panel =
    {
        center - 120.0f, 120.0f, 240.0f, 84.0f
    }
    ;
    hud_draw_panel(panel, (Color)
    {
        16, 14, 22, 220
    }
    , (Color)
    {
        90, 86, 100, 255
    }
    );
    const int lit = counting ? (int)floorf(race->phase_time) + 1 : 3;
    for (int light = 0; light < 3; ++light)
    {
        const Vector2 at =
        {
            center - 70.0f + (float)light * 70.0f, 162.0f
        }
        ;
        Color color = (Color)
        {
            50, 30, 30, 255
        }
        ;
        if (just_started)
        {
            color = (Color)
            {
                80, 240, 110, 255
            }
            ;
        }
        else if (light < lit)
        {
            color = (Color)
            {
                250, 70, 50, 255
            }
            ;
        }
        DrawCircleV(at, 24.0f, (Color)
        {
            20, 18, 24, 255
        }
        );
        DrawCircleV(at, 20.0f, color);
    }
    if (just_started)
    {
        pl_draw_text_centered("GO!", (int)center, 220, 56, (Color)
        {
            120, 255, 140, 255
        }
        , 4,
                              HUD_INK);
    }
}

static void draw_intro_card(const game_t *const game)
{
    const race_state_t *const race = &game->race;
    if (race->phase != RACE_PHASE_INTRO && race->phase != RACE_PHASE_COUNTDOWN)
    {
        return;
    }
    const track_def_t *const def = tracks_get(race->track_index);
    const venue_def_t *const venue = tracks_venue(game->track.venue);
    char code[16];
    tracks_code(race->track_index, code, sizeof(code));
    char title[96];
    snprintf(title, sizeof(title), "%s  %s", code, def != NULL ? def->name : "?");
    const float fade =
        race->phase == RACE_PHASE_INTRO ? fminf(1.0f, race->phase_time * 3.0f) : 1.0f;
    DrawRectangleGradientH(0, 222, VIRTUAL_WIDTH / 2, 78, (Color)
    {
        10, 8, 16, 0
    }
    ,
                           render_with_alpha((Color)
                           {
                               10, 8, 16, 255
                           }
                           , 0.6f * fade));
    DrawRectangleGradientH(VIRTUAL_WIDTH / 2, 222, VIRTUAL_WIDTH / 2, 78,
                           render_with_alpha((Color)
                           {
                               10, 8, 16, 255
                           }
                           , 0.6f * fade),
                           (Color)
                           {
                               10, 8, 16, 0
                           }
                           );
    pl_draw_text_centered(title, VIRTUAL_WIDTH / 2, 230, 34, render_with_alpha(HUD_PAPER, fade), 3,
                          render_with_alpha(HUD_INK, fade));
    char line[96];
    if (race->time_trial)
    {
        snprintf(line, sizeof(line), "%s  -  time trial, %d laps", venue->name, game->track.laps);
    }
    else if (game->cup.active)
    {
        snprintf(line, sizeof(line), "%s Cup  -  race %d of %d  -  %d laps", venue->name,
                 game->cup.race_index + 1, TRACKS_PER_VENUE, game->track.laps);
    }
    else
    {
        snprintf(line, sizeof(line), "%s  -  %d laps", venue->name, game->track.laps);
    }
    pl_draw_text_centered(line, VIRTUAL_WIDTH / 2, 270, 20, render_with_alpha(HUD_MUTED, fade), 2,
                          render_with_alpha(HUD_INK, fade));
}

static void draw_finish_banner(const game_t *const game, const entity_t *const player)
{
    if (!entity_has_flag(player, ENTITY_FLAG_FINISHED))
    {
        return;
    }
    char text[64];
    char time_text[24];
    hud_format_time(player->finish_time, time_text, sizeof(time_text));
    if (game->race.time_trial)
    {
        snprintf(text, sizeof(text), "FINISHED  %s", time_text);
    }
    else
    {
        snprintf(text, sizeof(text), "FINISHED %s  %s", race_ordinal(player->place), time_text);
    }
    pl_draw_text_centered(text, VIRTUAL_WIDTH / 2, 110, 40, HUD_GOLD, 3, HUD_INK);
}

/* ========================================================================== */
/* Public                                                                     */
/* ========================================================================== */

void hud_draw(const game_t *const game)
{
    const entity_t *const player = race_player_const(game);
    DrawRectangleGradientV(0, 0, VIRTUAL_WIDTH, HUD_HEIGHT + 10, (Color)
    {
        10, 8, 16, 200
    }
    ,
                           (Color)
                           {
                               10, 8, 16, 0
                           }
                           );
    if (player == NULL)
    {
        return;
    }
    draw_position(game, player);
    draw_lap_map(game);
    draw_gauges(game, player);
    draw_intro_card(game);
    draw_start_lights(game);
    if (game->screen == GAME_SCREEN_RACING)
    {
        draw_finish_banner(game, player);
    }
    if (game->debug_draw)
    {
        char text[96];
        snprintf(text, sizeof(text), "x %.0f  lap %d  spd %.0f  pitch %.2f  wheelie %.2f  air %.2f",
                 player->x, player->laps_done, player->speed, player->pitch, player->wheelie,
                 player->air_time);
        pl_draw_text_shadowed(text, 20, VIRTUAL_HEIGHT - 28, 16, WHITE, 1, BLACK);
    }
}
