/*
 * camera.h
 * ----------------------------------------------------------------------------
 * The third person camera.
 *
 *   On foot    Orbits an over-the-shoulder pivot with mouse / right stick
 *              look.  Aiming pulls it in closer and narrows the field of
 *              view.  A sweep toward the desired position pulls it in
 *              front of walls so the player is never hidden.
 *   Driving    A chase camera that swings back behind the car unless the
 *              player has looked around in the last couple of seconds,
 *              and widens with speed.
 *   Death      A slow orbit around the body.
 *   Title      A high orbit over the city.
 *
 * The aim ray (the line through the crosshair) is published every frame;
 * the player's weapon aims at whatever that ray hits first.
 * ----------------------------------------------------------------------------
 */

#ifndef CAMERA_H
#define CAMERA_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"

typedef enum camera_mode_e
{
    CAMERA_MODE_FOOT = 0,
    CAMERA_MODE_VEHICLE,
    CAMERA_MODE_DEATH,
    CAMERA_MODE_TITLE
} camera_mode_t;

typedef struct camera_state_s
{
    camera_mode_t mode;
    float         yaw;              /* look direction, see config.h         */
    float         pitch;            /* positive looks up                    */
    float         distance;         /* smoothed boom length                 */
    float         fov;              /* smoothed, degrees                    */
    float         aim_blend;        /* 0 hip .. 1 aiming                    */
    float         freelook_timer;   /* driving: seconds of manual control   */
    float         orbit_angle;      /* death / title orbit                  */
    float         shake;
    Vector3       pivot;            /* smoothed point the boom hangs from   */
    Vector3       position;
    Vector3       forward;          /* unit view direction                  */
    Camera3D      view;             /* what render.c draws with             */
    Vector3       aim_origin;
    Vector3       aim_dir;
} camera_state_t;

void camera_init(game_t *game);

/* Applies this frame's look input.  Call once per frame before stepping. */
void camera_apply_look(game_t *game);

/* Positions the camera for drawing.  Call once per frame after stepping. */
void camera_update(game_t *game, float frame_seconds);

/* Kicks the camera; stronger kicks override weaker ones. */
void camera_shake(game_t *game, float strength);

/* Snaps behind the player (respawns, new game). */
void camera_snap(game_t *game);

#endif /* CAMERA_H */
