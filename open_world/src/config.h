/*
 * config.h
 * ----------------------------------------------------------------------------
 * Every tunable number in Port Calder lives here, grouped by the system that
 * reads it.  The city layout itself lives in city_data.c and the missions in
 * missions.c, because they are data rather than single knobs.
 *
 * World coordinates
 *   Units are meters and seconds.  Y is up.  The city is a square island:
 *   roads run along every multiple of BLOCK_PITCH on both X and Z, from 0 to
 *   CITY_SIZE, and the blocks sit between them.  On the map screen +X is to
 *   the right (east) and +Z is down (south), so north is -Z.
 *
 *   Yaw is measured so that a yaw of 0 faces +Z and
 *       forward(yaw) = ( sin(yaw), 0, cos(yaw) )
 *       right(yaw)   = (-cos(yaw), 0, sin(yaw) )
 *   which matches raylib's right handed axes (looking down +Z, +X is left).
 * ----------------------------------------------------------------------------
 */

#ifndef CONFIG_H
#define CONFIG_H

#include "raylib.h"

/* ========================================================================== */
/* Window and timing                                                          */
/* ========================================================================== */

#define WINDOW_TITLE                 "Port Calder"
#define WINDOW_WIDTH                 1280
#define WINDOW_HEIGHT                720
#define UI_HEIGHT                    720.0f  /* HUD is laid out for this height */
#define TARGET_FRAMES_PER_SECOND     60
#define FIXED_TIMESTEP               (1.0f / 60.0f)
#define MAX_STEPS_PER_FRAME          5       /* avoids the spiral of death     */
#define CLIP_NEAR                    0.15
#define CLIP_FAR                     1400.0

/* ========================================================================== */
/* City layout                                                                */
/* ========================================================================== */

#define CITY_BLOCKS                  10      /* blocks per side                */
#define CITY_SEED                    20261201u
#define BLOCK_PITCH                  64.0f   /* road center to road center     */
#define CITY_SIZE                    (CITY_BLOCKS * BLOCK_PITCH)
#define ROAD_NODES                   (CITY_BLOCKS + 1)
#define ROAD_HALF_WIDTH              6.0f    /* center line to curb            */
#define SIDEWALK_WIDTH               4.0f
#define CURB_HEIGHT                  0.15f
#define LANE_OFFSET                  2.8f    /* lane center from road center   */
#define PROMENADE_WIDTH              16.0f   /* land past the ring road curb   */
#define LAND_MIN                     (-(ROAD_HALF_WIDTH + PROMENADE_WIDTH))
#define LAND_MAX                     (CITY_SIZE + ROAD_HALF_WIDTH + PROMENADE_WIDTH)
#define SEAWALL_HEIGHT               1.1f
#define WATER_LEVEL                  (-1.8f)
#define FLOOR_HEIGHT                 3.5f    /* one row of windows             */
#define BAY_WIDTH                    3.0f    /* one column of windows          */

#define MAX_CITY_BOXES               6144
#define MAX_CITY_PIECES              1600    /* rendered building volumes      */
#define MAX_CITY_PROPS               6144
#define MAX_CITY_LAMPS               1024
#define MAX_CITY_MARKERS             1024
#define COLLISION_CELL               8.0f
#define COLLISION_ORIGIN             (-48.0f)
#define COLLISION_GRID               92      /* cells per side                 */
#define MAX_COLLISION_REFS           90000

/* ========================================================================== */
/* Navigation                                                                 */
/* ========================================================================== */

#define NAV_CELL                     1.0f
#define NAV_ORIGIN                   (-40.0f)
#define NAV_SIZE                     720     /* cells per side                 */
#define NAV_AGENT_RADIUS             0.40f
#define NAV_MAX_EXPANSIONS           60000
#define MAX_PATH_POINTS              16

/* ========================================================================== */
/* People                                                                     */
/* ========================================================================== */

#define HUMAN_RADIUS                 0.38f
#define HUMAN_HEIGHT                 1.80f
#define HUMAN_CROUCH_HEIGHT          1.10f
#define HUMAN_EYE_HEIGHT             1.62f
#define HUMAN_STEP_HEIGHT            0.45f
#define HUMAN_GRAVITY                22.0f
#define HUMAN_JUMP_SPEED             7.2f
#define HUMAN_GROUND_ACCEL           30.0f
#define HUMAN_AIR_ACCEL              6.0f
#define HUMAN_TURN_RATE              10.0f   /* rad/s when not aiming          */

#define WALK_SPEED                   1.5f    /* civilians strolling            */
#define RUN_SPEED                    5.2f
#define SPRINT_SPEED                 7.6f
#define AIM_MOVE_SPEED               2.8f
#define CROUCH_MOVE_SPEED            2.0f

#define PLAYER_HEALTH                100.0f
#define MAX_ARMOR                    100.0f
#define CIVILIAN_HEALTH              40.0f
#define GANG_HEALTH                  60.0f
#define POLICE_HEALTH                75.0f
#define BOSS_HEALTH                  260.0f
#define LIEUTENANT_HEALTH            140.0f
#define HEADSHOT_MULTIPLIER          2.2f
#define KNOCK_SECONDS                1.6f
#define CORPSE_SECONDS               40.0f

/* ========================================================================== */
/* Camera                                                                     */
/* ========================================================================== */

#define CAMERA_FOV                   65.0f
#define CAMERA_AIM_FOV               46.0f
#define CAMERA_DISTANCE              4.0f
#define CAMERA_AIM_DISTANCE          2.5f
#define CAMERA_SHOULDER              0.68f   /* over the right shoulder        */
#define CAMERA_PIVOT_HEIGHT          1.55f
#define CAMERA_CROUCH_DROP           0.55f
#define CAMERA_PITCH_MIN             (-1.15f)
#define CAMERA_PITCH_MAX             0.95f
#define CAMERA_MOUSE_SENSITIVITY     0.0024f
#define CAMERA_PAD_SENSITIVITY       3.2f    /* rad/s at full stick            */
#define CAMERA_CAR_DISTANCE          7.0f
#define CAMERA_CAR_HEIGHT            2.4f
#define CAMERA_CAR_FREELOOK_SECONDS  1.6f

/* ========================================================================== */
/* Vehicles                                                                   */
/* ========================================================================== */

#define CAR_MAX_STEER                0.62f   /* radians at the front wheels    */
#define CAR_STEER_RATE               3.2f    /* how fast the wheel turns       */
#define CAR_STEER_SPEED_FALLOFF      0.035f  /* less lock at speed             */
#define CAR_GRIP                     9.0f    /* lateral velocity decay         */
#define CAR_HANDBRAKE_GRIP           1.4f
#define CAR_ROLLING_DRAG             0.35f
#define CAR_AIR_DRAG                 0.0042f
#define CAR_BRAKE                    16.0f
#define CAR_RESTITUTION              0.25f
#define CAR_CRASH_DAMAGE_SPEED       7.0f    /* impacts above this hurt        */
#define CAR_CRASH_DAMAGE             4.0f    /* per m/s above the threshold    */
#define CAR_HIT_PERSON_SPEED         3.5f    /* knocks people down             */
#define CAR_BURN_SECONDS             5.0f    /* burning before it blows        */
#define CAR_WRECK_SECONDS            45.0f
#define CAR_ENTER_DISTANCE           3.4f
#define CAR_BAIL_SPEED               9.0f    /* exit faster than this = tumble */

/* ========================================================================== */
/* Traffic and crowds                                                         */
/* ========================================================================== */

#define TRAFFIC_TARGET               20
#define TRAFFIC_SPAWN_MIN            70.0f
#define TRAFFIC_SPAWN_MAX            150.0f
#define TRAFFIC_DESPAWN              190.0f
#define TRAFFIC_CRUISE_SPEED         11.0f
#define TRAFFIC_TURN_SPEED           5.5f
#define PARKED_SPAWN_RADIUS          110.0f
#define PARKED_DESPAWN               170.0f

#define CROWD_TARGET_DAY             34
#define CROWD_TARGET_NIGHT           16
#define CROWD_SPAWN_MIN              45.0f
#define CROWD_SPAWN_MAX              110.0f
#define CROWD_DESPAWN                140.0f
#define GANG_WALKER_TARGET           6

/* ========================================================================== */
/* AI                                                                         */
/* ========================================================================== */

#define AI_THINK_INTERVAL            0.20f
#define AI_SIGHT_RANGE               42.0f
#define AI_SIGHT_FOV_COS             (-0.20f) /* ~100 degrees each side        */
#define AI_HEARING_GUNSHOT           55.0f
#define AI_LOSE_TARGET_SECONDS       14.0f
#define AI_REACTION_SECONDS          0.55f
#define AI_ALLY_ALERT_RADIUS         28.0f
#define AI_COVER_SEARCH_RADIUS       18.0f
#define AI_REPATH_SECONDS            1.2f
#define ENEMY_DAMAGE_SCALE           0.42f   /* enemy bullets vs the player    */
#define HOSTILE_PROXIMITY            9.0f    /* gangs attack anyone this close */
#define FACTION_ANGER_SECONDS        75.0f

/* ========================================================================== */
/* Heat (police attention)                                                    */
/* ========================================================================== */

#define HEAT_MAX_LEVEL               3
#define HEAT_WITNESS_RADIUS          30.0f
#define HEAT_EVADE_BASE              9.0f    /* unseen seconds to lose level 1 */
#define HEAT_EVADE_PER_LEVEL         5.0f

/* ========================================================================== */
/* World clock and economy                                                    */
/* ========================================================================== */

#define DAY_LENGTH_SECONDS           1080.0f /* one in-game day                */
#define START_HOUR                   16.5f
#define START_MONEY                  250
#define DEATH_COST_FRACTION          0.10f
#define DEATH_COST_MAX               1500
#define HIDEOUT_REWARD               1500
#define HIDEOUT_SPAWN_RADIUS         120.0f
#define HIDEOUT_DESPAWN_RADIUS       175.0f

/* ========================================================================== */
/* Pools                                                                      */
/* ========================================================================== */

/* The simulation owns slots [0, MAX_SIM_ENTITIES).  A co-op client mirrors
 * the host's slots one for one, so handles mean the same thing on both
 * machines, and spawns its own particles in the slots above. */
#define MAX_SIM_ENTITIES             2048
#define MAX_LOCAL_ENTITIES           512
#define MAX_ENTITIES                 (MAX_SIM_ENTITIES + MAX_LOCAL_ENTITIES)
#define MAX_BRAINS                   320     /* behavior tree actors           */
#define MAX_SEATS                    3       /* passengers per vehicle         */
#define MAX_ROUTE_NODES              40
#define PARTICLE_TEXT_LENGTH         24

/* ========================================================================== */
/* Co-op                                                                      */
/* ========================================================================== */

#define MAX_PLAYERS                  8       /* the host plus up to 7 others   */
#define PLAYER_NAME_LENGTH           16
#define NET_DEFAULT_PORT             27960
#define NET_SNAPSHOT_STEPS           3       /* a snapshot every 3 steps: 20 Hz */
#define NET_TIMEOUT_SECONDS          8.0f    /* silence before a drop          */
#define NET_RELEVANT_PEOPLE          170.0f  /* people sent within this range  */
#define NET_RELEVANT_CARS            260.0f
#define NET_RELEVANT_EVENTS          220.0f  /* effects and sounds             */

#endif /* CONFIG_H */
