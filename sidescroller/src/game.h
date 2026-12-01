/*
 * game.h
 * ----------------------------------------------------------------------------
 * The whole game state (game_t) and the top level flow: which screen is up
 * (title, character select, playing, ...), the fixed timestep loop and the
 * order systems run in.
 *
 * One game_t holds everything: the fat entity array, the AI brain pool, the
 * state of every system.  Systems receive a game_t pointer; nothing in the
 * simulation is a hidden global.
 *
 * Simulation order for one fixed step (game.c, game_step_playing):
 *   1. player_update      input -> player intent, respawns
 *   2. ai_update          behavior trees -> enemy intent
 *   3. fighter_update     shared state machine consumes intent
 *   4. physics_update     integrate, gravity, floor, walls, separation
 *   5. combat_update      hitboxes vs hurtboxes, projectiles, bodies
 *   6. pickup_update      collection and expiry
 *   7. particles_update   effect lifetimes
 *   8. level_update       waves, spawns, stage clear
 *   9. camera_update      follow, lock, shake
 *  10. entity_flush_destroyed
 * ----------------------------------------------------------------------------
 */

#ifndef GAME_H
#define GAME_H

#include <stdbool.h>

#include "raylib.h"
#include "petelib_behavior.h"

#include "config.h"
#include "entity.h"
#include "input.h"
#include "camera.h"
#include "level.h"
#include "audio.h"

typedef enum game_screen_e
{
    GAME_SCREEN_TITLE = 0,
    GAME_SCREEN_SELECT,       /* join in and pick fighters                    */
    GAME_SCREEN_PLAYING,
    GAME_SCREEN_STAGE_CLEAR,  /* score tally between stages                   */
    GAME_SCREEN_GAME_OVER,    /* continue countdown                           */
    GAME_SCREEN_VICTORY
} game_screen_t;

/* One seat at the arcade cabinet. */
typedef struct player_slot_s
{
    bool            joined;
    bool            confirmed;    /* select screen: fighter locked in         */
    input_device_t  device;
    fighter_id_t    fighter;
    entity_handle_t entity;
    int             lives;
    int             score;
    float           respawn_timer;
    bool            out;          /* no lives left this credit                */
} player_slot_t;

struct game_s
{
    /* ---- Flow ----------------------------------------------------------- */
    game_screen_t screen;
    float         screen_time;      /* seconds on the current screen          */
    bool          paused;
    int           pause_selection;
    bool          quit_requested;
    bool          debug_draw;       /* F1: hitboxes and AI state              */
    float         time;             /* total simulated seconds                */
    float         accumulator;      /* fixed timestep leftover                */
    float         continue_timer;
    float         select_start_timer;
    float         title_idle_time;  /* attract demo starts when it is long   */
    bool          demo_mode;        /* bots play; any button returns to title */
    bool          demo_invincible;  /* capture tool: bots cannot die          */

    /* ---- World ---------------------------------------------------------- */
    entity_t            entities[MAX_ENTITIES];
    pl_behavior_actor_t brains[MAX_BRAINS];
    bool                brain_used[MAX_BRAINS];

    /* ---- Systems -------------------------------------------------------- */
    player_slot_t  players[MAX_PLAYERS];
    input_state_t  input;
    camera_state_t camera;
    level_state_t  level;
    audio_state_t  audio;

    /* ---- Presentation --------------------------------------------------- */
    RenderTexture2D target;         /* VIRTUAL_WIDTH x VIRTUAL_HEIGHT canvas  */
};

/* Opens nothing; sets up state, audio and the render target.  The window
 * must already exist. */
void game_init(game_t *game);
void game_shutdown(game_t *game);

/* Runs one rendered frame: input, 0..N fixed steps, drawing. */
void game_frame(game_t *game, float frame_seconds);

/* Switches screens and resets the screen timer. */
void game_set_screen(game_t *game, game_screen_t screen);

/* Number of joined players (1..4 while playing). */
int game_joined_player_count(const game_t *game);

/* Seats `device` in the first free slot with the first free fighter.
 * Pass INPUT_DEVICE_NONE for a bot (attract demo).  Returns the slot index
 * or -1 when every seat is taken. */
int game_join_player(game_t *game, input_device_t device);

/* True when some joined slot already uses fighter `fighter` (ignoring
 * `except_slot`, pass -1 to check all). */
bool game_fighter_taken(const game_t *game, fighter_id_t fighter,
                        int except_slot);

/* Fresh credit for every joined slot, then stage 1. */
void game_start_new_game(game_t *game);

/* Next stage, or the victory screen after the last one. */
void game_advance_stage(game_t *game);

/* Everyone leaves; back to the title screen. */
void game_return_to_title(game_t *game);

/* Starts the attract demo: two bots on a random stage. */
void game_start_demo(game_t *game, int stage_index);

#endif /* GAME_H */
