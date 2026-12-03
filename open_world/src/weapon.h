/*
 * weapon.h
 * ----------------------------------------------------------------------------
 * Guns and grenades.
 *
 * Every person carries a magazine and a reserve count per weapon.  Firing is
 * hitscan from the muzzle toward the shooter's ctl_aim_point, with a spread
 * cone that grows while firing ("bloom"), when moving and when shooting from
 * the hip, and shrinks back over time.  Shotguns fire several pellets.  The
 * player aims at whatever is under the crosshair (player.c works that out),
 * so the bullet really comes from the gun and cover between the gun and the
 * target matters.
 *
 * Grenades are thrown as projectiles (world.c) and blow up on a fuse.
 * ----------------------------------------------------------------------------
 */

#ifndef WEAPON_H
#define WEAPON_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"

typedef struct weapon_def_s
{
    const char *name;
    float damage; /* per pellet                               */
    int pellets;
    float fire_interval; /* seconds between shots                    */
    int mag_size;
    float reload_seconds;
    float spread_hip; /* radians, half angle                      */
    float spread_aim;
    float spread_per_shot; /* bloom added per shot                     */
    float spread_max;
    float spread_recover; /* radians per second                       */
    float range;
    bool automatic;
    float noise_radius;
    float kick;     /* camera shake for the player              */
    int price;      /* at Calder Hardware, 0 = not for sale     */
    int ammo_price; /* per pack                                 */
    int ammo_pack;
    int max_reserve;
    Color tracer;
}
weapon_def_t;

const weapon_def_t *weapon_def(weapon_id_t weapon);

/* Timers, reloading and firing from the person's ctl_* fields. */
void weapon_update(game_t *game, entity_t *person, float delta_seconds);

void weapon_start_reload(game_t *game, entity_t *person);

/* Switches to a weapon the person owns and has ammo for. */
bool weapon_select(game_t *game, entity_t *person, weapon_id_t weapon);

/* Next / previous usable weapon. */
void weapon_cycle(game_t *game, entity_t *person, int direction);

/* Adds a weapon (if new) and rounds to its reserve. */
void weapon_give(entity_t *person, weapon_id_t weapon, int rounds);

/* Rounds in the magazine plus the reserve. */
int weapon_total_ammo(const entity_t *person, weapon_id_t weapon);

/* Where bullets leave the gun. */
Vector3 weapon_muzzle(const entity_t *person);

/* Shooting from cars: only one-handed guns fit out of a window. */
bool weapon_fits_car(weapon_id_t weapon);

/* A seated shooter's window and gun muzzle, toward ctl_aim_point.  The
 * driver and the back left seat use the left window, the others the right.
 * `interpolated` places them on the drawn car rather than the simulated
 * one.  False when the person is not in a car. */
bool weapon_window(const game_t *game, const entity_t *person, bool interpolated,
                   Vector3 *window, Vector3 *muzzle);

#endif /* WEAPON_H */
