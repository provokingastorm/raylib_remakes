/*
 * world.c
 * ----------------------------------------------------------------------------
 * The simulation.  Each frame:
 *   1. input moves the player and posts stimuli (click = HURT, space = NOISE)
 *   2. perception sets every agent's behavior tags (IDLE / ALERT / COMBAT)
 *   3. each agent's brain ticks the shared behavior tree, whose actions set
 *      the agent's velocity and facing through the agent_* steering helpers
 *   4. movement, separation and grenades are integrated
 * ----------------------------------------------------------------------------
 */

#include "world.h"

#include <math.h>
#include <string.h>

#include "ai_plugin.h"
#include "petelib_random.h"
#include "raymath.h"

/* ========================================================================== */
/* Entities                                                                   */
/* ========================================================================== */

entity_t *game_get_entity(game_t *game, entity_handle_t handle)
{
    if (handle.index < 0 || handle.index >= MAX_ENTITIES)
    {
        return NULL;
    }
    entity_t *entity = &game->entities[handle.index];
    return (entity->is_alive && entity->generation == handle.generation) ? entity : NULL;
}

entity_handle_t game_handle_of(const game_t *game, const entity_t *entity)
{
    const entity_handle_t handle = {(int)(entity - game->entities), entity->generation};
    return handle;
}

entity_t *game_get_player(game_t *game)
{
    return game_get_entity(game, game->player);
}

bool entity_is_agent(const entity_t *entity)
{
    return entity->is_alive && (entity->kind == ENTITY_GRUNT || entity->kind == ENTITY_ELITE ||
                                entity->kind == ENTITY_COWARD);
}

static entity_t *allocate_entity(game_t *game, entity_kind_t kind)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *entity = &game->entities[index];
        if (entity->is_alive)
        {
            continue;
        }
        const unsigned int generation = entity->generation + 1u;
        memset(entity, 0, sizeof(*entity));
        entity->generation = generation;
        entity->kind = kind;
        entity->is_alive = true;
        entity->game = game;
        return entity;
    }
    return NULL;
}

static const ai_api_t *ai_api(game_t *game)
{
    return (const ai_api_t *)pl_plugin_get_api(&game->plugins, AI_PLUGIN_NAME, AI_PLUGIN_VERSION);
}

/* ========================================================================== */
/* Spawning                                                                   */
/* ========================================================================== */

static Vector2 random_arena_point(float margin)
{
    return (Vector2){pl_random_float_range(margin, ARENA_WIDTH - margin),
                     pl_random_float_range(margin, SCREEN_HEIGHT - margin)};
}

/* Somewhere not right on top of the player. */
static Vector2 random_spawn_point(game_t *game)
{
    const Vector2 player = world_player_position(game);
    Vector2 point = random_arena_point(40.0f);
    for (int attempt = 0; attempt < 16 && Vector2Distance(point, player) < SIGHT_RADIUS; ++attempt)
    {
        point = random_arena_point(40.0f);
    }
    return point;
}

entity_t *world_spawn_agent(game_t *game, entity_kind_t kind, Vector2 position)
{
    entity_t *agent = allocate_entity(game, kind);
    if (agent == NULL)
    {
        return NULL;
    }
    agent->position = world_clamp_to_arena(position, AGENT_RADIUS);
    agent->radius = AGENT_RADIUS;
    agent->health = AGENT_MAX_HEALTH;
    agent->facing_degrees = pl_random_float_range(0.0f, 360.0f);
    agent->spin_direction = 1.0f;
    switch (kind)
    {
    case ENTITY_ELITE:
        agent->speed = ELITE_SPEED;
        break;
    case ENTITY_COWARD:
        agent->speed = COWARD_SPEED;
        break;
    default:
        agent->speed = GRUNT_SPEED;
        break;
    }
    ai_api(game)->init_brain(game->ai, agent);
    return agent;
}

void world_reset(game_t *game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        game->entities[index].is_alive = false;
    }
    game->player_hits = 0;
    game->player_hit_flash = 0.0f;
    game->noise_ring_timer = 0.0f;

    entity_t *player = allocate_entity(game, ENTITY_PLAYER);
    player->position = (Vector2){ARENA_WIDTH * 0.5f, SCREEN_HEIGHT * 0.5f};
    player->radius = PLAYER_RADIUS;
    player->speed = PLAYER_SPEED;
    game->player = game_handle_of(game, player);

    const entity_kind_t kinds[] = {ENTITY_GRUNT, ENTITY_ELITE, ENTITY_COWARD};
    entity_t *first = NULL;
    for (int round = 0; round < START_AGENTS_PER_KIND; ++round)
    {
        for (int kind = 0; kind < 3; ++kind)
        {
            entity_t *agent = world_spawn_agent(game, kinds[kind], random_spawn_point(game));
            if (first == NULL)
            {
                first = agent;
            }
        }
    }
    game->selected = game_handle_of(game, first);
}

void world_spawn_grenade(game_t *game, Vector2 from, Vector2 to)
{
    entity_t *grenade = allocate_entity(game, ENTITY_GRENADE);
    if (grenade == NULL)
    {
        return;
    }
    grenade->position = from;
    grenade->throw_from = from;
    grenade->throw_to = world_clamp_to_arena(to, 0.0f);
    grenade->radius = 6.0f;
}

void world_hit_player(game_t *game)
{
    game->player_hits += 1;
    game->player_hit_flash = PLAYER_HIT_FLASH_SECONDS;
}

/* ========================================================================== */
/* Steering                                                                   */
/* ========================================================================== */

Vector2 world_player_position(game_t *game)
{
    const entity_t *player = game_get_player(game);
    return player != NULL ? player->position : (Vector2){0.0f, 0.0f};
}

Vector2 world_clamp_to_arena(Vector2 point, float radius)
{
    return (Vector2){Clamp(point.x, radius, ARENA_WIDTH - radius),
                     Clamp(point.y, radius, SCREEN_HEIGHT - radius)};
}

bool agent_move_to(entity_t *agent, Vector2 target, float speed_scale)
{
    const Vector2 delta = Vector2Subtract(target, agent->position);
    const float distance = Vector2Length(delta);
    if (distance <= AGENT_ARRIVE_DISTANCE)
    {
        agent->velocity = (Vector2){0.0f, 0.0f};
        return true;
    }
    agent->velocity = Vector2Scale(delta, agent->speed * speed_scale / distance);
    agent->facing_degrees = atan2f(delta.y, delta.x) * RAD2DEG;
    return false;
}

void agent_stop(entity_t *agent)
{
    agent->velocity = (Vector2){0.0f, 0.0f};
}

void agent_face(entity_t *agent, Vector2 point)
{
    const Vector2 delta = Vector2Subtract(point, agent->position);
    if (Vector2LengthSqr(delta) > 1.0f)
    {
        agent->facing_degrees = atan2f(delta.y, delta.x) * RAD2DEG;
    }
}

/* ========================================================================== */
/* Input                                                                      */
/* ========================================================================== */

static entity_t *agent_under_point(game_t *game, Vector2 point)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *entity = &game->entities[index];
        if (entity_is_agent(entity) &&
            Vector2Distance(entity->position, point) <= entity->radius + 6.0f)
        {
            return entity;
        }
    }
    return NULL;
}

static void select_next_agent(game_t *game)
{
    const int start = game->selected.index;
    for (int step = 1; step <= MAX_ENTITIES; ++step)
    {
        entity_t *entity = &game->entities[(start + step + MAX_ENTITIES) % MAX_ENTITIES];
        if (entity_is_agent(entity))
        {
            game->selected = game_handle_of(game, entity);
            return;
        }
    }
}

/* A click hurts an agent; enough clicks pop it and it respawns elsewhere. */
static void hurt_agent(game_t *game, entity_t *agent)
{
    agent->health -= AGENT_CLICK_DAMAGE;
    agent->hurt_flash = 0.2f;
    pl_behavior_actor_post_stimulus(&agent->brain, STIMULUS_HURT, HURT_STIMULUS_SECONDS);
    if (agent->health > 0.0f)
    {
        return;
    }
    const bool was_selected = game->selected.index == game_handle_of(game, agent).index;
    const entity_kind_t kind = agent->kind;
    pl_behavior_actor_stop(&agent->brain);
    agent->is_alive = false;
    entity_t *respawned = world_spawn_agent(game, kind, random_spawn_point(game));
    if (was_selected && respawned != NULL)
    {
        game->selected = game_handle_of(game, respawned);
    }
}

static void whistle(game_t *game)
{
    const Vector2 origin = world_player_position(game);
    game->noise_ring_position = origin;
    game->noise_ring_timer = 0.6f;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *agent = &game->entities[index];
        if (entity_is_agent(agent) && Vector2Distance(agent->position, origin) <= NOISE_RADIUS)
        {
            agent->noise_position = origin;
            /* Long enough to walk over and look around. */
            pl_behavior_actor_post_stimulus(&agent->brain, STIMULUS_NOISE, 6.0f);
        }
    }
}

void world_handle_input(game_t *game, float delta_seconds)
{
    entity_t *player = game_get_player(game);
    const Vector2 mouse = GetMousePosition();
    const bool is_mouse_in_arena = mouse.x < ARENA_WIDTH;

    if (IsKeyPressed(KEY_R))
    {
        world_reset(game);
        return;
    }
    if (IsKeyPressed(KEY_P))
    {
        game->is_paused = !game->is_paused;
    }
    if (IsKeyPressed(KEY_F1))
    {
        game->show_paths = !game->show_paths;
    }
    if (IsKeyPressed(KEY_TAB))
    {
        select_next_agent(game);
    }
    if (is_mouse_in_arena && IsKeyPressed(KEY_ONE))
    {
        world_spawn_agent(game, ENTITY_GRUNT, mouse);
    }
    if (is_mouse_in_arena && IsKeyPressed(KEY_TWO))
    {
        world_spawn_agent(game, ENTITY_ELITE, mouse);
    }
    if (is_mouse_in_arena && IsKeyPressed(KEY_THREE))
    {
        world_spawn_agent(game, ENTITY_COWARD, mouse);
    }
    if (is_mouse_in_arena && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))
    {
        entity_t *agent = agent_under_point(game, mouse);
        if (agent != NULL)
        {
            game->selected = game_handle_of(game, agent);
        }
    }
    if (game->is_paused || player == NULL)
    {
        return;
    }
    if (is_mouse_in_arena && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        entity_t *agent = agent_under_point(game, mouse);
        if (agent != NULL)
        {
            game->selected = game_handle_of(game, agent);
            hurt_agent(game, agent);
        }
    }
    if (IsKeyPressed(KEY_SPACE))
    {
        whistle(game);
    }

    Vector2 move = {0.0f, 0.0f};
    move.x += (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) ? 1.0f : 0.0f;
    move.x -= (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) ? 1.0f : 0.0f;
    move.y += (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) ? 1.0f : 0.0f;
    move.y -= (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) ? 1.0f : 0.0f;
    if (Vector2LengthSqr(move) > 0.0f)
    {
        move = Vector2Scale(Vector2Normalize(move), player->speed * delta_seconds);
        player->position = world_clamp_to_arena(Vector2Add(player->position, move), player->radius);
    }
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

/* Sees the player -> COMBAT; lost them recently -> ALERT; otherwise IDLE. */
static void update_perception(game_t *game, entity_t *agent, float delta_seconds)
{
    const Vector2 player = world_player_position(game);
    unsigned int tags = TAG_IDLE;
    if (Vector2Distance(agent->position, player) <= SIGHT_RADIUS)
    {
        agent->last_seen_player = player;
        agent->seconds_since_seen = 0.0f;
        agent->has_seen_player = true;
        tags = TAG_COMBAT;
    }
    else
    {
        agent->seconds_since_seen += delta_seconds;
        if (agent->has_seen_player && agent->seconds_since_seen < ALERT_MEMORY_SECONDS)
        {
            tags = TAG_ALERT;
        }
        else
        {
            agent->has_seen_player = false;
        }
    }
    pl_behavior_actor_set_tags(&agent->brain, tags);
}

/* Agents push apart so they don't stack into one shape. */
static void separate_agents(game_t *game)
{
    for (int a = 0; a < MAX_ENTITIES; ++a)
    {
        entity_t *first = &game->entities[a];
        if (!entity_is_agent(first))
        {
            continue;
        }
        for (int b = a + 1; b < MAX_ENTITIES; ++b)
        {
            entity_t *second = &game->entities[b];
            if (!entity_is_agent(second))
            {
                continue;
            }
            const Vector2 delta = Vector2Subtract(second->position, first->position);
            const float distance = Vector2Length(delta);
            if (distance >= AGENT_SEPARATION || distance < 0.001f)
            {
                continue;
            }
            const Vector2 push = Vector2Scale(delta, 0.5f * (AGENT_SEPARATION - distance) / distance);
            first->position = Vector2Subtract(first->position, push);
            second->position = Vector2Add(second->position, push);
        }
    }
}

static void update_grenade(game_t *game, entity_t *grenade, float delta_seconds)
{
    if (!grenade->has_exploded)
    {
        grenade->flight_timer += delta_seconds;
        const float t = Clamp(grenade->flight_timer / GRENADE_FLIGHT_SECONDS, 0.0f, 1.0f);
        grenade->position = Vector2Lerp(grenade->throw_from, grenade->throw_to, t);
        if (t >= 1.0f)
        {
            grenade->has_exploded = true;
            if (Vector2Distance(grenade->position, world_player_position(game)) <=
                GRENADE_BLAST_RADIUS + PLAYER_RADIUS)
            {
                world_hit_player(game);
            }
        }
        return;
    }
    grenade->blast_timer += delta_seconds;
    if (grenade->blast_timer >= GRENADE_BLAST_SECONDS)
    {
        grenade->is_alive = false;
    }
}

void world_update(game_t *game, float delta_seconds)
{
    game->time_seconds += delta_seconds;
    game->noise_ring_timer = fmaxf(0.0f, game->noise_ring_timer - delta_seconds);
    game->player_hit_flash = fmaxf(0.0f, game->player_hit_flash - delta_seconds);

    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *entity = &game->entities[index];
        if (!entity->is_alive)
        {
            continue;
        }
        if (entity->kind == ENTITY_GRENADE)
        {
            update_grenade(game, entity, delta_seconds);
            continue;
        }
        if (!entity_is_agent(entity))
        {
            continue;
        }
        entity->health = fminf(AGENT_MAX_HEALTH,
                               entity->health + AGENT_REGEN_PER_SECOND * delta_seconds);
        entity->hurt_flash = fmaxf(0.0f, entity->hurt_flash - delta_seconds);

        update_perception(game, entity, delta_seconds);
        agent_stop(entity); /* actions set the velocity every tick they run */
        pl_behavior_actor_tick(&entity->brain, delta_seconds);

        entity->position = Vector2Add(entity->position,
                                      Vector2Scale(entity->velocity, delta_seconds));
    }

    separate_agents(game);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *entity = &game->entities[index];
        if (entity_is_agent(entity))
        {
            entity->position = world_clamp_to_arena(entity->position, entity->radius);
        }
    }
}
