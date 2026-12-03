/*
 * lamps.c
 * ----------------------------------------------------------------------------
 * Breakable street lamps (see lamps.h).
 * ----------------------------------------------------------------------------
 */

#include "lamps.h"

#include <math.h>
#include <string.h>

#include "audio.h"
#include "game.h"
#include "particles.h"
#include "render.h"

#define LAMP_SOLID_FLAGS (BOX_FLAG_SOLID | BOX_FLAG_LAMP)

/* The render chunk a post is drawn in (render.h's grid). */
static int lamp_chunk(const city_lamp_post_t *const post)
{
    int cx = (int)floorf((post->base.x - RENDER_CHUNK_ORIGIN) / RENDER_CHUNK_SIZE);
    int cz = (int)floorf((post->base.z - RENDER_CHUNK_ORIGIN) / RENDER_CHUNK_SIZE);
    cx = cx < 0 ? 0 : (cx >= RENDER_CHUNKS ? RENDER_CHUNKS - 1 : cx);
    cz = cz < 0 ? 0 : (cz >= RENDER_CHUNKS ? RENDER_CHUNKS - 1 : cz);
    return cz * RENDER_CHUNKS + cx;
}

static void mark_dirty(game_t *const game, const int lamp)
{
    game->lamps.dirty_chunks |= 1ull << lamp_chunk(&game->city.lamp_posts[lamp]);
}

static void set_solid(game_t *const game, const int lamp, const bool solid)
{
    const int box = game->city.lamp_posts[lamp].box;
    if (box < 0 || box >= game->city.box_count)
    {
        return;
    }
    city_box_t *const target = &game->city.boxes[box];
    target->flags = solid ? (unsigned short)(target->flags | BOX_FLAG_SOLID)
                          : (unsigned short)(target->flags & ~BOX_FLAG_SOLID);
}

void lamps_reset(game_t *const game)
{
    for (int lamp = 0; lamp < game->city.lamp_count; ++lamp)
    {
        if (game->lamps.lamps[lamp].down)
        {
            mark_dirty(game, lamp);
        }
        set_solid(game, lamp, true);
    }
    const unsigned long long dirty = game->lamps.dirty_chunks;
    memset(&game->lamps, 0, sizeof(game->lamps));
    game->lamps.dirty_chunks = dirty;
}

int lamps_from_box(const game_t *const game, const int box)
{
    if (box < 0 || box >= game->city.box_count ||
        (game->city.boxes[box].flags & BOX_FLAG_LAMP) == 0u)
    {
        return -1;
    }
    for (int lamp = 0; lamp < game->city.lamp_count; ++lamp)
    {
        if (game->city.lamp_posts[lamp].box == box)
        {
            return lamp;
        }
    }
    return -1;
}

void lamps_restore(game_t *const game, const int lamp)
{
    if (lamp < 0 || lamp >= game->city.lamp_count || !game->lamps.lamps[lamp].down)
    {
        return;
    }
    game->lamps.lamps[lamp].down = false;
    game->lamps.down_count -= 1;
    set_solid(game, lamp, true);
    mark_dirty(game, lamp);
}

/* Past LAMP_MAX_DOWN, the post that has been down longest goes back up. */
static void make_room(game_t *const game)
{
    if (game->lamps.down_count < LAMP_MAX_DOWN)
    {
        return;
    }
    int oldest = -1;
    for (int lamp = 0; lamp < game->city.lamp_count; ++lamp)
    {
        const lamp_state_t *const state = &game->lamps.lamps[lamp];
        if (state->down && (oldest < 0 || state->time > game->lamps.lamps[oldest].time))
        {
            oldest = lamp;
        }
    }
    lamps_restore(game, oldest);
}

static void fall(game_t *const game, const int lamp, const float yaw, const bool effects)
{
    make_room(game);
    lamp_state_t *const state = &game->lamps.lamps[lamp];
    state->down = true;
    state->fall_yaw = yaw;
    state->time = 0.0f;
    game->lamps.down_count += 1;
    set_solid(game, lamp, false);
    mark_dirty(game, lamp);
    if (effects)
    {
        const city_lamp_post_t *const post = &game->city.lamp_posts[lamp];
        const Vector3 hit = { post->base.x, post->base.y + 0.8f, post->base.z };
        audio_play_at(game, SFX_CRASH, hit, 0.8f, 0.15f);
        particles_sparks(game, hit, CLITERAL(Vector3){ sinf(yaw), 0.5f, cosf(yaw) }, 10);
        particles_glass(game, game->city.lamps[lamp], 5);
    }
}

bool lamps_knock_down(game_t *const game, const int lamp, const Vector3 direction)
{
    if (lamp < 0 || lamp >= game->city.lamp_count || game->lamps.lamps[lamp].down)
    {
        return false;
    }
    const float length = sqrtf(direction.x * direction.x + direction.z * direction.z);
    const float yaw = length > 0.01f ? yaw_from_direction(direction.x, direction.z)
                                     : game->city.lamp_posts[lamp].yaw;
    fall(game, lamp, yaw, true);
    return true;
}

void lamps_blast(game_t *const game, const Vector3 position, const float radius)
{
    for (int lamp = 0; lamp < game->city.lamp_count; ++lamp)
    {
        const Vector3 base = game->city.lamp_posts[lamp].base;
        const Vector3 away = { base.x - position.x, 0.0f, base.z - position.z };
        if (away.x * away.x + away.z * away.z < radius * radius)
        {
            lamps_knock_down(game, lamp, away);
        }
    }
}

float lamps_fall_amount(const lamp_state_t *const state)
{
    if (!state->down)
    {
        return 0.0f;
    }
    /* Slow to start, then it goes: like something toppling under gravity. */
    const float t = state->time / LAMP_FALL_SECONDS;
    return t >= 1.0f ? 1.0f : t * t;
}

void lamps_update(game_t *const game, const float delta_seconds)
{
    for (int lamp = 0; lamp < game->city.lamp_count; ++lamp)
    {
        lamp_state_t *const state = &game->lamps.lamps[lamp];
        if (!state->down)
        {
            continue;
        }
        state->time += delta_seconds;
        /* Clients follow the host's list instead of their own clock. */
        if (game->net.role != NET_ROLE_CLIENT && state->time > LAMP_RESPAWN_SECONDS &&
            game_nearest_player_distance(game, game->city.lamp_posts[lamp].base) >
                LAMP_RESPAWN_CLEAR)
        {
            lamps_restore(game, lamp);
        }
    }
}

void lamps_apply_down_list(game_t *const game, const unsigned short *const lamps,
                           const float *const yaws, const int count)
{
    static bool listed[MAX_CITY_LAMPS];
    memset(listed, 0, sizeof(listed));
    for (int index = 0; index < count; ++index)
    {
        const int lamp = (int)lamps[index];
        if (lamp >= game->city.lamp_count)
        {
            continue;
        }
        listed[lamp] = true;
        if (!game->lamps.lamps[lamp].down)
        {
            /* Seen falling now: animate it from upright, with the noise. */
            fall(game, lamp, yaws[index], true);
        }
    }
    for (int lamp = 0; lamp < game->city.lamp_count; ++lamp)
    {
        if (game->lamps.lamps[lamp].down && !listed[lamp])
        {
            lamps_restore(game, lamp);
        }
    }
}
