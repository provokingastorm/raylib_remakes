/*
 * game.h
 * ----------------------------------------------------------------------------
 * The whole game state (game_t) and the top level flow: which screen is up,
 * the fixed timestep loop and the order systems run in.
 *
 * One game_t holds everything: the fat entity array, the AI brain pool, the
 * city, the navigation grid, the story progress and every system's state.
 * Systems receive a game_t pointer; nothing in the simulation is a hidden
 * global.
 *
 * Simulation order for one fixed step of free roam (game_step_world):
 *   1. player_update         each player's command -> controls (or the bot's)
 *   2. ai_update_all         perception + behavior trees -> NPC controls
 *   3. traffic_update        spawning, despawning, driver AI -> car controls
 *   4. crowd_update          pedestrian spawning and despawning
 *   5. vehicle_update_all    car physics, collisions, fire, explosions
 *   6. human_update_all      movement, collisions, weapons, falls
 *   7. world_update_pickups / projectiles
 *   8. particles_update
 *   9. heat_update, turf_update, mission_update
 *  10. entity_flush_destroyed
 *
 * Co-op (netgame.h)
 *   game->players holds one slot per member of the crew; game->player is
 *   always the local player's character.  The host runs this world step
 *   with every slot; a co-op client runs no world step at all, only
 *   netgame_client_step (effects and animation) on a mirror of the host's
 *   entities.
 *
 * Screens
 *   TITLE -> PLAYING <-> MAP
 *                    <-> SHOP
 *   PLAYING has overlays drawn on top: pause menu, mission dialogue, the
 *   death card and the ending credits.
 * ----------------------------------------------------------------------------
 */

#ifndef GAME_H
#define GAME_H

#include <stdbool.h>

#include "raylib.h"
#include "petelib_behavior.h"

#include "config.h"
#include "entity.h"
#include "ai.h"
#include "audio.h"
#include "camera.h"
#include "city.h"
#include "crowd.h"
#include "heat.h"
#include "hud.h"
#include "input.h"
#include "mission.h"
#include "nav.h"
#include "netgame.h"
#include "player.h"
#include "render.h"
#include "save.h"
#include "traffic.h"
#include "turf.h"

typedef enum game_screen_e
{
    GAME_SCREEN_TITLE = 0,
    GAME_SCREEN_PLAYING,
    GAME_SCREEN_MAP,
    GAME_SCREEN_SHOP
} game_screen_t;

typedef enum pause_item_e
{
    PAUSE_RESUME = 0,
    PAUSE_MAP,
    PAUSE_CONTROLS,
    PAUSE_SAVE_QUIT,
    PAUSE_ITEM_COUNT
} pause_item_t;

struct game_s
{
    /* ---- Flow ----------------------------------------------------------- */
    game_screen_t screen;
    float         screen_time;           /* seconds on the current screen    */
    bool          paused;
    int           pause_selection;
    int           title_selection;
    int           shop_selection;
    bool          join_open;             /* title: the "join co-op" form     */
    int           join_field;            /* 0 address, 1 name, 2 join, 3 back */
    char          join_address[64];
    char          join_name[PLAYER_NAME_LENGTH];
    bool          show_controls;
    bool          quit_requested;
    bool          debug_draw;            /* F1: AI state, nav paths          */
    bool          headless;              /* --verify: no window, audio, GPU  */
    bool          scripted_input;        /* --capture: devtools writes input */
    float         time;                  /* total simulated seconds          */
    float         accumulator;           /* fixed timestep leftover          */
    float         alpha;                 /* render interpolation 0..1        */
    float         death_timer;           /* > 0 while the death card is up   */
    float         ending_timer;          /* > 0 while the credits roll       */
    Vector2       map_cursor;            /* map screen, world XZ             */
    float         map_zoom;
    bool          has_waypoint;
    Vector3       waypoint;
    int           next_entity_slot;
    int           relocated_markers;     /* guard posts nav had to move      */

    /* ---- World ---------------------------------------------------------- */
    entity_t            entities[MAX_ENTITIES];
    pl_behavior_actor_t brains[MAX_BRAINS];
    bool                brain_used[MAX_BRAINS];
    city_t              city;
    nav_t               nav;
    entity_handle_t     player;          /* the local player's character     */
    player_slot_t       players[MAX_PLAYERS];
    int                 local_slot;      /* 0 unless a co-op client          */
    float               clock_hours;     /* 0..24 time of day                */
    int                 day;
    float               faction_anger[FACTION_COUNT]; /* > 0: hunting the player */
    district_t          last_district;   /* for "entering ..." notices       */

    /* ---- Systems -------------------------------------------------------- */
    progress_t      progress;
    ai_state_t      ai;
    camera_state_t  camera;
    crowd_state_t   crowd;
    traffic_state_t traffic;
    heat_state_t    heat;
    turf_state_t    turf;
    mission_state_t mission;
    hud_state_t     hud;
    input_state_t   input;
    audio_state_t   audio;
    render_state_t  render;
    net_state_t     net;
};

/* Sets up state, the city and (unless headless) audio and rendering.  The
 * window must already exist unless `headless` is true. */
void game_init(game_t *game, bool headless);
void game_shutdown(game_t *game);

/* Runs one rendered frame: input, 0..N fixed steps, drawing. */
void game_frame(game_t *game, float frame_seconds);

/* Switches screens and resets the screen timer. */
void game_set_screen(game_t *game, game_screen_t screen);

/* Fresh story from the safehouse, or the saved one. */
void game_new(game_t *game);
void game_continue(game_t *game);

/* Back to the title screen (saves first). */
void game_return_to_title(game_t *game);

/* One fixed step of the world (see the order above). */
void game_step_world(game_t *game, float delta_seconds);

/* The player character, or NULL. */
entity_t *game_player(game_t *game);
const entity_t *game_player_const(const game_t *game);

/* Respawn a player at the hospital after dying. */
void game_respawn_player(game_t *game, int slot);

/* ---- The crew (co-op) ------------------------------------------------------ */

/* The character of a player slot, or NULL. */
entity_t *game_slot_player(game_t *game, int slot);
const entity_t *game_slot_player_const(const game_t *game, int slot);

/* Which slot an entity is the character of, or -1. */
int game_slot_of(const game_t *game, const entity_t *entity);

/* The living player nearest a point (any player if none is alive and
 * `alive_only` is false), or NULL. */
entity_t *game_nearest_player(game_t *game, Vector3 point, bool alive_only);
const entity_t *game_nearest_player_const(const game_t *game, Vector3 point, bool alive_only);

/* Flat distance from a point to the nearest player character. */
float game_nearest_player_distance(const game_t *game, Vector3 point);

/* Players in the game right now. */
int game_player_count(const game_t *game);

/* True when at least one player is alive. */
bool game_any_player_alive(const game_t *game);

/* Claims a free slot for a new player (spawning them beside the host);
 * returns the slot or -1.  game_remove_player frees one. */
int game_add_player(game_t *game, const char *name, bool remote, int client);
void game_remove_player(game_t *game, int slot);

/* True while the world simulation runs here (offline or hosting). */
bool game_runs_world(const game_t *game);

/* 0 at noon .. 1 at midnight, smooth through dusk and dawn. */
float game_night_factor(const game_t *game);

/* Adds money (negative to spend) and shows the change on the HUD. */
void game_add_money(game_t *game, int amount);

#endif /* GAME_H */
