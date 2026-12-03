/*
 * player.c
 * ----------------------------------------------------------------------------
 * Player controls, interactions, loadout and the autopilot (see player.h).
 * ----------------------------------------------------------------------------
 */

#include "player.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "petelib_random.h"

#include "ai.h"
#include "audio.h"
#include "combat.h"
#include "game.h"
#include "heat.h"
#include "human.h"
#include "interior.h"
#include "mission.h"
#include "roads.h"
#include "traffic.h"
#include "turf.h"
#include "vehicle.h"
#include "weapon.h"

static void clear_controls(entity_t *player);

#define CONTACT_RADIUS 2.6f
#define SHOP_RADIUS 2.6f
#define CAR_REACH 1.7f /* meters from the car's side            */
#define AIM_RANGE 300.0f

/* ========================================================================== */
/* Spawning and loadout                                                       */
/* ========================================================================== */

void player_store_loadout(game_t *const game, const int slot)
{
    player_slot_t *const seat = &game->players[slot];
    const entity_t *const player = entity_from_handle_const(game, seat->entity);
    if (player == NULL)
    {
        return;
    }
    for (int weapon = 0; weapon < WEAPON_COUNT; ++weapon)
    {
        seat->owned[weapon] = player->owned[weapon];
        seat->ammo[weapon] = weapon_total_ammo(player, (weapon_id_t)weapon);
    }
    seat->armor = player->armor;
    if (slot == 0)
    {
        memcpy(game->progress.owned, seat->owned, sizeof(seat->owned));
        memcpy(game->progress.ammo, seat->ammo, sizeof(seat->ammo));
        game->progress.armor = seat->armor;
    }
}

void player_slot_reset_loadout(game_t *const game, const int slot)
{
    player_slot_t *const seat = &game->players[slot];
    memcpy(seat->owned, game->progress.owned, sizeof(seat->owned));
    memcpy(seat->ammo, game->progress.ammo, sizeof(seat->ammo));
    seat->armor = slot == 0 ? game->progress.armor : 0.0f;
}

void player_apply_loadout(game_t *const game, const int slot, entity_t *const player)
{
    const player_slot_t *const seat = &game->players[slot];
    for (int weapon = 0; weapon < WEAPON_COUNT; ++weapon)
    {
        player->owned[weapon] = seat->owned[weapon];
        player->mag[weapon] = 0;
        player->reserve[weapon] = 0;
        if (!player->owned[weapon])
        {
            continue;
        }
        const weapon_def_t *const def = weapon_def((weapon_id_t)weapon);
        const int total = seat->ammo[weapon];
        if (weapon == WEAPON_GRENADE)
        {
            player->mag[weapon] = total;
            continue;
        }
        player->mag[weapon] = total < def->mag_size ? total : def->mag_size;
        player->reserve[weapon] = total - player->mag[weapon];
    }
    player->owned[WEAPON_NONE] = true;
    player->owned[WEAPON_PISTOL] = true;
    if (player->mag[WEAPON_PISTOL] == 0)
    {
        player->mag[WEAPON_PISTOL] = weapon_def(WEAPON_PISTOL)->mag_size;
    }
    player->armor = seat->armor;
    player->weapon = WEAPON_PISTOL;
}

entity_t *player_spawn(game_t *const game, const int slot, const Vector3 position, const float yaw)
{
    entity_t *const player = human_spawn(game, FACTION_PLAYER, position, yaw);
    if (player == NULL)
    {
        return NULL;
    }
    player_slot_t *const seat = &game->players[slot];
    player->flags |= ENTITY_FLAG_PLAYER;
    if (slot > 0)
    {
        player->shirt = seat->color;
    }
    else
    {
        seat->color = player->shirt;
    }
    player_apply_loadout(game, slot, player);
    seat->entity = entity_get_handle(game, player);
    if (slot == game->local_slot)
    {
        game->player = seat->entity;
    }
    return player;
}

/* ========================================================================== */
/* Interactions                                                               */
/* ========================================================================== */

static float flat_distance(const Vector3 a, const Vector3 b)
{
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return sqrtf(dx * dx + dz * dz);
}

static entity_t *nearest_car(game_t *const game, const entity_t *const player)
{
    entity_t *best = NULL;
    float best_distance = CAR_REACH;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const car = &game->entities[index];
        if (!entity_is_live(car) || car->kind != ENTITY_KIND_VEHICLE || !vehicle_is_drivable(car) ||
            (car->flags & ENTITY_FLAG_LOCKED) != 0u)
        {
            continue;
        }
        const float distance = vehicle_distance_to(car, player->position);
        if (distance < best_distance)
        {
            best_distance = distance;
            best = car;
        }
    }
    return best;
}

static bool near_spot(const game_t *const game, const entity_t *const player, const spot_t spot,
                      const float radius)
{
    return game->city.spot_valid[spot] &&
           flat_distance(player->position, game->city.spots[spot]) < radius;
}

interaction_t player_interaction(game_t *const game, char *const prompt, const int prompt_size)
{
    return player_interaction_for(game, game_player_const(game), prompt, prompt_size);
}

interaction_t player_interaction_for(game_t *const game, const entity_t *const player,
                                     char *const prompt, const int prompt_size)
{
    if (prompt_size > 0)
    {
        prompt[0] = '\0';
    }
    if (player == NULL || !human_alive(player))
    {
        return INTERACTION_NONE;
    }
    if (player->vehicle_action != PLAYER_VEHICLE_ACTION_NONE)
    {
        const char *const action_text =
            player->vehicle_action == PLAYER_VEHICLE_ACTION_ENTER_APPROACH
                ? "Approaching door, move to cancel"
                : (player->vehicle_action == PLAYER_VEHICLE_ACTION_ENTER_SEAT
                       ? "Getting in, move to cancel"
                       : "Getting out");
        snprintf(prompt, (size_t)prompt_size, "%s", action_text);
        return INTERACTION_PROGRESS;
    }
    if (player->state == HUMAN_STATE_IN_VEHICLE)
    {
        snprintf(prompt, (size_t)prompt_size, "Get out");
        return INTERACTION_EXIT_CAR;
    }
    if (player->state != HUMAN_STATE_ACTIVE)
    {
        return INTERACTION_NONE;
    }
    for (int contact = 0; contact < CONTACT_COUNT; ++contact)
    {
        const int offered = mission_offered_by(game, (contact_t)contact);
        if (offered >= 0 &&
            near_spot(game, player, contact_spot((contact_t)contact), CONTACT_RADIUS))
        {
            snprintf(prompt, (size_t)prompt_size, "Talk to %s: \"%s\"",
                     contact_name((contact_t)contact), mission_def(offered)->title);
            return INTERACTION_CONTACT;
        }
    }
    if (near_spot(game, player, SPOT_SHOP_ELM, SHOP_RADIUS) ||
        near_spot(game, player, SPOT_SHOP_FOUNDRY, SHOP_RADIUS))
    {
        snprintf(prompt, (size_t)prompt_size, "Shop at Calder Hardware");
        return INTERACTION_SHOP;
    }
    Vector3 bomb;
    if (mission_bomb_position(game, &bomb) &&
        interior_at(&game->city, player->position) == interior_at(&game->city, bomb) &&
        flat_distance(player->position, bomb) < 2.0f)
    {
        snprintf(prompt, (size_t)prompt_size, "Disarm the bomb");
        return INTERACTION_DISARM_BOMB;
    }
    bool leaving = false;
    bool usable = false;
    if (interior_door_near(game, player->position, &leaving, &usable, prompt, prompt_size) >= 0)
    {
        return INTERACTION_DOOR;
    }
    const entity_t *const car = nearest_car(game, player);
    if (car != NULL)
    {
        const entity_t *const driver = entity_from_handle_const(game, car->occupants[0]);
        snprintf(prompt, (size_t)prompt_size, driver != NULL ? "Take the %s" : "Get in the %s",
                 vehicle_def(car->model)->name);
        return INTERACTION_ENTER_CAR;
    }
    return INTERACTION_NONE;
}

/* Gets in, dragging out whoever is behind the wheel. */
static void enter_car(game_t *const game, entity_t *const player, entity_t *const car)
{
    entity_t *const driver = vehicle_driver(game, car);
    if (driver != NULL)
    {
        vehicle_exit(game, driver);
        human_knock(game, driver,
                    CLITERAL(Vector3)
                    {
                        -yaw_right(car->yaw).x * 2.0f, 1.5f,
                                       -yaw_right(car->yaw).z * 2.0f
                                       }
                                       );
        driver->danger_position = player->position;
        if (driver->faction == FACTION_POLICE)
        {
            heat_crime(game, CRIME_COP_ASSAULT, car->position);
        }
        else if (driver->faction == FACTION_NONE)
        {
            heat_crime(game, CRIME_CAR_THEFT, car->position);
        }
        else
        {
            game->faction_anger[driver->faction] = FACTION_ANGER_SECONDS;
        }
        audio_play_at(game, SFX_HURT, driver->position, 0.5f, 0.2f);
    }
    if (vehicle_enter(game, car, player, 0))
    {
        game->progress.cars_stolen +=
            driver != NULL || (car->flags & ENTITY_FLAG_PARKED) != 0u ? 1 : 0;
        car->drive_mode = DRIVE_NONE;
        audio_play_at(game, SFX_DOOR, car->position, 0.8f, 0.1f);
    }
}

static bool stage_vehicle_action(const game_t *const game, const int slot,
                                 const entity_t *const player)
{
    return slot == game->local_slot && game->net.role == NET_ROLE_OFFLINE && !game->headless &&
           !game->scripted_input && (player->flags & ENTITY_FLAG_AUTOPILOT) == 0u;
}

static void begin_vehicle_action(game_t *const game, entity_t *const player,
                                 const player_vehicle_action_t action, const entity_t *const car,
                                 const float duration)
{
    player->vehicle_action = action;
    player->vehicle_action_timer = duration;
    player->vehicle_action_target = entity_get_handle(game, car);
}

static void clear_vehicle_action(entity_t *const player)
{
    player->vehicle_action = PLAYER_VEHICLE_ACTION_NONE;
    player->vehicle_action_timer = 0.0f;
    player->vehicle_action_target = ENTITY_HANDLE_NONE;
}

static void interact(game_t *const game, const int slot, entity_t *const player)
{
    char prompt[96];
    const interaction_t interaction = player_interaction_for(game, player, prompt, sizeof(prompt));
    switch (interaction)
    {
    case INTERACTION_EXIT_CAR:
    {
        entity_t *const car = entity_from_handle(game, player->vehicle);
        if (car != NULL && car->burn_timer <= 0.0f && stage_vehicle_action(game, slot, player) &&
            fabsf(car->forward_speed) < 3.0f)
        {
            if (!vehicle_exit_available(game, player))
            {
                break;
            }
            car->drive_mode = DRIVE_NONE;
            car->ctl_throttle = 0.0f;
            car->ctl_steer = 0.0f;
            car->ctl_brake = 1.0f;
            car->ctl_handbrake = true;
            begin_vehicle_action(game, player, PLAYER_VEHICLE_ACTION_EXIT, car, 0.18f);
            clear_controls(player);
            break;
        }
        vehicle_exit(game, player);
        if (car != NULL)
        {
            car->drive_mode = DRIVE_NONE;
            car->ctl_throttle = 0.0f;
            car->ctl_handbrake = false;
        }
        break;
    }
    case INTERACTION_CONTACT:
        for (int contact = 0; contact < CONTACT_COUNT; ++contact)
        {
            const int offered = mission_offered_by(game, (contact_t)contact);
            if (offered >= 0 &&
                near_spot(game, player, contact_spot((contact_t)contact), CONTACT_RADIUS))
            {
                mission_start(game, offered);
                break;
            }
        }
        break;
    case INTERACTION_SHOP:
        /* A co-op client opens its own shop and sends what it buys. */
        if (slot == game->local_slot)
        {
            game_set_screen(game, GAME_SCREEN_SHOP);
        }
        break;
    case INTERACTION_DOOR:
        interior_use_door(game, slot, player);
        break;
    case INTERACTION_DISARM_BOMB:
        mission_disarm_bomb(game, player);
        break;
    case INTERACTION_ENTER_CAR:
    {
        entity_t *const car = nearest_car(game, player);
        if (car != NULL)
        {
            if (stage_vehicle_action(game, slot, player))
            {
                begin_vehicle_action(game, player, PLAYER_VEHICLE_ACTION_ENTER_APPROACH, car,
                                     0.12f);
                clear_controls(player);
            }
            else
            {
                enter_car(game, player, car);
            }
        }
        break;
    }
    default:
        break;
    }
}

/* ========================================================================== */
/* Aiming                                                                     */
/* ========================================================================== */

/* What the crosshair is on, starting the ray past the player. */
static Vector3 crosshair_point(game_t *const game, const entity_t *const player,
                               const player_cmd_t *const cmd)
{
    const Vector3 origin =
    {
        player->position.x + cmd->aim_offset.x,
                             player->position.y + cmd->aim_offset.y,
                             player->position.z + cmd->aim_offset.z
                             }
                             ;
    const Vector3 dir = cmd->aim_dir;
    /* Skip the stretch between the camera and the player's shoulder. */
    const float skip = fmaxf(0.0f, (player->position.x - origin.x) * dir.x +
                                       (player->position.y + 1.4f - origin.y) * dir.y +
                                       (player->position.z - origin.z) * dir.z);
    const Vector3 start =
    {
        origin.x + dir.x * skip, origin.y + dir.y * skip,
                            origin.z + dir.z * skip
                            }
                            ;
    const combat_hit_t hit = combat_raycast(game, start, dir, AIM_RANGE, player);
    if (hit.hit)
    {
        return hit.point;
    }
    return CLITERAL(Vector3)
    {
        start.x + dir.x * AIM_RANGE, start.y + dir.y * AIM_RANGE,
                              start.z + dir.z * AIM_RANGE
                              }
                              ;
}

/* ========================================================================== */
/* Cover                                                                      */
/* ========================================================================== */

#define COVER_REACH 1.4f      /* a face this far from the player's edge  */
#define COVER_GAP 0.06f       /* player's edge to the face when hugging  */
#define COVER_EDGE_PEEK 0.25f /* how far past a corner a slide can go    */
#define COVER_MIN_HEIGHT 0.6f /* lower than this hides nothing           */
#define COVER_MAX_HEIGHT 1.6f /* taller than this is a wall, not cover   */
#define COVER_LOST 2.5f       /* blown further than this: out of cover   */

/* Distance from the player to the face of `box` that `normal` points out
 * of, plus where along the face they are and the face's two ends. */
static float cover_face(const city_box_t *const box, const Vector3 normal, const Vector3 position,
                        float *const out_along, float *const out_lo, float *const out_hi)
{
    if (normal.x != 0.0f)
    {
        const float plane = normal.x > 0.0f ? box->max.x : box->min.x;
        *out_along = position.z;
        *out_lo = box->min.z;
        *out_hi = box->max.z;
        return (position.x - plane) * normal.x;
    }
    const float plane = normal.z > 0.0f ? box->max.z : box->min.z;
    *out_along = position.x;
    *out_lo = box->min.x;
    *out_hi = box->max.x;
    return (position.z - plane) * normal.z;
}

/* The best low cover face within reach: crates, barriers, barrels,
 * planters, hedges.  Faces in the direction `prefer` (unit XZ) win ties.
 * Returns the box index and its outward normal, or -1. */
static int find_cover(const game_t *const game, const entity_t *const player, const Vector3 prefer,
                      Vector3 *const out_normal)
{
    const Vector3 p = player->position;
    const float reach = HUMAN_RADIUS + COVER_REACH;
    int boxes[64];
    const int count = city_query_boxes(&game->city, p.x - reach, p.z - reach, p.x + reach,
                                       p.z + reach, boxes, 64);
    int best = -1;
    float best_score = 1.0e9f;
    for (int index = 0; index < count; ++index)
    {
        const city_box_t *const box = &game->city.boxes[boxes[index]];
        const float height = box->max.y - p.y;
        if ((box->flags & BOX_FLAG_COVER) == 0u || height < COVER_MIN_HEIGHT ||
            height > COVER_MAX_HEIGHT)
        {
            continue;
        }
        const float cx = fmaxf(box->min.x, fminf(box->max.x, p.x));
        const float cz = fmaxf(box->min.z, fminf(box->max.z, p.z));
        const float dx = p.x - cx;
        const float dz = p.z - cz;
        const float distance = sqrtf(dx * dx + dz * dz);
        if (distance < 1.0e-3f || distance - HUMAN_RADIUS > COVER_REACH)
        {
            continue;
        }
        Vector3 normal =
        {
            0.0f, 0.0f, 0.0f
        }
        ;
        if (fabsf(dx) >= fabsf(dz))
        {
            normal.x = dx > 0.0f ? 1.0f : -1.0f;
        }
        else
        {
            normal.z = dz > 0.0f ? 1.0f : -1.0f;
        }
        /* Facing the box is better than having it behind you. */
        const float facing = -(prefer.x * normal.x + prefer.z * normal.z);
        const float score = distance - 0.8f * facing;
        if (score < best_score)
        {
            best_score = score;
            best = boxes[index];
            *out_normal = normal;
        }
    }
    return best;
}

static void leave_cover(entity_t *const player)
{
    player->in_cover = false;
    player->cover_box = -1;
    player->ctl_crouch = false;
}

/* Which way the player would like to take cover: where they are walking,
 * or else where the camera looks. */
static Vector3 cover_preference(const player_cmd_t *const cmd, const float move_x,
                                const float move_z)
{
    const float length = sqrtf(move_x * move_x + move_z * move_z);
    if (length > 0.2f)
    {
        return CLITERAL(Vector3)
        {
            move_x / length, 0.0f, move_z / length
        }
        ;
    }
    return yaw_forward(cmd->yaw);
}

bool player_cover_available(const game_t *const game, const entity_t *const player)
{
    if (player == NULL || player->in_cover || !human_can_act(player))
    {
        return false;
    }
    Vector3 normal;
    return find_cover(game, player, yaw_forward(player->yaw), &normal) >= 0;
}

/* One step of hugging a face: slide along it with left / right, stay
 * pressed against it, duck unless aiming or firing (that pops up over the
 * top).  Walking away from it, sprinting, or being blown clear leaves.
 * Returns false once out of cover. */
static bool cover_step(game_t *const game, entity_t *const player, const player_cmd_t *const cmd,
                       const float move_x, const float move_z)
{
    if (player->cover_box < 0 || player->cover_box >= game->city.box_count)
    {
        leave_cover(player);
        return false;
    }
    const city_box_t *const box = &game->city.boxes[player->cover_box];
    const Vector3 n = player->cover_normal;
    float along;
    float lo;
    float hi;
    const float distance = cover_face(box, n, player->position, &along, &lo, &hi);
    const bool moving = fabsf(move_x) + fabsf(move_z) > 0.1f;
    const float away = move_x * n.x + move_z * n.z;
    if (distance > COVER_LOST || (cmd->held[INPUT_BUTTON_SPRINT] && moving) ||
        (away > 0.7f && distance < HUMAN_RADIUS + 0.4f))
    {
        leave_cover(player);
        return false;
    }

    /* Slide along the face, a little way past either end to peek round. */
    const Vector3 tangent =
        n.x != 0.0f ? CLITERAL(Vector3)
        {
            0.0f, 0.0f, 1.0f
        }
        : CLITERAL(Vector3)
        {
            1.0f, 0.0f, 0.0f
        }
        ;
    float slide = move_x * tangent.x + move_z * tangent.z;
    if ((along >= hi + COVER_EDGE_PEEK && slide > 0.0f) ||
        (along <= lo - COVER_EDGE_PEEK && slide < 0.0f))
    {
        slide = 0.0f;
    }

    /* Stay pressed against it (and dash in when just taking it). */
    const float target = HUMAN_RADIUS + COVER_GAP;
    const float pull = fmaxf(-1.0f, fminf(1.0f, (target - distance) * 5.0f));
    Vector2 move =
    {
        tangent.x * slide + n.x * pull, tangent.z * slide + n.z * pull
    }
    ;
    const float length = sqrtf(move.x * move.x + move.y * move.y);
    if (length > 1.0f)
    {
        move.x /= length;
        move.y /= length;
    }
    player->ctl_move = move;
    player->ctl_speed = fabsf(distance - target) > 0.35f ? RUN_SPEED : CROUCH_MOVE_SPEED;
    player->sprinting = false;
    player->ctl_crouch = !(player->aiming || cmd->held[INPUT_BUTTON_FIRE]);

    /* Keep the AI away from this spot when it hunts for cover itself. */
    const float clamped = fmaxf(lo, fminf(hi, along));
    player->cover_point =
        n.x != 0.0f ? CLITERAL(Vector3)
        {
            player->position.x, player->position.y, clamped
        }
                    : CLITERAL(Vector3)
                    {
                        clamped, player->position.y, player->position.z
                    }
                    ;
    return true;
}

/* ========================================================================== */
/* Human controls                                                             */
/* ========================================================================== */

static void drive_controls(game_t *const game, entity_t *const player,
                           const player_cmd_t *const cmd)
{
    entity_t *const car = entity_from_handle(game, player->vehicle);
    if (car == NULL)
    {
        return;
    }
    car->ctl_throttle = cmd->accelerate - cmd->brake;
    car->ctl_brake = 0.0f;
    car->ctl_steer = cmd->move.x;
    car->ctl_handbrake = cmd->held[INPUT_BUTTON_JUMP];
    if (cmd->held[INPUT_BUTTON_HORN])
    {
        car->horn_timer = 0.12f;
    }
}

/* Shooting from a car: hold aim to lean out of the window, fire to shoot.
 * Only the one-handed guns fit, so leaning out with another in hand swaps
 * to the SMG (or the pistol, which never runs dry). */
static void window_gun_controls(game_t *const game, entity_t *const player,
                                const player_cmd_t *const cmd)
{
    if (cmd->weapon_slot > 0 && weapon_fits_car((weapon_id_t)cmd->weapon_slot))
    {
        weapon_select(game, player, (weapon_id_t)cmd->weapon_slot);
    }
    if (cmd->pressed[INPUT_BUTTON_WEAPON_NEXT] || cmd->pressed[INPUT_BUTTON_WEAPON_PREV])
    {
        weapon_select(game, player, player->weapon == WEAPON_SMG ? WEAPON_PISTOL : WEAPON_SMG);
    }
    if (cmd->pressed[INPUT_BUTTON_RELOAD])
    {
        weapon_start_reload(game, player);
    }
    if (!cmd->held[INPUT_BUTTON_AIM])
    {
        return;
    }
    if (!weapon_fits_car(player->weapon) && !weapon_select(game, player, WEAPON_SMG) &&
        !weapon_select(game, player, WEAPON_PISTOL))
    {
        return;   /* nothing that fits out of a window */
    }
    player->aiming = true;
    player->ctl_fire = cmd->held[INPUT_BUTTON_FIRE];
    player->ctl_fire_pressed = cmd->pressed[INPUT_BUTTON_FIRE];
    player->ctl_aim_point = crosshair_point(game, player, cmd);
    player->aim_pitch = cmd->pitch;
    player->yaw = cmd->yaw;
}

static void foot_controls(game_t *const game, entity_t *const player, const player_cmd_t *const cmd)
{
    const player_cmd_t *const input = cmd;
    const float yaw = cmd->yaw;
    const Vector3 forward = yaw_forward(yaw);
    const Vector3 right = yaw_right(yaw);
    const float move_x = forward.x * input->move.y + right.x * input->move.x;
    const float move_z = forward.z * input->move.y + right.z * input->move.x;
    player->ctl_move = CLITERAL(Vector2)
    {
        move_x, move_z
    }
    ;

    /* Crouch next to something low takes cover behind it; crouch again
     * leaves.  Away from cover it just toggles crouching. */
    if (cmd->pressed[INPUT_BUTTON_CROUCH])
    {
        Vector3 normal =
        {
            0.0f, 0.0f, 0.0f
        }
        ;
        const int box =
            player->in_cover
                ? -1
                : find_cover(game, player, cover_preference(cmd, move_x, move_z), &normal);
        if (player->in_cover)
        {
            leave_cover(player);
        }
        else if (box >= 0)
        {
            player->in_cover = true;
            player->cover_box = box;
            player->cover_normal = normal;
            player->ctl_crouch = true;
            audio_play_at(game, SFX_SWITCH, player->position, 0.4f, 0.1f);
        }
        else
        {
            player->ctl_crouch = !player->ctl_crouch;
        }
    }
    if (cmd->pressed[INPUT_BUTTON_JUMP] && player->in_cover)
    {
        leave_cover(player);
    }
    player->aiming = cmd->held[INPUT_BUTTON_AIM] && player->weapon != WEAPON_NONE;
    const bool moving = fabsf(input->move.x) + fabsf(input->move.y) > 0.1f;
    if (!(player->in_cover && cover_step(game, player, cmd, move_x, move_z)))
    {
        player->sprinting =
            cmd->held[INPUT_BUTTON_SPRINT] && !player->aiming && moving && input->move.y > 0.2f;
        if (player->sprinting)
        {
            player->ctl_crouch = false;
        }
        player->ctl_speed = player->aiming       ? AIM_MOVE_SPEED
                            : player->ctl_crouch ? CROUCH_MOVE_SPEED
                            : player->sprinting  ? SPRINT_SPEED
                                                 : RUN_SPEED;
    }
    if (cmd->pressed[INPUT_BUTTON_JUMP])
    {
        player->ctl_jump = true;
        player->ctl_crouch = false;
    }

    /* Face where the camera looks while aiming or shooting; otherwise face
     * the way we walk. */
    player->ctl_fire = cmd->held[INPUT_BUTTON_FIRE] && !player->sprinting;
    player->ctl_fire_pressed = cmd->pressed[INPUT_BUTTON_FIRE] && !player->sprinting;
    if (player->aiming || player->ctl_fire || player->recoil > 0.0f)
    {
        player->ctl_face_yaw = yaw;
        player->ctl_face_now = true;
    }
    else if (player->in_cover)
    {
        /* Hunkered down facing the cover. */
        player->ctl_face_now = false;
        player->ctl_face_yaw = yaw_from_direction(-player->cover_normal.x, -player->cover_normal.z);
    }
    else
    {
        player->ctl_face_now = false;
        if (moving)
        {
            player->ctl_face_yaw = yaw_from_direction(move_x, move_z);
        }
    }
    player->ctl_aim_point = crosshair_point(game, player, cmd);
    player->aim_pitch = cmd->pitch;

    if (cmd->pressed[INPUT_BUTTON_RELOAD])
    {
        weapon_start_reload(game, player);
    }
    if (input->weapon_slot > 0)
    {
        weapon_select(game, player, (weapon_id_t)input->weapon_slot);
    }
    if (cmd->pressed[INPUT_BUTTON_WEAPON_NEXT])
    {
        weapon_cycle(game, player, 1);
    }
    if (cmd->pressed[INPUT_BUTTON_WEAPON_PREV])
    {
        weapon_cycle(game, player, -1);
    }
}

static void clear_controls(entity_t *const player)
{
    player->ctl_move = CLITERAL(Vector2)
    {
        0.0f, 0.0f
    }
    ;
    player->ctl_fire = false;
    player->ctl_fire_pressed = false;
    player->ctl_jump = false;
    player->aiming = false;
    player->sprinting = false;
    if (player->in_cover)
    {
        leave_cover(player);
    }
}

/* ========================================================================== */
/* Autopilot                                                                  */
/* ========================================================================== */

static void bot_move_to(game_t *const game, entity_t *const player, const Vector3 final_goal,
                        const float speed)
{
    const float distance = flat_distance(player->position, final_goal);
    if (distance < 1.0f)
    {
        return;
    }
    /* Long walks go corner to corner so each search stays small. */
    const Vector3 goal = road_walk_waypoint(player->position, final_goal, 60.0f);
    player->repath_timer -= FIXED_TIMESTEP;
    if (player->path_count == 0 || player->repath_timer <= 0.0f ||
        flat_distance(goal, player->path_goal) > 2.0f)
    {
        player->repath_timer = 1.0f;
        player->path_goal = goal;
        player->path_index = 0;
        player->path_count =
            nav_find_path(&game->nav, player->position, goal, player->path, MAX_PATH_POINTS, NULL);
        if (player->path_count == 0)
        {
            player->path[0] = goal;
            player->path_count = 1;
        }
    }
    Vector3 waypoint = player->path[player->path_index];
    if (flat_distance(player->position, waypoint) < 0.8f &&
        player->path_index < player->path_count - 1)
    {
        ++player->path_index;
        waypoint = player->path[player->path_index];
    }
    const float dx = waypoint.x - player->position.x;
    const float dz = waypoint.z - player->position.z;
    const float length = sqrtf(dx * dx + dz * dz) + 1.0e-4f;
    player->ctl_move =
        human_steer_around_cars(game, player, CLITERAL(Vector2)
        {
            dx / length, dz / length
        }
        );
    player->ctl_speed = speed;
    if (!player->aiming)
    {
        player->ctl_face_yaw = yaw_from_direction(dx, dz);
        player->ctl_face_now = false;
    }
}

/* Nearest hostile the bot can see.  Mission and hideout crews come first;
 * anyone else (police, passing gang patrols) only when they are close, so
 * the bot does not get dragged into a street war on the way. */
static entity_t *bot_enemy(game_t *const game, const entity_t *const player, const float range)
{
    entity_t *best = NULL;
    float best_score = 1.0e9f;
    const Vector3 eye = human_eye(player);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const other = &game->entities[index];
        if (!entity_is_live(other) || other->kind != ENTITY_KIND_HUMAN || !human_alive(other) ||
            other->state == HUMAN_STATE_IN_VEHICLE || (other->flags & ENTITY_FLAG_CONTACT) != 0u)
        {
            continue;
        }
        const bool mission_target = (other->flags & ENTITY_FLAG_MISSION) != 0u &&
                                    other->group == game->mission.group &&
                                    game->mission.phase == MISSION_PHASE_RUNNING;
        const bool crew = mission_target || (other->flags & ENTITY_FLAG_HIDEOUT) != 0u;
        if (!mission_target && !combat_hostile(game, other, player))
        {
            continue;
        }
        const float distance = flat_distance(other->position, player->position);
        if (distance >= range || (!crew && distance > 15.0f))
        {
            continue;
        }
        const float score = distance + (crew ? 0.0f : 30.0f);
        if (score >= best_score)
        {
            continue;
        }
        if (!city_line_clear(&game->city, eye, human_chest(other), BOX_FLAG_SHOTS))
        {
            continue;
        }
        best = other;
        best_score = score;
    }
    return best;
}

static entity_t *bot_free_car(game_t *const game, const entity_t *const player, const float range)
{
    entity_t *best = NULL;
    float best_distance = range;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const car = &game->entities[index];
        /* Only cars out on the street: lots and yards are hard to leave. */
        if (!entity_is_live(car) || car->kind != ENTITY_KIND_VEHICLE || !vehicle_is_drivable(car) ||
            (car->flags & (ENTITY_FLAG_LOCKED | ENTITY_FLAG_MISSION)) != 0u ||
            car->model == VEHICLE_TRUCK || !city_on_road(car->position.x, car->position.z) ||
            car->stuck_timer > 2.0f)
        {
            continue;
        }
        const float distance = flat_distance(car->position, player->position);
        if (distance < best_distance &&
            nav_walkable(&game->nav, car->position.x + 2.0f, car->position.z))
        {
            best_distance = distance;
            best = car;
        }
    }
    if (best == NULL)
    {
        for (int index = 0; index < MAX_ENTITIES; ++index)
        {
            entity_t *const car = &game->entities[index];
            if (entity_is_live(car) && car->kind == ENTITY_KIND_VEHICLE &&
                vehicle_is_drivable(car) &&
                (car->flags & (ENTITY_FLAG_LOCKED | ENTITY_FLAG_MISSION)) == 0u &&
                city_on_road(car->position.x, car->position.z) &&
                flat_distance(car->position, player->position) < best_distance)
            {
                best_distance = flat_distance(car->position, player->position);
                best = car;
            }
        }
    }
    return best;
}

static void bot_walk_to_car(game_t *const game, entity_t *const player, entity_t *const car)
{
    if (vehicle_distance_to(car, player->position) < CAR_REACH - 0.2f)
    {
        enter_car(game, player, car);
        return;
    }
    const Vector3 right = yaw_right(car->yaw);
    const float side = vehicle_def(car->model)->size.x * 0.5f + 0.6f;
    Vector3 door =
    {
        car->position.x - right.x * side, car->position.y,
                     car->position.z - right.z * side
                     }
                     ;
    if (!nav_walkable(&game->nav, door.x, door.z))
    {
        door = CLITERAL(Vector3)
        {
            car->position.x + right.x * side, car->position.y,
                                  car->position.z + right.z * side
                                  }
                                  ;
    }
    bot_move_to(game, player, door, RUN_SPEED);
}

static void bot_shoot(game_t *const game, entity_t *const player, const Vector3 point)
{
    player->aiming = true;
    player->ctl_face_yaw =
        yaw_from_direction(point.x - player->position.x, point.z - player->position.z);
    player->ctl_face_now = true;
    player->ctl_aim_point = point;
    const float facing = fabsf(wrap_angle(player->ctl_face_yaw - player->yaw));
    if (facing < 0.1f)
    {
        player->ctl_fire = true;
        player->ctl_fire_pressed = player->fire_cooldown <= 0.0f;
    }
    if (player->weapon == WEAPON_PISTOL && player->owned[WEAPON_SMG])
    {
        weapon_select(game, player, WEAPON_SMG);
    }
}

/* Hands the wheel to the traffic driver: route to `goal`, or run down
 * `quarry` (may be NULL) like a police pursuit. */
static void bot_drive(game_t *const game, entity_t *const player, const Vector3 goal,
                      const entity_t *const quarry)
{
    entity_t *const car = entity_from_handle(game, player->vehicle);
    if (car == NULL)
    {
        return;
    }
    if (quarry != NULL)
    {
        const entity_handle_t handle = entity_get_handle(game, quarry);
        if (car->drive_mode != DRIVE_CHASE || !entity_handle_equals(car->target, handle))
        {
            traffic_set_destination(game, car, goal, DRIVE_CHASE);
            car->target = handle;
        }
        return;
    }
    if (car->drive_mode != DRIVE_ROUTE || flat_distance(car->drive_goal, goal) > 8.0f)
    {
        traffic_set_destination(game, car, goal, DRIVE_ROUTE);
        car->cruise_speed = 14.0f;
    }
}

/* The mission vehicle (van) nearest `goal`, for the chase. */
static const entity_t *bot_quarry(const game_t *const game, const Vector3 goal)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const van = &game->entities[index];
        if (entity_is_live(van) && van->kind == ENTITY_KIND_VEHICLE &&
            van->group == game->mission.group && vehicle_is_drivable(van) &&
            flat_distance(van->position, goal) < 1.0f)
        {
            return van;
        }
    }
    return NULL;
}

static void autopilot(game_t *const game, entity_t *const player)
{
    mission_state_t *const mission = &game->mission;
    clear_controls(player);
    player->ctl_face_now = false;
    player->ctl_aim_point = human_chest(player);

    if (mission->dialogue_line >= 0)
    {
        if (mission->dialogue_time > 0.4f)
        {
            mission_advance_dialogue(game);
        }
        return;
    }
    if (game->death_timer > 0.0f)
    {
        return;
    }

    const bool in_car = player->state == HUMAN_STATE_IN_VEHICLE;
    Vector3 goal = player->position;
    bool have_goal = false;
    bool combat_step = false;
    bool wants_car = false;
    bool mission_car = false;
    step_kind_t kind = STEP_GOTO;

    if (mission->phase == MISSION_PHASE_IDLE && game->has_waypoint)
    {
        /* Free roam with a waypoint: head there and fight whatever is in
         * the way (used to test hideouts). */
        goal = game->waypoint;
        have_goal = true;
        combat_step = true;
        kind = STEP_CLEAR;
        wants_car = flat_distance(player->position, goal) > 90.0f;
    }
    else if (mission->phase == MISSION_PHASE_IDLE)
    {
        const int next = game->progress.missions_done;
        const mission_def_t *const def = mission_def(next);
        if (def != NULL)
        {
            goal = game->city.spots[contact_spot(def->contact)];
            have_goal = true;
            wants_car = flat_distance(player->position, goal) > 90.0f;
            if (!in_car && flat_distance(player->position, goal) < CONTACT_RADIUS - 0.5f)
            {
                mission_start(game, next);
                return;
            }
        }
    }
    else if (mission->phase == MISSION_PHASE_RUNNING)
    {
        const mission_def_t *const def = mission_def(mission->active);
        kind = def->steps[mission->step].kind;
        have_goal = mission_objective_position(game, &goal);
        if (kind == STEP_DESTROY_CARS)
        {
            /* Go for a van that has stopped (its crew got out) before one
             * that is still driving away. */
            float best = 1.0e9f;
            for (int index = 0; index < MAX_ENTITIES; ++index)
            {
                const entity_t *const van = &game->entities[index];
                if (!entity_is_live(van) || van->kind != ENTITY_KIND_VEHICLE ||
                    van->group != mission->group || !vehicle_is_drivable(van))
                {
                    continue;
                }
                const float score = flat_distance(van->position, player->position) +
                                    (van->drive_mode == DRIVE_NONE ? 0.0f : 120.0f);
                if (score < best)
                {
                    best = score;
                    goal = van->position;
                    have_goal = true;
                }
            }
        }
        combat_step = kind == STEP_CLEAR || kind == STEP_KILL_BOSS || kind == STEP_SURVIVE ||
                      kind == STEP_DESTROY_CARS;
        mission_car = kind == STEP_DELIVER ||
                      (kind == STEP_ENTER_CAR && entity_from_handle(game, mission->car) != NULL);
        wants_car = kind == STEP_ENTER_CAR || kind == STEP_DELIVER ||
                    (have_goal && flat_distance(player->position, goal) > 90.0f);
    }

    /* Driving. */
    if (in_car)
    {
        entity_t *const car = entity_from_handle(game, player->vehicle);
        const float to_goal = flat_distance(player->position, goal);
        const bool in_mission_car = entity_handle_equals(player->vehicle, mission->car);
        const float stop_short = kind == STEP_DESTROY_CARS ? 28.0f : 45.0f;
        bool keep_driving = have_goal &&
                            (kind == STEP_DELIVER || !combat_step || to_goal > stop_short) &&
                            to_goal > 3.0f;
        if (mission_car && !in_mission_car)
        {
            /* A borrowed ride to the car the mission wants. */
            keep_driving = to_goal > 25.0f;
        }
        /* Wedged somewhere: get out and walk (unless this is the car the
         * mission needs). */
        if (car != NULL && car->stuck_timer > 5.0f && kind != STEP_DELIVER)
        {
            keep_driving = false;
            car->ctl_brake = 1.0f;
            car->drive_mode = DRIVE_NONE;
            interact(game, game_slot_of(game, player), player);
            return;
        }
        if (keep_driving && car != NULL)
        {
            bot_drive(game, player, goal,
                      kind == STEP_DESTROY_CARS ? bot_quarry(game, goal) : NULL);
            return;
        }
        if (car != NULL && fabsf(car->forward_speed) > 2.0f)
        {
            car->drive_mode = DRIVE_NONE;
            car->ctl_throttle = 0.0f;
            car->ctl_brake = 1.0f;
            return;
        }
        /* Stopped short of the goal: get out, unless sitting in the car a
         * delivery needs (the step completes once it is parked). */
        if (!(in_mission_car && kind == STEP_DELIVER))
        {
            interact(game, game_slot_of(game, player), player);
        }
        return;
    }

    /* Fighting. */
    entity_t *const enemy = bot_enemy(game, player, 40.0f);
    if (enemy != NULL)
    {
        bot_shoot(game, player, human_chest(enemy));
    }
    else if (kind == STEP_DESTROY_CARS && have_goal &&
             flat_distance(player->position, goal) < 60.0f &&
             city_line_clear(&game->city, human_eye(player),
                             CLITERAL(Vector3)
                             {
                                 goal.x, goal.y + 0.8f, goal.z
                             }
                             , BOX_FLAG_SHOTS))
    {
        bot_shoot(game, player, CLITERAL(Vector3)
        {
            goal.x, goal.y + 0.8f, goal.z
        }
        );
    }

    if (kind == STEP_DISARM_BOMB)
    {
        Vector3 bomb;
        if (mission_bomb_position(game, &bomb))
        {
            const int bomb_room = interior_at(&game->city, bomb);
            if (interior_at(&game->city, player->position) == bomb_room)
            {
                if (flat_distance(player->position, bomb) < 1.8f)
                {
                    mission_disarm_bomb(game, player);
                    return;
                }
            }
            else
            {
                bool leaving = false;
                bool usable = false;
                char prompt[48];
                const int door = interior_door_near(game, player->position, &leaving, &usable,
                                                    prompt, (int)sizeof(prompt));
                if (door == bomb_room && !leaving && usable &&
                    interior_use_door(game, game_slot_of(game, player), player))
                {
                    return;
                }
            }
        }
    }

    /* Moving. */
    if (mission_car)
    {
        entity_t *const car = entity_from_handle(game, mission->car);
        if (car != NULL)
        {
            /* Far away: borrow something to get there first. */
            entity_t *const ride = flat_distance(car->position, player->position) > 90.0f
                                       ? bot_free_car(game, player, 45.0f)
                                       : NULL;
            bot_walk_to_car(game, player, ride != NULL ? ride : car);
            return;
        }
    }
    if (wants_car && !combat_step && mission->phase == MISSION_PHASE_RUNNING &&
        kind == STEP_ENTER_CAR)
    {
        entity_t *const car = bot_free_car(game, player, 200.0f);
        if (car != NULL)
        {
            bot_walk_to_car(game, player, car);
            return;
        }
    }
    if (wants_car && enemy == NULL)
    {
        entity_t *const car = bot_free_car(game, player, 45.0f);
        if (car != NULL)
        {
            bot_walk_to_car(game, player, car);
            return;
        }
    }
    if (!have_goal)
    {
        return;
    }
    /* Nobody in sight: go to the nearest member of the crew being fought. */
    if (combat_step && enemy == NULL && kind != STEP_DESTROY_CARS)
    {
        float best = 70.0f;
        for (int index = 0; index < MAX_ENTITIES; ++index)
        {
            const entity_t *const other = &game->entities[index];
            if (!entity_is_live(other) || other->kind != ENTITY_KIND_HUMAN || !human_alive(other) ||
                other->state != HUMAN_STATE_ACTIVE)
            {
                continue;
            }
            const bool crew =
                (other->flags & ENTITY_FLAG_HIDEOUT) != 0u ||
                ((other->flags & ENTITY_FLAG_MISSION) != 0u && other->group == game->mission.group);
            const float distance = flat_distance(other->position, goal);
            if (crew && distance < best)
            {
                best = distance;
                goal = other->position;
            }
        }
    }
    const float hold = combat_step ? (enemy != NULL ? 14.0f : 4.0f) : 0.8f;
    if (flat_distance(player->position, goal) > hold)
    {
        bot_move_to(game, player, goal, enemy != NULL ? AIM_MOVE_SPEED : RUN_SPEED);
    }
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

void player_local_cmd(game_t *const game, player_cmd_t *const cmd)
{
    const input_state_t *const input = &game->input;
    const camera_state_t *const camera = &game->camera;
    memset(cmd, 0, sizeof(*cmd));
    cmd->yaw = camera->yaw;
    cmd->pitch = camera->pitch;
    cmd->aim_dir = camera->aim_dir;
    cmd->view_position = camera->position;
    cmd->view_forward = camera->forward;
    const entity_t *const player = game_player_const(game);
    if (player != NULL)
    {
        const Vector3 at = entity_lerp_position(player, game->alpha);
        cmd->aim_offset =
            CLITERAL(Vector3)
            {
                camera->aim_origin.x - at.x, camera->aim_origin.y - at.y,
                               camera->aim_origin.z - at.z
                               }
                               ;
    }
    cmd->active =
        game->screen == GAME_SCREEN_PLAYING && !game->paused && game->ending_timer <= 0.0f;
    if (!cmd->active)
    {
        return;
    }
    cmd->move = input->move;
    cmd->accelerate = input->accelerate;
    cmd->brake = input->brake;
    memcpy(cmd->held, input->held, sizeof(cmd->held));
    memcpy(cmd->pressed, input->pressed, sizeof(cmd->pressed));
    cmd->weapon_slot = input->weapon_slot;

    /* In a car a pad's triggers drive, so the bumpers shoot: LB leans out of
     * the window, RB fires. */
    if (player != NULL && player->state == HUMAN_STATE_IN_VEHICLE && input->using_gamepad)
    {
        cmd->held[INPUT_BUTTON_AIM] = input->held[INPUT_BUTTON_WEAPON_PREV];
        cmd->pressed[INPUT_BUTTON_AIM] = input->pressed[INPUT_BUTTON_WEAPON_PREV];
        cmd->held[INPUT_BUTTON_FIRE] = input->held[INPUT_BUTTON_WEAPON_NEXT];
        cmd->pressed[INPUT_BUTTON_FIRE] = input->pressed[INPUT_BUTTON_WEAPON_NEXT];
        cmd->pressed[INPUT_BUTTON_WEAPON_PREV] = false;
        cmd->pressed[INPUT_BUTTON_WEAPON_NEXT] = false;
    }
}

void player_cmd_end_step(player_cmd_t *const cmd)
{
    memset(cmd->pressed, 0, sizeof(cmd->pressed));
    cmd->weapon_slot = 0;
}

static bool vehicle_action_cancelled(const entity_t *const player, const player_cmd_t *const cmd)
{
    if (!cmd->active || cmd->pressed[INPUT_BUTTON_INTERACT] || cmd->pressed[INPUT_BUTTON_BACK])
    {
        return true;
    }
    if (player->vehicle_action == PLAYER_VEHICLE_ACTION_ENTER_APPROACH ||
        player->vehicle_action == PLAYER_VEHICLE_ACTION_ENTER_SEAT)
    {
        return cmd->move.x * cmd->move.x + cmd->move.y * cmd->move.y > 0.04f ||
               cmd->held[INPUT_BUTTON_FIRE] || cmd->held[INPUT_BUTTON_JUMP];
    }
    return fabsf(cmd->move.x) > 0.2f || cmd->accelerate > 0.2f;
}

static bool update_vehicle_action(game_t *const game, entity_t *const player,
                                  const player_cmd_t *const cmd, const float dt)
{
    if (player->vehicle_action == PLAYER_VEHICLE_ACTION_NONE)
    {
        return false;
    }

    const player_vehicle_action_t action = player->vehicle_action;
    entity_t *const car = entity_from_handle(game, player->vehicle_action_target);
    if (vehicle_action_cancelled(player, cmd) || car == NULL ||
        (action == PLAYER_VEHICLE_ACTION_EXIT &&
         (!entity_handle_equals(player->vehicle, player->vehicle_action_target) ||
          player->state != HUMAN_STATE_IN_VEHICLE || !vehicle_exit_available(game, player))) ||
        (action != PLAYER_VEHICLE_ACTION_EXIT &&
         (player->state != HUMAN_STATE_ACTIVE || !vehicle_is_drivable(car) ||
          (car->flags & ENTITY_FLAG_LOCKED) != 0u ||
          vehicle_distance_to(car, player->position) > CAR_REACH + 0.25f)))
    {
        if (action == PLAYER_VEHICLE_ACTION_EXIT && car != NULL)
        {
            car->ctl_handbrake = false;
        }
        clear_vehicle_action(player);
        clear_controls(player);
        return true;
    }

    clear_controls(player);
    if (action == PLAYER_VEHICLE_ACTION_EXIT)
    {
        car->ctl_throttle = 0.0f;
        car->ctl_steer = 0.0f;
        car->ctl_brake = 1.0f;
        car->ctl_handbrake = true;
    }

    player->vehicle_action_timer -= dt;
    if (player->vehicle_action_timer > 0.0f)
    {
        return true;
    }

    if (action == PLAYER_VEHICLE_ACTION_ENTER_APPROACH)
    {
        player->vehicle_action = PLAYER_VEHICLE_ACTION_ENTER_SEAT;
        player->vehicle_action_timer = 0.15f;
        return true;
    }

    clear_vehicle_action(player);
    if (action == PLAYER_VEHICLE_ACTION_EXIT)
    {
        vehicle_exit(game, player);
        car->drive_mode = DRIVE_NONE;
        car->ctl_throttle = 0.0f;
        car->ctl_handbrake = false;
    }
    else
    {
        enter_car(game, player, car);
    }
    return true;
}

static void update_slot(game_t *const game, const int slot, const player_cmd_t *const cmd,
                        const float dt, bool *const dialogue_moved)
{
    entity_t *const player = entity_from_handle(game, game->players[slot].entity);
    if (player == NULL)
    {
        return;
    }
    if ((player->flags & ENTITY_FLAG_AUTOPILOT) != 0u)
    {
        if (human_can_act(player) || player->state == HUMAN_STATE_IN_VEHICLE)
        {
            autopilot(game, player);
        }
        return;
    }
    if (!human_alive(player))
    {
        if (player->vehicle_action == PLAYER_VEHICLE_ACTION_EXIT)
        {
            entity_t *const car = entity_from_handle(game, player->vehicle_action_target);
            if (car != NULL)
            {
                car->ctl_handbrake = false;
            }
        }
        clear_vehicle_action(player);
        clear_controls(player);
        return;
    }

    /* Dialogue: everyone waits, and anyone's interact or confirm moves it on. */
    if (game->mission.dialogue_line >= 0)
    {
        clear_controls(player);
        if (!*dialogue_moved && cmd->active &&
            (cmd->pressed[INPUT_BUTTON_INTERACT] || cmd->pressed[INPUT_BUTTON_CONFIRM]))
        {
            mission_advance_dialogue(game);
            *dialogue_moved = true;
        }
        if (player->state == HUMAN_STATE_IN_VEHICLE)
        {
            entity_t *const car = entity_from_handle(game, player->vehicle);
            if (car != NULL)
            {
                car->ctl_throttle = 0.0f;
                car->ctl_brake = 1.0f;
            }
        }
        return;
    }

    if (update_vehicle_action(game, player, cmd, dt))
    {
        return;
    }

    if (player->state == HUMAN_STATE_IN_VEHICLE)
    {
        clear_controls(player);
        drive_controls(game, player, cmd);
        window_gun_controls(game, player, cmd);
        if (cmd->pressed[INPUT_BUTTON_INTERACT])
        {
            interact(game, slot, player);
        }
        return;
    }
    if (player->state != HUMAN_STATE_ACTIVE)
    {
        clear_controls(player);
        return;
    }
    foot_controls(game, player, cmd);
    if (cmd->pressed[INPUT_BUTTON_INTERACT])
    {
        interact(game, slot, player);
    }
}

void player_update(game_t *const game, const float dt)
{
    bool dialogue_moved = false;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        player_slot_t *const seat = &game->players[slot];
        if (!seat->active)
        {
            continue;
        }
        if (!seat->remote)
        {
            player_local_cmd(game, &seat->cmd);
        }
        update_slot(game, slot, &seat->cmd, dt, &dialogue_moved);
        if (seat->remote)
        {
            player_cmd_end_step(&seat->cmd);
        }
    }
}
