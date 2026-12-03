/*
 * breakables.c
 * ----------------------------------------------------------------------------
 * Lamp posts and trees that give way (see breakables.h).
 * ----------------------------------------------------------------------------
 */

#include "breakables.h"

#include <math.h>
#include <string.h>

#include "audio.h"
#include "game.h"
#include "particles.h"
#include "render.h"

static const breakable_kind_def_t kind_defs[BREAKABLE_KIND_COUNT] = {
    [BREAKABLE_LAMP] = { 4.0f, 0.85f, 0.7f, 1.48f },
    [BREAKABLE_TREE] = { 7.0f, 0.65f, 1.1f, 1.25f },   /* rests on its crown */
    [BREAKABLE_TRAFFIC_LIGHT] = { 4.0f, 0.85f, 0.7f, 1.48f },
};

const breakable_kind_def_t *breakable_kind_def(const breakable_kind_t kind)
{
    return &kind_defs[kind];
}

/* The render chunk it is drawn in (render.h's grid). */
static int chunk_of_base(const Vector3 base)
{
    int cx = (int)floorf((base.x - RENDER_CHUNK_ORIGIN) / RENDER_CHUNK_SIZE);
    int cz = (int)floorf((base.z - RENDER_CHUNK_ORIGIN) / RENDER_CHUNK_SIZE);
    cx = cx < 0 ? 0 : (cx >= RENDER_CHUNKS ? RENDER_CHUNKS - 1 : cx);
    cz = cz < 0 ? 0 : (cz >= RENDER_CHUNKS ? RENDER_CHUNKS - 1 : cz);
    return cz * RENDER_CHUNKS + cx;
}

static void mark_dirty(game_t *const game, const int index)
{
    game->breakables.dirty_chunks |= 1ull << chunk_of_base(game->city.breakables[index].base);
}

static void set_solid(game_t *const game, const int index, const bool solid)
{
    const int box = game->city.breakables[index].box;
    if (box < 0 || box >= game->city.box_count)
    {
        return;
    }
    city_box_t *const target = &game->city.boxes[box];
    if (solid)
    {
        target->flags = (unsigned short)(target->flags | BOX_FLAG_SOLID);
        if (game->city.breakables[index].kind == BREAKABLE_TREE ||
            game->city.breakables[index].kind == BREAKABLE_TRAFFIC_LIGHT)
        {
            target->flags = (unsigned short)(target->flags | BOX_FLAG_SHOTS);
        }
    }
    else
    {
        target->flags = (unsigned short)(target->flags & ~(BOX_FLAG_SOLID | BOX_FLAG_SHOTS));
    }
}

void breakables_reset(game_t *const game)
{
    for (int index = 0; index < game->city.breakable_count; ++index)
    {
        if (game->breakables.items[index].down)
        {
            mark_dirty(game, index);
        }
        set_solid(game, index, true);
    }
    const unsigned long long dirty = game->breakables.dirty_chunks;
    memset(&game->breakables, 0, sizeof(game->breakables));
    game->breakables.dirty_chunks = dirty;
}

int breakables_from_box(const game_t *const game, const int box)
{
    if (box < 0 || box >= game->city.box_count ||
        (game->city.boxes[box].flags & BOX_FLAG_BREAKABLE) == 0u)
    {
        return -1;
    }
    for (int index = 0; index < game->city.breakable_count; ++index)
    {
        if (game->city.breakables[index].box == box)
        {
            return index;
        }
    }
    return -1;
}

void breakables_restore(game_t *const game, const int index)
{
    if (index < 0 || index >= game->city.breakable_count || !game->breakables.items[index].down)
    {
        return;
    }
    game->breakables.items[index].down = false;
    game->breakables.down_count -= 1;
    set_solid(game, index, true);
    mark_dirty(game, index);
}

/* Past BREAKABLE_MAX_DOWN, the one that has been down longest goes back. */
static void make_room(game_t *const game)
{
    if (game->breakables.down_count < BREAKABLE_MAX_DOWN)
    {
        return;
    }
    int oldest = -1;
    for (int index = 0; index < game->city.breakable_count; ++index)
    {
        const breakable_state_t *const state = &game->breakables.items[index];
        if (state->down && (oldest < 0 || state->time > game->breakables.items[oldest].time))
        {
            oldest = index;
        }
    }
    breakables_restore(game, oldest);
}

static void fall(game_t *const game, const int index, const float yaw, const bool effects)
{
    make_room(game);
    breakable_state_t *const state = &game->breakables.items[index];
    state->down = true;
    state->fall_yaw = yaw;
    state->time = 0.0f;
    game->breakables.down_count += 1;
    set_solid(game, index, false);
    mark_dirty(game, index);
    if (!effects)
    {
        return;
    }
    const city_breakable_t *const item = &game->city.breakables[index];
    const Vector3 hit = { item->base.x, item->base.y + 0.8f, item->base.z };
    audio_play_at(game, SFX_CRASH, hit, item->kind == BREAKABLE_TREE ? 0.9f : 0.8f, 0.15f);
    if (item->kind == BREAKABLE_LAMP || item->kind == BREAKABLE_TRAFFIC_LIGHT)
    {
        particles_sparks(game, hit, CLITERAL(Vector3){ sinf(yaw), 0.5f, cosf(yaw) }, 10);
        const Vector3 bulb = { item->base.x + sinf(item->yaw) * 1.1f, item->base.y + 5.45f,
                               item->base.z + cosf(item->yaw) * 1.1f };
        particles_glass(game, bulb, 5);
    }
    else
    {
        const Vector3 crown = { item->base.x, item->base.y + item->size.y * 0.55f, item->base.z };
        particles_leaves(game, crown, item->color, 18);
    }
}

bool breakables_knock_down(game_t *const game, const int index, const Vector3 direction)
{
    if (index < 0 || index >= game->city.breakable_count || game->breakables.items[index].down)
    {
        return false;
    }
    const float length = sqrtf(direction.x * direction.x + direction.z * direction.z);
    const float yaw = length > 0.01f ? yaw_from_direction(direction.x, direction.z)
                                     : game->city.breakables[index].yaw;
    fall(game, index, yaw, true);
    return true;
}

void breakables_blast(game_t *const game, const Vector3 position, const float radius)
{
    for (int index = 0; index < game->city.breakable_count; ++index)
    {
        const Vector3 base = game->city.breakables[index].base;
        const Vector3 away = { base.x - position.x, 0.0f, base.z - position.z };
        if (away.x * away.x + away.z * away.z < radius * radius)
        {
            breakables_knock_down(game, index, away);
        }
    }
}

float breakables_fall_amount(const game_t *const game, const int index)
{
    const breakable_state_t *const state = &game->breakables.items[index];
    if (!state->down)
    {
        return 0.0f;
    }
    /* Slow to start, then it goes: like something toppling under gravity. */
    const float seconds = kind_defs[game->city.breakables[index].kind].fall_seconds;
    const float t = state->time / seconds;
    return t >= 1.0f ? 1.0f : t * t;
}

bool breakables_lamp_down(const game_t *const game, const int lamp)
{
    const int index = game->city.lamp_breakable[lamp];
    return index >= 0 && game->breakables.items[index].down;
}

void breakables_update(game_t *const game, const float delta_seconds)
{
    for (int index = 0; index < game->city.breakable_count; ++index)
    {
        breakable_state_t *const state = &game->breakables.items[index];
        if (!state->down)
        {
            continue;
        }
        state->time += delta_seconds;
        /* Clients follow the host's list instead of their own clock. */
        if (game->net.role != NET_ROLE_CLIENT && state->time > BREAKABLE_RESPAWN_SECONDS &&
            game_nearest_player_distance(game, game->city.breakables[index].base) >
                BREAKABLE_RESPAWN_CLEAR)
        {
            breakables_restore(game, index);
        }
    }
}

void breakables_apply_down_list(game_t *const game, const unsigned short *const indices,
                                const float *const yaws, const int count)
{
    static bool listed[MAX_CITY_BREAKABLES];
    memset(listed, 0, sizeof(listed));
    for (int entry = 0; entry < count; ++entry)
    {
        const int index = (int)indices[entry];
        if (index >= game->city.breakable_count)
        {
            continue;
        }
        listed[index] = true;
        if (!game->breakables.items[index].down)
        {
            /* Seen falling now: animate it from upright.  The host's crash,
             * sparks and leaves arrive as their own events. */
            fall(game, index, yaws[entry], false);
        }
    }
    for (int index = 0; index < game->city.breakable_count; ++index)
    {
        if (game->breakables.items[index].down && !listed[index])
        {
            breakables_restore(game, index);
        }
    }
}
