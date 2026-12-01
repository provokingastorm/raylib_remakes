/*
 * level.h
 * ----------------------------------------------------------------------------
 * The stage that is currently loaded: its tile grid, rope rings, arrow
 * traps, objective counters and the state of the current attempt.
 *
 * A stage is one screen of GRID_WIDTH x GRID_HEIGHT tiles built from the
 * text rows in stages.c.  The goal of every stage is the same: light every
 * paper lantern, which opens the moon gate, then step through the gate.
 * Jade charms are optional extras.  Dying restarts the attempt from the
 * beginning of the stage (lanterns go dark again).
 *
 * Tile queries treat everything outside the grid as solid, so bodies can
 * never leave the screen.
 * ----------------------------------------------------------------------------
 */

#ifndef LEVEL_H
#define LEVEL_H

#include <stdbool.h>

#include "entity.h"

typedef enum tile_type_e
{
    TILE_EMPTY = 0,
    TILE_SOLID,             /* plaster and stone                             */
    TILE_ONE_WAY,           /* wooden beam: stand on top, jump up through    */
    TILE_SPIKES,            /* caltrops on the neighboring surface           */
    TILE_CRUMBLE,           /* old roof tile that falls when stood on        */
    TILE_DRUM,              /* taiko drum: launches whoever lands on it      */
    TILE_TRAP,              /* solid block that fires arrows                 */
    TILE_TYPE_COUNT
} tile_type_t;

typedef enum direction_e
{
    DIRECTION_UP = 0,
    DIRECTION_RIGHT,
    DIRECTION_DOWN,
    DIRECTION_LEFT
} direction_t;

typedef enum crumble_state_e
{
    CRUMBLE_INTACT = 0,
    CRUMBLE_CRACKING,       /* stood on; falls when the timer runs out       */
    CRUMBLE_GONE            /* respawns when the timer runs out              */
} crumble_state_t;

typedef struct trap_s
{
    int         tile_x;
    int         tile_y;
    direction_t direction;  /* the way its arrows fly                        */
    float       phase;      /* seconds added to the stage clock              */
} trap_t;

typedef struct level_state_s
{
    /* ---- Which stage ---------------------------------------------------- */
    int stage_index;
    int district;

    /* ---- Geometry ------------------------------------------------------- */
    unsigned char tiles[GRID_HEIGHT][GRID_WIDTH];      /* tile_type_t       */
    unsigned char tile_dir[GRID_HEIGHT][GRID_WIDTH];   /* direction_t       */
    unsigned char crumble[GRID_HEIGHT][GRID_WIDTH];    /* crumble_state_t   */
    float         tile_timer[GRID_HEIGHT][GRID_WIDTH]; /* crumble / drum    */
    int           anchor_count;
    Vector2       anchors[MAX_ANCHORS];                /* rope ring centers */
    int           trap_count;
    trap_t        traps[MAX_TRAPS];
    Vector2       spawn;                               /* player center     */
    Rectangle     gate_rect;                           /* exit trigger      */
    bool          has_gate;

    /* ---- Objectives ----------------------------------------------------- */
    int   lantern_total;
    int   lanterns_lit;
    int   charm_total;
    int   charms_taken;
    bool  gate_open;
    float gate_open_time;           /* seconds since it opened               */

    /* ---- Attempt -------------------------------------------------------- */
    float           attempt_time;   /* stage clock, restarts on every try    */
    int             deaths;         /* this visit                            */
    int             attempts;
    bool            cleared;
    float           clear_timer;    /* seconds since stepping into the gate  */
    float           clear_time;     /* attempt_time at the moment of exit    */
    float           hint_timer;     /* the stage hint shows while > 0        */
    entity_handle_t player;
    bool            tiles_dirty;    /* render must rebuild its tile cache    */
} level_state_t;

/* Loads stage `stage_index` fresh (new visit: deaths reset) and spawns the
 * player and every stage object. */
void level_load_stage(game_t *game, int stage_index);

/* Restarts the current stage after a death or the restart button, keeping
 * the visit's counters. */
void level_restart_attempt(game_t *game);

/* Stage clock, crumbling tiles, drums, lanterns, charms and the gate. */
void level_update(game_t *game, float delta_seconds);

/* ---- Tile queries (outside the grid counts as solid) ------------------- */

tile_type_t level_tile(const level_state_t *level, int tile_x, int tile_y);

/* True when the tile stops bodies on every side. */
bool level_tile_blocks(const level_state_t *level, int tile_x, int tile_y);

bool level_tile_is_one_way(const level_state_t *level, int tile_x, int tile_y);

/* True when the rectangle overlaps any blocking tile. */
bool level_rect_hits_solid(const level_state_t *level, Rectangle rect);

/* The lethal strip of a spike tile (the side the spikes point toward). */
Rectangle level_spike_box(const level_state_t *level, int tile_x, int tile_y);

bool level_rect_hits_spikes(const level_state_t *level, Rectangle rect);

/* True when nothing solid lies on the segment from `from` to `to`. */
bool level_line_of_sight(const level_state_t *level, Vector2 from, Vector2 to);

/* Distance from `origin` along the unit vector `direction` to the first
 * blocking tile, capped at max_distance. */
float level_raycast(const level_state_t *level, Vector2 origin,
                    Vector2 direction, float max_distance);

/* ---- Objective helpers (shared with the solver) ------------------------ */

bool level_rect_touches_circle(Rectangle rect, Vector2 center, float radius);

/* True when the body has stepped into the gate opening. */
bool level_body_in_gate(const level_state_t *level, Rectangle body);

/* ---- Tile events -------------------------------------------------------- */

/* Starts the collapse of an intact crumbling tile. */
void level_trigger_crumble(game_t *game, int tile_x, int tile_y);

/* Plays a drum's squash animation. */
void level_bump_drum(game_t *game, int tile_x, int tile_y);

/* 0 .. 1: how close arrow trap `trap_index` is to firing (for the glow). */
float level_trap_charge(const level_state_t *level, int trap_index);

#endif /* LEVEL_H */
