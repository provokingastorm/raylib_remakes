/*
 * entity.h
 * ----------------------------------------------------------------------------
 * The FAT entity.
 *
 * Every dynamic object in a stage (the player, lanterns, charms, the moon
 * gate, guards, blades, arrows, shuriken and particles) is the same struct:
 * entity_t.  Each entity carries every field any kind of entity could need,
 * and `kind` + `flags` say which of them matter.  Systems loop over the one
 * fixed array and act on the entities they care about.
 *
 * Static stage geometry (tiles, rope rings, arrow traps) is not made of
 * entities: it lives in level_state_t, because the movement code and the
 * solver need to query it quickly and it never moves.
 *
 * The one exception to "everything inline" is the behavior tree actor that
 * drives a guard.  It is ~5 KB, so guards borrow one from a small pool in
 * game_t (game->brains) and store its index in `brain_index`.
 *
 * Entities are referenced across frames with entity_handle_t (index +
 * generation) so a stale reference to a recycled slot resolves to NULL.
 * ----------------------------------------------------------------------------
 */

#ifndef ENTITY_H
#define ENTITY_H

#include <stdbool.h>

#include "raylib.h"
#include "config.h"

/* game_t is defined in game.h.  Declared once here so every system header
 * (which all include entity.h) can take a game_t pointer. */
typedef struct game_s game_t;

/* ========================================================================== */
/* Identifiers                                                                */
/* ========================================================================== */

typedef enum entity_kind_e
{
    ENTITY_KIND_NONE = 0,   /* free slot                                      */
    ENTITY_KIND_PLAYER,
    ENTITY_KIND_LANTERN,    /* must all be lit to open the gate               */
    ENTITY_KIND_CHARM,      /* optional jade charm                            */
    ENTITY_KIND_GATE,       /* the exit                                       */
    ENTITY_KIND_GUARD,      /* night watchman (guard.c)                       */
    ENTITY_KIND_BLADE,      /* spinning blade on a straight track             */
    ENTITY_KIND_PROJECTILE, /* arrows and shuriken                            */
    ENTITY_KIND_PARTICLE,
    ENTITY_KIND_COUNT
} entity_kind_t;

typedef enum player_state_e
{
    PLAYER_STATE_ALIVE = 0,
    PLAYER_STATE_DEAD,      /* scattered; the attempt restarts shortly        */
    PLAYER_STATE_EXITING    /* stepping through the open gate                 */
} player_state_t;

typedef enum death_cause_e
{
    DEATH_NONE = 0,
    DEATH_SPIKES,
    DEATH_BLADE,
    DEATH_ARROW,
    DEATH_SHURIKEN,
    DEATH_GUARD
} death_cause_t;

typedef enum projectile_type_e
{
    PROJECTILE_NONE = 0,
    PROJECTILE_ARROW,       /* fired by wall traps, flies straight            */
    PROJECTILE_SHURIKEN     /* thrown by guards at the player                 */
} projectile_type_t;

typedef enum particle_type_e
{
    PARTICLE_DUST = 0,      /* soft puffs from feet, walls and landings       */
    PARTICLE_SPARK,         /* short bright streaks                           */
    PARTICLE_EMBER,         /* rising glowing motes from lanterns             */
    PARTICLE_SCRAP,         /* tumbling cloth from a fallen courier           */
    PARTICLE_SMOKE,         /* expanding, fading puff                         */
    PARTICLE_RING,          /* expanding outline ring                         */
    PARTICLE_DEBRIS,        /* tile chunks from crumbling roofs               */
    PARTICLE_PETAL,         /* blossom petals                                 */
    PARTICLE_STAR,          /* little twinkles (charms, stomps)               */
    PARTICLE_TEXT           /* floating words                                 */
} particle_type_t;

/* ========================================================================== */
/* Flags                                                                      */
/* ========================================================================== */

#define ENTITY_FLAG_NONE             0u
#define ENTITY_FLAG_PENDING_DESTROY  (1u << 0)  /* freed at end of the step   */
#define ENTITY_FLAG_LETHAL           (1u << 1)  /* touching it kills          */
#define ENTITY_FLAG_COLLECTED        (1u << 2)  /* lantern lit / charm taken  */
#define ENTITY_FLAG_GRAVITY          (1u << 3)  /* particle falls             */
#define ENTITY_FLAG_GLOW             (1u << 4)  /* additive glow pass         */
#define ENTITY_FLAG_BEHIND_TILES     (1u << 5)  /* particle drawn under tiles */
#define ENTITY_FLAG_KNOCKED_OUT      (1u << 6)  /* guard was stomped          */

/* ========================================================================== */
/* Handles                                                                    */
/* ========================================================================== */

typedef struct entity_handle_s
{
    int          index;       /* slot in game->entities, -1 = none            */
    unsigned int generation;  /* must match the slot's generation             */
} entity_handle_t;

#define ENTITY_HANDLE_NONE CLITERAL(entity_handle_t){ -1, 0u }

/* ========================================================================== */
/* The fat entity                                                             */
/* ========================================================================== */

typedef struct entity_s
{
    /* ---- Identity ------------------------------------------------------- */
    entity_kind_t kind;
    unsigned int  flags;            /* ENTITY_FLAG_*                          */
    unsigned int  generation;       /* bumped every time the slot is reused   */

    /* ---- Transform ------------------------------------------------------ */
    float x, y;                     /* center, world pixels                   */
    float vx, vy;
    float half_width;               /* axis aligned body box                  */
    float half_height;
    float radius;                   /* circles: blades, pickups               */
    int   facing;                   /* +1 right, -1 left                      */

    /* ---- Movement state (player, see movement.c) ------------------------
     * The solver snapshots exactly these fields (solver.c), so a new field
     * that changes how the player moves must be added there as well. */
    bool  on_ground;
    bool  on_one_way;               /* standing on beams only (can drop)      */
    int   wall_side;                /* -1 wall on the left, +1 right, 0 none  */
    int   wall_lock_side;           /* input toward this side is ignored      */
    int   wall_grace_side;          /* wall just left, still jumpable         */
    bool  jump_rising;              /* ascent from a jump: release cuts it    */
    float coyote_timer;
    float jump_buffer_timer;
    float hook_buffer_timer;
    float wall_lock_timer;
    float wall_grace_timer;
    float drop_timer;               /* ignoring beams after a drop through    */
    int   hook_anchor;              /* level anchor index, -1 = no rope       */
    float rope_length;
    bool  jump_held_last;           /* edge detection for bot input           */
    bool  hook_held_last;

    /* ---- Player --------------------------------------------------------- */
    player_state_t player_state;
    death_cause_t  death_cause;
    float          state_timer;     /* seconds in the current player state    */
    float          run_cycle;       /* advances with distance run             */
    float          squash;          /* > 0 stretched tall, < 0 squashed       */
    float          dust_timer;
    Vector2        scarf[SCARF_POINTS];          /* verlet chain, world px    */
    Vector2        scarf_previous[SCARF_POINTS];

    /* ---- Guard ---------------------------------------------------------- */
    int     brain_index;            /* game->brains slot, -1 = none           */
    float   ai_timer;
    float   ai_memory;              /* keeps "seeing" briefly after LOS ends  */
    bool    ai_sees_player;
    bool    ai_alerted;             /* draws the "!" bubble                   */
    bool    ai_searching;           /* draws the "?" bubble                   */
    Vector2 ai_last_seen;
    float   walk_speed;

    /* ---- Blade ---------------------------------------------------------- */
    bool  axis_vertical;
    float travel_min;               /* track ends along the axis              */
    float travel_max;
    int   travel_direction;

    /* ---- Projectile ----------------------------------------------------- */
    projectile_type_t projectile_type;

    /* ---- Collectibles and gate ------------------------------------------ */
    float collected_time;           /* seconds since lit / taken / opened     */

    /* ---- Particle ------------------------------------------------------- */
    particle_type_t particle_type;
    Color           color;
    float           size;
    float           angle;
    float           spin;
    float           drag;           /* fraction of speed lost per second      */
    float           gravity;
    char            text[PARTICLE_TEXT_LENGTH];

    /* ---- Shared lifetime ------------------------------------------------ */
    float lifetime;                 /* seconds left, 0 = forever              */
    float max_lifetime;

    /* ---- Presentation --------------------------------------------------- */
    float anim_time;                /* free running clock                     */
} entity_t;

/* ========================================================================== */
/* Pool API (entity.c)                                                        */
/* ========================================================================== */

/* Claims a free slot, zeroes it and sets sensible defaults.  Returns NULL
 * when the pool is full (callers treat that as "skip the effect"). */
entity_t *entity_spawn(game_t *game, entity_kind_t kind);

/* Marks the entity for removal at the end of the step.  Safe to call more
 * than once and while iterating. */
void entity_destroy(entity_t *entity);

/* Frees every entity marked for destruction (and its AI brain). */
void entity_flush_destroyed(game_t *game);

/* Frees every entity immediately (stage loads, restarts, title). */
void entity_clear_all(game_t *game);

entity_handle_t entity_get_handle(const game_t *game, const entity_t *entity);
entity_t *entity_from_handle(game_t *game, entity_handle_t handle);

/* True for slots that hold an entity that has not been marked destroyed. */
bool entity_is_live(const entity_t *entity);

bool entity_has_flag(const entity_t *entity, unsigned int flag);

/* The entity's body box in world pixels. */
Rectangle entity_rect(const entity_t *entity);

/* Number of live entities of one kind. */
int entity_count_kind(const game_t *game, entity_kind_t kind);

#endif /* ENTITY_H */
