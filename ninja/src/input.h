/*
 * input.h
 * ----------------------------------------------------------------------------
 * Input system.  Merges the keyboard and every connected gamepad into one
 * virtual pad, so the rest of the game never asks raylib about keys.
 *
 *   Action    Keyboard                         Gamepad
 *   move      arrows / WASD                    left stick / d-pad
 *   jump      Space, Z, K                      A (bottom face)
 *   rope      X, J, Left Shift                 X (left face), RB, RT
 *   restart   R                                Y (top face), Back
 *   pause     Escape, P                        Start
 *   confirm   Enter, Space, Z, K               A
 *   back      Escape, Backspace                B (right face)
 *
 * Fixed timestep friendly
 *   input_poll() runs once per rendered frame and *latches* presses.  The
 *   simulation may step 0..N times per frame; input_end_step() clears the
 *   latches only after a step has seen them, so no press is ever lost or
 *   counted twice.
 * ----------------------------------------------------------------------------
 */

#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>

#include "entity.h"

typedef enum input_button_e
{
    INPUT_BUTTON_JUMP = 0,
    INPUT_BUTTON_HOOK,
    INPUT_BUTTON_RESTART,
    INPUT_BUTTON_PAUSE,
    INPUT_BUTTON_CONFIRM,
    INPUT_BUTTON_BACK,
    INPUT_BUTTON_LEFT,      /* digital directions, used by menus            */
    INPUT_BUTTON_RIGHT,
    INPUT_BUTTON_UP,
    INPUT_BUTTON_DOWN,
    INPUT_BUTTON_COUNT
} input_button_t;

typedef struct input_state_s
{
    Vector2 move;                         /* -1 .. 1 on both axes            */
    bool    held[INPUT_BUTTON_COUNT];
    bool    pressed[INPUT_BUTTON_COUNT];  /* latched until input_end_step    */
    bool    using_gamepad;                /* last device touched (prompts)   */
} input_state_t;

/* Reads every device.  Call once per rendered frame. */
void input_poll(game_t *game);

/* Clears latched presses.  Call after each simulation step. */
void input_end_step(game_t *game);

bool input_pressed(const game_t *game, input_button_t button);
bool input_held(const game_t *game, input_button_t button);

/* Clears every latch and held state (screen changes, so a confirm press on
 * a menu does not also jump on the first frame of a stage). */
void input_flush(game_t *game);

#endif /* INPUT_H */
