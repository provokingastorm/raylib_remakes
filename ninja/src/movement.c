/*
 * movement.c
 * ----------------------------------------------------------------------------
 * Courier physics (see movement.h).
 *
 * One step, free movement
 *   1. timers count down; presses refill the jump / rope buffers
 *   2. rope: let go when the button is released, grab a ring when a
 *      buffered press finds one in reach
 *   3. horizontal acceleration (ground, air, overspeed decay)
 *   4. drop through, ground jump, wall jump
 *   5. gravity (lighter while a jump is held), wall slide, terminal speed
 *   6. collided move, then ground / wall probes and landing reactions
 *
 * One step, on the rope
 *   Gravity and a tangential "pump" from the stick drive a pendulum.  While
 *   the rope is taut the outward part of the velocity is removed, then the
 *   body moves with normal collision and is pulled back onto the circle with
 *   a collided move as well, so a rope can never drag the body into a wall.
 * ----------------------------------------------------------------------------
 */

#include "movement.h"

#include <math.h>
#include <string.h>

#define PROBE_TOLERANCE   0.75f
#define WALL_TOLERANCE    1.5f
#define EDGE_EPSILON      0.01f

typedef enum vertical_hit_e
{
    VERTICAL_HIT_NONE = 0,
    VERTICAL_HIT_FLOOR,
    VERTICAL_HIT_CEILING
} vertical_hit_t;

/* ========================================================================== */
/* Small helpers                                                              */
/* ========================================================================== */

static float approach(const float value, const float target, const float amount)
{
    if (value < target)
    {
        return value + amount > target ? target : value + amount;
    }
    return value - amount < target ? target : value - amount;
}

static float clampf(const float value, const float low, const float high)
{
    return value < low ? low : (value > high ? high : value);
}

static int tile_of(const float pixels)
{
    return (int)floorf(pixels / (float)TILE_SIZE);
}

static Rectangle body_rect(const entity_t *const body)
{
    return entity_rect(body);
}

/* ========================================================================== */
/* Collided moves                                                             */
/* ========================================================================== */

/* Moves along x; returns true and stops flush when a wall is hit.  Steps
 * are always shorter than a tile, so checking the leading column is enough. */
static bool move_horizontal(const level_state_t *const level, entity_t *const body,
                            const float dx)
{
    if (dx == 0.0f)
    {
        return false;
    }
    body->x += dx;
    const int first_row = tile_of(body->y - body->half_height + EDGE_EPSILON);
    const int last_row = tile_of(body->y + body->half_height - EDGE_EPSILON);
    if (dx > 0.0f)
    {
        const int column = tile_of(body->x + body->half_width - EDGE_EPSILON);
        for (int row = first_row; row <= last_row; ++row)
        {
            if (level_tile_blocks(level, column, row))
            {
                body->x = (float)(column * TILE_SIZE) - body->half_width;
                return true;
            }
        }
    }
    else
    {
        const int column = tile_of(body->x - body->half_width + EDGE_EPSILON);
        for (int row = first_row; row <= last_row; ++row)
        {
            if (level_tile_blocks(level, column, row))
            {
                body->x = (float)((column + 1) * TILE_SIZE) + body->half_width;
                return true;
            }
        }
    }
    return false;
}

/* Moves along y.  Beams only stop a body that was above them before the
 * move, which is what makes them one way. */
static vertical_hit_t move_vertical(const level_state_t *const level,
                                    entity_t *const body, const float dy,
                                    const bool use_beams)
{
    if (dy == 0.0f)
    {
        return VERTICAL_HIT_NONE;
    }
    const float old_bottom = body->y + body->half_height;
    body->y += dy;
    const int first_column = tile_of(body->x - body->half_width + EDGE_EPSILON);
    const int last_column = tile_of(body->x + body->half_width - EDGE_EPSILON);

    if (dy > 0.0f)
    {
        const int row = tile_of(body->y + body->half_height - EDGE_EPSILON);
        const float row_top = (float)(row * TILE_SIZE);
        for (int column = first_column; column <= last_column; ++column)
        {
            if (level_tile_blocks(level, column, row))
            {
                body->y = row_top - body->half_height;
                return VERTICAL_HIT_FLOOR;
            }
        }
        if (use_beams && old_bottom <= row_top + EDGE_EPSILON)
        {
            for (int column = first_column; column <= last_column; ++column)
            {
                if (level_tile_is_one_way(level, column, row))
                {
                    body->y = row_top - body->half_height;
                    return VERTICAL_HIT_FLOOR;
                }
            }
        }
    }
    else
    {
        const int row = tile_of(body->y - body->half_height + EDGE_EPSILON);
        for (int column = first_column; column <= last_column; ++column)
        {
            if (level_tile_blocks(level, column, row))
            {
                body->y = (float)((row + 1) * TILE_SIZE) + body->half_height;
                return VERTICAL_HIT_CEILING;
            }
        }
    }
    return VERTICAL_HIT_NONE;
}

/* Rising into the very corner of a ceiling tile slides the body sideways
 * instead of stopping the jump dead. */
static void nudge_around_corner(const level_state_t *const level,
                                entity_t *const body, const float dy)
{
    Rectangle moved = body_rect(body);
    moved.y += dy;
    if (!level_rect_hits_solid(level, moved))
    {
        return;
    }
    for (float offset = 1.0f; offset <= CORNER_NUDGE_PIXELS; offset += 1.0f)
    {
        for (int sign = -1; sign <= 1; sign += 2)
        {
            Rectangle shifted = moved;
            shifted.x += offset * (float)sign;
            Rectangle beside = body_rect(body);
            beside.x += offset * (float)sign;
            if (!level_rect_hits_solid(level, shifted) &&
                !level_rect_hits_solid(level, beside))
            {
                body->x += offset * (float)sign;
                return;
            }
        }
    }
}

/* ========================================================================== */
/* Probes                                                                     */
/* ========================================================================== */

/* True when the feet rest exactly on a floor (or a beam when allowed). */
static bool probe_ground(const level_state_t *const level, const entity_t *const body,
                         const bool use_beams, bool *const beams_only)
{
    const float bottom = body->y + body->half_height;
    const int row = tile_of(bottom + 0.5f);
    *beams_only = false;
    if (fabsf(bottom - (float)(row * TILE_SIZE)) > PROBE_TOLERANCE)
    {
        return false;
    }
    const int first_column = tile_of(body->x - body->half_width + EDGE_EPSILON);
    const int last_column = tile_of(body->x + body->half_width - EDGE_EPSILON);
    bool solid = false;
    bool beam = false;
    for (int column = first_column; column <= last_column; ++column)
    {
        if (level_tile_blocks(level, column, row))
        {
            solid = true;
        }
        else if (level_tile_is_one_way(level, column, row))
        {
            beam = true;
        }
    }
    *beams_only = !solid && beam;
    return solid || (use_beams && beam);
}

/* -1 / +1 when a wall is flush against the left / right side, else 0. */
static int probe_wall(const level_state_t *const level, const entity_t *const body)
{
    const int first_row = tile_of(body->y - body->half_height + 2.0f);
    const int last_row = tile_of(body->y + body->half_height - 2.0f);
    const float right = body->x + body->half_width;
    const float left = body->x - body->half_width;

    const int right_column = tile_of(right + 1.0f);
    if (fabsf(right - (float)(right_column * TILE_SIZE)) < WALL_TOLERANCE)
    {
        for (int row = first_row; row <= last_row; ++row)
        {
            if (level_tile_blocks(level, right_column, row))
            {
                return 1;
            }
        }
    }
    const int left_column = tile_of(left - 1.0f);
    if (fabsf(left - (float)((left_column + 1) * TILE_SIZE)) < WALL_TOLERANCE)
    {
        for (int row = first_row; row <= last_row; ++row)
        {
            if (level_tile_blocks(level, left_column, row))
            {
                return -1;
            }
        }
    }
    return 0;
}

/* The tile under the middle of the feet, if it has the given type. */
static bool support_tile_under_center(const level_state_t *const level,
                                      const entity_t *const body,
                                      const tile_type_t type, int *const out_x,
                                      int *const out_y)
{
    const int row = tile_of(body->y + body->half_height + 0.5f);
    const int column = tile_of(body->x);
    if (level_tile(level, column, row) == type)
    {
        *out_x = column;
        *out_y = row;
        return true;
    }
    return false;
}

/* ========================================================================== */
/* Shared integration                                                         */
/* ========================================================================== */

static void report_crumbles(const level_state_t *const level, const entity_t *const body,
                            move_events_t *const events)
{
    const int row = tile_of(body->y + body->half_height + 0.5f);
    const int first_column = tile_of(body->x - body->half_width + EDGE_EPSILON);
    const int last_column = tile_of(body->x + body->half_width - EDGE_EPSILON);
    for (int column = first_column; column <= last_column; ++column)
    {
        if (level_tile(level, column, row) == TILE_CRUMBLE &&
            events->crumble_count < MOVE_MAX_CRUMBLES)
        {
            events->crumble_x[events->crumble_count] = column;
            events->crumble_y[events->crumble_count] = row;
            events->crumble_count += 1;
        }
    }
}

/* Moves by the current velocity with collision, then refreshes ground and
 * wall contact and reacts to landings (drums, crumbling tiles). */
static void integrate(const level_state_t *const level, entity_t *const body,
                      const float delta_seconds, move_events_t *const events)
{
    const bool was_on_ground = body->on_ground;
    const float fall_speed = body->vy;
    const bool use_beams = body->drop_timer <= 0.0f;

    if (move_horizontal(level, body, body->vx * delta_seconds))
    {
        body->vx = 0.0f;
    }

    const float dy = body->vy * delta_seconds;
    if (dy < 0.0f)
    {
        nudge_around_corner(level, body, dy);
    }
    if (move_vertical(level, body, dy, use_beams) == VERTICAL_HIT_CEILING)
    {
        body->vy = 0.0f;
        body->jump_rising = false;
        events->bonked = true;
    }

    bool beams_only = false;
    const bool grounded = body->vy >= 0.0f && probe_ground(level, body, use_beams,
                                                           &beams_only);
    if (grounded)
    {
        int drum_x = 0;
        int drum_y = 0;
        if (support_tile_under_center(level, body, TILE_DRUM, &drum_x, &drum_y))
        {
            body->vy = -DRUM_LAUNCH_SPEED;
            body->on_ground = false;
            body->on_one_way = false;
            body->jump_rising = false;
            body->coyote_timer = 0.0f;
            events->drum_bounced = true;
            events->drum_x = drum_x;
            events->drum_y = drum_y;
        }
        else
        {
            if (!was_on_ground)
            {
                events->landed = true;
                events->landing_speed = fall_speed;
            }
            body->vy = 0.0f;
            body->on_ground = true;
            body->on_one_way = beams_only;
            body->coyote_timer = COYOTE_SECONDS;
            report_crumbles(level, body, events);
        }
    }
    else
    {
        body->on_ground = false;
        body->on_one_way = false;
    }

    const int previous_wall = body->wall_side;
    body->wall_side = body->on_ground ? 0 : probe_wall(level, body);
    if (previous_wall != 0 && body->wall_side == 0 && !body->on_ground &&
        !events->wall_jumped)
    {
        body->wall_grace_side = previous_wall;
        body->wall_grace_timer = WALL_GRACE_SECONDS;
    }
}

/* Ground and air acceleration shared by free movement and a grounded rope. */
static void update_horizontal(entity_t *const body, const float move_x,
                              const float delta_seconds)
{
    if (move_x != 0.0f)
    {
        const float target = move_x * RUN_SPEED;
        const bool overspeed = fabsf(body->vx) > RUN_SPEED && body->vx * move_x > 0.0f;
        float rate;
        if (overspeed)
        {
            rate = body->on_ground ? OVERSPEED_GROUND_DECAY : OVERSPEED_AIR_DECAY;
        }
        else if (body->on_ground)
        {
            rate = body->vx * move_x < 0.0f ? TURN_ACCEL : GROUND_ACCEL;
        }
        else
        {
            rate = AIR_ACCEL;
        }
        body->vx = approach(body->vx, target, rate * delta_seconds);
    }
    else
    {
        const float rate = body->on_ground ? GROUND_FRICTION : AIR_DRAG;
        body->vx = approach(body->vx, 0.0f, rate * delta_seconds);
    }
}

/* ========================================================================== */
/* Free movement                                                              */
/* ========================================================================== */

static void free_step(const level_state_t *const level, entity_t *const body,
                      const move_input_t *const input, const float move_x,
                      const float delta_seconds, move_events_t *const events)
{
    update_horizontal(body, move_x, delta_seconds);

    /* Down + jump on a beam drops through it. */
    if (body->on_ground && body->on_one_way && input->move_y > 0.5f &&
        body->jump_buffer_timer > 0.0f)
    {
        body->drop_timer = DROP_THROUGH_SECONDS;
        body->jump_buffer_timer = 0.0f;
        body->coyote_timer = 0.0f;
        body->on_ground = false;
        body->on_one_way = false;
        body->y += 1.0f;
        events->dropped_through = true;
    }

    if (body->jump_buffer_timer > 0.0f)
    {
        if (body->on_ground || body->coyote_timer > 0.0f)
        {
            body->vy = -JUMP_SPEED;
            body->on_ground = false;
            body->on_one_way = false;
            body->coyote_timer = 0.0f;
            body->jump_buffer_timer = 0.0f;
            body->jump_rising = true;
            events->jumped = true;
        }
        else
        {
            const int side = body->wall_side != 0
                                 ? body->wall_side
                                 : (body->wall_grace_timer > 0.0f ? body->wall_grace_side : 0);
            if (side != 0)
            {
                body->vx = -(float)side * WALL_JUMP_SPEED_X;
                body->vy = -WALL_JUMP_SPEED_Y;
                body->wall_lock_timer = WALL_JUMP_LOCK_SECONDS;
                body->wall_lock_side = side;
                body->wall_grace_timer = 0.0f;
                body->jump_buffer_timer = 0.0f;
                body->jump_rising = true;
                body->facing = -side;
                events->wall_jumped = true;
            }
        }
    }

    if (!body->on_ground)
    {
        float gravity;
        if (body->vy < 0.0f)
        {
            gravity = (body->jump_rising && !input->jump_held) ? GRAVITY_JUMP_CUT
                                                               : GRAVITY_RISE;
        }
        else
        {
            gravity = GRAVITY_FALL;
            body->jump_rising = false;
        }
        body->vy += gravity * delta_seconds;
    }

    /* Pressing into a wall while falling slows the fall to a slide. */
    if (!body->on_ground && body->wall_side != 0 && move_x * (float)body->wall_side > 0.0f &&
        body->vy > 0.0f)
    {
        if (body->vy > WALL_SLIDE_SPEED)
        {
            body->vy = approach(body->vy, WALL_SLIDE_SPEED, WALL_SLIDE_GRIP * delta_seconds);
        }
        events->wall_sliding = true;
    }
    if (body->vy > MAX_FALL_SPEED)
    {
        body->vy = MAX_FALL_SPEED;
    }

    integrate(level, body, delta_seconds, events);
}

/* ========================================================================== */
/* Rope                                                                       */
/* ========================================================================== */

static void swing_step(const level_state_t *const level, entity_t *const body,
                       const move_input_t *const input, const float move_x,
                       const float delta_seconds, move_events_t *const events)
{
    const Vector2 anchor = level->anchors[body->hook_anchor];

    /* Jumping lets go with a kick upward. */
    if (body->jump_buffer_timer > 0.0f)
    {
        body->hook_anchor = -1;
        body->jump_buffer_timer = 0.0f;
        if (body->on_ground)
        {
            body->vy = -JUMP_SPEED; /* a normal jump when standing */
        }
        else
        {
            body->vy = fminf(body->vy - ROPE_JUMP_BOOST, -ROPE_JUMP_BOOST);
        }
        if (body->vy < -ROPE_JUMP_MAX_SPEED)
        {
            body->vy = -ROPE_JUMP_MAX_SPEED;
        }
        body->jump_rising = true;
        body->on_ground = false;
        events->rope_jumped = true;
        events->unhooked = true;
        body->vy += GRAVITY_RISE * delta_seconds;
        integrate(level, body, delta_seconds, events);
        return;
    }

    /* Up / down climbs the rope. */
    if (input->move_y < -0.5f)
    {
        body->rope_length -= ROPE_REEL_SPEED * delta_seconds;
    }
    else if (input->move_y > 0.5f)
    {
        body->rope_length += ROPE_REEL_SPEED * delta_seconds;
    }
    body->rope_length = clampf(body->rope_length, ROPE_MIN_LENGTH, ROPE_MAX_LENGTH);

    float dx = body->x - anchor.x;
    float dy = body->y - anchor.y;
    float distance = sqrtf(dx * dx + dy * dy);
    if (distance < 0.001f)
    {
        distance = 0.001f;
    }
    const float radial_x = dx / distance;
    const float radial_y = dy / distance;
    const float tangent_x = -radial_y;
    const float tangent_y = radial_x;

    if (body->on_ground)
    {
        /* Standing with a slack rope: run normally, the rope only stops
         * the body from wandering past its length. */
        update_horizontal(body, move_x, delta_seconds);
    }
    else
    {
        body->vy += SWING_GRAVITY * delta_seconds;
        /* The stick pushes along the tangent; strongest at the bottom of the
         * swing where the tangent is horizontal. */
        const float push = move_x * SWING_PUMP * tangent_x * delta_seconds;
        body->vx += push * tangent_x;
        body->vy += push * tangent_y;
        const float keep = 1.0f - SWING_DRAG * delta_seconds;
        body->vx *= keep;
        body->vy *= keep;
    }

    if (distance >= body->rope_length - 0.5f)
    {
        const float outward = body->vx * radial_x + body->vy * radial_y;
        if (outward > 0.0f)
        {
            body->vx -= outward * radial_x;
            body->vy -= outward * radial_y;
        }
    }
    if (body->vy > MAX_FALL_SPEED)
    {
        body->vy = MAX_FALL_SPEED;
    }

    integrate(level, body, delta_seconds, events);

    /* Pull back onto the circle with collided moves. */
    dx = body->x - anchor.x;
    dy = body->y - anchor.y;
    distance = sqrtf(dx * dx + dy * dy);
    if (distance > body->rope_length && distance > 0.001f)
    {
        const float excess = distance - body->rope_length;
        move_horizontal(level, body, -dx / distance * excess);
        move_vertical(level, body, -dy / distance * excess, false);
    }
}

/* ========================================================================== */
/* Public API                                                                 */
/* ========================================================================== */

void movement_reset(entity_t *const body, const float x, const float y)
{
    body->x = x;
    body->y = y;
    body->vx = 0.0f;
    body->vy = 0.0f;
    body->half_width = PLAYER_HALF_WIDTH;
    body->half_height = PLAYER_HALF_HEIGHT;
    body->on_ground = false;
    body->on_one_way = false;
    body->wall_side = 0;
    body->wall_lock_side = 0;
    body->wall_grace_side = 0;
    body->jump_rising = false;
    body->coyote_timer = 0.0f;
    body->jump_buffer_timer = 0.0f;
    body->hook_buffer_timer = 0.0f;
    body->wall_lock_timer = 0.0f;
    body->wall_grace_timer = 0.0f;
    body->drop_timer = 0.0f;
    body->hook_anchor = -1;
    body->rope_length = 0.0f;
    body->jump_held_last = false;
    body->hook_held_last = false;
}

int movement_find_anchor(const level_state_t *const level, const Vector2 from)
{
    int best = -1;
    float best_score = 1.0e9f;
    for (int index = 0; index < level->anchor_count; ++index)
    {
        const Vector2 anchor = level->anchors[index];
        const float dx = anchor.x - from.x;
        const float dy = anchor.y - from.y;
        const float distance = sqrtf(dx * dx + dy * dy);
        if (distance > HOOK_RANGE)
        {
            continue;
        }
        const float score = distance + (anchor.y > from.y ? HOOK_BELOW_PENALTY : 0.0f);
        if (score < best_score && level_line_of_sight(level, from, anchor))
        {
            best = index;
            best_score = score;
        }
    }
    return best;
}

void movement_step(const level_state_t *const level, entity_t *const body,
                   const move_input_t *const input, const float delta_seconds,
                   move_events_t *const events)
{
    memset(events, 0, sizeof(*events));

    body->coyote_timer = fmaxf(0.0f, body->coyote_timer - delta_seconds);
    body->jump_buffer_timer = fmaxf(0.0f, body->jump_buffer_timer - delta_seconds);
    body->hook_buffer_timer = fmaxf(0.0f, body->hook_buffer_timer - delta_seconds);
    body->wall_lock_timer = fmaxf(0.0f, body->wall_lock_timer - delta_seconds);
    body->wall_grace_timer = fmaxf(0.0f, body->wall_grace_timer - delta_seconds);
    body->drop_timer = fmaxf(0.0f, body->drop_timer - delta_seconds);
    if (input->jump_pressed)
    {
        body->jump_buffer_timer = JUMP_BUFFER_SECONDS;
    }
    if (input->hook_pressed)
    {
        body->hook_buffer_timer = HOOK_BUFFER_SECONDS;
    }

    float move_x = clampf(input->move_x, -1.0f, 1.0f);
    if (body->wall_lock_timer > 0.0f && move_x * (float)body->wall_lock_side > 0.0f)
    {
        move_x = 0.0f;
    }
    if (move_x > 0.2f)
    {
        body->facing = 1;
    }
    else if (move_x < -0.2f)
    {
        body->facing = -1;
    }

    /* Rope: release, or grab the best ring while a press is buffered. */
    if (body->hook_anchor >= 0 && !input->hook_held)
    {
        body->hook_anchor = -1;
        events->unhooked = true;
    }
    if (body->hook_anchor < 0 && input->hook_held && body->hook_buffer_timer > 0.0f)
    {
        const Vector2 from = { body->x, body->y };
        const int anchor = movement_find_anchor(level, from);
        if (anchor >= 0)
        {
            const float dx = body->x - level->anchors[anchor].x;
            const float dy = body->y - level->anchors[anchor].y;
            body->hook_anchor = anchor;
            body->rope_length = clampf(sqrtf(dx * dx + dy * dy), ROPE_MIN_LENGTH,
                                       ROPE_MAX_LENGTH);
            body->hook_buffer_timer = 0.0f;
            body->jump_rising = false;
            events->hooked = true;
        }
        else if (input->hook_pressed)
        {
            events->hook_missed = true;
        }
    }

    if (body->hook_anchor >= 0)
    {
        swing_step(level, body, input, move_x, delta_seconds, events);
    }
    else
    {
        free_step(level, body, input, move_x, delta_seconds, events);
    }

    body->vx = clampf(body->vx, -MAX_BODY_SPEED, MAX_BODY_SPEED);
    body->vy = clampf(body->vy, -MAX_BODY_SPEED, MAX_BODY_SPEED);
    events->touched_spikes = level_rect_hits_spikes(level, body_rect(body));
}

bool movement_walk_body(const level_state_t *const level, entity_t *const body,
                        const float delta_seconds)
{
    if (!body->on_ground)
    {
        body->vy = fminf(body->vy + GRAVITY_FALL * delta_seconds, MAX_FALL_SPEED);
    }
    const bool hit_wall = move_horizontal(level, body, body->vx * delta_seconds);
    if (hit_wall)
    {
        body->vx = 0.0f;
    }
    if (move_vertical(level, body, body->vy * delta_seconds, true) == VERTICAL_HIT_CEILING)
    {
        body->vy = 0.0f;
    }
    bool beams_only = false;
    body->on_ground = body->vy >= 0.0f && probe_ground(level, body, true, &beams_only);
    if (body->on_ground)
    {
        body->vy = 0.0f;
    }
    return hit_wall;
}
