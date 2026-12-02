/*
 * player.c
 * ----------------------------------------------------------------------------
 * The courier (see player.h).
 * ----------------------------------------------------------------------------
 */

#include "player.h"

#include <math.h>

#include "audio.h"
#include "game.h"
#include "level.h"
#include "movement.h"
#include "particles.h"
#include "solver.h"

#define RUN_DUST_SPEED 240.0f
#define RUN_DUST_INTERVAL 0.11f
#define SLIDE_DUST_INTERVAL 0.07f
#define LAND_SOUND_SPEED 240.0f
#define SCARF_DAMPING 0.90f
#define SCARF_GRAVITY 420.0f
#define SCARF_BREEZE 120.0f
#define SCARF_ITERATIONS 3

/* ========================================================================== */
/* Scarf                                                                      */
/* ========================================================================== */

Vector2 player_neck(const entity_t *const player)
{
    Vector2 neck;
    neck.x = player->x - (float)player->facing * 2.0f;
    neck.y = player->y - player->half_height + 9.0f;
    return neck;
}

Vector2 player_hand(const entity_t *const player)
{
    Vector2 hand;
    hand.x = player->x + (float)player->facing * 3.0f;
    hand.y = player->y - player->half_height + 2.0f;
    return hand;
}

static void scarf_reset(entity_t *const player)
{
    const Vector2 neck = player_neck(player);
    for (int point = 0; point < SCARF_POINTS; ++point)
    {
        player->scarf[point].x = neck.x - (float)(player->facing * point) * SCARF_SEGMENT_LENGTH;
        player->scarf[point].y = neck.y + (float)point;
        player->scarf_previous[point] = player->scarf[point];
    }
}

/* Verlet integration plus a few distance constraint passes.  The first
 * point is pinned to the neck. */
static void scarf_update(entity_t *const player, const float delta_seconds)
{
    const Vector2 neck = player_neck(player);
    player->scarf[0] = neck;
    player->scarf_previous[0] = neck;

    const float dt2 = delta_seconds * delta_seconds;
    for (int point = 1; point < SCARF_POINTS; ++point)
    {
        Vector2 *const current = &player->scarf[point];
        Vector2 *const previous = &player->scarf_previous[point];
        const float flutter = sinf(player->anim_time * 9.0f + (float)point * 0.8f);
        Vector2 velocity;
        velocity.x = (current->x - previous->x) * SCARF_DAMPING;
        velocity.y = (current->y - previous->y) * SCARF_DAMPING;
        velocity.x += -(float)player->facing * SCARF_BREEZE * dt2;
        velocity.y += (SCARF_GRAVITY + flutter * 160.0f) * dt2;
        *previous = *current;
        current->x += velocity.x;
        current->y += velocity.y;
    }

    for (int iteration = 0; iteration < SCARF_ITERATIONS; ++iteration)
    {
        for (int point = 1; point < SCARF_POINTS; ++point)
        {
            Vector2 *const a = &player->scarf[point - 1];
            Vector2 *const b = &player->scarf[point];
            const float dx = b->x - a->x;
            const float dy = b->y - a->y;
            const float distance = sqrtf(dx * dx + dy * dy);
            if (distance < 0.0001f)
            {
                continue;
            }
            const float error = (distance - SCARF_SEGMENT_LENGTH) / distance;
            if (point == 1)
            {
                b->x -= dx * error;
                b->y -= dy * error;
            }
            else
            {
                a->x += dx * error * 0.5f;
                a->y += dy * error * 0.5f;
                b->x -= dx * error * 0.5f;
                b->y -= dy * error * 0.5f;
            }
        }
    }
}

/* ========================================================================== */
/* Lifetime                                                                   */
/* ========================================================================== */

entity_t *player_get(game_t *const game)
{
    return entity_from_handle(game, game->level.player);
}

void player_spawn(game_t *const game)
{
    entity_t *const player = entity_spawn(game, ENTITY_KIND_PLAYER);
    if (player == NULL)
    {
        return;
    }
    const Vector2 spawn = game->level.spawn;
    movement_reset(player, spawn.x, spawn.y);
    player->on_ground = true;
    player->facing = spawn.x < (float)WORLD_WIDTH * 0.5f ? 1 : -1;
    player->player_state = PLAYER_STATE_ALIVE;
    scarf_reset(player);
    game->level.player = entity_get_handle(game, player);
    particles_puff(game, (Vector2)
    {
        spawn.x, spawn.y + 4.0f
    }
    , 6, (Color)
    {
        190, 195, 230, 140
    }
    );
}

void player_kill(game_t *const game, const death_cause_t cause)
{
    entity_t *const player = player_get(game);
    if (player == NULL || player->player_state != PLAYER_STATE_ALIVE || game->invincible)
    {
        return;
    }
    player->player_state = PLAYER_STATE_DEAD;
    player->death_cause = cause;
    player->state_timer = 0.0f;
    player->hook_anchor = -1;
    game->level.deaths += 1;

    particles_death_burst(game, (Vector2)
    {
        player->x, player->y
    }
    ,
                          (Vector2)
                          {
                              player->vx, player->vy
                          }
                          );
    audio_play(game, SFX_DEATH, 0.05f);
    game_shake(game, SHAKE_DEATH);
}

void player_begin_exit(game_t *const game, entity_t *const player)
{
    player->player_state = PLAYER_STATE_EXITING;
    player->state_timer = 0.0f;
    player->hook_anchor = -1;
    player->vy = 0.0f;
    audio_play(game, SFX_EXIT, 0.0f);
    particles_ring(game, (Vector2)
    {
        player->x, player->y
    }
    , (Color)
    {
        230, 240, 255, 230
    }
    , 46.0f);
}

void player_setup_figure(entity_t *const figure, const Vector2 feet, const int facing)
{
    movement_reset(figure, feet.x, feet.y - PLAYER_HALF_HEIGHT);
    figure->kind = ENTITY_KIND_PLAYER;
    figure->player_state = PLAYER_STATE_ALIVE;
    figure->on_ground = true;
    figure->facing = facing;
    figure->squash = 0.0f;
    scarf_reset(figure);
}

void player_animate_figure(entity_t *const figure, const float delta_seconds)
{
    figure->anim_time += delta_seconds;
    scarf_update(figure, delta_seconds);
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

static move_input_t read_input(game_t *const game, const entity_t *const player)
{
    move_input_t input =
    {
        0
    }
    ;
    if (solver_bot_input(game, &input))
    {
        input.jump_pressed = input.jump_held && !player->jump_held_last;
        input.hook_pressed = input.hook_held && !player->hook_held_last;
        return input;
    }
    input.move_x = game->input.move.x;
    input.move_y = game->input.move.y;
    input.jump_held = input_held(game, INPUT_BUTTON_JUMP);
    input.jump_pressed = input_pressed(game, INPUT_BUTTON_JUMP);
    input.hook_held = input_held(game, INPUT_BUTTON_HOOK);
    input.hook_pressed = input_pressed(game, INPUT_BUTTON_HOOK);
    return input;
}

/* Sounds, particles and squash for whatever the step reported. */
static void react(game_t *const game, entity_t *const player, const move_events_t *const events,
                  const float delta_seconds)
{
    const Vector2 feet =
    {
        player->x, player->y + player->half_height
    }
    ;
    const Color dust =
    {
        205, 200, 220, 150
    }
    ;

    if (events->jumped)
    {
        audio_play(game, SFX_JUMP, 0.06f);
        particles_dust(game, feet, 5, dust);
        player->squash = 0.25f;
    }
    if (events->wall_jumped)
    {
        audio_play(game, SFX_WALL_JUMP, 0.06f);
        const Vector2 wall =
        {
            player->x - (float)player->facing * player->half_width, player->y
        }
        ;
        particles_dust(game, wall, 6, dust);
        player->squash = 0.22f;
    }
    if (events->rope_jumped)
    {
        audio_play(game, SFX_JUMP, 0.06f);
        player->squash = 0.2f;
    }
    if (events->landed && events->landing_speed > LAND_SOUND_SPEED)
    {
        const float strength = fminf(events->landing_speed / MAX_FALL_SPEED, 1.0f);
        audio_play_volume(game, SFX_LAND, 0.08f, 0.35f + 0.5f * strength);
        particles_dust(game, feet, 3 + (int)(strength * 6.0f), dust);
        player->squash = -0.12f - 0.22f * strength;
    }
    if (events->drum_bounced)
    {
        level_bump_drum(game, events->drum_x, events->drum_y);
        audio_play(game, SFX_DRUM, 0.04f);
        const Vector2 skin =
        {
            (float)(events->drum_x * TILE_SIZE) + (float)TILE_SIZE * 0.5f,
                               (float)(events->drum_y * TILE_SIZE)
                               }
                               ;
        particles_ring(game, skin, (Color)
        {
            255, 210, 160, 200
        }
        , 30.0f);
        player->squash = 0.35f;
    }
    if (events->hooked && player->hook_anchor >= 0)
    {
        audio_play(game, SFX_HOOK, 0.05f);
        particles_sparks(game, game->level.anchors[player->hook_anchor], 5,
                         (Color)
                         {
                             255, 230, 180, 255
                         }
                         );
    }
    if (events->unhooked && !events->rope_jumped)
    {
        audio_play_volume(game, SFX_RELEASE, 0.05f, 0.5f);
    }
    if (events->hook_missed)
    {
        audio_play_volume(game, SFX_WHIFF, 0.08f, 0.6f);
    }
    if (events->dropped_through)
    {
        particles_dust(game, feet, 3, dust);
    }
    for (int index = 0; index < events->crumble_count; ++index)
    {
        level_trigger_crumble(game, events->crumble_x[index], events->crumble_y[index]);
    }

    /* Trickles of dust while sliding down walls and sprinting. */
    player->dust_timer -= delta_seconds;
    if (player->dust_timer <= 0.0f)
    {
        if (events->wall_sliding)
        {
            const Vector2 contact =
            {
                player->x + (float)player->wall_side * player->half_width,
                                      player->y - 4.0f
                                      }
                                      ;
            particles_dust(game, contact, 1, dust);
            player->dust_timer = SLIDE_DUST_INTERVAL;
        }
        else if (player->on_ground && fabsf(player->vx) > RUN_DUST_SPEED)
        {
            const Vector2 heel =
            {
                player->x - (float)player->facing * 6.0f, feet.y - 2.0f
            }
            ;
            particles_dust(game, heel, 1, dust);
            player->dust_timer = RUN_DUST_INTERVAL;
        }
    }
}

void player_update(game_t *const game, const float delta_seconds)
{
    entity_t *const player = player_get(game);
    if (player == NULL)
    {
        return;
    }
    player->anim_time += delta_seconds;
    player->state_timer += delta_seconds;

    if (player->player_state == PLAYER_STATE_DEAD)
    {
        if (player->state_timer >= DEATH_RESTART_SECONDS)
        {
            level_restart_attempt(game); /* frees this entity */
        }
        return;
    }
    if (player->player_state == PLAYER_STATE_EXITING)
    {
        /* Ease into the middle of the doorway. */
        const Rectangle gate = game->level.gate_rect;
        const float target_x = gate.x + gate.width * 0.5f;
        player->x += (target_x - player->x) * fminf(1.0f, delta_seconds * 8.0f);
        player->vx = 0.0f;
        scarf_update(player, delta_seconds);
        return;
    }

    const move_input_t input = read_input(game, player);
    move_events_t events;
    movement_step(&game->level, player, &input, delta_seconds, &events);
    player->jump_held_last = input.jump_held;
    player->hook_held_last = input.hook_held;

    react(game, player, &events, delta_seconds);

    if (player->on_ground)
    {
        player->run_cycle += fabsf(player->vx) * delta_seconds * 0.045f;
    }
    player->squash += (0.0f - player->squash) * fminf(1.0f, delta_seconds * 12.0f);
    scarf_update(player, delta_seconds);

    if (events.touched_spikes)
    {
        player_kill(game, DEATH_SPIKES);
    }
}
