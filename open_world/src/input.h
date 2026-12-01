/*
 * input.h
 * ----------------------------------------------------------------------------
 * Input system.  Merges the keyboard, the mouse and every connected gamepad
 * into one virtual controller, so the rest of the game never asks raylib
 * about keys.
 *
 *   Action          Keyboard / mouse         Gamepad
 *   move            W A S D                  left stick
 *   look            mouse                    right stick
 *   fire            left mouse               right trigger
 *   aim             right mouse              left trigger
 *   sprint          Left Shift               left stick click
 *   jump/handbrake  Space                    A
 *   crouch          C, Left Ctrl             B
 *   reload          R                        X
 *   enter / use     E, F                     Y
 *   weapons         1-5, wheel, Q            bumpers
 *   horn            H                        right stick click
 *   map             M, Tab                   Back
 *   pause           Escape, P                Start
 *   drive           W / S                    right / left trigger
 *
 * Fixed timestep friendly
 *   input_poll() runs once per rendered frame and *latches* presses.  The
 *   simulation may step 0..N times per frame; input_end_step() clears the
 *   latches only after a step has seen them, so no press is ever lost or
 *   counted twice.  Look deltas are consumed by the camera once per frame.
 * ----------------------------------------------------------------------------
 */

#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>

#include "entity.h"

typedef enum input_button_e
{
    INPUT_BUTTON_FIRE = 0,
    INPUT_BUTTON_AIM,
    INPUT_BUTTON_SPRINT,
    INPUT_BUTTON_JUMP,
    INPUT_BUTTON_CROUCH,
    INPUT_BUTTON_RELOAD,
    INPUT_BUTTON_INTERACT,
    INPUT_BUTTON_WEAPON_NEXT,
    INPUT_BUTTON_WEAPON_PREV,
    INPUT_BUTTON_HORN,
    INPUT_BUTTON_MAP,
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
    Vector2 move;                         /* x right, y forward, -1 .. 1     */
    Vector2 look;                         /* radians this frame (yaw, pitch) */
    float   accelerate;                   /* 0 .. 1                          */
    float   brake;                        /* 0 .. 1                          */
    bool    held[INPUT_BUTTON_COUNT];
    bool    pressed[INPUT_BUTTON_COUNT];  /* latched until input_end_step    */
    int     weapon_slot;                  /* 1..5 pressed this step, else 0  */
    bool    using_gamepad;                /* last device touched (prompts)   */
    bool    mouse_captured;
    Vector2 mouse_ui;                     /* pointer in HUD units            */
    bool    mouse_clicked;
} input_state_t;

/* Reads every device.  Call once per rendered frame. */
void input_poll(game_t *game);

/* Clears latched presses.  Call after each simulation step. */
void input_end_step(game_t *game);

bool input_pressed(const game_t *game, input_button_t button);
bool input_held(const game_t *game, input_button_t button);

/* Clears every latch (screen changes). */
void input_flush(game_t *game);

/* Grabs or releases the mouse pointer (gameplay vs menus). */
void input_capture_mouse(game_t *game, bool capture);

#endif /* INPUT_H */
