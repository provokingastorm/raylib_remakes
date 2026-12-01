/*
 * devtools.c
 * ----------------------------------------------------------------------------
 * Track verification and scripted screenshot capture (see devtools.h).
 * ----------------------------------------------------------------------------
 */

#include "devtools.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bike.h"
#include "game.h"
#include "race.h"
#include "rider.h"
#include "rival.h"
#include "roster.h"
#include "save.h"
#include "track.h"
#include "tracks.h"

#define WAIT_TIMEOUT_FRAMES   (60 * 600)
#define JUMP_SPEED_COUNT      5
#define JUMP_SIM_SECONDS      4.0f

static const float jump_speeds[JUMP_SPEED_COUNT] = { 300.0f, 360.0f, 430.0f, 480.0f, 540.0f };

/* ========================================================================== */
/* Arguments                                                                  */
/* ========================================================================== */

devtools_mode_t devtools_parse_args(const int argc, char **const argv,
                                    capture_state_t *const capture)
{
    memset(capture, 0, sizeof(*capture));
    capture->verify_track = -1;
    for (int index = 1; index < argc; ++index)
    {
        if (strcmp(argv[index], "--verify") == 0)
        {
            capture->mode = DEVTOOLS_MODE_VERIFY;
        }
        else if (strcmp(argv[index], "--verify-track") == 0 && index + 1 < argc)
        {
            capture->mode = DEVTOOLS_MODE_VERIFY;
            capture->verify_track = atoi(argv[index + 1]) - 1;
            ++index;
        }
        else if (strcmp(argv[index], "--capture") == 0 && index + 1 < argc)
        {
            capture->mode = DEVTOOLS_MODE_CAPTURE;
            strncpy(capture->folder, argv[index + 1], sizeof(capture->folder) - 1);
            capture->folder[sizeof(capture->folder) - 1] = '\0';
            ++index;
        }
    }
    return capture->mode;
}

/* ========================================================================== */
/* Verify                                                                     */
/* ========================================================================== */

static const char *landing_name(const landing_t landing)
{
    switch (landing)
    {
        case LANDING_PERFECT: return "PERF";
        case LANDING_CLEAN:   return "clean";
        case LANDING_ROUGH:   return "ROUGH";
        case LANDING_HOP:     return "hop";
        default:              return "-";
    }
}

static const char *crash_name(const crash_cause_t cause)
{
    switch (cause)
    {
        case CRASH_LANDING: return "landing";
        case CRASH_CASED:   return "cased";
        case CRASH_LOOPED:  return "looped";
        case CRASH_BALE:    return "bale";
        case CRASH_RIDER:   return "rider";
        default:            return "?";
    }
}

/* Flies one lip at a held speed with perfect air control.  Writes a short
 * outcome; returns true for a perfect or clean landing. */
static bool fly_lip(const track_state_t *const track, const track_lip_t *const lip,
                    const float speed, char *const out, const size_t out_size)
{
    entity_t sim;
    memset(&sim, 0, sizeof(sim));
    sim.engine_power = speed / THROTTLE_SPEED;
    bike_place(&sim, track, lip->x - 2.0f, 1);
    sim.speed = speed;
    sim.vh = speed * lip->slope_before;
    sim.pitch = atanf(lip->slope_before);

    const bike_controls_t ground = { true, false, 0.0f, 0 };
    bool flying = false;
    for (float seconds = 0.0f; seconds < JUMP_SIM_SECONDS; seconds += FIXED_TIMESTEP)
    {
        bike_controls_t controls = ground;
        if (!sim.on_ground)
        {
            controls.lean = bike_air_lean(&sim, sim.landing_angle);
        }
        const unsigned int events = bike_step(track, &sim, &controls, FIXED_TIMESTEP);
        if ((events & BIKE_EVENT_TAKEOFF) != 0u)
        {
            flying = true;
        }
        if ((events & BIKE_EVENT_CRASHED) != 0u)
        {
            snprintf(out, out_size, "X-%s@%+.0f", crash_name(sim.crash_cause), sim.x - lip->x);
            return false;
        }
        if ((events & BIKE_EVENT_LANDED) != 0u)
        {
            snprintf(out, out_size, "%s@%+.0f", landing_name(sim.last_landing), sim.x - lip->x);
            return sim.last_landing == LANDING_PERFECT || sim.last_landing == LANDING_CLEAN;
        }
        if (!flying && seconds > 0.2f)
        {
            snprintf(out, out_size, "no-air");
            return true;
        }
    }
    snprintf(out, out_size, "still-air");
    return false;
}

static void print_jump_table(const track_state_t *const track)
{
    for (int index = 0; index < track->lip_count; ++index)
    {
        const track_lip_t *const lip = &track->lips[index];
        char line[512];
        int used = snprintf(line, sizeof(line), "[jumps]   cell %3d h%3.0f %+.2f>%+.2f |",
                            (int)(lip->x / CELL_WIDTH), lip->height, lip->slope_before,
                            lip->slope_after);
        bool any_good = false;
        for (int speed = 0; speed < JUMP_SPEED_COUNT && used < (int)sizeof(line) - 32; ++speed)
        {
            char outcome[48];
            const bool good = fly_lip(track, lip, jump_speeds[speed], outcome, sizeof(outcome));
            any_good = any_good || good;
            used += snprintf(line + used, sizeof(line) - (size_t)used, " %3.0f %-15s",
                             jump_speeds[speed], outcome);
        }
        printf("%s%s\n", line, any_good ? "" : "  <-- no clean speed");
    }
}

typedef struct run_report_s
{
    bool  finished;
    float time;
    float best_lap;
    int   crashes;
    int   perfects;
    int   roughs;
} run_report_t;

/* Runs the loaded race to the end with the autopilot riding for the player,
 * logging the player's crashes. */
static run_report_t run_race(game_t *const game, const int track_index, const bool time_trial,
                             const bool log_crashes)
{
    run_report_t report;
    memset(&report, 0, sizeof(report));
    game->race.autopilot = true;
    race_begin(game, track_index, time_trial, NULL);
    render_snap_camera(game);
    const int limit = (int)((RACE_TIME_LIMIT + 20.0f) / FIXED_TIMESTEP);
    bool was_down = false;
    for (int step = 0; step < limit && game->race.phase != RACE_PHASE_OVER; ++step)
    {
        game_step_race(game, FIXED_TIMESTEP);
        const entity_t *const player = race_player_const(game);
        const bool down = player != NULL && player->crash_timer > 0.0f;
        if (down && !was_down && log_crashes)
        {
            printf("[verify]        crash: %s at cell %d (lap %d, %.1fs) lane %d->%d z %.0f "
                   "speed %.0f state %s\n",
                   crash_name(player->crash_cause), track_cell_at(&game->track, player->x),
                   player->laps_done + 1, game->race.clock, player->lane, player->lane_target,
                   player->z, player->speed, rival_debug_state(game, player));
        }
        was_down = down;
    }
    const entity_t *const player = race_player_const(game);
    if (player != NULL)
    {
        report.finished = entity_has_flag(player, ENTITY_FLAG_FINISHED);
        report.time = player->finish_time;
        report.best_lap = player->best_lap;
        report.crashes = player->crashes;
        report.perfects = player->perfects;
        report.roughs = player->roughs;
    }
    return report;
}

int devtools_run_verify(game_t *const game, const capture_state_t *const capture)
{
    int failures = 0;
    const int first = capture->verify_track >= 0 ? capture->verify_track : 0;
    const int last = capture->verify_track >= 0 ? capture->verify_track : TRACK_COUNT - 1;

    for (int track_index = first; track_index <= last && track_index < TRACK_COUNT; ++track_index)
    {
        const track_def_t *const def = tracks_get(track_index);
        char code[16];
        tracks_code(track_index, code, sizeof(code));

        static char report[4096];
        const int problems = track_lint(track_index, report, (int)sizeof(report));
        track_load(&game->track, track_index);
        printf("[verify] %-4s %-20s %d cells (%.0f px, %d lips)  lint: %s\n", code, def->name,
               game->track.cell_count, game->track.length, game->track.lip_count,
               problems == 0 ? "ok" : "PROBLEMS");
        if (problems > 0)
        {
            ++failures;
            printf("%s", report);
        }
        print_jump_table(&game->track);

        const run_report_t solo = run_race(game, track_index, true, true);
        const bool solo_ok = solo.finished && solo.crashes == 0;
        printf("[verify]      solo: %s time %.2fs best lap %.2fs crashes %d perfect %d rough %d\n",
               solo_ok ? "OK  " : "FAIL", solo.time, solo.best_lap, solo.crashes, solo.perfects,
               solo.roughs);
        if (!solo_ok)
        {
            ++failures;
        }

        run_race(game, track_index, false, false);
        printf("[verify]      race:");
        for (int index = 0; index < game->race.rider_count; ++index)
        {
            const race_result_t *const result = &game->race.results[index];
            printf(" %d.%s %.1fs%s c%d", result->place, roster_get(result->roster_id)->tag,
                   result->time, result->finished ? "" : "*", result->crashes);
        }
        printf("\n");
        /* Anyone still out on the track: where, and doing what. */
        for (int slot = 0; slot < game->race.rider_count; ++slot)
        {
            const entity_t *const rider = race_rider_const(game, slot);
            if (rider != NULL && !entity_has_flag(rider, ENTITY_FLAG_FINISHED))
            {
                printf("[verify]        %s unfinished: lap %d cell %d lane %d speed %.0f heat %.2f "
                       "state %s crash %.1f\n",
                       roster_get(rider->roster_id)->tag, rider->laps_done + 1,
                       track_cell_at(&game->track, rider->x), rider->lane, rider->speed,
                       rider->heat, rival_debug_state(game, rider), rider->crash_timer);
            }
        }
        if (game->race.clock > RACE_TIME_LIMIT)
        {
            printf("[verify]      race hit the time limit\n");
            ++failures;
        }
        fflush(stdout);
    }
    printf("[verify] %s (%d problem%s)\n", failures == 0 ? "all tracks OK" : "FAILED", failures,
           failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}

/* ========================================================================== */
/* Capture                                                                    */
/* ========================================================================== */

typedef enum capture_action_e
{
    CAPTURE_SHOT = 0,      /* save the canvas as <name>.png                 */
    CAPTURE_CONTROLS,      /* toggle the title's riding guide               */
    CAPTURE_SCREEN,        /* switch to screen `argument`                   */
    CAPTURE_CUP,           /* start the cup at venue `argument` (autopilot) */
    CAPTURE_TRIAL,         /* time trial on track `argument` (autopilot)    */
    CAPTURE_WAIT_RESULTS,  /* wait until the results card is up             */
    CAPTURE_CONTINUE,      /* dismiss the results card                      */
    CAPTURE_CRASH,         /* knock the player off                          */
    CAPTURE_DEBUG,         /* toggle the F1 overlay                         */
    CAPTURE_PAUSE,
    CAPTURE_UNPAUSE,
    CAPTURE_TROPHY,        /* a finished cup, won                           */
    CAPTURE_END
} capture_action_t;

/* Each event runs `delay` frames after the previous one finished. */
typedef struct capture_event_s
{
    int              delay;
    capture_action_t action;
    int              argument;
    const char      *name;
} capture_event_t;

static const capture_event_t capture_script[] = {
    { 40,  CAPTURE_SHOT,         0, "01_title" },
    { 2,   CAPTURE_CONTROLS,     0, NULL },
    { 10,  CAPTURE_SHOT,         0, "02_controls" },
    { 1,   CAPTURE_CONTROLS,     0, NULL },
    { 2,   CAPTURE_SCREEN,       GAME_SCREEN_CUP_SELECT, NULL },
    { 30,  CAPTURE_SHOT,         0, "03_cups" },
    { 2,   CAPTURE_SCREEN,       GAME_SCREEN_TRACK_SELECT, NULL },
    { 30,  CAPTURE_SHOT,         0, "04_tracks" },
    { 2,   CAPTURE_CUP,          0, NULL },
    { 60,  CAPTURE_SHOT,         0, "05_grid" },
    { 120, CAPTURE_SHOT,         0, "06_countdown" },
    { 200, CAPTURE_SHOT,         0, "07_mesa" },
    { 150, CAPTURE_SHOT,         0, "08_mesa" },
    { 130, CAPTURE_SHOT,         0, "09_mesa" },
    { 1,   CAPTURE_DEBUG,        0, NULL },
    { 2,   CAPTURE_SHOT,         0, "10_debug" },
    { 1,   CAPTURE_DEBUG,        0, NULL },
    { 2,   CAPTURE_PAUSE,        0, NULL },
    { 5,   CAPTURE_SHOT,         0, "11_pause" },
    { 1,   CAPTURE_UNPAUSE,      0, NULL },
    { 1,   CAPTURE_WAIT_RESULTS, 0, NULL },
    { 30,  CAPTURE_SHOT,         0, "12_results" },
    { 2,   CAPTURE_CONTINUE,     0, NULL },
    { 30,  CAPTURE_SHOT,         0, "13_standings" },
    { 2,   CAPTURE_TRIAL,        4, NULL },
    { 330, CAPTURE_SHOT,         0, "14_pines" },
    { 170, CAPTURE_SHOT,         0, "15_pines" },
    { 3,   CAPTURE_CRASH,        0, NULL },
    { 14,  CAPTURE_SHOT,         0, "16_crash" },
    { 2,   CAPTURE_CUP,          2, NULL },
    { 420, CAPTURE_SHOT,         0, "17_salt" },
    { 160, CAPTURE_SHOT,         0, "18_salt" },
    { 2,   CAPTURE_TROPHY,       0, NULL },
    { 60,  CAPTURE_SHOT,         0, "19_trophy" },
    { 1,   CAPTURE_END,          0, NULL },
};

#define CAPTURE_EVENT_COUNT ((int)(sizeof(capture_script) / sizeof(capture_script[0])))

void devtools_begin_capture(game_t *const game)
{
    game->save.disabled = true;
    save_load(&game->save);
    game->save.unlock_all = true;
}

static void print_summary(game_t *const game, const char *const name)
{
    const entity_t *const player = race_player_const(game);
    printf("[capture] %-14s screen=%d phase=%d clock=%.2f entities=%d", name, (int)game->screen,
           (int)game->race.phase, game->race.clock, entity_count_kind(game, ENTITY_KIND_PARTICLE));
    if (player != NULL)
    {
        printf(" player x=%.0f h=%.0f lane=%d place=%d lap=%d spd=%.0f heat=%.2f crashes=%d",
               player->x, player->h, player->lane, player->place, player->laps_done + 1,
               player->speed, player->heat, player->crashes);
    }
    printf("\n");
    fflush(stdout);
}

static void save_shot(game_t *const game, const capture_state_t *const capture,
                      const char *const name)
{
    char path[400];
    snprintf(path, sizeof(path), "%s/%s.png", capture->folder, name);
    Image image = LoadImageFromTexture(game->render.canvas.texture);
    ImageFlipVertical(&image);
    ExportImage(image, path);
    UnloadImage(image);
    print_summary(game, name);
}

/* Runs one event; returns false while it is still waiting. */
static bool run_event(game_t *const game, capture_state_t *const capture,
                      const capture_event_t *const event, const int waited)
{
    switch (event->action)
    {
        case CAPTURE_SHOT:
            save_shot(game, capture, event->name);
            break;
        case CAPTURE_CONTROLS:
            game->show_controls = !game->show_controls;
            break;
        case CAPTURE_SCREEN:
            game_set_screen(game, (game_screen_t)event->argument);
            break;
        case CAPTURE_CUP:
            game->race.autopilot = true;
            game_start_cup(game, event->argument);
            break;
        case CAPTURE_TRIAL:
            game->race.autopilot = true;
            game_start_time_trial(game, event->argument);
            break;
        case CAPTURE_WAIT_RESULTS:
            return game->screen == GAME_SCREEN_RESULTS || waited > WAIT_TIMEOUT_FRAMES;
        case CAPTURE_CONTINUE:
            game_results_continue(game);
            break;
        case CAPTURE_CRASH:
        {
            entity_t *const player = race_player(game);
            if (player != NULL)
            {
                rider_force_crash(game, player, CRASH_LANDING);
            }
            break;
        }
        case CAPTURE_DEBUG:
            game->debug_draw = !game->debug_draw;
            break;
        case CAPTURE_PAUSE:
            game->paused = true;
            game->pause_selection = 1;
            break;
        case CAPTURE_UNPAUSE:
            game->paused = false;
            break;
        case CAPTURE_TROPHY:
        {
            cup_state_t *const cup = &game->cup;
            cup->active = true;
            cup->venue = 0;
            cup->race_index = TRACKS_PER_VENUE - 1;
            const int points[ROSTER_COUNT] = { 27, 22, 15, 9, 11, 6 };
            memcpy(cup->points, points, sizeof(points));
            cup->final_place = 1;
            cup->unlocked_next = true;
            entity_clear_all(game);
            background_prepare(game, 0);
            game_set_screen(game, GAME_SCREEN_TROPHY);
            break;
        }
        case CAPTURE_END:
        default:
            break;
    }
    return true;
}

bool devtools_capture_after_frame(game_t *const game, capture_state_t *const capture)
{
    capture->frame += 1;
    while (capture->next_event < CAPTURE_EVENT_COUNT)
    {
        const capture_event_t *const event = &capture_script[capture->next_event];
        if (capture->frame < event->delay)
        {
            return true;
        }
        if (event->action == CAPTURE_END)
        {
            return false;
        }
        if (!run_event(game, capture, event, capture->frame - event->delay))
        {
            return true;
        }
        capture->next_event += 1;
        capture->frame = 0;
    }
    return false;
}
