/*
 * ai_plugin.c
 * ----------------------------------------------------------------------------
 * Builds the behavior tree and styles (see ai_plugin.h for the shape of the
 * tree) and implements every relevance test and action callback.  Each
 * callback's `context` is the entity_t the brain belongs to.
 * ----------------------------------------------------------------------------
 */

#include "ai_plugin.h"

#include <math.h>
#include <stddef.h>

#include "petelib_random.h"
#include "raymath.h"
#include "world.h"

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

static entity_t *as_agent(void *context)
{
    return (entity_t *)context;
}

static float distance_to_player(const entity_t *agent)
{
    return Vector2Distance(agent->position, world_player_position(agent->game));
}

static void say(entity_t *agent, const char *text)
{
    agent->speech = text;
}

/* Shared exit callback: every action that talks goes quiet when it ends. */
static void go_quiet(void *context, pl_behavior_status_t exit_status)
{
    (void)exit_status;
    as_agent(context)->speech = NULL;
}

/* ========================================================================== */
/* Relevance tests                                                            */
/* ========================================================================== */

static bool is_in_grenade_range(void *context)
{
    const float distance = distance_to_player(as_agent(context));
    return distance >= GRENADE_MIN_RANGE && distance <= GRENADE_MAX_RANGE;
}

/* Weak, or just got hurt.  The panic impulse reaches this same node from the
 * top of the tree, so both share one state and one set of style switches. */
static bool should_flee(void *context)
{
    entity_t *agent = as_agent(context);
    return agent->health < FLEE_HEALTH || pl_behavior_actor_has_stimulus(&agent->brain,
                                                                         STIMULUS_HURT);
}

static bool is_player_close(void *context)
{
    return distance_to_player(as_agent(context)) < CHARGE_RADIUS;
}

static bool is_player_too_close(void *context)
{
    return distance_to_player(as_agent(context)) < COWER_TRIGGER_DISTANCE;
}

static bool has_seen_player(void *context)
{
    return as_agent(context)->has_seen_player;
}

/* ========================================================================== */
/* Combat actions                                                             */
/* ========================================================================== */

static void grenade_enter(void *context)
{
    entity_t *agent = as_agent(context);
    agent->action_timer = 0.0f;
    say(agent, "Grenade!");
}

/* Wind up in place, then lob a grenade at where the player stands now. */
static pl_behavior_status_t grenade_update(void *context, float delta_seconds)
{
    entity_t *agent = as_agent(context);
    const Vector2 player = world_player_position(agent->game);
    agent_stop(agent);
    agent_face(agent, player);
    agent->action_timer += delta_seconds;
    if (agent->action_timer < GRENADE_WINDUP_SECONDS)
    {
        return PL_BEHAVIOR_STATUS_RUNNING;
    }
    world_spawn_grenade(agent->game, agent->position, player);
    return PL_BEHAVIOR_STATUS_SUCCEEDED;
}

static void flee_enter(void *context)
{
    say(as_agent(context), "Aaah!");
}

static pl_behavior_status_t flee_update(void *context, float delta_seconds)
{
    (void)delta_seconds;
    entity_t *agent = as_agent(context);
    const Vector2 player = world_player_position(agent->game);
    Vector2 away = Vector2Subtract(agent->position, player);
    if (Vector2LengthSqr(away) < 1.0f)
    {
        away = (Vector2){1.0f, 0.0f};
    }
    /* Aim well past the agent; the arena clamp slides it along walls. */
    const Vector2 goal = Vector2Add(agent->position, Vector2Scale(Vector2Normalize(away), 120.0f));
    agent_move_to(agent, world_clamp_to_arena(goal, agent->radius), FLEE_SPEED_SCALE);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static void cower_enter(void *context)
{
    say(as_agent(context), "Stay back!");
}

/* Back off until the player is COWER_DISTANCE away (then "hold ground"). */
static pl_behavior_status_t cower_update(void *context, float delta_seconds)
{
    (void)delta_seconds;
    entity_t *agent = as_agent(context);
    const Vector2 player = world_player_position(agent->game);
    Vector2 away = Vector2Subtract(agent->position, player);
    if (Vector2LengthSqr(away) < 1.0f)
    {
        away = (Vector2){0.0f, 1.0f};
    }
    const Vector2 goal = Vector2Add(player, Vector2Scale(Vector2Normalize(away), COWER_DISTANCE));
    const bool is_far_enough =
        agent_move_to(agent, world_clamp_to_arena(goal, agent->radius), 1.0f);
    agent_face(agent, player);
    return is_far_enough ? PL_BEHAVIOR_STATUS_SUCCEEDED : PL_BEHAVIOR_STATUS_RUNNING;
}

static void charge_enter(void *context)
{
    say(as_agent(context), "Charge!");
}

/* Rush the player.  Touching them lands a hit and ends the charge. */
static pl_behavior_status_t charge_update(void *context, float delta_seconds)
{
    (void)delta_seconds;
    entity_t *agent = as_agent(context);
    const Vector2 player = world_player_position(agent->game);
    agent_move_to(agent, player, CHARGE_SPEED_SCALE);
    if (Vector2Distance(agent->position, player) < agent->radius + PLAYER_RADIUS)
    {
        world_hit_player(agent->game);
        return PL_BEHAVIOR_STATUS_SUCCEEDED;
    }
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static void strafe_enter(void *context)
{
    entity_t *agent = as_agent(context);
    agent->spin_direction = pl_random_chance(0.5f) ? 1.0f : -1.0f;
}

/* Circle the player at STRAFE_RADIUS. */
static pl_behavior_status_t strafe_update(void *context, float delta_seconds)
{
    (void)delta_seconds;
    entity_t *agent = as_agent(context);
    const Vector2 player = world_player_position(agent->game);
    Vector2 offset = Vector2Subtract(agent->position, player);
    if (Vector2LengthSqr(offset) < 1.0f)
    {
        offset = (Vector2){1.0f, 0.0f};
    }
    offset = Vector2Rotate(Vector2Normalize(offset), 0.5f * agent->spin_direction);
    const Vector2 goal = Vector2Add(player, Vector2Scale(offset, STRAFE_RADIUS));
    agent_move_to(agent, world_clamp_to_arena(goal, agent->radius), 1.0f);
    agent_face(agent, player);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static pl_behavior_status_t hold_update(void *context, float delta_seconds)
{
    (void)delta_seconds;
    entity_t *agent = as_agent(context);
    agent_stop(agent);
    agent_face(agent, world_player_position(agent->game));
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* ========================================================================== */
/* Investigation and idle actions                                             */
/* ========================================================================== */

static void noise_enter(void *context)
{
    say(as_agent(context), "Huh?");
}

static pl_behavior_status_t walk_to_noise_update(void *context, float delta_seconds)
{
    (void)delta_seconds;
    entity_t *agent = as_agent(context);
    return agent_move_to(agent, agent->noise_position, 1.0f) ? PL_BEHAVIOR_STATUS_SUCCEEDED
                                                             : PL_BEHAVIOR_STATUS_RUNNING;
}

static void search_enter(void *context)
{
    say(as_agent(context), "Where'd you go?");
}

static pl_behavior_status_t walk_to_last_seen_update(void *context, float delta_seconds)
{
    (void)delta_seconds;
    entity_t *agent = as_agent(context);
    return agent_move_to(agent, agent->last_seen_player, 1.0f) ? PL_BEHAVIOR_STATUS_SUCCEEDED
                                                               : PL_BEHAVIOR_STATUS_RUNNING;
}

/* Turn on the spot.  Ends through max_run_seconds. */
static pl_behavior_status_t spin_update(void *context, float delta_seconds)
{
    entity_t *agent = as_agent(context);
    agent_stop(agent);
    agent->facing_degrees += 220.0f * agent->spin_direction * delta_seconds;
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static void spin_enter(void *context)
{
    entity_t *agent = as_agent(context);
    agent->spin_direction = pl_random_chance(0.5f) ? 1.0f : -1.0f;
}

static void wander_enter(void *context)
{
    entity_t *agent = as_agent(context);
    const Vector2 offset = {pl_random_float_range(-WANDER_RANGE, WANDER_RANGE),
                            pl_random_float_range(-WANDER_RANGE, WANDER_RANGE)};
    agent->move_target = world_clamp_to_arena(Vector2Add(agent->position, offset), agent->radius);
}

static pl_behavior_status_t wander_update(void *context, float delta_seconds)
{
    (void)delta_seconds;
    entity_t *agent = as_agent(context);
    return agent_move_to(agent, agent->move_target, 0.5f) ? PL_BEHAVIOR_STATUS_SUCCEEDED
                                                          : PL_BEHAVIOR_STATUS_RUNNING;
}

static void rest_enter(void *context)
{
    say(as_agent(context), "zzz");
}

static pl_behavior_status_t rest_update(void *context, float delta_seconds)
{
    (void)delta_seconds;
    agent_stop(as_agent(context));
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* ========================================================================== */
/* Building the tree                                                          */
/* ========================================================================== */

static int add_action(pl_behavior_tree_t *tree, int parent, pl_behavior_node_config_t config)
{
    const int node = pl_behavior_add_action(tree, &config);
    pl_behavior_add_child(tree, parent, node);
    return node;
}

static void build_tree(ai_state_t *state)
{
    pl_behavior_tree_t *tree = &state->tree;
    ai_nodes_t *nodes = &state->nodes;
    pl_behavior_tree_init(tree);

    const pl_behavior_node_config_t root_config = {.name = "root"};
    nodes->root = pl_behavior_add_decider(tree, PL_BEHAVIOR_NODE_PRIORITY, &root_config);

    /* combat ------------------------------------------------------------- */
    const pl_behavior_node_config_t combat_config = {.name = "combat", .tag_mask = TAG_COMBAT};
    nodes->combat = pl_behavior_add_decider(tree, PL_BEHAVIOR_NODE_PRIORITY, &combat_config);

    nodes->grenade = add_action(tree, nodes->combat,
                                (pl_behavior_node_config_t){
                                    .name = "throw grenade",
                                    .relevance = is_in_grenade_range,
                                    .enter = grenade_enter,
                                    .update = grenade_update,
                                    .exit = go_quiet,
                                    .cooldown_seconds = GRENADE_COOLDOWN_SECONDS,
                                    .flags = PL_BEHAVIOR_FLAG_NON_INTERRUPTIBLE,
                                });
    nodes->flee = add_action(tree, nodes->combat,
                             (pl_behavior_node_config_t){
                                 .name = "flee",
                                 .relevance = should_flee,
                                 .enter = flee_enter,
                                 .update = flee_update,
                                 .exit = go_quiet,
                             });
    nodes->cower = add_action(tree, nodes->combat,
                              (pl_behavior_node_config_t){
                                  .name = "cower",
                                  .relevance = is_player_too_close,
                                  .enter = cower_enter,
                                  .update = cower_update,
                                  .exit = go_quiet,
                              });
    nodes->charge = add_action(tree, nodes->combat,
                               (pl_behavior_node_config_t){
                                   .name = "charge",
                                   .relevance = is_player_close,
                                   .enter = charge_enter,
                                   .update = charge_update,
                                   .exit = go_quiet,
                                   .cooldown_seconds = 1.5f,
                                   .max_run_seconds = 2.0f,
                               });
    nodes->strafe = add_action(tree, nodes->combat,
                               (pl_behavior_node_config_t){
                                   .name = "strafe",
                                   .enter = strafe_enter,
                                   .update = strafe_update,
                                   .max_run_seconds = 2.5f,
                               });
    nodes->hold = add_action(tree, nodes->combat,
                             (pl_behavior_node_config_t){
                                 .name = "hold ground",
                                 .update = hold_update,
                             });

    /* panic!: an impulse that lifts "flee" above everything while hurt --- */
    const pl_behavior_node_config_t panic_config = {.name = "panic!",
                                                    .stimulus_mask = 1u << STIMULUS_HURT};
    nodes->panic = pl_behavior_add_impulse(tree, nodes->flee, &panic_config);

    /* investigate noise -------------------------------------------------- */
    const pl_behavior_node_config_t investigate_config = {
        .name = "investigate noise",
        .stimulus_mask = 1u << STIMULUS_NOISE,
        .tag_mask = TAG_IDLE | TAG_ALERT,
    };
    nodes->investigate =
        pl_behavior_add_decider(tree, PL_BEHAVIOR_NODE_SEQUENCE, &investigate_config);
    add_action(tree, nodes->investigate,
               (pl_behavior_node_config_t){
                   .name = "walk to noise",
                   .enter = noise_enter,
                   .update = walk_to_noise_update,
                   .exit = go_quiet,
               });
    add_action(tree, nodes->investigate,
               (pl_behavior_node_config_t){
                   .name = "look around",
                   .enter = spin_enter,
                   .update = spin_update,
                   .max_run_seconds = 1.5f,
               });

    /* search ------------------------------------------------------------- */
    const pl_behavior_node_config_t search_config = {
        .name = "search",
        .relevance = has_seen_player,
        .tag_mask = TAG_ALERT,
    };
    nodes->search = pl_behavior_add_decider(tree, PL_BEHAVIOR_NODE_SEQUENCE, &search_config);
    add_action(tree, nodes->search,
               (pl_behavior_node_config_t){
                   .name = "walk to last seen",
                   .enter = search_enter,
                   .update = walk_to_last_seen_update,
                   .exit = go_quiet,
               });
    add_action(tree, nodes->search,
               (pl_behavior_node_config_t){
                   .name = "look around",
                   .enter = spin_enter,
                   .update = spin_update,
                   .max_run_seconds = 1.5f,
               });

    /* idle --------------------------------------------------------------- */
    const pl_behavior_node_config_t idle_config = {.name = "idle", .tag_mask = TAG_IDLE};
    nodes->idle = pl_behavior_add_decider(tree, PL_BEHAVIOR_NODE_RANDOM, &idle_config);
    const pl_behavior_node_config_t wander_config = {
        .name = "wander",
        .enter = wander_enter,
        .update = wander_update,
        .max_run_seconds = 4.0f,
    };
    const pl_behavior_node_config_t spin_config = {
        .name = "spin",
        .enter = spin_enter,
        .update = spin_update,
        .max_run_seconds = 1.2f,
    };
    const pl_behavior_node_config_t rest_config = {
        .name = "rest",
        .enter = rest_enter,
        .update = rest_update,
        .exit = go_quiet,
        .max_run_seconds = 1.5f,
    };
    pl_behavior_add_weighted_child(tree, nodes->idle, pl_behavior_add_action(tree, &wander_config),
                                   3.0f);
    pl_behavior_add_weighted_child(tree, nodes->idle, pl_behavior_add_action(tree, &spin_config),
                                   1.0f);
    pl_behavior_add_weighted_child(tree, nodes->idle, pl_behavior_add_action(tree, &rest_config),
                                   1.0f);

    /* Root priority order: panic beats everything, idle comes last. */
    pl_behavior_add_child(tree, nodes->root, nodes->panic);
    pl_behavior_add_child(tree, nodes->root, nodes->combat);
    pl_behavior_add_child(tree, nodes->root, nodes->investigate);
    pl_behavior_add_child(tree, nodes->root, nodes->search);
    pl_behavior_add_child(tree, nodes->root, nodes->idle);
    pl_behavior_set_root(tree, nodes->root);
}

/* Styles: grunt is the base; elite and coward inherit from it and change a
 * few switches. */
static void build_styles(ai_state_t *state)
{
    const ai_nodes_t *nodes = &state->nodes;

    pl_behavior_style_init(&state->grunt_style, NULL);
    pl_behavior_style_set(&state->grunt_style, nodes->grenade, PL_BEHAVIOR_STYLE_DISABLE);
    pl_behavior_style_set(&state->grunt_style, nodes->cower, PL_BEHAVIOR_STYLE_DISABLE);

    pl_behavior_style_init(&state->elite_style, &state->grunt_style);
    pl_behavior_style_set(&state->elite_style, nodes->grenade, PL_BEHAVIOR_STYLE_ENABLE);
    pl_behavior_style_set(&state->elite_style, nodes->flee, PL_BEHAVIOR_STYLE_DISABLE);

    pl_behavior_style_init(&state->coward_style, &state->grunt_style);
    pl_behavior_style_set(&state->coward_style, nodes->cower, PL_BEHAVIOR_STYLE_ENABLE);
    pl_behavior_style_set(&state->coward_style, nodes->charge, PL_BEHAVIOR_STYLE_DISABLE);
    pl_behavior_style_set(&state->coward_style, nodes->strafe, PL_BEHAVIOR_STYLE_DISABLE);
}

/* ========================================================================== */
/* API                                                                        */
/* ========================================================================== */

static const pl_behavior_style_t *ai_style_for(const ai_state_t *state, entity_kind_t kind)
{
    switch (kind)
    {
    case ENTITY_GRUNT:
        return &state->grunt_style;
    case ENTITY_ELITE:
        return &state->elite_style;
    case ENTITY_COWARD:
        return &state->coward_style;
    default:
        return NULL;
    }
}

static void ai_init_brain(ai_state_t *state, entity_t *agent)
{
    pl_behavior_actor_init(&agent->brain, &state->tree, ai_style_for(state, agent->kind), agent);
    pl_behavior_actor_set_tags(&agent->brain, TAG_IDLE);
}

static const char *ai_kind_name(entity_kind_t kind)
{
    switch (kind)
    {
    case ENTITY_GRUNT:
        return "grunt";
    case ENTITY_ELITE:
        return "elite";
    case ENTITY_COWARD:
        return "coward";
    default:
        return "?";
    }
}

static const ai_api_t ai_api = {
    .init_brain = ai_init_brain,
    .style_for = ai_style_for,
    .kind_name = ai_kind_name,
};

/* ========================================================================== */
/* Plugin hooks                                                               */
/* ========================================================================== */

static bool ai_load(const pl_plugin_context_t *context)
{
    ai_state_t *state = (ai_state_t *)context->state;
    build_tree(state);
    build_styles(state);
    return state->tree.root != PL_BEHAVIOR_INVALID_NODE;
}

static const pl_plugin_desc_t ai_desc = {
    .abi_version = PL_PLUGIN_ABI_VERSION,
    .name = AI_PLUGIN_NAME,
    .version = AI_PLUGIN_VERSION,
    .api = &ai_api,
    .state_size = sizeof(ai_state_t),
    .load = ai_load,
};

const pl_plugin_desc_t *ai_plugin_desc(void)
{
    return &ai_desc;
}
