/*
 * combat.h
 * ----------------------------------------------------------------------------
 * Combat system: the attack table (frame data for every move in the game)
 * and hit resolution.
 *
 * An attack has three phases measured in seconds:
 *
 *     |-- startup --|-- active --|-- recovery --|
 *                    hitbox live
 *
 * Phase lengths are divided by the attacker's attack_speed_scale.  While an
 * attack is active its hitbox is tested against every hurtable entity of
 * another team.  A hitbox is a box in front of the attacker:
 *
 *     forward  reach_min .. reach_max   (x, along facing; both ways if AREA)
 *     depth    |dy| <= depth            (y, floor depth)
 *     height   z_min .. z_max           (z, relative to the attacker's z)
 *
 * and a hurtbox is the target's body: radius on x, height on z.
 *
 * Every hit (from swings, projectiles and flying bodies) goes through
 * combat_deal_hit, which applies damage, hitstun or knockdown, hitstop,
 * effects, sound, meter and score in one place.
 * ----------------------------------------------------------------------------
 */

#ifndef COMBAT_H
#define COMBAT_H

#include <stdbool.h>

#include "entity.h"

/* Which rig pose an attack animates with (see rig.c). */
typedef enum attack_pose_e
{
    POSE_JAB = 0,
    POSE_CROSS,
    POSE_HOOK,
    POSE_KICK,
    POSE_HIGH_KICK,
    POSE_UPPERCUT,
    POSE_SPIN,
    POSE_SLAM,
    POSE_THROW,
    POSE_CHARGE,
    POSE_JUMP_KICK,
    POSE_DIVE_KICK,
    POSE_SLASH,
    POSE_SWING,
    POSE_TAUNT,
    POSE_SKATE
} attack_pose_t;

#define ATTACK_FLAG_NONE           0u
#define ATTACK_FLAG_KNOCKDOWN      (1u << 0)  /* sends the target flying     */
#define ATTACK_FLAG_AREA           (1u << 1)  /* hits on both sides          */
#define ATTACK_FLAG_AIR            (1u << 2)  /* ends when the user lands    */
#define ATTACK_FLAG_SUPER_ARMOR    (1u << 3)  /* hits do not interrupt it    */
#define ATTACK_FLAG_INVULNERABLE   (1u << 4)  /* cannot be hit until recovery*/
#define ATTACK_FLAG_MULTI_HIT      (1u << 5)  /* rehits every rehit_interval */
#define ATTACK_FLAG_HEAVY          (1u << 6)  /* big hitstop, shake, sound   */
#define ATTACK_FLAG_STOP_ON_HIT    (1u << 7)  /* lunge ends on first hit     */
#define ATTACK_FLAG_SPECIAL        (1u << 8)  /* costs meter (players)       */

typedef struct attack_def_s
{
    const char       *name;
    attack_pose_t     pose;
    float             startup;
    float             active;
    float             recovery;
    float             reach_min;
    float             reach_max;        /* <= 0 means no hitbox at all        */
    float             depth;
    float             z_min;
    float             z_max;
    int               damage;
    float             knockback;        /* horizontal speed given to target   */
    float             launch;           /* vertical speed on knockdown        */
    float             hitstun;
    float             hitstop;
    float             lunge;            /* forward speed while active         */
    float             rise;             /* vertical speed at active start     */
    float             rehit_interval;   /* MULTI_HIT only                     */
    float             meter_gain;       /* special meter per hit (players)    */
    attack_id_t       chain_next;       /* next attack in a combo string      */
    projectile_type_t projectile;       /* released when active starts        */
    unsigned int      flags;            /* ATTACK_FLAG_*                      */
} attack_def_t;

typedef enum attack_phase_e
{
    ATTACK_PHASE_STARTUP = 0,
    ATTACK_PHASE_ACTIVE,
    ATTACK_PHASE_RECOVERY,
    ATTACK_PHASE_DONE
} attack_phase_t;

/* Everything needed to apply one hit, whatever caused it. */
typedef struct hit_desc_s
{
    entity_t *source;      /* fighter credited with the hit, may be NULL     */
    int       damage;
    float     knockback;
    float     launch;
    float     hitstun;
    float     hitstop;
    int       direction;   /* +1 pushes right, -1 pushes left                */
    bool      knockdown;
    bool      heavy;
    float     meter_gain;
} hit_desc_t;

const attack_def_t *combat_get_attack(attack_id_t attack);

/* Phase of the entity's current attack; progress is 0..1 within the phase. */
attack_phase_t combat_get_phase(const entity_t *entity, float *out_progress);

/* Total length of an attack for this entity, in seconds. */
float combat_attack_duration(const entity_t *entity, attack_id_t attack);

/* How far in front of itself `entity` can hit with `attack`, including the
 * distance its lunge covers.  Used by the AI to decide when to swing. */
float combat_attack_range(const entity_t *entity, attack_id_t attack);

/* True when the entity can currently be hit at all. */
bool combat_is_hittable(const entity_t *entity);

/* Applies a hit.  Returns false when the target was not hittable. */
bool combat_deal_hit(game_t *game, entity_t *target, const hit_desc_t *hit);

/* Tests every active hitbox and flying body against hurtboxes. */
void combat_update(game_t *game, float delta_seconds);

#endif /* COMBAT_H */
