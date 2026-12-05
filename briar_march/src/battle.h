#ifndef BRIAR_MARCH_BATTLE_H
#define BRIAR_MARCH_BATTLE_H

#include <stdbool.h>
#include <stddef.h>

enum {
    max_width = 16, max_height = 11, max_cells = max_width * max_height,
    max_units = max_cells, campaign_maps = 2, no_cell = -1, no_unit = -1,
    gold_limit = 9999
};

typedef enum { alder, ember, neutral } side;
typedef enum { field, forest, ridge, road, river, bridge, terrain_count } terrain_kind;
typedef enum { warden, longbow, outrider, ballista, unit_kind_count } unit_kind;
typedef enum { foot, mounted, wheeled, profile_count } move_profile;
typedef enum { empty_site, village, keep } site_kind;
typedef enum { hold, attack, capture, recruit, turn_change, event_count } action_kind;

typedef struct {
    char name[24];
    int cost, hp, power, min_range, max_range, move, siege;
    move_profile profile;
    bool can_capture, mobile_fire;
    int matchup[unit_kind_count];
} unit_rule;

typedef struct {
    char name[24];
    int move[profile_count];
    int cover;
} terrain_rule;

typedef struct {
    terrain_rule terrain[terrain_count];
    unit_rule unit[unit_kind_count];
    int starting_gold, keep_income, village_income, village_heal, keep_hp;
} rules;

typedef struct {
    terrain_kind terrain;
    site_kind site;
    side owner;
} tile;

typedef struct {
    int cell, hp;
    unit_kind kind;
    side owner;
    bool ready;
} unit;

typedef struct {
    char name[40];
    int width, height, cell_count;
    tile tiles[max_cells];
    unit starting_units[max_units];
    int starting_count;
    int keeps[2];
} scenario;

typedef struct {
    int distance[max_cells], previous[max_cells];
    bool visited[max_cells];
} movement;

typedef struct {
    action_kind kind;
    int actor, destination, target;
} order;

typedef struct {
    int damage, counter;
} combat;

typedef struct {
    unsigned int sequence;
    action_kind kind;
    int from, to, target;
    int damage, counter;
    int path[max_cells], path_length;
    side owner;
    char text[112];
} battle_event;

typedef struct {
    const rules *rules;
    const scenario *scenario;
    tile tiles[max_cells];
    unit units[max_units];
    int occupants[max_cells];
    int keep_hp[2], gold[2];
    bool recruited;
    int round;
    side active, winner;
    battle_event event;
} battle;

bool load_rules(rules *out, const char *path, char *error, size_t error_size);
bool load_scenario(scenario *out, const rules *catalog, const char *path,
                   char *error, size_t error_size);

void battle_start(battle *game, const rules *catalog, const scenario *map);
bool cell_valid(const battle *game, int cell);
int cell_neighbor(const battle *game, int cell, int direction);
int cell_distance(const battle *game, int first, int second);
const char *side_name(side owner);
int battle_income(const battle *game, side owner);
int ready_count(const battle *game, side owner);
void end_turn(battle *game);
void find_movement(const battle *game, int actor, movement *out);
bool can_stop(const battle *game, int actor, const movement *reach, int cell);
int trace_movement(const movement *reach, int from, int to, int *path);
bool can_capture(const battle *game, int actor, int cell);
bool can_target(const battle *game, int actor, int from, int target);
combat forecast_combat(const battle *game, int actor, int from, int target);
bool can_recruit(const battle *game, unit_kind kind, int cell);
bool issue_order(battle *game, order command);

#endif
