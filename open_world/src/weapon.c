/*
 * weapon.c
 * ----------------------------------------------------------------------------
 * Weapon table, firing, reloading and switching (see weapon.h).
 * ----------------------------------------------------------------------------
 */

#include "weapon.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"

#include "audio.h"
#include "combat.h"
#include "breakables.h"
#include "game.h"
#include "netgame.h"
#include "human.h"
#include "particles.h"
#include "vehicle.h"
#include "world.h"

#define CAR_SHOT_SPEED_CAP 30.0f      /* m/s: spread stops growing here    */
#define CAR_SHOT_SPREAD 0.05f         /* radians added at that speed       */
#define CAR_SHOT_DRIVER_SPREAD 0.015f /* steering with the other hand      */

static const weapon_def_t weapon_defs[WEAPON_COUNT] =
{
    [WEAPON_NONE] =
    {
        "Fists", 0.0f, 0,     1.0f, 0,    0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                      0.0f,    0.0f, false, 0.0f, 0.0f, 0,    0,    0,    0,
                      {
                          0, 0, 0, 0
                      }
                      }
                      ,
    [WEAPON_PISTOL] =
    {
        "Kestrel 9", 24.0f,  1,      0.22f,  12,
                        1.2f,        0.035f, 0.006f, 0.022f, 0.09f,
                        0.20f,       90.0f,  false,  50.0f,  1.2f,
                        0,           60,     36,     240,
                        {
                            255, 230, 160, 255
                        }
                        }
                        ,
    [WEAPON_SMG] =
    {
        "Wasp SMG", 15.0f, 1,      0.075f, 30,
                     1.6f,       0.06f, 0.025f, 0.010f, 0.11f,
                     0.22f,      65.0f, true,   55.0f,  0.8f,
                     900,        120,   90,     360,
                     {
                         255, 220, 140, 255
                     }
                     }
                     ,
    [WEAPON_SHOTGUN] =
    {
        "Breaker 12", 13.0f, 8,      0.85f, 6,
                         2.2f,         0.10f, 0.075f, 0.02f, 0.14f,
                         0.25f,        38.0f, false,  65.0f, 3.0f,
                         1400,         140,   18,     72,
                         {
                             255, 200, 120, 255
                         }
                         }
                         ,
    [WEAPON_RIFLE] =
    {
        "Lancer AR", 30.0f,  1,      0.11f,  25,
                       1.9f,        0.045f, 0.004f, 0.012f, 0.08f,
                       0.20f,       130.0f, true,   70.0f,  1.4f,
                       2600,        200,    75,     300,
                       {
                           255, 240, 190, 255
                       }
                       }
                       ,
    [WEAPON_GRENADE] =
    {
        "Grenade", 160.0f, 1,    0.9f, 1,     0.0f,          0.0f,
                         0.0f,      0.0f,   0.0f, 0.0f, 30.0f, false,         0.0f,
                         0.0f,      0,      300,  3,    10,
                         {
                             0, 0, 0, 0
                         }
                         }
                         ,
}
;

const weapon_def_t *weapon_def(const weapon_id_t weapon)
{
    const int index = (weapon >= 0 && weapon < WEAPON_COUNT) ? (int)weapon : 0;
    return &weapon_defs[index];
}

/* ========================================================================== */
/* Ammo bookkeeping                                                           */
/* ========================================================================== */

int weapon_total_ammo(const entity_t *const person, const weapon_id_t weapon)
{
    if (weapon == WEAPON_GRENADE)
    {
        return person->mag[weapon];
    }
    return person->mag[weapon] + person->reserve[weapon];
}

void weapon_give(entity_t *const person, const weapon_id_t weapon, const int rounds)
{
    const weapon_def_t *const def = weapon_def(weapon);
    person->owned[weapon] = true;
    if (weapon == WEAPON_GRENADE)
    {
        person->mag[weapon] += rounds;
        if (person->mag[weapon] > def->max_reserve)
        {
            person->mag[weapon] = def->max_reserve;
        }
        return;
    }
    person->reserve[weapon] += rounds;
    if (person->reserve[weapon] > def->max_reserve)
    {
        person->reserve[weapon] = def->max_reserve;
    }
}

static bool usable(const entity_t *const person, const weapon_id_t weapon)
{
    if (!person->owned[weapon])
    {
        return false;
    }
    if (weapon == WEAPON_NONE || weapon == WEAPON_PISTOL)
    {
        return true; /* the pistol always has a few rounds on the house */
    }
    return weapon_total_ammo(person, weapon) > 0;
}

bool weapon_select(game_t *const game, entity_t *const person, const weapon_id_t weapon)
{
    if (weapon < 0 || weapon >= WEAPON_COUNT || !usable(person, weapon) || person->weapon == weapon)
    {
        return false;
    }
    person->weapon = weapon;
    person->reload_timer = 0.0f;
    person->fire_cooldown = 0.25f;
    audio_play_at(game, SFX_SWITCH, person->position, 0.6f, 0.05f);
    return true;
}

void weapon_cycle(game_t *const game, entity_t *const person, const int direction)
{
    int weapon = (int)person->weapon;
    for (int step = 0; step < WEAPON_COUNT; ++step)
    {
        weapon = (weapon + direction + WEAPON_COUNT) % WEAPON_COUNT;
        if (weapon == WEAPON_NONE)
        {
            continue;
        }
        if (usable(person, (weapon_id_t)weapon))
        {
            weapon_select(game, person, (weapon_id_t)weapon);
            return;
        }
    }
}

void weapon_start_reload(game_t *const game, entity_t *const person)
{
    const weapon_def_t *const def = weapon_def(person->weapon);
    if (person->weapon == WEAPON_NONE || person->weapon == WEAPON_GRENADE ||
        person->reload_timer > 0.0f || person->mag[person->weapon] >= def->mag_size)
    {
        return;
    }
    if (person->reserve[person->weapon] <= 0 && !person->infinite_ammo)
    {
        if (person->weapon != WEAPON_PISTOL)
        {
            return;
        }
        /* The pistol never runs completely dry. */
        person->reserve[WEAPON_PISTOL] = def->mag_size;
    }
    person->reload_timer = def->reload_seconds;
    audio_play_at(game, SFX_RELOAD, person->position, 0.7f, 0.05f);
}

static void finish_reload(entity_t *const person)
{
    const weapon_def_t *const def = weapon_def(person->weapon);
    const int need = def->mag_size - person->mag[person->weapon];
    if (person->infinite_ammo)
    {
        person->mag[person->weapon] = def->mag_size;
        return;
    }
    const int take =
        need < person->reserve[person->weapon] ? need : person->reserve[person->weapon];
    person->mag[person->weapon] += take;
    person->reserve[person->weapon] -= take;
}

/* ========================================================================== */
/* Firing                                                                     */
/* ========================================================================== */

Vector3 weapon_muzzle(const entity_t *const person)
{
    const Vector3 forward = yaw_forward(person->yaw);
    const Vector3 right = yaw_right(person->yaw);
    const float height = human_height(person) * 0.76f;
    return CLITERAL(Vector3)
    {
        person->position.x + forward.x * 0.62f + right.x * 0.18f,
                              person->position.y + height,
                              person->position.z + forward.z * 0.62f + right.z * 0.18f
                              }
                              ;
}

bool weapon_fits_car(const weapon_id_t weapon)
{
    return weapon == WEAPON_PISTOL || weapon == WEAPON_SMG;
}

bool weapon_window(const game_t *const game, const entity_t *const person,
                   const bool interpolated, Vector3 *const window, Vector3 *const muzzle)
{
    const entity_t *const car = person->state == HUMAN_STATE_IN_VEHICLE
                                    ? entity_from_handle_const(game, person->vehicle)
                                    : NULL;
    if (car == NULL)
    {
        return false;
    }
    const vehicle_def_t *const def = vehicle_def(car->model);
    const Vector3 center = interpolated ? entity_lerp_position(car, game->alpha) : car->position;
    const float yaw = interpolated ? entity_lerp_yaw(car, game->alpha) : car->yaw;
    const Vector3 forward = yaw_forward(yaw);
    const Vector3 right = yaw_right(yaw);
    /* Traffic keeps right, so the driver sits on the left. */
    const float side = (person->seat % 2 == 0) ? -1.0f : 1.0f;
    const float along = (person->seat < 2 ? 0.05f : -0.22f) * def->size.z;
    const float out = def->size.x * 0.5f + 0.12f;
    const float up = def->size.y * 0.82f;
    *window = CLITERAL(Vector3){ center.x + forward.x * along + right.x * side * out,
                                 center.y + up,
                                 center.z + forward.z * along + right.z * side * out };
    /* Shots go to the exact aim point; drawing uses the aim yaw and pitch,
     * which co-op snapshots carry. */
    Vector3 to = { person->ctl_aim_point.x - window->x, person->ctl_aim_point.y - window->y,
                   person->ctl_aim_point.z - window->z };
    if (interpolated)
    {
        const float aim_yaw = entity_lerp_yaw(person, game->alpha);
        to = CLITERAL(Vector3){ sinf(aim_yaw) * cosf(person->aim_pitch), sinf(person->aim_pitch),
                                cosf(aim_yaw) * cosf(person->aim_pitch) };
    }
    float length = sqrtf(to.x * to.x + to.y * to.y + to.z * to.z);
    if (length < 0.1f)
    {
        to = CLITERAL(Vector3){ right.x * side, 0.0f, right.z * side };
        length = 1.0f;
    }
    /* An arm's length out of the window, toward the target. */
    const float reach = 0.55f / length;
    *muzzle = CLITERAL(Vector3){ window->x + to.x * reach, window->y + to.y * reach,
                                 window->z + to.z * reach };
    return true;
}

/* A direction inside a cone of `half_angle` around `dir`. */
static Vector3 scatter(const Vector3 dir, const float half_angle)
{
    if (half_angle <= 0.0f)
    {
        return dir;
    }
    /* Build a basis around dir. */
    Vector3 up =
    {
        0.0f, 1.0f, 0.0f
    }
    ;
    if (fabsf(dir.y) > 0.95f)
    {
        up = CLITERAL(Vector3)
        {
            1.0f, 0.0f, 0.0f
        }
        ;
    }
    Vector3 side =
    {
        dir.y * up.z - dir.z * up.y, dir.z * up.x - dir.x * up.z,
                     dir.x * up.y - dir.y * up.x
                     }
                     ;
    float length = sqrtf(side.x * side.x + side.y * side.y + side.z * side.z);
    side = CLITERAL(Vector3)
    {
        side.x / length, side.y / length, side.z / length
    }
    ;
    const Vector3 lift =
    {
        side.y * dir.z - side.z * dir.y, side.z * dir.x - side.x * dir.z,
                           side.x * dir.y - side.y * dir.x
                           }
                           ;
    /* Uniform-ish disc sample. */
    const float angle = pl_random_float_range(0.0f, 2.0f * PI);
    const float radius = sqrtf(pl_random_float_range(0.0f, 1.0f)) * tanf(half_angle);
    Vector3 result =
    {
        dir.x + (side.x * cosf(angle) + lift.x * sinf(angle)) * radius,
                       dir.y + (side.y * cosf(angle) + lift.y * sinf(angle)) * radius,
                       dir.z + (side.z * cosf(angle) + lift.z * sinf(angle)) * radius
                       }
                       ;
    length = sqrtf(result.x * result.x + result.y * result.y + result.z * result.z);
    return CLITERAL(Vector3)
    {
        result.x / length, result.y / length, result.z / length
    }
    ;
}

static void fire_bullets(game_t *const game, entity_t *const shooter, const weapon_def_t *const def)
{
    const bool is_player = (shooter->flags & ENTITY_FLAG_PLAYER) != 0u;
    Vector3 window;
    Vector3 muzzle;
    const bool from_car = weapon_window(game, shooter, false, &window, &muzzle);
    if (!from_car)
    {
        muzzle = weapon_muzzle(shooter);
    }
    Vector3 dir =
    {
        shooter->ctl_aim_point.x - muzzle.x, shooter->ctl_aim_point.y - muzzle.y,
                    shooter->ctl_aim_point.z - muzzle.z
                    }
                    ;
    float length = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (length < 0.05f)
    {
        dir = yaw_forward(shooter->yaw);
        length = 1.0f;
    }
    else
    {
        dir = CLITERAL(Vector3)
        {
            dir.x / length, dir.y / length, dir.z / length
        }
        ;
    }

    float spread = (shooter->aiming ? def->spread_aim : def->spread_hip) + shooter->spread;
    if (shooter->move_speed > 3.0f)
    {
        spread += 0.02f;
    }
    if (shooter->crouching)
    {
        spread *= 0.75f;
    }
    if (from_car)
    {
        /* A moving car spoils the aim; the driver also has one hand on
         * the wheel. */
        const entity_t *const car = entity_from_handle_const(game, shooter->vehicle);
        const float speed = car != NULL ? fabsf(car->forward_speed) : 0.0f;
        spread += fminf(speed, CAR_SHOT_SPEED_CAP) / CAR_SHOT_SPEED_CAP * CAR_SHOT_SPREAD;
        if (shooter->seat == 0)
        {
            spread += CAR_SHOT_DRIVER_SPREAD;
        }
    }
    if (!is_player)
    {
        spread = spread * 1.3f / fmaxf(0.3f, shooter->accuracy);
    }

    bool hit_anyone = false;
    bool killed_anyone = false;
    bool headshot_any = false;
    for (int pellet = 0; pellet < def->pellets; ++pellet)
    {
        const Vector3 shot = scatter(dir, def->pellets > 1 ? def->spread_hip : spread);
        const Vector3 shot_dir = def->pellets > 1 ? scatter(shot, spread * 0.3f) : shot;
        const combat_hit_t hit = combat_raycast(game, muzzle, shot_dir, def->range, shooter);
        const Vector3 end = hit.hit ? hit.point
                                    : CLITERAL(Vector3)
                                    {
                                        muzzle.x + shot_dir.x * def->range,
                                                         muzzle.y + shot_dir.y * def->range,
                                                         muzzle.z + shot_dir.z * def->range
                                                         }
                                                         ;
        if (pellet == 0 || pellet % 3 == 0)
        {
            particles_tracer(game, muzzle, end, def->tracer);
        }
        if (!hit.hit)
        {
            continue;
        }
        /* Damage falls off over the last 40% of the range. */
        float damage = def->damage;
        const float falloff_start = def->range * 0.6f;
        if (hit.distance > falloff_start)
        {
            damage *= 1.0f - 0.5f * (hit.distance - falloff_start) / (def->range - falloff_start);
        }
        if (hit.entity == NULL)
        {
            particles_impact(game, hit.point, hit.normal, false);
            const int breakable = breakables_from_box(game, hit.box);
            if (breakable >= 0 &&
                game->city.breakables[breakable].kind == BREAKABLE_TRAFFIC_LIGHT)
            {
                breakables_knock_down(game, breakable, shot_dir);
            }
            continue;
        }
        if (hit.entity->kind == ENTITY_KIND_HUMAN)
        {
            if (!is_player && (hit.entity->flags & ENTITY_FLAG_PLAYER) != 0u)
            {
                damage *= ENEMY_DAMAGE_SCALE;
            }
            if (hit.headshot)
            {
                damage *= HEADSHOT_MULTIPLIER;
            }
            const bool was_alive = human_alive(hit.entity);
            particles_impact(game, hit.point, hit.normal, true);
            combat_damage_human(game, hit.entity, damage, entity_get_handle(game, shooter),
                                hit.point, shot_dir, hit.headshot, DAMAGE_BULLET);
            hit_anyone = true;
            headshot_any = headshot_any || hit.headshot;
            killed_anyone = killed_anyone || (was_alive && !human_alive(hit.entity));
        }
        else if (hit.entity->kind == ENTITY_KIND_VEHICLE)
        {
            particles_impact(game, hit.point, hit.normal, false);
            particles_sparks(game, hit.point, hit.normal, 3);
            /* NPC fire is mostly aimed at people; stray rounds should not
             * torch every car on the street. */
            combat_damage_vehicle(game, hit.entity, damage * (is_player ? 0.55f : 0.25f),
                                  entity_get_handle(game, shooter), hit.point);
            if (pl_random_chance(0.25f))
            {
                audio_play_at(game, SFX_RICOCHET, hit.point, 0.5f, 0.2f);
            }
        }
    }

    if (is_player)
    {
        game->progress.shots += 1;
        if (hit_anyone)
        {
            game->progress.hits += 1;
            netgame_hit_marker(game, shooter, killed_anyone, headshot_any);
        }
        if (game_slot_of(game, shooter) == game->local_slot)
        {
            camera_shake(game, def->kick);
        }
    }
    particles_muzzle(game, muzzle, dir);
    particles_shell(game, muzzle, yaw_right(shooter->yaw));
    shooter->muzzle_timer = 0.06f;
    shooter->recoil = 1.0f;
    combat_gunfire(game, shooter, muzzle, def->noise_radius);

    sfx_id_t sound = SFX_PISTOL;
    switch (shooter->weapon)
    {
    case WEAPON_SMG:
        sound = SFX_SMG;
        break;
    case WEAPON_SHOTGUN:
        sound = SFX_SHOTGUN;
        break;
    case WEAPON_RIFLE:
        sound = SFX_RIFLE;
        break;
    default:
        sound = SFX_PISTOL;
        break;
    }
    audio_play_at(game, sound, muzzle, is_player ? 0.9f : 0.75f, 0.06f);
}

static void throw_grenade(game_t *const game, entity_t *const thrower)
{
    const Vector3 hand = weapon_muzzle(thrower);
    Vector3 dir =
    {
        thrower->ctl_aim_point.x - hand.x, thrower->ctl_aim_point.y - hand.y,
                    thrower->ctl_aim_point.z - hand.z
                    }
                    ;
    const float length = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (length < 0.1f)
    {
        dir = yaw_forward(thrower->yaw);
    }
    else
    {
        dir = CLITERAL(Vector3)
        {
            dir.x / length, dir.y / length, dir.z / length
        }
        ;
    }
    /* Lob it: more speed for farther targets, always some arc. */
    const float speed = fminf(20.0f, 8.0f + length * 0.45f);
    const Vector3 velocity =
    {
        dir.x * speed + thrower->velocity.x * 0.5f, dir.y * speed + 4.5f,
                               dir.z * speed + thrower->velocity.z * 0.5f
                               }
                               ;
    world_throw_grenade(game, thrower, hand, velocity);
    audio_play_at(game, SFX_THROW, hand, 0.6f, 0.1f);
}

void weapon_update(game_t *const game, entity_t *const person, const float dt)
{
    const weapon_def_t *const def = weapon_def(person->weapon);
    person->fire_cooldown -= dt;
    person->muzzle_timer -= dt;
    person->recoil = fmaxf(0.0f, person->recoil - dt * 8.0f);
    person->spread = fmaxf(0.0f, person->spread - def->spread_recover * dt);

    if (person->reload_timer > 0.0f)
    {
        person->reload_timer -= dt;
        if (person->reload_timer <= 0.0f)
        {
            person->reload_timer = 0.0f;
            finish_reload(person);
        }
        person->ctl_fire_pressed = false;
        return;
    }

    if (person->weapon == WEAPON_NONE)
    {
        person->ctl_fire_pressed = false;
        return;
    }

    const bool is_player = (person->flags & ENTITY_FLAG_PLAYER) != 0u;
    const bool wants = (def->automatic || !is_player) ? person->ctl_fire : person->ctl_fire_pressed;
    person->ctl_fire_pressed = false;
    if (!wants || person->fire_cooldown > 0.0f)
    {
        return;
    }

    if (person->weapon == WEAPON_GRENADE)
    {
        if (person->mag[WEAPON_GRENADE] <= 0)
        {
            weapon_cycle(game, person, -1);
            return;
        }
        person->mag[WEAPON_GRENADE] -= 1;
        person->fire_cooldown = def->fire_interval;
        throw_grenade(game, person);
        if (person->mag[WEAPON_GRENADE] <= 0 && !person->infinite_ammo)
        {
            weapon_cycle(game, person, -1);
        }
        return;
    }

    if (person->mag[person->weapon] <= 0)
    {
        if (person->reserve[person->weapon] > 0 || person->infinite_ammo ||
            person->weapon == WEAPON_PISTOL)
        {
            weapon_start_reload(game, person);
        }
        else
        {
            audio_play_at(game, SFX_EMPTY, person->position, 0.6f, 0.0f);
            person->fire_cooldown = 0.3f;
            if (is_player)
            {
                weapon_cycle(game, person, -1);
            }
        }
        return;
    }

    person->mag[person->weapon] -= 1;
    person->fire_cooldown = def->fire_interval;
    person->spread = fminf(def->spread_max, person->spread + def->spread_per_shot);
    fire_bullets(game, person, def);

    if (person->mag[person->weapon] <= 0 &&
        (person->reserve[person->weapon] > 0 || person->infinite_ammo ||
         person->weapon == WEAPON_PISTOL))
    {
        weapon_start_reload(game, person);
    }
}
