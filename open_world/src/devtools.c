/*
 * devtools.c
 * ----------------------------------------------------------------------------
 * --verify and --capture (see devtools.h).
 * ----------------------------------------------------------------------------
 */

#include "devtools.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "combat.h"
#include "game.h"
#include "heat.h"
#include "human.h"
#include "mission.h"
#include "player.h"
#include "roads.h"
#include "turf.h"
#include "vehicle.h"
#include "weapon.h"

#define MISSION_TIME_LIMIT   (60.0f * 7.0f)
#define HIDEOUT_TIME_LIMIT   (60.0f * 4.0f)
#define TRAFFIC_SOAK_SECONDS 120.0f

static const char *const spot_names[SPOT_COUNT] = {
    "safehouse", "diner", "hospital", "shop (elm)", "shop (foundry)", "garage", "garage drop",
    "commons", "truck yard", "truck", "tide hq", "vane plaza",
};

/* ========================================================================== */
/* Arguments                                                                  */
/* ========================================================================== */

devtools_mode_t devtools_parse_args(const int argc, char **const argv, capture_state_t *const capture)
{
    memset(capture, 0, sizeof(*capture));
    capture->verify_mission = -1;
    capture->seed = 1234u;
    for (int index = 1; index < argc; ++index)
    {
        if (strcmp(argv[index], "--seed") == 0 && index + 1 < argc)
        {
            capture->seed = (unsigned int)strtoul(argv[index + 1], NULL, 10);
            ++index;
        }
        else if (strcmp(argv[index], "--trace") == 0)
        {
            capture->trace = true;
        }
        else if (strcmp(argv[index], "--verify") == 0)
        {
            capture->mode = DEVTOOLS_MODE_VERIFY;
        }
        else if (strcmp(argv[index], "--verify-mission") == 0 && index + 1 < argc)
        {
            capture->mode = DEVTOOLS_MODE_VERIFY;
            capture->verify_mission = atoi(argv[index + 1]) - 1;
            ++index;
        }
        else if (strcmp(argv[index], "--capture") == 0 && index + 1 < argc)
        {
            capture->mode = DEVTOOLS_MODE_CAPTURE;
            strncpy(capture->folder, argv[index + 1], sizeof(capture->folder) - 1);
            capture->folder[sizeof(capture->folder) - 1] = '\0';
            ++index;
        }
    }
    return capture->mode;
}

/* ========================================================================== */
/* Verify: city                                                               */
/* ========================================================================== */

static int verify_city(game_t *const game)
{
    const city_t *const city = &game->city;
    int failures = 0;
    printf("City map:\n");
    for (int row = 0; row < CITY_BLOCKS; ++row)
    {
        printf("  %s\n", city_map_row(row));
    }
    printf("  boxes %d/%d  pieces %d/%d  props %d/%d  lamps %d  markers %d  refs %d/%d\n", city->box_count,
           MAX_CITY_BOXES, city->piece_count, MAX_CITY_PIECES, city->prop_count, MAX_CITY_PROPS,
           city->lamp_count, city->marker_count, city->ref_count, MAX_COLLISION_REFS);
    printf("  nav components %d, guard posts moved out of pockets %d\n", game->nav.component_count,
           game->relocated_markers);
    if (city->box_count >= MAX_CITY_BOXES || city->prop_count >= MAX_CITY_PROPS ||
        city->piece_count >= MAX_CITY_PIECES || city->marker_count >= MAX_CITY_MARKERS ||
        city->ref_count >= MAX_COLLISION_REFS)
    {
        printf("  FAIL: a city pool is full\n");
        ++failures;
    }

    const Vector3 home = city->spots[SPOT_SAFEHOUSE];
    const int main_component = nav_component_at(&game->nav, home.x, home.z);
    if (main_component == 0)
    {
        printf("  FAIL: the safehouse is not walkable\n");
        return failures + 1;
    }
    for (int spot = 0; spot < SPOT_COUNT; ++spot)
    {
        const Vector3 at = city->spots[spot];
        if (!city->spot_valid[spot])
        {
            printf("  FAIL: spot %s was never placed\n", spot_names[spot]);
            ++failures;
            continue;
        }
        if (spot == SPOT_TRUCK)
        {
            continue;   /* a vehicle stands here, not a person */
        }
        const int component = nav_component_at(&game->nav, at.x, at.z);
        if (component != main_component)
        {
            printf("  FAIL: spot %s at (%.1f, %.1f) is %s\n", spot_names[spot], at.x, at.z,
                   component == 0 ? "blocked" : "cut off from the safehouse");
            ++failures;
        }
    }
    int guards = 0;
    int parking = 0;
    for (int index = 0; index < city->marker_count; ++index)
    {
        const city_marker_t *const marker = &city->markers[index];
        if (marker->kind == MARKER_GUARD)
        {
            ++guards;
            if (nav_component_at(&game->nav, marker->position.x, marker->position.z) != main_component)
            {
                printf("  FAIL: guard post %d (group %d) at (%.1f, %.1f) unreachable\n", index, marker->data,
                       marker->position.x, marker->position.z);
                ++failures;
            }
        }
        else if (marker->kind == MARKER_PARKING)
        {
            ++parking;
            if (!city_point_free(&game->city, marker->position.x, marker->position.z, 1.0f))
            {
                printf("  FAIL: parking spot %d at (%.1f, %.1f) overlaps something\n", index,
                       marker->position.x, marker->position.z);
                ++failures;
            }
        }
    }
    printf("  guard posts %d  parking spots %d  hideouts %d\n", guards, parking, city->hideout_count);
    if (city->hideout_count != MAX_HIDEOUTS)
    {
        printf("  FAIL: expected %d hideouts\n", MAX_HIDEOUTS);
        ++failures;
    }
    for (int district = DISTRICT_SPIRE; district < DISTRICT_COUNT; ++district)
    {
        if (turf_hideouts_in_district(game, (district_t)district) != 3)
        {
            printf("  FAIL: %s has %d hideouts\n", district_name((district_t)district),
                   turf_hideouts_in_district(game, (district_t)district));
            ++failures;
        }
    }

    /* Paths: from the street corner nearest each spot to the spot. */
    for (int spot = 0; spot < SPOT_COUNT; ++spot)
    {
        if (spot == SPOT_TRUCK)
        {
            continue;
        }
        const Vector3 at = city->spots[spot];
        const Vector3 node = road_node_position(road_nearest_node(at));
        const Vector3 corner = { node.x + 2.0f, 0.0f, node.z + 2.0f };
        Vector3 path[MAX_PATH_POINTS];
        bool complete = false;
        const int count = nav_find_path(&game->nav, corner, at, path, MAX_PATH_POINTS, &complete);
        if (count == 0 || !complete)
        {
            printf("  FAIL: no walking path to %s (%d points, %d expansions)\n", spot_names[spot], count,
                   game->nav.last_expansions);
            ++failures;
        }
    }
    printf("  city: %s\n", failures == 0 ? "ok" : "FAILED");
    return failures;
}

/* ========================================================================== */
/* Verify: simulation helpers                                                 */
/* ========================================================================== */

static entity_t *prepare_bot(game_t *const game, const Vector3 at)
{
    entity_t *const player = game_player(game);
    if (player == NULL)
    {
        return NULL;
    }
    const Vector3 spot = nav_nearest_walkable(&game->nav, at, 8.0f);
    player->position = CLITERAL(Vector3){ spot.x, city_base_height(spot.x, spot.z), spot.z };
    player->prev_position = player->position;
    player->flags |= ENTITY_FLAG_GOD | ENTITY_FLAG_AUTOPILOT;
    player->infinite_ammo = true;
    weapon_give(player, WEAPON_SMG, 300);
    weapon_give(player, WEAPON_RIFLE, 300);
    player->mag[WEAPON_RIFLE] = weapon_def(WEAPON_RIFLE)->mag_size;
    weapon_select(game, player, WEAPON_RIFLE);
    game->camera.yaw = player->yaw;
    camera_snap(game);
    return player;
}

static bool vector_ok(const Vector3 v)
{
    return v.x == v.x && v.y == v.y && v.z == v.z && fabsf(v.x) < 1.0e5f && fabsf(v.z) < 1.0e5f;
}

static int verify_traffic(game_t *const game)
{
    game_new(game);
    entity_t *const player = game_player(game);
    player->flags |= ENTITY_FLAG_GOD;
    const Vector3 center = { CITY_SIZE * 0.5f + 4.0f, 0.0f, CITY_SIZE * 0.5f + 20.0f };
    player->position = nav_nearest_walkable(&game->nav, center, 10.0f);
    int failures = 0;
    int samples = 0;
    int car_total = 0;
    int people_total = 0;
    float worst_stuck = 0.0f;
    const int frames = (int)(TRAFFIC_SOAK_SECONDS / FIXED_TIMESTEP);
    for (int frame = 0; frame < frames; ++frame)
    {
        /* Wander the player round the block so the bubble moves. */
        const float t = (float)frame * FIXED_TIMESTEP;
        player->position.x = center.x + sinf(t * 0.05f) * 60.0f;
        player->position.z = center.z;
        player->position = nav_nearest_walkable(&game->nav, player->position, 10.0f);
        game_frame(game, FIXED_TIMESTEP);
        if (frame % 60 != 0)
        {
            continue;
        }
        ++samples;
        for (int index = 0; index < MAX_ENTITIES; ++index)
        {
            const entity_t *const entity = &game->entities[index];
            if (!entity_is_live(entity))
            {
                continue;
            }
            if (!vector_ok(entity->position))
            {
                printf("  FAIL: entity %d (kind %d) has a bad position\n", index, entity->kind);
                ++failures;
                continue;
            }
            if (entity->kind == ENTITY_KIND_VEHICLE)
            {
                ++car_total;
                if (!city_on_land(entity->position.x, entity->position.z))
                {
                    printf("  FAIL: a car left the island at (%.1f, %.1f)\n", entity->position.x,
                           entity->position.z);
                    ++failures;
                }
                if (entity->drive_mode == DRIVE_TRAFFIC && entity->stuck_timer > worst_stuck)
                {
                    worst_stuck = entity->stuck_timer;
                }
            }
            else if (entity->kind == ENTITY_KIND_HUMAN)
            {
                ++people_total;
            }
        }
        if (failures > 20)
        {
            break;
        }
    }
    int brains = 0;
    for (int brain = 0; brain < MAX_BRAINS; ++brain)
    {
        brains += game->brain_used[brain] ? 1 : 0;
    }
    printf("  traffic: %.1f cars and %.1f people on average, worst stuck %.1f s, %d/%d brains in use\n",
           (float)car_total / (float)samples, (float)people_total / (float)samples, worst_stuck, brains,
           MAX_BRAINS);
    if ((float)car_total / (float)samples < 8.0f)
    {
        printf("  FAIL: too little traffic\n");
        ++failures;
    }
    printf("  traffic: %s\n", failures == 0 ? "ok" : "FAILED");
    return failures;
}

static void trace_bot(game_t *const game, const int frame)
{
    const entity_t *const bot = game_player_const(game);
    if (bot == NULL)
    {
        return;
    }
    Vector3 objective = { 0.0f, 0.0f, 0.0f };
    const bool has = mission_objective_position(game, &objective);
    const entity_t *const car = entity_from_handle_const(game, bot->vehicle);
    printf("      t=%3.0f bot (%.0f, %.0f) %s%s objective %s(%.0f, %.0f) heat %d | state %d move (%.2f, %.2f) "
           "speed %.1f path %d/%d goal (%.0f, %.0f) y %.2f ground %d\n",
           (float)frame * FIXED_TIMESTEP, bot->position.x, bot->position.z, car != NULL ? "driving" : "on foot",
           car != NULL ? (car->drive_mode == DRIVE_CHASE ? " (chase)" : (car->drive_mode == DRIVE_ROUTE ? " (route)" : " (stopped)")) : "",
           has ? "" : "none ", objective.x, objective.z, game->heat.level, bot->state, bot->ctl_move.x,
           bot->ctl_move.y, bot->move_speed, bot->path_index, bot->path_count, bot->path_goal.x, bot->path_goal.z,
           bot->position.y, bot->on_ground ? 1 : 0);
}

static bool trace_enabled = false;

static int verify_mission(game_t *const game, const int index)
{
    const mission_def_t *const def = mission_def(index);
    game_new(game);
    game->progress.missions_done = index;
    game->progress.money = 5000;
    const Vector3 contact = game->city.spots[contact_spot(def->contact)];
    entity_t *const player = prepare_bot(game, CLITERAL(Vector3){ contact.x + 3.0f, 0.0f, contact.z - 3.0f });
    if (player == NULL)
    {
        printf("  FAIL: mission %d: no player\n", index + 1);
        return 1;
    }
    const int kills_before = game->progress.kills;
    int attempts = 0;
    bool was_running = false;
    const char *last_reason = "timed out";
    const int frames = (int)(MISSION_TIME_LIMIT / FIXED_TIMESTEP);
    int frame = 0;
    int last_step = -1;
    for (; frame < frames; ++frame)
    {
        game_frame(game, FIXED_TIMESTEP);
        if (game->progress.missions_done > index)
        {
            break;
        }
        if (trace_enabled && frame % 600 == 0)
        {
            trace_bot(game, frame);
        }
        const bool running = game->mission.phase == MISSION_PHASE_RUNNING;
        if (running && game->mission.step != last_step)
        {
            last_step = game->mission.step;
            printf("    step %d (%s) at %.0f s\n", last_step + 1, def->steps[last_step].objective,
                   (float)frame * FIXED_TIMESTEP);
        }
        if (running && !was_running)
        {
            ++attempts;
        }
        /* A step close to timing out: say what is left before it fails. */
        const float limit = def->steps[game->mission.step].time_limit;
        if (running && limit > 0.0f && game->mission.step_time > limit - 5.0f &&
            game->mission.step_time - FIXED_TIMESTEP <= limit - 5.0f)
        {
            const entity_t *const bot_now = game_player_const(game);
            printf("    about to time out; bot at (%.0f, %.0f)\n", bot_now->position.x, bot_now->position.z);
            for (int other = 0; other < MAX_ENTITIES; ++other)
            {
                const entity_t *const entity = &game->entities[other];
                if (entity_is_live(entity) && entity->group == game->mission.group &&
                    (entity->kind == ENTITY_KIND_VEHICLE || human_alive(entity)))
                {
                    printf("      %s at (%.0f, %.0f) state %d drive %d hp %.0f burn %.1f stuck %.1f\n",
                           entity->kind == ENTITY_KIND_VEHICLE ? "vehicle" : "person", entity->position.x,
                           entity->position.z, entity->state, entity->drive_mode, entity->health,
                           entity->burn_timer, entity->stuck_timer);
                }
            }
        }
        was_running = running;
        if (game->mission.phase == MISSION_PHASE_FAILED && game->mission.fail_reason != NULL)
        {
            last_reason = game->mission.fail_reason;
            last_step = -1;
        }
        if (attempts > 2)
        {
            break;
        }
    }
    const bool passed = game->progress.missions_done > index;
    char where[96] = "";
    const entity_t *const bot = game_player_const(game);
    if (bot != NULL)
    {
        snprintf(where, sizeof(where), "bot at (%.0f, %.0f) %s", bot->position.x, bot->position.z,
                 bot->state == HUMAN_STATE_IN_VEHICLE ? "driving" : "on foot");
    }
    printf("  mission %d \"%s\": %s in %.0f s, %d kills, %d attempt(s)%s%s%s\n", index + 1, def->title,
           passed ? "passed" : "FAILED", (float)frame * FIXED_TIMESTEP, game->progress.kills - kills_before,
           attempts, passed ? "" : " (", passed ? "" : last_reason, passed ? "" : ")");
    if (!passed)
    {
        printf("    %s, phase %d, step %d, cars %d/%d\n", where, game->mission.phase, game->mission.step + 1,
               game->mission.cars_destroyed, game->mission.cars_total);
        for (int other = 0; other < MAX_ENTITIES; ++other)
        {
            const entity_t *const entity = &game->entities[other];
            if (entity_is_live(entity) && entity->group == game->mission.group &&
                (entity->kind == ENTITY_KIND_VEHICLE || human_alive(entity)))
            {
                printf("      %s at (%.0f, %.0f) state %d drive %d hp %.0f\n",
                       entity->kind == ENTITY_KIND_VEHICLE ? "vehicle" : "person", entity->position.x,
                       entity->position.z, entity->state, entity->drive_mode, entity->health);
            }
        }
    }
    return passed ? 0 : 1;
}

static int verify_hideout(game_t *const game, const int hideout)
{
    game_new(game);
    const city_hideout_t *const target = &game->city.hideouts[hideout];
    const Vector3 node = road_node_position(road_nearest_node(target->center));
    entity_t *const player = prepare_bot(game, CLITERAL(Vector3){ node.x + 3.0f, 0.0f, node.z + 3.0f });
    if (player == NULL)
    {
        return 1;
    }
    game->has_waypoint = true;
    game->waypoint = target->center;
    const int frames = (int)(HIDEOUT_TIME_LIMIT / FIXED_TIMESTEP);
    int frame = 0;
    for (; frame < frames; ++frame)
    {
        game_frame(game, FIXED_TIMESTEP);
        if (game->progress.hideout_cleared[hideout])
        {
            break;
        }
    }
    const bool cleared = game->progress.hideout_cleared[hideout];
    printf("  hideout %d (%s): %s in %.0f s, %d kills, %d left\n", hideout, district_name(target->district),
           cleared ? "cleared" : "FAILED", (float)frame * FIXED_TIMESTEP, game->progress.kills,
           game->turf.alive[hideout]);
    return cleared ? 0 : 1;
}

int devtools_run_verify(game_t *const game, const capture_state_t *const capture)
{
    int failures = 0;
    trace_enabled = capture->trace;
    if (capture->verify_mission < 0)
    {
        printf("== City ==\n");
        failures += verify_city(game);
        printf("== Traffic ==\n");
        failures += verify_traffic(game);
    }
    printf("== Missions ==\n");
    for (int index = 0; index < MISSION_COUNT; ++index)
    {
        if (capture->verify_mission >= 0 && capture->verify_mission != index)
        {
            continue;
        }
        failures += verify_mission(game, index);
    }
    if (capture->verify_mission < 0)
    {
        printf("== Hideouts ==\n");
        for (int district = DISTRICT_SPIRE; district < DISTRICT_COUNT; ++district)
        {
            for (int index = 0; index < game->city.hideout_count; ++index)
            {
                if (game->city.hideouts[index].district == (district_t)district)
                {
                    failures += verify_hideout(game, index);
                    break;
                }
            }
        }
    }
    printf("== %s (%d failure%s) ==\n", failures == 0 ? "ALL OK" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}

/* ========================================================================== */
/* Capture                                                                    */
/* ========================================================================== */

typedef enum capture_phase_e
{
    CAPTURE_TITLE = 0,
    CAPTURE_SAFEHOUSE,
    CAPTURE_DOWNTOWN,
    CAPTURE_AIMING,
    CAPTURE_FIREFIGHT,
    CAPTURE_DRIVING,
    CAPTURE_NIGHT,
    CAPTURE_POLICE,
    CAPTURE_EXPLOSION,
    CAPTURE_MAP,
    CAPTURE_SHOP,
    CAPTURE_DIALOGUE,
    CAPTURE_DEATH,
    CAPTURE_DONE
} capture_phase_t;

static void shoot(game_t *const game, capture_state_t *const capture, const char *const name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%02d_%s.png", capture->folder, capture->shots + 1, name);
    Image image = LoadImageFromScreen();
    ExportImage(image, path);
    UnloadImage(image);
    ++capture->shots;

    char log_path[512];
    snprintf(log_path, sizeof(log_path), "%s/capture_log.txt", capture->folder);
    FILE *const log = fopen(log_path, capture->shots == 1 ? "w" : "a");
    if (log != NULL)
    {
        const entity_t *const player = game_player_const(game);
        int people = 0;
        int cars = 0;
        for (int index = 0; index < MAX_ENTITIES; ++index)
        {
            const entity_t *const entity = &game->entities[index];
            people += entity_is_live(entity) && entity->kind == ENTITY_KIND_HUMAN ? 1 : 0;
            cars += entity_is_live(entity) && entity->kind == ENTITY_KIND_VEHICLE ? 1 : 0;
        }
        fprintf(log, "%s: time %.1f clock %.2f people %d cars %d heat %d mission phase %d",
                name, game->time, game->clock_hours, people, cars, game->heat.level, game->mission.phase);
        if (player != NULL)
        {
            fprintf(log, " player (%.1f, %.1f, %.1f) hp %.0f state %d", player->position.x, player->position.y,
                    player->position.z, player->health, player->state);
        }
        fprintf(log, "\n");
        fclose(log);
    }
}

static void next_phase(capture_state_t *const capture)
{
    capture->phase += 1;
    capture->frame = 0;
}

static void place_player(game_t *const game, const Vector3 at, const float yaw)
{
    entity_t *const player = game_player(game);
    if (player == NULL)
    {
        return;
    }
    if (player->state == HUMAN_STATE_IN_VEHICLE)
    {
        vehicle_exit(game, player);
    }
    const Vector3 spot = nav_nearest_walkable(&game->nav, at, 8.0f);
    player->position = CLITERAL(Vector3){ spot.x, city_base_height(spot.x, spot.z), spot.z };
    player->prev_position = player->position;
    player->yaw = yaw;
    player->prev_yaw = yaw;
    player->ctl_face_yaw = yaw;
    game->camera.yaw = yaw;
    game->camera.pitch = -0.08f;
    camera_snap(game);
    game->camera.pitch = -0.08f;
}

void devtools_begin_capture(game_t *const game, capture_state_t *const capture)
{
    game->scripted_input = true;
    capture->phase = CAPTURE_TITLE;
    capture->frame = 0;
    capture->shots = 0;
}

bool devtools_capture_after_frame(game_t *const game, capture_state_t *const capture)
{
    const int frame = capture->frame++;
    entity_t *const player = game_player(game);
    memset(game->input.held, 0, sizeof(game->input.held));

    switch ((capture_phase_t)capture->phase)
    {
        case CAPTURE_TITLE:
            if (frame == 100)
            {
                shoot(game, capture, "title");
                game_new(game);
                next_phase(capture);
            }
            break;
        case CAPTURE_SAFEHOUSE:
            if (frame == 0 && player != NULL)
            {
                game->clock_hours = 17.2f;
                place_player(game, game->city.spots[SPOT_SAFEHOUSE], PI * 0.75f);
            }
            if (frame == 150)
            {
                shoot(game, capture, "elm_heights_evening");
                next_phase(capture);
            }
            break;
        case CAPTURE_DOWNTOWN:
            if (frame == 0)
            {
                game->clock_hours = 11.5f;
                game->has_waypoint = false;
                place_player(game, CLITERAL(Vector3){ 4.0f * BLOCK_PITCH + 3.0f, 0.0f, 4.0f * BLOCK_PITCH + 30.0f },
                             PI);
                game->camera.pitch = 0.18f;
            }
            if (frame == 240)
            {
                shoot(game, capture, "spire_noon");
                next_phase(capture);
            }
            break;
        case CAPTURE_AIMING:
            if (player != NULL)
            {
                game->input.held[INPUT_BUTTON_AIM] = true;
                game->camera.pitch = 0.05f;
            }
            if (frame == 60)
            {
                shoot(game, capture, "aiming");
                next_phase(capture);
            }
            break;
        case CAPTURE_FIREFIGHT:
            if (frame == 0 && player != NULL)
            {
                game->clock_hours = 15.0f;
                int target = 0;
                for (int index = 0; index < game->city.hideout_count; ++index)
                {
                    if (game->city.hideouts[index].district == DISTRICT_FOUNDRY)
                    {
                        target = index;
                        break;
                    }
                }
                const Vector3 center = game->city.hideouts[target].center;
                place_player(game, CLITERAL(Vector3){ center.x, 0.0f, center.z - 40.0f }, 0.0f);
                player->flags |= ENTITY_FLAG_GOD | ENTITY_FLAG_AUTOPILOT;
                player->infinite_ammo = true;
                weapon_give(player, WEAPON_RIFLE, 200);
                player->mag[WEAPON_RIFLE] = 25;
                weapon_select(game, player, WEAPON_RIFLE);
                game->has_waypoint = true;
                game->waypoint = center;
            }
            if (player != NULL && (player->flags & ENTITY_FLAG_AUTOPILOT) != 0u)
            {
                /* Keep the camera behind the bot. */
                game->camera.yaw += wrap_angle(player->yaw - game->camera.yaw) * 0.08f;
                game->camera.pitch = -0.1f;
            }
            if (frame == 60 * 14)
            {
                shoot(game, capture, "firefight");
                next_phase(capture);
            }
            break;
        case CAPTURE_DRIVING:
            if (frame == 0 && player != NULL)
            {
                game->has_waypoint = false;
                const Vector3 lane = road_lane_point(road_node(2, 4), road_node(3, 4), 20.0f);
                place_player(game, CLITERAL(Vector3){ lane.x, 0.0f, lane.z + 4.0f }, PI * 0.5f);
                entity_t *const car = vehicle_spawn(game, VEHICLE_SPORTS, lane, PI * 0.5f,
                                                    CLITERAL(Color){ 220, 40, 40, 255 });
                if (car != NULL)
                {
                    vehicle_enter(game, car, player, 0);
                    car->velocity = CLITERAL(Vector3){ 12.0f, 0.0f, 0.0f };
                    traffic_set_destination(game, car, road_node_position(road_node(9, 4)), DRIVE_ROUTE);
                    car->cruise_speed = 16.0f;
                }
                game->camera.yaw = PI * 0.5f;
            }
            if (frame == 60 * 5)
            {
                shoot(game, capture, "driving");
                next_phase(capture);
            }
            break;
        case CAPTURE_NIGHT:
            if (frame == 0 && player != NULL)
            {
                player->flags &= ~ENTITY_FLAG_AUTOPILOT;
                game->clock_hours = 22.6f;
                place_player(game, CLITERAL(Vector3){ 5.0f * BLOCK_PITCH - 3.0f, 0.0f, 3.0f * BLOCK_PITCH + 40.0f },
                             PI);
                game->camera.pitch = 0.12f;
            }
            if (frame == 200)
            {
                shoot(game, capture, "spire_night");
                next_phase(capture);
            }
            break;
        case CAPTURE_POLICE:
            if (frame == 0 && player != NULL)
            {
                game->clock_hours = 20.5f;
                place_player(game, CLITERAL(Vector3){ 1.0f * BLOCK_PITCH + 3.0f, 0.0f, 4.0f * BLOCK_PITCH + 30.0f },
                             0.0f);
                heat_raise_to(game, 2);
            }
            if (frame > 0 && player != NULL)
            {
                /* Look toward the nearest cruiser. */
                float best = 1.0e9f;
                for (int index = 0; index < MAX_ENTITIES; ++index)
                {
                    const entity_t *const car = &game->entities[index];
                    if (entity_is_live(car) && car->kind == ENTITY_KIND_VEHICLE && car->model == VEHICLE_POLICE)
                    {
                        const float dx = car->position.x - player->position.x;
                        const float dz = car->position.z - player->position.z;
                        if (dx * dx + dz * dz < best)
                        {
                            best = dx * dx + dz * dz;
                            game->camera.yaw += wrap_angle(yaw_from_direction(dx, dz) - game->camera.yaw) * 0.1f;
                        }
                    }
                }
            }
            if (frame == 60 * 9)
            {
                shoot(game, capture, "police");
                heat_reset(game);
                next_phase(capture);
            }
            break;
        case CAPTURE_EXPLOSION:
            if (frame == 0 && player != NULL)
            {
                game->clock_hours = 18.6f;
                place_player(game, CLITERAL(Vector3){ 3.0f * BLOCK_PITCH + 3.0f, 0.0f, 7.0f * BLOCK_PITCH + 20.0f }, 0.0f);
                const Vector3 forward = yaw_forward(0.0f);
                entity_t *const car = vehicle_spawn(game, VEHICLE_SEDAN,
                                                    CLITERAL(Vector3){ player->position.x + forward.x * 12.0f, 0.0f,
                                                                       player->position.z + forward.z * 12.0f },
                                                    PI * 0.5f, CLITERAL(Color){ 0, 0, 0, 0 });
                if (car != NULL)
                {
                    vehicle_ignite(game, car);
                    car->burn_timer = 1.0f;
                }
            }
            if (frame == 66)
            {
                shoot(game, capture, "explosion");
                next_phase(capture);
            }
            break;
        case CAPTURE_MAP:
            if (frame == 0)
            {
                game->has_waypoint = true;
                game->waypoint = game->city.spots[SPOT_VANE_PLAZA];
                game_set_screen(game, GAME_SCREEN_MAP);
                game->map_zoom = 1.0f;
                game->map_cursor = CLITERAL(Vector2){ CITY_SIZE * 0.5f, CITY_SIZE * 0.5f };
            }
            if (frame == 30)
            {
                shoot(game, capture, "map");
                game_set_screen(game, GAME_SCREEN_PLAYING);
                next_phase(capture);
            }
            break;
        case CAPTURE_SHOP:
            if (frame == 0)
            {
                place_player(game, game->city.spots[SPOT_SHOP_ELM], PI);
                game_set_screen(game, GAME_SCREEN_SHOP);
            }
            if (frame == 30)
            {
                shoot(game, capture, "shop");
                game_set_screen(game, GAME_SCREEN_PLAYING);
                next_phase(capture);
            }
            break;
        case CAPTURE_DIALOGUE:
            if (frame == 0 && player != NULL)
            {
                game->clock_hours = 16.8f;
                place_player(game, game->city.spots[SPOT_DINER], PI);
                game->progress.missions_done = 0;
                mission_start(game, 0);
            }
            if (frame == 60)
            {
                shoot(game, capture, "dialogue");
                mission_reset(game);
                next_phase(capture);
            }
            break;
        case CAPTURE_DEATH:
            if (frame == 0 && player != NULL)
            {
                player->flags &= ~ENTITY_FLAG_GOD;
                combat_damage_human(game, player, 1000.0f, ENTITY_HANDLE_NONE, player->position,
                                    CLITERAL(Vector3){ 0.0f, 0.0f, 1.0f }, false, DAMAGE_EXPLOSION);
            }
            if (frame == 100)
            {
                shoot(game, capture, "death");
                next_phase(capture);
            }
            break;
        default:
            return false;
    }
    return true;
}
