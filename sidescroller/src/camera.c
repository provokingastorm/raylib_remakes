/*
 * camera.c
 * ----------------------------------------------------------------------------
 * Side scrolling camera (see camera.h).
 * ----------------------------------------------------------------------------
 */

#include "camera.h"

#include "petelib_random.h"

#include "game.h"
#include "player.h"

#define CAMERA_SNAP_DISTANCE 0.5f

void camera_reset(game_t *const game, const float x)
{
    camera_state_t *const camera = &game->camera;
    camera->x = x;
    camera->limit_x = x;
    camera->locked = false;
    camera->shake_time = 0.0f;
    camera->shake_strength = 0.0f;
    camera->shake_offset.x = 0.0f;
    camera->shake_offset.y = 0.0f;
}

void camera_update(game_t *const game, const float delta_seconds)
{
    camera_state_t *const camera = &game->camera;
    const float follow_offset = (float)VIRTUAL_WIDTH * CAMERA_FOLLOW_FRACTION;

    /* Follow the group, but only ever forward and only up to the limit. */
    float desired = player_average_x(game, camera->x + follow_offset) -
                    follow_offset;
    if (desired > camera->limit_x)
    {
        desired = camera->limit_x;
    }
    if (desired > camera->x)
    {
        float blend = CAMERA_FOLLOW_SHARPNESS * delta_seconds;
        blend = blend > 1.0f ? 1.0f : blend;
        camera->x += (desired - camera->x) * blend;
        if (desired - camera->x < CAMERA_SNAP_DISTANCE)
        {
            camera->x = desired;
        }
    }

    /* Shake fades out linearly. */
    if (camera->shake_time > 0.0f)
    {
        camera->shake_time -= delta_seconds;
        const float amount =
            camera->shake_strength * (camera->shake_time / SHAKE_SECONDS);
        camera->shake_offset.x = pl_random_float_range(-amount, amount);
        camera->shake_offset.y = pl_random_float_range(-amount, amount);
    }
    else
    {
        camera->shake_time = 0.0f;
        camera->shake_strength = 0.0f;
        camera->shake_offset.x = 0.0f;
        camera->shake_offset.y = 0.0f;
    }
}

void camera_shake(game_t *const game, const float strength)
{
    camera_state_t *const camera = &game->camera;
    const float current = camera->shake_time > 0.0f
                              ? camera->shake_strength *
                                    (camera->shake_time / SHAKE_SECONDS)
                              : 0.0f;
    if (strength >= current)
    {
        camera->shake_strength = strength;
        camera->shake_time = SHAKE_SECONDS;
    }
}

float camera_left(const game_t *const game)
{
    return game->camera.x;
}

float camera_right(const game_t *const game)
{
    return game->camera.x + (float)VIRTUAL_WIDTH;
}
