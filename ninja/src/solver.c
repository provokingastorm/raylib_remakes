/*
 * solver.c
 * ----------------------------------------------------------------------------
 * Weighted A* over macro actions (see solver.h).
 *
 * One joint search
 *   A search state is (movement snapshot, set of lanterns lit).  The goal is
 *   any state that steps into the gate with every lantern lit.  Searching
 *   the joint space (instead of one lantern at a time) means a lantern lit
 *   from a doomed position never strands the solver: the other branches
 *   are still in the open list.
 *
 * Heuristic
 *   Straight line distance is useless on stacked floors (the lantern is
 *   "right above you" through a slab), so each goal gets a distance field:
 *   Dijkstra over the tile grid through non solid tiles (spikes cost
 *   extra).  The estimate is that distance for the nearest unlit lantern
 *   (or the gate when all are lit), converted to macro actions, plus a
 *   flat charge per lantern still unlit so the search prefers progress.
 *
 * Memory
 *   Nodes are compact snapshots (~60 bytes) in one big array; the visited
 *   set is an open addressed table of 64 bit packed keys.  Both are
 *   allocated per solve and freed afterwards, so the game never pays for
 *   them unless a developer runs --verify or --capture.
 * ----------------------------------------------------------------------------
 */

#include "solver.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "level.h"
#include "player.h"

#define MAX_NODES          (2 * 1024 * 1024)
#define HASH_BITS          23
#define HASH_SIZE          (1u << HASH_BITS)
#define MAX_LANTERNS       8
#define FIELD_UNREACHABLE  0xffffu
#define FIELD_STEP         10u      /* orthogonal tile step                  */
#define FIELD_DIAGONAL     14u
#define FIELD_SPIKE_FACTOR 4u
#define HEURISTIC_SPEED    360.0f   /* px/s assumed along the field          */
#define HEURISTIC_WEIGHT   4.0f
#define LANTERN_CHARGE     40.0f    /* macros per unlit lantern              */
#define ACTION_DOWN_JUMP   12
#define ACTION_TOTAL       13

/* The movement fields that decide the future (see entity.h).  Floats are
 * kept exact so a bot replaying the route moves identically. */
typedef struct snapshot_s
{
    float       x, y, vx, vy;
    float       coyote_timer;
    float       jump_buffer_timer;
    float       hook_buffer_timer;
    float       wall_lock_timer;
    float       wall_grace_timer;
    float       drop_timer;
    float       rope_length;
    signed char wall_side;
    signed char wall_lock_side;
    signed char wall_grace_side;
    signed char hook_anchor;
    signed char facing;
    unsigned char bits;             /* SNAP_* flags                          */
} snapshot_t;

#define SNAP_ON_GROUND       (1u << 0)
#define SNAP_ON_ONE_WAY      (1u << 1)
#define SNAP_JUMP_RISING     (1u << 2)
#define SNAP_JUMP_HELD       (1u << 3)
#define SNAP_HOOK_HELD       (1u << 4)

typedef struct node_s
{
    snapshot_t     state;
    int            parent;
    unsigned short depth;
    unsigned char  action;
    unsigned char  lit;             /* bit per lantern                       */
} node_t;

typedef struct heap_item_s
{
    float f;
    int   node;
} heap_item_t;

typedef unsigned short field_t[GRID_HEIGHT][GRID_WIDTH];

typedef struct search_s
{
    const level_state_t *level;
    node_t              *nodes;
    int                  node_count;
    heap_item_t         *heap;
    int                  heap_count;
    uint64_t            *keys;
    entity_t             scratch;
    int                  lantern_count;
    Vector2              lanterns[MAX_LANTERNS];
    float                lantern_radius[MAX_LANTERNS];
    unsigned char        all_lit;
    field_t              fields[MAX_LANTERNS + 1];  /* last one: the gate    */
    unsigned char        actions[ACTION_TOTAL];
    int                  action_count;
    long long            generated;
    int                  best_lit_count;
    unsigned char        best_lit;
    float                best_h;
    snapshot_t           best_state;
} search_t;

/* ========================================================================== */
/* Actions                                                                    */
/* ========================================================================== */

/* Actions 0..11: stick (-1, 0, +1) x jump held x rope held.
 * Action 12: down + jump (drop through a beam). */
static void decode_action(const unsigned char action, move_input_t *const input)
{
    memset(input, 0, sizeof(*input));
    if (action == ACTION_DOWN_JUMP)
    {
        input->move_y = 1.0f;
        input->jump_held = true;
        return;
    }
    input->move_x = (float)((int)(action % 3u) - 1);
    input->jump_held = ((action / 3u) % 2u) != 0u;
    input->hook_held = ((action / 6u) % 2u) != 0u;
}

bool solver_bot_input(game_t *const game, move_input_t *const input)
{
    solver_bot_t *const bot = &game->bot;
    if (!bot->active)
    {
        return false;
    }
    const int action_index = bot->frame / SOLVER_FRAMES_PER_ACTION;
    bot->frame += 1;
    if (action_index < bot->action_count)
    {
        decode_action(bot->actions[action_index], input);
    }
    else
    {
        memset(input, 0, sizeof(*input));
    }
    return true;
}

/* ========================================================================== */
/* Snapshots                                                                  */
/* ========================================================================== */

static void pack(const entity_t *const body, snapshot_t *const state)
{
    state->x = body->x;
    state->y = body->y;
    state->vx = body->vx;
    state->vy = body->vy;
    state->coyote_timer = body->coyote_timer;
    state->jump_buffer_timer = body->jump_buffer_timer;
    state->hook_buffer_timer = body->hook_buffer_timer;
    state->wall_lock_timer = body->wall_lock_timer;
    state->wall_grace_timer = body->wall_grace_timer;
    state->drop_timer = body->drop_timer;
    state->rope_length = body->rope_length;
    state->wall_side = (signed char)body->wall_side;
    state->wall_lock_side = (signed char)body->wall_lock_side;
    state->wall_grace_side = (signed char)body->wall_grace_side;
    state->hook_anchor = (signed char)body->hook_anchor;
    state->facing = (signed char)body->facing;
    state->bits = (unsigned char)((body->on_ground ? SNAP_ON_GROUND : 0u) |
                                  (body->on_one_way ? SNAP_ON_ONE_WAY : 0u) |
                                  (body->jump_rising ? SNAP_JUMP_RISING : 0u) |
                                  (body->jump_held_last ? SNAP_JUMP_HELD : 0u) |
                                  (body->hook_held_last ? SNAP_HOOK_HELD : 0u));
}

static void unpack(const snapshot_t *const state, entity_t *const body)
{
    body->x = state->x;
    body->y = state->y;
    body->vx = state->vx;
    body->vy = state->vy;
    body->coyote_timer = state->coyote_timer;
    body->jump_buffer_timer = state->jump_buffer_timer;
    body->hook_buffer_timer = state->hook_buffer_timer;
    body->wall_lock_timer = state->wall_lock_timer;
    body->wall_grace_timer = state->wall_grace_timer;
    body->drop_timer = state->drop_timer;
    body->rope_length = state->rope_length;
    body->wall_side = state->wall_side;
    body->wall_lock_side = state->wall_lock_side;
    body->wall_grace_side = state->wall_grace_side;
    body->hook_anchor = state->hook_anchor;
    body->facing = state->facing;
    body->on_ground = (state->bits & SNAP_ON_GROUND) != 0u;
    body->on_one_way = (state->bits & SNAP_ON_ONE_WAY) != 0u;
    body->jump_rising = (state->bits & SNAP_JUMP_RISING) != 0u;
    body->jump_held_last = (state->bits & SNAP_JUMP_HELD) != 0u;
    body->hook_held_last = (state->bits & SNAP_HOOK_HELD) != 0u;
}

static uint64_t clamp_bits(const int value, const int low, const int high)
{
    return (uint64_t)(value < low ? low : (value > high ? high : value));
}

/* Quantized identity of a search state for duplicate detection. */
static uint64_t state_key(const snapshot_t *const state, const unsigned char lit)
{
    const uint64_t qx = clamp_bits((int)(state->x / 4.0f), 0, 511);
    const uint64_t qy = clamp_bits((int)(state->y / 4.0f), 0, 255);
    const uint64_t qvx = clamp_bits((int)lroundf(state->vx / 40.0f) + 32, 0, 63);
    const uint64_t qvy = clamp_bits((int)lroundf(state->vy / 40.0f) + 32, 0, 63);
    uint64_t flags = (uint64_t)(state->bits & 0x1fu);
    flags |= clamp_bits(state->wall_side + 1, 0, 2) << 5;
    flags |= clamp_bits(state->hook_anchor + 1, 0, 63) << 7;
    flags |= (uint64_t)(state->coyote_timer > 0.0f) << 13;
    flags |= (uint64_t)(state->wall_lock_timer > 0.0f) << 14;
    flags |= (uint64_t)(state->drop_timer > 0.0f) << 15;
    flags |= (uint64_t)(state->jump_buffer_timer > 0.0f) << 16;
    flags |= (uint64_t)(state->wall_grace_timer > 0.0f) << 17;
    flags |= (uint64_t)(state->hook_buffer_timer > 0.0f) << 18;
    const uint64_t rope = state->hook_anchor >= 0
                              ? clamp_bits((int)(state->rope_length / 8.0f), 0, 31)
                              : 0u;
    return qx | (qy << 9) | (qvx << 17) | (qvy << 23) | (flags << 29) | (rope << 48) |
           ((uint64_t)lit << 53) | (1ull << 62); /* never zero: zero = empty slot */
}

/* Adds a key; false if it was already present. */
static bool visit(search_t *const search, const uint64_t key)
{
    const uint64_t hash = key * 0x9E3779B97F4A7C15ull;
    uint32_t index = (uint32_t)(hash >> (64 - HASH_BITS));
    while (search->keys[index] != 0u)
    {
        if (search->keys[index] == key)
        {
            return false;
        }
        index = (index + 1u) & (HASH_SIZE - 1u);
    }
    search->keys[index] = key;
    return true;
}

/* ========================================================================== */
/* Distance fields                                                            */
/* ========================================================================== */

static int tile_of(const float pixels, const int limit)
{
    const int tile = (int)floorf(pixels / (float)TILE_SIZE);
    return tile < 0 ? 0 : (tile >= limit ? limit - 1 : tile);
}

/* Distance to the first blocking tile from (x, y) stepping by dx (0 = none
 * within `limit`). */
static int wall_distance(const level_state_t *const level, const int x, const int y,
                         const int dx, const int limit)
{
    for (int step = 1; step <= limit; ++step)
    {
        if (level_tile_blocks(level, x + dx * step, y))
        {
            return step;
        }
    }
    return 0;
}

/* True for a tile something can stand on: solid or a beam, open above. */
static bool is_top_surface(const level_state_t *const level, const int x, const int y)
{
    return (level_tile_blocks(level, x, y) || level_tile_is_one_way(level, x, y)) &&
           !level_tile_blocks(level, x, y - 1);
}

/* Is there something to push off within `rows` below and `columns` to
 * either side of (x, y)?  Floors (a jump), drums (a launch), a shaft narrow
 * enough to wall jump, or a rope ring in reach all count. */
static bool tile_supported(const level_state_t *const level, const int x, const int y,
                           const int rows, const int columns)
{
    for (int below = 1; below <= rows; ++below)
    {
        for (int dx = -columns; dx <= columns; ++dx)
        {
            if (is_top_surface(level, x + dx, y + below))
            {
                return true;
            }
        }
    }
    for (int below = 1; below <= 9; ++below)
    {
        for (int dx = -1; dx <= 1; ++dx)
        {
            if (level_tile(level, x + dx, y + below) == TILE_DRUM)
            {
                return true;
            }
        }
    }
    const int left = wall_distance(level, x, y, -1, 6);
    const int right = wall_distance(level, x, y, 1, 6);
    if (left > 0 && right > 0 && left + right - 1 <= 5)
    {
        return true;
    }
    const Vector2 center = { (float)(x * TILE_SIZE) + (float)TILE_SIZE * 0.5f,
                             (float)(y * TILE_SIZE) + (float)TILE_SIZE * 0.5f };
    for (int anchor = 0; anchor < level->anchor_count; ++anchor)
    {
        const float dx = level->anchors[anchor].x - center.x;
        const float dy = level->anchors[anchor].y - center.y;
        if (dx * dx + dy * dy <= HOOK_RANGE * HOOK_RANGE)
        {
            return true;
        }
    }
    return false;
}

/* Reverse Dijkstra from the goal's tile: field[y][x] is the cost of getting
 * from (x, y) to the goal.  Falling is always allowed; rising needs support
 * close below (a jump), and drifting sideways needs support within a jump's
 * width, which stops the field from "walking" across open air. */
static void build_field(const level_state_t *const level, const Vector2 goal,
                        field_t field)
{
    static bool done[GRID_HEIGHT][GRID_WIDTH];
    static bool rise[GRID_HEIGHT][GRID_WIDTH];
    static bool drift[GRID_HEIGHT][GRID_WIDTH];
    memset(done, 0, sizeof(done));
    for (int y = 0; y < GRID_HEIGHT; ++y)
    {
        for (int x = 0; x < GRID_WIDTH; ++x)
        {
            rise[y][x] = tile_supported(level, x, y, 4, 2);
            drift[y][x] = tile_supported(level, x, y, 5, 4);
        }
    }
    for (int y = 0; y < GRID_HEIGHT; ++y)
    {
        for (int x = 0; x < GRID_WIDTH; ++x)
        {
            field[y][x] = (unsigned short)FIELD_UNREACHABLE;
        }
    }
    field[tile_of(goal.y, GRID_HEIGHT)][tile_of(goal.x, GRID_WIDTH)] = 0;

    for (;;)
    {
        int best_x = -1;
        int best_y = -1;
        unsigned int best = FIELD_UNREACHABLE;
        for (int y = 0; y < GRID_HEIGHT; ++y)
        {
            for (int x = 0; x < GRID_WIDTH; ++x)
            {
                if (!done[y][x] && field[y][x] < best)
                {
                    best = field[y][x];
                    best_x = x;
                    best_y = y;
                }
            }
        }
        if (best_x < 0)
        {
            return;
        }
        done[best_y][best_x] = true;
        /* (x, y) is a tile that steps into (best_x, best_y). */
        for (int dy = -1; dy <= 1; ++dy)
        {
            for (int dx = -1; dx <= 1; ++dx)
            {
                const int x = best_x + dx;
                const int y = best_y + dy;
                if ((dx == 0 && dy == 0) || level_tile_blocks(level, x, y))
                {
                    continue;
                }
                if (dy > 0 && !rise[y][x])
                {
                    continue; /* stepping up from (x, y) needs a way to rise */
                }
                if (dy == 0 && !drift[y][x])
                {
                    continue; /* level moves through air need a nearby push */
                }
                const bool diagonal = dx != 0 && dy != 0;
                if (diagonal && (level_tile_blocks(level, best_x + dx, best_y) ||
                                 level_tile_blocks(level, best_x, best_y + dy)))
                {
                    continue; /* no squeezing between two corners */
                }
                unsigned int cost = diagonal ? FIELD_DIAGONAL : FIELD_STEP;
                if (level_tile(level, x, y) == TILE_SPIKES)
                {
                    cost *= FIELD_SPIKE_FACTOR;
                }
                const unsigned int candidate = best + cost;
                if (candidate < field[y][x])
                {
                    field[y][x] = (unsigned short)candidate;
                }
            }
        }
    }
}

static int count_bits(unsigned int value)
{
    int count = 0;
    while (value != 0u)
    {
        count += (int)(value & 1u);
        value >>= 1u;
    }
    return count;
}

static float heuristic(const search_t *const search, const snapshot_t *const state,
                       const unsigned char lit)
{
    const int x = tile_of(state->x, GRID_WIDTH);
    const int y = tile_of(state->y, GRID_HEIGHT);
    unsigned int distance = FIELD_UNREACHABLE;
    int unlit = 0;
    if (lit == search->all_lit)
    {
        distance = search->fields[MAX_LANTERNS][y][x];
    }
    else
    {
        for (int lantern = 0; lantern < search->lantern_count; ++lantern)
        {
            if ((lit & (1u << lantern)) != 0u)
            {
                continue;
            }
            ++unlit;
            if (search->fields[lantern][y][x] < distance)
            {
                distance = search->fields[lantern][y][x];
            }
        }
    }
    if (distance == FIELD_UNREACHABLE)
    {
        return 1.0e6f;
    }
    const float macro_pixels = HEURISTIC_SPEED * (float)SOLVER_FRAMES_PER_ACTION * FIXED_TIMESTEP;
    const float pixels = (float)distance / (float)FIELD_STEP * (float)TILE_SIZE;
    return pixels / macro_pixels + (float)unlit * LANTERN_CHARGE;
}

/* ========================================================================== */
/* Heap                                                                       */
/* ========================================================================== */

static void heap_push(search_t *const search, const float f, const int node)
{
    int index = search->heap_count++;
    search->heap[index].f = f;
    search->heap[index].node = node;
    while (index > 0)
    {
        const int parent = (index - 1) / 2;
        if (search->heap[parent].f <= search->heap[index].f)
        {
            break;
        }
        const heap_item_t swap = search->heap[parent];
        search->heap[parent] = search->heap[index];
        search->heap[index] = swap;
        index = parent;
    }
}

static int heap_pop(search_t *const search)
{
    const int top = search->heap[0].node;
    search->heap[0] = search->heap[--search->heap_count];
    int index = 0;
    for (;;)
    {
        const int left = index * 2 + 1;
        const int right = left + 1;
        int smallest = index;
        if (left < search->heap_count && search->heap[left].f < search->heap[smallest].f)
        {
            smallest = left;
        }
        if (right < search->heap_count && search->heap[right].f < search->heap[smallest].f)
        {
            smallest = right;
        }
        if (smallest == index)
        {
            break;
        }
        const heap_item_t swap = search->heap[smallest];
        search->heap[smallest] = search->heap[index];
        search->heap[index] = swap;
        index = smallest;
    }
    return top;
}

/* ========================================================================== */
/* Search                                                                     */
/* ========================================================================== */

/* Runs one macro action on the scratch body.  Returns false on death;
 * updates `lit` and sets `reached_gate` (only counts with every lantern
 * already lit). */
static bool simulate(search_t *const search, const unsigned char action,
                     unsigned char *const lit, bool *const reached_gate)
{
    entity_t *const body = &search->scratch;
    move_input_t input;
    decode_action(action, &input);
    *reached_gate = false;
    for (int frame = 0; frame < SOLVER_FRAMES_PER_ACTION; ++frame)
    {
        input.jump_pressed = input.jump_held && !body->jump_held_last;
        input.hook_pressed = input.hook_held && !body->hook_held_last;
        move_events_t events;
        movement_step(search->level, body, &input, FIXED_TIMESTEP, &events);
        body->jump_held_last = input.jump_held;
        body->hook_held_last = input.hook_held;
        if (events.touched_spikes)
        {
            return false;
        }
        const Rectangle rect = entity_rect(body);
        for (int lantern = 0; lantern < search->lantern_count; ++lantern)
        {
            if (level_rect_touches_circle(rect, search->lanterns[lantern],
                                          search->lantern_radius[lantern]))
            {
                *lit = (unsigned char)(*lit | (1u << lantern));
            }
        }
        if (*lit == search->all_lit && level_body_in_gate(search->level, rect))
        {
            *reached_gate = true;
            return true;
        }
    }
    return true;
}

static void note_progress(search_t *const search, const snapshot_t *const state,
                          const unsigned char lit, const float h)
{
    const int lit_count = count_bits(lit);
    if (lit_count > search->best_lit_count ||
        (lit_count == search->best_lit_count && h < search->best_h))
    {
        search->best_lit_count = lit_count;
        search->best_lit = lit;
        search->best_h = h;
        search->best_state = *state;
    }
}

/* Returns the node that reached the gate, -1 when the reachable space ran
 * out, -2 when the node budget ran out. */
static int search_route(search_t *const search, const snapshot_t *const start)
{
    search->node_count = 0;
    search->heap_count = 0;
    memset(search->keys, 0, sizeof(uint64_t) * HASH_SIZE);
    search->best_lit_count = -1;
    search->best_h = 1.0e9f;

    node_t *const root = &search->nodes[search->node_count++];
    root->state = *start;
    root->parent = -1;
    root->depth = 0;
    root->action = 0;
    root->lit = 0;
    visit(search, state_key(start, 0));
    heap_push(search, heuristic(search, start, 0), 0);

    while (search->heap_count > 0)
    {
        const int current = heap_pop(search);
        const unsigned char parent_lit = search->nodes[current].lit;
        for (int choice = 0; choice < search->action_count; ++choice)
        {
            const unsigned char action = search->actions[choice];
            unpack(&search->nodes[current].state, &search->scratch);
            unsigned char lit = parent_lit;
            bool gate = false;
            if (!simulate(search, action, &lit, &gate))
            {
                continue;
            }
            snapshot_t child_state;
            pack(&search->scratch, &child_state);
            if (!gate && !visit(search, state_key(&child_state, lit)))
            {
                continue;
            }
            if (search->node_count >= MAX_NODES)
            {
                return -2;
            }
            const int index = search->node_count++;
            node_t *const child = &search->nodes[index];
            child->state = child_state;
            child->parent = current;
            child->depth = (unsigned short)(search->nodes[current].depth + 1);
            child->action = action;
            child->lit = lit;
            search->generated += 1;
            if (gate)
            {
                return index;
            }
            const float h = heuristic(search, &child_state, lit);
            note_progress(search, &child_state, lit, h);
            heap_push(search, (float)child->depth + HEURISTIC_WEIGHT * h, index);
        }
    }
    return -1;
}

bool solver_solve_stage(game_t *const game, solver_bot_t *const bot,
                        solver_result_t *const result, const bool include_charms)
{
    memset(result, 0, sizeof(*result));
    memset(bot, 0, sizeof(*bot));

    const entity_t *const player = player_get(game);
    if (player == NULL || !game->level.has_gate)
    {
        snprintf(result->failure, sizeof(result->failure), "no player or no gate");
        return false;
    }

    static search_t search; /* large; lives outside the stack */
    memset(&search, 0, sizeof(search));
    search.level = &game->level;
    search.scratch = *player;

    /* Charms join the goals as if they were lanterns when asked to. */
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        const bool wanted = entity->kind == ENTITY_KIND_LANTERN ||
                            (include_charms && entity->kind == ENTITY_KIND_CHARM);
        if (!entity_is_live(entity) || !wanted)
        {
            continue;
        }
        if (search.lantern_count >= MAX_LANTERNS)
        {
            snprintf(result->failure, sizeof(result->failure), "more than %d lanterns",
                     MAX_LANTERNS);
            return false;
        }
        search.lanterns[search.lantern_count] = (Vector2){ entity->x, entity->y };
        search.lantern_radius[search.lantern_count] = entity->radius;
        build_field(search.level, search.lanterns[search.lantern_count],
                    search.fields[search.lantern_count]);
        search.lantern_count += 1;
    }
    search.all_lit = (unsigned char)((1u << search.lantern_count) - 1u);
    const Rectangle gate = game->level.gate_rect;
    build_field(search.level, (Vector2){ gate.x + gate.width * 0.5f, gate.y + gate.height * 0.5f },
                search.fields[MAX_LANTERNS]);

    /* Rope actions only matter when the stage has rings. */
    for (unsigned char action = 0; action < ACTION_TOTAL; ++action)
    {
        const bool uses_rope = action < ACTION_DOWN_JUMP && ((action / 6u) % 2u) != 0u;
        if (!uses_rope || game->level.anchor_count > 0)
        {
            search.actions[search.action_count++] = action;
        }
    }

    search.nodes = (node_t *)malloc(sizeof(node_t) * (size_t)MAX_NODES);
    /* Every heap entry is a node, so the heap never outgrows the nodes. */
    search.heap = (heap_item_t *)malloc(sizeof(heap_item_t) * (size_t)MAX_NODES);
    search.keys = (uint64_t *)malloc(sizeof(uint64_t) * (size_t)HASH_SIZE);
    bool ok = search.nodes != NULL && search.heap != NULL && search.keys != NULL;
    if (!ok)
    {
        snprintf(result->failure, sizeof(result->failure), "out of memory");
    }

    snapshot_t start;
    pack(player, &start);
    result->segment_total = search.lantern_count + 1;
    if (ok)
    {
        const int goal_node = search_route(&search, &start);
        if (goal_node < 0)
        {
            ok = false;
            result->segments_done = search.best_lit_count > 0 ? search.best_lit_count : 0;
            char unlit[48] = "";
            for (int lantern = 0; lantern < search.lantern_count; ++lantern)
            {
                if ((search.best_lit & (1u << lantern)) == 0u)
                {
                    char item[16];
                    snprintf(item, sizeof(item), " (%d,%d)",
                             tile_of(search.lanterns[lantern].x, GRID_WIDTH),
                             tile_of(search.lanterns[lantern].y, GRID_HEIGHT));
                    strncat(unlit, item, sizeof(unlit) - strlen(unlit) - 1);
                }
            }
            snprintf(result->failure, sizeof(result->failure),
                     "%s; best %d/%d lit, unlit:%s; closest at tile (%d,%d)",
                     goal_node == -2 ? "budget exhausted" : "no route",
                     result->segments_done, search.lantern_count,
                     unlit[0] != '\0' ? unlit : " none (gate)",
                     tile_of(search.best_state.x, GRID_WIDTH),
                     tile_of(search.best_state.y, GRID_HEIGHT));
        }
        else
        {
            const int length = search.nodes[goal_node].depth;
            if (length > SOLVER_MAX_ACTIONS)
            {
                ok = false;
                snprintf(result->failure, sizeof(result->failure), "solution too long");
            }
            else
            {
                int node = goal_node;
                for (int step = length - 1; step >= 0; --step)
                {
                    bot->actions[step] = search.nodes[node].action;
                    node = search.nodes[node].parent;
                }
                bot->action_count = length;
                result->segments_done = result->segment_total;
            }
        }
    }

    result->solved = ok;
    result->action_count = bot->action_count;
    result->nodes = search.generated;
    result->seconds = (float)(bot->action_count * SOLVER_FRAMES_PER_ACTION) * FIXED_TIMESTEP;

    free(search.nodes);
    free(search.heap);
    free(search.keys);
    search.nodes = NULL;
    search.heap = NULL;
    search.keys = NULL;
    return result->solved;
}
