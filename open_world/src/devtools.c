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
#include "interior.h"
#include "breakables.h"
#include "mission.h"
#include "petelib_devtools.h"
#include "petelib_net.h"
#include "netgame.h"
#include "player.h"
#include "roads.h"
#include "turf.h"
#include "vehicle.h"
#include "weapon.h"

#define MISSION_TIME_LIMIT (60.0f * 7.0f)
#define HIDEOUT_TIME_LIMIT (60.0f * 4.0f)
#define TRAFFIC_SOAK_SECONDS 120.0f

static const char *const spot_names[SPOT_COUNT] =
{
    "safehouse",   "diner",   "hospital",   "shop (elm)", "shop (foundry)", "garage",
    "garage drop", "commons", "truck yard", "truck",      "tide hq",        "vane plaza",
}
;

/* ========================================================================== */
/* Arguments                                                                  */
/* ========================================================================== */

devtools_mode_t devtools_parse_args(const int argc, char **const argv,
                                    capture_state_t *const capture)
{
    memset(capture, 0, sizeof(*capture));
    capture->verify_mission = -1;
    capture->seed = 1234u;
    capture->port = NET_DEFAULT_PORT;
    capture->net_seconds = 60.0f;
    capture->net_players = 2;
    bool net_test = false;
    for (int index = 1; index < argc; ++index)
    {
        if (strcmp(argv[index], "--host") == 0)
        {
            capture->host = true;
            if (index + 1 < argc && argv[index + 1][0] >= '0' && argv[index + 1][0] <= '9')
            {
                capture->port = (unsigned short)strtoul(argv[index + 1], NULL, 10);
                ++index;
            }
            continue;
        }
        if (strcmp(argv[index], "--join") == 0 && index + 1 < argc)
        {
            snprintf(capture->join, sizeof(capture->join), "%s", argv[index + 1]);
            ++index;
            continue;
        }
        if (strcmp(argv[index], "--name") == 0 && index + 1 < argc)
        {
            snprintf(capture->name, sizeof(capture->name), "%s", argv[index + 1]);
            ++index;
            continue;
        }
        if (strcmp(argv[index], "--net-test") == 0)
        {
            net_test = true;
            continue;
        }
        if (strcmp(argv[index], "--shots") == 0 && index + 1 < argc)
        {
            snprintf(capture->folder, sizeof(capture->folder), "%s", argv[index + 1]);
            ++index;
            continue;
        }
        if (strcmp(argv[index], "--seconds") == 0 && index + 1 < argc)
        {
            capture->net_seconds = (float)atof(argv[index + 1]);
            ++index;
            continue;
        }
        if (strcmp(argv[index], "--loss") == 0 && index + 1 < argc)
        {
            capture->net_loss = (float)atof(argv[index + 1]) / 100.0f;
            ++index;
            continue;
        }
        if (strcmp(argv[index], "--players") == 0 && index + 1 < argc)
        {
            capture->net_players = atoi(argv[index + 1]);
            ++index;
            continue;
        }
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
    if (net_test && (capture->host || capture->join[0] != '\0'))
    {
        capture->mode = DEVTOOLS_MODE_NET_TEST;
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
        printf("  ");
        for (int column = 0; column < CITY_BLOCKS; ++column)
            putchar(city->blocks[row][column].glyph);
        putchar('\n');
    }
    printf("  boxes %d/%d  pieces %d/%d  props %d/%d  lamps %d  markers %d  refs %d/%d\n",
           city->box_count, MAX_CITY_BOXES, city->piece_count, MAX_CITY_PIECES, city->prop_count,
           MAX_CITY_PROPS, city->lamp_count, city->marker_count, city->ref_count,
           MAX_COLLISION_REFS);
    printf("  nav components %d, guard posts moved out of pockets %d\n",
           nav_component_count(&game->nav), game->relocated_markers);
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
            continue; /* a vehicle stands here, not a person */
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
            if (nav_component_at(&game->nav, marker->position.x, marker->position.z) !=
                main_component)
            {
                printf("  FAIL: guard post %d (group %d) at (%.1f, %.1f) unreachable\n", index,
                       marker->data, marker->position.x, marker->position.z);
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
    printf("  guard posts %d  parking spots %d  hideouts %d\n", guards, parking,
           city->hideout_count);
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
        const Vector3 corner =
        {
            node.x + 2.0f, 0.0f, node.z + 2.0f
        }
        ;
        Vector3 path[MAX_PATH_POINTS];
        bool complete = false;
        const int count = nav_find_path(&game->nav, corner, at, path, MAX_PATH_POINTS, &complete);
        if (count == 0 || !complete)
        {
            printf("  FAIL: no walking path to %s (%d points, %d expansions)\n", spot_names[spot],
                   count, nav_last_expansions(&game->nav));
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
    player->position = CLITERAL(Vector3)
    {
        spot.x, city_base_height(spot.x, spot.z), spot.z
    }
    ;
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
    const Vector3 center =
    {
        CITY_SIZE * 0.5f + 4.0f, 0.0f, CITY_SIZE * 0.5f + 20.0f
    }
    ;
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
    printf("  traffic: %.1f cars and %.1f people on average, worst stuck %.1f s, %d/%d brains in "
           "use\n",
           (float)car_total / (float)samples, (float)people_total / (float)samples, worst_stuck,
           brains, MAX_BRAINS);
    if ((float)car_total / (float)samples < 8.0f)
    {
        printf("  FAIL: too little traffic\n");
        ++failures;
    }
    printf("  traffic: %s\n", failures == 0 ? "ok" : "FAILED");
    return failures;
}

static int verify_yellow_light(game_t *const game)
{
    game_new(game);
    const int from = road_node(1, 0);
    const int junction = road_node(0, 0);
    const int turn = road_node(0, 1);
    const float entry = BLOCK_PITCH - ROAD_HALF_WIDTH;
    entity_t *const car = traffic_spawn_car(game, VEHICLE_SEDAN, from, junction, entry - 3.0f,
                                             FACTION_NONE, 0, DRIVE_TRAFFIC);
    game->time = 10.0f;
    if (car == NULL || traffic_signal_state(game, junction, true) != TRAFFIC_SIGNAL_YELLOW)
    {
        printf("  FAIL: could not stage the yellow light check\n");
        return 1;
    }
    car->route_next = turn;
    car->forward_speed = 2.0f;
    traffic_drive(game, car, FIXED_TIMESTEP);
    if (car->ctl_brake <= 0.0f || car->route_to != junction)
    {
        printf("  FAIL: approaching driver ignored yellow\n");
        return 1;
    }
    car->position = road_lane_point(from, junction, entry + 1.0f);
    traffic_drive(game, car, FIXED_TIMESTEP);
    if (car->ctl_throttle <= 0.0f || car->ctl_brake > 0.0f)
    {
        printf("  FAIL: yellow stopped a driver inside the crossing\n");
        return 1;
    }
    car->position = road_turn_point(from, junction, turn);
    traffic_drive(game, car, FIXED_TIMESTEP);
    if (car->route_from != junction || car->route_to != turn)
    {
        printf("  FAIL: yellow blocked the driver's turn\n");
        return 1;
    }
    printf("  yellow light: ok\n");
    return 0;
}

static void trace_bot(game_t *const game, const int frame)
{
    const entity_t *const bot = game_player_const(game);
    if (bot == NULL)
    {
        return;
    }
    Vector3 objective =
    {
        0.0f, 0.0f, 0.0f
    }
    ;
    const bool has = mission_objective_position(game, &objective);
    const entity_t *const car = entity_from_handle_const(game, bot->vehicle);
    printf("      t=%3.0f bot (%.0f, %.0f) %s%s objective %s(%.0f, %.0f) heat %d | state %d move "
           "(%.2f, %.2f) "
           "speed %.1f path %d/%d goal (%.0f, %.0f) y %.2f ground %d\n",
           (float)frame * FIXED_TIMESTEP, bot->position.x, bot->position.z,
           car != NULL ? "driving" : "on foot",
           car != NULL ? (car->drive_mode == DRIVE_CHASE
                              ? " (chase)"
                              : (car->drive_mode == DRIVE_ROUTE ? " (route)" : " (stopped)"))
                       : "",
           has ? "" : "none ", objective.x, objective.z, game->heat.level, bot->state,
           bot->ctl_move.x, bot->ctl_move.y, bot->move_speed, bot->path_index, bot->path_count,
           bot->path_goal.x, bot->path_goal.z, bot->position.y, bot->on_ground ? 1 : 0);
}

static bool trace_enabled = false;

static int verify_mission(game_t *const game, const int index)
{
    const mission_def_t *const def = mission_def(index);
    game_new(game);
    game->progress.missions_done = index;
    game->progress.money = 5000;
    const Vector3 contact = game->city.spots[contact_spot(def->contact)];
    entity_t *const player =
        prepare_bot(game, CLITERAL(Vector3)
        {
            contact.x + 3.0f, 0.0f, contact.z - 3.0f
        }
        );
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
            printf("    about to time out; bot at (%.0f, %.0f)\n", bot_now->position.x,
                   bot_now->position.z);
            for (int other = 0; other < MAX_ENTITIES; ++other)
            {
                const entity_t *const entity = &game->entities[other];
                if (entity_is_live(entity) && entity->group == game->mission.group &&
                    (entity->kind == ENTITY_KIND_VEHICLE || human_alive(entity)))
                {
                    printf(
                        "      %s at (%.0f, %.0f) state %d drive %d hp %.0f burn %.1f stuck %.1f\n",
                        entity->kind == ENTITY_KIND_VEHICLE ? "vehicle" : "person",
                        entity->position.x, entity->position.z, entity->state, entity->drive_mode,
                        entity->health, entity->burn_timer, entity->stuck_timer);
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
    printf("  mission %d \"%s\": %s in %.0f s, %d kills, %d attempt(s)%s%s%s\n", index + 1,
           def->title, passed ? "passed" : "FAILED", (float)frame * FIXED_TIMESTEP,
           game->progress.kills - kills_before, attempts, passed ? "" : " (",
           passed ? "" : last_reason, passed ? "" : ")");
    if (!passed)
    {
        printf("    %s, phase %d, step %d, cars %d/%d\n", where, game->mission.phase,
               game->mission.step + 1, game->mission.cars_destroyed, game->mission.cars_total);
        for (int other = 0; other < MAX_ENTITIES; ++other)
        {
            const entity_t *const entity = &game->entities[other];
            if (entity_is_live(entity) && entity->group == game->mission.group &&
                (entity->kind == ENTITY_KIND_VEHICLE || human_alive(entity)))
            {
                printf("      %s at (%.0f, %.0f) state %d drive %d hp %.0f\n",
                       entity->kind == ENTITY_KIND_VEHICLE ? "vehicle" : "person",
                       entity->position.x, entity->position.z, entity->state, entity->drive_mode,
                       entity->health);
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
    entity_t *const player =
        prepare_bot(game, CLITERAL(Vector3)
        {
            node.x + 3.0f, 0.0f, node.z + 3.0f
        }
        );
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
    printf("  hideout %d (%s): %s in %.0f s, %d kills, %d left\n", hideout,
           district_name(target->district), cleared ? "cleared" : "FAILED",
           (float)frame * FIXED_TIMESTEP, game->progress.kills, game->turf.alive[hideout]);
    return cleared ? 0 : 1;
}

/* Runs `seconds` of the world with whatever is in game->input. */
static void run_seconds(game_t *const game, const float seconds)
{
    const int frames = (int)(seconds / FIXED_TIMESTEP);
    for (int frame = 0; frame < frames; ++frame)
    {
        game_frame(game, FIXED_TIMESTEP);
    }
}

/* A jersey barrier in the middle of a parking plaza, open on its south
 * side: somewhere to test and show off cover.  `skip` plazas are passed
 * over first. */
static const city_box_t *find_plaza_barrier(const game_t *const game, int skip)
{
    for (int block_z = 0; block_z < CITY_BLOCKS; ++block_z)
    {
        for (int block_x = 0; block_x < CITY_BLOCKS; ++block_x)
        {
            if (game->city.blocks[block_z][block_x].type != BLOCK_PLAZA)
            {
                continue;
            }
            const Rectangle lot = city_block_lot_rect(block_x, block_z);
            for (int index = 0; index < game->city.box_count; ++index)
            {
                const city_box_t *const box = &game->city.boxes[index];
                const float cx = (box->min.x + box->max.x) * 0.5f;
                const float cz = (box->min.z + box->max.z) * 0.5f;
                if ((box->flags & BOX_FLAG_COVER) != 0u && box->max.x - box->min.x > 2.0f &&
                    box->max.y - box->min.y < 1.3f &&
                    fabsf(cx - (lot.x + lot.width * 0.5f)) < 8.0f &&
                    fabsf(cz - (lot.y + lot.height * 0.5f)) < 1.0f &&
                    city_point_free(&game->city, cx, box->max.z + 1.2f, HUMAN_RADIUS))
                {
                    if (skip-- <= 0)
                    {
                        return box;
                    }
                    break;
                }
            }
        }
    }
    return NULL;
}

/* Player cover with real input: take it behind a plaza barrier, check it
 * stops a bullet, slide to the end, pop up to aim over it, walk away. */
/* Presses interact for one step, then lets the game run a little. */
static void press_interact(game_t *const game)
{
    game->input.pressed[INPUT_BUTTON_INTERACT] = true;
    run_seconds(game, 0.5f);
}

static int count_live_cars(const game_t *const game)
{
    int cars = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        cars += entity_is_live(entity) && entity->kind == ENTITY_KIND_VEHICLE ? 1 : 0;
    }
    return cars;
}

/* Every door: reachable on foot, shut while wanted, in and out through the
 * real controls, and a room whose walls hold people and bullets. */
static int verify_interiors(game_t *const game)
{
    game_new(game);
    entity_t *const player = game_player(game);
    if (player == NULL)
    {
        printf("  FAIL: no player\n");
        return 1;
    }
    player->flags |= ENTITY_FLAG_GOD;
    int failures = 0;
    int doors = 0;
    const city_t *const city = &game->city;
    const Vector3 home = city->spots[SPOT_SAFEHOUSE];
    const int home_component = nav_component_at(&game->nav, home.x, home.z);
    for (int index = 0; index < MAX_INTERIORS; ++index)
    {
        const city_interior_t *const room = &city->interiors[index];
        if (!room->valid)
        {
            printf("  interior %d: no door on this map\n", index);
            continue;
        }
        ++doors;
        int problems = 0;
        if (nav_component_at(&game->nav, room->door.x, room->door.z) != home_component)
        {
            printf("  FAIL: interior %d door (%.1f, %.1f) is not walkable from the safehouse\n",
                   index, room->door.x, room->door.z);
            ++problems;
        }

        /* Shut while wanted. */
        player->position = room->door;
        player->prev_position = room->door;
        game->heat.level = 1;
        run_seconds(game, 0.2f);
        press_interact(game);
        if (interior_at(city, player->position) >= 0)
        {
            printf("  FAIL: interior %d let a wanted player in\n", index);
            ++problems;
        }
        heat_reset(game);

        /* In through the door, standing on the floor. */
        player->position = room->door;
        player->prev_position = room->door;
        run_seconds(game, 0.2f);
        press_interact(game);
        if (interior_at(city, player->position) != index ||
            fabsf(player->position.y - room->room_min.y) > 0.2f)
        {
            printf("  FAIL: interior %d: entering left the player at (%.1f, %.2f, %.1f)\n", index,
                   player->position.x, player->position.y, player->position.z);
            ++failures;
            continue;
        }

        /* Bullets fired across the room stop at its walls. */
        const Vector3 middle = { (room->room_min.x + room->room_max.x) * 0.5f, 1.4f,
                                 (room->room_min.z + room->room_max.z) * 0.5f };
        for (int ray = 0; ray < 8; ++ray)
        {
            const float angle = (float)ray * PI * 0.25f;
            const Vector3 dir = { sinf(angle), 0.0f, cosf(angle) };
            const city_hit_t hit = city_raycast(city, middle, dir, 200.0f, BOX_FLAG_SHOTS);
            if (!hit.hit || interior_at(city, hit.point) != index)
            {
                printf("  FAIL: interior %d: a shot left the room (ray %d)\n", index, ray);
                ++problems;
                break;
            }
        }

        /* Walk hard into the back wall and the side walls: still inside. */
        game->input.move = CLITERAL(Vector2){ 0.6f, 1.0f };
        run_seconds(game, 4.0f);
        game->input.move = CLITERAL(Vector2){ -1.0f, 0.3f };
        run_seconds(game, 4.0f);
        game->input.move = CLITERAL(Vector2){ 0.0f, 0.0f };
        if (interior_at(city, player->position) != index ||
            player->position.x < room->room_min.x || player->position.x > room->room_max.x ||
            player->position.z < room->room_min.z || player->position.z > room->room_max.z)
        {
            printf("  FAIL: interior %d: walked out through a wall to (%.1f, %.1f)\n", index,
                   player->position.x, player->position.z);
            ++problems;
        }

        /* Out again, onto the sidewalk by the door. */
        player->position = room->exit;
        player->prev_position = room->exit;
        run_seconds(game, 0.2f);
        press_interact(game);
        const float dx = player->position.x - room->door.x;
        const float dz = player->position.z - room->door.z;
        if (interior_at(city, player->position) >= 0 || dx * dx + dz * dz > 1.0f)
        {
            printf("  FAIL: interior %d: leaving put the player at (%.1f, %.1f)\n", index,
                   player->position.x, player->position.z);
            ++problems;
        }
        if (problems == 0)
        {
            printf("  interior %d: ok, door at (%.0f, %.0f) in %s\n", index, room->door.x,
                   room->door.z,
                   district_name(city_district_at(city, room->door.x, room->door.z)));
        }
        failures += problems;
    }
    if (doors < MAX_INTERIORS)
    {
        printf("  FAIL: only %d of %d doors placed on the default map\n", doors, MAX_INTERIORS);
        ++failures;
    }

    /* A while indoors empties the streets; they fill again outside. */
    const city_interior_t *const safehouse = &city->interiors[0];
    if (safehouse->valid)
    {
        player->position = safehouse->door;
        player->prev_position = safehouse->door;
        run_seconds(game, 0.2f);
        press_interact(game);
        run_seconds(game, 30.0f);
        const int cars_inside = count_live_cars(game);
        player->position = safehouse->exit;
        player->prev_position = safehouse->exit;
        run_seconds(game, 0.2f);
        press_interact(game);
        run_seconds(game, 30.0f);
        const int cars_after = count_live_cars(game);
        if (cars_after < 10)
        {
            printf("  FAIL: only %d cars around the safehouse after coming out\n", cars_after);
            ++failures;
        }
        else
        {
            printf("  streets: %d cars while indoors, %d after coming out\n", cars_inside,
                   cars_after);
        }
    }
    return failures;
}

/* Points the camera (and so the crosshair) at a point. */
static void aim_camera_at(game_t *const game, const Vector3 point)
{
    const Vector3 eye = game->camera.position;
    const Vector3 d = { point.x - eye.x, point.y - eye.y, point.z - eye.z };
    const float length = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    if (length > 0.01f)
    {
        game->camera.yaw = yaw_from_direction(d.x, d.z);
        game->camera.pitch = asinf(d.y / length);
    }
}

/* Shooting from a car: no shots without leaning out, a rifle swaps to the
 * SMG, the target gets hit and the shooter's own car does not. */
static int verify_driveby(game_t *const game)
{
    game_new(game);
    entity_t *const player = game_player(game);
    if (player == NULL)
    {
        printf("  FAIL: no player\n");
        return 1;
    }
    player->flags |= ENTITY_FLAG_GOD;
    const Vector3 lane = road_lane_point(road_node(2, 4), road_node(3, 4), 20.0f);
    entity_t *const car =
        vehicle_spawn(game, VEHICLE_SPORTS, lane, PI * 0.5f, CLITERAL(Color){ 40, 90, 200, 255 });
    if (car == NULL || !vehicle_enter(game, car, player, 0))
    {
        printf("  FAIL: could not seat the player in a car\n");
        return 1;
    }
    weapon_give(player, WEAPON_SMG, 120);
    weapon_give(player, WEAPON_RIFLE, 60);
    player->weapon = WEAPON_RIFLE;

    /* A target on the road, behind and to the driver's side. */
    const Vector3 forward = yaw_forward(car->yaw);
    const Vector3 right = yaw_right(car->yaw);
    const Vector3 spot = { lane.x - forward.x * 10.0f - right.x * 3.5f, 0.0f,
                           lane.z - forward.z * 10.0f - right.z * 3.5f };
    entity_t *const target = human_spawn(game, FACTION_NONE, spot, 0.0f);
    if (target == NULL)
    {
        printf("  FAIL: could not spawn a target\n");
        return 1;
    }
    target->max_health = 1000.0f;   /* survives long enough to count hits */
    target->health = 1000.0f;
    run_seconds(game, 0.5f);
    const float car_health = car->health;
    int failures = 0;

    /* Fire alone does nothing: the gun is inside until you lean out. */
    const int shots_before = game->progress.shots;
    game->input.held[INPUT_BUTTON_FIRE] = true;
    run_seconds(game, 1.0f);
    game->input.held[INPUT_BUTTON_FIRE] = false;
    if (game->progress.shots != shots_before)
    {
        printf("  FAIL: fired from the car without leaning out\n");
        ++failures;
    }

    /* Lean out and fire at the target for three seconds. */
    const int frames = (int)(3.0f / FIXED_TIMESTEP);
    for (int frame = 0; frame < frames; ++frame)
    {
        aim_camera_at(game, human_chest(target));
        game->input.held[INPUT_BUTTON_AIM] = true;
        game->input.held[INPUT_BUTTON_FIRE] = true;
        game_frame(game, FIXED_TIMESTEP);
    }
    game->input.held[INPUT_BUTTON_AIM] = false;
    game->input.held[INPUT_BUTTON_FIRE] = false;
    run_seconds(game, 0.3f);

    const int shots = game->progress.shots - shots_before;
    const float damage = 1000.0f - target->health;
    if (player->weapon != WEAPON_SMG)
    {
        printf("  FAIL: leaning out with a rifle did not switch to the SMG (weapon %d)\n",
               (int)player->weapon);
        ++failures;
    }
    if (shots < 10 || damage <= 0.0f)
    {
        printf("  FAIL: %d shots from the car, %.0f damage to the target\n", shots, damage);
        ++failures;
    }
    if (car->health < car_health - 0.01f)
    {
        printf("  FAIL: the shooter's own car took %.1f damage\n", car_health - car->health);
        ++failures;
    }
    if (player->state != HUMAN_STATE_IN_VEHICLE || player->aiming)
    {
        printf("  FAIL: after shooting: state %d, still aiming %d\n", (int)player->state,
               player->aiming);
        ++failures;
    }
    if (failures == 0)
    {
        printf("  driveby: ok (%d shots, %.0f damage, own car untouched)\n", shots, damage);
    }
    heat_reset(game);
    return failures;
}

/* A lamp post or tree of `kind` that a car can reach from the road in a
 * straight line, away from the player and from the `avoid` ones.  Writes
 * the direction from it out to the road. */
static int pick_test_breakable(const game_t *const game, const breakable_kind_t kind,
                               const Vector3 player, const int avoid_a, const int avoid_b,
                               Vector3 *const out_dir)
{
    const city_t *const city = &game->city;
    for (int index = 0; index < city->breakable_count; ++index)
    {
        const city_breakable_t *const item = &city->breakables[index];
        const float px = item->base.x - player.x;
        const float pz = item->base.z - player.z;
        if (item->kind != kind || index == avoid_a || index == avoid_b ||
            px * px + pz * pz < 120.0f * 120.0f)
        {
            continue;
        }
        bool far_from_others = true;
        const int others[2] = { avoid_a, avoid_b };
        for (int other = 0; other < 2; ++other)
        {
            if (others[other] >= 0)
            {
                const Vector3 b = city->breakables[others[other]].base;
                const float dx = b.x - item->base.x;
                const float dz = b.z - item->base.z;
                far_from_others = far_from_others && dx * dx + dz * dz > 60.0f * 60.0f;
            }
        }
        if (!far_from_others)
        {
            continue;
        }
        /* The lamp's arm points at the road; a tree may face any way. */
        for (int turn = 0; turn < 8; ++turn)
        {
            const Vector3 out = yaw_forward(item->yaw + (float)turn * PI * 0.25f);
            const Vector3 start = { item->base.x + out.x * 20.0f, 0.0f,
                                    item->base.z + out.z * 20.0f };
            if (!city_on_road(start.x, start.z))
            {
                continue;
            }
            bool clear = true;
            for (float t = 2.0f; t < 21.0f && clear; t += 1.0f)
            {
                const float x = item->base.x + out.x * t;
                const float z = item->base.z + out.z * t;
                clear = city_point_free(city, x, z, 1.2f) || !city_on_land(x, z);
            }
            if (clear)
            {
                *out_dir = out;
                return index;
            }
        }
    }
    return -1;
}

/* Removes cars (and whoever is in them, players aside) within `radius`
 * of `center`, so a staged run starts on an empty street. */
static void clear_cars_near(game_t *const game, const Vector3 center, const float radius)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const car = &game->entities[index];
        const float dx = car->position.x - center.x;
        const float dz = car->position.z - center.z;
        if (!entity_is_live(car) || car->kind != ENTITY_KIND_VEHICLE ||
            dx * dx + dz * dz > radius * radius)
        {
            continue;
        }
        bool has_player = false;
        for (int seat = 0; seat <= MAX_SEATS; ++seat)
        {
            const entity_t *const person = entity_from_handle_const(game, car->occupants[seat]);
            has_player = has_player || (person != NULL && (person->flags & ENTITY_FLAG_PLAYER) != 0u);
        }
        if (has_player)
        {
            continue;
        }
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
        }
        entity_destroy(car);
    }
}

/* The player drives a fresh car straight at a breakable from `distance`
 * out along `out`, holding `throttle` for `seconds`.  Returns the car;
 * `top_speed` gets the fastest it went. */
static entity_t *drive_at(game_t *const game, entity_t *const player, const int index,
                          const Vector3 out, const float distance, const float throttle,
                          const float seconds, float *const top_speed)
{
    if (player->state == HUMAN_STATE_IN_VEHICLE)
    {
        vehicle_exit(game, player);
    }
    const Vector3 base = game->city.breakables[index].base;
    const Vector3 start = { base.x + out.x * distance, 0.0f, base.z + out.z * distance };
    const float yaw = yaw_from_direction(-out.x, -out.z);
    clear_cars_near(game, CLITERAL(Vector3){ (base.x + start.x) * 0.5f, 0.0f, (base.z + start.z) * 0.5f },
                    distance * 0.5f + 8.0f);
    entity_t *const car =
        vehicle_spawn(game, VEHICLE_SPORTS, start, yaw, CLITERAL(Color){ 200, 60, 40, 255 });
    *top_speed = 0.0f;
    if (car == NULL || !vehicle_enter(game, car, player, 0))
    {
        return NULL;
    }
    const int frames = (int)(seconds / FIXED_TIMESTEP);
    for (int frame = 0; frame < frames; ++frame)
    {
        game->input.accelerate = throttle;
        game_frame(game, FIXED_TIMESTEP);
        *top_speed = fmaxf(*top_speed, fabsf(car->forward_speed));
    }
    game->input.accelerate = 0.0f;
    return car;
}

/* An empty car arriving at `index` at about `speed` (it starts a hair
 * away; empty cars brake hard).  Returns the speed it had at the touch. */
static float coast_into(game_t *const game, const int index, const Vector3 out, const float speed)
{
    const Vector3 base = game->city.breakables[index].base;
    const float half = vehicle_def(VEHICLE_SPORTS)->size.z * 0.5f;
    const float gap = 0.3f;
    const Vector3 start = { base.x + out.x * (half + 0.25f + gap), 0.0f,
                            base.z + out.z * (half + 0.25f + gap) };
    entity_t *const car = vehicle_spawn(game, VEHICLE_SPORTS, start, yaw_from_direction(-out.x, -out.z),
                                        CLITERAL(Color){ 60, 160, 60, 255 });
    if (car == NULL)
    {
        return 0.0f;
    }
    car->flags &= ~ENTITY_FLAG_PARKED;
    car->velocity = CLITERAL(Vector3){ -out.x * speed, 0.0f, -out.z * speed };
    car->forward_speed = speed;
    float touch = 0.0f;
    for (int frame = 0; frame < 60; ++frame)
    {
        const float before = fabsf(car->forward_speed);
        game_frame(game, FIXED_TIMESTEP);
        const float dx = car->position.x - base.x;
        const float dz = car->position.z - base.z;
        if (touch == 0.0f && sqrtf(dx * dx + dz * dz) < half + 0.3f)
        {
            touch = before;
        }
    }
    return touch;
}

/* Lamp posts and trees: a fast car knocks them over and carries on, a slow
 * one bumps off, a push between the two break speeds fells a lamp but not
 * a tree, a blast flattens them, and they come back once nobody is near. */
static int verify_breakables(game_t *const game)
{
    game_new(game);
    entity_t *const player = game_player(game);
    if (player == NULL)
    {
        printf("  FAIL: no player\n");
        return 1;
    }
    player->flags |= ENTITY_FLAG_GOD;
    const Vector3 home = player->position;
    Vector3 lamp_out;
    Vector3 slow_out;
    Vector3 tree_out;
    Vector3 tree2_out;
    Vector3 band_out;
    Vector3 unused;
    const int lamp = pick_test_breakable(game, BREAKABLE_LAMP, home, -1, -1, &lamp_out);
    const int slow = pick_test_breakable(game, BREAKABLE_LAMP, home, lamp, -1, &slow_out);
    const int band = pick_test_breakable(game, BREAKABLE_LAMP, home, lamp, slow, &band_out);
    const int tree = pick_test_breakable(game, BREAKABLE_TREE, home, -1, -1, &tree_out);
    const int tree2 = pick_test_breakable(game, BREAKABLE_TREE, home, tree, -1, &tree2_out);
    const int blast = pick_test_breakable(game, BREAKABLE_TREE, home, tree, tree2, &unused);
    if (lamp < 0 || slow < 0 || band < 0 || tree < 0 || tree2 < 0 || blast < 0)
    {
        printf("  FAIL: not enough lamps and trees with a clear run-up (%d %d %d %d %d %d)\n",
               lamp, slow, band, tree, tree2, blast);
        return 1;
    }
    int failures = 0;
    const city_t *const city = &game->city;

    /* Flat out from 20 m at a lamp and at a tree: down, and through. */
    const int targets[2] = { lamp, tree };
    const Vector3 outs[2] = { lamp_out, tree_out };
    float hit_speed[2] = { 0.0f, 0.0f };
    float past[2] = { 0.0f, 0.0f };
    for (int run = 0; run < 2; ++run)
    {
        const entity_t *const car =
            drive_at(game, player, targets[run], outs[run], 20.0f, 1.0f, 2.5f, &hit_speed[run]);
        const city_breakable_t *const item = &city->breakables[targets[run]];
        /* Bounced off, the car's center stops ~2.3 m short; past the foot
         * means it went through (whatever is behind may stop it later). */
        past[run] = car != NULL ? -((car->position.x - item->base.x) * outs[run].x +
                                    (car->position.z - item->base.z) * outs[run].z)
                                : -9.0f;
        if (!game->breakables.items[targets[run]].down ||
            (city->boxes[item->box].flags & BOX_FLAG_SOLID) != 0u)
        {
            printf("  FAIL: a car at %.1f m/s did not knock %s %d down\n", hit_speed[run],
                   run == 0 ? "lamp" : "tree", targets[run]);
            ++failures;
        }
        else if (past[run] < 0.0f)
        {
            printf("  FAIL: the car stopped at the %s it knocked down (%.1f m past)\n",
                   run == 0 ? "lamp" : "tree", past[run]);
            ++failures;
        }
    }

    /* A gentle push from just in front: it touches and the post stands. */
    float slow_top = 0.0f;
    const entity_t *const nudger = drive_at(game, player, slow, slow_out, 3.4f, 0.25f, 1.5f, &slow_top);
    const city_breakable_t *const slow_item = &city->breakables[slow];
    const float gap = nudger != NULL
                          ? sqrtf((nudger->position.x - slow_item->base.x) *
                                      (nudger->position.x - slow_item->base.x) +
                                  (nudger->position.z - slow_item->base.z) *
                                      (nudger->position.z - slow_item->base.z)) -
                                vehicle_def(nudger->model)->size.z * 0.5f
                          : 99.0f;
    if (game->breakables.items[slow].down ||
        (city->boxes[slow_item->box].flags & BOX_FLAG_SOLID) == 0u)
    {
        printf("  FAIL: a car at %.1f m/s knocked lamp %d down\n", slow_top, slow);
        ++failures;
    }
    else if (gap > 0.4f || slow_top >= breakable_kind_def(BREAKABLE_LAMP)->break_speed)
    {
        printf("  FAIL: the slow car never touched the post (gap %.2f m, %.1f m/s)\n", gap,
               slow_top);
        ++failures;
    }

    /* Between the two break speeds: a lamp goes, a tree holds. */
    if (player->state == HUMAN_STATE_IN_VEHICLE)
    {
        vehicle_exit(game, player);
    }
    const float band_lamp = coast_into(game, band, band_out, 6.2f);
    const float band_tree = coast_into(game, tree2, tree2_out, 6.2f);
    if (!game->breakables.items[band].down)
    {
        printf("  FAIL: a lamp hit at %.1f m/s stayed up\n", band_lamp);
        ++failures;
    }
    if (game->breakables.items[tree2].down ||
        (city->boxes[city->breakables[tree2].box].flags & BOX_FLAG_SOLID) == 0u)
    {
        printf("  FAIL: a tree hit at %.1f m/s fell\n", band_tree);
        ++failures;
    }
    else if (band_tree < breakable_kind_def(BREAKABLE_LAMP)->break_speed)
    {
        printf("  FAIL: the tree test car arrived too slowly (%.1f m/s)\n", band_tree);
        ++failures;
    }

    const Vector3 at = city->breakables[blast].base;
    combat_explosion(game, CLITERAL(Vector3){ at.x + 2.0f, at.y + 0.5f, at.z }, 6.0f, 0.0f,
                     ENTITY_HANDLE_NONE);
    if (!game->breakables.items[blast].down)
    {
        printf("  FAIL: an explosion 2 m away left tree %d standing\n", blast);
        ++failures;
    }
    run_seconds(game, 1.0f);
    const int down = game->breakables.down_count;

    /* Long enough, with the player far away: back up and solid. */
    if (player->state == HUMAN_STATE_IN_VEHICLE)
    {
        vehicle_exit(game, player);
    }
    player->position = home;
    player->prev_position = home;
    breakables_update(game, BREAKABLE_RESPAWN_SECONDS + 1.0f);
    if (game->breakables.down_count != 0 || game->breakables.items[tree].down ||
        (city->boxes[city->breakables[tree].box].flags & BOX_FLAG_SOLID) == 0u)
    {
        printf("  FAIL: %d still down after the respawn time\n", game->breakables.down_count);
        ++failures;
    }
    if (failures == 0)
    {
        printf("  breakables: ok (lamp hit at %.1f m/s, tree at %.1f m/s, both driven through; "
               "%.1f m/s push held; at ~%.1f m/s a lamp fell and a tree held; %d down, all back "
               "up later)\n",
               hit_speed[0], hit_speed[1], slow_top, band_tree, down);
    }
    return failures;
}

static int verify_cover(game_t *const game)
{
    game_new(game);
    entity_t *const player = game_player(game);
    const city_box_t *const barrier = find_plaza_barrier(game, 0);
    if (player == NULL || barrier == NULL)
    {
        printf("  FAIL: no player or no plaza barrier to test with\n");
        return 1;
    }
    int failures = 0;
    player->flags |= ENTITY_FLAG_GOD;
    const float cx = (barrier->min.x + barrier->max.x) * 0.5f;
    player->position = CLITERAL(Vector3)
    {
        cx, CURB_HEIGHT, barrier->max.z + 1.2f
    }
    ;
    player->prev_position = player->position;
    player->yaw = PI; /* facing the barrier (-z)      */
    game->camera.yaw = PI;
    game->camera.pitch = -0.1f;
    camera_snap(game);
    game->camera.yaw = PI;
    run_seconds(game, 0.5f);

    /* Take cover. */
    game->input.pressed[INPUT_BUTTON_CROUCH] = true;
    run_seconds(game, 1.0f);
    const float target = HUMAN_RADIUS + 0.06f;
    const float gap = player->position.z - barrier->max.z;
    if (!player->in_cover || !player->crouching || fabsf(gap - target) > 0.15f)
    {
        printf("  FAIL: taking cover (in %d crouched %d gap %.2f)\n", player->in_cover,
               player->crouching, gap);
        ++failures;
    }
    /* A shot from across the barrier at the crouched player's chest. */
    const Vector3 chest = human_chest(player);
    const Vector3 gunman =
    {
        player->position.x, 1.6f, barrier->min.z - 12.0f
    }
    ;
    const Vector3 delta =
    {
        chest.x - gunman.x, chest.y - gunman.y, chest.z - gunman.z
    }
    ;
    const float length = sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    const combat_hit_t shot = combat_raycast(
        game, gunman, CLITERAL(Vector3)
        {
            delta.x / length, delta.y / length, delta.z / length
        }
        ,
        length + 1.0f, NULL);
    if (shot.entity == player)
    {
        printf("  FAIL: a bullet reached the player behind cover\n");
        ++failures;
    }

    /* Slide right (the camera faces -z, so right is -x) to the end. */
    game->input.move = CLITERAL(Vector2)
    {
        1.0f, 0.0f
    }
    ;
    run_seconds(game, 4.0f);
    game->input.move = CLITERAL(Vector2)
    {
        0.0f, 0.0f
    }
    ;
    const float end_gap = player->position.z - barrier->max.z;
    if (!player->in_cover || fabsf(end_gap - target) > 0.2f ||
        player->position.x < barrier->min.x - 0.4f)
    {
        printf("  FAIL: sliding (in %d x %.2f vs end %.2f gap %.2f)\n", player->in_cover,
               player->position.x, barrier->min.x, end_gap);
        ++failures;
    }

    /* Aim: stand up over the top with a clear line past the barrier. */
    game->input.held[INPUT_BUTTON_AIM] = true;
    run_seconds(game, 0.5f);
    const Vector3 eye = human_eye(player);
    const bool clear =
        city_line_clear(&game->city, eye, CLITERAL(Vector3)
        {
            eye.x, eye.y, barrier->min.z - 12.0f
        }
        ,
                        BOX_FLAG_SHOTS);
    if (!player->in_cover || player->crouching || !clear)
    {
        printf("  FAIL: popping up (in %d crouched %d clear %d)\n", player->in_cover,
               player->crouching, clear);
        ++failures;
    }
    game->input.held[INPUT_BUTTON_AIM] = false;

    /* Walk away from it. */
    game->input.move = CLITERAL(Vector2)
    {
        0.0f, -1.0f
    }
    ;
    run_seconds(game, 1.0f);
    game->input.move = CLITERAL(Vector2)
    {
        0.0f, 0.0f
    }
    ;
    if (player->in_cover || player->crouching)
    {
        printf("  FAIL: leaving cover (in %d crouched %d)\n", player->in_cover, player->crouching);
        ++failures;
    }
    printf("  cover: %s\n", failures == 0 ? "ok" : "FAILED");
    return failures;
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
        printf("== Cover ==\n");
        failures += verify_cover(game);
        printf("== Interiors ==\n");
        failures += verify_interiors(game);
        printf("== Drive-by ==\n");
        failures += verify_driveby(game);
        printf("== Lamp posts and trees ==\n");
        failures += verify_breakables(game);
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
    if (capture->verify_mission < 0)
    {
        printf("== Yellow light ==\n");
        failures += verify_yellow_light(game);
    }
    printf("== %s (%d failure%s) ==\n", failures == 0 ? "ALL OK" : "FAILED", failures,
           failures == 1 ? "" : "s");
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
    CAPTURE_COVER,
    CAPTURE_INTERIORS,
    CAPTURE_DUSK,
    CAPTURE_DRIVEBY,
    CAPTURE_LAMPS,
    CAPTURE_DRIVING,
    CAPTURE_NIGHT,
    CAPTURE_POLICE,
    CAPTURE_EXPLOSION,
    CAPTURE_MAP,
    CAPTURE_SHOP,
    CAPTURE_DIALOGUE,
    CAPTURE_DEATH,
    CAPTURE_DONE
}
capture_phase_t;

static void shoot(game_t *const game, capture_state_t *const capture, const char *const name)
{
    char shot_name[128];
    snprintf(shot_name, sizeof(shot_name), "%02d_%s", capture->shots + 1, name);
    Image image = LoadImageFromScreen();
    pl_devtools_save_png(image, capture->folder, shot_name, false);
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
        fprintf(log, "%s: time %.1f clock %.2f people %d cars %d heat %d mission phase %d", name,
                game->time, game->clock_hours, people, cars, game->heat.level, game->mission.phase);
        if (player != NULL)
        {
            fprintf(log, " player (%.1f, %.1f, %.1f) hp %.0f state %d", player->position.x,
                    player->position.y, player->position.z, player->health, player->state);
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
    player->position = CLITERAL(Vector3)
    {
        spot.x, city_base_height(spot.x, spot.z), spot.z
    }
    ;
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
            place_player(
                game,
                CLITERAL(Vector3)
                {
                    4.0f * BLOCK_PITCH + 3.0f, 0.0f, 4.0f * BLOCK_PITCH + 30.0f
                }
                ,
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
            place_player(game, CLITERAL(Vector3)
            {
                center.x, 0.0f, center.z - 40.0f
            }
            , 0.0f);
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
    case CAPTURE_COVER:
    {
        /* Into cover behind a plaza barrier, then up over it to aim. */
        const city_box_t *const barrier = find_plaza_barrier(game, 0);
        if (player == NULL || barrier == NULL)
        {
            next_phase(capture);
            break;
        }
        if (frame == 0)
        {
            game->has_waypoint = false;
            game->clock_hours = 16.0f;
            player->flags &= ~ENTITY_FLAG_AUTOPILOT;
            place_player(game,
                         CLITERAL(Vector3)
                         {
                             (barrier->min.x + barrier->max.x) * 0.5f, 0.0f,
                                            barrier->max.z + 1.2f
                                            }
                                            ,
                         PI);
            game->camera.pitch = -0.22f;
        }
        game->camera.yaw = PI + 0.35f;
        if (frame == 10)
        {
            game->input.pressed[INPUT_BUTTON_CROUCH] = true;
        }
        if (frame >= 130)
        {
            game->input.held[INPUT_BUTTON_AIM] = true;
            game->camera.pitch = -0.05f;
        }
        if (frame == 100)
        {
            shoot(game, capture, "cover");
        }
        if (frame == 170)
        {
            shoot(game, capture, "cover_aim");
            player->flags |= ENTITY_FLAG_AUTOPILOT;
            next_phase(capture);
        }
        break;
    }
    case CAPTURE_INTERIORS:
    {
        /* Each door at dusk, then the room behind it. */
        const int room_index = frame / 140;
        const int at = frame % 140;
        if (player == NULL || room_index >= MAX_INTERIORS)
        {
            if (player != NULL)
            {
                player->flags |= ENTITY_FLAG_AUTOPILOT;
            }
            next_phase(capture);
            break;
        }
        const city_interior_t *const room = &game->city.interiors[room_index];
        if (!room->valid)
        {
            capture->frame += 139;   /* skip to the next room */
            break;
        }
        static const char *const door_names[MAX_INTERIORS] = { "door_safehouse", "door_offices",
                                                               "door_workshop", "door_bar",
                                                               "door_apartment" };
        static const char *const room_names[MAX_INTERIORS] = { "room_safehouse", "room_offices",
                                                               "room_workshop", "room_bar",
                                                               "room_apartment" };
        if (at == 0)
        {
            game->has_waypoint = false;
            game->clock_hours = 19.5f;
            player->flags &= ~ENTITY_FLAG_AUTOPILOT;
            place_player(game, room->door, room->door_yaw);
        }
        if (at < 60)
        {
            game->camera.yaw = room->door_yaw + 0.45f;
            game->camera.pitch = -0.08f;
        }
        if (at == 50)
        {
            shoot(game, capture, door_names[room_index]);
        }
        if (at == 60)
        {
            game->input.pressed[INPUT_BUTTON_INTERACT] = true;
        }
        if (at > 60)
        {
            game->camera.yaw = 0.35f;
            game->camera.pitch = -0.2f;
        }
        if (at == 120)
        {
            shoot(game, capture, room_names[room_index]);
        }
        break;
    }
    case CAPTURE_DUSK:
    {
        /* One street looking west into the sunset, from late afternoon to
         * night: the light handover, lamps and windows coming on. */
        static const float hours[] = { 16.8f, 17.6f, 18.0f, 18.25f, 18.5f, 18.8f, 19.3f, 20.5f };
        static const char *const names[] = { "dusk_1_1648", "dusk_2_1736", "dusk_3_1800",
                                             "dusk_4_1815", "dusk_5_1830", "dusk_6_1848",
                                             "dusk_7_1918", "dusk_8_2030" };
        const int count = (int)(sizeof(hours) / sizeof(hours[0]));
        const int shot = frame / 40;
        if (player == NULL || shot >= count)
        {
            if (player != NULL)
            {
                player->flags |= ENTITY_FLAG_AUTOPILOT;
            }
            next_phase(capture);
            break;
        }
        if (frame == 0)
        {
            game->has_waypoint = false;
            player->flags &= ~ENTITY_FLAG_AUTOPILOT;
            place_player(game, CLITERAL(Vector3){ 5.0f * BLOCK_PITCH + 20.0f, 0.0f,
                                                  4.0f * BLOCK_PITCH + 3.0f },
                         -PI * 0.5f);
        }
        game->clock_hours = hours[shot];
        game->camera.yaw = -PI * 0.5f + 0.25f;
        game->camera.pitch = 0.1f;
        if (frame % 40 == 30)
        {
            shoot(game, capture, names[shot]);
        }
        break;
    }
    case CAPTURE_DRIVEBY:
    {
        /* Leaning out of a car to shoot at a gang member on the street. */
        static entity_t *capture_target = NULL;
        if (player == NULL)
        {
            next_phase(capture);
            break;
        }
        if (frame == 0)
        {
            game->has_waypoint = false;
            game->clock_hours = 15.5f;
            player->flags &= ~ENTITY_FLAG_AUTOPILOT;
            player->flags |= ENTITY_FLAG_GOD;
            const Vector3 lane = road_lane_point(road_node(2, 4), road_node(3, 4), 20.0f);
            place_player(game, CLITERAL(Vector3){ lane.x, 0.0f, lane.z + 4.0f }, PI * 0.5f);
            entity_t *const car = vehicle_spawn(game, VEHICLE_SPORTS, lane, PI * 0.5f,
                                                CLITERAL(Color){ 40, 90, 200, 255 });
            capture_target = NULL;
            if (car != NULL && vehicle_enter(game, car, player, 0))
            {
                weapon_give(player, WEAPON_SMG, 120);
                weapon_select(game, player, WEAPON_SMG);
                player->mag[WEAPON_SMG] = weapon_def(WEAPON_SMG)->mag_size;
                const Vector3 forward = yaw_forward(car->yaw);
                const Vector3 right = yaw_right(car->yaw);
                const Vector3 spot = { lane.x + forward.x * 16.0f - right.x * 5.0f, 0.0f,
                                       lane.z + forward.z * 16.0f - right.z * 5.0f };
                capture_target = human_spawn(game, FACTION_TIDEWATER, spot, PI);
                if (capture_target != NULL)
                {
                    capture_target->max_health = 5000.0f;
                    capture_target->health = 5000.0f;
                }
            }
        }
        if (capture_target != NULL && entity_is_live(capture_target))
        {
            const Vector3 chest = human_chest(capture_target);
            const Vector3 eye = game->camera.position;
            const Vector3 d = { chest.x - eye.x, chest.y - eye.y, chest.z - eye.z };
            const float length = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
            game->camera.yaw = yaw_from_direction(d.x, d.z);
            game->camera.pitch = asinf(d.y / fmaxf(length, 0.01f));
            game->input.held[INPUT_BUTTON_AIM] = frame >= 20;
            game->input.held[INPUT_BUTTON_FIRE] = frame >= 50;
        }
        if (frame == 72)
        {
            shoot(game, capture, "driveby");
            game->input.held[INPUT_BUTTON_AIM] = false;
            game->input.held[INPUT_BUTTON_FIRE] = false;
            player->flags &= ~ENTITY_FLAG_GOD;
            player->flags |= ENTITY_FLAG_AUTOPILOT;
            heat_reset(game);
            next_phase(capture);
        }
        break;
    }
    case CAPTURE_LAMPS:
    {
        /* Driving through a lamp post at night, then a tree: each mid-fall
         * and then lying in the street. */
        static int round = 0;
        static int target = -1;
        static int fell_at = -1;
        static int round_start = 0;
        static const breakable_kind_t kinds[2] = { BREAKABLE_LAMP, BREAKABLE_TREE };
        static const char *const falling_names[2] = { "lamp_falling", "tree_falling" };
        static const char *const down_names[2] = { "lamp_down", "tree_down" };
        if (player == NULL)
        {
            next_phase(capture);
            break;
        }
        if (frame == 0)
        {
            round = 0;
            round_start = 0;
        }
        const int at = frame - round_start;
        if (at == 0)
        {
            game->has_waypoint = false;
            game->clock_hours = round == 0 ? 21.0f : 17.0f;
            player->flags &= ~ENTITY_FLAG_AUTOPILOT;
            player->flags |= ENTITY_FLAG_GOD;
            if (player->state == HUMAN_STATE_IN_VEHICLE)
            {
                vehicle_exit(game, player);
            }
            Vector3 out;
            target = pick_test_breakable(game, kinds[round], player->position, -1, -1, &out);
            fell_at = -1;
            if (target >= 0)
            {
                const Vector3 base = game->city.breakables[target].base;
                const Vector3 start = { base.x + out.x * 20.0f, 0.0f, base.z + out.z * 20.0f };
                clear_cars_near(game, CLITERAL(Vector3){ base.x + out.x * 10.0f, 0.0f,
                                                         base.z + out.z * 10.0f },
                                18.0f);
                const float yaw = yaw_from_direction(-out.x, -out.z);
                place_player(game, start, yaw);
                entity_t *const car = vehicle_spawn(game, VEHICLE_SPORTS, start, yaw,
                                                    CLITERAL(Color){ 200, 60, 40, 255 });
                if (car == NULL || !vehicle_enter(game, car, player, 0))
                {
                    target = -1;
                }
            }
        }
        bool done = target < 0;
        if (target >= 0)
        {
            const entity_t *const car = entity_from_handle_const(game, player->vehicle);
            const float heading = car != NULL ? car->yaw : player->yaw;
            game->camera.yaw = wrap_angle(heading + 0.5f);
            game->camera.pitch = -0.12f;
            game->input.accelerate = fell_at < 0 ? 1.0f : 0.0f;
            game->input.brake = fell_at < 0 ? 0.0f : 1.0f;
            if (fell_at < 0 && game->breakables.items[target].down)
            {
                fell_at = at;
            }
            if (fell_at >= 0 && at == fell_at + 14)
            {
                shoot(game, capture, falling_names[round]);
            }
            if (fell_at >= 0 && at == fell_at + 80)
            {
                shoot(game, capture, down_names[round]);
                done = true;
            }
            done = done || at > 400;
        }
        if (done)
        {
            game->input.accelerate = 0.0f;
            game->input.brake = 0.0f;
            round += 1;
            round_start = frame + 1;
            if (round >= 2)
            {
                player->flags &= ~ENTITY_FLAG_GOD;
                player->flags |= ENTITY_FLAG_AUTOPILOT;
                next_phase(capture);
            }
        }
        break;
    }
    case CAPTURE_DRIVING:
        if (frame == 0 && player != NULL)
        {
            game->has_waypoint = false;
            const Vector3 lane = road_lane_point(road_node(2, 4), road_node(3, 4), 20.0f);
            place_player(game, CLITERAL(Vector3)
            {
                lane.x, 0.0f, lane.z + 4.0f
            }
            , PI * 0.5f);
            entity_t *const car = vehicle_spawn(game, VEHICLE_SPORTS, lane, PI * 0.5f,
                                                CLITERAL(Color)
                                                {
                                                    220, 40, 40, 255
                                                }
                                                );
            if (car != NULL)
            {
                vehicle_enter(game, car, player, 0);
                car->velocity = CLITERAL(Vector3)
                {
                    12.0f, 0.0f, 0.0f
                }
                ;
                traffic_set_destination(game, car, road_node_position(road_node(9, 4)),
                                        DRIVE_ROUTE);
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
            place_player(
                game,
                CLITERAL(Vector3)
                {
                    5.0f * BLOCK_PITCH - 3.0f, 0.0f, 3.0f * BLOCK_PITCH + 40.0f
                }
                ,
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
            place_player(
                game,
                CLITERAL(Vector3)
                {
                    1.0f * BLOCK_PITCH + 3.0f, 0.0f, 4.0f * BLOCK_PITCH + 30.0f
                }
                ,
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
                if (entity_is_live(car) && car->kind == ENTITY_KIND_VEHICLE &&
                    car->model == VEHICLE_POLICE)
                {
                    const float dx = car->position.x - player->position.x;
                    const float dz = car->position.z - player->position.z;
                    if (dx * dx + dz * dz < best)
                    {
                        best = dx * dx + dz * dz;
                        game->camera.yaw +=
                            wrap_angle(yaw_from_direction(dx, dz) - game->camera.yaw) * 0.1f;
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
            place_player(
                game,
                CLITERAL(Vector3)
                {
                    3.0f * BLOCK_PITCH + 3.0f, 0.0f, 7.0f * BLOCK_PITCH + 20.0f
                }
                ,
                0.0f);
            const Vector3 forward = yaw_forward(0.0f);
            entity_t *const car =
                vehicle_spawn(game, VEHICLE_SEDAN,
                              CLITERAL(Vector3)
                              {
                                  player->position.x + forward.x * 12.0f, 0.0f,
                                                 player->position.z + forward.z * 12.0f
                                                 }
                                                 ,
                              PI * 0.5f, CLITERAL(Color)
                              {
                                  0, 0, 0, 0
                              }
                              );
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
            game->map_cursor = CLITERAL(Vector2)
            {
                CITY_SIZE * 0.5f, CITY_SIZE * 0.5f
            }
            ;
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
                                CLITERAL(Vector3)
                                {
                                    0.0f, 0.0f, 1.0f
                                }
                                , false, DAMAGE_EXPLOSION);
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

/* ========================================================================== */
/* Co-op soak test                                                            */
/* ========================================================================== */

/* Runs one fixed step in real time (the other side runs on the wall clock). */
static void net_test_frame(game_t *const game, double *const next_time)
{
    game_frame(game, FIXED_TIMESTEP);
    *next_time += (double)FIXED_TIMESTEP;
    const double now = pl_net_time_seconds();
    if (*next_time > now)
    {
        pl_net_sleep_seconds(*next_time - now);
    }
    else if (now - *next_time > 0.5)
    {
        *next_time = now; /* fell behind: do not try to catch up */
    }
}

/* --shots: a picture every few seconds of play (windowed runs only). */
static void net_test_shot(game_t *const game, const capture_state_t *const capture,
                          const char *const who, const float played, int *const taken)
{
    if (game->headless || capture->folder[0] == '\0' || played < 6.0f + (float)*taken * 9.0f)
    {
        return;
    }
    char shot_name[128];
    snprintf(shot_name, sizeof(shot_name), "%s_%02d", who, *taken + 1);
    Image image = LoadImageFromScreen();
    pl_devtools_save_png(image, capture->folder, shot_name, false);
    *taken += 1;
}

static int net_test_host(game_t *const game, const capture_state_t *const capture)
{
    int shots_taken = 0;
    game_new(game);
    prepare_bot(game, game->city.spots[SPOT_SAFEHOUSE]);
    if (!netgame_host_start(game, capture->port))
    {
        printf("FAIL: %s\n", game->net.status);
        return 1;
    }
    printf("Hosting on port %u, waiting for %d other player(s)\n", (unsigned int)capture->port,
           capture->net_players - 1);
    double next_time = pl_net_time_seconds();
    const double start = next_time;
    double all_joined = -1.0;
    int peak = 0;
    int drops = 0;
    int previous = 0;
    float worst_frame = 0.0f;
    unsigned int sent_start = 0u;
    for (;;)
    {
        const double before = pl_net_time_seconds();
        net_test_frame(game, &next_time);
        const float spent = (float)(pl_net_time_seconds() - before);
        int connected = 0;
        for (int index = 0; index < NET_MAX_CLIENTS; ++index)
        {
            connected += game->net.clients[index].connected ? 1 : 0;
        }
        /* Leaving at the end of the run is not a drop. */
        if (all_joined < 0.0 ||
            pl_net_time_seconds() - all_joined < (double)capture->net_seconds - 1.0)
        {
            drops += connected < previous ? previous - connected : 0;
        }
        previous = connected;
        peak = connected > peak ? connected : peak;
        const double now = pl_net_time_seconds();
        if (all_joined < 0.0 && connected >= capture->net_players - 1)
        {
            all_joined = now;
            sent_start = game->net.bytes_sent;
            printf("  everyone joined after %.1f s\n", now - start);
        }
        if (all_joined >= 0.0)
        {
            worst_frame = fmaxf(worst_frame, spent);
            net_test_shot(game, capture, "host", (float)(now - all_joined), &shots_taken);
            static int last_trace = -1;
            if (capture->trace && (int)((now - all_joined) / 10.0) != last_trace)
            {
                last_trace = (int)((now - all_joined) / 10.0);
                const entity_t *const bot = game_player_const(game);
                printf("  [%3.0f s] mission %d phase %d step %d, missions done %d, bot at (%.0f, "
                       "%.0f) %s\n",
                       now - all_joined, game->mission.active + 1, (int)game->mission.phase,
                       game->mission.step, game->progress.missions_done,
                       bot != NULL ? bot->position.x : 0.0f, bot != NULL ? bot->position.z : 0.0f,
                       bot != NULL && bot->state == HUMAN_STATE_IN_VEHICLE ? "driving" : "on foot");
                fflush(stdout);
            }
            if (now - all_joined > (double)capture->net_seconds + 3.0)
            {
                break; /* a little longer than the clients run */
            }
        }
        else if (now - start > 30.0)
        {
            break;
        }
    }
    const double played = all_joined >= 0.0 ? pl_net_time_seconds() - all_joined : 0.0;
    const unsigned int sent = game->net.bytes_sent - sent_start;
    printf("  peak clients %d, drops %d, missions done %d, kills %d, deaths %d\n", peak, drops,
           game->progress.missions_done, game->progress.kills, game->progress.deaths);
    printf("  sent %.1f KB/s to %d client(s), slowest frame %.1f ms\n",
           played > 0.0 ? (double)sent / played / 1024.0 : 0.0, peak, worst_frame * 1000.0f);
    netgame_stop(game, NULL);
    const bool ok = peak >= capture->net_players - 1 && drops == 0;
    printf("== NET HOST %s ==\n", ok ? "OK" : "FAILED");
    return ok ? 0 : 1;
}

/* A bot at the controller: tags along with the host, steals a car when
 * the host gets far, and shoots whatever is hostile. */
static void net_bot_controls(game_t *const game, const float time)
{
    input_state_t *const input = &game->input;
    memset(input->held, 0, sizeof(input->held));
    memset(input->pressed, 0, sizeof(input->pressed));
    input->move = CLITERAL(Vector2)
    {
        0.0f, 0.0f
    }
    ;
    input->accelerate = 0.0f;
    input->brake = 0.0f;
    input->weapon_slot = 0;
    game->paused = false;
    if (game->screen == GAME_SCREEN_SHOP || game->screen == GAME_SCREEN_MAP)
    {
        input->pressed[INPUT_BUTTON_BACK] = true;
        return;
    }
    const entity_t *const me = game_player_const(game);
    const entity_t *const leader = game_slot_player_const(game, 0);
    if (me == NULL || !human_alive(me))
    {
        return;
    }
    if (game->mission.dialogue_line >= 0)
    {
        if (fmodf(time, 1.0f) < FIXED_TIMESTEP)
        {
            input->pressed[INPUT_BUTTON_CONFIRM] = true;
        }
        return;
    }
    Vector3 goal = me->position;
    if (leader != NULL)
    {
        const float angle = (float)game->local_slot * 1.3f;
        goal = CLITERAL(Vector3)
        {
            leader->position.x + sinf(angle) * 4.0f, leader->position.y,
                                  leader->position.z + cosf(angle) * 4.0f
                                  }
                                  ;
    }
    const float dx = goal.x - me->position.x;
    const float dz = goal.z - me->position.z;
    const float distance = sqrtf(dx * dx + dz * dz);
    const float goal_yaw = yaw_from_direction(dx, dz);

    if (me->state == HUMAN_STATE_IN_VEHICLE)
    {
        const entity_t *const car = entity_from_handle_const(game, me->vehicle);
        if (car == NULL)
        {
            return;
        }
        const float diff = wrap_angle(goal_yaw - car->yaw);
        input->move.x = fmaxf(-1.0f, fminf(1.0f, -diff * 2.0f));
        if (distance > 14.0f)
        {
            input->accelerate = fabsf(diff) > 1.2f ? 0.4f : 0.8f;
        }
        else if (car->forward_speed > 1.5f)
        {
            input->brake = 1.0f;
        }
        else if (fmodf(time, 1.0f) < FIXED_TIMESTEP)
        {
            input->pressed[INPUT_BUTTON_INTERACT] = true; /* out */
        }
        /* Wedged: get out and walk. */
        if (car->forward_speed < 0.5f && fmodf(time, 7.0f) < FIXED_TIMESTEP)
        {
            input->pressed[INPUT_BUTTON_INTERACT] = true;
        }
        game->camera.yaw = car->yaw;
        return;
    }

    /* On foot: shoot anything hostile in range, otherwise follow. */
    const entity_t *enemy = NULL;
    float best = 35.0f;
    for (int index = 0; index < MAX_SIM_ENTITIES; ++index)
    {
        const entity_t *const other = &game->entities[index];
        if (other->kind != ENTITY_KIND_HUMAN || !human_alive(other) ||
            other->state == HUMAN_STATE_IN_VEHICLE || !combat_hostile(game, other, me))
        {
            continue;
        }
        const float ox = other->position.x - me->position.x;
        const float oz = other->position.z - me->position.z;
        const float range = sqrtf(ox * ox + oz * oz);
        if (range < best)
        {
            best = range;
            enemy = other;
        }
    }
    if (enemy != NULL)
    {
        const Vector3 eye = game->camera.position;
        const Vector3 chest = human_chest(enemy);
        const float ex = chest.x - eye.x;
        const float ey = chest.y - eye.y;
        const float ez = chest.z - eye.z;
        game->camera.yaw = yaw_from_direction(ex, ez);
        game->camera.pitch = atan2f(ey, sqrtf(ex * ex + ez * ez));
        input->held[INPUT_BUTTON_AIM] = true;
        input->held[INPUT_BUTTON_FIRE] = true;
        if (fmodf(time, 0.2f) < FIXED_TIMESTEP)
        {
            input->pressed[INPUT_BUTTON_FIRE] = true;
        }
        if (fmodf(time, 5.0f) < FIXED_TIMESTEP)
        {
            input->weapon_slot = me->owned[WEAPON_SMG] ? WEAPON_SMG : WEAPON_PISTOL;
        }
        return;
    }
    game->camera.yaw += wrap_angle(goal_yaw - game->camera.yaw) * 0.2f;
    game->camera.pitch = -0.1f;
    if (distance > 3.0f)
    {
        input->move.y = 1.0f;
        input->held[INPUT_BUTTON_SPRINT] = distance > 12.0f;
    }
    /* Far behind: borrow a car (the prompt says when one is in reach). */
    if (distance > 45.0f && fmodf(time, 0.5f) < FIXED_TIMESTEP)
    {
        char prompt[96];
        if (player_interaction(game, prompt, sizeof(prompt)) == INTERACTION_ENTER_CAR)
        {
            input->pressed[INPUT_BUTTON_INTERACT] = true;
        }
    }
}

static int net_test_client(game_t *const game, const capture_state_t *const capture)
{
    int shots_taken = 0;
    char who[32];
    game->scripted_input = true;
    if (!netgame_join(game, capture->join, capture->name[0] != '\0' ? capture->name : "Bot"))
    {
        printf("FAIL: %s\n", game->net.status);
        return 1;
    }
    double next_time = pl_net_time_seconds();
    const double start = next_time;
    double joined = -1.0;
    int frames = 0;
    int frames_with_me = 0;
    int frames_with_leader = 0;
    int mirrored_total = 0;
    int peak_crew = 0;
    int bad_positions = 0;
    float travelled = 0.0f;
    Vector3 last =
    {
        0.0f, 0.0f, 0.0f
    }
    ;
    bool have_last = false;
    for (;;)
    {
        const float time = (float)(pl_net_time_seconds() - start);
        if (game->net.has_snapshot)
        {
            net_bot_controls(game, time);
        }
        net_test_frame(game, &next_time);
        if (game->net.role != NET_ROLE_CLIENT)
        {
            printf("  disconnected: %s\n", game->net.status);
            break;
        }
        if (!game->net.has_snapshot)
        {
            if (time > 15.0f)
            {
                printf("  never got into the game: %s\n", game->net.status);
                break;
            }
            continue;
        }
        const double now = pl_net_time_seconds();
        if (joined < 0.0)
        {
            joined = now;
            printf("  joined as slot %d after %.1f s\n", game->local_slot, now - start);
        }
        ++frames;
        snprintf(who, sizeof(who), "client%d", game->local_slot);
        net_test_shot(game, capture, who, (float)(now - joined), &shots_taken);
        const entity_t *const me = game_player_const(game);
        if (me != NULL)
        {
            ++frames_with_me;
            if (have_last && me->state != HUMAN_STATE_DEAD)
            {
                const float mx = me->position.x - last.x;
                const float mz = me->position.z - last.z;
                const float step = sqrtf(mx * mx + mz * mz);
                travelled += step < 5.0f ? step : 0.0f; /* respawns jump */
            }
            last = me->position;
            have_last = true;
        }
        frames_with_leader += game_slot_player_const(game, 0) != NULL ? 1 : 0;
        int mirrored = 0;
        for (int index = 0; index < MAX_SIM_ENTITIES; ++index)
        {
            const entity_t *const e = &game->entities[index];
            if (e->kind == ENTITY_KIND_NONE)
            {
                continue;
            }
            ++mirrored;
            if (!vector_ok(e->position))
            {
                ++bad_positions;
            }
        }
        mirrored_total += mirrored;
        peak_crew = game_player_count(game) > peak_crew ? game_player_count(game) : peak_crew;
        if (now - joined > (double)capture->net_seconds)
        {
            break;
        }
    }
    const net_state_t *const net = &game->net;
    const int average = frames > 0 ? mirrored_total / frames : 0;
    printf("  frames %d, own body %d%%, host visible %d%%, travelled %.0f m\n", frames,
           frames > 0 ? frames_with_me * 100 / frames : 0,
           frames > 0 ? frames_with_leader * 100 / frames : 0, travelled);
    printf("  mirrored entities %d on average, crew of %d, snapshots %u, events %u, messages %u\n",
           average, peak_crew, net->snapshots_received, net->events_received,
           net->messages_received);
    printf("  received %.1f KB/s, money $%d, missions done %d\n",
           frames > 0
               ? (double)net->bytes_received / ((double)frames * (double)FIXED_TIMESTEP) / 1024.0
               : 0.0,
           game->progress.money, game->progress.missions_done);
    int failures = 0;
    /* (A windowed run under a software renderer cannot keep 60 fps.) */
    if (game->headless && frames < (int)(capture->net_seconds * 0.8f / FIXED_TIMESTEP))
    {
        printf("  FAIL: played only %d frames\n", frames);
        ++failures;
    }
    if (frames_with_me < frames * 9 / 10)
    {
        printf("  FAIL: own character missing too often\n");
        ++failures;
    }
    if (frames_with_leader < frames * 8 / 10)
    {
        printf("  FAIL: the host's character missing too often\n");
        ++failures;
    }
    if (travelled < 20.0f)
    {
        printf("  FAIL: the bot hardly moved: controls are not getting through\n");
        ++failures;
    }
    if (average < 15)
    {
        printf("  FAIL: too few entities mirrored\n");
        ++failures;
    }
    if (peak_crew < capture->net_players)
    {
        printf("  FAIL: expected a crew of %d\n", capture->net_players);
        ++failures;
    }
    if (bad_positions > 0)
    {
        printf("  FAIL: %d bad positions\n", bad_positions);
        ++failures;
    }
    if (net->events_received == 0u || net->messages_received == 0u)
    {
        printf("  FAIL: no effects or messages arrived\n");
        ++failures;
    }
    if (game->net.role == NET_ROLE_CLIENT)
    {
        netgame_stop(game, NULL);
    }
    printf("== NET CLIENT %s ==\n", failures == 0 ? "OK" : "FAILED");
    return failures == 0 ? 0 : 1;
}

int devtools_run_net_test(game_t *const game, const capture_state_t *const capture)
{
    if (capture->name[0] != '\0')
    {
        snprintf(game->net.name, sizeof(game->net.name), "%s", capture->name);
    }
    game->net.simulated_loss = capture->net_loss;
    if (capture->host)
    {
        return net_test_host(game, capture);
    }
    return net_test_client(game, capture);
}
