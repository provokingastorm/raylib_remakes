#ifndef SURFER_AI_H
#define SURFER_AI_H

#include <stdbool.h>
#include <stdint.h>
#include "raylib.h"

typedef enum surf_mode_e
{
    SURF_MODE_PATROL,
    SURF_MODE_CHASE,
    SURF_MODE_AVOID
} surf_mode_t;
typedef enum surf_phase_e
{
    SURF_PHASE_STAND,
    SURF_PHASE_RIDE,
    SURF_PHASE_APPROACH,
    SURF_PHASE_LAUNCH,
    SURF_PHASE_AIR,
    SURF_PHASE_LAND
} surf_phase_t;
typedef enum surf_region_e
{
    SURF_REGION_OTHER,
    SURF_REGION_FACE,
    SURF_REGION_POCKET,
    SURF_REGION_LIP,
    SURF_REGION_LIP2,
    SURF_REGION_CHIN
} surf_region_t;
typedef enum surf_pose_e
{
    SURF_POSE_PRONE,
    SURF_POSE_RIDING,
    SURF_POSE_WIPEOUT,
    SURF_POSE_FLYBY
} surf_pose_t;
typedef enum surf_button_e
{
    SURF_BUTTON_POP_UP,
    SURF_BUTTON_JUMP,
    SURF_BUTTON_GRAB,
    SURF_BUTTON_ACTION,
    SURF_BUTTON_L1,
    SURF_BUTTON_L2,
    SURF_BUTTON_R1,
    SURF_BUTTON_R2,
    SURF_BUTTON_COUNT
} surf_button_t;
typedef enum surf_direction_e
{
    SURF_DIRECTION_NONE,
    SURF_DIRECTION_LEFT,
    SURF_DIRECTION_RIGHT,
    SURF_DIRECTION_UP,
    SURF_DIRECTION_DOWN,
    SURF_DIRECTION_UP_LEFT,
    SURF_DIRECTION_UP_RIGHT,
    SURF_DIRECTION_DOWN_LEFT,
    SURF_DIRECTION_DOWN_RIGHT
} surf_direction_t;

typedef struct surf_input_s
{
    float steer, pitch; /* Left and up are negative. */
    bool buttons[SURF_BUTTON_COUNT];
} surf_input_t;

typedef struct surf_aerial_s
{
    surf_direction_t first;
    surf_button_t second, third;
    bool three_inputs;
} surf_aerial_t;

typedef struct surf_board_s
{
    Vector3 position, velocity, momentum;
    Vector3 forward, right, takeoff;
    float radius;
    surf_pose_t pose;
    surf_region_t region;
    bool airborne;
} surf_board_t;

typedef struct surf_wave_s
{
    Vector3 face_start, face_stop, tube_start, tube_stop;
    bool reverse_break;
} surf_wave_t;

typedef struct surf_contact_s
{
    bool wipeout;
    Vector3 board_momentum, other_impulse;
} surf_contact_t;

typedef struct surfer_ai_s
{
    surf_mode_t mode;
    surf_phase_t phase;
    surf_input_t pad, previous;
    const surf_aerial_t *aerials;
    uint32_t aerial_count, aerial;
    uint32_t random_words[624];
    unsigned random_index;
    bool far_end, reached_pocket, has_heading_history;
    Vector3 target, landing_direction;
    float distance, closing_speed, acceleration, collision_cooldown;
    float turn_sign, launch_height, last_height;
    int sequence_step;
} surfer_ai_t;

surf_board_t surf_board_default(void);
/* The catalog is borrowed for the controller's lifetime. NULL, 0 disables tricks. */
void surfer_ai_init(surfer_ai_t *ai, uint32_t seed, const surf_aerial_t *aerials, uint32_t count);
/* Poll once per simulation step. Positions are in metres. Pass NULL for a solo rider. */
surf_contact_t surfer_ai_poll(surfer_ai_t *ai, float dt, const surf_board_t *board,
                              const surf_wave_t *wave, const surf_board_t *other);
#endif
