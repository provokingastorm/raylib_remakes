/*
 * bike.c
 * ----------------------------------------------------------------------------
 * Bike physics (see bike.h).  Nothing in here may touch the game, the RNG,
 * audio or particles: the AI runs this code on copies of riders to look
 * ahead, and --verify relies on it being deterministic.
 * ----------------------------------------------------------------------------
 */

#include "bike.h"

#include <math.h>
#include <string.h>

#define PI_F                 3.14159265f
#define AIR_LEAN_DEADZONE    0.05f
#define AIR_LEAN_GAIN        3.0f    /* lean per radian of pitch error        */
#define PREDICT_MAX_SECONDS  6.0f

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

static float clampf(const float value, const float low, const float high)
{
    return value < low ? low : (value > high ? high : value);
}

static float wrap_angle(float angle)
{
    while (angle > PI_F)
    {
        angle -= 2.0f * PI_F;
    }
    while (angle < -PI_F)
    {
        angle += 2.0f * PI_F;
    }
    return angle;
}

static float approach(const float value, const float target, const float step)
{
    if (value < target)
    {
        return value + step < target ? value + step : target;
    }
    return value - step > target ? value - step : target;
}

/* True when the cell under the front of the bike holds a bale in its lane. */
static bool front_on_bale(const track_state_t *const track, const entity_t *const bike)
{
    return track_surface_at(track, bike->x + BIKE_LENGTH * 0.5f, bike->lane) == SURFACE_BALE;
}

float bike_ground_angle(const track_state_t *const track, const float x)
{
    return atanf(track_slope_at(track, x));
}

bool bike_is_riding(const entity_t *const bike)
{
    return bike->crash_timer <= 0.0f && bike->stall_timer <= 0.0f;
}

/* ========================================================================== */
/* Placement and crashes                                                      */
/* ========================================================================== */

void bike_place(entity_t *const bike, const track_state_t *const track, const float x,
                const int lane)
{
    const int clamped = lane < 0 ? 0 : (lane >= LANE_COUNT ? LANE_COUNT - 1 : lane);
    bike->x = x;
    bike->lane = clamped;
    bike->lane_target = clamped;
    bike->lane_from = clamped;
    bike->z = track_lane_depth(clamped);
    bike->h = track_height_at(track, x);
    bike->speed = 0.0f;
    bike->vh = 0.0f;
    bike->pitch = bike_ground_angle(track, x);
    bike->pitch_rate = 0.0f;
    bike->wheelie = 0.0f;
    bike->on_ground = true;
    bike->air_time = 0.0f;
    bike->bobble_timer = 0.0f;
    bike->stall_timer = 0.0f;
    bike->crash_timer = 0.0f;
    bike->last_landing = LANDING_NONE;
    bike->crash_cause = CRASH_NONE;
}

void bike_crash(entity_t *const bike, const crash_cause_t cause)
{
    if (bike->crash_timer > 0.0f)
    {
        return;
    }
    bike->crash_timer = CRASH_SECONDS;
    bike->crash_cause = cause;
    bike->wheelie = 0.0f;
    bike->bobble_timer = 0.0f;
    bike->stall_timer = 0.0f;
}

/* ========================================================================== */
/* Prediction and air control                                                 */
/* ========================================================================== */

void bike_predict_landing(const track_state_t *const track, const entity_t *const bike,
                          float *const out_x, float *const out_angle, float *const out_seconds)
{
    float x = bike->x;
    float h = bike->h;
    float vh = bike->vh;
    float speed = bike->speed;
    float seconds = 0.0f;
    while (seconds < PREDICT_MAX_SECONDS)
    {
        vh -= GRAVITY * FIXED_TIMESTEP;
        if (vh < -MAX_FALL_SPEED)
        {
            vh = -MAX_FALL_SPEED;
        }
        speed = speed - AIR_DRAG * FIXED_TIMESTEP > 0.0f ? speed - AIR_DRAG * FIXED_TIMESTEP : 0.0f;
        x += speed * FIXED_TIMESTEP;
        h += vh * FIXED_TIMESTEP;
        seconds += FIXED_TIMESTEP;
        if (h <= track_height_at(track, x))
        {
            break;
        }
    }
    *out_x = x;
    *out_angle = bike_ground_angle(track, x);
    *out_seconds = seconds;
}

float bike_air_lean(const entity_t *const bike, const float target_pitch)
{
    const float error = wrap_angle(bike->pitch - target_pitch);
    /* Damp with the current spin so the nose settles instead of swinging. */
    const float lean = error * AIR_LEAN_GAIN + bike->pitch_rate * 0.12f;
    return clampf(lean, -1.0f, 1.0f);
}

/* ========================================================================== */
/* Ground                                                                     */
/* ========================================================================== */

static void apply_surface(entity_t *const bike, const surface_t surface, const float delta_seconds)
{
    switch (surface)
    {
        case SURFACE_MUD:
            if (bike->speed > MUD_SPEED)
            {
                bike->speed = approach(bike->speed, MUD_SPEED, MUD_DECEL * delta_seconds);
            }
            break;
        case SURFACE_WATER:
            if (bike->speed > WATER_SPEED)
            {
                bike->speed = approach(bike->speed, WATER_SPEED, WATER_DECEL * delta_seconds);
            }
            break;
        case SURFACE_ROUGH:
            if (bike->wheelie < WHEELIE_SKIM && bike->speed > ROUGH_MIN_SPEED)
            {
                bike->speed = approach(bike->speed, ROUGH_MIN_SPEED, ROUGH_DECEL * delta_seconds);
            }
            break;
        default:
            break;
    }
}

static unsigned int surface_event(const surface_t surface)
{
    switch (surface)
    {
        case SURFACE_MUD:   return BIKE_EVENT_ENTER_MUD;
        case SURFACE_WATER: return BIKE_EVENT_ENTER_WATER;
        case SURFACE_ROUGH: return BIKE_EVENT_ENTER_ROUGH;
        default:            return 0u;
    }
}

static void take_off(const track_state_t *const track, entity_t *const bike, const float x,
                     const float h, const float vh, const float slope_before,
                     const float seconds_in_air)
{
    bike->on_ground = false;
    bike->x = x;
    bike->h = h;
    bike->vh = vh;
    bike->air_time = seconds_in_air;
    bike->pitch = atanf(slope_before) + bike->wheelie;
    bike->pitch_rate = 0.0f;
    bike->wheelie = 0.0f;
    bike_predict_landing(track, bike, &bike->landing_x, &bike->landing_angle,
                         &bike->landing_time);
}

static unsigned int ground_step(const track_state_t *const track, entity_t *const bike,
                                const bike_controls_t *const controls, const bool throttle,
                                const bool turbo, const bool stalled, const float delta_seconds)
{
    unsigned int events = 0u;
    const float slope_before = track_slope_at(track, bike->x);
    const surface_t surface_before = track_surface_at(track, bike->x, bike->lane);

    /* ---- Speed ----------------------------------------------------------- */
    float target = 0.0f;
    float accel = 0.0f;
    if (turbo)
    {
        target = TURBO_SPEED * bike->engine_power;
        accel = TURBO_ACCEL;
    }
    else if (throttle)
    {
        target = THROTTLE_SPEED * bike->engine_power;
        accel = THROTTLE_ACCEL;
    }
    if (target > 0.0f && bike->speed < target)
    {
        bike->speed = approach(bike->speed, target, accel * delta_seconds);
    }
    else if (target > 0.0f)
    {
        bike->speed = approach(bike->speed, target, OVERSPEED_DECAY * delta_seconds);
    }
    else
    {
        bike->speed = approach(bike->speed, 0.0f,
                               (stalled ? STALL_DECEL : COAST_DECEL) * delta_seconds);
    }
    bike->speed -= SLOPE_DRAG * slope_before * delta_seconds;
    apply_surface(bike, surface_before, delta_seconds);
    bike->speed = clampf(bike->speed, 0.0f, MAX_GROUND_SPEED);

    /* ---- Wheelie --------------------------------------------------------- */
    if (bike->speed > WHEELIE_MIN_SPEED && controls->lean < -0.3f && !stalled)
    {
        bike->wheelie += WHEELIE_RAISE * -controls->lean * delta_seconds;
    }
    else if (controls->lean > 0.3f)
    {
        bike->wheelie -= WHEELIE_PUSH * delta_seconds;
    }
    else
    {
        bike->wheelie -= WHEELIE_FALL * delta_seconds;
    }
    if (bike->wheelie < 0.0f)
    {
        bike->wheelie = 0.0f;
    }
    if (bike->wheelie > WHEELIE_FLIP)
    {
        bike_crash(bike, CRASH_LOOPED);
        return events | BIKE_EVENT_CRASHED;
    }

    /* ---- Lanes ----------------------------------------------------------- */
    const float settled_z = track_lane_depth(bike->lane_target);
    if (controls->lane_change != 0 && bike->lane_target == bike->lane &&
        fabsf(bike->z - settled_z) < 0.5f && !stalled && bike->bobble_timer <= 0.0f)
    {
        int next = bike->lane + (controls->lane_change > 0 ? 1 : -1);
        next = next < 0 ? 0 : (next >= LANE_COUNT ? LANE_COUNT - 1 : next);
        if (next != bike->lane)
        {
            bike->lane_from = bike->lane;
            bike->lane_target = next;
            events |= BIKE_EVENT_LANE_START;
        }
    }
    const float target_z = track_lane_depth(bike->lane_target);
    bike->z = approach(bike->z, target_z, LANE_CHANGE_SPEED * delta_seconds);
    bike->lane = fabsf(bike->z - target_z) < 0.01f ? bike->lane_target
                                                    : track_lane_from_depth(bike->z);

    /* ---- Move ------------------------------------------------------------ */
    const float old_x = bike->x;
    const float new_x = old_x + bike->speed * delta_seconds;
    const float slope_after = track_slope_at(track, new_x);

    if (slope_after > MAX_CLIMB_SLOPE)
    {
        bike_crash(bike, CRASH_CASED);
        return events | BIKE_EVENT_CRASHED;
    }

    /* Crossing a cell edge where the ground falls away: take off. */
    const float old_cell = floorf(old_x / CELL_WIDTH);
    const float new_cell = floorf(new_x / CELL_WIDTH);
    if (new_cell > old_cell && bike->speed > 0.0f &&
        (slope_before - slope_after) * bike->speed > LAUNCH_MIN_VERTICAL)
    {
        const float edge_x = new_cell * CELL_WIDTH;
        const float before_edge = (edge_x - old_x) / bike->speed;
        const float after_edge = delta_seconds - before_edge;
        const float launch_vh = bike->speed * slope_before;
        const float h = track_height_at(track, edge_x) + launch_vh * after_edge -
                        0.5f * GRAVITY * after_edge * after_edge;
        if (h > track_height_at(track, new_x))
        {
            take_off(track, bike, new_x, h, launch_vh - GRAVITY * after_edge, slope_before,
                     after_edge);
            return events | BIKE_EVENT_TAKEOFF;
        }
    }

    bike->x = new_x;
    bike->h = track_height_at(track, new_x);
    bike->vh = bike->speed * slope_after;

    if (front_on_bale(track, bike))
    {
        bike_crash(bike, CRASH_BALE);
        return events | BIKE_EVENT_CRASHED;
    }

    /* The drawn pitch follows the ground smoothly (cell edges are corners). */
    const float target_pitch = atanf(slope_after) + bike->wheelie;
    const float follow = GROUND_PITCH_FOLLOW * delta_seconds;
    bike->pitch += (target_pitch - bike->pitch) * (follow < 1.0f ? follow : 1.0f);
    bike->pitch_rate = 0.0f;

    const surface_t surface_after = track_surface_at(track, new_x, bike->lane);
    if (surface_after != surface_before)
    {
        events |= surface_event(surface_after);
    }
    return events;
}

/* ========================================================================== */
/* Air and landing                                                            */
/* ========================================================================== */

static unsigned int land(const track_state_t *const track, entity_t *const bike,
                         const float ground)
{
    const float slope = track_slope_at(track, bike->x);
    const float angle = atanf(slope);
    bike->h = ground;
    bike->on_ground = true;

    /* Coming down onto the face of a jump: cased it. */
    if (slope > CASE_SLOPE && bike->air_time >= HOP_SECONDS)
    {
        bike_crash(bike, CRASH_CASED);
        return BIKE_EVENT_CRASHED;
    }
    if (front_on_bale(track, bike))
    {
        bike_crash(bike, CRASH_BALE);
        return BIKE_EVENT_CRASHED;
    }

    const float difference = wrap_angle(bike->pitch - angle);
    const float magnitude = fabsf(difference);
    const float into = bike->speed * sinf(angle) - bike->vh * cosf(angle);

    if (magnitude > CRASH_ANGLE || (into > HARD_IMPACT_SPEED && magnitude > CLEAN_ANGLE))
    {
        bike_crash(bike, CRASH_LANDING);
        return BIKE_EVENT_CRASHED;
    }

    landing_t quality;
    if (bike->air_time < HOP_SECONDS)
    {
        quality = magnitude > CLEAN_ANGLE ? LANDING_ROUGH : LANDING_HOP;
    }
    else if (into > HARD_IMPACT_SPEED)
    {
        quality = LANDING_ROUGH;
    }
    else if (magnitude <= PERFECT_ANGLE)
    {
        quality = LANDING_PERFECT;
    }
    else if (magnitude <= CLEAN_ANGLE)
    {
        quality = LANDING_CLEAN;
    }
    else
    {
        quality = LANDING_ROUGH;
    }

    switch (quality)
    {
        case LANDING_PERFECT:
        {
            const float cap = TURBO_SPEED * bike->engine_power + PERFECT_BOOST;
            bike->speed = bike->speed + PERFECT_BOOST < cap ? bike->speed + PERFECT_BOOST : cap;
            bike->heat = bike->heat - PERFECT_COOL > 0.0f ? bike->heat - PERFECT_COOL : 0.0f;
            break;
        }
        case LANDING_CLEAN:
            bike->speed *= CLEAN_KEEP;
            break;
        case LANDING_ROUGH:
            bike->speed *= ROUGH_KEEP;
            bike->bobble_timer = BOBBLE_SECONDS;
            break;
        default:
            break;
    }

    /* Coming down tail first rides out as a short wheelie. */
    bike->wheelie = difference > 0.0f ? fminf(difference * LANDING_WHEELIE_SHARE,
                                              LANDING_WHEELIE_MAX)
                                      : 0.0f;
    bike->vh = bike->speed * slope;
    bike->pitch_rate = 0.0f;
    bike->last_landing = quality;
    return BIKE_EVENT_LANDED;
}

static unsigned int air_step(const track_state_t *const track, entity_t *const bike,
                             const bike_controls_t *const controls, const float delta_seconds)
{
    bike->vh -= GRAVITY * delta_seconds;
    if (bike->vh < -MAX_FALL_SPEED)
    {
        bike->vh = -MAX_FALL_SPEED;
    }
    bike->speed = approach(bike->speed, 0.0f, AIR_DRAG * delta_seconds);

    /* Rotation: lean spins the bike, no lean lets it drift to the path. */
    const float flight = atan2f(bike->vh, bike->speed > 1.0f ? bike->speed : 1.0f);
    float target_rate = -controls->lean * AIR_ROTATE_SPEED;
    if (fabsf(controls->lean) < AIR_LEAN_DEADZONE)
    {
        target_rate += clampf(wrap_angle(flight - bike->pitch) * AIR_ALIGN_GAIN, -AIR_ALIGN_MAX,
                              AIR_ALIGN_MAX);
    }
    const float response = AIR_ROTATE_RESPONSE * delta_seconds;
    bike->pitch_rate += (target_rate - bike->pitch_rate) * (response < 1.0f ? response : 1.0f);
    bike->pitch = wrap_angle(bike->pitch + bike->pitch_rate * delta_seconds);

    /* A lane change already under way finishes in the air. */
    const float target_z = track_lane_depth(bike->lane_target);
    bike->z = approach(bike->z, target_z, LANE_CHANGE_SPEED * delta_seconds);
    bike->lane = fabsf(bike->z - target_z) < 0.01f ? bike->lane_target
                                                    : track_lane_from_depth(bike->z);

    bike->x += bike->speed * delta_seconds;
    bike->h += bike->vh * delta_seconds;
    bike->air_time += delta_seconds;

    const float ground = track_height_at(track, bike->x);
    if (bike->h - ground < BALE_HEIGHT && front_on_bale(track, bike))
    {
        bike_crash(bike, CRASH_BALE);
        return BIKE_EVENT_CRASHED;
    }
    if (bike->h <= ground)
    {
        return land(track, bike, ground);
    }
    return 0u;
}

/* ========================================================================== */
/* Step                                                                       */
/* ========================================================================== */

unsigned int bike_step(const track_state_t *const track, entity_t *const bike,
                       const bike_controls_t *const controls, const float delta_seconds)
{
    bike->ctl_throttle = controls->throttle;
    bike->ctl_turbo = controls->turbo;
    bike->ctl_lean = controls->lean;
    bike->ctl_lane = controls->lane_change;

    if (bike->crash_timer > 0.0f)
    {
        bike->speed = 0.0f;
        bike->vh = 0.0f;
        return 0u;
    }
    if (bike->ghost_timer > 0.0f)
    {
        bike->ghost_timer -= delta_seconds;
    }
    if (bike->bobble_timer > 0.0f)
    {
        bike->bobble_timer -= delta_seconds;
    }

    unsigned int events = 0u;
    const bool stalled = bike->stall_timer > 0.0f;
    if (stalled)
    {
        bike->stall_timer -= delta_seconds;
        const float remaining = bike->stall_timer > 0.0f ? bike->stall_timer / OVERHEAT_SECONDS
                                                         : 0.0f;
        bike->heat = OVERHEAT_RECOVER_HEAT + (1.0f - OVERHEAT_RECOVER_HEAT) * remaining;
        if (bike->stall_timer <= 0.0f)
        {
            bike->stall_timer = 0.0f;
            bike->heat = OVERHEAT_RECOVER_HEAT;
            events |= BIKE_EVENT_RECOVERED;
        }
    }

    const bool can_drive = !stalled && bike->bobble_timer <= 0.0f;
    const bool turbo = controls->turbo && can_drive;
    const bool throttle = (controls->throttle || controls->turbo) && can_drive;

    if (bike->on_ground)
    {
        events |= ground_step(track, bike, controls, throttle, turbo, stalled, delta_seconds);
    }
    else
    {
        events |= air_step(track, bike, controls, delta_seconds);
    }
    if ((events & BIKE_EVENT_CRASHED) != 0u)
    {
        return events;
    }

    /* ---- Engine heat ----------------------------------------------------- */
    if (!stalled)
    {
        if (turbo && bike->on_ground)
        {
            bike->heat += HEAT_TURBO_RATE * delta_seconds;
        }
        else
        {
            bike->heat -= (bike->on_ground ? HEAT_COOL_RATE : HEAT_AIR_COOL) * delta_seconds;
        }
        if (bike->on_ground && track_surface_at(track, bike->x, bike->lane) == SURFACE_WATER)
        {
            bike->heat -= WATER_COOL * delta_seconds;
        }
        bike->heat = clampf(bike->heat, 0.0f, 1.0f);
        if (bike->heat >= 1.0f)
        {
            bike->stall_timer = OVERHEAT_SECONDS;
            bike->wheelie = 0.0f;
            events |= BIKE_EVENT_OVERHEATED;
        }
    }
    return events;
}

/* ========================================================================== */
/* Jump simulation                                                            */
/* ========================================================================== */

#define JUMP_SIM_SECONDS      4.0f
#define JUMP_POINT_STRIDE     3       /* steps between recorded points       */
#define JUMP_NO_AIR_SECONDS   0.2f

static void jump_add_point(bike_jump_t *const jump, const entity_t *const sim)
{
    if (jump->point_count < BIKE_JUMP_POINTS)
    {
        jump->points[jump->point_count].x = sim->x;
        jump->points[jump->point_count].y = sim->h;
        jump->point_count += 1;
    }
    else
    {
        /* Out of room: keep moving the last point so the arc still ends
         * where the bike does. */
        jump->points[BIKE_JUMP_POINTS - 1].x = sim->x;
        jump->points[BIKE_JUMP_POINTS - 1].y = sim->h;
    }
}

void bike_fly_lip(const track_state_t *const track, const track_lip_t *const lip,
                  const float speed, bike_jump_t *const out_jump)
{
    bike_jump_t *const jump = out_jump;
    jump->flew = false;
    jump->landed = false;
    jump->crashed = false;
    jump->landing = LANDING_NONE;
    jump->crash_cause = CRASH_NONE;
    jump->land_x = lip->x;
    jump->point_count = 0;

    entity_t sim;
    memset(&sim, 0, sizeof(sim));
    sim.engine_power = speed / THROTTLE_SPEED;
    bike_place(&sim, track, lip->x - 2.0f, 1);
    sim.speed = speed;
    sim.vh = speed * lip->slope_before;
    sim.pitch = atanf(lip->slope_before);

    const bike_controls_t ground = { true, false, 0.0f, 0 };
    int step = 0;
    for (float seconds = 0.0f; seconds < JUMP_SIM_SECONDS; seconds += FIXED_TIMESTEP, ++step)
    {
        bike_controls_t controls = ground;
        if (!sim.on_ground)
        {
            controls.lean = bike_air_lean(&sim, sim.landing_angle);
        }
        const unsigned int events = bike_step(track, &sim, &controls, FIXED_TIMESTEP);
        if ((events & BIKE_EVENT_TAKEOFF) != 0u)
        {
            jump->flew = true;
            jump_add_point(jump, &sim);
        }
        else if (jump->flew && step % JUMP_POINT_STRIDE == 0)
        {
            jump_add_point(jump, &sim);
        }
        if ((events & BIKE_EVENT_CRASHED) != 0u)
        {
            jump->crashed = true;
            jump->crash_cause = sim.crash_cause;
            jump->land_x = sim.x;
            jump_add_point(jump, &sim);
            return;
        }
        if ((events & BIKE_EVENT_LANDED) != 0u)
        {
            jump->landed = true;
            jump->landing = sim.last_landing;
            jump->land_x = sim.x;
            jump_add_point(jump, &sim);
            return;
        }
        if (!jump->flew && seconds > JUMP_NO_AIR_SECONDS)
        {
            return; /* rolled over it */
        }
    }
}

bool bike_jump_ok(const bike_jump_t *const jump)
{
    if (!jump->flew)
    {
        return true;
    }
    /* Hops are too short to rate and land fine. */
    return jump->landed && (jump->landing == LANDING_PERFECT || jump->landing == LANDING_CLEAN ||
                            jump->landing == LANDING_HOP);
}
