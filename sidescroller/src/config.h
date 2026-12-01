/*
 * config.h
 * ----------------------------------------------------------------------------
 * Every tunable number in Back Alley Brawl lives here, grouped by the system
 * that reads it.  Per character / per attack numbers live in data tables
 * (roster.c and combat.c) instead, because they are rows of data rather than
 * single knobs.
 *
 * Units
 *   distance   virtual pixels (the game renders at VIRTUAL_WIDTH x
 *              VIRTUAL_HEIGHT and is scaled up to the window)
 *   speed      virtual pixels per second
 *   time       seconds
 * ----------------------------------------------------------------------------
 */

#ifndef CONFIG_H
#define CONFIG_H

#include "raylib.h"

/* ========================================================================== */
/* Window and timing                                                          */
/* ========================================================================== */

#define WINDOW_TITLE                 "Back Alley Brawl"
#define WINDOW_WIDTH                 1280
#define WINDOW_HEIGHT                720
#define VIRTUAL_WIDTH                640     /* internal render resolution     */
#define VIRTUAL_HEIGHT               360
#define TARGET_FRAMES_PER_SECOND     60
#define FIXED_TIMESTEP               (1.0f / 60.0f)
#define MAX_STEPS_PER_FRAME          4       /* avoids the spiral of death     */

/* ========================================================================== */
/* World layout (2.5D)                                                        */
/*                                                                            */
/*   x  runs along the stage (left to right)                                  */
/*   y  is depth on the floor; it equals the screen y of the feet             */
/*   z  is height above the floor; screen y = y - z                           */
/* ========================================================================== */

#define FLOOR_TOP_Y                  238.0f  /* back edge of the walkable band */
#define FLOOR_BOTTOM_Y               346.0f  /* front edge                     */
#define SCREEN_EDGE_MARGIN           14.0f   /* players stay this far inside   */
#define OFFSCREEN_SPAWN_MARGIN       48.0f   /* enemies spawn this far outside */

/* ========================================================================== */
/* Physics                                                                    */
/* ========================================================================== */

#define GRAVITY                      1500.0f
#define GROUND_FRICTION              900.0f  /* knockback slow down on floor   */
#define KNOCKDOWN_BOUNCE_SPEED       150.0f  /* vz after the first floor bump  */
#define KNOCKDOWN_BOUNCE_MIN_FALL    260.0f  /* only bounce on hard landings   */
#define WALL_BOUNCE_FACTOR           0.45f
#define SEPARATION_SPEED             140.0f  /* how hard enemies spread out    */
#define SEPARATION_DEPTH_WEIGHT      2.0f    /* depth counts double for spacing*/

/* ========================================================================== */
/* Fighter state machine                                                      */
/* ========================================================================== */

#define INPUT_BUFFER_SECONDS         0.16f
#define DOUBLE_TAP_SECONDS           0.25f
#define AIR_CONTROL                  0.35f   /* fraction of walk speed in air  */
#define LANDING_LAG_SECONDS          0.07f
#define DOWN_SECONDS                 0.70f
#define DEAD_DOWN_SECONDS            0.60f
#define GETUP_SECONDS                0.40f
#define GETUP_INVULNERABLE_SECONDS   0.45f
#define DODGE_SECONDS                0.30f
#define DODGE_SPEED                  230.0f
#define DODGE_COOLDOWN_SECONDS       0.25f
#define JUGGLE_LIMIT                 7       /* hits before an airborne target */
                                             /* becomes untouchable            */
#define HIT_FLASH_SECONDS            0.10f
#define HITSTOP_SHAKE_PIXELS         2.0f
#define ENEMY_FADE_SECONDS           1.00f   /* blink before a corpse vanishes */

/* ========================================================================== */
/* Players                                                                    */
/* ========================================================================== */

#define MAX_PLAYERS                  4
#define STARTING_LIVES               3
#define SPECIAL_METER_MAX            3.0f    /* bars                           */
#define SPECIAL_METER_COST           1.0f
#define SPECIAL_HEALTH_COST          8       /* used when the meter is empty   */
#define COMBO_TIMEOUT_SECONDS        1.40f
#define RESPAWN_DELAY_SECONDS        1.60f
#define RESPAWN_INVULNERABLE_SECONDS 2.50f
#define RESPAWN_DROP_HEIGHT          260.0f
#define CONTINUE_SECONDS             9.99f
#define SCORE_PER_DAMAGE             10
#define EXTRA_LIFE_SCORE_STEP        30000   /* free life every this many pts  */
#define PLAYER_START_X               70.0f
#define PLAYER_START_SPACING         34.0f

/* ========================================================================== */
/* Combat                                                                     */
/* ========================================================================== */

#define MAX_HIT_TARGETS              10      /* per swing, prevents double hits*/
#define SHAKE_LIGHT                  1.0f
#define SHAKE_HEAVY                  4.0f
#define SHAKE_SECONDS                0.18f
#define BODY_HIT_MIN_SPEED           170.0f  /* flying bodies hurt others      */
#define BODY_HIT_DAMAGE              8
#define BODY_HIT_DEPTH               14.0f
#define DEFAULT_HURTBOX_HEIGHT       48.0f
#define DEFAULT_BODY_RADIUS          9.0f

/* Projectiles. */
#define BOTTLE_SPEED                 260.0f
#define BOTTLE_LOFT_SPEED            160.0f
#define BOTTLE_DAMAGE                8
#define BOTTLE_RADIUS                6.0f
#define BOTTLE_DEPTH                 10.0f
#define SHOCKWAVE_SPEED              230.0f
#define SHOCKWAVE_LIFETIME           1.30f
#define SHOCKWAVE_DAMAGE             12
#define SHOCKWAVE_RADIUS             12.0f
#define SHOCKWAVE_DEPTH              22.0f

/* ========================================================================== */
/* Enemy AI                                                                   */
/* ========================================================================== */

#define ATTACK_TOKENS_BASE           2       /* + 1 for every extra player     */
#define AI_RETARGET_SECONDS          1.50f
#define AI_SURROUND_DISTANCE         115.0f
#define AI_SURROUND_JITTER           30.0f
#define AI_RANGED_DISTANCE           210.0f
#define AI_ARRIVE_DISTANCE           6.0f
#define AI_ATTACK_START_TIMEOUT      0.50f
#define AI_ENTER_INSET               40.0f   /* how far on screen to walk in   */
#define BOSS_ENRAGE_HEALTH_FRACTION  0.33f
#define BOSS_ENRAGE_SPEED_SCALE      1.25f
#define BOSS_SUMMON_COUNT            2

/* ========================================================================== */
/* Entity pool                                                                */
/* ========================================================================== */

#define MAX_ENTITIES                 768
#define MAX_BRAINS                   48      /* behavior tree actors (enemies) */
#define PARTICLE_TEXT_LENGTH         12

/* ========================================================================== */
/* Pickups                                                                    */
/* ========================================================================== */

#define PICKUP_REACH_X               18.0f
#define PICKUP_REACH_DEPTH           12.0f
#define PICKUP_LIFETIME_SECONDS      14.0f
#define PICKUP_BLINK_SECONDS         3.0f
#define COIN_SCORE                   250
#define ENEMY_DROP_HEIGHT            40.0f

/* ========================================================================== */
/* Camera                                                                     */
/* ========================================================================== */

#define CAMERA_FOLLOW_FRACTION       0.42f   /* players' average sits here     */
#define CAMERA_FOLLOW_SHARPNESS      6.0f
#define GO_ARROW_SECONDS             4.0f

/* ========================================================================== */
/* Flow                                                                       */
/* ========================================================================== */

#define STAGE_INTRO_SECONDS          2.6f
#define STAGE_CLEAR_DELAY_SECONDS    2.0f    /* after the boss falls           */
#define STAGE_CLEAR_SCREEN_SECONDS   4.0f
#define SELECT_START_DELAY_SECONDS   0.8f

/* ========================================================================== */
/* Palette                                                                    */
/* ========================================================================== */

#define COLOR_INK                    CLITERAL(Color){  20,  16,  28, 255 }
#define COLOR_SHADOW                 CLITERAL(Color){   0,   0,   0,  90 }
#define COLOR_TEXT                   CLITERAL(Color){ 245, 240, 228, 255 }
#define COLOR_TEXT_SHADOW            CLITERAL(Color){  20,  16,  28, 220 }
#define COLOR_HEALTH                 CLITERAL(Color){ 120, 220,  90, 255 }
#define COLOR_HEALTH_LOW             CLITERAL(Color){ 235,  80,  60, 255 }
#define COLOR_HEALTH_BACK            CLITERAL(Color){  50,  30,  40, 255 }
#define COLOR_METER                  CLITERAL(Color){  90, 200, 255, 255 }
#define COLOR_GOLD                   CLITERAL(Color){ 255, 205,  60, 255 }
#define COLOR_SPARK                  CLITERAL(Color){ 255, 240, 150, 255 }
#define COLOR_HOT                    CLITERAL(Color){ 255, 120,  50, 255 }

#endif /* CONFIG_H */
