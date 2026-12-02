/*
 * guard.c
 * ----------------------------------------------------------------------------
 * Night watchmen (see guard.h for the behavior tree).
 *
 * Perception runs before the tree each step and writes ai_sees_player,
 * ai_memory and ai_last_seen.  Behaviors only set velocity and facing (and
 * throw); movement_walk_body then moves the guard with tile collision.
 *
 * petelib calls behaviors with a `void *context`, which is the guard's
 * entity_t.  Throwing needs the world, so guard_update stores the game
 * pointer in `active_game` for the duration of the tick.
 * ----------------------------------------------------------------------------
 */

#include "guard.h"

#include <math.h>
#include <stddef.h>

#include "petelib_behavior.h"

#include "audio.h"
#include "game.h"
#include "hazards.h"
#include "level.h"
#include "movement.h"
#include "particles.h"
#include "player.h"

#define STIMULUS_LOST_SIGHT 0
#define SEARCH_TURN_SECONDS 0.6f
#define EYE_HEIGHT 9.0f
#define HAND_REACH 11.0f
#define KNOCKOUT_SPIN 7.0f

typedef struct guard_nodes_s
{
    int root;
    int knocked_out;
    int engage;
    int windup;
    int throw_star;
    int recover;
    int search;
    int patrol;
    int walk;
    int turn;
}
guard_nodes_t;

static pl_behavior_tree_t behavior_tree;
static guard_nodes_t nodes;
static bool behavior_ready;
static game_t *active_game; /* valid only inside guard_update */

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

static entity_t *as_guard(void *const context)
{
    return (entity_t *)context;
}

Vector2 guard_eye(const entity_t *const guard)
{
    Vector2 eye;
    eye.x = guard->x + (float)guard->facing * 4.0f;
    eye.y = guard->y - EYE_HEIGHT;
    return eye;
}

static void face_point(entity_t *const guard, const Vector2 point)
{
    if (point.x > guard->x + 2.0f)
    {
        guard->facing = 1;
    }
    else if (point.x < guard->x - 2.0f)
    {
        guard->facing = -1;
    }
}

static int tile_of(const float pixels)
{
    return (int)floorf(pixels / (float)TILE_SIZE);
}

/* True when the next stretch of floor is a wall, a drop or spikes. */
static bool path_blocked(const level_state_t *const level, const entity_t *const guard)
{
    const float ahead_x = guard->x + (float)guard->facing * (guard->half_width + 3.0f);
    const int column = tile_of(ahead_x);
    const int body_row = tile_of(guard->y);
    const int feet_row = tile_of(guard->y + guard->half_height + 2.0f);
    if (level_tile_blocks(level, column, body_row) ||
        level_tile(level, column, body_row) == TILE_SPIKES)
    {
        return true;
    }
    /* Old roof tiles count as a drop: the watch knows not to trust them. */
    if (level_tile(level, column, feet_row) == TILE_CRUMBLE)
    {
        return true;
    }
    return !level_tile_blocks(level, column, feet_row) &&
           !level_tile_is_one_way(level, column, feet_row);
}

static bool can_see(const level_state_t *const level, const entity_t *const guard,
                    const entity_t *const player)
{
    if (player == NULL || player->player_state != PLAYER_STATE_ALIVE)
    {
        return false;
    }
    const Vector2 eye = guard_eye(guard);
    const float dx = player->x - eye.x;
    const float dy = player->y - eye.y;
    if (dx * (float)guard->facing <= 0.0f)
    {
        return false;
    }
    if (dx * dx + dy * dy > GUARD_VIEW_DISTANCE * GUARD_VIEW_DISTANCE)
    {
        return false;
    }
    if (fabsf(dy) > fabsf(dx) * tanf(GUARD_VIEW_HALF_ANGLE))
    {
        return false;
    }
    return level_line_of_sight(level, eye, (Vector2)
    {
        player->x, player->y
    }
    );
}

/* ========================================================================== */
/* Behaviors                                                                  */
/* ========================================================================== */

static bool knocked_out_relevant(void *const context)
{
    return entity_has_flag(as_guard(context), ENTITY_FLAG_KNOCKED_OUT);
}

static pl_behavior_status_t knocked_out_update(void *const context, const float delta_seconds)
{
    entity_t *const guard = as_guard(context);
    guard->vx = 0.0f;
    guard->ai_timer += delta_seconds;
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static bool engage_relevant(void *const context)
{
    const entity_t *const guard = as_guard(context);
    return guard->ai_sees_player || guard->ai_memory > 0.0f;
}

static void engage_exit(void *const context, const pl_behavior_status_t status)
{
    (void)status;
    as_guard(context)->ai_alerted = false;
}

static void windup_enter(void *const context)
{
    entity_t *const guard = as_guard(context);
    guard->ai_timer = 0.0f;
    if (!guard->ai_alerted && active_game != NULL)
    {
        audio_play_volume(active_game, SFX_ALERT, 0.05f, 0.7f);
    }
    guard->ai_alerted = true;
}

static pl_behavior_status_t windup_update(void *const context, const float delta_seconds)
{
    entity_t *const guard = as_guard(context);
    guard->vx = 0.0f;
    guard->ai_timer += delta_seconds;
    face_point(guard, guard->ai_last_seen);
    return guard->ai_timer >= GUARD_WINDUP_SECONDS ? PL_BEHAVIOR_STATUS_SUCCEEDED
                                                   : PL_BEHAVIOR_STATUS_RUNNING;
}

static pl_behavior_status_t throw_update(void *const context, const float delta_seconds)
{
    (void)delta_seconds;
    entity_t *const guard = as_guard(context);
    if (active_game == NULL)
    {
        return PL_BEHAVIOR_STATUS_FAILED;
    }
    const Vector2 hand =
    {
        guard->x + (float)guard->facing * HAND_REACH, guard->y - 6.0f
    }
    ;
    const float dx = guard->ai_last_seen.x - hand.x;
    const float dy = guard->ai_last_seen.y - hand.y;
    const float length = sqrtf(dx * dx + dy * dy);
    if (length < 1.0f)
    {
        return PL_BEHAVIOR_STATUS_FAILED;
    }
    hazards_spawn_projectile(
        active_game, PROJECTILE_SHURIKEN, hand,
        (Vector2)
        {
            dx / length * SHURIKEN_SPEED, dy / length * SHURIKEN_SPEED
        }
        );
    audio_play(active_game, SFX_THROW, 0.08f);
    guard->ai_timer = 0.0f;
    return PL_BEHAVIOR_STATUS_SUCCEEDED;
}

static void timer_enter(void *const context)
{
    as_guard(context)->ai_timer = 0.0f;
}

static pl_behavior_status_t recover_update(void *const context, const float delta_seconds)
{
    entity_t *const guard = as_guard(context);
    guard->vx = 0.0f;
    guard->ai_timer += delta_seconds;
    face_point(guard, guard->ai_last_seen);
    return guard->ai_timer >= GUARD_RECOVER_SECONDS ? PL_BEHAVIOR_STATUS_SUCCEEDED
                                                    : PL_BEHAVIOR_STATUS_RUNNING;
}

static void search_enter(void *const context)
{
    entity_t *const guard = as_guard(context);
    guard->ai_timer = 0.0f;
    guard->ai_searching = true;
}

static pl_behavior_status_t search_update(void *const context, const float delta_seconds)
{
    entity_t *const guard = as_guard(context);
    guard->vx = 0.0f;
    guard->ai_timer += delta_seconds;
    if (guard->ai_timer >= SEARCH_TURN_SECONDS)
    {
        guard->ai_timer = 0.0f;
        guard->facing = -guard->facing;
    }
    return PL_BEHAVIOR_STATUS_RUNNING; /* max_run_seconds ends it */
}

static void search_exit(void *const context, const pl_behavior_status_t status)
{
    (void)status;
    as_guard(context)->ai_searching = false;
}

static pl_behavior_status_t walk_update(void *const context, const float delta_seconds)
{
    (void)delta_seconds;
    entity_t *const guard = as_guard(context);
    if (active_game == NULL || !guard->on_ground)
    {
        guard->vx = 0.0f;
        return PL_BEHAVIOR_STATUS_RUNNING;
    }
    if (path_blocked(&active_game->level, guard))
    {
        guard->vx = 0.0f;
        return PL_BEHAVIOR_STATUS_SUCCEEDED;
    }
    guard->vx = (float)guard->facing * guard->walk_speed;
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static void walk_exit(void *const context, const pl_behavior_status_t status)
{
    (void)status;
    as_guard(context)->vx = 0.0f;
}

static pl_behavior_status_t turn_update(void *const context, const float delta_seconds)
{
    entity_t *const guard = as_guard(context);
    guard->vx = 0.0f;
    guard->ai_timer += delta_seconds;
    if (guard->ai_timer >= GUARD_PAUSE_SECONDS)
    {
        guard->facing = -guard->facing;
        return PL_BEHAVIOR_STATUS_SUCCEEDED;
    }
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* ========================================================================== */
/* Tree                                                                       */
/* ========================================================================== */

void guard_init(void)
{
    if (behavior_ready)
    {
        return;
    }
    pl_behavior_tree_t *const tree = &behavior_tree;
    pl_behavior_tree_init(tree);

    const pl_behavior_node_config_t root_config =
    {
        .name = "watchman"
    }
    ;
    nodes.root = pl_behavior_add_decider(tree, PL_BEHAVIOR_NODE_PRIORITY, &root_config);

    const pl_behavior_node_config_t knocked_out_config =
    {
        .name = "knocked out",
                                                           .relevance = knocked_out_relevant,
                                                           .update = knocked_out_update
                                                           }
                                                           ;
    nodes.knocked_out = pl_behavior_add_action(tree, &knocked_out_config);

    const pl_behavior_node_config_t engage_config =
    {
        .name = "engage",
                                                      .relevance = engage_relevant,
                                                      .exit = engage_exit
                                                      }
                                                      ;
    nodes.engage = pl_behavior_add_decider(tree, PL_BEHAVIOR_NODE_SEQUENCE_LOOP, &engage_config);
    const pl_behavior_node_config_t windup_config =
    {
        .name = "windup",
                                                      .enter = windup_enter,
                                                      .update = windup_update
                                                      }
                                                      ;
    nodes.windup = pl_behavior_add_action(tree, &windup_config);
    const pl_behavior_node_config_t throw_config =
    {
        .name = "throw",
                                                     .update = throw_update,
                                                     .flags = PL_BEHAVIOR_FLAG_NON_INTERRUPTIBLE
                                                     }
                                                     ;
    nodes.throw_star = pl_behavior_add_action(tree, &throw_config);
    const pl_behavior_node_config_t recover_config =
    {
        .name = "recover",
                                                       .enter = timer_enter,
                                                       .update = recover_update
                                                       }
                                                       ;
    nodes.recover = pl_behavior_add_action(tree, &recover_config);

    const pl_behavior_node_config_t search_config =
    {
        .name = "search",
                                                      .enter = search_enter,
                                                      .update = search_update,
                                                      .exit = search_exit,
                                                      .stimulus_mask = 1u << STIMULUS_LOST_SIGHT,
                                                      .max_run_seconds = GUARD_SEARCH_SECONDS,
                                                      .cooldown_seconds = 1.0f
                                                      }
                                                      ;
    nodes.search = pl_behavior_add_action(tree, &search_config);

    const pl_behavior_node_config_t patrol_config =
    {
        .name = "patrol"
    }
    ;
    nodes.patrol = pl_behavior_add_decider(tree, PL_BEHAVIOR_NODE_SEQUENCE_LOOP, &patrol_config);
    const pl_behavior_node_config_t walk_config =
    {
        .name = "walk",
                                                    .update = walk_update,
                                                    .exit = walk_exit
                                                    }
                                                    ;
    nodes.walk = pl_behavior_add_action(tree, &walk_config);
    const pl_behavior_node_config_t turn_config =
    {
        .name = "turn",
                                                    .enter = timer_enter,
                                                    .update = turn_update
                                                    }
                                                    ;
    nodes.turn = pl_behavior_add_action(tree, &turn_config);

    pl_behavior_add_child(tree, nodes.root, nodes.knocked_out);
    pl_behavior_add_child(tree, nodes.root, nodes.engage);
    pl_behavior_add_child(tree, nodes.root, nodes.search);
    pl_behavior_add_child(tree, nodes.root, nodes.patrol);
    pl_behavior_add_child(tree, nodes.engage, nodes.windup);
    pl_behavior_add_child(tree, nodes.engage, nodes.throw_star);
    pl_behavior_add_child(tree, nodes.engage, nodes.recover);
    pl_behavior_add_child(tree, nodes.patrol, nodes.walk);
    pl_behavior_add_child(tree, nodes.patrol, nodes.turn);
    pl_behavior_set_root(tree, nodes.root);
    behavior_ready = true;
}

/* ========================================================================== */
/* Spawning                                                                   */
/* ========================================================================== */

static int claim_brain(game_t *const game)
{
    for (int brain = 0; brain < MAX_BRAINS; ++brain)
    {
        if (!game->brain_used[brain])
        {
            game->brain_used[brain] = true;
            return brain;
        }
    }
    return -1;
}

void guard_spawn(game_t *const game, const int tile_x, const int tile_y)
{
    guard_init();
    entity_t *const guard = entity_spawn(game, ENTITY_KIND_GUARD);
    if (guard == NULL)
    {
        return;
    }
    guard->half_width = GUARD_HALF_WIDTH;
    guard->half_height = GUARD_HALF_HEIGHT;
    guard->x = (float)(tile_x * TILE_SIZE) + (float)TILE_SIZE * 0.5f;
    guard->y = (float)((tile_y + 1) * TILE_SIZE) - GUARD_HALF_HEIGHT;
    guard->facing = tile_x < GRID_WIDTH / 2 ? 1 : -1;
    guard->walk_speed = GUARD_WALK_SPEED;
    guard->on_ground = true;
    guard->anim_time = (float)tile_x * 0.17f;

    guard->brain_index = claim_brain(game);
    if (guard->brain_index >= 0)
    {
        pl_behavior_actor_init(&game->brains[guard->brain_index], &behavior_tree, NULL, guard);
    }
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

/* Out for the rest of the attempt (stomped, or fell onto spikes). */
static void put_down(game_t *const game, entity_t *const guard)
{
    guard->flags |= ENTITY_FLAG_KNOCKED_OUT;
    guard->ai_alerted = false;
    guard->ai_searching = false;
    guard->ai_timer = 0.0f;
    guard->vx = 0.0f;
    guard->spin = KNOCKOUT_SPIN;
    particles_stars(game, (Vector2)
    {
        guard->x, guard->y - guard->half_height
    }
    , 6);
}

static void knock_out(game_t *const game, entity_t *const guard, entity_t *const player)
{
    put_down(game, guard);

    player->vy = -STOMP_BOUNCE_SPEED;
    player->jump_rising = true;
    player->on_ground = false;
    player->squash = 0.3f;

    particles_text(game, (Vector2)
    {
        guard->x, guard->y - 40.0f
    }
    , "OUT COLD",
                   (Color)
                   {
                       255, 236, 180, 255
                   }
                   );
    audio_play(game, SFX_STOMP, 0.05f);
}

/* Stomp from above, or a fatal brush from the side. */
static void check_contact(game_t *const game, entity_t *const guard, entity_t *const player,
                          const float delta_seconds)
{
    if (player == NULL || player->player_state != PLAYER_STATE_ALIVE ||
        entity_has_flag(guard, ENTITY_FLAG_KNOCKED_OUT))
    {
        return;
    }
    if (!CheckCollisionRecs(entity_rect(player), entity_rect(guard)))
    {
        return;
    }
    const float previous_feet = player->y + player->half_height - player->vy * delta_seconds;
    const float hat_top = guard->y - guard->half_height;
    if (player->vy > 0.0f && previous_feet <= hat_top + GUARD_STOMP_TOLERANCE)
    {
        knock_out(game, guard, player);
    }
    else
    {
        player_kill(game, DEATH_GUARD);
    }
}

void guard_update(game_t *const game, const float delta_seconds)
{
    active_game = game;
    entity_t *const player = player_get(game);
    const level_state_t *const level = &game->level;

    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const guard = &game->entities[index];
        if (!entity_is_live(guard) || guard->kind != ENTITY_KIND_GUARD)
        {
            continue;
        }
        guard->anim_time += delta_seconds;

        /* Perception. */
        const bool knocked_out = entity_has_flag(guard, ENTITY_FLAG_KNOCKED_OUT);
        const bool saw_before = guard->ai_sees_player;
        guard->ai_sees_player = !knocked_out && can_see(level, guard, player);
        if (guard->ai_sees_player)
        {
            guard->ai_memory = GUARD_MEMORY_SECONDS;
            guard->ai_last_seen = (Vector2)
            {
                player->x, player->y
            }
            ;
        }
        else
        {
            guard->ai_memory = fmaxf(0.0f, guard->ai_memory - delta_seconds);
        }

        if (guard->brain_index >= 0)
        {
            pl_behavior_actor_t *const brain = &game->brains[guard->brain_index];
            if (saw_before && !guard->ai_sees_player && !knocked_out)
            {
                pl_behavior_actor_post_stimulus(brain, STIMULUS_LOST_SIGHT,
                                                GUARD_SEARCH_SECONDS + GUARD_MEMORY_SECONDS);
            }
            pl_behavior_actor_tick(brain, delta_seconds);
        }

        movement_walk_body(level, guard, delta_seconds);
        if (!knocked_out && level_rect_hits_spikes(level, entity_rect(guard)))
        {
            put_down(game, guard); /* the floor gave way under the watch */
        }
        if (knocked_out)
        {
            guard->angle += guard->spin * delta_seconds;
            guard->spin *= 0.9f;
        }
        check_contact(game, guard, player, delta_seconds);
    }
    active_game = NULL;
}

const char *guard_debug_state(const game_t *const game, const entity_t *const guard)
{
    if (guard->brain_index < 0)
    {
        return "-";
    }
    int path[PL_BEHAVIOR_MAX_DEPTH];
    const int depth = pl_behavior_actor_get_active_path(&game->brains[guard->brain_index], path,
                                                        PL_BEHAVIOR_MAX_DEPTH);
    if (depth <= 0)
    {
        return "-";
    }
    return pl_behavior_get_node_name(&behavior_tree, path[depth - 1]);
}
