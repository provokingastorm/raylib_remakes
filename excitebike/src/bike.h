/*
 * bike.h
 * ----------------------------------------------------------------------------
 * Bike physics.  Pure: bike_step reads the track and one rider entity and
 * writes only that entity, with no randomness, sound or particles.  The
 * player, the rivals, the AI's look-ahead simulations and --verify all run
 * exactly this code, so a plan that works in a simulation works in the race.
 *
 * On the ground
 *   Throttle chases THROTTLE_SPEED, turbo chases TURBO_SPEED but heats the
 *   engine.  Slopes drag or push, mud and water cap speed, ruts slow the bike
 *   unless the front wheel is up.  Leaning back raises a wheelie (too far
 *   loops the bike), up / down change lanes.
 *
 * Taking off
 *   Where the ground falls away faster than the bike can follow (a slope
 *   break times speed above LAUNCH_MIN_VERTICAL) the bike leaves the ground
 *   with the vertical speed of the face it was on.
 *
 * In the air
 *   Gravity pulls, lean rotates the bike.  With no lean the nose drifts
 *   toward the flight path.  The trajectory does not depend on pitch, so the
 *   landing spot is known at take off (landing_x / landing_angle).
 *
 * Landing
 *   The difference between pitch and the ground's angle rates the landing:
 *   perfect (speed boost, engine cools), clean, rough (big speed loss and a
 *   bobble) or a crash.  A hard impact into flat ground is at best rough.
 * ----------------------------------------------------------------------------
 */

#ifndef BIKE_H
#define BIKE_H

#include <stdbool.h>

#include "entity.h"
#include "track.h"

typedef struct bike_controls_s
{
    bool  throttle;
    bool  turbo;
    float lean;          /* -1 back (nose up, wheelie) .. +1 forward          */
    int   lane_change;   /* -1 toward the far lane, +1 near, 0 stay           */
} bike_controls_t;

/* Events reported by bike_step (bit mask). */
#define BIKE_EVENT_TAKEOFF     (1u << 0)
#define BIKE_EVENT_LANDED      (1u << 1)  /* see entity->last_landing        */
#define BIKE_EVENT_CRASHED     (1u << 2)  /* see entity->crash_cause         */
#define BIKE_EVENT_OVERHEATED  (1u << 3)
#define BIKE_EVENT_RECOVERED   (1u << 4)  /* engine back after a stall       */
#define BIKE_EVENT_LANE_START  (1u << 5)
#define BIKE_EVENT_ENTER_MUD   (1u << 6)
#define BIKE_EVENT_ENTER_WATER (1u << 7)
#define BIKE_EVENT_ENTER_ROUGH (1u << 8)

/* Puts the bike upright and still on the ground at x in a lane. */
void bike_place(entity_t *bike, const track_state_t *track, float x, int lane);

/* One fixed step.  Returns BIKE_EVENT_* bits. */
unsigned int bike_step(const track_state_t *track, entity_t *bike,
                       const bike_controls_t *controls, float delta_seconds);

/* Knocks the rider off (crash_timer starts; rider.c handles the rest). */
void bike_crash(entity_t *bike, crash_cause_t cause);

/* Where the current flight comes down (follows the same integration as
 * bike_step).  Writes the landing x, ground angle and seconds from now. */
void bike_predict_landing(const track_state_t *track, const entity_t *bike, float *out_x,
                          float *out_angle, float *out_seconds);

/* Lean input that steers the pitch toward `target_pitch` in the air. */
float bike_air_lean(const entity_t *bike, float target_pitch);

/* Not crashed, not stalled. */
bool bike_is_riding(const entity_t *bike);

/* One jump flown off a lip at a held approach speed with perfect air
 * control: the --verify jump table and the editor's jump preview. */
#define BIKE_JUMP_POINTS 64

typedef struct bike_jump_s
{
    bool          flew;                    /* left the ground at all         */
    bool          landed;                  /* came down (rated in landing)   */
    bool          crashed;
    landing_t     landing;
    crash_cause_t crash_cause;
    float         land_x;                  /* lap x where it came down       */
    int           point_count;
    Vector2       points[BIKE_JUMP_POINTS];/* (x, h) from take off to touch down */
} bike_jump_t;

void bike_fly_lip(const track_state_t *track, const track_lip_t *lip, float speed,
                  bike_jump_t *out_jump);

/* A perfect, clean or hop landing, or a lip the bike rolls over at that
 * speed. */
bool bike_jump_ok(const bike_jump_t *jump);

/* Ground angle (radians) under x. */
float bike_ground_angle(const track_state_t *track, float x);

#endif /* BIKE_H */
