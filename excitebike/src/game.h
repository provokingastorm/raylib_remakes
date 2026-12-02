/*
 * game.h
 * ----------------------------------------------------------------------------
 * The whole game state (game_t) and the top level flow: which screen is up,
 * the fixed timestep loop and the order systems run in.
 *
 * One game_t holds everything: the fat entity array, the rival brain pool,
 * the loaded track, the race, the championship and every system's state.
 * Systems receive a game_t pointer; nothing in the simulation is a hidden
 * global.
 *
 * Simulation order for one fixed step of a race (game_step_race):
 *   1. race_update        countdown, riders (rider.c), order, finish
 *   2. particles_update
 *   3. render_update_camera
 *   4. entity_flush_destroyed
 *
 * Screens
 *   TITLE -> CUP_SELECT -> RACING -> RESULTS -> STANDINGS -> (next race)
 *                                                         -> TROPHY
 *   TITLE -> TRACK_SELECT -> RACING (time trial) -> RESULTS -> TRACK_SELECT
 *   TITLE -> EDITOR_SLOTS -> EDITOR -> RACING (test ride) -> RESULTS -> EDITOR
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
#include "editor.h"
#include "input.h"
#include "race.h"
#include "render.h"
#include "save.h"
#include "track.h"

typedef enum game_screen_e
{
    GAME_SCREEN_TITLE = 0,
    GAME_SCREEN_CUP_SELECT,
    GAME_SCREEN_TRACK_SELECT,
    GAME_SCREEN_RACING,
    GAME_SCREEN_RESULTS,        /* finishing order over the slowing race     */
    GAME_SCREEN_STANDINGS,      /* championship table between races          */
    GAME_SCREEN_TROPHY,         /* end of a cup                              */
    GAME_SCREEN_EDITOR_SLOTS,   /* the track editor's save slots             */
    GAME_SCREEN_EDITOR          /* the track editor                          */
} game_screen_t;

/* A championship: the three tracks of one venue against the five rivals. */
typedef struct cup_state_s
{
    bool active;
    int  venue;
    int  race_index;                     /* 0..TRACKS_PER_VENUE-1            */
    int  points[ROSTER_COUNT];
    int  last_points[ROSTER_COUNT];      /* earned in the race just run      */
    int  final_place;                    /* player's place when it ends      */
    bool new_record;
    bool unlocked_next;
} cup_state_t;

struct game_s
{
    /* ---- Flow ----------------------------------------------------------- */
    game_screen_t screen;
    float         screen_time;           /* seconds on the current screen    */
    bool          paused;
    int           pause_selection;
    int           title_selection;
    int           cup_cursor;
    int           track_cursor;
    int           results_selection;
    bool          show_controls;
    bool          quit_requested;
    bool          debug_draw;            /* F1: AI state and landing marks   */
    bool          headless;              /* --verify: no window, audio, GPU  */
    float         time;                  /* total simulated seconds          */
    float         accumulator;           /* fixed timestep leftover          */

    /* ---- World ---------------------------------------------------------- */
    entity_t            entities[MAX_ENTITIES];
    pl_behavior_actor_t brains[MAX_BRAINS];
    bool                brain_used[MAX_BRAINS];
    track_state_t       track;
    race_state_t        race;
    cup_state_t         cup;
    editor_state_t      editor;          /* the track editor and its track   */

    /* ---- Systems -------------------------------------------------------- */
    input_state_t      input;
    save_state_t       save;
    audio_state_t      audio;
    background_state_t background;
    render_state_t     render;

    /* ---- Presentation --------------------------------------------------- */
    float    shake_strength;
    Vector2  shake_offset;
};

/* Sets up state, audio and render targets.  The window must already exist
 * unless `headless` is true. */
void game_init(game_t *game, bool headless);
void game_shutdown(game_t *game);

/* Runs one rendered frame: input, 0..N fixed steps, drawing. */
void game_frame(game_t *game, float frame_seconds);

/* Switches screens and resets the screen timer. */
void game_set_screen(game_t *game, game_screen_t screen);

/* Starts a championship at a venue (its first race). */
void game_start_cup(game_t *game, int venue);

/* Starts the cup's current race. */
void game_start_cup_race(game_t *game);

/* Starts a solo time trial. */
void game_start_time_trial(game_t *game, int track_index);

/* A one-off race against the five rivals (the editor's test race). */
void game_start_exhibition(game_t *game, int track_index);

/* A practice ride from x in a lane, already rolling (the editor's F5). */
void game_start_practice(game_t *game, int track_index, float x, int lane);

/* Runs the same race again (pause menu). */
void game_restart_race(game_t *game);

/* Back to the title screen. */
void game_return_to_title(game_t *game);

/* Called when the results card is dismissed. */
void game_results_continue(game_t *game);

/* Called when the standings table is dismissed: next race or the trophy. */
void game_standings_continue(game_t *game);

/* Player's place in the championship table so far (1 = leading). */
int game_cup_player_place(const game_t *game);

/* Roster ids sorted by championship points, leader first. */
void game_cup_table(const game_t *game, int out_roster_ids[ROSTER_COUNT]);

/* One fixed step of the loaded race (see the order above). */
void game_step_race(game_t *game, float delta_seconds);

/* Kicks the camera; stronger kicks override weaker ones. */
void game_shake(game_t *game, float strength);

#endif /* GAME_H */
