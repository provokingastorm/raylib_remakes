/*
 * input.h
 * ----------------------------------------------------------------------------
 * Input system.  Turns raw keyboard / gamepad state into per device
 * "virtual pads" so the rest of the game never asks raylib about keys.
 *
 * Devices
 *   INPUT_DEVICE_KEYBOARD_A   WASD move, J attack, K / Space jump,
 *                             L special, Left Shift dodge, Enter start
 *   INPUT_DEVICE_KEYBOARD_B   Arrows move, Numpad 1 attack, Numpad 2 jump,
 *                             Numpad 3 special, Numpad 0 dodge,
 *                             Numpad Enter start
 *   INPUT_DEVICE_GAMEPAD_0-3  Stick / D-pad move, X attack, A jump,
 *                             Y special, B dodge, Start
 *
 * Any device can join on the character select screen, so up to four
 * people can play with two keyboard halves and gamepads mixed freely.
 *
 * Fixed timestep friendly
 *   input_poll() runs once per rendered frame and *latches* button presses.
 *   The simulation may step 0..N times per frame; input_end_step() clears the
 *   latches only after a step has seen them, so no press is ever lost or
 *   counted twice.
 * ----------------------------------------------------------------------------
 */

#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>

#include "entity.h"

typedef enum input_device_e
{
    INPUT_DEVICE_NONE = -1,
    INPUT_DEVICE_KEYBOARD_A = 0,
    INPUT_DEVICE_KEYBOARD_B,
    INPUT_DEVICE_GAMEPAD_0,
    INPUT_DEVICE_GAMEPAD_1,
    INPUT_DEVICE_GAMEPAD_2,
    INPUT_DEVICE_GAMEPAD_3,
    INPUT_DEVICE_COUNT
} input_device_t;

typedef enum input_button_e
{
    INPUT_BUTTON_ATTACK = 0,
    INPUT_BUTTON_JUMP,
    INPUT_BUTTON_SPECIAL,
    INPUT_BUTTON_DODGE,
    INPUT_BUTTON_START,
    INPUT_BUTTON_LEFT,      /* digital directions, used by menus            */
    INPUT_BUTTON_RIGHT,
    INPUT_BUTTON_UP,
    INPUT_BUTTON_DOWN,
    INPUT_BUTTON_COUNT
} input_button_t;

/* The virtual pad of one device. */
typedef struct input_pad_s
{
    bool    connected;
    Vector2 move;                         /* -1 .. 1 on both axes            */
    bool    held[INPUT_BUTTON_COUNT];
    bool    pressed[INPUT_BUTTON_COUNT];  /* latched until input_end_step    */
    bool    run;                          /* double tapped and still held    */
    int     last_tap_direction;           /* -1 / +1 of the last x tap       */
    double  last_tap_time;
} input_pad_t;

typedef struct input_state_s
{
    input_pad_t pads[INPUT_DEVICE_COUNT];
} input_state_t;

/* Reads every device.  Call once per rendered frame. */
void input_poll(game_t *game);

/* Clears latched presses.  Call after each simulation step. */
void input_end_step(game_t *game);

bool input_pressed(const game_t *game, input_device_t device,
                   input_button_t button);
bool input_held(const game_t *game, input_device_t device,
                input_button_t button);

/* Returns the first device that pressed `button` this step, or
 * INPUT_DEVICE_NONE. */
input_device_t input_any_pressed(const game_t *game, input_button_t button);

/* Short human readable device name for menus ("KEYS A", "PAD 2"). */
const char *input_device_name(input_device_t device);

#endif /* INPUT_H */
