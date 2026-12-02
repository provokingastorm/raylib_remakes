/*
 * input.c
 * ----------------------------------------------------------------------------
 * Keyboard, mouse and gamepad polling into one virtual controller (see
 * input.h).
 * ----------------------------------------------------------------------------
 */

#include "input.h"

#include <math.h>
#include <string.h>

#include "game.h"

#define STICK_DEADZONE 0.22f
#define STICK_MENU_THRESHOLD 0.60f
#define TRIGGER_THRESHOLD 0.35f
#define MAX_KEYS_PER_BUTTON 3
#define MAX_GAMEPADS 4

/* Up to three keys and two gamepad buttons per virtual button; 0 / -1 mark
 * unused entries.  Mouse buttons are handled separately. */
typedef struct button_binding_s
{
    int keys[MAX_KEYS_PER_BUTTON];
    int pad_buttons[2];
}
button_binding_t;

static const button_binding_t bindings[INPUT_BUTTON_COUNT] =
{
    [INPUT_BUTTON_FIRE] =
    {
        {
            0, 0, 0
        }
        ,
        {
            -1, -1
        }
    }
    ,
    [INPUT_BUTTON_AIM] =
    {
        {
            0, 0, 0
        }
        ,
        {
            -1, -1
        }
    }
    ,
    [INPUT_BUTTON_SPRINT] =
    {
        {
            KEY_LEFT_SHIFT, KEY_RIGHT_SHIFT, 0
        }
        ,
                              {
                                  GAMEPAD_BUTTON_LEFT_THUMB, -1
                              }
                              }
                              ,
    [INPUT_BUTTON_JUMP] =
    {
        {
            KEY_SPACE, 0, 0
        }
        ,
        {
            GAMEPAD_BUTTON_RIGHT_FACE_DOWN, -1
        }
    }
    ,
    [INPUT_BUTTON_CROUCH] =
    {
        {
            KEY_C, KEY_LEFT_CONTROL, 0
        }
        ,
                              {
                                  GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, -1
                              }
                              }
                              ,
    [INPUT_BUTTON_RELOAD] =
    {
        {
            KEY_R, 0, 0
        }
        ,
        {
            GAMEPAD_BUTTON_RIGHT_FACE_LEFT, -1
        }
    }
    ,
    [INPUT_BUTTON_INTERACT] =
    {
        {
            KEY_E, KEY_F, 0
        }
        ,
        {
            GAMEPAD_BUTTON_RIGHT_FACE_UP, -1
        }
    }
    ,
    [INPUT_BUTTON_WEAPON_NEXT] =
    {
        {
            KEY_Q, 0, 0
        }
        ,
        {
            GAMEPAD_BUTTON_RIGHT_TRIGGER_1, -1
        }
    }
    ,
    [INPUT_BUTTON_WEAPON_PREV] =
    {
        {
            0, 0, 0
        }
        ,
        {
            GAMEPAD_BUTTON_LEFT_TRIGGER_1, -1
        }
    }
    ,
    [INPUT_BUTTON_HORN] =
    {
        {
            KEY_H, 0, 0
        }
        ,
        {
            GAMEPAD_BUTTON_RIGHT_THUMB, -1
        }
    }
    ,
    [INPUT_BUTTON_MAP] =
    {
        {
            KEY_M, KEY_TAB, 0
        }
        ,
        {
            GAMEPAD_BUTTON_MIDDLE_LEFT, -1
        }
    }
    ,
    [INPUT_BUTTON_PAUSE] =
    {
        {
            KEY_ESCAPE, KEY_P, 0
        }
        ,
        {
            GAMEPAD_BUTTON_MIDDLE_RIGHT, -1
        }
    }
    ,
    [INPUT_BUTTON_CONFIRM] =
    {
        {
            KEY_ENTER, KEY_SPACE, KEY_E
        }
        ,
                               {
                                   GAMEPAD_BUTTON_RIGHT_FACE_DOWN, -1
                               }
                               }
                               ,
    [INPUT_BUTTON_BACK] =
    {
        {
            KEY_ESCAPE, KEY_BACKSPACE, 0
        }
        ,
                            {
                                GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, -1
                            }
                            }
                            ,
    [INPUT_BUTTON_LEFT] =
    {
        {
            KEY_LEFT, KEY_A, 0
        }
        ,
        {
            GAMEPAD_BUTTON_LEFT_FACE_LEFT, -1
        }
    }
    ,
    [INPUT_BUTTON_RIGHT] =
    {
        {
            KEY_RIGHT, KEY_D, 0
        }
        ,
        {
            GAMEPAD_BUTTON_LEFT_FACE_RIGHT, -1
        }
    }
    ,
    [INPUT_BUTTON_UP] =
    {
        {
            KEY_UP, KEY_W, 0
        }
        ,
        {
            GAMEPAD_BUTTON_LEFT_FACE_UP, -1
        }
    }
    ,
    [INPUT_BUTTON_DOWN] =
    {
        {
            KEY_DOWN, KEY_S, 0
        }
        ,
        {
            GAMEPAD_BUTTON_LEFT_FACE_DOWN, -1
        }
    }
    ,
}
;

/* Triggers report -1 at rest and +1 fully pulled. */
static float trigger_value(const int gamepad, const int axis)
{
    const float raw = GetGamepadAxisMovement(gamepad, axis);
    const float value = (raw + 1.0f) * 0.5f;
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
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
    if (button == INPUT_BUTTON_FIRE && IsMouseButtonDown(MOUSE_BUTTON_LEFT))
    {
        return true;
    }
    if (button == INPUT_BUTTON_AIM && IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
    {
        return true;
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
        if (button == INPUT_BUTTON_FIRE &&
            trigger_value(gamepad, GAMEPAD_AXIS_RIGHT_TRIGGER) > TRIGGER_THRESHOLD)
        {
            *from_pad = true;
            return true;
        }
        if (button == INPUT_BUTTON_AIM &&
            trigger_value(gamepad, GAMEPAD_AXIS_LEFT_TRIGGER) > TRIGGER_THRESHOLD)
        {
            *from_pad = true;
            return true;
        }
    }
    return false;
}

static float deadzone(const float value)
{
    if (fabsf(value) < STICK_DEADZONE)
    {
        return 0.0f;
    }
    const float sign = value < 0.0f ? -1.0f : 1.0f;
    return sign * (fabsf(value) - STICK_DEADZONE) / (1.0f - STICK_DEADZONE);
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

    /* Weapon hotkeys and the wheel. */
    for (int slot = 0; slot < 5; ++slot)
    {
        if (IsKeyPressed(KEY_ONE + slot))
        {
            input->weapon_slot = slot + 1;
        }
    }
    const float wheel = GetMouseWheelMove();
    if (wheel > 0.1f)
    {
        input->pressed[INPUT_BUTTON_WEAPON_PREV] = true;
    }
    else if (wheel < -0.1f)
    {
        input->pressed[INPUT_BUTTON_WEAPON_NEXT] = true;
    }

    /* Movement: WASD, overridden by a deflected stick. */
    Vector2 move =
    {
        0.0f, 0.0f
    }
    ;
    move.x = (IsKeyDown(KEY_D) ? 1.0f : 0.0f) - (IsKeyDown(KEY_A) ? 1.0f : 0.0f);
    move.y = (IsKeyDown(KEY_W) ? 1.0f : 0.0f) - (IsKeyDown(KEY_S) ? 1.0f : 0.0f);
    float accelerate = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP) ? 1.0f : 0.0f;
    float brake = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN) ? 1.0f : 0.0f;
    if (IsKeyDown(KEY_LEFT))
    {
        move.x = -1.0f;
    }
    if (IsKeyDown(KEY_RIGHT))
    {
        move.x = 1.0f;
    }

    Vector2 look =
    {
        0.0f, 0.0f
    }
    ;
    if (input->mouse_captured)
    {
        const Vector2 delta = GetMouseDelta();
        look.x = -delta.x * CAMERA_MOUSE_SENSITIVITY;
        look.y = -delta.y * CAMERA_MOUSE_SENSITIVITY;
    }

    const float frame = GetFrameTime() > 0.1f ? 0.1f : GetFrameTime();
    for (int gamepad = 0; gamepad < MAX_GAMEPADS; ++gamepad)
    {
        if (!IsGamepadAvailable(gamepad))
        {
            continue;
        }
        const float lx = deadzone(GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_X));
        const float ly = deadzone(GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_Y));
        const float rx = deadzone(GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_RIGHT_X));
        const float ry = deadzone(GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_RIGHT_Y));
        if (lx != 0.0f || ly != 0.0f)
        {
            move.x = lx;
            move.y = -ly;
            from_pad = true;
        }
        if (rx != 0.0f || ry != 0.0f)
        {
            /* Squared response: fine aim near the center, fast turns out. */
            look.x -= rx * fabsf(rx) * CAMERA_PAD_SENSITIVITY * frame;
            look.y -= ry * fabsf(ry) * CAMERA_PAD_SENSITIVITY * 0.7f * frame;
            from_pad = true;
        }
        const float rt = trigger_value(gamepad, GAMEPAD_AXIS_RIGHT_TRIGGER);
        const float lt = trigger_value(gamepad, GAMEPAD_AXIS_LEFT_TRIGGER);
        if (rt > 0.05f)
        {
            accelerate = rt;
            from_pad = true;
        }
        if (lt > 0.05f)
        {
            brake = lt;
            from_pad = true;
        }

        /* Menus want stick flicks as digital presses too. */
        const float sx = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_X);
        const float sy = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_Y);
        if (sx < -STICK_MENU_THRESHOLD && input->move.x >= -STICK_MENU_THRESHOLD)
        {
            input->pressed[INPUT_BUTTON_LEFT] = true;
        }
        if (sx > STICK_MENU_THRESHOLD && input->move.x <= STICK_MENU_THRESHOLD)
        {
            input->pressed[INPUT_BUTTON_RIGHT] = true;
        }
        if (sy < -STICK_MENU_THRESHOLD && input->move.y <= STICK_MENU_THRESHOLD)
        {
            input->pressed[INPUT_BUTTON_UP] = true;
        }
        if (sy > STICK_MENU_THRESHOLD && input->move.y >= -STICK_MENU_THRESHOLD)
        {
            input->pressed[INPUT_BUTTON_DOWN] = true;
        }
    }

    /* Keep diagonal keyboard movement from being faster. */
    const float length = sqrtf(move.x * move.x + move.y * move.y);
    if (length > 1.0f)
    {
        move.x /= length;
        move.y /= length;
    }

    input->move = move;
    input->look.x += look.x;
    input->look.y += look.y;
    input->accelerate = accelerate;
    input->brake = brake;

    const float scale = (float)GetScreenHeight() / UI_HEIGHT;
    const Vector2 mouse = GetMousePosition();
    input->mouse_ui.x = mouse.x / scale;
    input->mouse_ui.y = mouse.y / scale;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        input->mouse_clicked = true;
    }

    if (from_pad)
    {
        input->using_gamepad = true;
    }
    else if (any_keyboard || length > 0.0f)
    {
        input->using_gamepad = false;
    }
}

void input_end_step(game_t *const game)
{
    memset(game->input.pressed, 0, sizeof(game->input.pressed));
    game->input.weapon_slot = 0;
    game->input.mouse_clicked = false;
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
    game->input.weapon_slot = 0;
    game->input.mouse_clicked = false;
    game->input.look.x = 0.0f;
    game->input.look.y = 0.0f;
}

void input_capture_mouse(game_t *const game, const bool capture)
{
    if (game->headless || game->scripted_input || game->input.mouse_captured == capture)
    {
        return;
    }
    game->input.mouse_captured = capture;
    if (capture)
    {
        DisableCursor();
    }
    else
    {
        EnableCursor();
    }
}
