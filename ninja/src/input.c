/*
 * input.c
 * ----------------------------------------------------------------------------
 * This game's bindings for petelib's input mapper (see input.h).
 * ----------------------------------------------------------------------------
 */

#include "input.h"

#include "game.h"

#define STICK_DEADZONE 0.30f
#define STICK_MENU_THRESHOLD 0.60f
#define TRIGGER_THRESHOLD 0.50f /* a firm pull on the right trigger */

/* Fails to compile if the game outgrows petelib's button limit. */
typedef char input_button_count_fits[(INPUT_BUTTON_COUNT <= PL_INPUT_MAX_BUTTONS) ? 1 : -1];

static const pl_input_binding_t bindings[INPUT_BUTTON_COUNT] =
{
    [INPUT_BUTTON_JUMP] =
    {
        .keys =
        {
            KEY_SPACE, KEY_Z, KEY_K
        }
        ,
                            .pad_buttons =
                            {
                                GAMEPAD_BUTTON_RIGHT_FACE_DOWN
                            }
                            }
                            ,
    [INPUT_BUTTON_HOOK] =
    {
        .keys =
        {
            KEY_X, KEY_J, KEY_LEFT_SHIFT
        }
        ,
                            .pad_buttons =
                            {
                                GAMEPAD_BUTTON_RIGHT_FACE_LEFT,
                                             GAMEPAD_BUTTON_RIGHT_TRIGGER_1
                                             }
                                             ,
                            .pad_axis = GAMEPAD_AXIS_RIGHT_TRIGGER,
                            .pad_axis_threshold = TRIGGER_THRESHOLD
                            }
                            ,
    [INPUT_BUTTON_RESTART] =
    {
        .keys =
        {
            KEY_R
        }
        ,
                               .pad_buttons =
                               {
                                   GAMEPAD_BUTTON_RIGHT_FACE_UP,
                                                GAMEPAD_BUTTON_MIDDLE_LEFT
                                                }
                                                }
                                                ,
    [INPUT_BUTTON_PAUSE] =
    {
        .keys =
        {
            KEY_ESCAPE, KEY_P
        }
        ,
                             .pad_buttons =
                             {
                                 GAMEPAD_BUTTON_MIDDLE_RIGHT
                             }
                             }
                             ,
    [INPUT_BUTTON_CONFIRM] =
    {
        .keys =
        {
            KEY_ENTER, KEY_SPACE, KEY_Z, KEY_K
        }
        ,
                               .pad_buttons =
                               {
                                   GAMEPAD_BUTTON_RIGHT_FACE_DOWN,
                                                GAMEPAD_BUTTON_MIDDLE_RIGHT
                                                }
                                                }
                                                ,
    [INPUT_BUTTON_BACK] =
    {
        .keys =
        {
            KEY_ESCAPE, KEY_BACKSPACE
        }
        ,
                            .pad_buttons =
                            {
                                GAMEPAD_BUTTON_RIGHT_FACE_RIGHT
                            }
                            }
                            ,
    [INPUT_BUTTON_LEFT] =
    {
        .keys =
        {
            KEY_LEFT, KEY_A
        }
        ,
                            .pad_buttons =
                            {
                                GAMEPAD_BUTTON_LEFT_FACE_LEFT
                            }
                            }
                            ,
    [INPUT_BUTTON_RIGHT] =
    {
        .keys =
        {
            KEY_RIGHT, KEY_D
        }
        ,
                             .pad_buttons =
                             {
                                 GAMEPAD_BUTTON_LEFT_FACE_RIGHT
                             }
                             }
                             ,
    [INPUT_BUTTON_UP] =
    {
        .keys =
        {
            KEY_UP, KEY_W
        }
        ,
                          .pad_buttons =
                          {
                              GAMEPAD_BUTTON_LEFT_FACE_UP
                          }
                          }
                          ,
    [INPUT_BUTTON_DOWN] =
    {
        .keys =
        {
            KEY_DOWN, KEY_S
        }
        ,
                            .pad_buttons =
                            {
                                GAMEPAD_BUTTON_LEFT_FACE_DOWN
                            }
                            }
                            ,
}
;

static const pl_input_config_t config =
{
    .bindings = bindings,
    .button_count = INPUT_BUTTON_COUNT,
    .left = INPUT_BUTTON_LEFT,
    .right = INPUT_BUTTON_RIGHT,
    .up = INPUT_BUTTON_UP,
    .down = INPUT_BUTTON_DOWN,
    .stick_deadzone = STICK_DEADZONE,
    .stick_menu_threshold = STICK_MENU_THRESHOLD,
}
;

void input_poll(game_t *const game)
{
    pl_input_poll(&game->input, &config);
}

void input_end_step(game_t *const game)
{
    pl_input_end_step(&game->input);
}

bool input_pressed(const game_t *const game, const input_button_t button)
{
    return pl_input_pressed(&game->input, (int)button);
}

bool input_held(const game_t *const game, const input_button_t button)
{
    return pl_input_held(&game->input, (int)button);
}

void input_flush(game_t *const game)
{
    pl_input_end_step(&game->input);
}
