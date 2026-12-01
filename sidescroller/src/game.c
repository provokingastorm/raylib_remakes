/*
 * game.c
 * ----------------------------------------------------------------------------
 * Top level flow and the fixed timestep loop (see game.h for the order in
 * which systems run).
 * ----------------------------------------------------------------------------
 */

#include "game.h"

#include <string.h>

#include "petelib_random.h"

#include "ai.h"
#include "combat.h"
#include "fighter.h"
#include "hud.h"
#include "items.h"
#include "particles.h"
#include "physics.h"
#include "player.h"
#include "projectile.h"
#include "render.h"
#include "screens.h"

#define DEMO_LENGTH_SECONDS   50.0f
#define LATE_JOIN_DELAY       0.05f
#define MAX_FRAME_SECONDS     0.25f

/* ========================================================================== */
/* Seats                                                                      */
/* ========================================================================== */

static void clear_slot(player_slot_t *const slot)
{
    memset(slot, 0, sizeof(*slot));
    slot->device = INPUT_DEVICE_NONE;
    slot->entity = ENTITY_HANDLE_NONE;
}

static void clear_all_slots(game_t *const game)
{
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        clear_slot(&game->players[slot]);
    }
}

int game_joined_player_count(const game_t *const game)
{
    int count = 0;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        if (game->players[slot].joined)
        {
            ++count;
        }
    }
    return count;
}

bool game_fighter_taken(const game_t *const game, const fighter_id_t fighter,
                        const int except_slot)
{
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        if (slot != except_slot && game->players[slot].joined &&
            game->players[slot].fighter == fighter)
        {
            return true;
        }
    }
    return false;
}

int game_join_player(game_t *const game, const input_device_t device)
{
    for (int slot_index = 0; slot_index < MAX_PLAYERS; ++slot_index)
    {
        player_slot_t *const slot = &game->players[slot_index];
        if (slot->joined)
        {
            continue;
        }
        clear_slot(slot);
        slot->joined = true;
        slot->device = device;
        slot->lives = STARTING_LIVES;
        slot->fighter = (fighter_id_t)slot_index;
        for (int fighter = 0; fighter < FIGHTER_COUNT; ++fighter)
        {
            if (!game_fighter_taken(game, (fighter_id_t)fighter, slot_index))
            {
                slot->fighter = (fighter_id_t)fighter;
                break;
            }
        }
        return slot_index;
    }
    return -1;
}

/* ========================================================================== */
/* Flow                                                                       */
/* ========================================================================== */

void game_set_screen(game_t *const game, const game_screen_t screen)
{
    game->screen = screen;
    game->screen_time = 0.0f;
    game->select_start_timer = 0.0f;
    if (screen == GAME_SCREEN_TITLE || screen == GAME_SCREEN_VICTORY)
    {
        audio_play_music(game, MUSIC_TITLE);
    }
}

void game_start_new_game(game_t *const game)
{
    for (int slot_index = 0; slot_index < MAX_PLAYERS; ++slot_index)
    {
        player_slot_t *const slot = &game->players[slot_index];
        if (!slot->joined)
        {
            continue;
        }
        slot->lives = STARTING_LIVES;
        slot->score = 0;
        slot->out = false;
        slot->entity = ENTITY_HANDLE_NONE;
        slot->respawn_timer = 0.0f;
    }
    game->paused = false;
    level_start_stage(game, 0);
    player_spawn_all(game);
    game_set_screen(game, GAME_SCREEN_PLAYING);
}

void game_advance_stage(game_t *const game)
{
    const int next = game->level.stage_index + 1;
    if (next >= STAGE_COUNT)
    {
        entity_clear_all(game);
        game_set_screen(game, GAME_SCREEN_VICTORY);
        return;
    }
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        game->players[slot].entity = ENTITY_HANDLE_NONE;
        game->players[slot].respawn_timer = 0.0f;
    }
    level_start_stage(game, next);
    player_spawn_all(game);
    game_set_screen(game, GAME_SCREEN_PLAYING);
}

void game_return_to_title(game_t *const game)
{
    game->demo_mode = false;
    game->demo_invincible = false;
    game->paused = false;
    game->title_idle_time = 0.0f;
    clear_all_slots(game);
    entity_clear_all(game);
    game->level.stage_index = 0;
    game_set_screen(game, GAME_SCREEN_TITLE);
}

void game_start_demo(game_t *const game, const int stage_index)
{
    clear_all_slots(game);
    const int first = GetRandomValue(0, FIGHTER_COUNT - 1);
    const int second = (first + GetRandomValue(1, FIGHTER_COUNT - 1)) % FIGHTER_COUNT;
    const int slot_a = game_join_player(game, INPUT_DEVICE_NONE);
    const int slot_b = game_join_player(game, INPUT_DEVICE_NONE);
    game->players[slot_a].fighter = (fighter_id_t)first;
    game->players[slot_b].fighter = (fighter_id_t)second;
    game->demo_mode = true;
    game->paused = false;
    level_start_stage(game, stage_index);
    player_spawn_all(game);
    game_set_screen(game, GAME_SCREEN_PLAYING);
}

/* ========================================================================== */
/* Playing                                                                    */
/* ========================================================================== */

/* Drop in co-op: a new device pressing START joins mid stage, and a player
 * who ran out of lives can press START to continue. */
static void handle_late_joins(game_t *const game)
{
    for (int device = 0; device < INPUT_DEVICE_COUNT; ++device)
    {
        const input_device_t id = (input_device_t)device;
        if (!input_pressed(game, id, INPUT_BUTTON_START))
        {
            continue;
        }

        int owner = -1;
        for (int slot = 0; slot < MAX_PLAYERS; ++slot)
        {
            if (game->players[slot].joined && game->players[slot].device == id)
            {
                owner = slot;
            }
        }

        if (owner < 0)
        {
            const int slot = game_join_player(game, id);
            if (slot >= 0)
            {
                game->players[slot].respawn_timer = LATE_JOIN_DELAY;
                audio_play(game, SFX_MENU_CONFIRM, 0.0f);
            }
        }
        else if (game->players[owner].out)
        {
            player_slot_t *const slot = &game->players[owner];
            slot->out = false;
            slot->lives = STARTING_LIVES;
            slot->score = 0;
            slot->respawn_timer = LATE_JOIN_DELAY;
            audio_play(game, SFX_MENU_CONFIRM, 0.0f);
        }
    }
}

static bool any_device_pressed(const game_t *const game)
{
    return input_any_pressed(game, INPUT_BUTTON_START) != INPUT_DEVICE_NONE ||
           input_any_pressed(game, INPUT_BUTTON_ATTACK) != INPUT_DEVICE_NONE;
}

static bool joined_pressed_start(const game_t *const game)
{
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const player_slot_t *const player = &game->players[slot];
        if (player->joined && !player->out &&
            input_pressed(game, player->device, INPUT_BUTTON_START))
        {
            return true;
        }
    }
    return false;
}

static void step_playing(game_t *const game, const float delta_seconds)
{
    if (game->demo_mode)
    {
        if (any_device_pressed(game) || game->screen_time > DEMO_LENGTH_SECONDS)
        {
            game_return_to_title(game);
            return;
        }
    }
    else
    {
        if (joined_pressed_start(game))
        {
            game->paused = true;
            game->pause_selection = 0;
            return;
        }
        handle_late_joins(game);
    }

    game->time += delta_seconds;
    player_update(game, delta_seconds);
    ai_update(game, delta_seconds);
    fighter_update(game, delta_seconds);
    physics_update(game, delta_seconds);
    combat_update(game, delta_seconds);
    projectile_update(game, delta_seconds);
    items_update(game, delta_seconds);
    particles_update(game, delta_seconds);
    level_update(game, delta_seconds);
    camera_update(game, delta_seconds);
    entity_flush_destroyed(game);

    if (game->screen == GAME_SCREEN_PLAYING && !player_any_in_game(game))
    {
        game->continue_timer = CONTINUE_SECONDS;
        game_set_screen(game, GAME_SCREEN_GAME_OVER);
    }
}

/* One fixed simulation step for whatever screen is up. */
static void step(game_t *const game, const float delta_seconds)
{
    game->screen_time += delta_seconds;
    switch (game->screen)
    {
        case GAME_SCREEN_TITLE:
            screens_update_title(game, delta_seconds);
            break;
        case GAME_SCREEN_SELECT:
            screens_update_select(game, delta_seconds);
            break;
        case GAME_SCREEN_PLAYING:
            if (game->paused)
            {
                screens_update_pause(game);
            }
            else
            {
                step_playing(game, delta_seconds);
            }
            break;
        case GAME_SCREEN_STAGE_CLEAR:
            /* The world keeps drifting (particles, corpses) behind the card. */
            particles_update(game, delta_seconds);
            entity_flush_destroyed(game);
            screens_update_stage_clear(game, delta_seconds);
            break;
        case GAME_SCREEN_GAME_OVER:
            screens_update_game_over(game, delta_seconds);
            break;
        case GAME_SCREEN_VICTORY:
            screens_update_victory(game, delta_seconds);
            break;
        default:
            break;
    }
}

/* Keys that act once per rendered frame, outside the simulation. */
static void handle_window_keys(game_t *const game)
{
    if (IsKeyPressed(KEY_F11))
    {
        ToggleBorderlessWindowed();
    }
    if (IsKeyPressed(KEY_F1))
    {
        game->debug_draw = !game->debug_draw;
    }
    if (IsKeyPressed(KEY_ESCAPE))
    {
        switch (game->screen)
        {
            case GAME_SCREEN_TITLE:
                game->quit_requested = true;
                break;
            case GAME_SCREEN_PLAYING:
                if (game->demo_mode)
                {
                    game_return_to_title(game);
                }
                else
                {
                    game->paused = !game->paused;
                    game->pause_selection = 0;
                }
                break;
            default:
                game_return_to_title(game);
                break;
        }
    }
}

static void draw(game_t *const game)
{
    BeginTextureMode(game->target);
    ClearBackground(BLACK);
    switch (game->screen)
    {
        case GAME_SCREEN_TITLE:
            screens_draw_title(game);
            break;
        case GAME_SCREEN_SELECT:
            screens_draw_select(game);
            break;
        case GAME_SCREEN_PLAYING:
            render_world(game);
            hud_draw(game);
            if (game->paused)
            {
                screens_draw_pause(game);
            }
            break;
        case GAME_SCREEN_STAGE_CLEAR:
            render_world(game);
            hud_draw(game);
            screens_draw_stage_clear(game);
            break;
        case GAME_SCREEN_GAME_OVER:
            render_world(game);
            hud_draw(game);
            screens_draw_game_over(game);
            break;
        case GAME_SCREEN_VICTORY:
            screens_draw_victory(game);
            break;
        default:
            break;
    }
    EndTextureMode();

    BeginDrawing();
    ClearBackground(BLACK);
    render_present(game);
    EndDrawing();
}

/* ========================================================================== */
/* Lifetime                                                                   */
/* ========================================================================== */

void game_init(game_t *const game)
{
    memset(game, 0, sizeof(*game));
    clear_all_slots(game);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        game->entities[index].brain_index = -1;
    }

    game->target = LoadRenderTexture(VIRTUAL_WIDTH, VIRTUAL_HEIGHT);
    SetTextureFilter(game->target.texture, TEXTURE_FILTER_POINT);

    ai_init();
    audio_init(game);
    camera_reset(game, 0.0f);
    game_set_screen(game, GAME_SCREEN_TITLE);
}

void game_shutdown(game_t *const game)
{
    audio_shutdown(game);
    UnloadRenderTexture(game->target);
}

void game_frame(game_t *const game, const float frame_seconds)
{
    handle_window_keys(game);
    input_poll(game);

    game->accumulator += frame_seconds < MAX_FRAME_SECONDS ? frame_seconds
                                                           : MAX_FRAME_SECONDS;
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
        game->accumulator = 0.0f; /* fell too far behind: drop the backlog */
    }

    audio_update(game);
    draw(game);
}
