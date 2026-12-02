/*
 * config.h
 * ----------------------------------------------------------------------------
 * Every tunable number in Roostertail lives here, grouped by the system that
 * reads it.  Track layouts live in tracks.c instead, because they are data
 * rather than single knobs.
 *
 * World coordinates
 *   x   distance along the race, in pixels.  It is NOT wrapped: a rider on
 *       lap 3 has x > 2 * track length.  Track queries wrap it themselves.
 *   z   depth across the track: 0 is the far edge (top of the screen),
 *       TRACK_DEPTH the near edge.  Lane centers sit at fixed depths.
 *   h   height above the track's base, in pixels (up is positive).
 *
 *   The world is drawn with an oblique projection (render.c):
 *       screen x = x - camera x + z * DEPTH_SHEAR
 *       screen y = TRACK_SCREEN_Y + z - h + camera y offset
 *   so the x-h plane at any depth maps to the screen without distortion.
 *
 * Units: pixels, pixels per second, seconds, radians.
 *
 * Handy numbers for track design (from the bike values below)
 *   - Throttle cruises at 430 px/s, turbo at 540 px/s.
 *   - A take off at slope s and speed v launches upward at v * s px/s; with
 *     GRAVITY 950 the bike is back at lip height after 2 v s / 950 seconds.
 *     A 45 degree kicker at throttle flies ~390 px, at turbo ~610 px.
 *   - `--verify` prints a jump table (where each lip lands at five speeds),
 *     which is the quickest way to tune a gap.
 * ----------------------------------------------------------------------------
 */

#ifndef CONFIG_H
#define CONFIG_H

#include "raylib.h"

/* ========================================================================== */
/* Window and timing                                                          */
/* ========================================================================== */

#define WINDOW_TITLE                 "Roostertail"
#define WINDOW_WIDTH                 1280
#define WINDOW_HEIGHT                720
#define VIRTUAL_WIDTH                1280    /* internal render resolution     */
#define VIRTUAL_HEIGHT               720
#define TARGET_FRAMES_PER_SECOND     60
#define FIXED_TIMESTEP               (1.0f / 60.0f)
#define MAX_STEPS_PER_FRAME          5       /* avoids the spiral of death     */

/* ========================================================================== */
/* Track geometry                                                             */
/* ========================================================================== */

#define CELL_WIDTH                   32.0f   /* one character of track text    */
#define HEIGHT_UNIT                  8.0f    /* one step of a height digit     */
#define MAX_TRACK_CELLS              640
#define MAX_TRACK_LIPS               96
#define LANE_COUNT                   3
#define LANE_SPACING                 44.0f
#define LANE_FIRST_DEPTH             26.0f   /* depth of lane 0 (the far one)  */
#define TRACK_DEPTH                  140.0f
#define BALE_HEIGHT                  26.0f
#define MAX_CLIMB_SLOPE              1.35f   /* steeper rising faces are walls */
#define CASE_SLOPE                   0.90f   /* rising faces this steep can be
                                                ridden up but not landed on   */
#define START_STRAIGHT_CELLS         8       /* flat, clear cells at each end  */

#define TRACK_COUNT                  9
#define TRACK_CUSTOM                 TRACK_COUNT  /* the editor's track    */
#define VENUE_COUNT                  3
#define TRACKS_PER_VENUE             3

/* ========================================================================== */
/* Screen layout and camera                                                   */
/* ========================================================================== */

#define HUD_HEIGHT                   64
#define TRACK_SCREEN_Y               440.0f  /* far edge of the track at h = 0 */
#define DEPTH_SHEAR                  0.45f   /* screen x per pixel of depth    */
#define CAMERA_LEAD                  0.30f   /* player sits this far across    */
#define CAMERA_FOLLOW_RATE           9.0f
#define CAMERA_TOP_MARGIN            150.0f  /* lift the view above this y     */
#define CAMERA_LIFT_RATE             4.0f

/* ========================================================================== */
/* Pools and roster                                                           */
/* ========================================================================== */

#define MAX_ENTITIES                 768
#define MAX_BRAINS                   8       /* behavior tree actors (riders)  */
#define RIDER_COUNT                  6       /* player + five rivals           */
#define ROSTER_COUNT                 6
#define PARTICLE_TEXT_LENGTH         20

/* ========================================================================== */
/* Bike body                                                                  */
/* ========================================================================== */

#define BIKE_LENGTH                  42.0f   /* nose to tail, for contact      */
#define WHEEL_BASE                   36.0f
#define WHEEL_RADIUS                 10.0f
#define RIDER_HEIGHT                 30.0f   /* vertical overlap for contact   */
#define SAME_LANE_DEPTH              30.0f   /* depth gap that still touches   */

/* ========================================================================== */
/* Bike on the ground                                                         */
/* ========================================================================== */

#define THROTTLE_SPEED               430.0f
#define TURBO_SPEED                  540.0f
#define THROTTLE_ACCEL               280.0f
#define TURBO_ACCEL                  400.0f
#define COAST_DECEL                  170.0f  /* nothing held                   */
#define OVERSPEED_DECAY              90.0f   /* above the target speed         */
#define SLOPE_DRAG                   140.0f  /* per unit of slope; downhill +  */
#define MAX_GROUND_SPEED             640.0f
#define LAUNCH_MIN_VERTICAL          120.0f  /* slope break * speed to take off */

#define WHEELIE_RAISE                1.7f    /* rad/s while leaning back       */
#define WHEELIE_FALL                 2.4f    /* rad/s with no lean             */
#define WHEELIE_PUSH                 4.5f    /* rad/s leaning forward          */
#define WHEELIE_MIN_SPEED            60.0f
#define WHEELIE_SKIM                 0.22f   /* rough ground is skimmed above  */
#define WHEELIE_FLIP                 1.22f   /* past this the bike loops out   */
#define GROUND_PITCH_FOLLOW          18.0f   /* visual pitch smoothing         */

#define LANE_CHANGE_SPEED            240.0f  /* depth px/s                     */

/* ========================================================================== */
/* Bike in the air and landing                                                */
/* ========================================================================== */

#define GRAVITY                      950.0f
#define MAX_FALL_SPEED               1400.0f
#define AIR_DRAG                     15.0f
#define AIR_ROTATE_SPEED             3.0f    /* rad/s at full lean             */
#define AIR_ROTATE_RESPONSE          10.0f
#define AIR_ALIGN_GAIN               4.0f    /* no lean: drift to flight path  */
#define AIR_ALIGN_MAX                1.6f

#define HOP_SECONDS                  0.30f   /* shorter flights are unrated    */
#define PERFECT_ANGLE                0.16f   /* ~9 degrees                     */
#define CLEAN_ANGLE                  0.42f   /* ~24 degrees                    */
#define CRASH_ANGLE                  0.96f   /* ~55 degrees                    */
#define HARD_IMPACT_SPEED            520.0f  /* into the surface               */
#define PERFECT_BOOST                70.0f
#define PERFECT_COOL                 0.30f
#define CLEAN_KEEP                   0.94f
#define ROUGH_KEEP                   0.60f
#define BOBBLE_SECONDS               0.50f
#define LANDING_WHEELIE_SHARE        0.8f
#define LANDING_WHEELIE_MAX          0.6f

/* ========================================================================== */
/* Surfaces                                                                   */
/* ========================================================================== */

#define MUD_SPEED                    210.0f
#define MUD_DECEL                    700.0f
#define WATER_SPEED                  300.0f
#define WATER_DECEL                  500.0f
#define WATER_COOL                   1.4f    /* heat per second                */
#define ROUGH_DECEL                  430.0f
#define ROUGH_MIN_SPEED              150.0f

/* ========================================================================== */
/* Engine heat                                                                */
/* ========================================================================== */

#define HEAT_TURBO_RATE              0.17f   /* per second of turbo            */
#define HEAT_COOL_RATE               0.09f
#define HEAT_AIR_COOL                0.20f
#define OVERHEAT_SECONDS             2.6f
#define OVERHEAT_RECOVER_HEAT        0.45f
#define STALL_DECEL                  320.0f
#define HEAT_WARNING                 0.80f

/* ========================================================================== */
/* Crashes and contact                                                        */
/* ========================================================================== */

#define CRASH_SECONDS                1.8f
#define GHOST_SECONDS                1.3f    /* after remounting: no contact   */
#define BUMP_CRASH_SPEED             140.0f  /* closing speed that crashes     */
#define REMOUNT_SEARCH_BACK          10      /* cells                          */
#define REMOUNT_SEARCH_AHEAD         40

/* ========================================================================== */
/* Race flow                                                                  */
/* ========================================================================== */

#define RACE_INTRO_SECONDS           1.4f
#define RACE_COUNTDOWN_SECONDS       3.0f
#define RACE_FINISH_GRACE_SECONDS    9.0f    /* others finish after the player */
#define RACE_RESULTS_DELAY           1.6f
#define RACE_TIME_LIMIT              400.0f  /* safety net                     */
#define TIME_TRIAL_LAPS              3
#define RUBBER_BAND_DISTANCE         700.0f
#define RUBBER_BAND_POWER            0.035f

/* ========================================================================== */
/* AI                                                                         */
/* ========================================================================== */

#define AI_PLAN_INTERVAL             0.15f
#define AI_PLAN_HORIZON              2.6f
#define AI_LIP_LOOKAHEAD             560.0f
#define AI_HAZARD_LOOKAHEAD          260.0f
#define AI_LANE_INTERVAL             0.30f
#define AI_TRAFFIC_LOOKAHEAD         150.0f

/* ========================================================================== */
/* Track editor                                                               */
/* ========================================================================== */

#define CUSTOM_SLOT_COUNT            6       /* roostertail_track_N.txt        */
#define CUSTOM_NAME_LENGTH           24
#define CUSTOM_MAX_HEIGHT            20      /* 'k' in the track text          */
#define EDITOR_MIN_CELLS             24
#define EDITOR_BLANK_CELLS           48
#define EDITOR_UNDO_DEPTH            48
#define EDITOR_MAX_PROBLEMS          64
#define EDITOR_PRACTICE_RUNUP        6       /* cells of run up before the cursor */
#define EDITOR_PREVIEW_LIFT          -176.0f /* camera lift for the top preview */
#define EDITOR_VIEW_FOLLOW_RATE      14.0f
#define EDITOR_JUMP_BUDGET           8       /* lips re-flown per frame        */

/* ========================================================================== */
/* Presentation                                                               */
/* ========================================================================== */

#define SHAKE_CRASH                  10.0f
#define SHAKE_ROUGH                  4.0f
#define SHAKE_LANDING                2.5f

#endif /* CONFIG_H */
