/*
 * rival.c
 * ----------------------------------------------------------------------------
 * Rider AI (see rival.h for the tree).
 *
 * petelib calls behaviors with a `void *context`, which is the rider's
 * entity_t.  Behaviors need the track, the other riders and somewhere to
 * write controls, so rival_think stores those in file statics for the
 * duration of one tick (`active_game`, `active_controls`).
 * ----------------------------------------------------------------------------
 */

#include "rival.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>

#include "petelib_behavior.h"
#include "petelib_random.h"

#include "game.h"
#include "race.h"
#include "roster.h"

#define STIMULUS_OVERTAKEN 0
#define SKIM_WHEELIE_LOW 0.38f
#define SKIM_LOOKAHEAD 70.0f
#define CHASE_MAX_HEAT 0.78f
#define COOL_HYSTERESIS 0.35f
#define TURBO_HEAT_CEILING 0.90f

#define LANE_COST_CHANGE 25.0f
#define LANE_COST_BALE 2400.0f
#define LANE_COST_MUD 320.0f
#define LANE_COST_ROUGH 170.0f
#define LANE_COST_ROUGH_SKIM 70.0f
#define LANE_COST_WATER 60.0f
#define LANE_COST_WATER_HOT -140.0f
#define LANE_COST_SLOW_RIDER 420.0f
#define LANE_COST_ALONGSIDE 5000.0f
#define LANE_COST_BLOCK_BONUS -180.0f
#define LANE_SWITCH_MARGIN 40.0f
#define BLOCK_RANGE 240.0f
#define LANDING_RUNOUT_SECONDS 0.45f /* look past a landing for bales   */
#define LOOKAHEAD_SECONDS 0.9f       /* hazard scan grows with speed     */
#define BALE_VETO_SECONDS 0.35f      /* never swerve into a bale closer  */
#define PLAN_COAST_MIN_SPEED 220.0f
#define PLAN_STOPPED_SPEED 60.0f

typedef struct rival_nodes_s
{
    int root;
    int down;
    int fly;
    int line_up;
    int skim;
    int chase;
    int cool;
    int cruise;
    int steady;
    int push;
}
rival_nodes_t;

static pl_behavior_tree_t behavior_tree;
static pl_behavior_style_t styles[RIDER_STYLE_COUNT];
static rival_nodes_t nodes;
static bool behavior_ready;

static game_t *active_game; /* valid only inside rival_think */
static bike_controls_t *active_controls;

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

static entity_t *as_rider(void *const context)
{
    return (entity_t *)context;
}

static const roster_entry_t *style_of(const entity_t *const rider)
{
    return roster_get(rider->roster_id);
}

static void set_policy(const entity_t *const rider, const int policy)
{
    active_controls->throttle = policy >= RIVAL_POLICY_THROTTLE;
    active_controls->turbo = policy == RIVAL_POLICY_TURBO && rider->heat < TURBO_HEAT_CEILING;
}

/* ========================================================================== */
/* Look ahead                                                                 */
/* ========================================================================== */

float rival_score_policy(const track_state_t *const track, const entity_t *const rider,
                         const rival_policy_t policy, landing_t *const out_landing)
{
    entity_t sim = *rider;
    bike_controls_t controls =
    {
        false, false, 0.0f, 0
    }
    ;
    if (out_landing != NULL)
    {
        *out_landing = LANDING_NONE;
    }

    for (float seconds = 0.0f; seconds < AI_PLAN_HORIZON; seconds += FIXED_TIMESTEP)
    {
        if (sim.on_ground)
        {
            controls.throttle = policy >= RIVAL_POLICY_THROTTLE;
            controls.turbo = policy == RIVAL_POLICY_TURBO && sim.heat < TURBO_HEAT_CEILING;
            controls.lean = 0.0f;
            if (track_surface_at(track, sim.x, sim.lane) == SURFACE_ROUGH)
            {
                controls.lean = sim.wheelie < SKIM_WHEELIE_LOW ? -1.0f : 0.0f;
            }
        }
        else
        {
            controls.throttle = true;
            controls.turbo = false;
            controls.lean = bike_air_lean(&sim, sim.landing_angle);
        }

        const unsigned int events = bike_step(track, &sim, &controls, FIXED_TIMESTEP);
        if ((events & BIKE_EVENT_CRASHED) != 0u)
        {
            return -1000.0f + seconds * 20.0f;
        }
        if ((events & BIKE_EVENT_OVERHEATED) != 0u)
        {
            return -400.0f;
        }
        if ((events & BIKE_EVENT_LANDED) != 0u && sim.last_landing != LANDING_HOP)
        {
            float score = 0.0f;
            switch (sim.last_landing)
            {
            case LANDING_PERFECT:
                score = 60.0f;
                break;
            case LANDING_CLEAN:
                score = 20.0f;
                break;
            case LANDING_ROUGH:
                score = -220.0f;
                break;
            default:
                break;
            }
            if (out_landing != NULL)
            {
                *out_landing = sim.last_landing;
            }
            score += sim.speed * 0.25f + (sim.x - rider->x) * 0.02f;
            if (sim.heat > 0.85f)
            {
                score -= 80.0f;
            }
            /* A clean landing straight into a bale is still a crash. */
            const bike_controls_t roll =
            {
                true, false, 0.0f, 0
            }
            ;
            for (float after = 0.0f; after < LANDING_RUNOUT_SECONDS; after += FIXED_TIMESTEP)
            {
                if ((bike_step(track, &sim, &roll, FIXED_TIMESTEP) & BIKE_EVENT_CRASHED) != 0u)
                {
                    return -900.0f;
                }
            }
            return score;
        }
    }
    float score = sim.speed * 0.25f + (sim.x - rider->x) * 0.05f;
    if (sim.heat > 0.85f)
    {
        score -= 80.0f;
    }
    /* Standing still is never the answer. */
    if (sim.speed < PLAN_STOPPED_SPEED)
    {
        score -= 600.0f;
    }
    return score;
}

static int plan_policy(const track_state_t *const track, const entity_t *const rider)
{
    int best_policy = RIVAL_POLICY_THROTTLE;
    float best_score = -1.0e9f;
    /* Coasting only makes sense when there is speed to shed. */
    const int first =
        rider->speed < PLAN_COAST_MIN_SPEED ? RIVAL_POLICY_THROTTLE : RIVAL_POLICY_COAST;
    for (int policy = first; policy < RIVAL_POLICY_COUNT; ++policy)
    {
        const float score = rival_score_policy(track, rider, (rival_policy_t)policy, NULL);
        /* Ties go to the faster plan. */
        if (score >= best_score - 0.5f)
        {
            best_score = score > best_score ? score : best_score;
            best_policy = policy;
        }
    }
    return best_policy;
}

/* ========================================================================== */
/* Behaviors                                                                  */
/* ========================================================================== */

static bool down_relevant(void *const context)
{
    const entity_t *const rider = as_rider(context);
    return rider->crash_timer > 0.0f || rider->stall_timer > 0.0f;
}

static pl_behavior_status_t down_update(void *const context, const float delta_seconds)
{
    (void)context;
    (void)delta_seconds;
    active_controls->throttle = false;
    active_controls->turbo = false;
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static bool fly_relevant(void *const context)
{
    return !as_rider(context)->on_ground;
}

static void fly_enter(void *const context)
{
    entity_t *const rider = as_rider(context);
    const float error = style_of(rider)->aim_error;
    rider->ai_aim_error = error > 0.0f ? pl_random_float_range(-error, error) : 0.0f;
}

static pl_behavior_status_t fly_update(void *const context, const float delta_seconds)
{
    (void)delta_seconds;
    entity_t *const rider = as_rider(context);
    active_controls->throttle = true;
    active_controls->turbo = false;
    active_controls->lean = bike_air_lean(rider, rider->landing_angle + rider->ai_aim_error);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static bool line_up_relevant(void *const context)
{
    const entity_t *const rider = as_rider(context);
    return rider->on_ground && active_game != NULL &&
           track_next_lip(&active_game->track, rider->x, AI_LIP_LOOKAHEAD, NULL) >= 0.0f;
}

static void line_up_enter(void *const context)
{
    as_rider(context)->ai_plan_timer = 0.0f;
}

static pl_behavior_status_t line_up_update(void *const context, const float delta_seconds)
{
    entity_t *const rider = as_rider(context);
    rider->ai_plan_timer -= delta_seconds;
    if (rider->ai_plan_timer <= 0.0f && active_game != NULL)
    {
        rider->ai_policy = plan_policy(&active_game->track, rider);
        rider->ai_plan_timer = AI_PLAN_INTERVAL;
    }
    set_policy(rider, rider->ai_policy);
    if (active_game != NULL &&
        track_surface_at(&active_game->track, rider->x, rider->lane) == SURFACE_ROUGH)
    {
        active_controls->lean = rider->wheelie < SKIM_WHEELIE_LOW ? -1.0f : 0.0f;
    }
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static bool skim_relevant(void *const context)
{
    const entity_t *const rider = as_rider(context);
    if (!rider->on_ground || active_game == NULL)
    {
        return false;
    }
    const float distance = track_scan_lane(&active_game->track, rider->x + BIKE_LENGTH * 0.5f,
                                           rider->lane, SKIM_LOOKAHEAD, SURFACE_ROUGH);
    return distance >= 0.0f;
}

static pl_behavior_status_t skim_update(void *const context, const float delta_seconds)
{
    (void)delta_seconds;
    entity_t *const rider = as_rider(context);
    rider->ai_skimming = true;
    active_controls->throttle = true;
    active_controls->lean = rider->wheelie < SKIM_WHEELIE_LOW ? -1.0f : 0.0f;
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static void skim_exit(void *const context, const pl_behavior_status_t status)
{
    (void)status;
    as_rider(context)->ai_skimming = false;
}

static bool chase_relevant(void *const context)
{
    return as_rider(context)->heat < CHASE_MAX_HEAT;
}

static pl_behavior_status_t chase_update(void *const context, const float delta_seconds)
{
    (void)delta_seconds;
    set_policy(as_rider(context), RIVAL_POLICY_TURBO);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static bool cool_relevant(void *const context)
{
    entity_t *const rider = as_rider(context);
    const float limit = style_of(rider)->heat_limit;
    if (rider->heat > limit)
    {
        rider->ai_cooling = true;
    }
    else if (rider->heat < limit - COOL_HYSTERESIS)
    {
        rider->ai_cooling = false;
    }
    return rider->ai_cooling;
}

static pl_behavior_status_t throttle_update(void *const context, const float delta_seconds)
{
    (void)delta_seconds;
    set_policy(as_rider(context), RIVAL_POLICY_THROTTLE);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static bool push_relevant(void *const context)
{
    const entity_t *const rider = as_rider(context);
    return rider->heat < style_of(rider)->push_heat;
}

static pl_behavior_status_t push_update(void *const context, const float delta_seconds)
{
    (void)delta_seconds;
    entity_t *const rider = as_rider(context);
    set_policy(rider, rider->heat < style_of(rider)->push_heat ? RIVAL_POLICY_TURBO
                                                               : RIVAL_POLICY_THROTTLE);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* ========================================================================== */
/* Tree                                                                       */
/* ========================================================================== */

void rival_init(void)
{
    if (behavior_ready)
    {
        return;
    }
    pl_behavior_tree_t *const tree = &behavior_tree;
    pl_behavior_tree_init(tree);

    const pl_behavior_node_config_t root_config =
    {
        .name = "ride"
    }
    ;
    nodes.root = pl_behavior_add_decider(tree, PL_BEHAVIOR_NODE_PRIORITY, &root_config);

    const pl_behavior_node_config_t down_config =
    {
        .name = "down",
                                                    .relevance = down_relevant,
                                                    .update = down_update
                                                    }
                                                    ;
    nodes.down = pl_behavior_add_action(tree, &down_config);

    const pl_behavior_node_config_t fly_config =
    {
        .name = "fly", .relevance = fly_relevant, .enter = fly_enter, .update = fly_update
    }
    ;
    nodes.fly = pl_behavior_add_action(tree, &fly_config);

    const pl_behavior_node_config_t line_up_config =
    {
        .name = "line up",
                                                       .relevance = line_up_relevant,
                                                       .enter = line_up_enter,
                                                       .update = line_up_update
                                                       }
                                                       ;
    nodes.line_up = pl_behavior_add_action(tree, &line_up_config);

    const pl_behavior_node_config_t skim_config =
    {
        .name = "skim", .relevance = skim_relevant, .update = skim_update, .exit = skim_exit
    }
    ;
    nodes.skim = pl_behavior_add_action(tree, &skim_config);

    const pl_behavior_node_config_t chase_config =
    {
        .name = "chase",
                                                     .relevance = chase_relevant,
                                                     .update = chase_update,
                                                     .stimulus_mask = 1u << STIMULUS_OVERTAKEN,
                                                     .max_run_seconds = 2.5f,
                                                     .cooldown_seconds = 4.0f
                                                     }
                                                     ;
    nodes.chase = pl_behavior_add_action(tree, &chase_config);

    const pl_behavior_node_config_t cool_config =
    {
        .name = "cool",
                                                    .relevance = cool_relevant,
                                                    .update = throttle_update
                                                    }
                                                    ;
    nodes.cool = pl_behavior_add_action(tree, &cool_config);

    const pl_behavior_node_config_t cruise_config =
    {
        .name = "cruise"
    }
    ;
    nodes.cruise = pl_behavior_add_decider(tree, PL_BEHAVIOR_NODE_RANDOM, &cruise_config);

    const pl_behavior_node_config_t steady_config =
    {
        .name = "steady",
                                                      .update = throttle_update,
                                                      .max_run_seconds = 1.4f
                                                      }
                                                      ;
    nodes.steady = pl_behavior_add_action(tree, &steady_config);

    const pl_behavior_node_config_t push_config =
    {
        .name = "push", .relevance = push_relevant, .update = push_update, .max_run_seconds = 1.1f
    }
    ;
    nodes.push = pl_behavior_add_action(tree, &push_config);

    pl_behavior_add_child(tree, nodes.root, nodes.down);
    pl_behavior_add_child(tree, nodes.root, nodes.fly);
    pl_behavior_add_child(tree, nodes.root, nodes.line_up);
    pl_behavior_add_child(tree, nodes.root, nodes.skim);
    pl_behavior_add_child(tree, nodes.root, nodes.chase);
    pl_behavior_add_child(tree, nodes.root, nodes.cool);
    pl_behavior_add_child(tree, nodes.root, nodes.cruise);
    pl_behavior_add_weighted_child(tree, nodes.cruise, nodes.steady, 1.0f);
    pl_behavior_add_weighted_child(tree, nodes.cruise, nodes.push, 1.0f);
    pl_behavior_set_root(tree, nodes.root);

    /* Personalities: everything on by default, a few behaviors switched
     * off per style. */
    for (int style = 0; style < RIDER_STYLE_COUNT; ++style)
    {
        pl_behavior_style_init(&styles[style], NULL);
    }
    pl_behavior_style_set(&styles[RIDER_STYLE_PRO], nodes.chase, PL_BEHAVIOR_STYLE_DISABLE);
    pl_behavior_style_set(&styles[RIDER_STYLE_STRATEGIST], nodes.chase, PL_BEHAVIOR_STYLE_DISABLE);
    pl_behavior_style_set(&styles[RIDER_STYLE_ROOKIE], nodes.chase, PL_BEHAVIOR_STYLE_DISABLE);
    /* The hothead never eases off to cool down: the engine decides. */
    pl_behavior_style_set(&styles[RIDER_STYLE_HOTHEAD], nodes.cool, PL_BEHAVIOR_STYLE_DISABLE);

    behavior_ready = true;
}

/* ========================================================================== */
/* Lane steering                                                              */
/* ========================================================================== */

static float lane_hazard_cost(const track_state_t *const track, const entity_t *const rider,
                              const int lane)
{
    const float front = rider->x + BIKE_LENGTH * 0.5f;
    /* Faster bikes need to see further: a lane change takes ~0.2 s and
     * the bike may be in the air over the next hump. */
    const float range = fmaxf(AI_HAZARD_LOOKAHEAD, rider->speed * LOOKAHEAD_SECONDS);
    float cost = 0.0f;
    const float bale = track_scan_lane(track, front, lane, range, SURFACE_BALE);
    if (bale >= 0.0f)
    {
        cost += LANE_COST_BALE * (1.0f - 0.3f * bale / range);
        /* Moving across into a bale that is this close cannot work. */
        if (lane != rider->lane && bale < rider->speed * BALE_VETO_SECONDS + BIKE_LENGTH)
        {
            cost += LANE_COST_ALONGSIDE;
        }
    }
    if (track_scan_lane(track, front, lane, range, SURFACE_MUD) >= 0.0f)
    {
        cost += LANE_COST_MUD;
    }
    if (track_scan_lane(track, front, lane, range, SURFACE_ROUGH) >= 0.0f)
    {
        cost += style_of(rider)->aim_error < 0.2f ? LANE_COST_ROUGH_SKIM : LANE_COST_ROUGH;
    }
    if (track_scan_lane(track, front, lane, range, SURFACE_WATER) >= 0.0f)
    {
        const bool hot = rider->heat > 0.55f ||
                         (style_of(rider)->style == RIDER_STYLE_STRATEGIST && rider->heat > 0.3f);
        cost += hot ? LANE_COST_WATER_HOT : LANE_COST_WATER;
    }
    return cost;
}

static float lane_traffic_cost(game_t *const game, const entity_t *const rider, const int lane)
{
    float cost = 0.0f;
    const float lane_z = track_lane_depth(lane);
    for (int slot = 0; slot < game->race.rider_count; ++slot)
    {
        const entity_t *const other = race_rider(game, slot);
        if (other == NULL || other == rider || other->ghost_timer > 0.0f ||
            entity_has_flag(other, ENTITY_FLAG_FINISHED))
        {
            continue;
        }
        const bool in_lane =
            fabsf(other->z - lane_z) < SAME_LANE_DEPTH || other->lane_target == lane;
        if (!in_lane)
        {
            continue;
        }
        const float dx = other->x - rider->x;
        if (fabsf(dx) < BIKE_LENGTH + 8.0f && lane != rider->lane)
        {
            cost += LANE_COST_ALONGSIDE;
        }
        else if (dx > 0.0f && dx < AI_TRAFFIC_LOOKAHEAD &&
                 (other->speed < rider->speed - 15.0f || other->crash_timer > 0.0f))
        {
            cost += LANE_COST_SLOW_RIDER;
        }
        /* The bully likes to sit right in front of someone. */
        if (style_of(rider)->style == RIDER_STYLE_BULLY && dx < -BIKE_LENGTH && dx > -BLOCK_RANGE &&
            entity_has_flag(other, ENTITY_FLAG_PLAYER))
        {
            cost += LANE_COST_BLOCK_BONUS;
        }
    }
    return cost;
}

/* -1 / +1 toward the best lane, or 0 to stay. */
static int steer_lanes(game_t *const game, entity_t *const rider, const float delta_seconds)
{
    if (rider->ai_lane_timer > 0.0f)
    {
        rider->ai_lane_timer -= delta_seconds;
    }
    if (!rider->on_ground || rider->lane_target != rider->lane || rider->ai_lane_timer > 0.0f ||
        !bike_is_riding(rider))
    {
        return 0;
    }
    float costs[LANE_COUNT];
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        costs[lane] = LANE_COST_CHANGE * (float)abs(lane - rider->lane) +
                      lane_hazard_cost(&game->track, rider, lane) +
                      lane_traffic_cost(game, rider, lane);
    }
    int best = rider->lane;
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        if (costs[lane] < costs[best])
        {
            best = lane;
        }
    }
    if (best == rider->lane || costs[best] + LANE_SWITCH_MARGIN >= costs[rider->lane])
    {
        return 0;
    }
    /* Do not cut through a lane that is blocked right now. */
    const int step = best > rider->lane ? 1 : -1;
    if (lane_traffic_cost(game, rider, rider->lane + step) >= LANE_COST_ALONGSIDE ||
        lane_hazard_cost(&game->track, rider, rider->lane + step) >= LANE_COST_ALONGSIDE)
    {
        return 0;
    }
    rider->ai_lane_timer = AI_LANE_INTERVAL;
    return step;
}

/* ========================================================================== */
/* Public                                                                     */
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

void rival_attach(game_t *const game, entity_t *const rider)
{
    rival_init();
    if (rider->brain_index < 0)
    {
        rider->brain_index = claim_brain(game);
    }
    if (rider->brain_index >= 0)
    {
        const rider_style_t style = style_of(rider)->style;
        pl_behavior_actor_init(&game->brains[rider->brain_index], &behavior_tree, &styles[style],
                               rider);
    }
}

void rival_think(game_t *const game, entity_t *const rider, const float delta_seconds,
                 bike_controls_t *const out_controls)
{
    out_controls->throttle = true;
    out_controls->turbo = false;
    out_controls->lean = 0.0f;
    out_controls->lane_change = 0;
    if (rider->brain_index < 0)
    {
        return;
    }
    active_game = game;
    active_controls = out_controls;
    pl_behavior_actor_tick(&game->brains[rider->brain_index], delta_seconds);
    out_controls->lane_change = steer_lanes(game, rider, delta_seconds);
    active_game = NULL;
    active_controls = NULL;
}

void rival_notify_overtaken(game_t *const game, entity_t *const rider)
{
    if (rider->brain_index >= 0)
    {
        pl_behavior_actor_post_stimulus(&game->brains[rider->brain_index], STIMULUS_OVERTAKEN,
                                        1.0f);
    }
}

const char *rival_debug_state(const game_t *const game, const entity_t *const rider)
{
    if (rider->brain_index < 0)
    {
        return "-";
    }
    int path[PL_BEHAVIOR_MAX_DEPTH];
    const int depth = pl_behavior_actor_get_active_path(&game->brains[rider->brain_index], path,
                                                        PL_BEHAVIOR_MAX_DEPTH);
    if (depth <= 0)
    {
        return "-";
    }
    return pl_behavior_get_node_name(&behavior_tree, path[depth - 1]);
}
