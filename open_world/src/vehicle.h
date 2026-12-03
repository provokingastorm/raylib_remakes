/*
 * vehicle.h
 * ----------------------------------------------------------------------------
 * Cars: the models, arcade physics, collisions, damage, fire and getting in
 * and out.
 *
 * Physics (one step)
 *   The velocity is split into a forward and a sideways part.  The engine,
 *   brakes and drag act on the forward part; tire grip bleeds the sideways
 *   part away (much less of it with the handbrake on, which is what makes
 *   the car slide).  The yaw rate comes from a bicycle model:
 *       yaw_rate = -forward_speed / wheelbase * tan(steer angle)
 *   with less steering lock at speed.  Steering right (+1) turns toward
 *   the car's right, which lowers the yaw (see config.h).
 *
 * Collisions are 2D: a car is an oriented box in XZ.  Against the city's
 * axis aligned boxes and against other cars it is a separating axis test;
 * the push out comes with a bounce, a spin from where the corner hit, and
 * damage above CAR_CRASH_DAMAGE_SPEED.  People in the way are shoved
 * aside, or knocked flying when the car is moving fast enough.
 *
 * Who drives
 *   The player (player.c) or an NPC driver (traffic.c) writes the ctl_*
 *   fields; vehicle_update_all applies them.  An empty car rolls to a stop.
 * ----------------------------------------------------------------------------
 */

#ifndef VEHICLE_H
#define VEHICLE_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"

typedef struct vehicle_def_s
{
    const char *name;
    Vector3 size; /* width (x), height (y), length (z)         */
    float wheelbase;
    float mass;
    float top_speed;    /* m/s                                       */
    float acceleration; /* m/s^2 from rest                           */
    float reverse_speed;
    float grip; /* sideways velocity decay rate              */
    float health;
    int seats;         /* including the driver                      */
    float cabin_front; /* cabin span as fractions of the length,    */
    float cabin_back;  /*   +0.5 = nose, -0.5 = tail                */
    float body_height; /* fraction of the height that is body       */
    Color paints[4];
}
vehicle_def_t;

const vehicle_def_t *vehicle_def(vehicle_model_t model);

/* Spawns an empty car on the ground.  `paint` alpha 0 = pick from the
 * model's palette. */
entity_t *vehicle_spawn(game_t *game, vehicle_model_t model, Vector3 position, float yaw,
                        Color paint);

/* Physics, collisions, damage and occupants for every vehicle. */
void vehicle_update_all(game_t *game, float delta_seconds);

/* Seats a person (seat 0 drives).  False when the seat is taken. */
bool vehicle_enter(game_t *game, entity_t *vehicle, entity_t *person, int seat);

/* Puts a person back on foot beside the car.  A fast exit is a tumble. */
void vehicle_exit(game_t *game, entity_t *person);

/* Whether an occupant has a clear spot to leave the vehicle safely. */
bool vehicle_exit_available(game_t *game, const entity_t *person);

/* Everybody out (the car is burning). */
void vehicle_eject_all(game_t *game, entity_t *vehicle);

/* Driver (seat 0) or NULL. */
entity_t *vehicle_driver(game_t *game, const entity_t *vehicle);

/* First free seat, or -1. */
int vehicle_free_seat(const game_t *game, const entity_t *vehicle, bool include_driver);

/* Number of people inside. */
int vehicle_occupant_count(const game_t *game, const entity_t *vehicle);

/* Distance from a point to the car's footprint (0 inside). */
float vehicle_distance_to(const entity_t *vehicle, Vector3 point);

/* Ray vs the car's oriented box.  On a hit writes the distance and normal. */
bool vehicle_ray_hit(const entity_t *vehicle, Vector3 origin, Vector3 dir, float max_distance,
                     float *out_distance, Vector3 *out_normal);

/* Usable (not wrecked, burning, or stalled from engine damage). */
bool vehicle_is_drivable(const entity_t *vehicle);

/* Model speed adjusted for engine condition. */
float vehicle_effective_top_speed(const entity_t *vehicle);

/* Starts the burn that ends in an explosion. */
void vehicle_ignite(game_t *game, entity_t *vehicle);

/* Smoke and flames for a damaged, burning or wrecked car (one step's
 * worth).  The host calls it from vehicle_update_all; a co-op client calls
 * it for the cars it mirrors. */
void vehicle_effects(game_t *game, const entity_t *car);

#endif /* VEHICLE_H */
