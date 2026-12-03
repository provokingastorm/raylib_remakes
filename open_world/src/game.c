/*
 * game.c
 * ----------------------------------------------------------------------------
 * Top level flow, the fixed timestep and the world step (see game.h).
 * ----------------------------------------------------------------------------
 */

#include "game.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "petelib_random.h"

#include "ai.h"
#include "audio.h"
#include "crowd.h"
#include "heat.h"
#include "human.h"
#include "interior.h"
#include "breakables.h"
#include "level_data.h"
#include "mission.h"
#include "nav.h"
#include "netgame.h"
#include "particles.h"
#include "player.h"
#include "render.h"
#include "save.h"
#include "screens.h"
#include "traffic.h"
#include "turf.h"
#include "vehicle.h"
#include "world.h"

#define TITLE_HOUR 19.4f
#define DEATH_CARD_SECONDS 4.0f
#define REGEN_DELAY 6.0f
#define REGEN_RATE 3.0f
#define REGEN_CAP 0.5f

/* ========================================================================== */
/* Accessors                                                                  */
/* ========================================================================== */

entity_t *game_player(game_t *const game)
{
    return entity_from_handle(game, game->player);
}

const entity_t *game_player_const(const game_t *const game)
{
    return entity_from_handle_const(game, game->player);
}

entity_t *game_slot_player(game_t *const game, const int slot)
{
    if (slot < 0 || slot >= MAX_PLAYERS || !game->players[slot].active)
    {
        return NULL;
    }
    return entity_from_handle(game, game->players[slot].entity);
}

const entity_t *game_slot_player_const(const game_t *const game, const int slot)
{
    if (slot < 0 || slot >= MAX_PLAYERS || !game->players[slot].active)
    {
        return NULL;
    }
    return entity_from_handle_const(game, game->players[slot].entity);
}

int game_slot_of(const game_t *const game, const entity_t *const entity)
{
    if (entity == NULL || (entity->flags & ENTITY_FLAG_PLAYER) == 0u)
    {
        return -1;
    }
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        if (game_slot_player_const(game, slot) == entity)
        {
            return slot;
        }
    }
    return -1;
}

const entity_t *game_nearest_player_const(const game_t *const game, const Vector3 point,
                                          const bool alive_only)
{
    const entity_t *best = NULL;
    float best_distance = 1.0e30f;
    bool best_alive = false;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const entity_t *const player = game_slot_player_const(game, slot);
        if (player == NULL)
        {
            continue;
        }
        const bool alive = human_alive(player);
        if (alive_only && !alive)
        {
            continue;
        }
        const float dx = player->position.x - point.x;
        const float dz = player->position.z - point.z;
        const float distance = dx * dx + dz * dz;
        /* The living always win over the dead. */
        if (best == NULL || (alive && !best_alive) ||
            (alive == best_alive && distance < best_distance))
        {
            best = player;
            best_distance = distance;
            best_alive = alive;
        }
    }
    return best;
}

entity_t *game_nearest_player(game_t *const game, const Vector3 point, const bool alive_only)
{
    return (entity_t *)game_nearest_player_const(game, point, alive_only);
}

float game_nearest_player_distance(const game_t *const game, const Vector3 point)
{
    float best = 1.0e9f;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const entity_t *const player = game_slot_player_const(game, slot);
        if (player == NULL)
        {
            continue;
        }
        const float dx = player->position.x - point.x;
        const float dz = player->position.z - point.z;
        best = fminf(best, sqrtf(dx * dx + dz * dz));
    }
    return best;
}

int game_player_count(const game_t *const game)
{
    int count = 0;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        count += game->players[slot].active ? 1 : 0;
    }
    return count;
}

bool game_any_player_alive(const game_t *const game)
{
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const entity_t *const player = game_slot_player_const(game, slot);
        if (player != NULL && human_alive(player))
        {
            return true;
        }
    }
    return false;
}

bool game_runs_world(const game_t *const game)
{
    return game->net.role != NET_ROLE_CLIENT;
}

/* Shirts for the crew, so you can tell each other apart at a glance. */
static const Color crew_colors[MAX_PLAYERS] =
{
    {
        250, 220, 90, 255
    }
    ,
    {
        70, 170, 240, 255
    }
    ,
    {
        236, 96, 84, 255
    }
    ,
    {
        110, 210, 120, 255
    }
    ,
    {
        200, 120, 230, 255
    }
    ,
    {
        250, 150, 60, 255
    }
    ,
    {
        90, 220, 210, 255
    }
    ,
    {
        235, 235, 235, 255
    }
    ,
}
;

/* A walkable spot a couple of meters from `around`, or the safehouse. */
static Vector3 spot_beside(const game_t *const game, const Vector3 around, const int salt)
{
    for (int ring = 0; ring < 3; ++ring)
    {
        for (int step = 0; step < 8; ++step)
        {
            const float angle = (float)(step + salt) * (PI * 0.25f) + (float)ring * 0.4f;
            const float radius = 1.6f + (float)ring * 1.5f;
            const Vector3 at =
            {
                around.x + sinf(angle) * radius, around.y,
                                 around.z + cosf(angle) * radius
                                 }
                                 ;
            if (nav_walkable(&game->nav, at.x, at.z))
            {
                return at;
            }
        }
    }
    return game->city.spots[SPOT_SAFEHOUSE];
}

int game_add_player(game_t *const game, const char *const name, const bool remote, const int client)
{
    for (int slot = 1; slot < MAX_PLAYERS; ++slot)
    {
        player_slot_t *const seat = &game->players[slot];
        if (seat->active)
        {
            continue;
        }
        memset(seat, 0, sizeof(*seat));
        seat->active = true;
        seat->remote = remote;
        seat->client = client;
        seat->entity = ENTITY_HANDLE_NONE;
        seat->color = crew_colors[slot];
        snprintf(seat->name, sizeof(seat->name), "%s",
                 name != NULL && name[0] != '\0' ? name : "Player");
        player_slot_reset_loadout(game, slot);
        const entity_t *const host = game_slot_player_const(game, 0);
        const Vector3 at = host != NULL && human_alive(host)
                               ? spot_beside(game, host->position, slot)
                               : game->city.spots[SPOT_SAFEHOUSE];
        entity_t *const player = player_spawn(game, slot, at, host != NULL ? host->yaw : 0.0f);
        if (player == NULL)
        {
            seat->active = false;
            return -1;
        }
        return slot;
    }
    return -1;
}

void game_remove_player(game_t *const game, const int slot)
{
    if (slot <= 0 || slot >= MAX_PLAYERS)
    {
        return;
    }
    entity_t *const player = game_slot_player(game, slot);
    if (player != NULL)
    {
        if (player->state == HUMAN_STATE_IN_VEHICLE)
        {
            vehicle_exit(game, player);
        }
        entity_destroy(player);
    }
    memset(&game->players[slot], 0, sizeof(game->players[slot]));
    game->players[slot].entity = ENTITY_HANDLE_NONE;
}

float game_night_factor(const game_t *const game)
{
    const float angle = (game->clock_hours - 6.0f) / 24.0f * 2.0f * PI;
    const float elevation = sinf(angle);
    float t = (elevation - 0.12f) / (-0.14f - 0.12f);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

void game_add_money(game_t *const game, const int amount)
{
    game->progress.money += amount;
    if (game->progress.money < 0)
    {
        game->progress.money = 0;
    }
}

/* ========================================================================== */
/* Setup                                                                      */
/* ========================================================================== */

void game_init(game_t *const game, const bool headless)
{
    game->headless = headless;
    memset(&game->nav, 0, sizeof(game->nav));
    char layout[CITY_BLOCKS][CITY_BLOCKS + 1];
    unsigned int seed = CITY_SEED;
    city_layout_default(layout);
    char level_path[512];
    city_layout_app_path(level_path, sizeof(level_path));
    if (!FileExists(level_path) && FileExists(CITY_LEVEL_FILE_NAME))
        snprintf(level_path, sizeof(level_path), "%s", CITY_LEVEL_FILE_NAME);
    if (FileExists(level_path))
    {
        char error[128];
        if (!city_layout_load(layout, &seed, level_path, error, sizeof(error)))
        {
            TraceLog(LOG_WARNING, "LEVEL: %s; using built-in city", error);
            city_layout_default(layout);
            seed = CITY_SEED;
        }
    }
    city_generate_layout(&game->city, seed, (const char (*)[CITY_BLOCKS + 1]) layout);
    nav_build(&game->nav, &game->city);
    game->relocated_markers = nav_relocate_markers(&game->nav, &game->city);
    ai_init(game);
    camera_init(game);
    audio_init(game);
    render_init(game);
    hud_init(game);
    save_read(game);
    mission_reset(game);
    heat_reset(game);
    hud_reset(game);
    game->player = ENTITY_HANDLE_NONE;
    memset(game->players, 0, sizeof(game->players));
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        game->players[slot].entity = ENTITY_HANDLE_NONE;
    }
    game->local_slot = 0;
    memset(&game->net, 0, sizeof(game->net));
    snprintf(game->net.name, sizeof(game->net.name), "Player");
    game->clock_hours = TITLE_HOUR;
    game->day = 1;
    game->map_zoom = 1.3f;
    game->screen = GAME_SCREEN_TITLE;
    game->title_selection = game->progress.has_save ? 0 : 1;
    game->last_district = DISTRICT_COUNT;
}

void game_shutdown(game_t *const game)
{
    if (game->net.role != NET_ROLE_OFFLINE)
    {
        netgame_stop(game, NULL);
    }
    if (game->screen == GAME_SCREEN_PLAYING || game->screen == GAME_SCREEN_MAP ||
        game->screen == GAME_SCREEN_SHOP)
    {
        save_write(game);
    }
    hud_shutdown(game);
    render_shutdown(game);
    audio_shutdown(game);
    nav_shutdown(&game->nav);
}

void game_set_screen(game_t *const game, const game_screen_t screen)
{
    game->screen = screen;
    game->screen_time = 0.0f;
    input_flush(game);
    input_capture_mouse(game, screen == GAME_SCREEN_PLAYING && !game->paused);
    if (screen == GAME_SCREEN_MAP)
    {
        const entity_t *const player = game_player_const(game);
        if (player != NULL)
        {
            game->map_cursor = CLITERAL(Vector2)
            {
                player->position.x, player->position.z
            }
            ;
        }
    }
}

/* Ines at the diner and Teo at his garage, standing just behind the spot
 * the player walks into to talk to them. */
static void spawn_contacts(game_t *const game)
{
    for (int contact = 0; contact < CONTACT_COUNT; ++contact)
    {
        const spot_t spot = contact_spot((contact_t)contact);
        const float yaw = game->city.spot_yaw[spot];
        const Vector3 forward = yaw_forward(yaw);
        const Vector3 at =
        {
            game->city.spots[spot].x - forward.x * 2.0f, game->city.spots[spot].y,
                             game->city.spots[spot].z - forward.z * 2.0f
                             }
                             ;
        entity_t *const person = human_spawn(game, FACTION_NONE, at, yaw);
        if (person == NULL)
        {
            continue;
        }
        person->flags |= ENTITY_FLAG_CONTACT | ENTITY_FLAG_MISSION | ENTITY_FLAG_GOD;
        if (contact == CONTACT_INES)
        {
            person->shirt = CLITERAL(Color)
            {
                52, 120, 112, 255
            }
            ; /* diner apron */
            person->pants = CLITERAL(Color)
            {
                50, 46, 52, 255
            }
            ;
            person->skin = CLITERAL(Color)
            {
                190, 132, 92, 255
            }
            ;
            person->hair = CLITERAL(Color)
            {
                150, 150, 156, 255
            }
            ;
            person->outfit = 0;
        }
        else
        {
            person->shirt = CLITERAL(Color)
            {
                56, 76, 120, 255
            }
            ; /* overalls */
            person->pants = CLITERAL(Color)
            {
                56, 76, 120, 255
            }
            ;
            person->skin = CLITERAL(Color)
            {
                120, 80, 54, 255
            }
            ;
            person->hair = CLITERAL(Color)
            {
                190, 50, 40, 255
            }
            ; /* red cap */
            person->outfit = 2;
        }
    }
}

/* Contacts turn to face the player when they come close. */
static void update_contacts(game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const person = &game->entities[index];
        if (!entity_is_live(person) || (person->flags & ENTITY_FLAG_CONTACT) == 0u)
        {
            continue;
        }
        const entity_t *const player = game_nearest_player_const(game, person->position, true);
        if (player == NULL)
        {
            continue;
        }
        const float dx = player->position.x - person->position.x;
        const float dz = player->position.z - person->position.z;
        if (dx * dx + dz * dz < 12.0f * 12.0f)
        {
            person->ctl_face_yaw = yaw_from_direction(dx, dz);
        }
    }
}

/* Fresh world around the player at the safehouse. */
static void start_world(game_t *const game)
{
    breakables_reset(game);
    entity_clear_all(game);
    memset(game->traffic.parking_used, 0, sizeof(game->traffic.parking_used));
    memset(game->traffic.parking_cooldown, 0, sizeof(game->traffic.parking_cooldown));
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        game->traffic.player_cars[slot] = ENTITY_HANDLE_NONE;
    }
    mission_reset(game);
    heat_reset(game);
    memset(&game->turf, 0, sizeof(game->turf));
    hud_reset(game);
    memset(game->faction_anger, 0, sizeof(game->faction_anger));
    game->paused = false;
    game->death_timer = 0.0f;
    game->ending_timer = 0.0f;
    game->has_waypoint = false;
    game->clock_hours = game->progress.clock_hours;
    game->day = game->progress.day > 0 ? game->progress.day : 1;
    game->last_district = DISTRICT_COUNT;

    spawn_contacts(game);
    const Vector3 home = game->city.spots[SPOT_SAFEHOUSE];
    memset(game->players, 0, sizeof(game->players));
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        game->players[slot].entity = ENTITY_HANDLE_NONE;
    }
    game->local_slot = 0;
    game->players[0].active = true;
    snprintf(game->players[0].name, sizeof(game->players[0].name), "%s", game->net.name);
    player_slot_reset_loadout(game, 0);
    player_spawn(game, 0, home, game->city.spot_yaw[SPOT_SAFEHOUSE]);
    world_spawn_starter_weapons(game);
    camera_snap(game);
    game_set_screen(game, GAME_SCREEN_PLAYING);
    if (game->progress.missions_done == 0)
    {
        hud_subtitle(game,
                     "Ines is waiting at the Lantern Diner, just down the street (yellow marker).",
                     8.0f);
    }
}

void game_new(game_t *const game)
{
    save_new_progress(&game->progress);
    start_world(game);
    save_write(game);
}

void game_continue(game_t *const game)
{
    save_read(game);
    start_world(game);
}

void game_return_to_title(game_t *const game)
{
    breakables_reset(game);
    if (game->net.role == NET_ROLE_HOST)
    {
        netgame_stop(game, NULL);
    }
    save_write(game);
    if (game->net.role == NET_ROLE_CLIENT)
    {
        netgame_stop(game, NULL);
    }
    entity_clear_all(game);
    game->player = ENTITY_HANDLE_NONE;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        game->players[slot].active = false;
        game->players[slot].entity = ENTITY_HANDLE_NONE;
    }
    game->local_slot = 0;
    game->death_timer = 0.0f;
    game->ending_timer = 0.0f;
    mission_reset(game);
    heat_reset(game);
    game->paused = false;
    game->clock_hours = TITLE_HOUR;
    game_set_screen(game, GAME_SCREEN_TITLE);
    game->title_selection = 0;
}

void game_respawn_player(game_t *const game, const int slot)
{
    player_slot_t *const seat = &game->players[slot];
    entity_t *const old = game_slot_player(game, slot);
    if (old != NULL)
    {
        if (old->state == HUMAN_STATE_IN_VEHICLE)
        {
            vehicle_exit(game, old);
        }
        entity_destroy(old);
    }
    const int bill =
        (int)fminf((float)DEATH_COST_MAX, (float)game->progress.money * DEATH_COST_FRACTION);
    game_add_money(game, -bill);
    seat->armor = 0.0f;
    if (slot == 0)
    {
        game->progress.armor = 0.0f;
    }
    /* The city forgets only once the whole crew is off the streets. */
    if (!game_any_player_alive(game))
    {
        heat_reset(game);
        turf_reset(game);
        memset(game->faction_anger, 0, sizeof(game->faction_anger));
    }
    entity_flush_destroyed(game);
    entity_t *const player = player_spawn(game, slot, game->city.spots[SPOT_HOSPITAL],
                                          game->city.spot_yaw[SPOT_HOSPITAL]);
    if (slot == game->local_slot)
    {
        camera_snap(game);
    }
    else
    {
        netgame_send_message(game, slot, NET_MESSAGE_RESPAWNED, NULL, 0);
    }
    char message[64];
    snprintf(message, sizeof(message), "Hospital bill: -$%d", bill);
    netgame_player_notice(game, player, message, CLITERAL(Color)
    {
        240, 120, 110, 255
    }
    );
    seat->death_timer = 0.0f;
    if (slot == game->local_slot)
    {
        game->death_timer = 0.0f;
    }
    save_write(game);
}

/* ========================================================================== */
/* World step                                                                 */
/* ========================================================================== */

static void advance_clock(game_t *const game, const float dt)
{
    game->clock_hours += dt * 24.0f / DAY_LENGTH_SECONDS;
    if (game->clock_hours >= 24.0f)
    {
        game->clock_hours -= 24.0f;
        game->day += 1;
    }
}

static void watch_slot(game_t *const game, const int slot, const float dt)
{
    player_slot_t *const seat = &game->players[slot];
    entity_t *const player = game_slot_player(game, slot);
    if (player == NULL)
    {
        return;
    }

    /* Slow health regeneration after a quiet spell. */
    if (human_alive(player) && player->hit_flash < -REGEN_DELAY &&
        player->health < player->max_health * REGEN_CAP)
    {
        player->health = fminf(player->max_health * REGEN_CAP, player->health + REGEN_RATE * dt);
    }

    /* Entering a district (the local player's HUD only). */
    if (slot == game->local_slot)
    {
        /* Indoors counts as where the door is: no notice for a doorway. */
        const Vector3 where = interior_map_position(&game->city, player->position);
        const district_t district = city_district_at(&game->city, where.x, where.z);
        if (district != game->last_district)
        {
            if (game->last_district != DISTRICT_COUNT)
            {
                snprintf(game->hud.district_text, sizeof(game->hud.district_text), "%s",
                         district_name(district));
                game->hud.district_timer = 3.0f;
            }
            game->last_district = district;
        }
    }

    /* Death and the trip to the hospital. */
    if (!human_alive(player) && seat->death_timer <= 0.0f)
    {
        seat->death_timer = DEATH_CARD_SECONDS;
        game->progress.deaths += 1;
        player_store_loadout(game, slot);
        heat_reset(game);
        if (!game_any_player_alive(game))
        {
            int crew = 0;
            for (int other = 0; other < MAX_PLAYERS; ++other)
            {
                crew += game->players[other].active ? 1 : 0;
            }
            mission_fail(game, crew > 1 ? "Your whole crew went down" : "You were killed");
        }
        netgame_player_hurt(game, player, player->position, 2.0f);
    }
    else if (seat->death_timer > 0.0f)
    {
        seat->death_timer -= dt;
        if (seat->death_timer <= 0.0f)
        {
            game_respawn_player(game, slot);
        }
    }
    if (slot == game->local_slot)
    {
        game->death_timer = seat->death_timer;
    }
}

static void watch_players(game_t *const game, const float dt)
{
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        if (game->players[slot].active)
        {
            watch_slot(game, slot, dt);
        }
    }
}

void game_step_world(game_t *const game, const float dt)
{
    advance_clock(game, dt);
    game->progress.play_seconds += dt;
    for (int faction = 0; faction < FACTION_COUNT; ++faction)
    {
        game->faction_anger[faction] = fmaxf(0.0f, game->faction_anger[faction] - dt);
    }

    player_update(game, dt);
    update_contacts(game);
    ai_update_all(game, dt);
    traffic_update(game, dt);
    crowd_update(game, dt);
    vehicle_update_all(game, dt);
    human_update_all(game, dt);
    world_update(game, dt);
    particles_update(game, dt);
    breakables_update(game, dt);
    heat_update(game, dt);
    turf_update(game, dt);
    mission_update(game, dt);
    watch_players(game, dt);
    entity_flush_destroyed(game);
}

/* ========================================================================== */
/* Frame                                                                      */
/* ========================================================================== */

static void global_keys(game_t *const game)
{
    if (game->headless)
    {
        return;
    }
    if (IsKeyPressed(KEY_F11))
    {
        ToggleBorderlessWindowed();
    }
    if (IsKeyPressed(KEY_F1))
    {
        game->debug_draw = !game->debug_draw;
    }
    if (game->screen == GAME_SCREEN_PLAYING && !game->paused && game->death_timer <= 0.0f &&
        game->ending_timer <= 0.0f)
    {
        if (input_pressed(game, INPUT_BUTTON_PAUSE) && game->mission.dialogue_line < 0)
        {
            game->paused = true;
            game->pause_selection = 0;
            game->show_controls = false;
            input_capture_mouse(game, false);
            game->input.pressed[INPUT_BUTTON_PAUSE] = false;
            game->input.pressed[INPUT_BUTTON_BACK] = false;
            audio_play(game, SFX_MENU_MOVE, 0.0f);
        }
        else if (input_pressed(game, INPUT_BUTTON_MAP) && game->mission.dialogue_line < 0)
        {
            game_set_screen(game, GAME_SCREEN_MAP);
        }
    }
    /* Clicking back into the window recaptures the mouse. */
    if (game->screen == GAME_SCREEN_PLAYING && !game->paused && !game->input.mouse_captured &&
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        input_capture_mouse(game, true);
    }
}

static void step(game_t *const game, const float dt)
{
    game->time += dt;
    game->screen_time += dt;
    screens_update(game, dt);
    /* A co-op world keeps running while the host reads the map, shops or
     * pauses, as long as someone else is playing. */
    const bool world = game->screen == GAME_SCREEN_PLAYING && !game->paused;
    bool hosting = false;
    if (game->net.role == NET_ROLE_HOST && game->screen != GAME_SCREEN_TITLE)
    {
        for (int index = 0; index < NET_MAX_CLIENTS; ++index)
        {
            hosting = hosting || game->net.clients[index].connected;
        }
    }
    if (game_runs_world(game) && (world || hosting))
    {
        game->net.in_world_step = game->net.role == NET_ROLE_HOST;
        game_step_world(game, dt);
        game->net.in_world_step = false;
        if (game->net.role == NET_ROLE_HOST)
        {
            netgame_host_after_step(game);
        }
    }
    else if (game->net.role == NET_ROLE_CLIENT && game->screen != GAME_SCREEN_TITLE)
    {
        netgame_client_step(game, dt);
    }
    if (game->screen == GAME_SCREEN_TITLE)
    {
        game->clock_hours = TITLE_HOUR + sinf(game->time * 0.02f) * 0.4f;
    }
    hud_update(game, dt);
}

void game_frame(game_t *const game, const float frame_seconds)
{
    if (!game->headless && !game->scripted_input)
    {
        input_poll(game);
    }
    if (game->net.role != NET_ROLE_OFFLINE)
    {
        netgame_receive(game, frame_seconds);
    }
    global_keys(game);
    camera_apply_look(game);

    game->accumulator += frame_seconds > 0.25f ? 0.25f : frame_seconds;
    int steps = 0;
    while (game->accumulator >= FIXED_TIMESTEP && steps < MAX_STEPS_PER_FRAME)
    {
        step(game, FIXED_TIMESTEP);
        input_end_step(game);
        game->accumulator -= FIXED_TIMESTEP;
        ++steps;
    }
    if (steps == MAX_STEPS_PER_FRAME)
    {
        game->accumulator = 0.0f;
    }
    game->alpha = game->accumulator / FIXED_TIMESTEP;
    if (game->net.role == NET_ROLE_CLIENT)
    {
        /* A client draws between the last two snapshots instead. */
        const float interval = (float)NET_SNAPSHOT_STEPS * FIXED_TIMESTEP;
        game->alpha = fminf(1.0f, game->net.snapshot_age / interval);
        netgame_client_send(game, frame_seconds);
    }

    camera_update(game, frame_seconds);
    audio_update(game);
    if (!game->headless)
    {
        render_frame(game);
    }
}
