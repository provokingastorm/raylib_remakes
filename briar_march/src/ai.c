#include "ai.h"

#include <limits.h>

static int larger(int a, int b)
{
    return a > b ? a : b;
}

static void consider(order *best, int *best_score, order candidate, int score)
{
    if (score <= *best_score) return;
    *best_score = score;
    *best = candidate;
}

static void score_routes(const battle *game, int index, const movement *reach, int *routes)
{
    const unit *troop = &game->units[index];
    const unit_rule *rule = &game->rules->unit[troop->kind];
    int home = game->scenario->keeps[ember];
    int headquarters = game->scenario->keeps[alder];
    for (int goal = 0; goal < game->scenario->cell_count; ++goal) {
        if (goal == troop->cell || reach->distance[goal] == INT_MAX ||
            game->occupants[goal] != no_unit) continue;

        int objective = 0;
        if (can_capture(game, index, goal)) {
            objective = game->tiles[goal].owner == neutral ? 34 : 40;
        }
        if (game->tiles[goal].site == village && game->tiles[goal].owner == ember &&
            troop->hp * 2 < rule->hp) objective = larger(objective, 33);
        for (int target = 0; target < game->scenario->cell_count; ++target) {
            int enemy = game->occupants[target];
            if (target != headquarters &&
                (enemy == no_unit || game->units[enemy].owner != alder)) continue;
            int distance = cell_distance(game, goal, target);
            if (distance < rule->min_range || distance > rule->max_range) continue;
            int value = 27;
            if (target == headquarters) {
                value = 34 + rule->siege / 20;
                if (game->keep_hp[alder] * 2 < game->rules->keep_hp) value += 10;
            } else {
                int danger = 5 - cell_distance(game, target, home);
                value += 3 * larger(0, danger);
                if (game->units[enemy].hp < rule->power) value += 4;
            }
            objective = larger(objective, value);
        }
        if (!objective) continue;
        int stop = goal;
        while (stop != troop->cell && !can_stop(game, index, reach, stop)) {
            stop = reach->previous[stop];
        }
        if (stop == troop->cell) continue;
        int remaining = reach->distance[goal] - reach->distance[stop];
        int score = objective + reach->distance[stop] - 2 * remaining;
        routes[stop] = larger(routes[stop], score);
    }
}

static int position_score(const battle *game, const unit *troop, int cell)
{
    const tile *ground = &game->tiles[cell];
    const unit_rule *rule = &game->rules->unit[troop->kind];
    int score = game->rules->terrain[ground->terrain].cover / 6;
    if (ground->site == village && ground->owner == ember) {
        int missing = rule->hp - troop->hp;
        score += (missing < game->rules->village_heal ? missing : game->rules->village_heal);
    }
    for (int i = 0; i < max_units; ++i) {
        const unit *enemy = &game->units[i];
        if (!enemy->hp || enemy->owner != alder) continue;
        const unit_rule *enemy_rule = &game->rules->unit[enemy->kind];
        int distance = cell_distance(game, cell, enemy->cell);
        if (distance >= enemy_rule->min_range && distance <= enemy_rule->max_range) score -= 5;
    }
    return score;
}

static int attack_score(const battle *game, const unit *troop, int target, combat result)
{
    int enemy = game->occupants[target];
    if (enemy == no_unit) {
        if (game->keep_hp[alder] == result.damage) return 10000;
        return 45 + result.damage;
    }
    int score = 30 + result.damage - result.counter;
    if (game->units[enemy].hp == result.damage) score += 35;
    if (troop->hp == result.counter) score -= 40;
    return score;
}

static bool plan_unit_order(void *context)
{
    commander *brain = context;
    const battle *game = brain->game;
    int best_score = INT_MIN;
    for (int index = 0; index < max_units; ++index) {
        const unit *troop = &game->units[index];
        if (!troop->hp || !troop->ready || troop->owner != ember) continue;
        movement reach;
        find_movement(game, index, &reach);
        int routes[max_cells] = { 0 };
        score_routes(game, index, &reach, routes);
        for (int cell = 0; cell < game->scenario->cell_count; ++cell) {
            if (!can_stop(game, index, &reach, cell)) continue;
            int position = position_score(game, troop, cell);
            if (cell == troop->cell || routes[cell] || position >= 10) {
                int score = routes[cell] + position;
                consider(&brain->plan, &best_score, (order){ hold, index, cell, no_cell }, score);
            }
            if (can_capture(game, index, cell)) {
                int score = game->tiles[cell].owner == neutral ? 64 : 75;
                consider(&brain->plan, &best_score, (order){ capture, index, cell, no_cell },
                         score + position);
            }
            for (int target = 0; target < game->scenario->cell_count; ++target) {
                if (!can_target(game, index, cell, target)) continue;
                combat result = forecast_combat(game, index, cell, target);
                int score = attack_score(game, troop, target, result) + position;
                consider(&brain->plan, &best_score, (order){ attack, index, cell, target }, score);
            }
        }
    }
    return best_score != INT_MIN;
}

static bool plan_recruitment(void *context)
{
    commander *brain = context;
    const battle *game = brain->game;
    if (game->recruited) return false;
    int army[unit_kind_count] = { 0 };
    for (int i = 0; i < max_units; ++i) {
        if (game->units[i].hp && game->units[i].owner == ember) ++army[game->units[i].kind];
    }
    int home = game->scenario->keeps[ember];
    int enemy = game->scenario->keeps[alder];
    int best_score = INT_MIN;
    for (int kind = 0; kind < unit_kind_count; ++kind) {
        for (int direction = 0; direction < 4; ++direction) {
            int cell = cell_neighbor(game, home, direction);
            if (!can_recruit(game, (unit_kind)kind, cell)) continue;
            const unit_rule *rule = &game->rules->unit[kind];
            int score = 38 - 17 * army[kind] + rule->siege / 12;
            if (rule->can_capture && army[warden] + army[outrider] < 2) score += 32;
            if (!army[ballista] && kind == ballista && game->round > 3) score += 14;
            score -= 3 * cell_distance(game, cell, enemy);
            consider(&brain->plan, &best_score, (order){ recruit, kind, cell, no_cell }, score);
        }
    }
    return best_score != INT_MIN;
}

static pl_behavior_status_t execute_plan(void *context, float delta_seconds)
{
    (void)delta_seconds;
    commander *brain = context;
    return issue_order(brain->game, brain->plan) ? PL_BEHAVIOR_STATUS_SUCCEEDED
                                                 : PL_BEHAVIOR_STATUS_FAILED;
}

static pl_behavior_status_t pass_control(void *context, float delta_seconds)
{
    (void)delta_seconds;
    commander *brain = context;
    end_turn(brain->game);
    return PL_BEHAVIOR_STATUS_SUCCEEDED;
}

void commander_init(commander *brain, battle *game)
{
    brain->game = game;
    pl_behavior_tree_init(&brain->tree);
    const pl_behavior_node_config_t root_config = { .name = "Commander" };
    int root = pl_behavior_add_decider(&brain->tree, PL_BEHAVIOR_NODE_PRIORITY, &root_config);
    const pl_behavior_node_config_t phases[] = {
        { .name = "Field orders", .relevance = plan_unit_order, .update = execute_plan },
        { .name = "Reinforce", .relevance = plan_recruitment, .update = execute_plan },
        { .name = "End turn", .update = pass_control }
    };
    for (size_t i = 0; i < sizeof phases / sizeof phases[0]; ++i) {
        int node = pl_behavior_add_action(&brain->tree, &phases[i]);
        pl_behavior_add_child(&brain->tree, root, node);
    }
    pl_behavior_set_root(&brain->tree, root);
    pl_behavior_actor_init(&brain->actor, &brain->tree, NULL, brain);
}

void commander_step(commander *brain)
{
    if (brain->game->active != ember || brain->game->winner != neutral) return;
    if (pl_behavior_actor_tick(&brain->actor, 0.0f) == PL_BEHAVIOR_STATUS_FAILED) {
        end_turn(brain->game);
    }
}
