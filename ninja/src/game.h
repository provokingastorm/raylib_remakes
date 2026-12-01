/*
 * game.h
 * ----------------------------------------------------------------------------
 * The whole game state (game_t) and the top level flow: which screen is up
 * (title, stage select, playing, clear card, ending), the fixed timestep
 * loop and the order systems run in.
 *
 * One game_t holds everything: the fat entity array, the guard brain pool,
 * the state of every system.  Systems receive a game_t pointer; nothing in
 * the simulation is a hidden global.
 *
 * Simulation order for one fixed step of a stage (game_step_world):
 *   1. player_update      input (or bot) -> movement, deaths, restarts
 *   2. guard_update       perception, behavior trees, stomps
 *   3. hazards_update     traps fire, blades / projectiles move and kill
 *   4. level_update       stage clock, crumbling tiles, lanterns, gate
 *   5. particles_update
 *   6. entity_flush_destroyed
 * ----------------------------------------------------------------------------
 */

#ifndef GAME_H
#define GAME_H

#include <stdbool.h>

#include "raylib.h"
#include "petelib_behavior.h"

#include "config.h"
#include "entity.h"
#include "audio.h"
#include "background.h"
#include "input.h"
#include "level.h"
#include "render.h"
#include "save.h"
#include "solver.h"

typedef enum game_screen_e
{
    GAME_SCREEN_TITLE = 0,
    GAME_SCREEN_SELECT,
    GAME_SCREEN_PLAYING,
    GAME_SCREEN_CLEAR,       /* results card over the finished stage        */
    GAME_SCREEN_ENDING
} game_screen_t;

/* What the clear card shows. */
typedef struct clear_report_s
{
    int   stage_index;
    float time;
    float best_time;
    int   charms;
    int   charm_total;
    int   deaths;
    bool  new_best;
    bool  par_beaten;
} clear_report_t;

struct game_s
{
    /* ---- Flow ----------------------------------------------------------- */
    game_screen_t  screen;
    float          screen_time;      /* seconds on the current screen        */
    bool           paused;
    int            pause_selection;
    int            title_selection;
    int            select_cursor;
    int            clear_selection;
    bool           show_controls;
    bool           quit_requested;
    bool           debug_draw;       /* F1: hitboxes and AI state            */
    bool           headless;         /* --verify: no window, audio or GPU    */
    bool           invincible;       /* --capture: hazards cannot kill       */
    float          time;             /* total simulated seconds              */
    float          accumulator;      /* fixed timestep leftover              */
    clear_report_t clear;

    /* ---- World ---------------------------------------------------------- */
    entity_t            entities[MAX_ENTITIES];
    pl_behavior_actor_t brains[MAX_BRAINS];
    bool                brain_used[MAX_BRAINS];

    /* ---- Systems -------------------------------------------------------- */
    input_state_t      input;
    level_state_t      level;
    save_state_t       save;
    audio_state_t      audio;
    background_state_t background;
    render_state_t     render;
    solver_bot_t       bot;

    /* ---- Presentation --------------------------------------------------- */
    float    shake_strength;
    Vector2  shake_offset;
    entity_t title_courier;          /* the figure posing on the title       */
};

/* Sets up state, audio and render targets.  The window must already exist
 * unless `headless` is true. */
void game_init(game_t *game, bool headless);
void game_shutdown(game_t *game);

/* Runs one rendered frame: input, 0..N fixed steps, drawing. */
void game_frame(game_t *game, float frame_seconds);

/* Switches screens and resets the screen timer. */
void game_set_screen(game_t *game, game_screen_t screen);

/* Loads a stage and starts playing it. */
void game_start_stage(game_t *game, int stage_index);

/* Back to the title screen (stage unloaded). */
void game_return_to_title(game_t *game);

/* One fixed step of the loaded stage (see the order above). */
void game_step_world(game_t *game, float delta_seconds);

/* Kicks the camera; stronger kicks override weaker ones. */
void game_shake(game_t *game, float strength);

#endif /* GAME_H */
