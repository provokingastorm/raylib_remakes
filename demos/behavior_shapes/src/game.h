/*
 * game.h
 * ----------------------------------------------------------------------------
 * The fat entity struct and the game state shared by every system.
 *
 * Everything in the arena is an entity_t in one fixed array: the player, the
 * agents (grunt triangles, elite squares, coward hexagons) and grenades.  An
 * entity is referred to by an entity_handle_t (index + generation) so a
 * stale reference to a respawned slot is detected instead of followed.
 * ----------------------------------------------------------------------------
 */

#ifndef BEHAVIOR_SHAPES_GAME_H
#define BEHAVIOR_SHAPES_GAME_H

#include <stdbool.h>

#include "config.h"
#include "petelib_behavior.h"
#include "petelib_plugin.h"
#include "raylib.h"

typedef enum entity_kind_e
{
    ENTITY_NONE = 0,
    ENTITY_PLAYER,
    ENTITY_GRUNT,  /* triangle: charges, flees when hurt       */
    ENTITY_ELITE,  /* square:   throws grenades, never flees    */
    ENTITY_COWARD, /* hexagon:  keeps its distance, never charges */
    ENTITY_GRENADE
}
entity_kind_t;

/* Behavior tags: which broad state an agent is in.  The game sets them from
 * perception every frame; tree nodes list the tags they belong to. */
#define TAG_IDLE (1u << 0)
#define TAG_ALERT (1u << 1)
#define TAG_COMBAT (1u << 2)

/* Stimuli: short lived events posted by the game. */
#define STIMULUS_HURT 0  /* the player clicked this agent  */
#define STIMULUS_NOISE 1 /* the player whistled nearby     */

typedef struct entity_handle_s
{
    int index;
    unsigned int generation;
}
entity_handle_t;

typedef struct entity_s
{
    entity_kind_t kind;
    unsigned int generation;
    bool is_alive;

    /* Movement. */
    Vector2 position;
    Vector2 velocity;
    Vector2 move_target;
    float facing_degrees;
    float speed;
    float radius;

    /* Agent state the behavior callbacks read and write. */
    float health;
    float action_timer;    /* free per-action timer, reset on enter */
    float spin_direction;  /* +1 / -1 for spin and strafe           */
    Vector2 last_seen_player;
    float seconds_since_seen;
    bool has_seen_player;
    Vector2 noise_position;
    float hurt_flash;
    const char *speech; /* short bubble text set by actions          */
    pl_behavior_actor_t brain;

    /* Grenades. */
    Vector2 throw_from;
    Vector2 throw_to;
    float flight_timer;
    float blast_timer;
    bool has_exploded;

    struct game_s *game; /* back pointer for behavior callbacks */
}
entity_t;

typedef struct game_s
{
    entity_t entities[MAX_ENTITIES];
    entity_handle_t player;
    entity_handle_t selected; /* agent shown in the tree panel */

    pl_plugin_registry_t plugins;
    struct ai_state_s *ai; /* the behavior plugin's state block */

    float time_seconds;
    float noise_ring_timer;
    Vector2 noise_ring_position;
    float player_hit_flash;
    int player_hits;
    bool show_paths;
    bool is_paused;
}
game_t;

entity_t *game_get_entity(game_t *game, entity_handle_t handle);
entity_handle_t game_handle_of(const game_t *game, const entity_t *entity);
entity_t *game_get_player(game_t *game);
bool entity_is_agent(const entity_t *entity);

#endif /* BEHAVIOR_SHAPES_GAME_H */
