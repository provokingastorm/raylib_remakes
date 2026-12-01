/*
 * movement.h
 * ----------------------------------------------------------------------------
 * The courier's movement: running with momentum, variable height jumps,
 * coyote time and jump buffering, wall slides and wall jumps, dropping
 * through beams, drum launches and swinging on a rope.
 *
 * movement_step is a pure function of (static level geometry, one body,
 * one input) with no side effects outside the body: it plays no sounds and
 * spawns nothing.  Whatever happened (landed, jumped, touched spikes, ...)
 * is reported in move_events_t and the caller reacts (player.c).  That is
 * what lets the solver (solver.c) run thousands of hypothetical futures with
 * exactly the same physics the player gets.
 *
 * Collision is axis separated against the tile grid: move along x and push
 * out of walls, then move along y and push out of floors / ceilings.  Speeds
 * are clamped so no step moves more than half a tile.
 * ----------------------------------------------------------------------------
 */

#ifndef MOVEMENT_H
#define MOVEMENT_H

#include <stdbool.h>

#include "entity.h"
#include "level.h"

#define MOVE_MAX_CRUMBLES 4

/* What the controller (keyboard, bot or solver) asks for this step. */
typedef struct move_input_s
{
    float move_x;           /* -1 .. 1                                       */
    float move_y;           /* -1 up .. 1 down (reel rope, drop through)     */
    bool  jump_held;
    bool  jump_pressed;     /* went down this step                           */
    bool  hook_held;
    bool  hook_pressed;
} move_input_t;

/* What happened during the step (for sounds, particles and the solver). */
typedef struct move_events_s
{
    bool  jumped;           /* from the ground (or coyote time)              */
    bool  wall_jumped;
    bool  rope_jumped;      /* let go of the rope with a jump                */
    bool  landed;
    float landing_speed;    /* fall speed at the moment of landing           */
    bool  dropped_through;
    bool  drum_bounced;
    int   drum_x;
    int   drum_y;
    bool  hooked;
    bool  unhooked;
    bool  hook_missed;      /* rope pressed with no ring in reach            */
    bool  wall_sliding;
    bool  bonked;           /* head hit a ceiling                            */
    bool  touched_spikes;
    int   crumble_count;    /* crumbling tiles stood on this step            */
    int   crumble_x[MOVE_MAX_CRUMBLES];
    int   crumble_y[MOVE_MAX_CRUMBLES];
} move_events_t;

/* Puts a body into a clean resting state at (x, y). */
void movement_reset(entity_t *body, float x, float y);

/* Advances one body by one step. */
void movement_step(const level_state_t *level, entity_t *body,
                   const move_input_t *input, float delta_seconds,
                   move_events_t *events);

/* Index of the rope ring the body would grab from `from`, or -1. */
int movement_find_anchor(const level_state_t *level, Vector2 from);

/* Simple walker physics for guards and other bodies: gravity, then a
 * collided move by (vx, vy).  Updates on_ground and returns true when a
 * wall stopped the horizontal move. */
bool movement_walk_body(const level_state_t *level, entity_t *body,
                        float delta_seconds);

#endif /* MOVEMENT_H */
