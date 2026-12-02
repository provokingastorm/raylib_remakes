#include "surfer_ai.h"
#include "raymath.h"
#include <math.h>

static float angle(Vector3 a, Vector3 b)
{
    return Vector3Angle(a, b) * RAD2DEG;
}
static float turn_side(Vector3 desired, const surf_board_t *board)
{
    return Vector3DotProduct(Vector3Subtract(desired, board->forward), board->right) > 0 ? 1.f
                                                                                         : -1.f;
}
static bool lip(surf_region_t region)
{
    return region == SURF_REGION_LIP || region == SURF_REGION_LIP2 || region == SURF_REGION_CHIN;
}
static Vector3 flat(Vector3 direction)
{
    direction.y = 0;
    return Vector3Normalize(direction);
}
static Vector2 stick(surf_direction_t direction)
{
    switch (direction)
    {
    case SURF_DIRECTION_LEFT:
        return (Vector2)
        {
            -1, 0
        }
        ;
    case SURF_DIRECTION_RIGHT:
        return (Vector2)
        {
            1, 0
        }
        ;
    case SURF_DIRECTION_UP:
        return (Vector2)
        {
            0, -1
        }
        ;
    case SURF_DIRECTION_DOWN:
        return (Vector2)
        {
            0, 1
        }
        ;
    case SURF_DIRECTION_UP_LEFT:
        return (Vector2)
        {
            -1, -1
        }
        ;
    case SURF_DIRECTION_UP_RIGHT:
        return (Vector2)
        {
            1, -1
        }
        ;
    case SURF_DIRECTION_DOWN_LEFT:
        return (Vector2)
        {
            -1, 1
        }
        ;
    case SURF_DIRECTION_DOWN_RIGHT:
        return (Vector2)
        {
            1, 1
        }
        ;
    default:
        return (Vector2)
        {
            0
        }
        ;
    }
}

/* Each rider owns its MT19937 stream so resetting one rider cannot change another. */
static uint32_t next_word(surfer_ai_t *ai)
{
    if (ai->random_index == 624)
    {
        for (unsigned i = 0; i < 624; ++i)
        {
            uint32_t pair = (ai->random_words[i] & 0x80000000u) |
                            (ai->random_words[(i + 1) % 624] & 0x7fffffffu);
            ai->random_words[i] =
                ai->random_words[(i + 397) % 624] ^ (pair >> 1) ^ ((pair & 1u) ? 0x9908b0dfu : 0u);
        }
        ai->random_index = 0;
    }
    uint32_t word = ai->random_words[ai->random_index++];
    word ^= word >> 11;
    word ^= (word << 7) & 0x9d2c5680u;
    word ^= (word << 15) & 0xefc60000u;
    return word ^ (word >> 18);
}

static double random_fraction(surfer_ai_t *ai)
{
    /* Compose the same 53-bit fraction as the previous Windows controller. */
    uint32_t low = next_word(ai) >> 11;
    uint64_t high = next_word(ai);
    return (double)((high << 21) | low) / 9007199254740992.0;
}

static uint32_t choose_aerial(surfer_ai_t *ai)
{
    uint32_t count = ai->aerial_count;
    uint32_t threshold = (0u - count) % count;
    uint64_t product;
    do
    {
        product = (uint64_t)next_word(ai) * count;
    }
    while ((uint32_t)product < threshold);
    return (uint32_t)(product >> 32);
}

surf_board_t surf_board_default(void)
{
    return (surf_board_t)
    {
        .forward =
        {
            0, 0, 1
        }
        ,
                           .right =
                           {
                               1, 0, 0
                           }
                           ,
                           .takeoff =
                           {
                               0, 0, 1
                           }
                           ,
                           .radius = 0.8f,
                           .pose = SURF_POSE_PRONE,
                           .region = SURF_REGION_FACE
                           }
                           ;
}

void surfer_ai_init(surfer_ai_t *ai, uint32_t seed, const surf_aerial_t *aerials, uint32_t count)
{
    *ai = (surfer_ai_t)
    {
        .mode = SURF_MODE_PATROL,
                         .phase = SURF_PHASE_STAND,
                         .aerials = aerials,
                         .aerial_count = aerials ? count : 0,
                         .random_index = 624
                         }
                         ;
    ai->random_words[0] = seed;
    for (unsigned i = 1; i < 624; ++i)
    {
        uint32_t last = ai->random_words[i - 1];
        ai->random_words[i] = 1812433253u * (last ^ (last >> 30)) + i;
    }
}

static void reset_ride(surfer_ai_t *ai)
{
    ai->phase = SURF_PHASE_STAND;
    ai->reached_pocket = false;
    ai->has_heading_history = false;
    ai->far_end = false;
    ai->pad = (surf_input_t)
    {
        0
    }
    ;
}

static void stand(surfer_ai_t *ai, const surf_board_t *board, const surf_wave_t *wave)
{
    ai->pad = (surf_input_t)
    {
        0
    }
    ;
    if (board->pose == SURF_POSE_RIDING || ai->previous.buttons[SURF_BUTTON_POP_UP])
    {
        ai->phase = SURF_PHASE_RIDE;
        return;
    }
    const Vector3 paddle =
        Vector3Normalize((Vector3)
        {
            wave->reverse_break ? -0.3f : 0.3f, 0, -0.8f
        }
        );
    const float error = angle(paddle, board->forward);
    if (error > 10)
    {
        ai->pad.steer = turn_side(paddle, board) * fminf(error / 90, 1.f);
    }
    ai->reached_pocket |= board->region == SURF_REGION_FACE || board->region == SURF_REGION_POCKET;
    if (ai->reached_pocket)
    {
        ai->pad.buttons[SURF_BUTTON_POP_UP] = true;
        ai->pad.pitch = -1;
    }
}

static void steer_to(surfer_ai_t *ai, float dt, const surf_board_t *board, Vector3 tube,
                     float tube_distance)
{
    ai->pad = (surf_input_t)
    {
        0
    }
    ;
    Vector3 offset = Vector3Subtract(ai->target, board->position);
    const float distance = Vector3Length(offset);
    Vector3 heading = Vector3Normalize(offset);
    if (distance > 8)
    {
        heading.z -= 0.2f;
    }
    heading = Vector3Normalize(heading);
    const float speed = Vector3DotProduct(board->velocity, heading);
    const float acceleration = ai->has_heading_history ? speed - ai->closing_speed : 0;
    const float relative = ai->has_heading_history ? (ai->distance - distance) / dt : 0;
    const float old_accel = ai->acceleration;
    ai->distance = distance;
    ai->closing_speed = speed;
    ai->acceleration = acceleration;
    ai->has_heading_history = true;
    if (tube_distance < 15)
    {
        Vector3 away = Vector3Negate(tube);
        if (Vector3DotProduct(tube, board->forward) > 0)
        {
            ai->pad.steer = turn_side(away, board);
        }
        else
        {
            away.z -= 0.2f;
            away = Vector3Normalize(away);
            if (Vector3DotProduct(away, board->forward) < 0.8f)
            {
                ai->pad.steer = 0.5f * turn_side(away, board);
            }
            else
            {
                ai->pad.pitch = -1;
            }
        }
        return;
    }
    const float alignment = Vector3DotProduct(board->forward, heading);
    const float turn = turn_side(heading, board) * fminf(angle(board->forward, heading) / 90, 1.f);
    if (alignment < 0)
    {
        if (distance < 4)
        {
            ai->pad.pitch = 1;
        }
        else
        {
            ai->pad.steer = alignment < -0.1f ? turn_side(heading, board) : ai->previous.steer;
        }
    }
    else if (alignment < 0.8f)
    {
        ai->pad.steer = turn;
    }
    else
    {
        ai->pad.steer = turn;
        if (fabsf(ai->previous.steer) > 0.01f)
        {
            ai->pad.steer =
                acceleration > old_accel ? ai->previous.steer : -0.85f * ai->previous.steer;
        }
        if (speed < 0 || distance > 20)
        {
            ai->pad.pitch = -1;
        }
        else if (distance < 10 && relative > 3)
        {
            ai->pad.pitch = 1;
        }
    }
    if (board->region == SURF_REGION_LIP && distance > 10)
    {
        ai->pad.steer = board->forward.x < 0 ? -1.f : 1.f;
    }
    ai->pad.steer = 0.75f * ai->pad.steer + 0.25f * ai->previous.steer;
}

static void ride(surfer_ai_t *ai, float dt, const surf_board_t *board, const surf_wave_t *wave,
                 const surf_board_t *other)
{
    const Vector3 near_end = wave->reverse_break ? wave->face_start : wave->face_stop;
    Vector3 far_end = wave->reverse_break ? wave->face_stop : wave->face_start;
    far_end.x -= 20;
    const surf_mode_t mode = other ? ai->mode : SURF_MODE_PATROL;
    switch (mode)
    {
    case SURF_MODE_CHASE:
        ai->target = other->position;
        break;
    case SURF_MODE_AVOID:
        ai->target = fabsf(other->position.x - far_end.x) > fabsf(other->position.x - near_end.x)
                         ? far_end
                         : near_end;
        break;
    case SURF_MODE_PATROL:
        ai->target = ai->far_end ? far_end : near_end;
        if (Vector3DistanceSqr(board->position, ai->target) < 25)
        {
            ai->far_end = !ai->far_end;
        }
        break;
    }
    const Vector3 tube = Vector3Subtract(wave->tube_start, wave->tube_stop);
    const float tube_distance = wave->reverse_break ? wave->tube_start.x - board->position.x
                                                    : board->position.x - wave->tube_stop.x;
    steer_to(ai, dt, board, Vector3Normalize(wave->reverse_break ? Vector3Negate(tube) : tube),
             tube_distance);

    if (ai->aerial_count == 0)
    {
        return;
    }
    // The original rolls per poll. Scale its 60 Hz odds to the elapsed time.
    const float chance = mode == SURF_MODE_CHASE ? 0.01f : 0.05f;
    const bool random_trick =
        tube_distance > 40 && random_fraction(ai) < 1.0 - pow(1.0 - chance, dt * 60.0);
    const bool oncoming = mode == SURF_MODE_PATROL && other &&
                          Vector3DotProduct(other->forward, board->forward) < -0.5f &&
                          Vector3Distance(board->position, other->position) <
                              10 * Vector3Length(Vector3Add(board->momentum, other->momentum));
    if (random_trick || oncoming)
    {
        ai->aerial = choose_aerial(ai);
        ai->phase = SURF_PHASE_APPROACH;
    }
}

static void trick(surfer_ai_t *ai, const surf_board_t *board)
{
    ai->pad = (surf_input_t)
    {
        0
    }
    ;
    const surf_aerial_t aerial = ai->aerials[ai->aerial];
    if (ai->phase == SURF_PHASE_APPROACH)
    {
        ai->pad.buttons[SURF_BUTTON_JUMP] = true;
        if (board->forward.z <= 0.7f)
        {
            ai->pad.steer = board->forward.x < 0 ? 1.f : -1.f;
        }
        else if (lip(board->region))
        {
            ai->phase = SURF_PHASE_LAUNCH;
        }
        return;
    }
    if (ai->phase == SURF_PHASE_LAUNCH)
    {
        ai->launch_height = ai->last_height = board->position.y;
        ai->sequence_step = 0;
        ai->turn_sign = 0;
        ai->phase = SURF_PHASE_AIR;
        return; // Release the jump button.
    }
    if (!board->airborne)
    {
        ai->phase = SURF_PHASE_RIDE;
        ai->has_heading_history = false;
        return;
    }
    const Vector2 first = stick(aerial.first);
    if (ai->sequence_step == 0)
    {
        ai->landing_direction = flat((Vector3)
        {
            board->takeoff.x, 0, -board->takeoff.z
        }
        );
        ai->turn_sign = !aerial.three_inputs && first.x != 0
                            ? first.x
                            : turn_side(ai->landing_direction, board);
    }
    const float error = angle(flat(board->forward), ai->landing_direction);
    ai->pad.pitch = -1;
    ai->pad.buttons[SURF_BUTTON_GRAB] = true;
    if (ai->phase == SURF_PHASE_AIR && aerial.three_inputs && ai->sequence_step < 3)
    {
        if (ai->sequence_step == 0)
        {
            ai->pad.steer = first.x;
            ai->pad.pitch = first.y;
        }
        if (ai->sequence_step == 1)
        {
            ai->pad.buttons[aerial.second] = true;
        }
        if (ai->sequence_step == 2)
        {
            ai->pad.buttons[aerial.third] = true;
        }
    }
    else
    {
        if (ai->phase == SURF_PHASE_AIR && !aerial.three_inputs)
        {
            ai->pad.buttons[aerial.second] = true;
            if (first.y != 0)
            {
                ai->pad.pitch = first.y;
            }
        }
        if (error > 10)
        {
            ai->pad.steer = ai->turn_sign * fminf(error / 90, 1.f);
        }
        else
        {
            ai->phase = SURF_PHASE_LAND;
        }
        if (ai->phase == SURF_PHASE_LAND && board->position.y < ai->last_height &&
            board->position.y < ai->launch_height + 2)
        {
            ai->pad.buttons[SURF_BUTTON_GRAB] = false;
        }
    }
    ++ai->sequence_step;
    ai->last_height = board->position.y;
}

surf_contact_t surfer_ai_poll(surfer_ai_t *ai, float dt, const surf_board_t *board,
                              const surf_wave_t *wave, const surf_board_t *other)
{
    ai->previous = ai->pad;
    if (!(dt > 0))
    {
        return (surf_contact_t)
        {
            0
        }
        ;
    }
    ai->collision_cooldown = fmaxf(0.f, ai->collision_cooldown - dt);
    if (board->pose == SURF_POSE_FLYBY || board->pose == SURF_POSE_WIPEOUT)
    {
        reset_ride(ai);
        return (surf_contact_t)
        {
            0
        }
        ;
    }
    if (other && ai->collision_cooldown <= 0 && other->pose != SURF_POSE_FLYBY &&
        CheckCollisionSpheres(board->position, board->radius, other->position, other->radius))
    {
        const Vector3 axis = Vector3Normalize(Vector3Subtract(board->position, other->position));
        const float impact =
            Vector3DotProduct(Vector3Subtract(other->momentum, board->momentum), axis);
        ai->collision_cooldown = 0.1f;
        reset_ride(ai);
        return (surf_contact_t)
        {
            true, Vector3Negate(board->momentum),
                                 Vector3Scale(axis, 0.01f * impact)
                                 }
                                 ;
    }
    if (board->pose == SURF_POSE_PRONE && ai->phase != SURF_PHASE_STAND)
    {
        reset_ride(ai);
    }
    if (ai->phase == SURF_PHASE_STAND)
    {
        stand(ai, board, wave);
    }
    else if (ai->phase == SURF_PHASE_RIDE)
    {
        ride(ai, dt, board, wave, other);
    }
    else
    {
        trick(ai, board);
    }
    return (surf_contact_t)
    {
        0
    }
    ;
}
