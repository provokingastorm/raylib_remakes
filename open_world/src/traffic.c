/*
 * traffic.c
 * ----------------------------------------------------------------------------
 * Traffic population and the NPC driver (see traffic.h).
 * ----------------------------------------------------------------------------
 */

#include "traffic.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"

#include "ai.h"
#include "audio.h"
#include "crowd.h"
#include "game.h"
#include "human.h"
#include "roads.h"
#include "vehicle.h"
#include "weapon.h"

#define SPAWN_INTERVAL 0.4f
#define REPLAN_SECONDS 2.5f
#define TURN_SLOW_DISTANCE 20.0f
#define UNLOAD_DISTANCE 16.0f
#define PURSUIT_DISTANCE 45.0f
#define STUCK_SECONDS 3.5f
#define ABANDON_STUCK_SECONDS 30.0f
#define TRAFFIC_SIGNAL_CYCLE 24.0f
#define TRAFFIC_SIGNAL_OFFSET 1.35f
#define TRAFFIC_SIGNAL_STOP_DISTANCE 4.5f

traffic_signal_state_t traffic_signal_state(const game_t *const game, const int node,
                                            const bool east_west)
{
    if (game == NULL || node < 0 || node >= ROAD_NODE_COUNT)
    {
        return TRAFFIC_SIGNAL_GREEN;
    }
    const int first_slot = east_west ? 0 : 2;
    bool has_signal = false;
    for (int slot = first_slot; slot < first_slot + 2; ++slot)
    {
        const int index = game->city.traffic_light_breakables[node][slot];
        if (index >= 0 && index < game->city.breakable_count &&
            !game->breakables.items[index].down)
        {
            has_signal = true;
            break;
        }
    }
    if (!has_signal)
    {
        return TRAFFIC_SIGNAL_GREEN;
    }
    float phase = fmodf(game->time + (float)node * TRAFFIC_SIGNAL_OFFSET,
                        TRAFFIC_SIGNAL_CYCLE);
    if (phase < 0.0f)
    {
        phase += TRAFFIC_SIGNAL_CYCLE;
    }
    if (east_west)
    {
        if (phase < 9.0f)
        {
            return TRAFFIC_SIGNAL_GREEN;
        }
        if (phase < 11.0f)
        {
            return TRAFFIC_SIGNAL_YELLOW;
        }
    }
    else
    {
        if (phase >= 12.0f && phase < 21.0f)
        {
            return TRAFFIC_SIGNAL_GREEN;
        }
        if (phase >= 21.0f && phase < 23.0f)
        {
            return TRAFFIC_SIGNAL_YELLOW;
        }
    }
    return TRAFFIC_SIGNAL_RED;
}

/* ========================================================================== */
/* Spawning                                                                   */
/* ========================================================================== */

void traffic_crew_car(game_t *const game, entity_t *const car, const faction_t faction,
                      const int passengers)
{
    const vehicle_def_t *const def = vehicle_def(car->model);
    for (int seat = 0; seat <= passengers && seat < def->seats && seat <= MAX_SEATS; ++seat)
    {
        entity_t *const person = human_spawn(game, faction, car->position, car->yaw);
        if (person == NULL)
        {
            return;
        }
        if (faction == FACTION_POLICE)
        {
            human_arm(person, game->heat.level >= 3 && seat > 0 ? WEAPON_RIFLE : WEAPON_PISTOL);
            if (game->heat.level >= 3)
            {
                person->flags |= ENTITY_FLAG_ARMORED;
            }
        }
        else if (faction == FACTION_TIDEWATER)
        {
            human_arm(person, seat % 2 == 0 ? WEAPON_PISTOL : WEAPON_SHOTGUN);
        }
        else if (faction == FACTION_CINDER)
        {
            human_arm(person, seat % 2 == 0 ? WEAPON_SMG : WEAPON_SHOTGUN);
        }
        else if (faction == FACTION_VELVET)
        {
            human_arm(person, seat % 2 == 0 ? WEAPON_SMG : WEAPON_RIFLE);
        }
        if (!vehicle_enter(game, car, person, seat))
        {
            entity_destroy(person);
            return;
        }
    }
}

entity_t *traffic_spawn_car(game_t *const game, const vehicle_model_t model, const int node_a,
                            const int node_b, const float distance, const faction_t faction,
                            const int passengers, const drive_mode_t mode)
{
    const Vector3 position = road_lane_point(node_a, node_b, distance);
    const Vector3 dir = road_direction(node_a, node_b);
    entity_t *const car = vehicle_spawn(game, model, position, yaw_from_direction(dir.x, dir.z),
                                        CLITERAL(Color)
                                        {
                                            0, 0, 0, 0
                                        }
                                        );
    if (car == NULL)
    {
        return NULL;
    }
    car->route_from = node_a;
    car->route_to = node_b;
    car->route_next = -1;
    car->drive_mode = mode;
    car->cruise_speed = TRAFFIC_CRUISE_SPEED * pl_random_float_range(0.85f, 1.15f);
    const vehicle_def_t *const def = vehicle_def(model);
    car->velocity = CLITERAL(Vector3)
    {
        dir.x * car->cruise_speed * 0.7f, 0.0f,
                                       dir.z * car->cruise_speed * 0.7f
                                       }
                                       ;
    (void)def;
    traffic_crew_car(game, car, faction, passengers);
    return car;
}

/* Nearest other vehicle to a point (for spawn spacing). */
static float nearest_vehicle(const game_t *const game, const Vector3 point)
{
    float best = 1.0e9f;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const car = &game->entities[index];
        if (!entity_is_live(car) || car->kind != ENTITY_KIND_VEHICLE)
        {
            continue;
        }
        const float dx = car->position.x - point.x;
        const float dz = car->position.z - point.z;
        const float distance = sqrtf(dx * dx + dz * dz);
        best = distance < best ? distance : best;
    }
    return best;
}

/* A random lane spot within the ring, or false. */
static bool pick_lane_spot(game_t *const game, const Vector3 center, const float min_radius,
                           const float max_radius, const bool avoid_view, int *const out_a,
                           int *const out_b, float *const out_distance)
{
    for (int attempt = 0; attempt < 16; ++attempt)
    {
        const float angle = pl_random_float_range(0.0f, 2.0f * PI);
        const float radius = pl_random_float_range(min_radius, max_radius);
        const Vector3 guess =
        {
            center.x + sinf(angle) * radius, 0.0f,
                                center.z + cosf(angle) * radius
                                }
                                ;
        int a;
        int b;
        float along;
        road_nearest_lane(guess, &a, &b, &along);
        if (a < 0 || b < 0)
        {
            continue;
        }
        along = fmaxf(12.0f, fminf(BLOCK_PITCH - 14.0f, along));
        const Vector3 spot = road_lane_point(a, b, along);
        const float dx = spot.x - center.x;
        const float dz = spot.z - center.z;
        const float distance = sqrtf(dx * dx + dz * dz);
        if (distance < min_radius || distance > max_radius)
        {
            continue;
        }
        if (avoid_view && distance < 110.0f && crowd_point_in_view(game, spot))
        {
            continue;
        }
        if (nearest_vehicle(game, spot) < 10.0f)
        {
            continue;
        }
        *out_a = a;
        *out_b = b;
        *out_distance = along;
        return true;
    }
    return false;
}

static vehicle_model_t random_model(const district_t district)
{
    const int roll = GetRandomValue(0, 99);
    const bool industrial = district == DISTRICT_DOCKS || district == DISTRICT_FOUNDRY;
    if (roll < 7)
    {
        return VEHICLE_POLICE;
    }
    if (roll < (industrial ? 22 : 14))
    {
        return VEHICLE_VAN;
    }
    if (roll < (industrial ? 32 : 18))
    {
        return VEHICLE_TRUCK;
    }
    if (roll < 33)
    {
        return VEHICLE_TAXI;
    }
    if (roll < 38)
    {
        return VEHICLE_SPORTS;
    }
    if (roll < 66)
    {
        return VEHICLE_COMPACT;
    }
    return VEHICLE_SEDAN;
}

entity_t *traffic_spawn_police_response(game_t *const game, const Vector3 target,
                                        const int heat_level)
{
    int a;
    int b;
    float along;
    if (!pick_lane_spot(game, target, 90.0f, 150.0f, true, &a, &b, &along))
    {
        return NULL;
    }
    entity_t *const car = traffic_spawn_car(game, VEHICLE_POLICE, a, b, along, FACTION_POLICE,
                                            heat_level >= 3 ? 3 : 1, DRIVE_CHASE);
    if (car == NULL)
    {
        return NULL;
    }
    car->flags |= ENTITY_FLAG_SIREN;
    car->route_count = 0;
    car->route_timer = 0.0f;
    car->drive_goal = target;
    return car;
}

void traffic_stand_down_police(game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const car = &game->entities[index];
        if (!entity_is_live(car) || car->kind != ENTITY_KIND_VEHICLE ||
            car->model != VEHICLE_POLICE)
        {
            continue;
        }
        car->flags &= ~ENTITY_FLAG_SIREN;
        if (car->drive_mode == DRIVE_CHASE || car->drive_mode == DRIVE_RESPOND)
        {
            car->drive_mode = vehicle_driver(game, car) != NULL ? DRIVE_TRAFFIC : DRIVE_NONE;
            car->route_from = -1;
        }
    }
}

/* ========================================================================== */
/* Routing                                                                    */
/* ========================================================================== */

void traffic_set_destination(game_t *const game, entity_t *const car, const Vector3 goal,
                             const drive_mode_t mode)
{
    (void)game;
    car->drive_mode = mode;
    car->drive_goal = goal;
    car->target = ENTITY_HANDLE_NONE;
    car->route_from = -1;
    car->route_count = 0;
    car->route_index = 0;
    car->route_timer = 0.0f;
}

/* Builds `route` from the node ahead to the node nearest the goal. */
static void plan_route(entity_t *const car)
{
    const int goal_node = road_nearest_node(car->drive_goal);
    car->route_count = road_find_route(car->route_to, goal_node, car->route, MAX_ROUTE_NODES);
    car->route_index = 0;
    car->route_next = car->route_count > 0 ? car->route[0] : -1;
    car->route_timer = REPLAN_SECONDS;
}

static int random_next(const game_t *const game, const entity_t *const car, const int from,
                       const int at)
{
    int neighbors[4];
    const int count = road_neighbors(at, neighbors);
    int options[4];
    int option_count = 0;
    for (int index = 0; index < count; ++index)
    {
        if (neighbors[index] == from)
        {
            continue;
        }
        if (car->district_lock >= 0 &&
            !road_node_in_district(&game->city, neighbors[index], (district_t)car->district_lock))
        {
            continue;
        }
        options[option_count++] = neighbors[index];
    }
    if (option_count == 0)
    {
        for (int index = 0; index < count; ++index)
        {
            if (neighbors[index] != from)
            {
                options[option_count++] = neighbors[index];
            }
        }
    }
    if (option_count == 0)
    {
        return from; /* dead end: U-turn */
    }
    /* Prefer going straight a little. */
    const Vector3 ahead = road_direction(from, at);
    for (int index = 0; index < option_count; ++index)
    {
        const Vector3 dir = road_direction(at, options[index]);
        if (dir.x * ahead.x + dir.z * ahead.z > 0.9f && pl_random_chance(0.35f))
        {
            return options[index];
        }
    }
    return options[GetRandomValue(0, option_count - 1)];
}

/* Distance from the car to the node it is heading for. */
static float flat_to_node(const entity_t *const car)
{
    const Vector3 node = road_node_position(car->route_to);
    const float dx = node.x - car->position.x;
    const float dz = node.z - car->position.z;
    return sqrtf(dx * dx + dz * dz);
}

static bool routed(const entity_t *const car)
{
    return car->drive_mode == DRIVE_ROUTE || car->drive_mode == DRIVE_RESPOND ||
           car->drive_mode == DRIVE_CHASE;
}

static void advance_edge(game_t *game, entity_t *car);

static void ensure_edge(game_t *const game, entity_t *const car)
{
    if (car->route_from >= 0 && car->route_to >= 0 && road_adjacent(car->route_from, car->route_to))
    {
        const Vector3 start = road_lane_point(car->route_from, car->route_to, 0.0f);
        const Vector3 direction = road_direction(car->route_from, car->route_to);
        const float along = (car->position.x - start.x) * direction.x +
                            (car->position.z - start.z) * direction.z;
        /* Recover after a teleport, hard shove, or missed intersection. */
        if (along >= -6.0f && along <= BLOCK_PITCH + 6.0f)
        {
            return;
        }
    }
    int a;
    int b;
    float along;
    road_nearest_lane(car->position, &a, &b, &along);
    car->route_from = a;
    car->route_to = b;
    if (routed(car))
    {
        plan_route(car);
    }
    else
    {
        car->route_next = random_next(game, car, a, b);
    }
}

/* Catch up across a turn when a shove or frame hitch carries a car past its
 * planned corner.  Re-evaluate the new edge in the same step so the target
 * never stays behind the car for another full frame. */
static void advance_passed_turns(game_t *const game, entity_t *const car)
{
    for (int passed = 0; passed < 3 && car->route_next >= 0; ++passed)
    {
        const int a = car->route_from;
        const int b = car->route_to;
        const int c = car->route_next;
        if (!road_adjacent(a, b) || !road_adjacent(b, c))
        {
            return;
        }
        const Vector3 turn = road_turn_point(a, b, c);
        const Vector3 lane_dir = road_direction(a, b);
        const Vector3 lane_start = road_lane_point(a, b, 0.0f);
        const float along = (car->position.x - lane_start.x) * lane_dir.x +
                            (car->position.z - lane_start.z) * lane_dir.z;
        const float turn_along = (turn.x - lane_start.x) * lane_dir.x +
                                 (turn.z - lane_start.z) * lane_dir.z;
        const bool red_or_yellow = traffic_signal_state(game, b, fabsf(lane_dir.x) > 0.5f) !=
                                   TRAFFIC_SIGNAL_GREEN;
        if (along < turn_along - 2.5f || (red_or_yellow && along < turn_along + 5.5f))
        {
            return;
        }
        advance_edge(game, car);
    }
}

static void advance_edge(game_t *const game, entity_t *const car)
{
    if (car->route_next < 0 || !road_adjacent(car->route_to, car->route_next))
    {
        car->route_from = -1;
        car->route_to = -1;
        ensure_edge(game, car);
        return;
    }
    car->route_from = car->route_to;
    car->route_to = car->route_next;
    if (routed(car))
    {
        car->route_index += 1;
        car->route_next = car->route_index < car->route_count ? car->route[car->route_index] : -1;
    }
    else
    {
        car->route_next = random_next(game, car, car->route_from, car->route_to);
    }
}

/* ========================================================================== */
/* Driving                                                                    */
/* ========================================================================== */

/* Distance to the closest thing in a corridor ahead of the car, and what
 * it is. */
static float obstacle_ahead(game_t *const game, const entity_t *const car, const float look,
                            const entity_t *const ignore, bool *const out_player,
                            const entity_t **const out_blocker)
{
    const vehicle_def_t *const def = vehicle_def(car->model);
    const Vector3 forward = yaw_forward(car->yaw);
    const Vector3 right = yaw_right(car->yaw);
    const float direction = car->forward_speed < -0.5f ? -1.0f : 1.0f;
    float best = 1.0e9f;
    *out_player = false;
    *out_blocker = NULL;
    /* The autopilot drives like a player: it does not stop for people. */
    const entity_t *const own_driver = entity_from_handle_const(game, car->occupants[0]);
    const bool ignore_people =
        own_driver != NULL && (own_driver->flags & ENTITY_FLAG_AUTOPILOT) != 0u;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const other = &game->entities[index];
        if (!entity_is_live(other) || other == car || other == ignore)
        {
            continue;
        }
        float half_width;
        float half_length;
        if (other->kind == ENTITY_KIND_VEHICLE)
        {
            const vehicle_def_t *const other_def = vehicle_def(other->model);
            half_width = other_def->size.x * 0.5f;
            half_length = other_def->size.z * 0.5f;
        }
        else if (other->kind == ENTITY_KIND_HUMAN && other->state != HUMAN_STATE_IN_VEHICLE &&
                 other->state != HUMAN_STATE_DEAD && !ignore_people)
        {
            half_width = 0.4f;
            half_length = 0.4f;
        }
        else
        {
            continue;
        }
        const float dx = other->position.x - car->position.x;
        const float dz = other->position.z - car->position.z;
        if (fabsf(dx) > look + 6.0f || fabsf(dz) > look + 6.0f)
        {
            continue;
        }
        const float along = (dx * forward.x + dz * forward.z) * direction;
        const float side = dx * right.x + dz * right.z;
        if (along <= 0.0f || along > look + def->size.z * 0.5f + half_length)
        {
            continue;
        }
        /* Tight corridor: cars parked at the curb sit just outside it. */
        if (fabsf(side) > def->size.x * 0.5f + half_width + 0.15f)
        {
            continue;
        }
        const float gap = along - def->size.z * 0.5f - half_length;
        if (gap < best)
        {
            best = gap;
            *out_blocker = other;
            const bool is_player = (other->flags & ENTITY_FLAG_PLAYER) != 0u;
            const entity_t *const driver = other->kind == ENTITY_KIND_VEHICLE
                                               ? entity_from_handle_const(game, other->occupants[0])
                                               : NULL;
            *out_player =
                is_player || (driver != NULL && (driver->flags & ENTITY_FLAG_PLAYER) != 0u);
        }
    }
    return best;
}

/* For a car inside a block: a point just past the curb, out of one of the
 * four sides with nothing solid in the way.  Sides the car already faces
 * are preferred, and the point slides along the street toward `hint`
 * (where the lane logic wants to go) so the car leaves already turning
 * the right way.  False when the car is on a road. */
static bool block_exit(const game_t *const game, const entity_t *const car, const Vector3 hint,
                       Vector3 *const out_exit)
{
    int block_x;
    int block_z;
    if (!city_block_at(car->position.x, car->position.z, &block_x, &block_z))
    {
        return false;
    }
    const Rectangle curb = city_block_curb_rect(block_x, block_z);
    const float margin = 3.0f;
    const Vector3 exits[4] =
    {
        {
            car->position.x, 0.0f, curb.y - margin
        }
        ,
        {
            car->position.x, 0.0f, curb.y + curb.height + margin
        }
        ,
        {
            curb.x - margin, 0.0f, car->position.z
        }
        ,
        {
            curb.x + curb.width + margin, 0.0f, car->position.z
        }
        ,
    }
    ;
    const Vector3 forward = yaw_forward(car->yaw);
    const Vector3 from =
    {
        car->position.x, car->position.y + 1.0f, car->position.z
    }
    ;
    float best = 1.0e9f;
    for (int side = 0; side < 4; ++side)
    {
        const float dx = exits[side].x - car->position.x;
        const float dz = exits[side].z - car->position.z;
        const float distance = sqrtf(dx * dx + dz * dz) + 0.01f;
        const float facing = (dx * forward.x + dz * forward.z) / distance;
        const Vector3 dir =
        {
            dx / distance, 0.0f, dz / distance
        }
        ;
        const city_hit_t hit = city_raycast(&game->city, from, dir, distance, BOX_FLAG_SOLID);
        if (hit.hit && hit.box >= 0)
        {
            continue;
        }
        const float cost = distance + (1.0f - facing) * 25.0f;
        if (cost < best)
        {
            best = cost;
            Vector3 exit = exits[side];
            if (side < 2)
            {
                exit.x += fmaxf(-12.0f, fminf(12.0f, hint.x - car->position.x));
            }
            else
            {
                exit.z += fmaxf(-12.0f, fminf(12.0f, hint.z - car->position.z));
            }
            *out_exit = exit;
        }
    }
    return best < 1.0e8f;
}

/* Lets everyone out and turns them on the player. */
static void unload(game_t *const game, entity_t *const car)
{
    for (int seat = 0; seat <= MAX_SEATS; ++seat)
    {
        entity_t *const person = entity_from_handle(game, car->occupants[seat]);
        if (person == NULL)
        {
            continue;
        }
        vehicle_exit(game, person);
        const ai_style_t style =
            person->faction == FACTION_POLICE ? AI_STYLE_POLICE : AI_STYLE_GRUNT;
        if (person->brain_index < 0)
        {
            ai_attach(game, person, style);
        }
        ai_engage_player(game, person, pl_random_float_range(0.6f, 1.3f));
    }
    car->drive_mode = DRIVE_NONE;
    car->ctl_throttle = 0.0f;
    car->ctl_brake = 1.0f;
}

void traffic_drive(game_t *const game, entity_t *const car, const float dt)
{
    entity_t *const driver = vehicle_driver(game, car);
    const bool human_driver = driver != NULL && (driver->flags & ENTITY_FLAG_PLAYER) != 0u &&
                              (driver->flags & ENTITY_FLAG_AUTOPILOT) == 0u;
    if (driver == NULL || human_driver || car->drive_mode == DRIVE_NONE ||
        !vehicle_is_drivable(car))
    {
        return;
    }
    ensure_edge(game, car);
    const float speed = car->forward_speed;

    /* Scared drivers floor it for a while after being shot at. */
    if (car->hit_flash > 0.0f && car->drive_mode == DRIVE_TRAFFIC &&
        driver->faction == FACTION_NONE)
    {
        car->drive_mode = DRIVE_FLEE;
        car->route_timer = 20.0f;
        car->horn_timer = 1.0f;
    }

    entity_t *const player = game_nearest_player(game, car->position, true);
    const entity_t *chase_target = NULL;
    const entity_t *const assigned = entity_from_handle_const(game, car->target);
    if (car->drive_mode == DRIVE_CHASE && assigned != NULL)
    {
        /* A specific quarry (the autopilot running down a van). */
        chase_target = assigned;
        car->drive_goal = chase_target->position;
    }
    else if (car->drive_mode == DRIVE_CHASE && player != NULL && human_alive(player))
    {
        chase_target = player->state == HUMAN_STATE_IN_VEHICLE
                           ? entity_from_handle_const(game, player->vehicle)
                           : player;
        if (chase_target == NULL)
        {
            chase_target = player;
        }
        car->drive_goal = chase_target->position;
    }

    /* Ambient police notice a wanted player. */
    if (car->drive_mode == DRIVE_TRAFFIC && car->model == VEHICLE_POLICE && game->heat.level > 0 &&
        player != NULL && human_alive(player))
    {
        const float dx = player->position.x - car->position.x;
        const float dz = player->position.z - car->position.z;
        if (dx * dx + dz * dz < 70.0f * 70.0f)
        {
            traffic_set_destination(game, car, player->position, DRIVE_CHASE);
            car->flags |= ENTITY_FLAG_SIREN;
            return;
        }
    }

    const float engine_speed = vehicle_effective_top_speed(car);
    float desired = car->drive_mode == DRIVE_FLEE ? car->cruise_speed * 1.8f : car->cruise_speed;
    desired = fminf(desired, engine_speed * 0.9f);
    if (car->drive_mode == DRIVE_CHASE || car->drive_mode == DRIVE_RESPOND)
    {
        desired = engine_speed * 0.62f;
    }
    if (car->drive_mode == DRIVE_FLEE)
    {
        car->route_timer -= dt;
        if (car->route_timer <= 0.0f)
        {
            car->drive_mode = DRIVE_TRAFFIC;
        }
    }

    Vector3 target;
    bool direct = false;
    const float goal_dx = car->drive_goal.x - car->position.x;
    const float goal_dz = car->drive_goal.z - car->position.z;
    const float goal_distance = sqrtf(goal_dx * goal_dx + goal_dz * goal_dz);

    if (car->drive_mode == DRIVE_CHASE && chase_target != NULL &&
        goal_distance < PURSUIT_DISTANCE &&
        city_line_clear(
            &game->city,
            CLITERAL(Vector3)
            {
                car->position.x, car->position.y + 1.2f, car->position.z
            }
            ,
            CLITERAL(Vector3)
            {
                chase_target->position.x, chase_target->position.y + 1.0f,
                               chase_target->position.z
                               }
                               ,
            BOX_FLAG_SHOTS | BOX_FLAG_BUILDING))
    {
        /* Pursuit: straight at them (leading a moving car). */
        direct = true;
        target =
            CLITERAL(Vector3)
            {
                chase_target->position.x + chase_target->velocity.x * 0.6f, 0.0f,
                               chase_target->position.z + chase_target->velocity.z * 0.6f
                               }
                               ;
        const bool on_foot = chase_target->kind == ENTITY_KIND_HUMAN;
        if (on_foot)
        {
            /* Pull up short of the suspect, then pile out. */
            desired = fminf(engine_speed * 0.5f,
                            fmaxf(0.0f, goal_distance - UNLOAD_DISTANCE) * 0.8f + 2.0f);
            if (goal_distance < UNLOAD_DISTANCE + 2.0f && fabsf(car->forward_speed) < 4.0f)
            {
                unload(game, car);
                return;
            }
        }
        else
        {
            desired = engine_speed;
        }
    }
    else if (routed(car) && car->route_next < 0 &&
             (goal_distance < 30.0f ||
              (goal_distance < 70.0f && road_nearest_node(car->position) == car->route_to &&
               flat_to_node(car) < 10.0f)))
    {
        /* Last stretch to the destination. */
        direct = true;
        target = car->drive_goal;
        desired = fminf(desired, goal_distance * 0.7f);
        if (goal_distance < (car->drive_mode == DRIVE_RESPOND ? UNLOAD_DISTANCE : 4.0f))
        {
            if (car->drive_mode == DRIVE_RESPOND || car->drive_mode == DRIVE_CHASE)
            {
                unload(game, car);
            }
            else
            {
                car->ctl_throttle = 0.0f;
                car->ctl_brake = 1.0f;
                car->ctl_steer = 0.0f;
            }
            return;
        }
    }
    else
    {
        if (routed(car))
        {
            car->route_timer -= dt;
            if (car->route_timer <= 0.0f || (car->route_next < 0 && goal_distance >= 30.0f))
            {
                plan_route(car);
            }
        }
        advance_passed_turns(game, car);
        const int a = car->route_from;
        const int b = car->route_to;
        const int c = car->route_next;
        const Vector3 turn = road_turn_point(a, b, c);
        const Vector3 lane_dir = road_direction(a, b);
        const Vector3 lane_start = road_lane_point(a, b, 0.0f);
        const float along = (car->position.x - lane_start.x) * lane_dir.x +
                            (car->position.z - lane_start.z) * lane_dir.z;
        const float turn_along =
            (turn.x - lane_start.x) * lane_dir.x + (turn.z - lane_start.z) * lane_dir.z;
        const float remaining = turn_along - along;
        const bool signal_stop = c >= 0 &&
                                 traffic_signal_state(game, b, fabsf(lane_dir.x) > 0.5f) !=
                                     TRAFFIC_SIGNAL_GREEN &&
                                 remaining > -5.5f;
        if (signal_stop)
        {
            const float stop_along = turn_along - TRAFFIC_SIGNAL_STOP_DISTANCE;
            target = CLITERAL(Vector3)
            {
                lane_start.x + lane_dir.x * stop_along, 0.0f,
                lane_start.z + lane_dir.z * stop_along
            };
            const float braking_distance = fmaxf(0.0f, remaining - TRAFFIC_SIGNAL_STOP_DISTANCE);
            desired = fminf(desired, sqrtf(2.0f * CAR_BRAKE * braking_distance) * 0.78f);
        }
        const float look = 5.0f + fabsf(speed) * 0.45f;
        const float reach = along + look;
        if (signal_stop)
        {
            /* Hold the target behind the stop line until the approach is green. */
        }
        else if (reach <= turn_along || c < 0)
        {
            const float clamped = c < 0 ? fminf(reach, turn_along) : reach;
            target = CLITERAL(Vector3)
            {
                lane_start.x + lane_dir.x * clamped, 0.0f,
                                        lane_start.z + lane_dir.z * clamped
                                        }
                                        ;
        }
        else
        {
            const Vector3 next_dir = road_direction(b, c);
            const float over = reach - turn_along;
            target =
                CLITERAL(Vector3)
                {
                    turn.x + next_dir.x * over, 0.0f, turn.z + next_dir.z * over
                }
                ;
        }
        /* Slow for corners and U-turns. */
        if (c >= 0)
        {
            const Vector3 next_dir = road_direction(b, c);
            const float straightness = lane_dir.x * next_dir.x + lane_dir.z * next_dir.z;
            if (straightness < 0.5f && remaining < TURN_SLOW_DISTANCE)
            {
                const vehicle_def_t *const handling = vehicle_def(car->model);
                const float severity = fmaxf(0.0f, fminf(1.0f, (0.5f - straightness) / 1.5f));
                const float agility = fmaxf(
                    0.65f, fminf(1.2f, sqrtf(4.0f / handling->wheelbase) *
                                          sqrtf(1500.0f / handling->mass)));
                const float chase_factor = car->drive_mode == DRIVE_CHASE ? 1.35f : 1.0f;
                const float turn_base = TRAFFIC_TURN_SPEED + 1.5f - severity * 3.5f;
                const float corner_speed =
                    fminf(turn_base * agility * chase_factor, engine_speed * 0.55f);
                const float blend = fmaxf(0.0f, remaining) / TURN_SLOW_DISTANCE;
                desired = fminf(desired, corner_speed + (desired - corner_speed) * blend);
            }
        }

        /* Still inside a block (a yard, a lot, the forecourt it was parked
         * in): leave by the clearest straight way out to the street first,
         * rather than aiming at the lane through whatever is in between. */
        Vector3 exit;
        if (block_exit(game, car, target, &exit))
        {
            target = exit;
            desired = fminf(desired, 6.0f);
        }
    }

    /* Traffic ahead. */
    bool blocked_by_player = false;
    const entity_t *blocker = NULL;
    const float look = 6.0f + fabsf(speed) * 1.3f;
    const entity_t *const ignore = direct ? chase_target : NULL;
    const float gap = obstacle_ahead(game, car, look, ignore, &blocked_by_player, &blocker);

    /* Something that is not going anywhere (parked, abandoned, burned
     * out): pull out into the other lane and go round it. */
    const bool stationary = blocker != NULL && blocker->kind == ENTITY_KIND_VEHICLE &&
                            fabsf(blocker->forward_speed) < 0.5f &&
                            ((blocker->flags & (ENTITY_FLAG_WRECKED | ENTITY_FLAG_PARKED)) != 0u ||
                             entity_from_handle_const(game, blocker->occupants[0]) == NULL ||
                             blocker->drive_mode == DRIVE_NONE);
    if (stationary && gap < look + 4.0f)
    {
        const Vector3 right = yaw_right(car->yaw);
        target = CLITERAL(Vector3)
        {
            target.x - right.x * 3.8f, 0.0f, target.z - right.z * 3.8f
        }
        ;
        desired = fminf(desired, 6.0f);
        if (gap < 1.0f)
        {
            desired = fminf(desired, 2.0f);
        }
    }
    else if (gap < look)
    {
        const float allowed = fmaxf(0.0f, (gap - 2.0f) * 0.9f);
        if (car->drive_mode != DRIVE_CHASE || !direct)
        {
            desired = fminf(desired, allowed);
        }
    }

    /* Steering toward the target. */
    const float target_yaw =
        yaw_from_direction(target.x - car->position.x, target.z - car->position.z);
    float error = wrap_angle(target_yaw - car->yaw);
    float steer = -error * 2.4f;

    /* Stuck behind something: back up and swing round it. */
    if (car->reverse_timer > 0.0f)
    {
        car->reverse_timer -= dt;
        car->ctl_throttle = -0.8f;
        car->ctl_brake = 0.0f;
        car->ctl_steer = steer > 0.0f ? -1.0f : 1.0f;
        car->ctl_handbrake = false;
        return;
    }
    /* Stuck: wedged behind something, or flooring it against a wall. */
    if (fabsf(speed) < 0.5f && ((desired < 1.0f && gap < 4.0f) || desired > 2.0f))
    {
        car->stuck_timer += dt;
        if (blocked_by_player && car->stuck_timer > 1.5f && car->horn_timer <= 0.0f &&
            pl_random_chance(0.02f))
        {
            car->horn_timer = 0.6f;
        }
        if (car->stuck_timer > STUCK_SECONDS + (blocked_by_player ? 4.0f : 0.0f))
        {
            car->reverse_timer = 1.4f;
            car->stuck_timer = STUCK_SECONDS * 0.5f;
        }
    }
    else if (fabsf(speed) > 1.0f)
    {
        car->stuck_timer = fmaxf(0.0f, car->stuck_timer - dt * 2.0f);
    }

    if (steer > 1.0f)
    {
        steer = 1.0f;
    }
    if (steer < -1.0f)
    {
        steer = -1.0f;
    }
    /* Big heading error: slow down so the turn can be made. */
    if (fabsf(error) > 0.7f)
    {
        desired = fminf(desired, 6.0f);
    }
    const float diff = desired - speed;
    if (diff > 0.0f)
    {
        car->ctl_throttle = fminf(1.0f, diff * 0.4f + 0.15f);
        car->ctl_brake = 0.0f;
    }
    else
    {
        car->ctl_throttle = 0.0f;
        car->ctl_brake = fminf(1.0f, -diff * 0.35f);
    }
    if (desired < 0.3f && fabsf(speed) < 0.6f)
    {
        car->ctl_brake = 1.0f;
    }
    car->ctl_steer = steer;
    car->ctl_handbrake = false;
}

/* ========================================================================== */
/* Population                                                                 */
/* ========================================================================== */

static bool car_is_ambient(const game_t *const game, const entity_t *const car)
{
    if ((car->flags & ENTITY_FLAG_MISSION) != 0u)
    {
        return false;
    }
    for (int seat = 0; seat <= MAX_SEATS; ++seat)
    {
        const entity_t *const person = entity_from_handle_const(game, car->occupants[seat]);
        if (person != NULL && (person->flags & (ENTITY_FLAG_PLAYER | ENTITY_FLAG_MISSION)) != 0u)
        {
            return false;
        }
    }
    return true;
}

static void despawn_car(game_t *const game, entity_t *const car)
{
    for (int seat = 0; seat <= MAX_SEATS; ++seat)
    {
        entity_t *const person = entity_from_handle(game, car->occupants[seat]);
        if (person != NULL)
        {
            entity_destroy(person);
        }
        car->occupants[seat] = ENTITY_HANDLE_NONE;
    }
    if (car->parking_slot >= 0 && car->parking_slot < MAX_CITY_MARKERS)
    {
        game->traffic.parking_used[car->parking_slot] = false;
        game->traffic.parking_cooldown[car->parking_slot] = 30.0f;
    }
    entity_destroy(car);
}

static void spawn_parked(game_t *const game, const Vector3 center, const float dt)
{
    traffic_state_t *const traffic = &game->traffic;
    for (int index = 0; index < game->city.marker_count; ++index)
    {
        const city_marker_t *const marker = &game->city.markers[index];
        if (marker->kind != MARKER_PARKING)
        {
            continue;
        }
        if (traffic->parking_cooldown[index] > 0.0f)
        {
            traffic->parking_cooldown[index] -= dt;
            continue;
        }
        if (traffic->parking_used[index])
        {
            continue;
        }
        const float dx = marker->position.x - center.x;
        const float dz = marker->position.z - center.z;
        const float distance_sq = dx * dx + dz * dz;
        if (distance_sq > PARKED_SPAWN_RADIUS * PARKED_SPAWN_RADIUS)
        {
            continue;
        }
        if (distance_sq < 45.0f * 45.0f && crowd_point_in_view(game, marker->position))
        {
            continue;
        }
        if (!pl_random_chance(0.6f) || nearest_vehicle(game, marker->position) < 5.0f)
        {
            traffic->parking_cooldown[index] = 90.0f;
            continue;
        }
        const district_t district =
            city_district_at(&game->city, marker->position.x, marker->position.z);
        vehicle_model_t model = random_model(district);
        if (model == VEHICLE_POLICE || model == VEHICLE_TRUCK)
        {
            model = VEHICLE_SEDAN;
        }
        entity_t *const car = vehicle_spawn(game, model, marker->position, marker->yaw,
                                            CLITERAL(Color)
                                            {
                                                0, 0, 0, 0
                                            }
                                            );
        if (car == NULL)
        {
            return;
        }
        car->flags |= ENTITY_FLAG_PARKED;
        car->parking_slot = index;
        traffic->parking_used[index] = true;
        return; /* one per step is plenty */
    }
}

void traffic_update(game_t *const game, const float dt)
{
    traffic_state_t *const traffic = &game->traffic;
    /* Each spawn round fills in around one member of the crew, in turn. */
    const entity_t *anchor = NULL;
    for (int tries = 0; tries <= MAX_PLAYERS && anchor == NULL; ++tries)
    {
        anchor = game_slot_player_const(game, traffic->anchor_slot);
        if (anchor == NULL)
        {
            traffic->anchor_slot = (traffic->anchor_slot + 1) % MAX_PLAYERS;
        }
    }
    if (anchor == NULL)
    {
        return;
    }
    const Vector3 center = anchor->position;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const entity_t *const player = game_slot_player_const(game, slot);
        if (player != NULL && player->state == HUMAN_STATE_IN_VEHICLE)
        {
            traffic->player_cars[slot] = player->vehicle;
        }
    }

    int moving = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const car = &game->entities[index];
        if (!entity_is_live(car) || car->kind != ENTITY_KIND_VEHICLE)
        {
            continue;
        }
        traffic_drive(game, car, dt);

        /* A parked car that has been moved frees its slot. */
        if (car->parking_slot >= 0 && car->parking_slot < game->city.marker_count)
        {
            const Vector3 slot = game->city.markers[car->parking_slot].position;
            const float sx = car->position.x - slot.x;
            const float sz = car->position.z - slot.z;
            if (sx * sx + sz * sz > 16.0f)
            {
                traffic->parking_used[car->parking_slot] = false;
                traffic->parking_cooldown[car->parking_slot] = 60.0f;
                car->parking_slot = -1;
            }
        }

        if (!car_is_ambient(game, car))
        {
            continue;
        }
        const float nearest = game_nearest_player_distance(game, car->position);
        const float distance_sq = nearest * nearest;
        bool is_player_car = false;
        for (int slot = 0; slot < MAX_PLAYERS; ++slot)
        {
            is_player_car = is_player_car || entity_handle_equals(entity_get_handle(game, car),
                                                                  traffic->player_cars[slot]);
        }
        const float limit =
            (car->flags & ENTITY_FLAG_PARKED) != 0u ? PARKED_DESPAWN : TRAFFIC_DESPAWN;
        if (distance_sq > limit * limit && !(is_player_car && distance_sq < 250.0f * 250.0f))
        {
            despawn_car(game, car);
            continue;
        }
        if ((car->flags & ENTITY_FLAG_WRECKED) != 0u && car->wreck_timer < 0.0f &&
            !crowd_point_in_view(game, car->position))
        {
            despawn_car(game, car);
            continue;
        }
        if (car->stuck_timer > ABANDON_STUCK_SECONDS && !crowd_point_in_view(game, car->position))
        {
            despawn_car(game, car);
            continue;
        }
        const float ax = car->position.x - center.x;
        const float az = car->position.z - center.z;
        if ((car->drive_mode == DRIVE_TRAFFIC || car->drive_mode == DRIVE_FLEE) &&
            ax * ax + az * az < TRAFFIC_DESPAWN * TRAFFIC_DESPAWN)
        {
            ++moving;
        }
    }

    traffic->spawn_timer -= dt;
    if (traffic->spawn_timer > 0.0f)
    {
        return;
    }
    const int crew = game_player_count(game);
    traffic->spawn_timer = SPAWN_INTERVAL / (float)(crew > 0 ? crew : 1);
    traffic->anchor_slot = (traffic->anchor_slot + 1) % MAX_PLAYERS; /* next round: someone else */
    spawn_parked(game, center, SPAWN_INTERVAL);
    const float night = game_night_factor(game);
    const int target = (int)((float)TRAFFIC_TARGET * (1.0f - 0.35f * night));
    if (moving < target)
    {
        int a;
        int b;
        float along;
        if (pick_lane_spot(game, center, TRAFFIC_SPAWN_MIN, TRAFFIC_SPAWN_MAX, true, &a, &b,
                           &along))
        {
            const district_t district = city_district_at(
                &game->city, road_node_position(a).x + 1.0f, road_node_position(a).z + 1.0f);
            const vehicle_model_t model = random_model(district);
            const faction_t faction = model == VEHICLE_POLICE ? FACTION_POLICE : FACTION_NONE;
            const int passengers = model == VEHICLE_POLICE ? 1 : (pl_random_chance(0.2f) ? 1 : 0);
            traffic_spawn_car(game, model, a, b, along, faction, passengers, DRIVE_TRAFFIC);
        }
    }
}

void traffic_clear_ambient(game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const car = &game->entities[index];
        if (entity_is_live(car) && car->kind == ENTITY_KIND_VEHICLE && car_is_ambient(game, car))
        {
            despawn_car(game, car);
        }
    }
    memset(game->traffic.parking_used, 0, sizeof(game->traffic.parking_used));
    memset(game->traffic.parking_cooldown, 0, sizeof(game->traffic.parking_cooldown));
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        game->traffic.player_cars[slot] = ENTITY_HANDLE_NONE;
    }
}
