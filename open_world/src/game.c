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
#include "mission.h"
#include "particles.h"
#include "player.h"
#include "render.h"
#include "save.h"
#include "screens.h"
#include "traffic.h"
#include "turf.h"
#include "vehicle.h"
#include "world.h"

#define CITY_SEED            20261201u
#define TITLE_HOUR           19.4f
#define DEATH_CARD_SECONDS   4.0f
#define REGEN_DELAY          6.0f
#define REGEN_RATE           3.0f
#define REGEN_CAP            0.5f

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
    city_generate(&game->city, CITY_SEED);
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
    game->clock_hours = TITLE_HOUR;
    game->day = 1;
    game->map_zoom = 1.3f;
    game->screen = GAME_SCREEN_TITLE;
    game->title_selection = game->progress.has_save ? 0 : 1;
    game->last_district = DISTRICT_COUNT;
}

void game_shutdown(game_t *const game)
{
    if (game->screen == GAME_SCREEN_PLAYING || game->screen == GAME_SCREEN_MAP ||
        game->screen == GAME_SCREEN_SHOP)
    {
        save_write(game);
    }
    hud_shutdown(game);
    render_shutdown(game);
    audio_shutdown(game);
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
            game->map_cursor = CLITERAL(Vector2){ player->position.x, player->position.z };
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
        const Vector3 at = { game->city.spots[spot].x - forward.x * 2.0f, game->city.spots[spot].y,
                             game->city.spots[spot].z - forward.z * 2.0f };
        entity_t *const person = human_spawn(game, FACTION_NONE, at, yaw);
        if (person == NULL)
        {
            continue;
        }
        person->flags |= ENTITY_FLAG_CONTACT | ENTITY_FLAG_MISSION | ENTITY_FLAG_GOD;
        if (contact == CONTACT_INES)
        {
            person->shirt = CLITERAL(Color){ 52, 120, 112, 255 };   /* diner apron */
            person->pants = CLITERAL(Color){ 50, 46, 52, 255 };
            person->skin = CLITERAL(Color){ 190, 132, 92, 255 };
            person->hair = CLITERAL(Color){ 150, 150, 156, 255 };
            person->outfit = 0;
        }
        else
        {
            person->shirt = CLITERAL(Color){ 56, 76, 120, 255 };    /* overalls */
            person->pants = CLITERAL(Color){ 56, 76, 120, 255 };
            person->skin = CLITERAL(Color){ 120, 80, 54, 255 };
            person->hair = CLITERAL(Color){ 190, 50, 40, 255 };      /* red cap */
            person->outfit = 2;
        }
    }
}

/* Contacts turn to face the player when they come close. */
static void update_contacts(game_t *const game)
{
    const entity_t *const player = game_player_const(game);
    if (player == NULL)
    {
        return;
    }
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const person = &game->entities[index];
        if (!entity_is_live(person) || (person->flags & ENTITY_FLAG_CONTACT) == 0u)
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
    entity_clear_all(game);
    memset(game->traffic.parking_used, 0, sizeof(game->traffic.parking_used));
    memset(game->traffic.parking_cooldown, 0, sizeof(game->traffic.parking_cooldown));
    game->traffic.player_car = ENTITY_HANDLE_NONE;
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
    player_spawn(game, home, game->city.spot_yaw[SPOT_SAFEHOUSE]);
    camera_snap(game);
    game_set_screen(game, GAME_SCREEN_PLAYING);
    if (game->progress.missions_done == 0)
    {
        hud_subtitle(game, "Ines is waiting at the Lantern Diner, just down the street (yellow marker).", 8.0f);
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
    save_write(game);
    entity_clear_all(game);
    game->player = ENTITY_HANDLE_NONE;
    mission_reset(game);
    heat_reset(game);
    game->paused = false;
    game->clock_hours = TITLE_HOUR;
    game_set_screen(game, GAME_SCREEN_TITLE);
    game->title_selection = 0;
}

void game_respawn_player(game_t *const game)
{
    entity_t *const old = game_player(game);
    if (old != NULL)
    {
        if (old->state == HUMAN_STATE_IN_VEHICLE)
        {
            vehicle_exit(game, old);
        }
        entity_destroy(old);
    }
    const int bill = (int)fminf((float)DEATH_COST_MAX, (float)game->progress.money * DEATH_COST_FRACTION);
    game_add_money(game, -bill);
    game->progress.armor = 0.0f;
    heat_reset(game);
    turf_reset(game);
    memset(game->faction_anger, 0, sizeof(game->faction_anger));
    entity_flush_destroyed(game);
    player_spawn(game, game->city.spots[SPOT_HOSPITAL], game->city.spot_yaw[SPOT_HOSPITAL]);
    camera_snap(game);
    char message[64];
    snprintf(message, sizeof(message), "Hospital bill: -$%d", bill);
    hud_notify(game, message, CLITERAL(Color){ 240, 120, 110, 255 });
    game->death_timer = 0.0f;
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

static void watch_player(game_t *const game, const float dt)
{
    entity_t *const player = game_player(game);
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

    /* Entering a district. */
    const district_t district = city_district_at(&game->city, player->position.x, player->position.z);
    if (district != game->last_district)
    {
        if (game->last_district != DISTRICT_COUNT)
        {
            snprintf(game->hud.district_text, sizeof(game->hud.district_text), "%s", district_name(district));
            game->hud.district_timer = 3.0f;
        }
        game->last_district = district;
    }

    /* Death and the trip to the hospital. */
    if (!human_alive(player) && game->death_timer <= 0.0f)
    {
        game->death_timer = DEATH_CARD_SECONDS;
        game->progress.deaths += 1;
        player_store_loadout(game);
        mission_fail(game, "You were killed");
        camera_shake(game, 2.0f);
    }
    else if (game->death_timer > 0.0f)
    {
        game->death_timer -= dt;
        if (game->death_timer <= 0.0f)
        {
            game_respawn_player(game);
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
    heat_update(game, dt);
    turf_update(game, dt);
    mission_update(game, dt);
    watch_player(game, dt);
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
    if (game->screen == GAME_SCREEN_PLAYING && !game->paused)
    {
        game_step_world(game, dt);
    }
    else if (game->screen == GAME_SCREEN_TITLE)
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

    camera_update(game, frame_seconds);
    audio_update(game);
    if (!game->headless)
    {
        render_frame(game);
    }
}
