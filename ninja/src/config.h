/*
 * config.h
 * ----------------------------------------------------------------------------
 * Every tunable number in Moonstep lives here, grouped by the system that
 * reads it.  Stage layouts live in stages.c instead, because they are data
 * rather than single knobs.
 *
 * Units
 *   distance   virtual pixels (the game renders at VIRTUAL_WIDTH x
 *              VIRTUAL_HEIGHT and is scaled to fit the window)
 *   speed      virtual pixels per second
 *   time       seconds
 *
 * Handy numbers for level design (derived from the movement values below)
 *   - A held jump lifts the feet ~115 px: a ledge 3 tiles up is reachable,
 *     4 tiles is not (without a wall or a rope).
 *   - A running jump covers ~200 px: gaps of 5 tiles are safe, 6 is a stretch.
 *   - Vertical shafts 2 to 5 tiles wide can be climbed with wall jumps; a
 *     single wall cannot.
 *   - A drum launches the feet ~240 px (7.5 tiles) up.
 * ----------------------------------------------------------------------------
 */

#ifndef CONFIG_H
#define CONFIG_H

#include "raylib.h"

/* ========================================================================== */
/* Window and timing                                                          */
/* ========================================================================== */

#define WINDOW_TITLE                 "Moonstep"
#define WINDOW_WIDTH                 1280
#define WINDOW_HEIGHT                720
#define VIRTUAL_WIDTH                1280    /* internal render resolution     */
#define VIRTUAL_HEIGHT               720
#define TARGET_FRAMES_PER_SECOND     60
#define FIXED_TIMESTEP               (1.0f / 60.0f)
#define MAX_STEPS_PER_FRAME          5       /* avoids the spiral of death     */

/* ========================================================================== */
/* World grid                                                                 */
/*                                                                            */
/*   Every stage is one screen: GRID_WIDTH x GRID_HEIGHT tiles drawn below a  */
/*   HUD band.  World coordinates are pixels from the top left corner of the  */
/*   grid; y grows downward.                                                  */
/* ========================================================================== */

#define TILE_SIZE                    32
#define GRID_WIDTH                   40
#define GRID_HEIGHT                  21
#define HUD_HEIGHT                   48
#define WORLD_WIDTH                  (GRID_WIDTH * TILE_SIZE)
#define WORLD_HEIGHT                 (GRID_HEIGHT * TILE_SIZE)

#define STAGE_COUNT                  12
#define DISTRICT_COUNT               3

/* ========================================================================== */
/* Pools                                                                      */
/* ========================================================================== */

#define MAX_ENTITIES                 768
#define MAX_BRAINS                   16      /* behavior tree actors (guards)  */
#define MAX_ANCHORS                  32      /* rope rings per stage           */
#define MAX_TRAPS                    48      /* arrow traps per stage          */
#define SCARF_POINTS                 9
#define PARTICLE_TEXT_LENGTH         16

/* ========================================================================== */
/* Player body and running                                                    */
/* ========================================================================== */

#define PLAYER_HALF_WIDTH            9.0f
#define PLAYER_HALF_HEIGHT           13.0f

#define RUN_SPEED                    300.0f
#define GROUND_ACCEL                 2400.0f
#define TURN_ACCEL                   4200.0f /* reversing on the ground        */
#define GROUND_FRICTION              2800.0f /* no input on the ground         */
#define AIR_ACCEL                    1500.0f
#define AIR_DRAG                     350.0f  /* no input in the air            */
#define OVERSPEED_GROUND_DECAY       900.0f  /* above RUN_SPEED, holding on    */
#define OVERSPEED_AIR_DECAY          180.0f  /* keeps rope / drum momentum     */
#define MAX_BODY_SPEED               1000.0f /* hard clamp on both axes        */

/* ========================================================================== */
/* Jumping and walls                                                          */
/* ========================================================================== */

#define JUMP_SPEED                   660.0f
#define GRAVITY_RISE                 1900.0f /* rising with jump held          */
#define GRAVITY_JUMP_CUT             4200.0f /* rising after jump released     */
#define GRAVITY_FALL                 2300.0f
#define MAX_FALL_SPEED               820.0f
#define COYOTE_SECONDS               0.09f   /* jump after walking off a ledge */
#define JUMP_BUFFER_SECONDS          0.12f   /* jump pressed just before land  */
#define CORNER_NUDGE_PIXELS          6.0f    /* slide around ceiling corners   */

#define WALL_SLIDE_SPEED             120.0f
#define WALL_SLIDE_GRIP              3000.0f /* how fast a slide brakes        */
#define WALL_JUMP_SPEED_X            330.0f
#define WALL_JUMP_SPEED_Y            620.0f
#define WALL_JUMP_LOCK_SECONDS       0.13f   /* input toward the wall ignored  */
#define WALL_GRACE_SECONDS           0.08f   /* wall jump after leaving wall   */

#define DROP_THROUGH_SECONDS         0.25f   /* down + jump on a beam          */
#define DRUM_LAUNCH_SPEED            960.0f
#define STOMP_BOUNCE_SPEED           600.0f

/* ========================================================================== */
/* Rope                                                                       */
/* ========================================================================== */

#define HOOK_RANGE                   170.0f
#define HOOK_BELOW_PENALTY           70.0f   /* prefer rings above the player  */
#define HOOK_BUFFER_SECONDS          0.15f
#define ROPE_MIN_LENGTH              40.0f
#define ROPE_MAX_LENGTH              190.0f
#define ROPE_REEL_SPEED              170.0f
#define SWING_GRAVITY                2000.0f
#define SWING_PUMP                   900.0f  /* tangential push from input     */
#define SWING_DRAG                   0.12f   /* fraction of speed lost per s   */
#define ROPE_JUMP_BOOST              320.0f
#define ROPE_JUMP_MAX_SPEED          900.0f

/* ========================================================================== */
/* Player presentation and flow                                               */
/* ========================================================================== */

#define DEATH_RESTART_SECONDS        0.85f
#define EXIT_SECONDS                 0.9f    /* walk into the gate             */
#define CLEAR_CARD_DELAY             0.9f
#define SCARF_SEGMENT_LENGTH         5.5f
#define SHAKE_DEATH                  9.0f

/* ========================================================================== */
/* Collectibles                                                               */
/* ========================================================================== */

#define LANTERN_TOUCH_RADIUS         14.0f
#define CHARM_TOUCH_RADIUS           11.0f
#define GATE_WIDTH                   52.0f

/* ========================================================================== */
/* Hazards                                                                    */
/* ========================================================================== */

#define SPIKE_DEPTH                  14.0f   /* lethal strip on the spike side */
#define SPIKE_INSET                  3.0f
#define CRUMBLE_DELAY_SECONDS        0.45f
#define CRUMBLE_RESPAWN_SECONDS      2.6f
#define ARROW_TRAP_PERIOD            2.0f
#define ARROW_TRAP_WARNING_SECONDS   0.4f
#define ARROW_TRAP_GRACE_SECONDS     0.6f    /* quiet at the start of a try    */
#define ARROW_SPEED                  330.0f
#define BLADE_SPEED                  115.0f
#define BLADE_RADIUS                 14.0f
#define BLADE_KILL_RADIUS            11.0f
#define SHURIKEN_SPEED               330.0f
#define PROJECTILE_LIFETIME          6.0f

/* ========================================================================== */
/* Guards                                                                     */
/* ========================================================================== */

#define GUARD_HALF_WIDTH             10.0f
#define GUARD_HALF_HEIGHT            15.0f
#define GUARD_WALK_SPEED             55.0f
#define GUARD_VIEW_DISTANCE          200.0f
#define GUARD_VIEW_HALF_ANGLE        0.42f   /* radians, ~24 degrees           */
#define GUARD_MEMORY_SECONDS         0.6f
#define GUARD_WINDUP_SECONDS         0.5f
#define GUARD_RECOVER_SECONDS        0.8f
#define GUARD_PAUSE_SECONDS          0.9f
#define GUARD_SEARCH_SECONDS         1.8f
#define GUARD_STOMP_TOLERANCE        10.0f   /* feet may be this far below top */

#endif /* CONFIG_H */
