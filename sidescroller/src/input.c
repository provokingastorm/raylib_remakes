/*
 * input.c
 * ----------------------------------------------------------------------------
 * Keyboard and gamepad polling into virtual pads (see input.h).
 * ----------------------------------------------------------------------------
 */

#include "input.h"

#include <math.h>

#include "game.h"

#define STICK_DEADZONE 0.30f
#define STICK_MENU_THRESHOLD 0.60f

/* Keys for one keyboard half.  Two keys per action so laptop users and
 * numpad users both have something comfortable. */
typedef struct keyboard_layout_s
{
    int left[2];
    int right[2];
    int up[2];
    int down[2];
    int attack[2];
    int jump[2];
    int special[2];
    int dodge[2];
    int start[2];
}
keyboard_layout_t;

static const keyboard_layout_t keyboard_layouts[2] =
{
    /* KEYBOARD_A: WASD side of the keyboard. */
    {
        {
            KEY_A, KEY_A
        }
        ,
        {
            KEY_D, KEY_D
        }
        ,
        {
            KEY_W, KEY_W
        }
        ,
        {
            KEY_S, KEY_S
        }
        ,
        {
            KEY_J, KEY_Z
        }
        ,
        {
            KEY_K, KEY_SPACE
        }
        ,
        {
            KEY_L, KEY_C
        }
        ,
        {
            KEY_LEFT_SHIFT, KEY_V
        }
        ,
        {
            KEY_ENTER, KEY_ENTER
        }
        ,
    }
    ,
    /* KEYBOARD_B: arrows + numpad. */
    {
        {
            KEY_LEFT, KEY_LEFT
        }
        ,
        {
            KEY_RIGHT, KEY_RIGHT
        }
        ,
        {
            KEY_UP, KEY_UP
        }
        ,
        {
            KEY_DOWN, KEY_DOWN
        }
        ,
        {
            KEY_KP_1, KEY_COMMA
        }
        ,
        {
            KEY_KP_2, KEY_PERIOD
        }
        ,
        {
            KEY_KP_3, KEY_SLASH
        }
        ,
        {
            KEY_KP_0, KEY_RIGHT_SHIFT
        }
        ,
        {
            KEY_KP_ENTER, KEY_RIGHT_CONTROL
        }
        ,
    }
    ,
}
;

static bool any_key_down(const int keys[2])
{
    return IsKeyDown(keys[0]) || IsKeyDown(keys[1]);
}

/* Fills `held` and `move` for a keyboard half. */
static void read_keyboard(const keyboard_layout_t *const layout, bool held[INPUT_BUTTON_COUNT],
                          Vector2 *const move)
{
    held[INPUT_BUTTON_LEFT] = any_key_down(layout->left);
    held[INPUT_BUTTON_RIGHT] = any_key_down(layout->right);
    held[INPUT_BUTTON_UP] = any_key_down(layout->up);
    held[INPUT_BUTTON_DOWN] = any_key_down(layout->down);
    held[INPUT_BUTTON_ATTACK] = any_key_down(layout->attack);
    held[INPUT_BUTTON_JUMP] = any_key_down(layout->jump);
    held[INPUT_BUTTON_SPECIAL] = any_key_down(layout->special);
    held[INPUT_BUTTON_DODGE] = any_key_down(layout->dodge);
    held[INPUT_BUTTON_START] = any_key_down(layout->start);

    move->x = (held[INPUT_BUTTON_RIGHT] ? 1.0f : 0.0f) - (held[INPUT_BUTTON_LEFT] ? 1.0f : 0.0f);
    move->y = (held[INPUT_BUTTON_DOWN] ? 1.0f : 0.0f) - (held[INPUT_BUTTON_UP] ? 1.0f : 0.0f);
}

/* Fills `held` and `move` for a gamepad.  The stick also drives the
 * digital directions so menus work with either. */
static void read_gamepad(const int gamepad, bool held[INPUT_BUTTON_COUNT], Vector2 *const move)
{
    float stick_x = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_X);
    float stick_y = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_Y);
    if (fabsf(stick_x) < STICK_DEADZONE)
    {
        stick_x = 0.0f;
    }
    if (fabsf(stick_y) < STICK_DEADZONE)
    {
        stick_y = 0.0f;
    }

    held[INPUT_BUTTON_LEFT] = IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_LEFT) ||
                              stick_x < -STICK_MENU_THRESHOLD;
    held[INPUT_BUTTON_RIGHT] = IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_RIGHT) ||
                               stick_x > STICK_MENU_THRESHOLD;
    held[INPUT_BUTTON_UP] = IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_UP) ||
                            stick_y < -STICK_MENU_THRESHOLD;
    held[INPUT_BUTTON_DOWN] = IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_DOWN) ||
                              stick_y > STICK_MENU_THRESHOLD;
    held[INPUT_BUTTON_ATTACK] = IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
    held[INPUT_BUTTON_JUMP] = IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    held[INPUT_BUTTON_SPECIAL] = IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_RIGHT_FACE_UP);
    held[INPUT_BUTTON_DODGE] = IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) ||
                               IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
    held[INPUT_BUTTON_START] = IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_MIDDLE_RIGHT);

    /* D-pad wins over the stick when both are used. */
    const float dpad_x =
        (IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_RIGHT) ? 1.0f : 0.0f) -
        (IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_LEFT) ? 1.0f : 0.0f);
    const float dpad_y =
        (IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_DOWN) ? 1.0f : 0.0f) -
        (IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_UP) ? 1.0f : 0.0f);
    move->x = (dpad_x != 0.0f) ? dpad_x : stick_x;
    move->y = (dpad_y != 0.0f) ? dpad_y : stick_y;
}

/* Double tap left or right to run; the run lasts while that direction is
 * held. */
static void update_run_detection(input_pad_t *const pad, const bool was_left, const bool was_right)
{
    const bool left_tapped = pad->held[INPUT_BUTTON_LEFT] && !was_left;
    const bool right_tapped = pad->held[INPUT_BUTTON_RIGHT] && !was_right;
    const double now = GetTime();

    if (left_tapped || right_tapped)
    {
        const int direction = right_tapped ? 1 : -1;
        if (direction == pad->last_tap_direction && now - pad->last_tap_time <= DOUBLE_TAP_SECONDS)
        {
            pad->run = true;
        }
        pad->last_tap_direction = direction;
        pad->last_tap_time = now;
    }

    const bool still_holding = (pad->last_tap_direction > 0 && pad->held[INPUT_BUTTON_RIGHT]) ||
                               (pad->last_tap_direction < 0 && pad->held[INPUT_BUTTON_LEFT]);
    if (!still_holding)
    {
        pad->run = false;
    }
}

void input_poll(game_t *const game)
{
    for (int device = 0; device < INPUT_DEVICE_COUNT; ++device)
    {
        input_pad_t *const pad = &game->input.pads[device];
        bool previous[INPUT_BUTTON_COUNT];
        for (int button = 0; button < INPUT_BUTTON_COUNT; ++button)
        {
            previous[button] = pad->held[button];
        }

        bool held[INPUT_BUTTON_COUNT] =
        {
            false
        }
        ;
        Vector2 move =
        {
            0.0f, 0.0f
        }
        ;
        if (device <= INPUT_DEVICE_KEYBOARD_B)
        {
            pad->connected = true;
            read_keyboard(&keyboard_layouts[device], held, &move);
        }
        else
        {
            const int gamepad = device - INPUT_DEVICE_GAMEPAD_0;
            pad->connected = IsGamepadAvailable(gamepad);
            if (pad->connected)
            {
                read_gamepad(gamepad, held, &move);
            }
        }

        for (int button = 0; button < INPUT_BUTTON_COUNT; ++button)
        {
            pad->held[button] = held[button];
            if (held[button] && !previous[button])
            {
                pad->pressed[button] = true; /* latched until end of step */
            }
        }
        pad->move = move;
        update_run_detection(pad, previous[INPUT_BUTTON_LEFT], previous[INPUT_BUTTON_RIGHT]);
    }
}

void input_end_step(game_t *const game)
{
    for (int device = 0; device < INPUT_DEVICE_COUNT; ++device)
    {
        for (int button = 0; button < INPUT_BUTTON_COUNT; ++button)
        {
            game->input.pads[device].pressed[button] = false;
        }
    }
}

bool input_pressed(const game_t *const game, const input_device_t device,
                   const input_button_t button)
{
    if (device < 0 || device >= INPUT_DEVICE_COUNT)
    {
        return false;
    }
    return game->input.pads[device].pressed[button];
}

bool input_held(const game_t *const game, const input_device_t device, const input_button_t button)
{
    if (device < 0 || device >= INPUT_DEVICE_COUNT)
    {
        return false;
    }
    return game->input.pads[device].held[button];
}

input_device_t input_any_pressed(const game_t *const game, const input_button_t button)
{
    for (int device = 0; device < INPUT_DEVICE_COUNT; ++device)
    {
        if (game->input.pads[device].pressed[button])
        {
            return (input_device_t)device;
        }
    }
    return INPUT_DEVICE_NONE;
}

const char *input_device_name(const input_device_t device)
{
    switch (device)
    {
    case INPUT_DEVICE_KEYBOARD_A:
        return "KEYS A";
    case INPUT_DEVICE_KEYBOARD_B:
        return "KEYS B";
    case INPUT_DEVICE_GAMEPAD_0:
        return "PAD 1";
    case INPUT_DEVICE_GAMEPAD_1:
        return "PAD 2";
    case INPUT_DEVICE_GAMEPAD_2:
        return "PAD 3";
    case INPUT_DEVICE_GAMEPAD_3:
        return "PAD 4";
    default:
        return "";
    }
}
