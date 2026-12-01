/*
 * game.c
 * ----------------------------------------------------------------------------
 * Top level flow and the fixed timestep loop (see game.h for the order in
 * which systems run).
 * ----------------------------------------------------------------------------
 */

#include "game.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"

#include "guard.h"
#include "hazards.h"
#include "hud.h"
#include "particles.h"
#include "player.h"
#include "screens.h"
#include "stages.h"

#define MAX_FRAME_SECONDS     0.25f
#define SHAKE_DECAY           10.0f

/* ========================================================================== */
/* Flow                                                                       */
/* ========================================================================== */

void game_set_screen(game_t *const game, const game_screen_t screen)
{
    game->screen = screen;
    game->screen_time = 0.0f;
    game->paused = false;
    input_flush(game);
    if (screen == GAME_SCREEN_TITLE || screen == GAME_SCREEN_SELECT ||
        screen == GAME_SCREEN_ENDING)
    {
        audio_play_music(game, MUSIC_TITLE);
    }
}

void game_start_stage(game_t *const game, const int stage_index)
{
    game->bot.active = false;
    level_load_stage(game, stage_index);
    game_set_screen(game, GAME_SCREEN_PLAYING);
    audio_play_music(game, audio_music_for_district(game->level.district));
}

void game_return_to_title(game_t *const game)
{
    game->bot.active = false;
    entity_clear_all(game);
    game->title_selection = 0;
    game->show_controls = false;
    game_set_screen(game, GAME_SCREEN_TITLE);
}

void game_shake(game_t *const game, const float strength)
{
    if (strength > game->shake_strength)
    {
        game->shake_strength = strength;
    }
}

/* ========================================================================== */
/* Playing                                                                    */
/* ========================================================================== */

void game_step_world(game_t *const game, const float delta_seconds)
{
    player_update(game, delta_seconds);
    guard_update(game, delta_seconds);
    hazards_update(game, delta_seconds);
    level_update(game, delta_seconds);
    particles_update(game, delta_seconds);
    entity_flush_destroyed(game);
}

/* Fills the clear card and records the result. */
static void finish_stage(game_t *const game)
{
    const level_state_t *const level = &game->level;
    const stage_def_t *const stage = stages_get(level->stage_index);
    clear_report_t *const report = &game->clear;
    report->stage_index = level->stage_index;
    report->time = level->clear_time;
    report->charms = level->charms_taken;
    report->charm_total = level->charm_total;
    report->deaths = level->deaths;
    report->par_beaten = level->clear_time <= stage->par_seconds;
    report->new_best = save_record_clear(&game->save, level->stage_index, level->clear_time,
                                         level->charms_taken);
    report->best_time = game->save.stages[level->stage_index].best_time;
    game->clear_selection = 0;
    audio_play(game, SFX_CLEAR, 0.0f);
    game_set_screen(game, GAME_SCREEN_CLEAR);
}

static void step_playing(game_t *const game, const float delta_seconds)
{
    if (input_pressed(game, INPUT_BUTTON_PAUSE))
    {
        game->paused = true;
        game->pause_selection = 0;
        audio_play(game, SFX_MENU_MOVE, 0.0f);
        return;
    }
    if (input_pressed(game, INPUT_BUTTON_RESTART) && !game->level.cleared)
    {
        level_restart_attempt(game);
        return;
    }

    game_step_world(game, delta_seconds);

    if (game->level.cleared && game->level.clear_timer >= CLEAR_CARD_DELAY)
    {
        finish_stage(game);
    }
}

/* ========================================================================== */
/* Loop                                                                       */
/* ========================================================================== */

static void update_shake(game_t *const game, const float delta_seconds)
{
    game->shake_strength *= expf(-SHAKE_DECAY * delta_seconds);
    if (game->shake_strength < 0.2f)
    {
        game->shake_strength = 0.0f;
    }
    game->shake_offset.x = pl_random_float_range(-1.0f, 1.0f) * game->shake_strength;
    game->shake_offset.y = pl_random_float_range(-1.0f, 1.0f) * game->shake_strength;
}

/* One fixed simulation step for whatever screen is up. */
static void step(game_t *const game, const float delta_seconds)
{
    game->screen_time += delta_seconds;
    game->time += delta_seconds;
    background_update(game, delta_seconds);
    update_shake(game, delta_seconds);

    switch (game->screen)
    {
        case GAME_SCREEN_TITLE:
            screens_update_title(game, delta_seconds);
            break;
        case GAME_SCREEN_SELECT:
            screens_update_select(game, delta_seconds);
            break;
        case GAME_SCREEN_PLAYING:
            if (game->paused)
            {
                screens_update_pause(game);
            }
            else
            {
                step_playing(game, delta_seconds);
            }
            break;
        case GAME_SCREEN_CLEAR:
            /* The courtyard keeps glowing behind the card. */
            level_update(game, delta_seconds);
            particles_update(game, delta_seconds);
            entity_flush_destroyed(game);
            screens_update_clear(game, delta_seconds);
            break;
        case GAME_SCREEN_ENDING:
            screens_update_ending(game, delta_seconds);
            break;
        default:
            break;
    }
}

/* Keys that act once per rendered frame, outside the simulation. */
static void handle_window_keys(game_t *const game)
{
    if (IsKeyPressed(KEY_F11))
    {
        ToggleBorderlessWindowed();
    }
    if (IsKeyPressed(KEY_F1))
    {
        game->debug_draw = !game->debug_draw;
    }
}

static void draw(game_t *const game)
{
    BeginTextureMode(game->render.canvas);
    ClearBackground(BLACK);
    switch (game->screen)
    {
        case GAME_SCREEN_TITLE:
            screens_draw_title(game);
            break;
        case GAME_SCREEN_SELECT:
            screens_draw_select(game);
            break;
        case GAME_SCREEN_PLAYING:
            render_world(game);
            hud_draw(game);
            if (game->paused)
            {
                screens_draw_pause(game);
            }
            break;
        case GAME_SCREEN_CLEAR:
            render_world(game);
            hud_draw(game);
            screens_draw_clear(game);
            break;
        case GAME_SCREEN_ENDING:
            screens_draw_ending(game);
            break;
        default:
            break;
    }
    EndTextureMode();

    BeginDrawing();
    ClearBackground(BLACK);
    render_present(game);
    EndDrawing();
}

/* ========================================================================== */
/* Lifetime                                                                   */
/* ========================================================================== */

void game_init(game_t *const game, const bool headless)
{
    memset(game, 0, sizeof(*game));
    game->headless = headless;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        game->entities[index].brain_index = -1;
    }
    game->level.player = ENTITY_HANDLE_NONE;
    game->save.disabled = headless;
    save_load(&game->save);

    render_init(game);
    guard_init();
    audio_init(game);
    background_prepare(game, 0);
    screens_init(game);
    game_set_screen(game, GAME_SCREEN_TITLE);
}

void game_shutdown(game_t *const game)
{
    audio_shutdown(game);
    background_unload(game);
    render_shutdown(game);
}

void game_frame(game_t *const game, const float frame_seconds)
{
    if (!game->headless)
    {
        handle_window_keys(game);
        input_poll(game);
    }

    game->accumulator += frame_seconds < MAX_FRAME_SECONDS ? frame_seconds : MAX_FRAME_SECONDS;
    int steps = 0;
    while (game->accumulator >= FIXED_TIMESTEP && steps < MAX_STEPS_PER_FRAME)
    {
        step(game, FIXED_TIMESTEP);
        input_end_step(game);
        game->accumulator -= FIXED_TIMESTEP;
        ++steps;
    }
    if (steps == MAX_STEPS_PER_FRAME)
    {
        game->accumulator = 0.0f; /* fell too far behind: drop the backlog */
    }

    if (!game->headless)
    {
        audio_update(game);
        draw(game);
    }
}
