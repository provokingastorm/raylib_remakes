#include "battle.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { unreachable = INT_MAX, counter_power = 70 };

static int smaller(int a, int b)
{
    return a < b ? a : b;
}

const char *side_name(side owner)
{
    static const char *names[] = { "Alder", "Ember", "Neutral" };
    return names[owner];
}

bool cell_valid(const battle *game, int cell)
{
    return cell >= 0 && cell < game->scenario->cell_count;
}

int cell_neighbor(const battle *game, int cell, int direction)
{
    static const int dx[] = { 0, 1, 0, -1 };
    static const int dy[] = { -1, 0, 1, 0 };
    int width = game->scenario->width;
    int x = cell % width + dx[direction];
    int y = cell / width + dy[direction];
    if (x < 0 || x >= width || y < 0 || y >= game->scenario->height) return no_cell;
    return y * width + x;
}

int cell_distance(const battle *game, int first, int second)
{
    int width = game->scenario->width;
    return abs(first % width - second % width) + abs(first / width - second / width);
}

int battle_income(const battle *game, side owner)
{
    int income = game->rules->keep_income;
    for (int i = 0; i < game->scenario->cell_count; ++i) {
        const tile *ground = &game->tiles[i];
        if (ground->site == village && ground->owner == owner) income += game->rules->village_income;
    }
    return income;
}

int ready_count(const battle *game, side owner)
{
    int count = 0;
    for (int i = 0; i < max_units; ++i) {
        const unit *troop = &game->units[i];
        if (troop->hp && troop->owner == owner && troop->ready) ++count;
    }
    return count;
}

static void start_turn(battle *game)
{
    side active = game->active;
    game->recruited = false;
    game->gold[active] = smaller(gold_limit, game->gold[active] + battle_income(game, active));
    for (int i = 0; i < max_units; ++i) {
        unit *troop = &game->units[i];
        if (!troop->hp || troop->owner != active) continue;
        troop->ready = true;
        const tile *ground = &game->tiles[troop->cell];
        if (ground->site == village && ground->owner == active) {
            int max_hp = game->rules->unit[troop->kind].hp;
            troop->hp = smaller(max_hp, troop->hp + game->rules->village_heal);
        }
    }
}

void battle_start(battle *game, const rules *catalog, const scenario *map)
{
    memset(game, 0, sizeof *game);
    game->rules = catalog;
    game->scenario = map;
    game->round = 1;
    game->active = alder;
    game->winner = neutral;
    memcpy(game->tiles, map->tiles, (size_t)map->cell_count * sizeof *game->tiles);
    memcpy(game->units, map->starting_units, (size_t)map->starting_count * sizeof *game->units);
    for (int i = 0; i < max_cells; ++i) game->occupants[i] = no_unit;
    for (int i = 0; i < map->starting_count; ++i) game->occupants[game->units[i].cell] = i;
    for (int i = alder; i <= ember; ++i) {
        game->keep_hp[i] = catalog->keep_hp;
        game->gold[i] = catalog->starting_gold;
    }
    start_turn(game);
}

void end_turn(battle *game)
{
    if (game->winner != neutral) return;
    for (int i = 0; i < max_units; ++i) game->units[i].ready = false;
    game->active = game->active == alder ? ember : alder;
    if (game->active == alder && game->round < INT_MAX) ++game->round;
    start_turn(game);
    game->event = (battle_event){
        .sequence = game->event.sequence + 1, .kind = turn_change, .owner = game->active,
        .from = no_cell, .to = no_cell, .target = no_cell
    };
    snprintf(game->event.text, sizeof game->event.text, "%s begins round %d.",
             side_name(game->active), game->round);
}

void find_movement(const battle *game, int actor, movement *out)
{
    const unit *troop = &game->units[actor];
    const unit_rule *rule = &game->rules->unit[troop->kind];
    int count = game->scenario->cell_count;
    for (int i = 0; i < count; ++i) {
        out->distance[i] = unreachable;
        out->previous[i] = no_cell;
        out->visited[i] = false;
    }
    out->distance[troop->cell] = 0;
    for (;;) {
        int current = no_cell;
        int best = unreachable;
        for (int i = 0; i < count; ++i) {
            if (!out->visited[i] && out->distance[i] < best) {
                best = out->distance[i];
                current = i;
            }
        }
        if (current == no_cell) break;
        out->visited[current] = true;
        for (int direction = 0; direction < 4; ++direction) {
            int next = cell_neighbor(game, current, direction);
            if (next == no_cell || out->visited[next] || game->tiles[next].site == keep) continue;
            int occupant = game->occupants[next];
            if (occupant != no_unit && game->units[occupant].owner != troop->owner) continue;
            int cost = game->rules->terrain[game->tiles[next].terrain].move[rule->profile];
            if (!cost || best + cost >= out->distance[next]) continue;
            out->distance[next] = best + cost;
            out->previous[next] = current;
        }
    }
}

bool can_stop(const battle *game, int actor, const movement *reach, int cell)
{
    return cell_valid(game, cell) &&
           reach->distance[cell] <= game->rules->unit[game->units[actor].kind].move &&
           (game->occupants[cell] == no_unit || game->occupants[cell] == actor);
}

int trace_movement(const movement *reach, int from, int to, int *path)
{
    int length = 0;
    for (int cell = to; cell != no_cell && length < max_cells; cell = reach->previous[cell]) {
        path[length++] = cell;
        if (cell != from) continue;
        for (int i = 0; i < length / 2; ++i) {
            int swap = path[i];
            path[i] = path[length - 1 - i];
            path[length - 1 - i] = swap;
        }
        return length;
    }
    return 0;
}

bool can_capture(const battle *game, int actor, int cell)
{
    const unit *troop = &game->units[actor];
    return cell_valid(game, cell) && game->rules->unit[troop->kind].can_capture &&
           game->tiles[cell].site == village && game->tiles[cell].owner != troop->owner;
}

static bool in_range(const battle *game, const unit_rule *rule, int from, int to)
{
    int distance = cell_distance(game, from, to);
    return distance >= rule->min_range && distance <= rule->max_range;
}

bool can_target(const battle *game, int actor, int from, int target)
{
    if (!cell_valid(game, from) || !cell_valid(game, target)) return false;
    const unit *troop = &game->units[actor];
    const unit_rule *rule = &game->rules->unit[troop->kind];
    if ((!rule->mobile_fire && troop->cell != from) || !in_range(game, rule, from, target)) {
        return false;
    }
    int defender = game->occupants[target];
    if (defender != no_unit) return game->units[defender].owner != troop->owner;
    return game->tiles[target].site == keep && game->tiles[target].owner != troop->owner;
}

static int hit_damage(const unit *source, const unit_rule *rule, int matchup, int cover, int power)
{
    int strength = 55 + 45 * source->hp / rule->hp;
    int damage = rule->power * strength * matchup / 10000;
    damage = damage * (100 - cover) * power / 10000;
    return damage < 1 ? 1 : damage;
}

combat forecast_combat(const battle *game, int actor, int from, int target)
{
    combat result = { 0 };
    if (!can_target(game, actor, from, target)) return result;
    const unit *troop = &game->units[actor];
    const unit_rule *rule = &game->rules->unit[troop->kind];
    int defender = game->occupants[target];
    if (defender == no_unit) {
        int keep_hp = game->keep_hp[game->tiles[target].owner];
        result.damage = smaller(keep_hp, hit_damage(troop, rule, rule->siege, 0, 100));
        return result;
    }
    unit enemy = game->units[defender];
    int their_cover = game->rules->terrain[game->tiles[target].terrain].cover;
    result.damage = smaller(enemy.hp, hit_damage(troop, rule, rule->matchup[enemy.kind],
                                                their_cover, 100));
    enemy.hp -= result.damage;
    const unit_rule *enemy_rule = &game->rules->unit[enemy.kind];
    if (enemy.hp && in_range(game, enemy_rule, target, from)) {
        int our_cover = game->rules->terrain[game->tiles[from].terrain].cover;
        result.counter = smaller(troop->hp, hit_damage(&enemy, enemy_rule,
                                                       enemy_rule->matchup[troop->kind],
                                                       our_cover, counter_power));
    }
    return result;
}

bool can_recruit(const battle *game, unit_kind kind, int cell)
{
    if (game->winner != neutral || game->recruited || kind < 0 || kind >= unit_kind_count ||
        !cell_valid(game, cell) || game->occupants[cell] != no_unit) return false;
    const unit_rule *rule = &game->rules->unit[kind];
    const tile *ground = &game->tiles[cell];
    return game->gold[game->active] >= rule->cost && ground->site != keep &&
           game->rules->terrain[ground->terrain].move[rule->profile] > 0 &&
           cell_distance(game, cell, game->scenario->keeps[game->active]) == 1;
}

static void begin_event(battle *game, order command, int from)
{
    game->event = (battle_event){
        .sequence = game->event.sequence + 1, .kind = command.kind, .owner = game->active,
        .from = from, .to = command.destination, .target = command.target
    };
}

static bool apply_recruitment(battle *game, order command)
{
    if (!can_recruit(game, (unit_kind)command.actor, command.destination)) return false;
    int slot = 0;
    while (slot < max_units && game->units[slot].hp) ++slot;
    if (slot == max_units) return false;
    const unit_rule *rule = &game->rules->unit[command.actor];
    game->units[slot] = (unit){
        .kind = (unit_kind)command.actor, .owner = game->active, .cell = command.destination,
        .hp = rule->hp
    };
    game->gold[game->active] -= rule->cost;
    game->occupants[command.destination] = slot;
    game->recruited = true;
    begin_event(game, command, no_cell);
    snprintf(game->event.text, sizeof game->event.text, "%s recruited a %s.",
             side_name(game->active), rule->name);
    return true;
}

static void remove_hp(battle *game, int index, int damage)
{
    unit *troop = &game->units[index];
    troop->hp -= damage;
    if (!troop->hp) {
        troop->ready = false;
        game->occupants[troop->cell] = no_unit;
    }
}

static void apply_combat(battle *game, order command, combat result)
{
    battle_event *event = &game->event;
    event->damage = result.damage;
    event->counter = result.counter;
    int defender = game->occupants[command.target];
    const char *name = game->rules->unit[game->units[command.actor].kind].name;
    if (defender == no_unit) {
        side enemy = game->tiles[command.target].owner;
        game->keep_hp[enemy] -= result.damage;
        if (!game->keep_hp[enemy]) game->winner = game->active;
        snprintf(event->text, sizeof event->text, "%s hit %s Keep for %d.",
                 name, side_name(enemy), result.damage);
        return;
    }
    const char *enemy = game->rules->unit[game->units[defender].kind].name;
    remove_hp(game, defender, result.damage);
    remove_hp(game, command.actor, result.counter);
    if (!game->units[defender].hp) {
        snprintf(event->text, sizeof event->text, "%s defeated %s.", name, enemy);
    } else if (result.counter) {
        snprintf(event->text, sizeof event->text, "%s hit %s for %d and took %d back.",
                 name, enemy, result.damage, result.counter);
    } else {
        snprintf(event->text, sizeof event->text, "%s hit %s for %d.", name, enemy, result.damage);
    }
}

bool issue_order(battle *game, order command)
{
    if (game->winner != neutral) return false;
    if (command.kind == recruit) return apply_recruitment(game, command);
    if (command.kind != hold && command.kind != capture && command.kind != attack) return false;
    if (command.actor < 0 || command.actor >= max_units) return false;
    unit *troop = &game->units[command.actor];
    if (!troop->hp || !troop->ready || troop->owner != game->active) return false;

    movement reach;
    find_movement(game, command.actor, &reach);
    if (!can_stop(game, command.actor, &reach, command.destination)) return false;
    if (command.kind == capture && !can_capture(game, command.actor, command.destination)) return false;
    combat result = { 0 };
    if (command.kind == attack) {
        result = forecast_combat(game, command.actor, command.destination, command.target);
        if (!result.damage) return false;
    }

    begin_event(game, command, troop->cell);
    game->event.path_length = trace_movement(&reach, troop->cell, command.destination,
                                            game->event.path);
    game->occupants[troop->cell] = no_unit;
    troop->cell = command.destination;
    troop->ready = false;
    game->occupants[troop->cell] = command.actor;
    const char *name = game->rules->unit[troop->kind].name;
    if (command.kind == attack) apply_combat(game, command, result);
    else if (command.kind == capture) {
        game->tiles[troop->cell].owner = troop->owner;
        snprintf(game->event.text, sizeof game->event.text, "%s captured a village.", name);
    } else {
        const char *verb = game->event.from == troop->cell ? "held position" : "advanced";
        snprintf(game->event.text, sizeof game->event.text, "%s %s.", name, verb);
    }
    return true;
}
