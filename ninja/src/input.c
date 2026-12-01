/*
 * input.c
 * ----------------------------------------------------------------------------
 * Keyboard and gamepad polling into one virtual pad (see input.h).
 * ----------------------------------------------------------------------------
 */

#include "input.h"

#include <math.h>
#include <string.h>

#include "game.h"

#define STICK_DEADZONE        0.30f
#define STICK_MENU_THRESHOLD  0.60f
#define MAX_KEYS_PER_BUTTON   4
#define MAX_GAMEPADS          4

/* Up to four keys and two gamepad buttons per virtual button; 0 / -1 mark
 * unused entries. */
typedef struct button_binding_s
{
    int keys[MAX_KEYS_PER_BUTTON];
    int pad_buttons[2];
} button_binding_t;

static const button_binding_t bindings[INPUT_BUTTON_COUNT] = {
    [INPUT_BUTTON_JUMP] = { { KEY_SPACE, KEY_Z, KEY_K, 0 },
                            { GAMEPAD_BUTTON_RIGHT_FACE_DOWN, -1 } },
    [INPUT_BUTTON_HOOK] = { { KEY_X, KEY_J, KEY_LEFT_SHIFT, 0 },
                            { GAMEPAD_BUTTON_RIGHT_FACE_LEFT,
                              GAMEPAD_BUTTON_RIGHT_TRIGGER_1 } },
    [INPUT_BUTTON_RESTART] = { { KEY_R, 0, 0, 0 },
                               { GAMEPAD_BUTTON_RIGHT_FACE_UP,
                                 GAMEPAD_BUTTON_MIDDLE_LEFT } },
    [INPUT_BUTTON_PAUSE] = { { KEY_ESCAPE, KEY_P, 0, 0 },
                             { GAMEPAD_BUTTON_MIDDLE_RIGHT, -1 } },
    [INPUT_BUTTON_CONFIRM] = { { KEY_ENTER, KEY_SPACE, KEY_Z, KEY_K },
                               { GAMEPAD_BUTTON_RIGHT_FACE_DOWN,
                                 GAMEPAD_BUTTON_MIDDLE_RIGHT } },
    [INPUT_BUTTON_BACK] = { { KEY_ESCAPE, KEY_BACKSPACE, 0, 0 },
                            { GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, -1 } },
    [INPUT_BUTTON_LEFT] = { { KEY_LEFT, KEY_A, 0, 0 },
                            { GAMEPAD_BUTTON_LEFT_FACE_LEFT, -1 } },
    [INPUT_BUTTON_RIGHT] = { { KEY_RIGHT, KEY_D, 0, 0 },
                             { GAMEPAD_BUTTON_LEFT_FACE_RIGHT, -1 } },
    [INPUT_BUTTON_UP] = { { KEY_UP, KEY_W, 0, 0 },
                          { GAMEPAD_BUTTON_LEFT_FACE_UP, -1 } },
    [INPUT_BUTTON_DOWN] = { { KEY_DOWN, KEY_S, 0, 0 },
                            { GAMEPAD_BUTTON_LEFT_FACE_DOWN, -1 } },
};

/* The right trigger is an axis on most pads; treat a firm pull as a press. */
static bool trigger_down(const int gamepad)
{
    return GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_RIGHT_TRIGGER) > 0.5f;
}

static bool binding_down(const input_button_t button, bool *const from_pad)
{
    const button_binding_t *const binding = &bindings[button];
    for (int key = 0; key < MAX_KEYS_PER_BUTTON; ++key)
    {
        if (binding->keys[key] != 0 && IsKeyDown(binding->keys[key]))
        {
            return true;
        }
    }
    for (int gamepad = 0; gamepad < MAX_GAMEPADS; ++gamepad)
    {
        if (!IsGamepadAvailable(gamepad))
        {
            continue;
        }
        for (int slot = 0; slot < 2; ++slot)
        {
            const int pad_button = binding->pad_buttons[slot];
            if (pad_button >= 0 && IsGamepadButtonDown(gamepad, pad_button))
            {
                *from_pad = true;
                return true;
            }
        }
        if (button == INPUT_BUTTON_HOOK && trigger_down(gamepad))
        {
            *from_pad = true;
            return true;
        }
    }
    return false;
}

/* Strongest stick deflection across connected pads (with deadzone). */
static Vector2 read_stick(bool *const from_pad)
{
    Vector2 best = { 0.0f, 0.0f };
    for (int gamepad = 0; gamepad < MAX_GAMEPADS; ++gamepad)
    {
        if (!IsGamepadAvailable(gamepad))
        {
            continue;
        }
        const float x = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_X);
        const float y = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_Y);
        if (fabsf(x) > STICK_DEADZONE && fabsf(x) > fabsf(best.x))
        {
            best.x = x;
            *from_pad = true;
        }
        if (fabsf(y) > STICK_DEADZONE && fabsf(y) > fabsf(best.y))
        {
            best.y = y;
            *from_pad = true;
        }
    }
    return best;
}

void input_poll(game_t *const game)
{
    input_state_t *const input = &game->input;
    bool from_pad = false;
    bool any_keyboard = false;

    for (int button = 0; button < INPUT_BUTTON_COUNT; ++button)
    {
        bool pad = false;
        const bool down = binding_down((input_button_t)button, &pad);
        if (down && !input->held[button])
        {
            input->pressed[button] = true;
        }
        input->held[button] = down;
        from_pad = from_pad || pad;
        any_keyboard = any_keyboard || (down && !pad);
    }

    /* Movement: the digital directions, overridden by a deflected stick. */
    Vector2 move = { 0.0f, 0.0f };
    move.x = (input->held[INPUT_BUTTON_RIGHT] ? 1.0f : 0.0f) -
             (input->held[INPUT_BUTTON_LEFT] ? 1.0f : 0.0f);
    move.y = (input->held[INPUT_BUTTON_DOWN] ? 1.0f : 0.0f) -
             (input->held[INPUT_BUTTON_UP] ? 1.0f : 0.0f);
    const Vector2 stick = read_stick(&from_pad);
    if (stick.x != 0.0f)
    {
        move.x = stick.x;
    }
    if (stick.y != 0.0f)
    {
        move.y = stick.y;
    }

    /* Menus want stick flicks as digital presses too. */
    const bool stick_left = stick.x < -STICK_MENU_THRESHOLD;
    const bool stick_right = stick.x > STICK_MENU_THRESHOLD;
    const bool stick_up = stick.y < -STICK_MENU_THRESHOLD;
    const bool stick_down = stick.y > STICK_MENU_THRESHOLD;
    if (stick_left && input->move.x >= -STICK_MENU_THRESHOLD)
    {
        input->pressed[INPUT_BUTTON_LEFT] = true;
    }
    if (stick_right && input->move.x <= STICK_MENU_THRESHOLD)
    {
        input->pressed[INPUT_BUTTON_RIGHT] = true;
    }
    if (stick_up && input->move.y >= -STICK_MENU_THRESHOLD)
    {
        input->pressed[INPUT_BUTTON_UP] = true;
    }
    if (stick_down && input->move.y <= STICK_MENU_THRESHOLD)
    {
        input->pressed[INPUT_BUTTON_DOWN] = true;
    }

    input->move = move;
    if (from_pad)
    {
        input->using_gamepad = true;
    }
    else if (any_keyboard)
    {
        input->using_gamepad = false;
    }
}

void input_end_step(game_t *const game)
{
    memset(game->input.pressed, 0, sizeof(game->input.pressed));
}

bool input_pressed(const game_t *const game, const input_button_t button)
{
    return game->input.pressed[button];
}

bool input_held(const game_t *const game, const input_button_t button)
{
    return game->input.held[button];
}

void input_flush(game_t *const game)
{
    memset(game->input.pressed, 0, sizeof(game->input.pressed));
}
