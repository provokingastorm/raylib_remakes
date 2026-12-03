/*
 * mission.c
 * ----------------------------------------------------------------------------
 * The mission runner (see mission.h).
 * ----------------------------------------------------------------------------
 */

#include "mission.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "petelib_random.h"

#include "ai.h"
#include "audio.h"
#include "crowd.h"
#include "game.h"
#include "human.h"
#include "interior.h"
#include "roads.h"
#include "save.h"
#include "traffic.h"
#include "vehicle.h"

#define DIALOGUE_LINE_SECONDS 7.0f
#define RESULT_SECONDS 4.5f
#define ANY_CAR VEHICLE_COUNT

static const mission_step_t *current_step(const game_t *const game)
{
    const mission_def_t *const def = mission_def(game->mission.active);
    if (def == NULL || game->mission.step < 0 || game->mission.step >= def->step_count)
    {
        return NULL;
    }
    return &def->steps[game->mission.step];
}

static bool mission_world_available(const game_t *const game, const mission_def_t *const def)
{
    for (int index = 0; index < def->step_count; ++index)
    {
        const mission_step_t *const step = &def->steps[index];
        if (step->kind == STEP_DISARM_BOMB &&
            (step->interior < 0 || step->interior >= MAX_INTERIORS ||
             step->spot < 0 || step->spot >= SPOT_COUNT ||
             !game->city.interiors[step->interior].valid || !game->city.spot_valid[step->spot]))
        {
            return false;
        }
    }
    return true;
}

static float flat_distance(const Vector3 a, const Vector3 b)
{
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return sqrtf(dx * dx + dz * dz);
}

void mission_reset(game_t *const game)
{
    memset(&game->mission, 0, sizeof(game->mission));
    game->mission.active = -1;
    game->mission.dialogue_line = -1;
    game->mission.car = ENTITY_HANDLE_NONE;
    game->mission.boss = ENTITY_HANDLE_NONE;
}

int mission_offered_by(const game_t *const game, const contact_t contact)
{
    if (game->mission.phase != MISSION_PHASE_IDLE)
    {
        return -1;
    }
    const int next = game->progress.missions_done;
    const mission_def_t *const def = mission_def(next);
    if (def == NULL || def->contact != contact || !mission_world_available(game, def))
    {
        return -1;
    }
    return next;
}

/* ========================================================================== */
/* Spawning                                                                   */
/* ========================================================================== */

static void tag(game_t *const game, entity_t *const entity)
{
    entity->flags |= ENTITY_FLAG_MISSION;
    entity->group = game->mission.group;
}

static void spawn_squad(game_t *const game, const mission_squad_t *const squad, const spot_t spot)
{
    const Vector3 center = game->city.spots[spot];
    int posts[64];
    int post_count = 0;
    if (squad->use_guard_posts)
    {
        for (int index = 0; index < game->city.marker_count && post_count < 64; ++index)
        {
            const city_marker_t *const marker = &game->city.markers[index];
            if (marker->kind == MARKER_GUARD && marker->data == GUARD_GROUP_SPOT(spot))
            {
                posts[post_count++] = index;
            }
        }
    }
    for (int member = 0; member < squad->count; ++member)
    {
        Vector3 position;
        if (member < post_count)
        {
            position = game->city.markers[posts[member]].position;
        }
        else
        {
            const float angle = pl_random_float_range(0.0f, 2.0f * PI);
            const float radius = pl_random_float_range(0.0f, squad->spread);
            const Vector3 guess =
            {
                center.x + sinf(angle) * radius, CURB_HEIGHT,
                                    center.z + cosf(angle) * radius
                                    }
                                    ;
            position = nav_nearest_walkable(&game->nav, guess, 6.0f);
        }
        const bool is_boss = squad->boss && member == 0;
        const weapon_id_t weapon = squad->weapons[member % 3];
        const ai_style_t style = is_boss                    ? AI_STYLE_BOSS
                                 : weapon == WEAPON_SHOTGUN ? AI_STYLE_ENFORCER
                                 : weapon == WEAPON_RIFLE   ? AI_STYLE_MARKSMAN
                                                            : AI_STYLE_GRUNT;
        entity_t *const person =
            crowd_spawn_combatant(game, squad->faction, position, weapon, style);
        if (person == NULL)
        {
            continue;
        }
        tag(game, person);
        person->home = position;
        person->home_radius = 3.0f;
        if (squad->armored)
        {
            person->flags |= ENTITY_FLAG_ARMORED;
        }
        if (is_boss)
        {
            person->flags |= ENTITY_FLAG_BOSS | ENTITY_FLAG_ARMORED;
            person->max_health = BOSS_HEALTH;
            person->health = BOSS_HEALTH;
            person->shirt = CLITERAL(Color)
            {
                230, 226, 214, 255
            }
            ;
            game->mission.boss = entity_get_handle(game, person);
        }
        if (squad->hostile_now)
        {
            ai_engage_player(game, person, pl_random_float_range(0.8f, 1.8f));
        }
    }
}

static void spawn_chaser(game_t *const game, const faction_t faction)
{
    const entity_t *const mission_car = entity_from_handle_const(game, game->mission.car);
    const entity_t *const player =
        mission_car != NULL
            ? mission_car
            : game_nearest_player_const(game, game->city.spots[SPOT_SAFEHOUSE], true);
    if (player == NULL)
    {
        return;
    }
    for (int attempt = 0; attempt < 12; ++attempt)
    {
        const float angle = pl_random_float_range(0.0f, 2.0f * PI);
        const Vector3 guess =
        {
            player->position.x + sinf(angle) * 70.0f, 0.0f,
                                player->position.z + cosf(angle) * 70.0f
                                }
                                ;
        if (!city_on_land(guess.x, guess.z))
        {
            continue;
        }
        int a;
        int b;
        float along;
        road_nearest_lane(guess, &a, &b, &along);
        entity_t *const car = traffic_spawn_car(
            game, VEHICLE_SEDAN, a, b, fmaxf(12.0f, fminf(50.0f, along)), faction, 1, DRIVE_CHASE);
        if (car == NULL)
        {
            return;
        }
        car->paint = faction_color(faction);
        tag(game, car);
        for (int seat = 0; seat <= MAX_SEATS; ++seat)
        {
            entity_t *const person = entity_from_handle(game, car->occupants[seat]);
            if (person != NULL)
            {
                tag(game, person);
                person->flags |= ENTITY_FLAG_HOSTILE;
            }
        }
        return;
    }
}

static void spawn_vans(game_t *const game, const mission_step_t *const step)
{
    int nodes[ROAD_NODE_COUNT];
    int node_count = 0;
    for (int node = 0; node < ROAD_NODE_COUNT; ++node)
    {
        if (road_node_in_district(&game->city, node, step->district))
        {
            nodes[node_count++] = node;
        }
    }
    game->mission.cars_total = 0;
    game->mission.cars_destroyed = 0;
    for (int van = 0; van < step->count && node_count > 0; ++van)
    {
        for (int attempt = 0; attempt < 20; ++attempt)
        {
            const int a = nodes[GetRandomValue(0, node_count - 1)];
            int neighbors[4];
            const int count = road_neighbors(a, neighbors);
            const int b = neighbors[GetRandomValue(0, count - 1)];
            if (!road_node_in_district(&game->city, b, step->district))
            {
                continue;
            }
            entity_t *const car =
                traffic_spawn_car(game, step->car_model, a, b, 20.0f, step->squad.faction,
                                  step->squad.count - 1, DRIVE_TRAFFIC);
            if (car == NULL)
            {
                break;
            }
            car->district_lock = (int)step->district;
            car->paint = CLITERAL(Color)
            {
                60, 56, 52, 255
            }
            ;
            car->cruise_speed = 10.0f;
            tag(game, car);
            for (int seat = 0; seat <= MAX_SEATS; ++seat)
            {
                entity_t *const person = entity_from_handle(game, car->occupants[seat]);
                if (person != NULL)
                {
                    tag(game, person);
                }
            }
            ++game->mission.cars_total;
            break;
        }
    }
}

static void spawn_wave(game_t *const game, const mission_step_t *const step)
{
    const Vector3 center = game->city.spots[step->spot];
    Vector3 origin;
    if (!crowd_find_spawn_point(game, center, 40.0f, 55.0f, true, &origin))
    {
        return;
    }
    mission_squad_t squad = step->squad;
    squad.use_guard_posts = false;
    squad.hostile_now = true;
    /* spawn_squad centers on a spot, so stand the wave at `origin`. */
    for (int member = 0; member < squad.count; ++member)
    {
        const Vector3 at = nav_nearest_walkable(
            &game->nav,
            CLITERAL(Vector3)
            {
                origin.x + pl_random_float_range(-3.0f, 3.0f), origin.y,
                               origin.z + pl_random_float_range(-3.0f, 3.0f)
                               }
                               ,
            4.0f);
        const weapon_id_t weapon = squad.weapons[member % 3];
        entity_t *const person =
            crowd_spawn_combatant(game, squad.faction, at, weapon,
                                  weapon == WEAPON_SHOTGUN ? AI_STYLE_ENFORCER : AI_STYLE_GRUNT);
        if (person == NULL)
        {
            continue;
        }
        tag(game, person);
        ai_engage_player(game, person, pl_random_float_range(0.5f, 1.5f));
        person->target_unseen = 1.0f;
        person->target_last_known = center;
    }
}

/* ========================================================================== */
/* Flow                                                                       */
/* ========================================================================== */

static int count_alive(const game_t *const game)
{
    int alive = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const person = &game->entities[index];
        if (entity_is_live(person) && person->kind == ENTITY_KIND_HUMAN &&
            person->group == game->mission.group && (person->flags & ENTITY_FLAG_MISSION) != 0u &&
            human_alive(person))
        {
            ++alive;
        }
    }
    return alive;
}

static void make_group_hostile(game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const person = &game->entities[index];
        if (entity_is_live(person) && person->kind == ENTITY_KIND_HUMAN &&
            person->group == game->mission.group && (person->flags & ENTITY_FLAG_MISSION) != 0u)
        {
            person->flags |= ENTITY_FLAG_HOSTILE;
        }
    }
}

/* Mission entities go back to being ordinary world entities. */
static void release_entities(game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (entity_is_live(entity) && (entity->flags & ENTITY_FLAG_MISSION) != 0u &&
            entity->group == game->mission.group)
        {
            entity->flags &= ~ENTITY_FLAG_MISSION;
            entity->group = 0;
        }
    }
}

static void begin_step(game_t *const game)
{
    mission_state_t *const mission = &game->mission;
    const mission_step_t *const step = current_step(game);
    mission->step_time = 0.0f;
    mission->step_started = true;
    if (step == NULL)
    {
        return;
    }
    if (step->squad_on_start && step->kind != STEP_SURVIVE && step->kind != STEP_DESTROY_CARS)
    {
        spawn_squad(game, &step->squad, step->spot);
    }
    switch (step->kind)
    {
    case STEP_ENTER_CAR:
        if (step->car_model != ANY_CAR)
        {
            const Vector3 at = game->city.spots[step->spot];
            entity_t *const car = vehicle_spawn(
                game, step->car_model, CLITERAL(Vector3)
                {
                    at.x, 0.0f, at.z
                }
                ,
                game->city.spot_yaw[step->spot], CLITERAL(Color)
                {
                    210, 120, 30, 255
                }
                );
            if (car != NULL)
            {
                /* Armored: it has to survive the guards and the chase. */
                car->max_health *= 2.5f;
                car->health = car->max_health;
                tag(game, car);
                mission->car = entity_get_handle(game, car);
            }
        }
        break;
    case STEP_DELIVER:
        if (step->chasers != FACTION_NONE)
        {
            spawn_chaser(game, step->chasers);
        }
        break;
    case STEP_DESTROY_CARS:
        spawn_vans(game, step);
        break;
    case STEP_SURVIVE:
        mission->waves_sent = 0;
        mission->wave_timer = 3.0f;
        break;
    default:
        break;
    }
}

static void pass(game_t *const game)
{
    mission_state_t *const mission = &game->mission;
    const mission_def_t *const def = mission_def(mission->active);
    mission->phase = MISSION_PHASE_PASSED;
    mission->phase_time = 0.0f;
    if (mission->active + 1 > game->progress.missions_done)
    {
        game->progress.missions_done = mission->active + 1;
    }
    char reward[48];
    snprintf(reward, sizeof(reward), "%s   +$%d", def->title, def->reward);
    hud_banner(game, "MISSION PASSED", reward, CLITERAL(Color)
    {
        255, 210, 90, 255
    }
    );
    if (def->outro != NULL)
    {
        hud_subtitle(game, def->outro, 6.0f);
    }
    game_add_money(game, def->reward);
    audio_play(game, SFX_MISSION_PASSED, 0.0f);

    /* A delivered car belongs to the contact now. */
    entity_t *const car = entity_from_handle(game, mission->car);
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        entity_t *const player = game_slot_player(game, slot);
        if (car != NULL && player != NULL && player->state == HUMAN_STATE_IN_VEHICLE &&
            entity_handle_equals(player->vehicle, mission->car))
        {
            vehicle_exit(game, player);
        }
    }
    if (car != NULL)
    {
        car->flags |= ENTITY_FLAG_LOCKED;
    }
    release_entities(game);
    if (mission->active == MISSION_COUNT - 1)
    {
        game->progress.finished_story = true;
        game->ending_timer = 0.001f;
        netgame_send_message(game, -1, NET_MESSAGE_ENDING, NULL, 0);
    }
    save_write(game);
}

void mission_fail(game_t *const game, const char *const reason)
{
    mission_state_t *const mission = &game->mission;
    if (mission->phase != MISSION_PHASE_RUNNING && mission->phase != MISSION_PHASE_BRIEFING)
    {
        return;
    }
    mission->phase = MISSION_PHASE_FAILED;
    mission->phase_time = 0.0f;
    mission->dialogue_line = -1;
    mission->fail_reason = reason;
    hud_banner(game, "MISSION FAILED", reason, CLITERAL(Color)
    {
        230, 70, 60, 255
    }
    );
    audio_play(game, SFX_MISSION_FAILED, 0.0f);
    release_entities(game);
}

void mission_start(game_t *const game, const int index)
{
    mission_state_t *const mission = &game->mission;
    const mission_def_t *const def = mission_def(index);
    if (def == NULL || !mission_world_available(game, def))
    {
        return;
    }
    mission->active = index;
    mission->phase = MISSION_PHASE_BRIEFING;
    mission->phase_time = 0.0f;
    mission->step = 0;
    mission->dialogue_line = 0;
    mission->dialogue_time = 0.0f;
    mission->group = MISSION_GROUP + index;
    mission->car = ENTITY_HANDLE_NONE;
    mission->boss = ENTITY_HANDLE_NONE;
    mission->step_started = false;
    audio_play(game, SFX_MISSION_START, 0.0f);
}

void mission_advance_dialogue(game_t *const game)
{
    mission_state_t *const mission = &game->mission;
    if (mission->dialogue_line < 0)
    {
        return;
    }
    const mission_def_t *const def = mission_def(mission->active);
    mission->dialogue_line += 1;
    mission->dialogue_time = 0.0f;
    if (def == NULL || mission->dialogue_line >= MISSION_MAX_LINES ||
        def->lines[mission->dialogue_line] == NULL)
    {
        mission->dialogue_line = -1;
        mission->phase = MISSION_PHASE_RUNNING;
        mission->step = 0;
        begin_step(game);
    }
}

static void complete_step(game_t *const game)
{
    mission_state_t *const mission = &game->mission;
    const mission_def_t *const def = mission_def(mission->active);
    mission->step += 1;
    if (mission->step >= def->step_count)
    {
        pass(game);
        return;
    }
    audio_play(game, SFX_OBJECTIVE, 0.0f);
    begin_step(game);
}

bool mission_bomb_targets_interior(const game_t *const game, const int interior)
{
    const mission_step_t *const step = current_step(game);
    return game->mission.phase == MISSION_PHASE_RUNNING && step != NULL &&
           step->kind == STEP_DISARM_BOMB && step->interior == interior;
}

bool mission_bomb_position(const game_t *const game, Vector3 *const out_position)
{
    const mission_step_t *const step = current_step(game);
    if (game->mission.phase != MISSION_PHASE_RUNNING || step == NULL ||
        step->kind != STEP_DISARM_BOMB || step->interior < 0 ||
        step->interior >= MAX_INTERIORS)
    {
        return false;
    }
    const city_interior_t *const room = &game->city.interiors[step->interior];
    if (!room->valid)
    {
        return false;
    }
    *out_position = CLITERAL(Vector3)
    {
        room->room_min.x + step->target_x, room->room_min.y + 0.82f,
        room->room_min.z + step->target_z
    };
    return true;
}

bool mission_disarm_bomb(game_t *const game, const entity_t *const player)
{
    Vector3 bomb;
    const mission_step_t *const step = current_step(game);
    if (player == NULL || !human_alive(player) || step == NULL ||
        step->kind != STEP_DISARM_BOMB || !mission_bomb_position(game, &bomb) ||
        interior_at(&game->city, player->position) != step->interior ||
        flat_distance(player->position, bomb) > 2.0f)
    {
        return false;
    }
    complete_step(game);
    return true;
}

/* Co-op: a step is done when any member of the crew does it. */
typedef struct crew_view_s
{
    float to_spot;       /* nearest living player to the step's spot   */
    float to_car;        /* nearest living player to the mission car   */
    bool any_in_car;     /* anyone in any vehicle                      */
    bool in_mission_car; /* anyone in the mission vehicle              */
}
crew_view_t;

static crew_view_t look_at_crew(game_t *const game, const Vector3 spot, const entity_t *const car)
{
    crew_view_t view =
    {
        1.0e9f, 1.0e9f, false, false
    }
    ;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const entity_t *const player = game_slot_player_const(game, slot);
        if (player == NULL || !human_alive(player))
        {
            continue;
        }
        view.to_spot = fminf(view.to_spot, flat_distance(player->position, spot));
        if (car != NULL)
        {
            view.to_car = fminf(view.to_car, flat_distance(player->position, car->position));
        }
        if (player->state == HUMAN_STATE_IN_VEHICLE)
        {
            view.any_in_car = true;
            view.in_mission_car =
                view.in_mission_car ||
                (car != NULL && entity_handle_equals(player->vehicle, game->mission.car));
        }
    }
    return view;
}

static void update_running(game_t *const game, const float dt)
{
    mission_state_t *const mission = &game->mission;
    const mission_step_t *const step = current_step(game);
    if (step == NULL)
    {
        return;
    }
    if (!game_any_player_alive(game))
    {
        mission_fail(game,
                     game_player_count(game) > 1 ? "Your whole crew went down" : "You were killed");
        return;
    }
    mission->step_time += dt;
    if (step->time_limit > 0.0f && mission->step_time > step->time_limit)
    {
        mission_fail(game, step->kind == STEP_DISARM_BOMB ? "The bomb detonated"
                                                          : "You ran out of time");
        return;
    }

    entity_t *const car = entity_from_handle(game, mission->car);
    const bool needs_car =
        step->kind == STEP_DELIVER || (step->kind == STEP_ENTER_CAR && step->car_model != ANY_CAR);
    if (needs_car && (car == NULL || !vehicle_is_drivable(car)))
    {
        mission_fail(game, "The vehicle was destroyed");
        return;
    }
    const Vector3 spot = game->city.spots[step->spot];
    const crew_view_t crew = look_at_crew(game, spot, car);
    const float to_spot = crew.to_spot;
    const bool in_mission_car = crew.in_mission_car;

    switch (step->kind)
    {
    case STEP_GOTO:
        if (to_spot < step->radius)
        {
            complete_step(game);
        }
        break;
    case STEP_ENTER_CAR:
        if (step->car_model == ANY_CAR ? crew.any_in_car : in_mission_car)
        {
            complete_step(game);
        }
        else if (step->squad_on_start && car != NULL && crew.to_car < 30.0f)
        {
            make_group_hostile(game);
        }
        break;
    case STEP_DELIVER:
        if (in_mission_car && to_spot < step->radius && fabsf(car->forward_speed) < 5.0f)
        {
            complete_step(game);
        }
        break;
    case STEP_CLEAR:
        if (to_spot < step->radius + 6.0f)
        {
            make_group_hostile(game);
        }
        if (count_alive(game) == 0)
        {
            complete_step(game);
        }
        break;
    case STEP_KILL_BOSS:
    {
        if (to_spot < step->radius + 6.0f)
        {
            make_group_hostile(game);
        }
        const entity_t *const boss = entity_from_handle_const(game, mission->boss);
        if (boss == NULL || !human_alive(boss))
        {
            complete_step(game);
        }
        break;
    }
    case STEP_DESTROY_CARS:
    {
        int destroyed = 0;
        for (int index = 0; index < MAX_ENTITIES; ++index)
        {
            entity_t *const van = &game->entities[index];
            if (!entity_is_live(van) || van->kind != ENTITY_KIND_VEHICLE ||
                van->group != mission->group)
            {
                continue;
            }
            if (!vehicle_is_drivable(van))
            {
                ++destroyed;
                continue;
            }
            /* Under fire, the crew stops and fights. */
            if (van->hit_flash > 0.0f && vehicle_driver(game, van) != NULL &&
                van->drive_mode != DRIVE_NONE)
            {
                van->drive_mode = DRIVE_NONE;
                for (int seat = 0; seat <= MAX_SEATS; ++seat)
                {
                    entity_t *const person = entity_from_handle(game, van->occupants[seat]);
                    if (person != NULL)
                    {
                        vehicle_exit(game, person);
                        ai_engage_player(game, person, 0.8f);
                    }
                }
            }
        }
        /* Vans that despawned or were never found count as gone too. */
        mission->cars_destroyed = destroyed;
        if (mission->cars_total > 0 && destroyed >= mission->cars_total)
        {
            complete_step(game);
        }
        break;
    }
    case STEP_SURVIVE:
    {
        if (to_spot > step->radius)
        {
            mission_fail(game, game_player_count(game) > 1 ? "Your crew abandoned the diner"
                                                           : "You abandoned the diner");
            return;
        }
        mission->wave_timer -= dt;
        if (mission->waves_sent < step->count && mission->wave_timer <= 0.0f)
        {
            spawn_wave(game, step);
            mission->waves_sent += 1;
            mission->wave_timer = step->seconds / (float)step->count;
        }
        if (mission->step_time >= step->seconds && mission->waves_sent >= step->count &&
            count_alive(game) == 0)
        {
            complete_step(game);
        }
        break;
    }
    case STEP_DISARM_BOMB:
        /* Completed through the interact prompt near the device. */
        break;
    default:
        break;
    }
}

void mission_update(game_t *const game, const float dt)
{
    mission_state_t *const mission = &game->mission;
    mission->alive_count = count_alive(game);
    switch (mission->phase)
    {
    case MISSION_PHASE_BRIEFING:
        mission->dialogue_time += dt;
        if (mission->dialogue_time > DIALOGUE_LINE_SECONDS)
        {
            mission_advance_dialogue(game);
        }
        break;
    case MISSION_PHASE_RUNNING:
        update_running(game, dt);
        break;
    case MISSION_PHASE_PASSED:
    case MISSION_PHASE_FAILED:
        mission->phase_time += dt;
        if (mission->phase_time > RESULT_SECONDS)
        {
            mission->phase = MISSION_PHASE_IDLE;
            mission->active = -1;
            mission->car = ENTITY_HANDLE_NONE;
            mission->boss = ENTITY_HANDLE_NONE;
        }
        break;
    default:
        break;
    }
}

/* ========================================================================== */
/* Queries for the HUD                                                        */
/* ========================================================================== */

bool mission_objective_position(const game_t *const game, Vector3 *const out_position)
{
    const mission_state_t *const mission = &game->mission;
    if (mission->phase != MISSION_PHASE_RUNNING)
    {
        return false;
    }
    const mission_step_t *const step = current_step(game);
    const entity_t *const player = game_player_const(game);
    if (step == NULL || player == NULL)
    {
        return false;
    }
    const entity_t *const car = entity_from_handle_const(game, mission->car);
    switch (step->kind)
    {
    case STEP_ENTER_CAR:
        if (car != NULL)
        {
            *out_position = car->position;
            return true;
        }
        return false;
    case STEP_DELIVER:
        if (car != NULL && !(player->state == HUMAN_STATE_IN_VEHICLE &&
                             entity_handle_equals(player->vehicle, mission->car)))
        {
            *out_position = car->position;
            return true;
        }
        *out_position = game->city.spots[step->spot];
        return true;
    case STEP_KILL_BOSS:
    {
        const entity_t *const boss = entity_from_handle_const(game, mission->boss);
        *out_position = boss != NULL ? boss->position : game->city.spots[step->spot];
        return true;
    }
    case STEP_DISARM_BOMB:
    {
        Vector3 bomb;
        if (!mission_bomb_position(game, &bomb))
        {
            return false;
        }
        *out_position = interior_at(&game->city, player->position) == step->interior
                            ? bomb
                            : game->city.interiors[step->interior].door;
        return true;
    }
    case STEP_DESTROY_CARS:
    {
        float best = 1.0e9f;
        bool found = false;
        for (int index = 0; index < MAX_ENTITIES; ++index)
        {
            const entity_t *const van = &game->entities[index];
            if (!entity_is_live(van) || van->kind != ENTITY_KIND_VEHICLE ||
                van->group != mission->group || !vehicle_is_drivable(van))
            {
                continue;
            }
            const float distance = flat_distance(van->position, player->position);
            if (distance < best)
            {
                best = distance;
                *out_position = van->position;
                found = true;
            }
        }
        return found;
    }
    default:
        *out_position = game->city.spots[step->spot];
        return true;
    }
}

const char *mission_objective_text(const game_t *const game, char *const buffer,
                                   const int buffer_size)
{
    const mission_state_t *const mission = &game->mission;
    if (mission->phase != MISSION_PHASE_RUNNING)
    {
        return NULL;
    }
    const mission_step_t *const step = current_step(game);
    const entity_t *const player = game_player_const(game);
    if (step == NULL || player == NULL)
    {
        return NULL;
    }
    switch (step->kind)
    {
    case STEP_DELIVER:
    {
        /* Fine as long as someone in the crew is behind the wheel. */
        bool crewed = false;
        for (int slot = 0; slot < MAX_PLAYERS; ++slot)
        {
            const entity_t *const member = game_slot_player_const(game, slot);
            crewed = crewed || (member != NULL && member->state == HUMAN_STATE_IN_VEHICLE &&
                                entity_handle_equals(member->vehicle, mission->car));
        }
        if (!crewed)
        {
            snprintf(buffer, (size_t)buffer_size, "Get back in the vehicle");
            return buffer;
        }
        break;
    }
    case STEP_CLEAR:
        snprintf(buffer, (size_t)buffer_size, "%s  (%d left)", step->objective,
                 mission->alive_count);
        return buffer;
    case STEP_DESTROY_CARS:
        snprintf(buffer, (size_t)buffer_size, "%s  (%d/%d)", step->objective,
                 mission->cars_destroyed, mission->cars_total);
        return buffer;
    case STEP_SURVIVE:
        if (mission->step_time >= step->seconds)
        {
            snprintf(buffer, (size_t)buffer_size, "Finish off the last attackers  (%d left)",
                     mission->alive_count);
            return buffer;
        }
        break;
    default:
        break;
    }
    snprintf(buffer, (size_t)buffer_size, "%s", step->objective);
    return buffer;
}

float mission_time_left(const game_t *const game)
{
    const mission_state_t *const mission = &game->mission;
    if (mission->phase != MISSION_PHASE_RUNNING)
    {
        return -1.0f;
    }
    const mission_step_t *const step = current_step(game);
    if (step == NULL)
    {
        return -1.0f;
    }
    if (step->time_limit > 0.0f)
    {
        return step->time_limit - mission->step_time;
    }
    if (step->kind == STEP_SURVIVE && mission->step_time < step->seconds)
    {
        return step->seconds - mission->step_time;
    }
    return -1.0f;
}
