/*
 * entity.h
 * ----------------------------------------------------------------------------
 * The FAT entity.
 *
 * Every dynamic object in Port Calder (the player, every pedestrian, gang
 * member and police officer, every car, pickup, grenade and particle) is the
 * same struct: entity_t.  Each entity carries every field any kind of
 * entity could need, and `kind` + `flags` say which of them matter.
 * Systems loop over the one fixed array and act on the entities they care
 * about.
 *
 * The city itself is not made of entities: it lives in city_t (city.h),
 * because collision, navigation and rendering query it constantly and it
 * never moves.
 *
 * The one exception to "everything inline" is the behavior tree actor that
 * drives an AI person.  It is ~5 KB, so people borrow one from a pool in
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
    ENTITY_KIND_HUMAN,      /* player, civilian, gang member, police officer  */
    ENTITY_KIND_VEHICLE,
    ENTITY_KIND_PICKUP,
    ENTITY_KIND_PROJECTILE, /* a thrown grenade                               */
    ENTITY_KIND_PARTICLE,
    ENTITY_KIND_COUNT
} entity_kind_t;

/* Who a person works for.  Civilians are FACTION_NONE. */
typedef enum faction_e
{
    FACTION_NONE = 0,
    FACTION_PLAYER,
    FACTION_POLICE,
    FACTION_TIDEWATER,      /* Tidewater Kings: the docks                     */
    FACTION_CINDER,         /* Cinder Crew: the foundry                       */
    FACTION_VELVET,         /* Velvet Syndicate: downtown                     */
    FACTION_COUNT
} faction_t;

typedef enum human_state_e
{
    HUMAN_STATE_ACTIVE = 0, /* on foot and in control                         */
    HUMAN_STATE_KNOCKED,    /* sent flying by a car or a blast                */
    HUMAN_STATE_DEAD,
    HUMAN_STATE_IN_VEHICLE  /* hidden; rides along with `vehicle`             */
} human_state_t;

typedef enum weapon_id_e
{
    WEAPON_NONE = 0,        /* unarmed                                        */
    WEAPON_PISTOL,
    WEAPON_SMG,
    WEAPON_SHOTGUN,
    WEAPON_RIFLE,
    WEAPON_GRENADE,
    WEAPON_COUNT
} weapon_id_t;

typedef enum vehicle_model_e
{
    VEHICLE_COMPACT = 0,
    VEHICLE_SEDAN,
    VEHICLE_TAXI,
    VEHICLE_SPORTS,
    VEHICLE_VAN,
    VEHICLE_TRUCK,
    VEHICLE_POLICE,
    VEHICLE_COUNT
} vehicle_model_t;

/* What is steering a vehicle that the player is not driving. */
typedef enum drive_mode_e
{
    DRIVE_NONE = 0,         /* parked, abandoned or wrecked                   */
    DRIVE_TRAFFIC,          /* wander the road grid obeying lanes             */
    DRIVE_CHASE,            /* route to a target, then ram it                 */
    DRIVE_RESPOND,          /* route to a point, stop and unload              */
    DRIVE_FLEE,             /* traffic, but fast and reckless                 */
    DRIVE_ROUTE             /* follow a fixed node route (bots, vans)         */
} drive_mode_t;

typedef enum pickup_kind_e
{
    PICKUP_CASH = 0,
    PICKUP_AMMO,            /* ammo for `pickup_weapon`                       */
    PICKUP_WEAPON,          /* the weapon itself plus a magazine or two       */
    PICKUP_HEALTH,
    PICKUP_ARMOR
} pickup_kind_t;

typedef enum particle_type_e
{
    PARTICLE_SPARK = 0,     /* bright streak, falls                           */
    PARTICLE_SMOKE,         /* rising, growing, fading                        */
    PARTICLE_DUST,          /* bullet impact puff                             */
    PARTICLE_HIT,           /* red puff when a person is hit                  */
    PARTICLE_FIRE,          /* additive flame                                 */
    PARTICLE_DEBRIS,        /* tumbling chunk                                 */
    PARTICLE_GLASS,
    PARTICLE_SHELL,         /* ejected casing                                 */
    PARTICLE_TRACER,        /* line from `position` to `end`                  */
    PARTICLE_FLASH,         /* muzzle flash / explosion core billboard        */
    PARTICLE_RING,          /* expanding ground ring (explosions, markers)    */
    PARTICLE_TEXT           /* floating words (cash, headshots)               */
} particle_type_t;

/* ========================================================================== */
/* Flags                                                                      */
/* ========================================================================== */

#define ENTITY_FLAG_NONE             0u
#define ENTITY_FLAG_PENDING_DESTROY  (1u << 0)  /* freed at end of the step   */
#define ENTITY_FLAG_PLAYER           (1u << 1)  /* the human's character       */
#define ENTITY_FLAG_MISSION          (1u << 2)  /* owned by a mission: the
                                                   crowd and traffic managers
                                                   never despawn it           */
#define ENTITY_FLAG_HOSTILE          (1u << 3)  /* attacks the player on sight */
#define ENTITY_FLAG_BOSS             (1u << 4)  /* named target, big health   */
#define ENTITY_FLAG_ARMORED          (1u << 5)  /* takes reduced damage       */
#define ENTITY_FLAG_GRAVITY          (1u << 6)  /* particle falls and bounces */
#define ENTITY_FLAG_GLOW             (1u << 7)  /* particle drawn additive    */
#define ENTITY_FLAG_WRECKED          (1u << 8)  /* burned out vehicle         */
#define ENTITY_FLAG_PARKED           (1u << 9)  /* spawned at a parking spot  */
#define ENTITY_FLAG_HIDEOUT          (1u << 10) /* guards a gang hideout      */
#define ENTITY_FLAG_GOD              (1u << 11) /* takes no damage (verify)   */
#define ENTITY_FLAG_AUTOPILOT        (1u << 12) /* the bot plays the player   */
#define ENTITY_FLAG_LOCKED           (1u << 13) /* the player cannot enter it */
#define ENTITY_FLAG_SIREN            (1u << 14) /* lights and siren on        */
#define ENTITY_FLAG_WALKER           (1u << 15) /* ambient gang foot patrol   */
#define ENTITY_FLAG_CONTACT          (1u << 16) /* Ines or Teo: stands at their
                                                   spot, no brain             */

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
    Vector3 position;               /* feet (people) or ground center (cars)  */
    Vector3 velocity;
    float   yaw;                    /* see config.h for the convention        */
    Vector3 prev_position;          /* at the start of the step (rendering
                                       interpolates between the two)          */
    float   prev_yaw;

    /* ---- Health (people and vehicles) ----------------------------------- */
    float           health;
    float           max_health;
    float           armor;
    faction_t       faction;
    float           hit_flash;      /* > 0 just after taking damage           */
    entity_handle_t last_attacker;
    int             group;          /* mission / hideout group id, 0 = none   */

    /* ---- Person: body ---------------------------------------------------- */
    human_state_t state;
    bool          on_ground;
    bool          crouching;
    bool          aiming;
    bool          sprinting;
    float         move_speed;       /* horizontal speed, for animation        */
    float         anim_phase;       /* walk cycle, radians                    */
    float         aim_pitch;        /* where the arms point, radians          */
    float         knock_timer;      /* > 0 while knocked down                 */
    float         fall_angle;       /* 0 standing .. pi/2 flat on the ground  */
    float         fall_yaw;         /* direction the body is falling          */
    float         death_timer;      /* seconds since death                    */
    Color         skin;
    Color         shirt;
    Color         pants;
    Color         hair;
    int           outfit;           /* 0 plain, 1 jacket, 2 cap, 3 bandana... */

    /* ---- Person: controls (written by player.c / ai.c, read by human.c) - */
    Vector2 ctl_move;               /* world XZ direction, length 0..1        */
    float   ctl_speed;              /* desired speed at full ctl_move, m/s    */
    float   ctl_face_yaw;           /* desired facing                         */
    bool    ctl_face_now;           /* snap to ctl_face_yaw (aiming)          */
    bool    ctl_jump;
    bool    ctl_crouch;
    bool    ctl_fire;
    bool    ctl_fire_pressed;       /* edge, for semi automatic weapons       */
    Vector3 ctl_aim_point;          /* what the weapon is pointed at          */

    /* ---- Person: weapons (weapon.c) -------------------------------------
     * Everyone keeps per weapon magazine and reserve counts; NPCs simply
     * own one weapon with infinite reserve. */
    weapon_id_t weapon;
    bool        owned[WEAPON_COUNT];
    int         mag[WEAPON_COUNT];
    int         reserve[WEAPON_COUNT];
    float       fire_cooldown;
    float       reload_timer;       /* > 0 while reloading                    */
    float       spread;             /* current bloom, radians                 */
    float       muzzle_timer;       /* > 0: draw the muzzle flash             */
    float       recoil;             /* visual kick of the arms                */
    bool        infinite_ammo;

    /* ---- Person <-> vehicle --------------------------------------------- */
    entity_handle_t vehicle;        /* car this person is in                  */
    int             seat;           /* 0 driver, 1.. passengers               */

    /* ---- Person: AI (ai.c, crowd.c) ------------------------------------- */
    int             brain_index;    /* game->brains slot, -1 = none           */
    entity_handle_t target;
    bool            target_visible;
    float           target_unseen;  /* seconds since the target was seen      */
    Vector3         target_last_known;
    float           reaction_timer; /* must reach 0 before the first shot     */
    float           think_timer;
    float           alert_timer;    /* > 0 investigating a noise              */
    Vector3         alert_position;
    Vector3         danger_position;/* what civilians run from                */
    Vector3         home;           /* guard post / hideout center            */
    float           home_radius;
    float           accuracy;       /* 1 = average, higher is better          */
    float           aggression;     /* 0 cautious .. 1 reckless               */
    Vector3         move_goal;
    Vector3         path[MAX_PATH_POINTS];
    int             path_count;
    int             path_index;
    float           repath_timer;
    Vector3         path_goal;      /* goal the current path was built for    */
    Vector3         cover_point;
    int             cover_box;      /* city box index, -1 = none              */
    bool            in_cover;
    float           cover_timer;
    Vector3         cover_normal;   /* player cover: out of the face we hug   */
    float           peek_timer;
    float           strafe_timer;
    float           strafe_dir;
    float           burst_timer;    /* > 0 firing, < 0 pausing                */
    float           idle_timer;
    float           bark_timer;
    float           blocked_timer;  /* trying to walk but not moving          */
    float           avoid_side;     /* which way to step round cars (+-1)    */
    int             walk_block;     /* sidewalk loop: block index             */
    int             walk_corner;    /* next corner 0..3                       */
    int             walk_dir;       /* +1 clockwise, -1 counter clockwise     */

    /* ---- Vehicle --------------------------------------------------------- */
    vehicle_model_t model;
    Color           paint;
    float           steer;          /* -1 .. 1 smoothed wheel position        */
    float           yaw_rate;
    float           forward_speed;  /* signed, m/s                            */
    float           ctl_throttle;   /* -1 reverse .. 1                        */
    float           ctl_brake;      /* 0 .. 1                                 */
    float           ctl_steer;      /* -1 left .. 1 right                     */
    bool            ctl_handbrake;
    float           wheel_spin;
    float           body_pitch;     /* visual squat / dive                    */
    float           body_roll;
    float           burn_timer;     /* > 0 burning, explodes at 0             */
    float           wreck_timer;
    float           horn_timer;
    float           siren_phase;
    float           impact_cooldown;
    entity_handle_t occupants[MAX_SEATS + 1];   /* [0] is the driver          */

    /* ---- Vehicle: driver AI (traffic.c) --------------------------------- */
    drive_mode_t    drive_mode;
    int             route_from;     /* road node behind                       */
    int             route_to;       /* road node ahead                        */
    int             route_next;     /* road node after route_to               */
    int             route[MAX_ROUTE_NODES];
    int             route_count;
    int             route_index;
    float           route_timer;    /* re-plan countdown                      */
    Vector3         drive_goal;
    float           stuck_timer;
    float           reverse_timer;
    float           cruise_speed;
    int             district_lock;  /* -1 = any, else stay in this district   */
    int             parking_slot;   /* city marker index, -1 = none           */

    /* ---- Pickup ---------------------------------------------------------- */
    pickup_kind_t pickup_kind;
    weapon_id_t   pickup_weapon;
    int           pickup_amount;

    /* ---- Projectile ------------------------------------------------------ */
    float           fuse;
    entity_handle_t owner;

    /* ---- Particle -------------------------------------------------------- */
    particle_type_t particle_type;
    Color           color;
    float           size;
    float           size_growth;    /* per second                             */
    Vector3         end;            /* tracers                                */
    float           drag;           /* fraction of speed lost per second      */
    float           gravity;
    float           angle;
    float           spin;
    char            text[PARTICLE_TEXT_LENGTH];

    /* ---- Shared lifetime ------------------------------------------------- */
    float lifetime;                 /* seconds left, 0 = forever              */
    float max_lifetime;
    float age;                      /* seconds since spawn                    */
} entity_t;

/* ========================================================================== */
/* Pool API (entity.c)                                                        */
/* ========================================================================== */

/* Claims a free slot, zeroes it and sets sensible defaults.  Returns NULL
 * when the pool is full (callers treat that as "skip it"). */
entity_t *entity_spawn(game_t *game, entity_kind_t kind);

/* Marks the entity for removal at the end of the step.  Safe to call more
 * than once and while iterating. */
void entity_destroy(entity_t *entity);

/* Frees every entity marked for destruction (and its AI brain). */
void entity_flush_destroyed(game_t *game);

/* Frees every entity immediately (new game, title screen). */
void entity_clear_all(game_t *game);

entity_handle_t entity_get_handle(const game_t *game, const entity_t *entity);
entity_t *entity_from_handle(game_t *game, entity_handle_t handle);
const entity_t *entity_from_handle_const(const game_t *game, entity_handle_t handle);
bool entity_handle_equals(entity_handle_t a, entity_handle_t b);

/* True for slots that hold an entity that has not been marked destroyed. */
bool entity_is_live(const entity_t *entity);
bool entity_has_flag(const entity_t *entity, unsigned int flag);

/* Number of live entities of one kind. */
int entity_count_kind(const game_t *game, entity_kind_t kind);

/* Claims a behavior tree actor from the pool for this entity; false when
 * the pool is empty. */
bool entity_attach_brain(game_t *game, entity_t *entity);

/* Rendering position: interpolated between the last two steps. */
Vector3 entity_lerp_position(const entity_t *entity, float alpha);
float entity_lerp_yaw(const entity_t *entity, float alpha);

/* Direction helpers for the yaw convention in config.h. */
Vector3 yaw_forward(float yaw);
Vector3 yaw_right(float yaw);
float yaw_from_direction(float x, float z);
float wrap_angle(float angle);

#endif /* ENTITY_H */
