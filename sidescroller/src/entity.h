/*
 * entity.h
 * ----------------------------------------------------------------------------
 * The FAT entity.
 *
 * Every object in the world (players, enemies, projectiles, pickups,
 * breakable props and particles) is the same struct: entity_t.  Instead of
 * an inheritance tree or a component database, each entity carries every
 * field any kind of entity could need, and the `kind` + `flags` fields say
 * which of them matter.  Systems simply loop over the one fixed array and
 * act on the entities whose flags they care about.
 *
 * Why a fat struct
 *   - One array, one allocator, one handle type, one save/debug path.
 *   - Any system can touch any entity without casts or lookups.
 *   - Turning a behavior on for a new kind of thing is setting a flag
 *     (e.g. give a prop ENTITY_FLAG_GRAVITY and it falls).
 *   - The cost is memory (every entity pays for every field); at
 *     MAX_ENTITIES = 768 that is well under a megabyte, which is nothing.
 *
 * The one exception is the behavior tree actor that drives enemy AI.  It is
 * ~5 KB, so enemies borrow one from a small pool in game_t
 * (game->brains) and store its index in `brain_index`.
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
    ENTITY_KIND_ENEMY,
    ENTITY_KIND_PROJECTILE,
    ENTITY_KIND_PICKUP,
    ENTITY_KIND_PROP,
    ENTITY_KIND_PARTICLE,
    ENTITY_KIND_COUNT
} entity_kind_t;

typedef enum team_e
{
    TEAM_NEUTRAL = 0,       /* props: anyone may break them                   */
    TEAM_PLAYERS,
    TEAM_ENEMIES
} team_t;

/* States of the shared fighter state machine (players and enemies). */
typedef enum fighter_state_e
{
    FIGHTER_STATE_IDLE = 0,
    FIGHTER_STATE_WALK,
    FIGHTER_STATE_RUN,
    FIGHTER_STATE_JUMP,     /* voluntary airborne                             */
    FIGHTER_STATE_ATTACK,   /* ground or air attack, see attack_id            */
    FIGHTER_STATE_HURT,     /* grounded hitstun                               */
    FIGHTER_STATE_KNOCKED,  /* launched / falling after a knockdown hit       */
    FIGHTER_STATE_DOWN,     /* lying on the floor                             */
    FIGHTER_STATE_GETUP,
    FIGHTER_STATE_DODGE,
    FIGHTER_STATE_DEAD,     /* lying on the floor for good                    */
    FIGHTER_STATE_DROP_IN,  /* falling into the stage (respawn, ambush)       */
    FIGHTER_STATE_COUNT
} fighter_state_t;

/* Playable characters (see roster.c). */
typedef enum fighter_id_e
{
    FIGHTER_ROOK = 0,       /* balanced street boxer                          */
    FIGHTER_VEX,            /* fast kickboxer                                 */
    FIGHTER_BRAM,           /* slow, heavy dock worker                        */
    FIGHTER_JUNO,           /* long legged roller derby jammer                */
    FIGHTER_COUNT
} fighter_id_t;

/* Enemy archetypes (see roster.c). */
typedef enum enemy_type_e
{
    ENEMY_PUNK = 0,         /* basic melee grunt                              */
    ENEMY_SLASHER,          /* fast lunging knife thug                        */
    ENEMY_TOSSER,           /* keeps distance and throws bottles              */
    ENEMY_BRUTE,            /* armored heavy with a charge                    */
    ENEMY_BOSS_DOCKS,       /* stage 1 boss                                   */
    ENEMY_BOSS_MARKET,      /* stage 2 boss                                   */
    ENEMY_BOSS_KINGPIN,     /* stage 3 boss                                   */
    ENEMY_TYPE_COUNT
} enemy_type_t;

/* Every attack in the game, players and enemies alike (see combat.c). */
typedef enum attack_id_e
{
    ATTACK_NONE = 0,

    /* Shared player moveset. */
    ATTACK_JAB_1,
    ATTACK_JAB_2,
    ATTACK_JAB_3,
    ATTACK_FINISHER,
    ATTACK_DASH,
    ATTACK_JUMP_KICK,
    ATTACK_DIVE_KICK,

    /* Player specials, one per fighter. */
    ATTACK_SPECIAL_RISING_HOOK,
    ATTACK_SPECIAL_CYCLONE,
    ATTACK_SPECIAL_GROUND_POUND,
    ATTACK_SPECIAL_SKATE_RUSH,

    /* Enemies. */
    ATTACK_PUNK_JAB,
    ATTACK_PUNK_HOOK,
    ATTACK_SLASHER_LUNGE,
    ATTACK_TOSSER_THROW,
    ATTACK_BRUTE_HAYMAKER,
    ATTACK_BRUTE_CHARGE,
    ATTACK_BOSS_SWING,
    ATTACK_BOSS_SLAM,
    ATTACK_BOSS_CHARGE,
    ATTACK_BOSS_FLURRY,
    ATTACK_BOSS_TAUNT,

    ATTACK_COUNT
} attack_id_t;

typedef enum projectile_type_e
{
    PROJECTILE_NONE = 0,
    PROJECTILE_BOTTLE,      /* lobbed, shatters on the floor                  */
    PROJECTILE_SHOCKWAVE    /* rolls along the floor                          */
} projectile_type_t;

typedef enum pickup_type_e
{
    PICKUP_NONE = 0,
    PICKUP_SODA,            /* small heal                                     */
    PICKUP_NOODLES,         /* big heal                                       */
    PICKUP_FEAST,           /* full heal                                      */
    PICKUP_COIN,            /* score                                          */
    PICKUP_BATTERY,         /* one special meter bar                          */
    PICKUP_EXTRA_LIFE,
    PICKUP_TYPE_COUNT
} pickup_type_t;

typedef enum prop_type_e
{
    PROP_CRATE = 0,
    PROP_BARREL,
    PROP_TRASH_CAN,
    PROP_TYPE_COUNT
} prop_type_t;

typedef enum particle_type_e
{
    PARTICLE_SPARK = 0,     /* hit spark streaks                              */
    PARTICLE_RING,          /* expanding impact ring                          */
    PARTICLE_DUST,          /* soft puffs from feet and landings              */
    PARTICLE_DEBRIS,        /* tumbling chunks from broken props              */
    PARTICLE_SHARD,         /* glass from bottles                             */
    PARTICLE_TEXT           /* floating score / pickup text                   */
} particle_type_t;

/* ========================================================================== */
/* Flags                                                                      */
/* ========================================================================== */

#define ENTITY_FLAG_NONE             0u
#define ENTITY_FLAG_FIGHTER          (1u << 0)  /* runs the fighter state     */
                                                /* machine (fighter.c)        */
#define ENTITY_FLAG_HURTABLE         (1u << 1)  /* can receive hits           */
#define ENTITY_FLAG_GRAVITY          (1u << 2)  /* falls when z > 0           */
#define ENTITY_FLAG_SHADOW           (1u << 3)  /* draws a floor shadow       */
#define ENTITY_FLAG_CLAMP_TO_FLOOR   (1u << 4)  /* y kept inside floor band   */
#define ENTITY_FLAG_CLAMP_TO_SCREEN  (1u << 5)  /* x kept inside the camera   */
#define ENTITY_FLAG_BOSS             (1u << 6)
#define ENTITY_FLAG_WAVE_MEMBER      (1u << 7)  /* counts toward wave clear   */
#define ENTITY_FLAG_SEPARATE         (1u << 8)  /* spreads out from others    */
#define ENTITY_FLAG_PENDING_DESTROY  (1u << 9)  /* freed at end of the step   */
#define ENTITY_FLAG_FRICTION         (1u << 10) /* slows down on the floor    */
#define ENTITY_FLAG_FLYING_BODY      (1u << 11) /* knocked body that can hit  */
                                                /* its own teammates          */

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
    team_t        team;

    /* ---- Transform and physics (2.5D, see config.h) --------------------- */
    float x, y, z;                  /* stage position, floor depth, height    */
    float vx, vy, vz;
    float radius;                   /* half width on the floor plane          */
    float height;                   /* hurtbox height                         */
    float scale;                    /* drawing and hitbox scale               */
    float bounce;                   /* fraction of fall speed kept on landing */
    float gravity_scale;            /* multiplies GRAVITY                     */
    int   facing;                   /* +1 right, -1 left                      */
    bool  on_ground;
    bool  just_landed;              /* set by physics for one step            */
    float landing_speed;            /* fall speed at the last landing         */

    /* ---- Fighter (players and enemies) ---------------------------------- */
    fighter_state_t state;
    float           state_time;     /* seconds spent in the current state     */
    fighter_id_t    fighter_id;     /* players only                           */
    enemy_type_t    enemy_type;     /* enemies only                           */
    int   health;
    int   max_health;
    float walk_speed;
    float run_speed;
    float depth_speed;
    float jump_speed;
    float damage_scale;             /* multiplies attack damage               */
    float reach_scale;              /* multiplies attack reach                */
    float attack_speed_scale;       /* > 1 means faster attacks               */
    float invulnerable_time;
    float hit_flash_time;
    float hitstop_time;             /* frozen while > 0 (impact pause)        */
    float hitstun_time;
    float dodge_cooldown;
    int   juggle_count;
    bool  has_bounced;              /* knockdown floor bump already happened  */
    entity_handle_t last_attacker;

    /* Attack in progress (FIGHTER_STATE_ATTACK). */
    attack_id_t     attack_id;
    entity_handle_t hit_targets[MAX_HIT_TARGETS];
    int             hit_target_count;
    float           rehit_timer;    /* multi hit attacks clear the list       */
    bool            attack_connected;
    bool            attack_spawned; /* projectile / effect already released   */

    /* ---- Intent: what the controller wants this step -------------------
     * Players fill these from input (player.c), enemies from AI (ai.c).
     * The fighter state machine only ever reads intent, so both sides
     * move and attack through exactly the same code. */
    float       intent_move_x;      /* -1 .. 1                                */
    float       intent_move_y;      /* -1 .. 1 (positive = toward camera)     */
    bool        intent_run;
    int         intent_face;        /* -1, 0, +1: turn without moving         */
    float       intent_attack_buffer;
    float       intent_jump_buffer;
    float       intent_special_buffer;
    float       intent_dodge_buffer;
    attack_id_t intent_forced_attack; /* AI: start exactly this attack        */

    /* ---- Player --------------------------------------------------------- */
    int   player_index;             /* slot in game->players                  */
    float special_meter;            /* 0 .. SPECIAL_METER_MAX                 */
    int   combo_count;
    float combo_timer;

    /* ---- Enemy AI ------------------------------------------------------- */
    int             brain_index;    /* game->brains slot, -1 = none           */
    entity_handle_t ai_target;
    float           ai_timer;
    float           ai_retarget_timer;
    float           ai_goal_x;
    float           ai_goal_y;
    int             ai_slot;        /* spreads enemies around a target        */
    int             ai_summons_used;
    bool            ai_has_token;   /* allowed to close in and attack         */
    bool            ai_entering;    /* still walking onto the screen          */
    bool            ai_attack_started;
    bool            ai_chain_wanted;
    float           ai_cooldown_melee;  /* per enemy move cooldowns; the     */
    float           ai_cooldown_charge; /* lengths come from the roster      */
    float           ai_cooldown_slam;
    float           ai_cooldown_ranged;
    int             score_value;
    float           death_timer;

    /* ---- Projectile ----------------------------------------------------- */
    projectile_type_t projectile_type;
    entity_handle_t   owner;
    int               damage;

    /* ---- Pickup --------------------------------------------------------- */
    pickup_type_t pickup_type;

    /* ---- Prop ----------------------------------------------------------- */
    prop_type_t   prop_type;
    pickup_type_t prop_contents;    /* dropped when broken                    */

    /* ---- Particle ------------------------------------------------------- */
    particle_type_t particle_type;
    Color           color;
    float           size;
    float           angle;
    float           spin;
    char            text[PARTICLE_TEXT_LENGTH];

    /* ---- Shared lifetime (projectiles, pickups, particles) -------------- */
    float lifetime;                 /* seconds left, 0 = forever              */
    float max_lifetime;

    /* ---- Presentation --------------------------------------------------- */
    float anim_time;                /* free running clock for idle motion     */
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

/* Frees every entity immediately (stage changes, return to title). */
void entity_clear_all(game_t *game);

entity_handle_t entity_get_handle(const game_t *game, const entity_t *entity);
entity_t *entity_from_handle(game_t *game, entity_handle_t handle);

/* True for slots that hold an entity that has not been marked destroyed. */
bool entity_is_live(const entity_t *entity);

bool entity_has_flag(const entity_t *entity, unsigned int flag);

/* Counts live enemies that belong to the current wave. */
int entity_count_wave_enemies(const game_t *game);

#endif /* ENTITY_H */
