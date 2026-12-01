/*
 * entity.h
 * ----------------------------------------------------------------------------
 * The FAT entity.
 *
 * Every dynamic object in a race (the six riders and every particle) is the
 * same struct: entity_t.  Each entity carries every field any kind of
 * entity could need, and `kind` + `flags` say which of them matter.
 * Systems loop over the one fixed array and act on the entities they care
 * about.
 *
 * The track itself is not made of entities: it lives in track_state_t,
 * because the bike physics and the AI query it constantly and it never
 * moves.
 *
 * The one exception to "everything inline" is the behavior tree actor that
 * drives a rival.  It is ~5 KB, so riders borrow one from a small pool in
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
    ENTITY_KIND_RIDER,      /* the player or a rival, bike and all            */
    ENTITY_KIND_PARTICLE,
    ENTITY_KIND_COUNT
} entity_kind_t;

/* How the last landing went (bike.c rates it). */
typedef enum landing_e
{
    LANDING_NONE = 0,
    LANDING_HOP,            /* too short a flight to rate                     */
    LANDING_PERFECT,        /* wheels matched the slope: speed and cooling    */
    LANDING_CLEAN,
    LANDING_ROUGH           /* bad angle or a hard impact: big speed loss     */
} landing_t;

typedef enum crash_cause_e
{
    CRASH_NONE = 0,
    CRASH_LANDING,          /* came down at a hopeless angle                  */
    CRASH_CASED,            /* ran or landed into a face too steep to ride    */
    CRASH_LOOPED,           /* wheelie went past the balance point            */
    CRASH_BALE,             /* rode into a hay bale                           */
    CRASH_RIDER             /* rear ended another bike                        */
} crash_cause_t;

typedef enum particle_type_e
{
    PARTICLE_CLOD = 0,      /* dirt thrown by the rear wheel                  */
    PARTICLE_DUST,          /* soft expanding puff                            */
    PARTICLE_DROP,          /* water or mud droplet                           */
    PARTICLE_SMOKE,         /* rising, growing, fading                        */
    PARTICLE_SPARK,         /* short bright streak                            */
    PARTICLE_DEBRIS,        /* tumbling bike part                             */
    PARTICLE_STRAW,         /* bits of a burst bale                           */
    PARTICLE_CONFETTI,
    PARTICLE_TEXT           /* floating words                                 */
} particle_type_t;

/* ========================================================================== */
/* Flags                                                                      */
/* ========================================================================== */

#define ENTITY_FLAG_NONE             0u
#define ENTITY_FLAG_PENDING_DESTROY  (1u << 0)  /* freed at end of the step   */
#define ENTITY_FLAG_PLAYER           (1u << 1)  /* the human's rider          */
#define ENTITY_FLAG_AUTOPILOT        (1u << 2)  /* the AI rides for the player */
#define ENTITY_FLAG_FINISHED         (1u << 3)  /* crossed the final line     */
#define ENTITY_FLAG_GRAVITY          (1u << 4)  /* particle falls and lands   */
#define ENTITY_FLAG_GLOW             (1u << 5)  /* particle drawn additive    */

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

    /* ---- Transform (see config.h for the axes) -------------------------- */
    float x, z, h;
    float vx, vz, vh;               /* particles; riders use speed and vh     */

    /* ---- Bike physics (bike.c) ------------------------------------------
     * The AI copies the whole entity to try speed plans ahead of time, so
     * everything bike_step reads or writes must live in these fields. */
    float         speed;            /* forward, px/s                          */
    float         pitch;            /* radians, positive = nose up            */
    float         pitch_rate;
    float         wheelie;          /* radians above the slope (ground only)  */
    float         heat;             /* 0 cool .. 1 overheated                 */
    float         engine_power;     /* top speed multiplier (rivals vary)     */
    int           lane;             /* lane whose surface is under the wheels */
    int           lane_target;      /* lane being moved toward                */
    int           lane_from;        /* where a lane change started            */
    bool          on_ground;
    float         air_time;
    float         bobble_timer;     /* shaken after a rough landing           */
    float         stall_timer;      /* engine cut out from overheating        */
    float         crash_timer;      /* > 0 while down                         */
    float         ghost_timer;      /* > 0 after remounting: no contact       */
    float         landing_x;        /* predicted at take off                  */
    float         landing_angle;
    float         landing_time;
    landing_t     last_landing;
    crash_cause_t crash_cause;

    /* ---- Controls applied this step ------------------------------------- */
    bool  ctl_throttle;
    bool  ctl_turbo;
    float ctl_lean;                 /* -1 lean back .. +1 lean forward        */
    int   ctl_lane;                 /* -1 toward the far lane, +1 near        */

    /* ---- Rider and race ------------------------------------------------- */
    int   roster_id;                /* who this is (roster.c)                 */
    int   grid_slot;                /* index in race->riders                  */
    int   laps_done;
    float lap_start;                /* race clock when the lap began          */
    float last_lap;
    float best_lap;                 /* 0 = none yet                           */
    float finish_time;
    int   place;                    /* current position, 1 = leading          */
    int   crashes;
    int   perfects;
    int   roughs;

    /* ---- AI (rival.c) --------------------------------------------------- */
    int   brain_index;              /* game->brains slot, -1 = none           */
    int   ai_policy;                /* speed plan for the next jump           */
    float ai_plan_timer;
    float ai_lane_timer;
    float ai_aim_error;             /* radians added to the landing target    */
    bool  ai_cooling;               /* backing off until the engine cools     */
    bool  ai_skimming;              /* holding a wheelie over rough ground    */
    float ai_timer;

    /* ---- Crash presentation (rider.c) ----------------------------------- */
    float wreck_x, wreck_h, wreck_vx, wreck_vh, wreck_angle, wreck_spin;
    float body_x, body_h, body_vx, body_vh, body_angle, body_spin;

    /* ---- Presentation --------------------------------------------------- */
    float wheel_angle;
    float anim_time;
    float roost_timer;
    float exhaust_timer;
    float lean_pose;                /* smoothed lean for the rider's body     */
    float suspension;               /* > 0 compressed                         */
    float bump_timer;               /* cooldown for contact feedback          */
    float blocked_timer;            /* lane change refused: arrow blinks      */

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

/* Frees every entity immediately (race loads, title). */
void entity_clear_all(game_t *game);

entity_handle_t entity_get_handle(const game_t *game, const entity_t *entity);
entity_t *entity_from_handle(game_t *game, entity_handle_t handle);
const entity_t *entity_from_handle_const(const game_t *game, entity_handle_t handle);

/* True for slots that hold an entity that has not been marked destroyed. */
bool entity_is_live(const entity_t *entity);

bool entity_has_flag(const entity_t *entity, unsigned int flag);

/* Number of live entities of one kind. */
int entity_count_kind(const game_t *game, entity_kind_t kind);

#endif /* ENTITY_H */
