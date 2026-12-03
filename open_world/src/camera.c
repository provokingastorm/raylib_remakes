/*
 * camera.c
 * ----------------------------------------------------------------------------
 * Third person, chase, death and title cameras (see camera.h).
 * ----------------------------------------------------------------------------
 */

#include "camera.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"

#include "game.h"
#include "vehicle.h"

static float approach(const float value, const float target, const float rate, const float dt)
{
    const float blend = 1.0f - expf(-rate * dt);
    return value + (target - value) * blend;
}

static Vector3 approach_v3(const Vector3 value, const Vector3 target, const float rate,
                           const float dt)
{
    const float blend = 1.0f - expf(-rate * dt);
    return CLITERAL(Vector3)
    {
        value.x + (target.x - value.x) * blend,
                              value.y + (target.y - value.y) * blend,
                              value.z + (target.z - value.z) * blend
                              }
                              ;
}

static Vector3 view_forward(const float yaw, const float pitch)
{
    return CLITERAL(Vector3)
    {
        sinf(yaw) * cosf(pitch), sinf(pitch), cosf(yaw) * cosf(pitch)
    }
    ;
}

void camera_init(game_t *const game)
{
    camera_state_t *const camera = &game->camera;
    memset(camera, 0, sizeof(*camera));
    camera->distance = CAMERA_DISTANCE;
    camera->fov = CAMERA_FOV;
    camera->pitch = -0.12f;
    camera->view.up = CLITERAL(Vector3)
    {
        0.0f, 1.0f, 0.0f
    }
    ;
    camera->view.fovy = CAMERA_FOV;
    camera->view.projection = CAMERA_PERSPECTIVE;
    camera->mode = CAMERA_MODE_TITLE;
}

void camera_apply_look(game_t *const game)
{
    camera_state_t *const camera = &game->camera;
    input_state_t *const input = &game->input;
    const bool can_look =
        game->screen == GAME_SCREEN_PLAYING && !game->paused && game->mission.dialogue_line < 0;
    if (can_look)
    {
        const float aim_scale = 1.0f - 0.35f * camera->aim_blend;
        camera->yaw = wrap_angle(camera->yaw + input->look.x * aim_scale);
        camera->pitch += input->look.y * aim_scale;
        if (camera->pitch < CAMERA_PITCH_MIN)
        {
            camera->pitch = CAMERA_PITCH_MIN;
        }
        if (camera->pitch > CAMERA_PITCH_MAX)
        {
            camera->pitch = CAMERA_PITCH_MAX;
        }
        if (fabsf(input->look.x) + fabsf(input->look.y) > 0.002f)
        {
            camera->freelook_timer = CAMERA_CAR_FREELOOK_SECONDS;
        }
    }
    input->look.x = 0.0f;
    input->look.y = 0.0f;
}

void camera_snap(game_t *const game)
{
    camera_state_t *const camera = &game->camera;
    const entity_t *const player = game_player_const(game);
    if (player == NULL)
    {
        return;
    }
    camera->yaw = player->yaw;
    camera->pitch = -0.12f;
    camera->distance = CAMERA_DISTANCE;
    camera->pivot = CLITERAL(Vector3)
    {
        player->position.x, player->position.y + CAMERA_PIVOT_HEIGHT,
                                       player->position.z
                                       }
                                       ;
    camera->mode = CAMERA_MODE_FOOT;
}

void camera_shake(game_t *const game, const float strength)
{
    if (strength > game->camera.shake)
    {
        game->camera.shake = strength;
    }
}

/* Pulls the camera in front of anything between the pivot and where it
 * wants to be. */
static Vector3 collide_boom(const game_t *const game, const Vector3 pivot, const Vector3 desired)
{
    const Vector3 delta =
    {
        desired.x - pivot.x, desired.y - pivot.y, desired.z - pivot.z
    }
    ;
    const float length = sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    if (length < 0.01f)
    {
        return desired;
    }
    const Vector3 dir =
    {
        delta.x / length, delta.y / length, delta.z / length
    }
    ;
    const city_hit_t hit =
        city_raycast(&game->city, pivot, dir, length + 0.3f, BOX_FLAG_SHOTS | BOX_FLAG_BUILDING);
    if (!hit.hit || hit.distance > length + 0.25f)
    {
        return desired;
    }
    float pulled = hit.distance - 0.3f;
    if (pulled < 0.3f)
    {
        pulled = 0.3f;
    }
    Vector3 result =
    {
        pivot.x + dir.x * pulled, pivot.y + dir.y * pulled,
                       pivot.z + dir.z * pulled
                       }
                       ;
    /* Never below the pavement. */
    const float floor_y = city_base_height(result.x, result.z) + 0.2f;
    if (result.y < floor_y)
    {
        result.y = floor_y;
    }
    return result;
}

static void update_foot(game_t *const game, const entity_t *const player, const float dt)
{
    camera_state_t *const camera = &game->camera;
    const Vector3 feet = entity_lerp_position(player, game->alpha);
    const bool aiming = player->aiming;
    camera->aim_blend = approach(camera->aim_blend, aiming ? 1.0f : 0.0f, 14.0f, dt);

    const float crouch_drop = player->crouching ? CAMERA_CROUCH_DROP : 0.0f;
    const Vector3 pivot_target =
    {
        feet.x, feet.y + CAMERA_PIVOT_HEIGHT - crouch_drop, feet.z
    }
    ;
    camera->pivot = approach_v3(camera->pivot, pivot_target, 22.0f, dt);
    /* Vertical smoothing hides curb steps; horizontal must stay tight. */
    camera->pivot.x = pivot_target.x;
    camera->pivot.z = pivot_target.z;

    const float distance_target = CAMERA_DISTANCE +
                                  (CAMERA_AIM_DISTANCE - CAMERA_DISTANCE) * camera->aim_blend +
                                  (player->sprinting ? 0.5f : 0.0f);
    /* Aiming slides further over the shoulder so the head clears the
     * crosshair. */
    const float shoulder = CAMERA_SHOULDER + 0.2f * camera->aim_blend;
    const Vector3 forward = view_forward(camera->yaw, camera->pitch);
    const Vector3 right = yaw_right(camera->yaw);

    /* The boom swings from a point over the shoulder, so collision tests
     * start there rather than inside the player's head. */
    const Vector3 shoulder_point =
    {
        camera->pivot.x + right.x * shoulder, camera->pivot.y,
                                     camera->pivot.z + right.z * shoulder
                                     }
                                     ;
    const Vector3 safe_shoulder = collide_boom(game, camera->pivot, shoulder_point);
    camera->distance = approach(camera->distance, distance_target, 10.0f, dt);
    const Vector3 desired =
    {
        safe_shoulder.x - forward.x * camera->distance,
                              safe_shoulder.y - forward.y * camera->distance + 0.15f,
                              safe_shoulder.z - forward.z * camera->distance
                              }
                              ;
    camera->position = collide_boom(game, safe_shoulder, desired);
    camera->forward = forward;
    camera->fov = approach(camera->fov,
                           CAMERA_FOV + (CAMERA_AIM_FOV - CAMERA_FOV) * camera->aim_blend +
                               (player->sprinting ? 4.0f : 0.0f),
                           10.0f, dt);
}

static void update_vehicle(game_t *const game, const entity_t *const car, const float dt)
{
    camera_state_t *const camera = &game->camera;
    const vehicle_def_t *const def = vehicle_def(car->model);
    const Vector3 center = entity_lerp_position(car, game->alpha);
    const float car_yaw = entity_lerp_yaw(car, game->alpha);
    const float speed = fabsf(car->forward_speed);

    /* Leaning out to shoot: the camera stays where it is aimed, a little
     * closer in, instead of swinging back behind the car. */
    const entity_t *const shooter = game_player_const(game);
    const bool aiming = shooter != NULL && shooter->aiming;
    camera->aim_blend = approach(camera->aim_blend, aiming ? 1.0f : 0.0f, 10.0f, dt);
    if (aiming)
    {
        camera->freelook_timer = fmaxf(camera->freelook_timer, 0.6f);
    }
    camera->freelook_timer -= dt;
    if (camera->freelook_timer <= 0.0f && speed > 2.0f)
    {
        /* Swing back behind the car (in front when reversing hard). */
        const float behind = car->forward_speed < -4.0f ? wrap_angle(car_yaw + PI) : car_yaw;
        const float error = wrap_angle(behind - camera->yaw);
        camera->yaw = wrap_angle(camera->yaw + error * (1.0f - expf(-3.0f * dt)));
        camera->pitch = approach(camera->pitch, -0.20f, 2.0f, dt);
    }

    const float height = def->size.y + CAMERA_CAR_HEIGHT * 0.6f;
    const Vector3 pivot_target =
    {
        center.x, center.y + height, center.z
    }
    ;
    camera->pivot = approach_v3(camera->pivot, pivot_target, 30.0f, dt);
    const float distance_target =
        (CAMERA_CAR_DISTANCE + def->size.z * 0.5f + speed * 0.06f) * (1.0f - 0.25f * camera->aim_blend);
    camera->distance = approach(camera->distance, distance_target, 4.0f, dt);

    const Vector3 forward = view_forward(camera->yaw, camera->pitch);
    const Vector3 desired =
    {
        camera->pivot.x - forward.x * camera->distance,
                              camera->pivot.y - forward.y * camera->distance + 0.6f,
                              camera->pivot.z - forward.z * camera->distance
                              }
                              ;
    camera->position = collide_boom(game, camera->pivot, desired);
    camera->forward = forward;
    camera->fov = approach(camera->fov, CAMERA_FOV + 4.0f + speed * 0.35f, 4.0f, dt);
}

static void update_orbit(game_t *const game, const Vector3 center, const float radius,
                         const float height, const float rate, const float dt)
{
    camera_state_t *const camera = &game->camera;
    camera->orbit_angle += rate * dt;
    camera->position =
        CLITERAL(Vector3)
        {
            center.x + sinf(camera->orbit_angle) * radius, center.y + height,
                           center.z + cosf(camera->orbit_angle) * radius
                           }
                           ;
    const Vector3 delta =
    {
        center.x - camera->position.x, center.y - camera->position.y,
                            center.z - camera->position.z
                            }
                            ;
    const float length = sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    camera->forward = CLITERAL(Vector3)
    {
        delta.x / length, delta.y / length, delta.z / length
    }
    ;
    camera->fov = approach(camera->fov, 55.0f, 3.0f, dt);
    camera->yaw = yaw_from_direction(camera->forward.x, camera->forward.z);
}

void camera_update(game_t *const game, const float frame_seconds)
{
    camera_state_t *const camera = &game->camera;
    const float dt = frame_seconds > 0.1f ? 0.1f : frame_seconds;
    const entity_t *const player = game_player_const(game);

    if (game->screen == GAME_SCREEN_TITLE || player == NULL)
    {
        camera->mode = CAMERA_MODE_TITLE;
        update_orbit(game, CLITERAL(Vector3)
        {
            CITY_SIZE * 0.5f, 20.0f, CITY_SIZE * 0.45f
        }
        , 260.0f,
                     110.0f, 0.035f, dt);
    }
    else if (player->state == HUMAN_STATE_DEAD)
    {
        if (camera->mode != CAMERA_MODE_DEATH)
        {
            camera->orbit_angle = camera->yaw + PI;
        }
        camera->mode = CAMERA_MODE_DEATH;
        const Vector3 body = entity_lerp_position(player, game->alpha);
        update_orbit(game, body, 5.0f, 3.5f, 0.25f, dt);
        camera->position = collide_boom(game, CLITERAL(Vector3)
        {
            body.x, body.y + 1.0f, body.z
        }
        ,
                                        camera->position);
    }
    else if (player->state == HUMAN_STATE_IN_VEHICLE)
    {
        const entity_t *const car = entity_from_handle_const(game, player->vehicle);
        if (car != NULL)
        {
            if (camera->mode != CAMERA_MODE_VEHICLE)
            {
                camera->freelook_timer = 0.0f;
                camera->distance = CAMERA_CAR_DISTANCE;
            }
            camera->mode = CAMERA_MODE_VEHICLE;
            update_vehicle(game, car, dt);
        }
    }
    else
    {
        if (camera->mode != CAMERA_MODE_FOOT)
        {
            camera->pivot =
                CLITERAL(Vector3)
                {
                    player->position.x, player->position.y + CAMERA_PIVOT_HEIGHT,
                                   player->position.z
                                   }
                                   ;
            camera->pitch = -0.12f;
        }
        camera->mode = CAMERA_MODE_FOOT;
        update_foot(game, player, dt);
    }

    /* Shake. */
    Vector3 position = camera->position;
    if (camera->shake > 0.01f && !game->headless)
    {
        const float amount = camera->shake * 0.05f;
        position.x += pl_random_float_range(-amount, amount);
        position.y += pl_random_float_range(-amount, amount);
        position.z += pl_random_float_range(-amount, amount);
    }
    camera->shake = approach(camera->shake, 0.0f, 6.0f, dt);

    camera->view.position = position;
    camera->view.target =
        CLITERAL(Vector3)
        {
            position.x + camera->forward.x, position.y + camera->forward.y,
                           position.z + camera->forward.z
                           }
                           ;
    camera->view.up = CLITERAL(Vector3)
    {
        0.0f, 1.0f, 0.0f
    }
    ;
    camera->view.fovy = camera->fov;
    camera->aim_origin = camera->position;
    camera->aim_dir = camera->forward;
}
