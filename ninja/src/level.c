/*
 * level.c
 * ----------------------------------------------------------------------------
 * Stage loading, tile queries and objectives (see level.h).
 * ----------------------------------------------------------------------------
 */

#include "level.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"

#include "audio.h"
#include "game.h"
#include "guard.h"
#include "hazards.h"
#include "particles.h"
#include "player.h"
#include "stages.h"

#define LOS_STEP_PIXELS 4.0f
#define RAYCAST_STEP_PIXELS 2.0f
#define HINT_SECONDS 6.0f
#define GATE_TRIGGER_HALF 11.0f
#define EMBER_RATE 2.5f /* embers per second per lit lantern */

/* ========================================================================== */
/* Tile queries                                                               */
/* ========================================================================== */

static bool in_grid(const int tile_x, const int tile_y)
{
    return tile_x >= 0 && tile_x < GRID_WIDTH && tile_y >= 0 && tile_y < GRID_HEIGHT;
}

static int tile_of(const float pixels)
{
    return (int)floorf(pixels / (float)TILE_SIZE);
}

tile_type_t level_tile(const level_state_t *const level, const int tile_x, const int tile_y)
{
    if (!in_grid(tile_x, tile_y))
    {
        return TILE_SOLID;
    }
    return (tile_type_t)level->tiles[tile_y][tile_x];
}

bool level_tile_blocks(const level_state_t *const level, const int tile_x, const int tile_y)
{
    switch (level_tile(level, tile_x, tile_y))
    {
    case TILE_SOLID:
    case TILE_DRUM:
    case TILE_TRAP:
        return true;
    case TILE_CRUMBLE:
        return level->crumble[tile_y][tile_x] != CRUMBLE_GONE;
    default:
        return false;
    }
}

bool level_tile_is_one_way(const level_state_t *const level, const int tile_x, const int tile_y)
{
    return level_tile(level, tile_x, tile_y) == TILE_ONE_WAY;
}

bool level_rect_hits_solid(const level_state_t *const level, const Rectangle rect)
{
    const int first_x = tile_of(rect.x + 0.01f);
    const int last_x = tile_of(rect.x + rect.width - 0.01f);
    const int first_y = tile_of(rect.y + 0.01f);
    const int last_y = tile_of(rect.y + rect.height - 0.01f);
    for (int tile_y = first_y; tile_y <= last_y; ++tile_y)
    {
        for (int tile_x = first_x; tile_x <= last_x; ++tile_x)
        {
            if (level_tile_blocks(level, tile_x, tile_y))
            {
                return true;
            }
        }
    }
    return false;
}

Rectangle level_spike_box(const level_state_t *const level, const int tile_x, const int tile_y)
{
    const float left = (float)(tile_x * TILE_SIZE);
    const float top = (float)(tile_y * TILE_SIZE);
    const float size = (float)TILE_SIZE;
    Rectangle box;
    switch ((direction_t)level->tile_dir[tile_y][tile_x])
    {
    case DIRECTION_DOWN: /* hanging from a ceiling */
        box = (Rectangle)
        {
            left + SPIKE_INSET, top, size - 2.0f * SPIKE_INSET, SPIKE_DEPTH
        }
        ;
        break;
    case DIRECTION_RIGHT: /* on a wall to the left */
        box = (Rectangle)
        {
            left, top + SPIKE_INSET, SPIKE_DEPTH, size - 2.0f * SPIKE_INSET
        }
        ;
        break;
    case DIRECTION_LEFT: /* on a wall to the right */
        box = (Rectangle)
        {
            left + size - SPIKE_DEPTH, top + SPIKE_INSET, SPIKE_DEPTH,
                           size - 2.0f * SPIKE_INSET
                           }
                           ;
        break;
    case DIRECTION_UP: /* on a floor */
    default:
        box = (Rectangle)
        {
            left + SPIKE_INSET, top + size - SPIKE_DEPTH, size - 2.0f * SPIKE_INSET,
                           SPIKE_DEPTH
                           }
                           ;
        break;
    }
    return box;
}

bool level_rect_hits_spikes(const level_state_t *const level, const Rectangle rect)
{
    const int first_x = tile_of(rect.x);
    const int last_x = tile_of(rect.x + rect.width);
    const int first_y = tile_of(rect.y);
    const int last_y = tile_of(rect.y + rect.height);
    for (int tile_y = first_y; tile_y <= last_y; ++tile_y)
    {
        for (int tile_x = first_x; tile_x <= last_x; ++tile_x)
        {
            if (level_tile(level, tile_x, tile_y) == TILE_SPIKES &&
                CheckCollisionRecs(rect, level_spike_box(level, tile_x, tile_y)))
            {
                return true;
            }
        }
    }
    return false;
}

bool level_line_of_sight(const level_state_t *const level, const Vector2 from, const Vector2 to)
{
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float length = sqrtf(dx * dx + dy * dy);
    const int steps = (int)(length / LOS_STEP_PIXELS) + 1;
    for (int step = 1; step < steps; ++step)
    {
        const float t = (float)step / (float)steps;
        const int tile_x = tile_of(from.x + dx * t);
        const int tile_y = tile_of(from.y + dy * t);
        if (level_tile_blocks(level, tile_x, tile_y))
        {
            return false;
        }
    }
    return true;
}

float level_raycast(const level_state_t *const level, const Vector2 origin, const Vector2 direction,
                    const float max_distance)
{
    for (float distance = 0.0f; distance < max_distance; distance += RAYCAST_STEP_PIXELS)
    {
        const int tile_x = tile_of(origin.x + direction.x * distance);
        const int tile_y = tile_of(origin.y + direction.y * distance);
        if (level_tile_blocks(level, tile_x, tile_y))
        {
            return distance;
        }
    }
    return max_distance;
}

bool level_rect_touches_circle(const Rectangle rect, const Vector2 center, const float radius)
{
    const float nearest_x = fmaxf(rect.x, fminf(center.x, rect.x + rect.width));
    const float nearest_y = fmaxf(rect.y, fminf(center.y, rect.y + rect.height));
    const float dx = center.x - nearest_x;
    const float dy = center.y - nearest_y;
    return dx * dx + dy * dy <= radius * radius;
}

bool level_body_in_gate(const level_state_t *const level, const Rectangle body)
{
    if (!level->has_gate)
    {
        return false;
    }
    const Vector2 center =
    {
        body.x + body.width * 0.5f, body.y + body.height * 0.5f
    }
    ;
    return CheckCollisionPointRec(center, level->gate_rect);
}

/* ========================================================================== */
/* Loading                                                                    */
/* ========================================================================== */

static Vector2 tile_center(const int tile_x, const int tile_y)
{
    Vector2 center;
    center.x = (float)(tile_x * TILE_SIZE) + (float)TILE_SIZE * 0.5f;
    center.y = (float)(tile_y * TILE_SIZE) + (float)TILE_SIZE * 0.5f;
    return center;
}

static void add_trap(level_state_t *const level, const int tile_x, const int tile_y,
                     const direction_t direction)
{
    level->tiles[tile_y][tile_x] = TILE_TRAP;
    level->tile_dir[tile_y][tile_x] = (unsigned char)direction;
    if (level->trap_count >= MAX_TRAPS)
    {
        return;
    }
    trap_t *const trap = &level->traps[level->trap_count++];
    trap->tile_x = tile_x;
    trap->tile_y = tile_y;
    trap->direction = direction;
    /* Neighboring traps fire a quarter period apart so rows of them ripple
     * instead of firing as one wall of arrows. */
    trap->phase = (float)((tile_x + tile_y * 2) % 4) * (ARROW_TRAP_PERIOD * 0.25f);
}

/* First pass: terrain only, so object setup can look at finished tiles. */
static void parse_tiles(level_state_t *const level, const stage_def_t *const stage)
{
    for (int tile_y = 0; tile_y < GRID_HEIGHT; ++tile_y)
    {
        const char *const row = stage->rows[tile_y];
        const int length = row != NULL ? (int)strlen(row) : 0;
        if (length != GRID_WIDTH)
        {
            TraceLog(LOG_WARNING, "stage %d row %d has %d columns (want %d)",
                     level->stage_index + 1, tile_y, length, GRID_WIDTH);
        }
        for (int tile_x = 0; tile_x < GRID_WIDTH; ++tile_x)
        {
            const char glyph = tile_x < length ? row[tile_x] : '.';
            tile_type_t type = TILE_EMPTY;
            switch (glyph)
            {
            case '#':
                type = TILE_SOLID;
                break;
            case '=':
                type = TILE_ONE_WAY;
                break;
            case 'x':
                type = TILE_SPIKES;
                break;
            case 'C':
                type = TILE_CRUMBLE;
                break;
            case 'D':
                type = TILE_DRUM;
                break;
            case '>':
                add_trap(level, tile_x, tile_y, DIRECTION_RIGHT);
                continue;
            case '<':
                add_trap(level, tile_x, tile_y, DIRECTION_LEFT);
                continue;
            case 'v':
                add_trap(level, tile_x, tile_y, DIRECTION_DOWN);
                continue;
            case '^':
                add_trap(level, tile_x, tile_y, DIRECTION_UP);
                continue;
            default:
                break;
            }
            level->tiles[tile_y][tile_x] = (unsigned char)type;
        }
    }

    /* Spikes grow out of whichever neighbor holds them up. */
    for (int tile_y = 0; tile_y < GRID_HEIGHT; ++tile_y)
    {
        for (int tile_x = 0; tile_x < GRID_WIDTH; ++tile_x)
        {
            if (level->tiles[tile_y][tile_x] != TILE_SPIKES)
            {
                continue;
            }
            direction_t direction = DIRECTION_UP;
            if (level_tile_blocks(level, tile_x, tile_y + 1))
            {
                direction = DIRECTION_UP;
            }
            else if (level_tile_blocks(level, tile_x, tile_y - 1))
            {
                direction = DIRECTION_DOWN;
            }
            else if (level_tile_blocks(level, tile_x - 1, tile_y))
            {
                direction = DIRECTION_RIGHT;
            }
            else if (level_tile_blocks(level, tile_x + 1, tile_y))
            {
                direction = DIRECTION_LEFT;
            }
            level->tile_dir[tile_y][tile_x] = (unsigned char)direction;
        }
    }
}

static void spawn_lantern(game_t *const game, const int tile_x, const int tile_y)
{
    entity_t *const lantern = entity_spawn(game, ENTITY_KIND_LANTERN);
    if (lantern == NULL)
    {
        return;
    }
    const Vector2 center = tile_center(tile_x, tile_y);
    lantern->x = center.x;
    lantern->y = center.y + 2.0f;
    lantern->radius = LANTERN_TOUCH_RADIUS;
    lantern->half_width = 9.0f;
    lantern->half_height = 11.0f;
    lantern->anim_time = (float)(tile_x * 7 + tile_y * 13) * 0.37f;
    game->level.lantern_total += 1;
}

static void spawn_charm(game_t *const game, const int tile_x, const int tile_y)
{
    entity_t *const charm = entity_spawn(game, ENTITY_KIND_CHARM);
    if (charm == NULL)
    {
        return;
    }
    const Vector2 center = tile_center(tile_x, tile_y);
    charm->x = center.x;
    charm->y = center.y;
    charm->radius = CHARM_TOUCH_RADIUS;
    charm->anim_time = (float)(tile_x * 5 + tile_y * 3) * 0.21f;
    game->level.charm_total += 1;
}

/* `tile_y` is the bottom tile of the two tile tall gate. */
static void spawn_gate(game_t *const game, const int tile_x, const int tile_y)
{
    level_state_t *const level = &game->level;
    entity_t *const gate = entity_spawn(game, ENTITY_KIND_GATE);
    if (gate == NULL)
    {
        return;
    }
    gate->x = (float)(tile_x * TILE_SIZE) + (float)TILE_SIZE * 0.5f;
    gate->y = (float)(tile_y * TILE_SIZE);
    gate->half_width = GATE_WIDTH * 0.5f;
    gate->half_height = (float)TILE_SIZE;
    gate->flags |= ENTITY_FLAG_GLOW;
    level->has_gate = true;
    level->gate_rect = (Rectangle)
    {
        gate->x - GATE_TRIGGER_HALF, gate->y - (float)TILE_SIZE + 10.0f,
                                    GATE_TRIGGER_HALF * 2.0f, (float)TILE_SIZE * 2.0f - 10.0f
                                    }
                                    ;
}

/* Second pass: everything that is not terrain. */
static void parse_objects(game_t *const game, const stage_def_t *const stage)
{
    level_state_t *const level = &game->level;
    bool has_spawn = false;
    for (int tile_y = 0; tile_y < GRID_HEIGHT; ++tile_y)
    {
        const char *const row = stage->rows[tile_y];
        const int length = row != NULL ? (int)strlen(row) : 0;
        for (int tile_x = 0; tile_x < GRID_WIDTH && tile_x < length; ++tile_x)
        {
            switch (row[tile_x])
            {
            case 'o':
                if (level->anchor_count < MAX_ANCHORS)
                {
                    level->anchors[level->anchor_count++] = tile_center(tile_x, tile_y);
                }
                break;
            case 'L':
                spawn_lantern(game, tile_x, tile_y);
                break;
            case '*':
                spawn_charm(game, tile_x, tile_y);
                break;
            case 'G':
                spawn_gate(game, tile_x, tile_y);
                break;
            case 'P':
                level->spawn.x = (float)(tile_x * TILE_SIZE) + (float)TILE_SIZE * 0.5f;
                level->spawn.y = (float)((tile_y + 1) * TILE_SIZE) - PLAYER_HALF_HEIGHT;
                has_spawn = true;
                break;
            case 'w':
                guard_spawn(game, tile_x, tile_y);
                break;
            case 'h':
                hazards_spawn_blade(game, tile_x, tile_y, false);
                break;
            case 'j':
                hazards_spawn_blade(game, tile_x, tile_y, true);
                break;
            default:
                break;
            }
        }
    }
    if (!has_spawn)
    {
        TraceLog(LOG_WARNING, "stage %d has no player start", level->stage_index + 1);
        level->spawn = tile_center(2, GRID_HEIGHT - 2);
    }
    level->gate_open = level->lantern_total == 0;
}

void level_load_stage(game_t *const game, int stage_index)
{
    if (stage_index < 0 || stage_index >= STAGE_COUNT)
    {
        stage_index = 0;
    }
    entity_clear_all(game);

    level_state_t *const level = &game->level;
    memset(level, 0, sizeof(*level));
    level->stage_index = stage_index;
    level->player = ENTITY_HANDLE_NONE;
    level->hint_timer = HINT_SECONDS;

    const stage_def_t *const stage = stages_get(stage_index);
    level->district = stage->district;
    parse_tiles(level, stage);
    parse_objects(game, stage);
    player_spawn(game);
    level->tiles_dirty = true;
}

void level_restart_attempt(game_t *const game)
{
    level_state_t *const level = &game->level;
    const int deaths = level->deaths;
    const int attempts = level->attempts + 1;
    const float hint = level->hint_timer;
    level_load_stage(game, level->stage_index);
    level->deaths = deaths;
    level->attempts = attempts;
    level->hint_timer = hint;
}

/* ========================================================================== */
/* Tile events                                                                */
/* ========================================================================== */

void level_trigger_crumble(game_t *const game, const int tile_x, const int tile_y)
{
    level_state_t *const level = &game->level;
    if (level_tile(level, tile_x, tile_y) != TILE_CRUMBLE ||
        level->crumble[tile_y][tile_x] != CRUMBLE_INTACT)
    {
        return;
    }
    level->crumble[tile_y][tile_x] = CRUMBLE_CRACKING;
    level->tile_timer[tile_y][tile_x] = CRUMBLE_DELAY_SECONDS;
    audio_play_volume(game, SFX_CREAK, 0.08f, 0.55f);
}

void level_bump_drum(game_t *const game, const int tile_x, const int tile_y)
{
    level_state_t *const level = &game->level;
    if (level_tile(level, tile_x, tile_y) == TILE_DRUM)
    {
        level->tile_timer[tile_y][tile_x] = 1.0f;
    }
}

float level_trap_charge(const level_state_t *const level, const int trap_index)
{
    if (trap_index < 0 || trap_index >= level->trap_count)
    {
        return 0.0f;
    }
    const float clock = level->attempt_time + level->traps[trap_index].phase;
    const float into_period = fmodf(clock, ARROW_TRAP_PERIOD);
    const float warn_start = ARROW_TRAP_PERIOD - ARROW_TRAP_WARNING_SECONDS;
    if (into_period < warn_start)
    {
        return 0.0f;
    }
    return (into_period - warn_start) / ARROW_TRAP_WARNING_SECONDS;
}

/* Crumbling tiles fall and come back; drum skins settle. */
static void update_tiles(game_t *const game, const float delta_seconds)
{
    level_state_t *const level = &game->level;
    const entity_t *const player = entity_from_handle(game, level->player);

    for (int tile_y = 0; tile_y < GRID_HEIGHT; ++tile_y)
    {
        for (int tile_x = 0; tile_x < GRID_WIDTH; ++tile_x)
        {
            const tile_type_t type = (tile_type_t)level->tiles[tile_y][tile_x];
            float *const timer = &level->tile_timer[tile_y][tile_x];
            if (type == TILE_DRUM)
            {
                *timer = fmaxf(0.0f, *timer - delta_seconds * 4.0f);
                continue;
            }
            if (type != TILE_CRUMBLE)
            {
                continue;
            }

            unsigned char *const state = &level->crumble[tile_y][tile_x];
            const Vector2 center = tile_center(tile_x, tile_y);
            if (*state == CRUMBLE_CRACKING)
            {
                *timer -= delta_seconds;
                if (*timer <= 0.0f)
                {
                    *state = CRUMBLE_GONE;
                    *timer = CRUMBLE_RESPAWN_SECONDS;
                    particles_tile_debris(game, center);
                    audio_play_volume(game, SFX_CRUMBLE, 0.1f, 0.7f);
                }
            }
            else if (*state == CRUMBLE_GONE)
            {
                *timer -= delta_seconds;
                if (*timer <= 0.0f)
                {
                    const Rectangle tile =
                    {
                        center.x - (float)TILE_SIZE * 0.5f,
                                             center.y - (float)TILE_SIZE * 0.5f, (float)TILE_SIZE,
                                             (float)TILE_SIZE
                                             }
                                             ;
                    const bool blocked = player != NULL &&
                                         player->player_state == PLAYER_STATE_ALIVE &&
                                         CheckCollisionRecs(tile, entity_rect(player));
                    if (blocked)
                    {
                        *timer = 0.1f; /* never rebuild inside the player */
                    }
                    else
                    {
                        *state = CRUMBLE_INTACT;
                        particles_puff(game, center, 4, (Color)
                        {
                            200, 190, 170, 120
                        }
                        );
                    }
                }
            }
        }
    }
}

/* ========================================================================== */
/* Objectives                                                                 */
/* ========================================================================== */

static void light_lantern(game_t *const game, entity_t *const lantern)
{
    level_state_t *const level = &game->level;
    lantern->flags |= ENTITY_FLAG_COLLECTED | ENTITY_FLAG_GLOW;
    lantern->collected_time = 0.0f;
    level->lanterns_lit += 1;

    const Vector2 center =
    {
        lantern->x, lantern->y
    }
    ;
    particles_lantern_lit(game, center);
    audio_play_pitched(game, SFX_LANTERN, 1.0f + 0.09f * (float)(level->lanterns_lit - 1), 0.9f);

    if (level->lanterns_lit >= level->lantern_total && !level->gate_open)
    {
        level->gate_open = true;
        level->gate_open_time = 0.0f;
        audio_play(game, SFX_GATE_OPEN, 0.0f);
        const Vector2 gate =
        {
            level->gate_rect.x + level->gate_rect.width * 0.5f,
                               level->gate_rect.y + level->gate_rect.height * 0.5f
                               }
                               ;
        particles_ring(game, gate, (Color)
        {
            220, 235, 255, 220
        }
        , 60.0f);
        particles_text(game, (Vector2)
        {
            gate.x, gate.y - 46.0f
        }
        , "GATE OPEN",
                       (Color)
                       {
                           230, 240, 255, 255
                       }
                       );
    }
}

static void take_charm(game_t *const game, entity_t *const charm)
{
    charm->flags |= ENTITY_FLAG_COLLECTED;
    charm->collected_time = 0.0f;
    game->level.charms_taken += 1;
    particles_charm_taken(game, (Vector2)
    {
        charm->x, charm->y
    }
    );
    audio_play(game, SFX_CHARM, 0.03f);
}

static void check_objectives(game_t *const game, entity_t *const player)
{
    level_state_t *const level = &game->level;
    const Rectangle body = entity_rect(player);

    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity) || entity_has_flag(entity, ENTITY_FLAG_COLLECTED))
        {
            continue;
        }
        const Vector2 center =
        {
            entity->x, entity->y
        }
        ;
        if (entity->kind == ENTITY_KIND_LANTERN &&
            level_rect_touches_circle(body, center, entity->radius))
        {
            light_lantern(game, entity);
        }
        else if (entity->kind == ENTITY_KIND_CHARM &&
                 level_rect_touches_circle(body, center, entity->radius))
        {
            take_charm(game, entity);
        }
    }

    if (level->gate_open && level_body_in_gate(level, body))
    {
        level->cleared = true;
        level->clear_timer = 0.0f;
        level->clear_time = level->attempt_time;
        player_begin_exit(game, player);
    }
}

void level_update(game_t *const game, const float delta_seconds)
{
    level_state_t *const level = &game->level;
    entity_t *const player = entity_from_handle(game, level->player);
    const bool alive = player != NULL && player->player_state == PLAYER_STATE_ALIVE;

    if (alive && !level->cleared)
    {
        level->attempt_time += delta_seconds;
    }
    if (level->hint_timer > 0.0f)
    {
        level->hint_timer -= delta_seconds;
    }
    if (level->gate_open)
    {
        level->gate_open_time += delta_seconds;
    }
    if (level->cleared)
    {
        level->clear_timer += delta_seconds;
    }

    update_tiles(game, delta_seconds);

    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        if (entity->kind == ENTITY_KIND_LANTERN || entity->kind == ENTITY_KIND_CHARM ||
            entity->kind == ENTITY_KIND_GATE)
        {
            entity->anim_time += delta_seconds;
            entity->collected_time += delta_seconds;
        }
        /* Lit lanterns breathe a few embers. */
        if (entity->kind == ENTITY_KIND_LANTERN && entity_has_flag(entity, ENTITY_FLAG_COLLECTED) &&
            pl_random_chance(delta_seconds * EMBER_RATE))
        {
            particles_ember(game, (Vector2)
            {
                entity->x, entity->y - 6.0f
            }
            );
        }
    }

    if (alive && !level->cleared)
    {
        check_objectives(game, player);
    }
}
