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

#include "hud.h"
#include "particles.h"
#include "rival.h"
#include "roster.h"
#include "screens.h"
#include "tracks.h"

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
    if (screen != GAME_SCREEN_RACING && screen != GAME_SCREEN_RESULTS)
    {
        audio_play_music(game, MUSIC_TITLE);
    }
}

static void begin_race(game_t *const game, const int track_index, const bool time_trial,
                       const int *const grid)
{
    race_begin(game, track_index, time_trial, grid);
    background_prepare(game, game->track.venue);
    render_snap_camera(game);
    game_set_screen(game, GAME_SCREEN_RACING);
    audio_play_music(game, audio_music_for_venue(game->track.venue));
}

void game_cup_table(const game_t *const game, int out_roster_ids[ROSTER_COUNT])
{
    for (int index = 0; index < ROSTER_COUNT; ++index)
    {
        out_roster_ids[index] = index;
    }
    /* Insertion sort, most points first; ties keep roster order. */
    for (int index = 1; index < ROSTER_COUNT; ++index)
    {
        const int id = out_roster_ids[index];
        int position = index;
        while (position > 0 && game->cup.points[out_roster_ids[position - 1]] < game->cup.points[id])
        {
            out_roster_ids[position] = out_roster_ids[position - 1];
            --position;
        }
        out_roster_ids[position] = id;
    }
}

int game_cup_player_place(const game_t *const game)
{
    int table[ROSTER_COUNT];
    game_cup_table(game, table);
    for (int index = 0; index < ROSTER_COUNT; ++index)
    {
        if (table[index] == ROSTER_PLAYER)
        {
            return index + 1;
        }
    }
    return ROSTER_COUNT;
}

void game_start_cup(game_t *const game, const int venue)
{
    memset(&game->cup, 0, sizeof(game->cup));
    game->cup.active = true;
    game->cup.venue = venue;
    game_start_cup_race(game);
}

void game_start_cup_race(game_t *const game)
{
    cup_state_t *const cup = &game->cup;
    const int track_index = cup->venue * TRACKS_PER_VENUE + cup->race_index;
    if (cup->race_index == 0)
    {
        begin_race(game, track_index, false, NULL);
        return;
    }
    /* Later races line up in reverse championship order: the leader starts
     * at the back. */
    int table[ROSTER_COUNT];
    game_cup_table(game, table);
    int grid[RIDER_COUNT];
    for (int slot = 0; slot < RIDER_COUNT; ++slot)
    {
        grid[slot] = table[ROSTER_COUNT - 1 - slot];
    }
    begin_race(game, track_index, false, grid);
}

void game_start_time_trial(game_t *const game, const int track_index)
{
    game->cup.active = false;
    begin_race(game, track_index, true, NULL);
}

void game_start_exhibition(game_t *const game, const int track_index)
{
    game->cup.active = false;
    begin_race(game, track_index, false, NULL);
}

void game_start_practice(game_t *const game, const int track_index, const float x,
                         const int lane)
{
    game->cup.active = false;
    race_begin_practice(game, track_index, x, lane);
    background_prepare(game, game->track.venue);
    render_snap_camera(game);
    game_set_screen(game, GAME_SCREEN_RACING);
    audio_play_music(game, audio_music_for_venue(game->track.venue));
}

void game_restart_race(game_t *const game)
{
    const race_state_t *const race = &game->race;
    if (game->cup.active)
    {
        game_start_cup_race(game);
    }
    else if (race->practice)
    {
        game_start_practice(game, race->track_index, race->practice_x, race->practice_lane);
    }
    else if (race->time_trial)
    {
        game_start_time_trial(game, race->track_index);
    }
    else
    {
        game_start_exhibition(game, race->track_index);
    }
}

void game_return_to_title(game_t *const game)
{
    entity_clear_all(game);
    memset(&game->race, 0, sizeof(game->race));
    game->race.player = ENTITY_HANDLE_NONE;
    game->cup.active = false;
    game->editor.testing = false;
    game->title_selection = 0;
    game->show_controls = false;
    background_prepare(game, 0);
    game_set_screen(game, GAME_SCREEN_TITLE);
}

void game_results_continue(game_t *const game)
{
    if (game->editor.testing)
    {
        editor_return_from_ride(game);
    }
    else if (game->cup.active)
    {
        game_set_screen(game, GAME_SCREEN_STANDINGS);
    }
    else
    {
        game->track_cursor = game->race.track_index;
        game_set_screen(game, GAME_SCREEN_TRACK_SELECT);
    }
}

void game_standings_continue(game_t *const game)
{
    cup_state_t *const cup = &game->cup;
    if (cup->race_index + 1 < TRACKS_PER_VENUE)
    {
        cup->race_index += 1;
        game_start_cup_race(game);
        return;
    }
    const bool was_unlocked = save_venue_unlocked(&game->save, cup->venue + 1);
    cup->final_place = game_cup_player_place(game);
    cup->new_record = save_record_cup(&game->save, cup->venue, cup->final_place);
    cup->unlocked_next = cup->venue + 1 < VENUE_COUNT && !was_unlocked &&
                         save_venue_unlocked(&game->save, cup->venue + 1);
    save_write(&game->save);
    entity_clear_all(game);
    game_set_screen(game, GAME_SCREEN_TROPHY);
    audio_play(game, SFX_FANFARE, 0.0f);
}

void game_shake(game_t *const game, const float strength)
{
    if (strength > game->shake_strength)
    {
        game->shake_strength = strength;
    }
}

/* ========================================================================== */
/* Racing                                                                     */
/* ========================================================================== */

void game_step_race(game_t *const game, const float delta_seconds)
{
    race_update(game, delta_seconds);
    particles_update(game, delta_seconds);
    render_update_camera(game, delta_seconds);
    entity_flush_destroyed(game);
}

static void apply_cup_results(game_t *const game)
{
    cup_state_t *const cup = &game->cup;
    memset(cup->last_points, 0, sizeof(cup->last_points));
    for (int index = 0; index < game->race.rider_count; ++index)
    {
        const race_result_t *const result = &game->race.results[index];
        if (result->roster_id >= 0 && result->roster_id < ROSTER_COUNT)
        {
            cup->points[result->roster_id] += result->points;
            cup->last_points[result->roster_id] = result->points;
        }
    }
}

static void step_racing(game_t *const game, const float delta_seconds)
{
    if (input_pressed(game, INPUT_BUTTON_PAUSE) && game->race.phase != RACE_PHASE_OVER)
    {
        game->paused = true;
        game->pause_selection = 0;
        audio_play(game, SFX_MENU_MOVE, 0.0f);
        return;
    }

    game_step_race(game, delta_seconds);

    if (race_results_ready(game))
    {
        if (game->cup.active)
        {
            apply_cup_results(game);
        }
        game->results_selection = 0;
        game_set_screen(game, GAME_SCREEN_RESULTS);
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
        case GAME_SCREEN_CUP_SELECT:
            screens_update_cup_select(game, delta_seconds);
            break;
        case GAME_SCREEN_TRACK_SELECT:
            screens_update_track_select(game, delta_seconds);
            break;
        case GAME_SCREEN_RACING:
            if (game->paused)
            {
                screens_update_pause(game);
            }
            else
            {
                step_racing(game, delta_seconds);
            }
            break;
        case GAME_SCREEN_RESULTS:
            /* The pack keeps rolling behind the card. */
            game_step_race(game, delta_seconds);
            screens_update_results(game, delta_seconds);
            break;
        case GAME_SCREEN_STANDINGS:
            screens_update_standings(game, delta_seconds);
            break;
        case GAME_SCREEN_TROPHY:
            screens_update_trophy(game, delta_seconds);
            break;
        case GAME_SCREEN_EDITOR_SLOTS:
            editor_update_slots(game, delta_seconds);
            break;
        case GAME_SCREEN_EDITOR:
            editor_update(game, delta_seconds);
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
        case GAME_SCREEN_CUP_SELECT:
            screens_draw_cup_select(game);
            break;
        case GAME_SCREEN_TRACK_SELECT:
            screens_draw_track_select(game);
            break;
        case GAME_SCREEN_RACING:
            render_world(game);
            hud_draw(game);
            if (game->paused)
            {
                screens_draw_pause(game);
            }
            break;
        case GAME_SCREEN_RESULTS:
            render_world(game);
            hud_draw(game);
            screens_draw_results(game);
            break;
        case GAME_SCREEN_STANDINGS:
            screens_draw_standings(game);
            break;
        case GAME_SCREEN_TROPHY:
            screens_draw_trophy(game);
            break;
        case GAME_SCREEN_EDITOR_SLOTS:
            editor_draw_slots(game);
            break;
        case GAME_SCREEN_EDITOR:
            editor_draw(game);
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
    game->race.player = ENTITY_HANDLE_NONE;
    game->save.disabled = headless;
    save_load(&game->save);
    track_load(&game->track, 0);

    render_init(game);
    rival_init();
    audio_init(game);
    background_prepare(game, 0);
    screens_init(game);
    game_set_screen(game, GAME_SCREEN_TITLE);
}

void game_shutdown(game_t *const game)
{
    editor_shutdown(game);
    audio_shutdown(game);
    render_shutdown(game);
}

void game_frame(game_t *const game, const float frame_seconds)
{
    /* Rebinding every frame keeps TRACK_CUSTOM valid across a hot reload,
     * which resets this module's statics but not game_t. */
    editor_bind(game);
    if (!game->headless)
    {
        handle_window_keys(game);
        input_poll(game);
        /* The editor reads raw keys and the mouse once per frame. */
        editor_handle_input(game);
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
