/*
 * devtools.c
 * ----------------------------------------------------------------------------
 * Stage verification and scripted screenshot capture (see devtools.h).
 * ----------------------------------------------------------------------------
 */

#include "devtools.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "game.h"
#include "level.h"
#include "player.h"
#include "save.h"
#include "solver.h"
#include "stages.h"

#define WAIT_CLEAR_TIMEOUT   3600

/* ========================================================================== */
/* Arguments                                                                  */
/* ========================================================================== */

devtools_mode_t devtools_parse_args(const int argc, char **const argv,
                                    capture_state_t *const capture)
{
    memset(capture, 0, sizeof(*capture));
    capture->verify_stage = -1;
    for (int index = 1; index < argc; ++index)
    {
        if (strcmp(argv[index], "--verify") == 0)
        {
            capture->mode = DEVTOOLS_MODE_VERIFY;
        }
        else if (strcmp(argv[index], "--verify-stage") == 0 && index + 1 < argc)
        {
            capture->mode = DEVTOOLS_MODE_VERIFY;
            capture->verify_stage = atoi(argv[index + 1]) - 1;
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

static const char *cause_name(const death_cause_t cause)
{
    switch (cause)
    {
        case DEATH_SPIKES:   return "spikes";
        case DEATH_BLADE:    return "a blade";
        case DEATH_ARROW:    return "an arrow";
        case DEATH_SHURIKEN: return "a shuriken";
        case DEATH_GUARD:    return "a watchman";
        default:             return "something";
    }
}

/* Plays the bot through the full simulation and describes the outcome. */
static void replay(game_t *const game, const int stage_index, const solver_bot_t *const bot,
                   char *const out, const size_t out_size)
{
    game_start_stage(game, stage_index);
    game->bot = *bot;
    game->bot.active = true;
    game->bot.frame = 0;
    const int limit = bot->action_count * SOLVER_FRAMES_PER_ACTION + 600;
    for (int step = 0; step < limit; ++step)
    {
        game_step_world(game, FIXED_TIMESTEP);
        const level_state_t *const level = &game->level;
        if (level->cleared)
        {
            snprintf(out, out_size, "cleared in %.2fs", level->clear_time);
            game->bot.active = false;
            return;
        }
        const entity_t *const player = player_get(game);
        if (player != NULL && player->player_state == PLAYER_STATE_DEAD)
        {
            snprintf(out, out_size, "fell to %s at %.2fs (lanterns %d/%d)",
                     cause_name(player->death_cause), level->attempt_time, level->lanterns_lit,
                     level->lantern_total);
            game->bot.active = false;
            return;
        }
    }
    snprintf(out, out_size, "timed out (lanterns %d/%d)", game->level.lanterns_lit,
             game->level.lantern_total);
    game->bot.active = false;
}

int devtools_run_verify(game_t *const game, const capture_state_t *const capture)
{
    static solver_bot_t bot;
    int failures = 0;
    int charm_failures = 0;
    int checked = 0;
    const int first = capture->verify_stage >= 0 ? capture->verify_stage : 0;
    const int last = capture->verify_stage >= 0 ? capture->verify_stage : STAGE_COUNT - 1;

    for (int stage_index = first; stage_index <= last && stage_index < STAGE_COUNT; ++stage_index)
    {
        const stage_def_t *const stage = stages_get(stage_index);
        char code[16];
        stages_code(stage_index, code, (int)sizeof(code));

        level_load_stage(game, stage_index);
        clock_t started = clock();
        solver_result_t result;
        const bool solved = solver_solve_stage(game, &bot, &result, false);
        const double search_seconds = (double)(clock() - started) / (double)CLOCKS_PER_SEC;
        ++checked;

        if (!solved)
        {
            ++failures;
            printf("[verify] %-4s %-22s FAIL  %s  (nodes %lld, %.1fs)\n", code, stage->name,
                   result.failure, result.nodes, search_seconds);
            fflush(stdout);
            continue;
        }
        char outcome[128];
        replay(game, stage_index, &bot, outcome, sizeof(outcome));
        printf("[verify] %-4s %-22s OK    route %5.2fs  par %5.1fs  (%.2fx)  nodes %8lld  %.1fs  replay: %s\n",
               code, stage->name, result.seconds, stage->par_seconds,
               stage->par_seconds / (result.seconds > 0.0f ? result.seconds : 1.0f), result.nodes,
               search_seconds, outcome);

        /* Every charm too: proves the optional pickups can be reached. */
        if (stages_count_glyph(stage_index, '*') > 0)
        {
            level_load_stage(game, stage_index);
            started = clock();
            solver_result_t charms;
            const bool all = solver_solve_stage(game, &bot, &charms, true);
            const double charm_seconds = (double)(clock() - started) / (double)CLOCKS_PER_SEC;
            if (all)
            {
                printf("[verify]      %-22s       charms reachable, full route %5.2fs (%.1fs)\n", "",
                       charms.seconds, charm_seconds);
            }
            else
            {
                ++charm_failures;
                printf("[verify]      %-22s CHARM %s (%.1fs)\n", "", charms.failure, charm_seconds);
            }
        }
        fflush(stdout);
    }
    printf("[verify] %d of %d stages have a route; %d with unreachable charms\n",
           checked - failures, checked, charm_failures);
    return (failures == 0 && charm_failures == 0) ? 0 : 1;
}

/* ========================================================================== */
/* Capture                                                                    */
/* ========================================================================== */

typedef enum capture_action_e
{
    CAPTURE_SHOT = 0,      /* save the canvas as <name>.png                 */
    CAPTURE_CONTROLS,      /* toggle the title's controls panel             */
    CAPTURE_SELECT,        /* open the stage select                         */
    CAPTURE_BOT_STAGE,     /* start stage `argument` driven by the solver   */
    CAPTURE_WAIT_CLEAR,    /* wait until the clear card is up               */
    CAPTURE_KILL,          /* scatter the courier once                      */
    CAPTURE_DEBUG,         /* toggle the F1 overlay                         */
    CAPTURE_PAUSE,
    CAPTURE_UNPAUSE,
    CAPTURE_ENDING,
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
    { 40,  CAPTURE_SHOT,       0,  "01_title" },
    { 5,   CAPTURE_CONTROLS,   0,  NULL },
    { 20,  CAPTURE_SHOT,       0,  "02_controls" },
    { 1,   CAPTURE_CONTROLS,   0,  NULL },
    { 5,   CAPTURE_SELECT,     0,  NULL },
    { 40,  CAPTURE_SHOT,       0,  "03_select" },
    { 5,   CAPTURE_BOT_STAGE,  0,  NULL },
    { 50,  CAPTURE_SHOT,       0,  "04_s1_start" },
    { 200, CAPTURE_SHOT,       0,  "05_s1_run" },
    { 1,   CAPTURE_WAIT_CLEAR, 0,  NULL },
    { 40,  CAPTURE_SHOT,       0,  "06_s1_clear" },
    { 5,   CAPTURE_BOT_STAGE,  1,  NULL },
    { 150, CAPTURE_SHOT,       0,  "07_s2" },
    { 2,   CAPTURE_KILL,       0,  NULL },
    { 8,   CAPTURE_SHOT,       0,  "08_s2_fall" },
    { 5,   CAPTURE_BOT_STAGE,  2,  NULL },
    { 200, CAPTURE_SHOT,       0,  "09_s3" },
    { 5,   CAPTURE_BOT_STAGE,  3,  NULL },
    { 150, CAPTURE_SHOT,       0,  "10_s4_rope" },
    { 120, CAPTURE_SHOT,       0,  "11_s4_more" },
    { 5,   CAPTURE_BOT_STAGE,  4,  NULL },
    { 200, CAPTURE_SHOT,       0,  "12_s5" },
    { 5,   CAPTURE_BOT_STAGE,  5,  NULL },
    { 160, CAPTURE_SHOT,       0,  "13_s6_drums" },
    { 5,   CAPTURE_BOT_STAGE,  6,  NULL },
    { 200, CAPTURE_SHOT,       0,  "14_s7_arrows" },
    { 5,   CAPTURE_BOT_STAGE,  7,  NULL },
    { 150, CAPTURE_SHOT,       0,  "15_s8_watch" },
    { 150, CAPTURE_SHOT,       0,  "16_s8_more" },
    { 5,   CAPTURE_BOT_STAGE,  8,  NULL },
    { 200, CAPTURE_SHOT,       0,  "17_s9" },
    { 5,   CAPTURE_BOT_STAGE,  9,  NULL },
    { 220, CAPTURE_SHOT,       0,  "18_s10" },
    { 5,   CAPTURE_BOT_STAGE,  10, NULL },
    { 220, CAPTURE_SHOT,       0,  "19_s11" },
    { 5,   CAPTURE_BOT_STAGE,  11, NULL },
    { 240, CAPTURE_SHOT,       0,  "20_s12" },
    { 1,   CAPTURE_DEBUG,      0,  NULL },
    { 2,   CAPTURE_SHOT,       0,  "21_debug" },
    { 1,   CAPTURE_DEBUG,      0,  NULL },
    { 2,   CAPTURE_PAUSE,      0,  NULL },
    { 10,  CAPTURE_SHOT,       0,  "22_pause" },
    { 1,   CAPTURE_UNPAUSE,    0,  NULL },
    { 5,   CAPTURE_ENDING,     0,  NULL },
    { 90,  CAPTURE_SHOT,       0,  "23_ending" },
    { 1,   CAPTURE_END,        0,  NULL },
};

#define CAPTURE_EVENT_COUNT ((int)(sizeof(capture_script) / sizeof(capture_script[0])))

void devtools_begin_capture(game_t *const game)
{
    game->invincible = true;
    game->save.disabled = true;
    save_load(&game->save);
    game->save.unlock_all = true;
}

static void print_summary(game_t *const game, const char *const name)
{
    const level_state_t *const level = &game->level;
    const entity_t *const player = player_get(game);
    int entities = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        if (entity_is_live(&game->entities[index]))
        {
            ++entities;
        }
    }
    char code[16];
    stages_code(level->stage_index, code, (int)sizeof(code));
    printf("[capture] %-14s screen=%d stage=%s lanterns=%d/%d gate=%d time=%.2f falls=%d "
           "entities=%d bot=%d/%d",
           name, (int)game->screen, code, level->lanterns_lit, level->lantern_total,
           level->gate_open ? 1 : 0, level->attempt_time, level->deaths, entities,
           game->bot.frame / SOLVER_FRAMES_PER_ACTION, game->bot.action_count);
    if (player != NULL)
    {
        printf(" player=(%.0f,%.0f) state=%d rope=%d", player->x, player->y,
               (int)player->player_state, player->hook_anchor);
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

static void start_bot_stage(game_t *const game, const int stage_index)
{
    static solver_bot_t bot;
    game_start_stage(game, stage_index);
    solver_result_t result;
    if (solver_solve_stage(game, &bot, &result, false))
    {
        /* Solving moved nothing, but reload so the clock starts at zero. */
        game_start_stage(game, stage_index);
        game->bot = bot;
        game->bot.active = true;
        game->bot.frame = 0;
    }
    else
    {
        printf("[capture] stage %d has no bot route: %s\n", stage_index + 1, result.failure);
    }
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
        case CAPTURE_SELECT:
            game->select_cursor = 5;
            game_set_screen(game, GAME_SCREEN_SELECT);
            break;
        case CAPTURE_BOT_STAGE:
            start_bot_stage(game, event->argument);
            break;
        case CAPTURE_WAIT_CLEAR:
            return game->screen == GAME_SCREEN_CLEAR || waited > WAIT_CLEAR_TIMEOUT;
        case CAPTURE_KILL:
            game->invincible = false;
            player_kill(game, DEATH_SPIKES);
            game->invincible = true;
            break;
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
        case CAPTURE_ENDING:
            game->bot.active = false;
            entity_clear_all(game);
            game_set_screen(game, GAME_SCREEN_ENDING);
            break;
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
