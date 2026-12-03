/*
 * vehicle.c
 * ----------------------------------------------------------------------------
 * Vehicle models, physics, collisions and occupants (see vehicle.h).
 * ----------------------------------------------------------------------------
 */

#include "vehicle.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"

#include "audio.h"
#include "combat.h"
#include "breakables.h"
#include "game.h"
#include "human.h"
#include "particles.h"

/* ========================================================================== */
/* Models                                                                     */
/* ========================================================================== */

static const vehicle_def_t vehicle_defs[VEHICLE_COUNT] =
{
    [VEHICLE_COMPACT] =
    {
        "Pipit",
                          {
                              1.75f, 1.45f, 3.9f
                          }
                          ,
                          2.4f,
                          950.0f,
                          34.0f,
                          7.0f,
                          9.0f,
                          9.0f,
                          90.0f,
                          2,
                          0.15f,
                          -0.30f,
                          0.50f,
                          {
                              {
                                  196, 60, 52, 255
                              }
                              ,
                            {
                                70, 130, 180, 255
                            }
                            ,
                            {
                                230, 220, 200, 255
                            }
                            ,
                            {
                                120, 170, 90, 255
                            }
                            }
                            }
                            ,
    [VEHICLE_SEDAN] =
    {
        "Corsair",
                        {
                            1.85f, 1.5f, 4.6f
                        }
                        ,
                        2.8f,
                        1400.0f,
                        40.0f,
                        7.5f,
                        10.0f,
                        9.5f,
                        110.0f,
                        4,
                        0.18f,
                        -0.28f,
                        0.50f,
                        {
                            {
                                40, 44, 52, 255
                            }
                            ,
                          {
                              150, 150, 156, 255
                          }
                          ,
                          {
                              110, 30, 40, 255
                          }
                          ,
                          {
                              30, 60, 110, 255
                          }
                          }
                          }
                          ,
    [VEHICLE_TAXI] =
    {
        "Calder Cab",
                       {
                           1.85f, 1.5f, 4.6f
                       }
                       ,
                       2.8f,
                       1400.0f,
                       39.0f,
                       7.5f,
                       10.0f,
                       9.5f,
                       110.0f,
                       4,
                       0.18f,
                       -0.28f,
                       0.50f,
                       {
                           {
                               236, 190, 40, 255
                           }
                           ,
                         {
                             236, 190, 40, 255
                         }
                         ,
                         {
                             236, 190, 40, 255
                         }
                         ,
                         {
                             236, 190, 40, 255
                         }
                         }
                         }
                         ,
    [VEHICLE_SPORTS] =
    {
        "Merlin GT",
                         {
                             1.9f, 1.2f, 4.3f
                         }
                         ,
                         2.6f,
                         1250.0f,
                         54.0f,
                         11.5f,
                         11.0f,
                         11.5f,
                         100.0f,
                         2,
                         0.05f,
                         -0.30f,
                         0.52f,
                         {
                             {
                                 220, 40, 40, 255
                             }
                             ,
                           {
                               250, 250, 250, 255
                           }
                           ,
                           {
                               250, 160, 20, 255
                           }
                           ,
                           {
                               30, 30, 34, 255
                           }
                           }
                           }
                           ,
    [VEHICLE_VAN] =
    {
        "Hauler",
                      {
                          2.0f, 2.3f, 5.0f
                      }
                      ,
                      3.1f,
                      2100.0f,
                      32.0f,
                      5.5f,
                      8.0f,
                      8.0f,
                      150.0f,
                      4,
                      0.48f,
                      0.20f,
                      0.42f,
                      {
                          {
                              230, 230, 226, 255
                          }
                          ,
                        {
                            80, 96, 120, 255
                        }
                        ,
                        {
                            150, 120, 80, 255
                        }
                        ,
                        {
                            60, 90, 60, 255
                        }
                        }
                        }
                        ,
    [VEHICLE_TRUCK] =
    {
        "Bricklayer",
                        {
                            2.4f, 3.2f, 7.0f
                        }
                        ,
                        3.8f,
                        5000.0f,
                        27.0f,
                        4.0f,
                        6.0f,
                        7.0f,
                        240.0f,
                        2,
                        0.48f,
                        0.22f,
                        0.36f,
                        {
                            {
                                200, 120, 40, 255
                            }
                            ,
                          {
                              50, 100, 150, 255
                          }
                          ,
                          {
                              150, 40, 40, 255
                          }
                          ,
                          {
                              90, 90, 90, 255
                          }
                          }
                          }
                          ,
    [VEHICLE_POLICE] =
    {
        "Interceptor",
                         {
                             1.9f, 1.5f, 4.8f
                         }
                         ,
                         2.9f,
                         1500.0f,
                         50.0f,
                         10.0f,
                         11.0f,
                         10.5f,
                         170.0f,
                         4,
                         0.18f,
                         -0.28f,
                         0.50f,
                         {
                             {
                                 30, 36, 60, 255
                             }
                             ,
                           {
                               30, 36, 60, 255
                           }
                           ,
                           {
                               30, 36, 60, 255
                           }
                           ,
                           {
                               30, 36, 60, 255
                           }
                           }
                           }
                           ,
}
;

const vehicle_def_t *vehicle_def(const vehicle_model_t model)
{
    const int index = (model >= 0 && model < VEHICLE_COUNT) ? (int)model : 0;
    return &vehicle_defs[index];
}

entity_t *vehicle_spawn(game_t *const game, const vehicle_model_t model, const Vector3 position,
                        const float yaw, const Color paint)
{
    entity_t *const car = entity_spawn(game, ENTITY_KIND_VEHICLE);
    if (car == NULL)
    {
        return NULL;
    }
    const vehicle_def_t *const def = vehicle_def(model);
    car->model = model;
    car->position = position;
    car->position.y = city_base_height(position.x, position.z);
    car->prev_position = car->position;
    car->yaw = yaw;
    car->prev_yaw = yaw;
    car->health = def->health;
    car->max_health = def->health;
    car->engine_health = 1.0f;
    for (int tire = 0; tire < VEHICLE_TIRE_COUNT; ++tire)
    {
        car->tire_health[tire] = 1.0f;
    }
    car->paint = paint.a == 0 ? def->paints[GetRandomValue(0, 3)] : paint;
    car->drive_mode = DRIVE_NONE;
    car->cruise_speed = TRAFFIC_CRUISE_SPEED;
    return car;
}

/* ========================================================================== */
/* Geometry                                                                   */
/* ========================================================================== */

/* Oriented footprint: center, unit axes and half extents. */
typedef struct obb_s
{
    float cx, cz;
    float fx, fz; /* forward axis */
    float rx, rz; /* right axis   */
    float half_w; /* along right  */
    float half_l; /* along forward */
}
obb_t;

static obb_t vehicle_obb(const entity_t *const car)
{
    const vehicle_def_t *const def = vehicle_def(car->model);
    obb_t box;
    box.cx = car->position.x;
    box.cz = car->position.z;
    box.fx = sinf(car->yaw);
    box.fz = cosf(car->yaw);
    box.rx = -box.fz;
    box.rz = box.fx;
    box.half_w = def->size.x * 0.5f;
    box.half_l = def->size.z * 0.5f;
    return box;
}

/* Projected radius of an OBB onto an axis. */
static float obb_project(const obb_t *const box, const float ax, const float az)
{
    return box->half_w * fabsf(box->rx * ax + box->rz * az) +
           box->half_l * fabsf(box->fx * ax + box->fz * az);
}

/* Separating axis test between two oriented boxes (an axis aligned box is
 * an OBB with yaw 0).  On overlap writes the push for `a` (normal points
 * from b to a) and the depth. */
static bool obb_overlap(const obb_t *const a, const obb_t *const b, float *const out_nx,
                        float *const out_nz, float *const out_depth)
{
    const float axes[4][2] =
    {
        {
            a->fx, a->fz
        }
        ,
        {
            a->rx, a->rz
        }
        ,
        {
            b->fx, b->fz
        }
        ,
        {
            b->rx, b->rz
        }
    }
    ;
    const float dx = a->cx - b->cx;
    const float dz = a->cz - b->cz;
    float best = 1.0e9f;
    float best_x = 0.0f;
    float best_z = 0.0f;
    for (int index = 0; index < 4; ++index)
    {
        const float ax = axes[index][0];
        const float az = axes[index][1];
        const float distance = dx * ax + dz * az;
        const float overlap = obb_project(a, ax, az) + obb_project(b, ax, az) - fabsf(distance);
        if (overlap <= 0.0f)
        {
            return false;
        }
        if (overlap < best)
        {
            best = overlap;
            const float sign = distance < 0.0f ? -1.0f : 1.0f;
            best_x = ax * sign;
            best_z = az * sign;
        }
    }
    *out_nx = best_x;
    *out_nz = best_z;
    *out_depth = best;
    return true;
}

float vehicle_distance_to(const entity_t *const car, const Vector3 point)
{
    const obb_t box = vehicle_obb(car);
    const float dx = point.x - box.cx;
    const float dz = point.z - box.cz;
    const float along = dx * box.fx + dz * box.fz;
    const float side = dx * box.rx + dz * box.rz;
    const float ex = fmaxf(fabsf(side) - box.half_w, 0.0f);
    const float ez = fmaxf(fabsf(along) - box.half_l, 0.0f);
    return sqrtf(ex * ex + ez * ez);
}

bool vehicle_ray_hit(const entity_t *const car, const Vector3 origin, const Vector3 dir,
                     const float max_distance, float *const out_distance, Vector3 *const out_normal)
{
    const vehicle_def_t *const def = vehicle_def(car->model);
    const obb_t box = vehicle_obb(car);
    /* Into car space: x = right, y = up, z = forward. */
    const float ox = origin.x - box.cx;
    const float oz = origin.z - box.cz;
    const float o[3] =
    {
        ox * box.rx + oz * box.rz, origin.y - car->position.y,
                         ox * box.fx + oz * box.fz
                         }
                         ;
    const float d[3] =
    {
        dir.x * box.rx + dir.z * box.rz, dir.y, dir.x * box.fx + dir.z * box.fz
    }
    ;
    const float lo[3] =
    {
        -box.half_w, 0.15f, -box.half_l
    }
    ;
    const float hi[3] =
    {
        box.half_w, def->size.y, box.half_l
    }
    ;
    float t_enter = 0.0f;
    float t_exit = max_distance;
    int axis_hit = -1;
    float sign_hit = 0.0f;
    for (int axis = 0; axis < 3; ++axis)
    {
        if (fabsf(d[axis]) < 1.0e-8f)
        {
            if (o[axis] < lo[axis] || o[axis] > hi[axis])
            {
                return false;
            }
            continue;
        }
        const float inv = 1.0f / d[axis];
        float t0 = (lo[axis] - o[axis]) * inv;
        float t1 = (hi[axis] - o[axis]) * inv;
        float sign = -1.0f;
        if (t0 > t1)
        {
            const float swap = t0;
            t0 = t1;
            t1 = swap;
            sign = 1.0f;
        }
        if (t0 > t_enter)
        {
            t_enter = t0;
            axis_hit = axis;
            sign_hit = sign;
        }
        t_exit = t1 < t_exit ? t1 : t_exit;
        if (t_enter > t_exit)
        {
            return false;
        }
    }
    *out_distance = t_enter;
    Vector3 normal =
    {
        0.0f, 1.0f, 0.0f
    }
    ;
    if (axis_hit == 0)
    {
        normal = CLITERAL(Vector3)
        {
            box.rx * sign_hit, 0.0f, box.rz * sign_hit
        }
        ;
    }
    else if (axis_hit == 2)
    {
        normal = CLITERAL(Vector3)
        {
            box.fx * sign_hit, 0.0f, box.fz * sign_hit
        }
        ;
    }
    else if (axis_hit == 1)
    {
        normal = CLITERAL(Vector3)
        {
            0.0f, sign_hit, 0.0f
        }
        ;
    }
    *out_normal = normal;
    return true;
}

bool vehicle_is_drivable(const entity_t *const car)
{
    return car != NULL && (car->flags & ENTITY_FLAG_WRECKED) == 0u && car->burn_timer <= 0.0f &&
           car->engine_health > 0.02f;
}

float vehicle_effective_top_speed(const entity_t *const car)
{
    if (car == NULL)
    {
        return 0.0f;
    }
    const float engine = fmaxf(0.0f, fminf(1.0f, car->engine_health));
    return vehicle_def(car->model)->top_speed * (0.35f + 0.65f * engine);
}

/* ========================================================================== */
/* Occupants                                                                  */
/* ========================================================================== */

entity_t *vehicle_driver(game_t *const game, const entity_t *const car)
{
    return entity_from_handle(game, car->occupants[0]);
}

int vehicle_free_seat(const game_t *const game, const entity_t *const car,
                      const bool include_driver)
{
    const int seats = vehicle_def(car->model)->seats;
    for (int seat = include_driver ? 0 : 1; seat < seats && seat <= MAX_SEATS; ++seat)
    {
        if (entity_from_handle_const(game, car->occupants[seat]) == NULL)
        {
            return seat;
        }
    }
    return -1;
}

int vehicle_occupant_count(const game_t *const game, const entity_t *const car)
{
    int count = 0;
    for (int seat = 0; seat <= MAX_SEATS; ++seat)
    {
        if (entity_from_handle_const(game, car->occupants[seat]) != NULL)
        {
            ++count;
        }
    }
    return count;
}

bool vehicle_enter(game_t *const game, entity_t *const car, entity_t *const person, const int seat)
{
    if (seat < 0 || seat > MAX_SEATS || entity_from_handle(game, car->occupants[seat]) != NULL)
    {
        return false;
    }
    car->occupants[seat] = entity_get_handle(game, person);
    person->state = HUMAN_STATE_IN_VEHICLE;
    person->vehicle = entity_get_handle(game, car);
    person->seat = seat;
    person->vehicle_action = PLAYER_VEHICLE_ACTION_NONE;
    person->vehicle_action_timer = 0.0f;
    person->vehicle_action_target = ENTITY_HANDLE_NONE;
    person->velocity = CLITERAL(Vector3)
    {
        0.0f, 0.0f, 0.0f
    }
    ;
    person->aiming = false;
    person->crouching = false;
    person->reload_timer = 0.0f;
    person->position = car->position;
    if ((person->flags & ENTITY_FLAG_PLAYER) != 0u && seat == 0)
    {
        car->drive_mode = DRIVE_NONE;
        car->flags &= ~ENTITY_FLAG_PARKED;
    }
    return true;
}

/* Is a person-sized spot clear of the city and of other cars? */
static bool exit_spot_free(game_t *const game, const entity_t *const car, const float x,
                           const float z)
{
    if (!city_point_free(&game->city, x, z, HUMAN_RADIUS))
    {
        return false;
    }
    const Vector3 point =
    {
        x, 0.0f, z
    }
    ;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const other = &game->entities[index];
        if (!entity_is_live(other) || other->kind != ENTITY_KIND_VEHICLE || other == car)
        {
            continue;
        }
        if (vehicle_distance_to(other, point) < HUMAN_RADIUS)
        {
            return false;
        }
    }
    return true;
}

static bool find_exit_spot(game_t *const game, const entity_t *const car, float *const out_x,
                           float *const out_z)
{
    const vehicle_def_t *const def = vehicle_def(car->model);
    const Vector3 right = yaw_right(car->yaw);
    const Vector3 forward = yaw_forward(car->yaw);
    const float side = def->size.x * 0.5f + 0.55f;
    /* Driver side is the left; try both sides, then behind, then in front. */
    const float offsets[4][2] =
    {
        {-side, 0.4f}, {side, 0.4f}, {0.0f, -(def->size.z * 0.5f + 0.7f)},
        {0.0f, def->size.z * 0.5f + 0.7f}
    };
    for (int index = 0; index < 4; ++index)
    {
        const float x = car->position.x + right.x * offsets[index][0] +
                        forward.x * offsets[index][1];
        const float z = car->position.z + right.z * offsets[index][0] +
                        forward.z * offsets[index][1];
        if (exit_spot_free(game, car, x, z))
        {
            *out_x = x;
            *out_z = z;
            return true;
        }
    }
    return false;
}

bool vehicle_exit_available(game_t *const game, const entity_t *const person)
{
    if (person == NULL || person->state != HUMAN_STATE_IN_VEHICLE)
    {
        return false;
    }
    entity_t *const car = entity_from_handle(game, person->vehicle);
    float x;
    float z;
    return car != NULL && find_exit_spot(game, car, &x, &z);
}

void vehicle_exit(game_t *const game, entity_t *const person)
{
    entity_t *const car = entity_from_handle(game, person->vehicle);
    person->state = HUMAN_STATE_ACTIVE;
    person->vehicle = ENTITY_HANDLE_NONE;
    person->vehicle_action = PLAYER_VEHICLE_ACTION_NONE;
    person->vehicle_action_timer = 0.0f;
    person->vehicle_action_target = ENTITY_HANDLE_NONE;
    if (car == NULL)
    {
        return;
    }
    if (person->seat >= 0 && person->seat <= MAX_SEATS)
    {
        car->occupants[person->seat] = ENTITY_HANDLE_NONE;
    }
    const vehicle_def_t *const def = vehicle_def(car->model);
    const Vector3 right = yaw_right(car->yaw);
    const Vector3 forward = yaw_forward(car->yaw);
    const float side = def->size.x * 0.5f + 0.55f;
    float x = car->position.x - right.x * side;
    float z = car->position.z - right.z * side;
    (void)find_exit_spot(game, car, &x, &z);
    person->position = CLITERAL(Vector3)
    {
        x, city_base_height(x, z), z
    }
    ;
    person->prev_position = person->position;
    person->yaw = car->yaw;
    person->prev_yaw = car->yaw;
    person->ctl_face_yaw = car->yaw;
    const float speed = fabsf(car->forward_speed);
    if (speed > CAR_BAIL_SPEED)
    {
        human_knock(game, person,
                    CLITERAL(Vector3)
                    {
                        car->velocity.x * 0.6f - right.x * 3.0f, 2.5f,
                                       car->velocity.z * 0.6f - right.z * 3.0f
                                       }
                                       );
        combat_damage_human(game, person, (speed - CAR_BAIL_SPEED) * 1.5f, ENTITY_HANDLE_NONE,
                            person->position, forward, false, DAMAGE_FALL);
    }
    audio_play_at(game, SFX_DOOR, car->position, 0.7f, 0.1f);
}

void vehicle_eject_all(game_t *const game, entity_t *const car)
{
    for (int seat = 0; seat <= MAX_SEATS; ++seat)
    {
        entity_t *const person = entity_from_handle(game, car->occupants[seat]);
        if (person != NULL)
        {
            vehicle_exit(game, person);
        }
        car->occupants[seat] = ENTITY_HANDLE_NONE;
    }
}

void vehicle_ignite(game_t *const game, entity_t *const car)
{
    if ((car->flags & ENTITY_FLAG_WRECKED) != 0u || car->burn_timer > 0.0f)
    {
        return;
    }
    car->health = 0.0f;
    car->burn_timer = CAR_BURN_SECONDS;
    car->drive_mode = DRIVE_NONE;
    /* NPCs bail out at once; the player has to decide for themselves. */
    for (int seat = 0; seat <= MAX_SEATS; ++seat)
    {
        entity_t *const person = entity_from_handle(game, car->occupants[seat]);
        if (person != NULL && (person->flags & ENTITY_FLAG_PLAYER) == 0u)
        {
            vehicle_exit(game, person);
            person->danger_position = car->position;
        }
    }
    audio_play_at(game, SFX_IGNITE, car->position, 0.9f, 0.1f);
}

/* ========================================================================== */
/* Physics                                                                    */
/* ========================================================================== */

static void apply_controls(entity_t *const car, const vehicle_def_t *const def, const float dt)
{
    const Vector3 forward = yaw_forward(car->yaw);
    const Vector3 right = yaw_right(car->yaw);
    float along = car->velocity.x * forward.x + car->velocity.z * forward.z;
    float side = car->velocity.x * right.x + car->velocity.z * right.z;

    const float engine = fmaxf(0.0f, fminf(1.0f, car->engine_health));
    const bool dead = car->burn_timer > 0.0f || (car->flags & ENTITY_FLAG_WRECKED) != 0u ||
                      engine <= 0.02f;
    const float throttle = dead ? 0.0f : car->ctl_throttle;
    const float brake = dead ? 0.6f : car->ctl_brake;
    const bool handbrake = car->ctl_handbrake;
    const float top_speed = def->top_speed * (0.35f + 0.65f * engine);
    const float acceleration = def->acceleration * (0.2f + 0.8f * engine);

    if (throttle > 0.0f)
    {
        if (along < -0.5f)
        {
            along += CAR_BRAKE * throttle * dt;
        }
        else
        {
            float headroom = 1.0f - along / top_speed;
            headroom = headroom < 0.0f ? 0.0f : headroom;
            along += acceleration * throttle * (0.35f + 0.65f * headroom) * dt *
                     (headroom > 0.0f ? 1.0f : 0.0f);
        }
    }
    else if (throttle < 0.0f)
    {
        if (along > 0.5f)
        {
            along -= CAR_BRAKE * -throttle * dt;
        }
        else if (along > -def->reverse_speed)
        {
            along -= acceleration * 0.7f * -throttle * dt;
        }
    }
    if (brake > 0.0f)
    {
        const float step = CAR_BRAKE * brake * dt;
        along = along > 0.0f ? fmaxf(0.0f, along - step) : fminf(0.0f, along + step);
    }
    if (handbrake)
    {
        const float step = 5.0f * dt;
        along = along > 0.0f ? fmaxf(0.0f, along - step) : fminf(0.0f, along + step);
    }
    if (throttle == 0.0f && brake == 0.0f)
    {
        /* Engine braking. */
        const float step = 1.2f * dt;
        along = along > 0.0f ? fmaxf(0.0f, along - step) : fminf(0.0f, along + step);
    }
    along -= along * (CAR_ROLLING_DRAG * 0.1f + CAR_AIR_DRAG * fabsf(along)) * dt;

    float tire_health = 0.0f;
    for (int tire = 0; tire < VEHICLE_TIRE_COUNT; ++tire)
    {
        tire_health += fmaxf(0.0f, fminf(1.0f, car->tire_health[tire]));
    }
    tire_health *= 0.25f;
    const float surface_grip = city_on_road(car->position.x, car->position.z) ? 1.0f
                                                                              : CAR_OFFROAD_GRIP;
    const float grip = (handbrake ? CAR_HANDBRAKE_GRIP : def->grip) * surface_grip *
                       (0.55f + 0.45f * tire_health);
    side *= expf(-grip * dt);

    /* Steering. */
    const float steer_target = dead ? 0.0f : car->ctl_steer;
    const float steer_step = CAR_STEER_RATE * dt;
    if (car->steer < steer_target)
    {
        car->steer = fminf(steer_target, car->steer + steer_step);
    }
    else
    {
        car->steer = fmaxf(steer_target, car->steer - steer_step);
    }
    const float lock = CAR_MAX_STEER / (1.0f + fabsf(along) * CAR_STEER_SPEED_FALLOFF);
    const float angle = car->steer * lock;
    float yaw_rate = -(along / def->wheelbase) * tanf(angle);
    if (handbrake && fabsf(along) > 4.0f)
    {
        yaw_rate *= 1.6f;
    }
    /* Blend toward the steering yaw rate; collisions add spin on top. */
    car->yaw_rate += (yaw_rate - car->yaw_rate) * (1.0f - expf(-12.0f * dt));
    car->yaw = wrap_angle(car->yaw + car->yaw_rate * dt);

    /* Velocity follows the new heading. */
    const Vector3 new_forward = yaw_forward(car->yaw);
    const Vector3 new_right = yaw_right(car->yaw);
    car->velocity.x = new_forward.x * along + new_right.x * side;
    car->velocity.z = new_forward.z * along + new_right.z * side;
    car->forward_speed = along;

    /* Visual body motion. */
    const float lateral_accel = along * car->yaw_rate;
    car->body_roll += (lateral_accel * 0.008f - car->body_roll) * (1.0f - expf(-6.0f * dt));
    const float pitch_target = (throttle > 0.0f ? -0.02f : 0.0f) + (brake > 0.0f ? 0.035f : 0.0f);
    car->body_pitch += (pitch_target - car->body_pitch) * (1.0f - expf(-5.0f * dt));
    car->wheel_spin += along * dt / 0.34f;
}

/* Impulse response shared by city and car collisions. */
static void bounce(game_t *const game, entity_t *const car, const float nx, const float nz,
                   const float contact_x, const float contact_z, const bool against_city)
{
    const vehicle_def_t *const def = vehicle_def(car->model);
    const float into = car->velocity.x * nx + car->velocity.z * nz;
    if (into >= 0.0f)
    {
        return;
    }
    const float impulse = -(1.0f + CAR_RESTITUTION) * into;
    car->velocity.x += nx * impulse;
    car->velocity.z += nz * impulse;
    /* Spin from where it hit: torque_y = r.z * J.x - r.x * J.z. */
    const float rx = contact_x - car->position.x;
    const float rz = contact_z - car->position.z;
    const float jx = nx * impulse;
    const float jz = nz * impulse;
    const float inertia = (def->size.x * def->size.x + def->size.z * def->size.z) / 12.0f;
    car->yaw_rate += (rz * jx - rx * jz) / inertia * 0.35f;

    const float speed = -into;
    if (speed > 2.5f && car->impact_cooldown <= 0.0f)
    {
        car->impact_cooldown = 0.25f;
        const Vector3 point =
        {
            contact_x, car->position.y + 0.6f, contact_z
        }
        ;
        audio_play_at(game, speed > 9.0f ? SFX_CRASH : SFX_BUMP, point, fminf(1.0f, speed / 14.0f),
                      0.1f);
        if (speed > 6.0f)
        {
            particles_sparks(game, point, CLITERAL(Vector3)
            {
                nx, 0.3f, nz
            }
            , (int)speed);
            camera_shake(game, (vehicle_driver(game, car) != NULL &&
                                (vehicle_driver(game, car)->flags & ENTITY_FLAG_PLAYER) != 0u)
                                   ? speed * 0.25f
                                   : 0.0f);
        }
        if (speed > CAR_CRASH_DAMAGE_SPEED)
        {
            combat_damage_vehicle(game, car, (speed - CAR_CRASH_DAMAGE_SPEED) * CAR_CRASH_DAMAGE,
                                  ENTITY_HANDLE_NONE, point);
            if (speed > 14.0f)
            {
                particles_glass(game, point, 6);
            }
        }
        (void)against_city;
    }
}

/* Deepest corner of `car` along -normal: roughly where it touched. */
static void contact_corner(const obb_t *const box, const float nx, const float nz,
                           float *const out_x, float *const out_z)
{
    float best = 1.0e9f;
    for (int corner = 0; corner < 4; ++corner)
    {
        const float sw = (corner & 1) ? 1.0f : -1.0f;
        const float sl = (corner & 2) ? 1.0f : -1.0f;
        const float x = box->cx + box->rx * box->half_w * sw + box->fx * box->half_l * sl;
        const float z = box->cz + box->rz * box->half_w * sw + box->fz * box->half_l * sl;
        const float depth = x * nx + z * nz;
        if (depth < best)
        {
            best = depth;
            *out_x = x;
            *out_z = z;
        }
    }
}

static void collide_city(game_t *const game, entity_t *const car)
{
    const vehicle_def_t *const def = vehicle_def(car->model);
    const float reach = sqrtf(def->size.x * def->size.x + def->size.z * def->size.z) * 0.5f + 0.2f;
    for (int pass = 0; pass < 3; ++pass)
    {
        int boxes[64];
        const int count =
            city_query_boxes(&game->city, car->position.x - reach, car->position.z - reach,
                             car->position.x + reach, car->position.z + reach, boxes, 64);
        bool any = false;
        for (int index = 0; index < count; ++index)
        {
            const city_box_t *const box = &game->city.boxes[boxes[index]];
            if ((box->flags & BOX_FLAG_SOLID) == 0u || box->max.y < car->position.y + 0.35f ||
                box->min.y > car->position.y + def->size.y)
            {
                continue;
            }
            /* A lamp post or tree gives way to a car going fast enough: it
             * falls and the car ploughs on, slower. */
            const int breakable =
                (box->flags & BOX_FLAG_BREAKABLE) != 0u ? breakables_from_box(game, boxes[index]) : -1;
            if (breakable >= 0)
            {
                const breakable_kind_def_t *const kind =
                    breakable_kind_def(game->city.breakables[breakable].kind);
                const float speed = sqrtf(car->velocity.x * car->velocity.x +
                                          car->velocity.z * car->velocity.z);
                const obb_t self = vehicle_obb(car);
                obb_t post;
                post.cx = (box->min.x + box->max.x) * 0.5f;
                post.cz = (box->min.z + box->max.z) * 0.5f;
                post.fx = 0.0f;
                post.fz = 1.0f;
                post.rx = -1.0f;
                post.rz = 0.0f;
                post.half_w = (box->max.x - box->min.x) * 0.5f;
                post.half_l = (box->max.z - box->min.z) * 0.5f;
                float nx;
                float nz;
                float depth;
                if (speed > kind->break_speed && obb_overlap(&self, &post, &nx, &nz, &depth) &&
                    breakables_knock_down(game, breakable, car->velocity))
                {
                    car->velocity.x *= kind->keep_speed;
                    car->velocity.z *= kind->keep_speed;
                    car->forward_speed *= kind->keep_speed;
                    if (vehicle_driver(game, car) != NULL &&
                        (vehicle_driver(game, car)->flags & ENTITY_FLAG_PLAYER) != 0u)
                    {
                        camera_shake(game, 1.5f);
                    }
                    continue;
                }
            }
            obb_t wall;
            wall.cx = (box->min.x + box->max.x) * 0.5f;
            wall.cz = (box->min.z + box->max.z) * 0.5f;
            wall.fx = 0.0f;
            wall.fz = 1.0f;
            wall.rx = -1.0f;
            wall.rz = 0.0f;
            wall.half_w = (box->max.x - box->min.x) * 0.5f;
            wall.half_l = (box->max.z - box->min.z) * 0.5f;
            const obb_t self = vehicle_obb(car);
            float nx;
            float nz;
            float depth;
            if (!obb_overlap(&self, &wall, &nx, &nz, &depth))
            {
                continue;
            }
            car->position.x += nx * depth;
            car->position.z += nz * depth;
            float cx;
            float cz;
            contact_corner(&self, nx, nz, &cx, &cz);
            bounce(game, car, nx, nz, cx, cz, true);
            any = true;
        }
        if (!any)
        {
            break;
        }
    }
}

static void collide_cars(game_t *const game, entity_t *const car, const int self_index)
{
    const vehicle_def_t *const def = vehicle_def(car->model);
    for (int index = self_index + 1; index < MAX_ENTITIES; ++index)
    {
        entity_t *const other = &game->entities[index];
        if (!entity_is_live(other) || other->kind != ENTITY_KIND_VEHICLE)
        {
            continue;
        }
        const vehicle_def_t *const other_def = vehicle_def(other->model);
        const float dx = other->position.x - car->position.x;
        const float dz = other->position.z - car->position.z;
        const float reach = (def->size.z + other_def->size.z) * 0.5f + 0.5f;
        if (dx * dx + dz * dz > reach * reach)
        {
            continue;
        }
        const obb_t a = vehicle_obb(car);
        const obb_t b = vehicle_obb(other);
        float nx;
        float nz;
        float depth;
        if (!obb_overlap(&a, &b, &nx, &nz, &depth))
        {
            continue;
        }
        /* Push apart by mass, then exchange momentum along the normal. */
        const float total = def->mass + other_def->mass;
        const float share_a = other_def->mass / total;
        const float share_b = def->mass / total;
        car->position.x += nx * depth * share_a;
        car->position.z += nz * depth * share_a;
        other->position.x -= nx * depth * share_b;
        other->position.z -= nz * depth * share_b;

        const float relative =
            (car->velocity.x - other->velocity.x) * nx + (car->velocity.z - other->velocity.z) * nz;
        if (relative >= 0.0f)
        {
            continue;
        }
        const float impulse =
            -(1.0f + 0.2f) * relative / (1.0f / def->mass + 1.0f / other_def->mass);
        car->velocity.x += nx * impulse / def->mass;
        car->velocity.z += nz * impulse / def->mass;
        other->velocity.x -= nx * impulse / other_def->mass;
        other->velocity.z -= nz * impulse / other_def->mass;

        float cx;
        float cz;
        contact_corner(&a, nx, nz, &cx, &cz);
        const float inertia_a = (def->size.x * def->size.x + def->size.z * def->size.z) / 12.0f;
        const float inertia_b =
            (other_def->size.x * other_def->size.x + other_def->size.z * other_def->size.z) / 12.0f;
        const float ja = impulse / def->mass;
        car->yaw_rate += ((cz - car->position.z) * nx * ja - (cx - car->position.x) * nz * ja) /
                         inertia_a * 0.3f;
        const float jb = -impulse / other_def->mass;
        other->yaw_rate +=
            ((cz - other->position.z) * nx * jb - (cx - other->position.x) * nz * jb) / inertia_b *
            0.3f;

        const float speed = -relative;
        const Vector3 point =
        {
            cx, car->position.y + 0.6f, cz
        }
        ;
        if (speed > 2.0f && car->impact_cooldown <= 0.0f)
        {
            car->impact_cooldown = 0.25f;
            other->impact_cooldown = 0.25f;
            audio_play_at(game, speed > 8.0f ? SFX_CRASH : SFX_BUMP, point,
                          fminf(1.0f, speed / 12.0f), 0.1f);
            if (speed > 6.0f)
            {
                particles_sparks(game, point, CLITERAL(Vector3)
                {
                    nx, 0.4f, nz
                }
                , (int)speed);
            }
        }
        if (speed > CAR_CRASH_DAMAGE_SPEED)
        {
            const float damage = (speed - CAR_CRASH_DAMAGE_SPEED) * CAR_CRASH_DAMAGE;
            combat_damage_vehicle(game, car, damage * share_a * 1.4f,
                                  vehicle_driver(game, other) != NULL ? other->occupants[0]
                                                                      : ENTITY_HANDLE_NONE,
                                  point);
            combat_damage_vehicle(
                game, other, damage * share_b * 1.4f,
                vehicle_driver(game, car) != NULL ? car->occupants[0] : ENTITY_HANDLE_NONE, point);
        }
    }
}

static void collide_people(game_t *const game, entity_t *const car)
{
    const vehicle_def_t *const def = vehicle_def(car->model);
    const float reach = def->size.z * 0.5f + 1.0f;
    const float speed =
        sqrtf(car->velocity.x * car->velocity.x + car->velocity.z * car->velocity.z);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const person = &game->entities[index];
        if (!entity_is_live(person) || person->kind != ENTITY_KIND_HUMAN ||
            person->state == HUMAN_STATE_IN_VEHICLE)
        {
            continue;
        }
        const float dx = person->position.x - car->position.x;
        const float dz = person->position.z - car->position.z;
        if (dx * dx + dz * dz > reach * reach || person->position.y > car->position.y + def->size.y)
        {
            continue;
        }
        const obb_t box = vehicle_obb(car);
        const float along = dx * box.fx + dz * box.fz;
        const float side = dx * box.rx + dz * box.rz;
        const float clamp_along = fmaxf(-box.half_l, fminf(box.half_l, along));
        const float clamp_side = fmaxf(-box.half_w, fminf(box.half_w, side));
        const float ex = side - clamp_side;
        const float ez = along - clamp_along;
        float distance = sqrtf(ex * ex + ez * ez);
        if (distance >= HUMAN_RADIUS)
        {
            continue;
        }
        /* Normal from the car toward the person (world space). */
        float nx;
        float nz;
        if (distance > 1.0e-4f)
        {
            nx = (box.rx * ex + box.fx * ez) / distance;
            nz = (box.rz * ex + box.fz * ez) / distance;
        }
        else
        {
            /* Center inside the box: out through the nearest side. */
            const float to_side = box.half_w - fabsf(side);
            const float to_end = box.half_l - fabsf(along);
            if (to_side < to_end)
            {
                const float sign = side < 0.0f ? -1.0f : 1.0f;
                nx = box.rx * sign;
                nz = box.rz * sign;
                distance = -to_side;
            }
            else
            {
                const float sign = along < 0.0f ? -1.0f : 1.0f;
                nx = box.fx * sign;
                nz = box.fz * sign;
                distance = -to_end;
            }
        }
        const float closing = -(car->velocity.x * nx + car->velocity.z * nz) +
                              (person->velocity.x * nx + person->velocity.z * nz);
        if (speed > CAR_HIT_PERSON_SPEED && closing < -CAR_HIT_PERSON_SPEED * 0.6f &&
            person->state == HUMAN_STATE_ACTIVE)
        {
            const float hit_speed = -closing;
            human_knock(game, person,
                        CLITERAL(Vector3)
                        {
                            car->velocity.x * 0.75f + nx * 2.0f,
                                           2.0f + hit_speed * 0.18f,
                                           car->velocity.z * 0.75f + nz * 2.0f
                                           }
                                           );
            const entity_handle_t driver = car->occupants[0];
            combat_damage_human(game, person, hit_speed * hit_speed * 0.18f, driver,
                                person->position, CLITERAL(Vector3)
                                {
                                    nx, 0.0f, nz
                                }
                                , false,
                                DAMAGE_VEHICLE);
            car->velocity.x *= 0.92f;
            car->velocity.z *= 0.92f;
            audio_play_at(game, SFX_THUD, person->position, 0.9f, 0.15f);
        }
        /* Push the person out of the car. */
        const float push = HUMAN_RADIUS - distance;
        person->position.x += nx * push;
        person->position.z += nz * push;
    }
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

static void explode(game_t *const game, entity_t *const car)
{
    car->flags |= ENTITY_FLAG_WRECKED;
    car->burn_timer = 0.0f;
    car->wreck_timer = CAR_WRECK_SECONDS;
    car->paint = CLITERAL(Color)
    {
        34, 30, 28, 255
    }
    ;
    car->flags &= ~ENTITY_FLAG_SIREN;
    const Vector3 center =
    {
        car->position.x, car->position.y + 0.8f, car->position.z
    }
    ;
    entity_t *const killer = entity_from_handle(game, car->last_attacker);
    vehicle_eject_all(game, car);
    combat_explosion(game, center, 7.5f, 140.0f,
                     killer != NULL ? car->last_attacker : ENTITY_HANDLE_NONE);
    car->velocity.x *= 0.3f;
    car->velocity.z *= 0.3f;
    car->yaw_rate += pl_random_float_range(-2.0f, 2.0f);
}

static void update_occupants(game_t *const game, entity_t *const car)
{
    for (int seat = 0; seat <= MAX_SEATS; ++seat)
    {
        entity_t *const person = entity_from_handle(game, car->occupants[seat]);
        if (person == NULL)
        {
            car->occupants[seat] = ENTITY_HANDLE_NONE;
            continue;
        }
        if (person->state != HUMAN_STATE_IN_VEHICLE)
        {
            car->occupants[seat] = ENTITY_HANDLE_NONE;
            continue;
        }
        person->prev_position = person->position;
        person->prev_yaw = person->yaw;
        person->position = car->position;
        person->position.y = car->position.y + 0.4f;
        if (!person->aiming)
        {
            person->yaw = car->yaw;   /* leaning out: yaw is where they aim */
        }
        person->velocity = car->velocity;
    }
}

void vehicle_effects(game_t *const game, const entity_t *const car)
{
    const vehicle_def_t *const def = vehicle_def(car->model);
    if ((car->flags & ENTITY_FLAG_WRECKED) != 0u)
    {
        if (GetRandomValue(0, 9) == 0)
        {
            particles_smoke(
                game, CLITERAL(Vector3)
                {
                    car->position.x, car->position.y + 1.2f, car->position.z
                }
                ,
                0.9f, 1.2f);
        }
        return;
    }
    if (car->burn_timer > 0.0f)
    {
        const Vector3 hood =
        {
            car->position.x + sinf(car->yaw) * def->size.z * 0.3f,
                               car->position.y + def->size.y * 0.7f,
                               car->position.z + cosf(car->yaw) * def->size.z * 0.3f
                               }
                               ;
        if (GetRandomValue(0, 1) == 0)
        {
            particles_fire(game, hood, 0.9f);
        }
        if (GetRandomValue(0, 4) == 0)
        {
            particles_smoke(game, hood, 0.9f, 1.4f);
        }
        return;
    }
    if ((car->health < car->max_health * 0.35f || car->engine_health < 0.60f) &&
        GetRandomValue(0, 5) == 0)
    {
        const Vector3 hood =
        {
            car->position.x + sinf(car->yaw) * def->size.z * 0.35f,
                               car->position.y + def->size.y * 0.7f,
                               car->position.z + cosf(car->yaw) * def->size.z * 0.35f
                               }
                               ;
        const bool critical = car->health < car->max_health * 0.15f || car->engine_health < 0.25f;
        particles_smoke(game, hood, critical ? 0.8f : 0.35f, 0.8f);
    }
}

void vehicle_update_all(game_t *const game, const float dt)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const car = &game->entities[index];
        if (!entity_is_live(car) || car->kind != ENTITY_KIND_VEHICLE)
        {
            continue;
        }
        const vehicle_def_t *const def = vehicle_def(car->model);
        car->prev_position = car->position;
        car->prev_yaw = car->yaw;
        car->impact_cooldown -= dt;
        car->hit_flash -= dt;
        car->siren_phase += dt;
        if (car->horn_timer > 0.0f)
        {
            car->horn_timer -= dt;
        }

        /* Nobody at the wheel: the parking brake stops it in a few meters
         * (police unloading at speed must not roll into the suspect). */
        if (vehicle_driver(game, car) == NULL)
        {
            car->ctl_throttle = 0.0f;
            car->ctl_steer = 0.0f;
            car->ctl_brake = 0.8f;
            car->ctl_handbrake = false;
        }

        apply_controls(car, def, dt);
        car->position.x += car->velocity.x * dt;
        car->position.z += car->velocity.z * dt;
        const float ground = city_base_height(car->position.x, car->position.z);
        car->position.y += (ground - car->position.y) * (1.0f - expf(-14.0f * dt));

        collide_city(game, car);
        collide_cars(game, car, index);
        collide_people(game, car);
        update_occupants(game, car);

        /* Damage effects. */
        if ((car->flags & ENTITY_FLAG_WRECKED) != 0u)
        {
            car->wreck_timer -= dt;
            vehicle_effects(game, car);
            continue;
        }
        if (car->burn_timer > 0.0f)
        {
            car->burn_timer -= dt;
            vehicle_effects(game, car);
            if (car->burn_timer <= 0.0f)
            {
                explode(game, car);
            }
            continue;
        }
        vehicle_effects(game, car);
        if (car->health <= 0.0f)
        {
            vehicle_ignite(game, car);
        }

        /* Off the island (should not happen with the sea wall). */
        if (!city_on_land(car->position.x, car->position.z))
        {
            vehicle_ignite(game, car);
        }
    }
}
