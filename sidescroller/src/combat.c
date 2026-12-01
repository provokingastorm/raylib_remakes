/*
 * combat.c
 * ----------------------------------------------------------------------------
 * Attack table and hit resolution (see combat.h for the hitbox model).
 * ----------------------------------------------------------------------------
 */

#include "combat.h"

#include <math.h>
#include <stddef.h>

#include "audio.h"
#include "camera.h"
#include "fighter.h"
#include "game.h"
#include "items.h"
#include "particles.h"
#include "player.h"
#include "roster.h"

/* ========================================================================== */
/* Attack table                                                               */
/*                                                                            */
/* Reach, depth and height are in pixels for a scale 1.0 fighter; they are   */
/* multiplied by the attacker's scale and reach_scale.  Times are seconds at  */
/* attack_speed_scale 1.0.                                                    */
/* ========================================================================== */

static const attack_def_t attack_defs[ATTACK_COUNT] = {
    [ATTACK_NONE] = { .name = "none" },

    /* ---- Shared player string: jab, cross, kick, finisher -------------- */
    [ATTACK_JAB_1] = {
        .name = "jab", .pose = POSE_JAB,
        .startup = 0.05f, .active = 0.06f, .recovery = 0.13f,
        .reach_min = 2.0f, .reach_max = 28.0f, .depth = 14.0f,
        .z_min = 18.0f, .z_max = 46.0f,
        .damage = 6, .knockback = 40.0f, .hitstun = 0.32f, .hitstop = 0.05f,
        .lunge = 30.0f, .meter_gain = 0.04f, .chain_next = ATTACK_JAB_2,
    },
    [ATTACK_JAB_2] = {
        .name = "cross", .pose = POSE_CROSS,
        .startup = 0.05f, .active = 0.06f, .recovery = 0.14f,
        .reach_min = 2.0f, .reach_max = 30.0f, .depth = 14.0f,
        .z_min = 18.0f, .z_max = 46.0f,
        .damage = 6, .knockback = 40.0f, .hitstun = 0.34f, .hitstop = 0.05f,
        .lunge = 30.0f, .meter_gain = 0.04f, .chain_next = ATTACK_JAB_3,
    },
    [ATTACK_JAB_3] = {
        .name = "kick", .pose = POSE_KICK,
        .startup = 0.07f, .active = 0.07f, .recovery = 0.16f,
        .reach_min = 4.0f, .reach_max = 34.0f, .depth = 15.0f,
        .z_min = 8.0f, .z_max = 38.0f,
        .damage = 8, .knockback = 60.0f, .hitstun = 0.38f, .hitstop = 0.06f,
        .lunge = 40.0f, .meter_gain = 0.05f, .chain_next = ATTACK_FINISHER,
    },
    [ATTACK_FINISHER] = {
        .name = "finisher", .pose = POSE_HIGH_KICK,
        .startup = 0.10f, .active = 0.08f, .recovery = 0.30f,
        .reach_min = 4.0f, .reach_max = 40.0f, .depth = 16.0f,
        .z_min = 10.0f, .z_max = 50.0f,
        .damage = 13, .knockback = 230.0f, .launch = 260.0f,
        .hitstun = 0.5f, .hitstop = 0.10f, .lunge = 60.0f, .meter_gain = 0.08f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_HEAVY,
    },
    [ATTACK_DASH] = {
        .name = "dash attack", .pose = POSE_CHARGE,
        .startup = 0.04f, .active = 0.22f, .recovery = 0.26f,
        .reach_min = 0.0f, .reach_max = 32.0f, .depth = 16.0f,
        .z_min = 10.0f, .z_max = 46.0f,
        .damage = 10, .knockback = 210.0f, .launch = 220.0f,
        .hitstun = 0.5f, .hitstop = 0.08f, .lunge = 240.0f, .meter_gain = 0.06f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_HEAVY,
    },
    [ATTACK_JUMP_KICK] = {
        .name = "jump kick", .pose = POSE_JUMP_KICK,
        .startup = 0.04f, .active = 0.32f, .recovery = 0.10f,
        .reach_min = 0.0f, .reach_max = 32.0f, .depth = 15.0f,
        .z_min = -34.0f, .z_max = 22.0f,
        .damage = 10, .knockback = 170.0f, .launch = 200.0f,
        .hitstun = 0.45f, .hitstop = 0.07f, .meter_gain = 0.05f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_AIR,
    },
    [ATTACK_DIVE_KICK] = {
        .name = "dive kick", .pose = POSE_DIVE_KICK,
        .startup = 0.06f, .active = 0.45f, .recovery = 0.08f,
        .reach_min = 0.0f, .reach_max = 28.0f, .depth = 15.0f,
        .z_min = -40.0f, .z_max = 10.0f,
        .damage = 9, .knockback = 180.0f, .launch = 170.0f,
        .hitstun = 0.45f, .hitstop = 0.07f, .lunge = 250.0f, .rise = -420.0f,
        .meter_gain = 0.05f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_AIR | ATTACK_FLAG_HEAVY,
    },

    /* ---- Player specials ------------------------------------------------ */
    [ATTACK_SPECIAL_RISING_HOOK] = {
        .name = "rising hook", .pose = POSE_UPPERCUT,
        .startup = 0.06f, .active = 0.24f, .recovery = 0.32f,
        .reach_min = 0.0f, .reach_max = 32.0f, .depth = 18.0f,
        .z_min = 0.0f, .z_max = 72.0f,
        .damage = 7, .knockback = 70.0f, .launch = 400.0f,
        .hitstun = 0.5f, .hitstop = 0.06f, .lunge = 80.0f, .rise = 380.0f,
        .rehit_interval = 0.08f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_INVULNERABLE |
                 ATTACK_FLAG_MULTI_HIT | ATTACK_FLAG_HEAVY |
                 ATTACK_FLAG_SPECIAL,
    },
    [ATTACK_SPECIAL_CYCLONE] = {
        .name = "cyclone", .pose = POSE_SPIN,
        .startup = 0.05f, .active = 0.55f, .recovery = 0.22f,
        .reach_min = 0.0f, .reach_max = 38.0f, .depth = 20.0f,
        .z_min = 0.0f, .z_max = 52.0f,
        .damage = 4, .knockback = 60.0f, .launch = 210.0f,
        .hitstun = 0.4f, .hitstop = 0.03f, .lunge = 70.0f,
        .rehit_interval = 0.10f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_AREA |
                 ATTACK_FLAG_INVULNERABLE | ATTACK_FLAG_MULTI_HIT |
                 ATTACK_FLAG_SPECIAL,
    },
    [ATTACK_SPECIAL_GROUND_POUND] = {
        .name = "ground pound", .pose = POSE_SLAM,
        .startup = 0.20f, .active = 0.10f, .recovery = 0.36f,
        .reach_min = 0.0f, .reach_max = 78.0f, .depth = 40.0f,
        .z_min = -6.0f, .z_max = 40.0f,
        .damage = 20, .knockback = 250.0f, .launch = 320.0f,
        .hitstun = 0.6f, .hitstop = 0.12f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_AREA |
                 ATTACK_FLAG_INVULNERABLE | ATTACK_FLAG_HEAVY |
                 ATTACK_FLAG_SPECIAL,
    },
    [ATTACK_SPECIAL_SKATE_RUSH] = {
        .name = "skate rush", .pose = POSE_SKATE,
        .startup = 0.06f, .active = 0.48f, .recovery = 0.26f,
        .reach_min = 0.0f, .reach_max = 30.0f, .depth = 18.0f,
        .z_min = 0.0f, .z_max = 50.0f,
        .damage = 5, .knockback = 90.0f, .launch = 190.0f,
        .hitstun = 0.4f, .hitstop = 0.03f, .lunge = 360.0f,
        .rehit_interval = 0.09f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_INVULNERABLE |
                 ATTACK_FLAG_MULTI_HIT | ATTACK_FLAG_SPECIAL,
    },

    /* ---- Enemies -------------------------------------------------------- */
    [ATTACK_PUNK_JAB] = {
        .name = "punk jab", .pose = POSE_JAB,
        .startup = 0.24f, .active = 0.07f, .recovery = 0.30f,
        .reach_min = 2.0f, .reach_max = 26.0f, .depth = 12.0f,
        .z_min = 18.0f, .z_max = 46.0f,
        .damage = 5, .knockback = 50.0f, .hitstun = 0.30f, .hitstop = 0.05f,
        .lunge = 20.0f, .chain_next = ATTACK_PUNK_HOOK,
    },
    [ATTACK_PUNK_HOOK] = {
        .name = "punk hook", .pose = POSE_HOOK,
        .startup = 0.18f, .active = 0.08f, .recovery = 0.42f,
        .reach_min = 2.0f, .reach_max = 28.0f, .depth = 12.0f,
        .z_min = 18.0f, .z_max = 46.0f,
        .damage = 7, .knockback = 110.0f, .hitstun = 0.36f, .hitstop = 0.06f,
        .lunge = 30.0f,
    },
    [ATTACK_SLASHER_LUNGE] = {
        .name = "lunge", .pose = POSE_SLASH,
        .startup = 0.32f, .active = 0.16f, .recovery = 0.46f,
        .reach_min = 2.0f, .reach_max = 30.0f, .depth = 12.0f,
        .z_min = 14.0f, .z_max = 46.0f,
        .damage = 9, .knockback = 80.0f, .hitstun = 0.40f, .hitstop = 0.06f,
        .lunge = 300.0f, .flags = ATTACK_FLAG_STOP_ON_HIT,
    },
    [ATTACK_TOSSER_THROW] = {
        .name = "throw", .pose = POSE_THROW,
        .startup = 0.36f, .active = 0.06f, .recovery = 0.40f,
        .reach_max = 0.0f, .projectile = PROJECTILE_BOTTLE,
    },
    [ATTACK_BRUTE_HAYMAKER] = {
        .name = "haymaker", .pose = POSE_HOOK,
        .startup = 0.46f, .active = 0.10f, .recovery = 0.50f,
        .reach_min = 4.0f, .reach_max = 36.0f, .depth = 14.0f,
        .z_min = 16.0f, .z_max = 50.0f,
        .damage = 14, .knockback = 230.0f, .launch = 240.0f,
        .hitstun = 0.5f, .hitstop = 0.10f, .lunge = 40.0f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_SUPER_ARMOR |
                 ATTACK_FLAG_HEAVY,
    },
    [ATTACK_BRUTE_CHARGE] = {
        .name = "charge", .pose = POSE_CHARGE,
        .startup = 0.50f, .active = 0.75f, .recovery = 0.50f,
        .reach_min = 0.0f, .reach_max = 30.0f, .depth = 14.0f,
        .z_min = 8.0f, .z_max = 50.0f,
        .damage = 12, .knockback = 240.0f, .launch = 230.0f,
        .hitstun = 0.5f, .hitstop = 0.10f, .lunge = 270.0f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_SUPER_ARMOR |
                 ATTACK_FLAG_HEAVY | ATTACK_FLAG_STOP_ON_HIT,
    },
    [ATTACK_BOSS_SWING] = {
        .name = "swing", .pose = POSE_SWING,
        .startup = 0.42f, .active = 0.12f, .recovery = 0.46f,
        .reach_min = 4.0f, .reach_max = 44.0f, .depth = 16.0f,
        .z_min = 6.0f, .z_max = 50.0f,
        .damage = 15, .knockback = 250.0f, .launch = 250.0f,
        .hitstun = 0.5f, .hitstop = 0.10f, .lunge = 30.0f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_SUPER_ARMOR |
                 ATTACK_FLAG_HEAVY,
    },
    [ATTACK_BOSS_SLAM] = {
        .name = "slam", .pose = POSE_SLAM,
        .startup = 0.55f, .active = 0.10f, .recovery = 0.60f,
        .reach_min = 0.0f, .reach_max = 40.0f, .depth = 24.0f,
        .z_min = -4.0f, .z_max = 30.0f,
        .damage = 14, .knockback = 220.0f, .launch = 280.0f,
        .hitstun = 0.5f, .hitstop = 0.12f,
        .projectile = PROJECTILE_SHOCKWAVE,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_SUPER_ARMOR |
                 ATTACK_FLAG_AREA | ATTACK_FLAG_HEAVY,
    },
    [ATTACK_BOSS_CHARGE] = {
        .name = "boss charge", .pose = POSE_CHARGE,
        .startup = 0.45f, .active = 0.85f, .recovery = 0.55f,
        .reach_min = 0.0f, .reach_max = 32.0f, .depth = 16.0f,
        .z_min = 6.0f, .z_max = 52.0f,
        .damage = 15, .knockback = 260.0f, .launch = 250.0f,
        .hitstun = 0.5f, .hitstop = 0.10f, .lunge = 320.0f,
        .flags = ATTACK_FLAG_KNOCKDOWN | ATTACK_FLAG_SUPER_ARMOR |
                 ATTACK_FLAG_HEAVY | ATTACK_FLAG_STOP_ON_HIT,
    },
    [ATTACK_BOSS_FLURRY] = {
        .name = "flurry", .pose = POSE_SLASH,
        .startup = 0.30f, .active = 0.44f, .recovery = 0.46f,
        .reach_min = 2.0f, .reach_max = 34.0f, .depth = 14.0f,
        .z_min = 10.0f, .z_max = 50.0f,
        .damage = 4, .knockback = 40.0f, .hitstun = 0.26f, .hitstop = 0.04f,
        .lunge = 110.0f, .rehit_interval = 0.11f,
        .flags = ATTACK_FLAG_MULTI_HIT | ATTACK_FLAG_SUPER_ARMOR,
    },
    [ATTACK_BOSS_TAUNT] = {
        .name = "taunt", .pose = POSE_TAUNT,
        .startup = 0.20f, .active = 0.60f, .recovery = 0.30f,
        .reach_max = 0.0f, .flags = ATTACK_FLAG_SUPER_ARMOR,
    },
};

/* ========================================================================== */
/* Queries                                                                    */
/* ========================================================================== */

const attack_def_t *combat_get_attack(const attack_id_t attack)
{
    if (attack <= ATTACK_NONE || attack >= ATTACK_COUNT)
    {
        return &attack_defs[ATTACK_NONE];
    }
    return &attack_defs[attack];
}

static float speed_of(const entity_t *const entity)
{
    return entity->attack_speed_scale > 0.0f ? entity->attack_speed_scale
                                             : 1.0f;
}

attack_phase_t combat_get_phase(const entity_t *const entity,
                                float *const out_progress)
{
    const attack_def_t *const attack = combat_get_attack(entity->attack_id);
    const float speed = speed_of(entity);
    const float startup = attack->startup / speed;
    const float active = attack->active / speed;
    const float recovery = attack->recovery / speed;
    float time = entity->state_time;
    float progress = 1.0f;
    attack_phase_t phase = ATTACK_PHASE_DONE;

    if (time < startup)
    {
        phase = ATTACK_PHASE_STARTUP;
        progress = startup > 0.0f ? time / startup : 1.0f;
    }
    else if ((time -= startup) < active)
    {
        phase = ATTACK_PHASE_ACTIVE;
        progress = active > 0.0f ? time / active : 1.0f;
    }
    else if ((time -= active) < recovery)
    {
        phase = ATTACK_PHASE_RECOVERY;
        progress = recovery > 0.0f ? time / recovery : 1.0f;
    }

    if (out_progress != NULL)
    {
        *out_progress = progress;
    }
    return phase;
}

float combat_attack_duration(const entity_t *const entity,
                             const attack_id_t attack_id)
{
    const attack_def_t *const attack = combat_get_attack(attack_id);
    return (attack->startup + attack->active + attack->recovery) /
           speed_of(entity);
}

float combat_attack_range(const entity_t *const entity,
                          const attack_id_t attack_id)
{
    const attack_def_t *const attack = combat_get_attack(attack_id);
    const float reach = attack->reach_max * entity->reach_scale * entity->scale;
    const float lunge_distance =
        attack->lunge * (attack->active / speed_of(entity)) * 0.7f;
    return reach + lunge_distance;
}

bool combat_is_hittable(const entity_t *const entity)
{
    if (!entity_is_live(entity) ||
        !entity_has_flag(entity, ENTITY_FLAG_HURTABLE) ||
        entity->invulnerable_time > 0.0f || entity->health <= 0)
    {
        return false;
    }
    if (entity->kind == ENTITY_KIND_PROP)
    {
        return true;
    }

    switch (entity->state)
    {
        case FIGHTER_STATE_DOWN:
        case FIGHTER_STATE_GETUP:
        case FIGHTER_STATE_DEAD:
        case FIGHTER_STATE_DROP_IN:
        case FIGHTER_STATE_DODGE:
            return false;
        case FIGHTER_STATE_KNOCKED:
            return entity->juggle_count < JUGGLE_LIMIT;
        case FIGHTER_STATE_ATTACK:
        {
            const attack_def_t *const attack =
                combat_get_attack(entity->attack_id);
            if ((attack->flags & ATTACK_FLAG_INVULNERABLE) != 0u &&
                combat_get_phase(entity, NULL) < ATTACK_PHASE_RECOVERY)
            {
                return false;
            }
            return true;
        }
        default:
            return true;
    }
}

/* ========================================================================== */
/* Applying hits                                                              */
/* ========================================================================== */

/* Does the target shrug this hit off without flinching? */
static bool has_super_armor(const entity_t *const target)
{
    if (target->state != FIGHTER_STATE_ATTACK)
    {
        return false;
    }
    const attack_def_t *const attack = combat_get_attack(target->attack_id);
    return (attack->flags & ATTACK_FLAG_SUPER_ARMOR) != 0u &&
           combat_get_phase(target, NULL) < ATTACK_PHASE_RECOVERY;
}

static void apply_hit_effects(game_t *const game, entity_t *const target,
                              const hit_desc_t *const hit)
{
    const float spark_height = target->z + target->height * target->scale * 0.6f;
    particles_spawn_hit(game, target->x - (float)hit->direction * 4.0f,
                        target->y, spark_height, hit->direction, hit->heavy);
    audio_play(game, hit->heavy ? SFX_HIT_HEAVY : SFX_HIT_LIGHT, 0.10f);
    camera_shake(game, hit->heavy ? SHAKE_HEAVY : SHAKE_LIGHT);
}

bool combat_deal_hit(game_t *const game, entity_t *const target,
                     const hit_desc_t *const hit)
{
    if (!combat_is_hittable(target))
    {
        return false;
    }

    entity_t *const source = hit->source;
    target->health -= hit->damage;
    target->hit_flash_time = HIT_FLASH_SECONDS;
    if (source != NULL)
    {
        target->last_attacker = entity_get_handle(game, source);
    }
    apply_hit_effects(game, target, hit);

    if (source != NULL && source->kind == ENTITY_KIND_PLAYER)
    {
        player_add_score(game, source, hit->damage * SCORE_PER_DAMAGE);
        player_on_hit_landed(game, source, hit->meter_gain);
    }

    /* Props only care about health. */
    if (target->kind == ENTITY_KIND_PROP)
    {
        if (target->health <= 0)
        {
            items_break_prop(game, target);
        }
        return true;
    }

    /* Impact pause on both sides sells the hit. */
    target->hitstop_time = hit->hitstop;
    if (source != NULL && source->hitstop_time < hit->hitstop)
    {
        source->hitstop_time = hit->hitstop;
    }

    const bool dies = target->health <= 0;
    if (dies)
    {
        target->health = 0;
    }

    /* Super armor: the damage lands but the attack keeps going. */
    if (!dies && has_super_armor(target))
    {
        return true;
    }

    bool knockdown = hit->knockdown || dies || !target->on_ground ||
                     target->state == FIGHTER_STATE_KNOCKED;
    float hitstun_scale = 1.0f;
    if (target->kind == ENTITY_KIND_ENEMY)
    {
        const enemy_def_t *const def = roster_get_enemy(target->enemy_type);
        hitstun_scale = def->hitstun_scale;
        if (def->heavy_only_knockdown && !hit->heavy && !dies &&
            target->on_ground)
        {
            knockdown = false;
        }
    }

    target->facing = -hit->direction;
    target->attack_id = ATTACK_NONE;
    if (knockdown)
    {
        fighter_set_state(target, FIGHTER_STATE_KNOCKED);
        target->vx = (float)hit->direction * hit->knockback;
        target->vy = 0.0f;
        target->vz = hit->launch > 120.0f ? hit->launch : 120.0f;
        if (target->z < 1.0f)
        {
            target->z = 1.0f;
        }
        target->on_ground = false;
        target->has_bounced = false;
        target->juggle_count += 1;

        /* A player sending an enemy flying turns it into a bowling ball. */
        const bool thrown_by_player =
            source != NULL && source->kind == ENTITY_KIND_PLAYER;
        if (thrown_by_player && target->kind == ENTITY_KIND_ENEMY &&
            fabsf(target->vx) >= BODY_HIT_MIN_SPEED)
        {
            target->flags |= ENTITY_FLAG_FLYING_BODY;
            target->hit_target_count = 0;
        }
    }
    else
    {
        fighter_set_state(target, FIGHTER_STATE_HURT);
        target->hitstun_time = hit->hitstun * hitstun_scale;
        target->vx = (float)hit->direction * hit->knockback;
        target->vy = 0.0f;
    }

    if (target->kind == ENTITY_KIND_PLAYER)
    {
        target->combo_count = 0;
        audio_play(game, SFX_PLAYER_HURT, 0.05f);
    }
    else if (dies)
    {
        audio_play(game, SFX_ENEMY_DOWN, 0.1f);
        if (source != NULL)
        {
            player_add_score(game, source, target->score_value);
        }
    }
    return true;
}

/* ========================================================================== */
/* Hit detection                                                              */
/* ========================================================================== */

static bool already_hit(game_t *const game, const entity_t *const attacker,
                        const entity_t *const target)
{
    const entity_handle_t handle = entity_get_handle(game, target);
    for (int index = 0; index < attacker->hit_target_count; ++index)
    {
        if (attacker->hit_targets[index].index == handle.index &&
            attacker->hit_targets[index].generation == handle.generation)
        {
            return true;
        }
    }
    return false;
}

static void remember_hit(game_t *const game, entity_t *const attacker,
                         const entity_t *const target)
{
    if (attacker->hit_target_count < MAX_HIT_TARGETS)
    {
        attacker->hit_targets[attacker->hit_target_count++] =
            entity_get_handle(game, target);
    }
}

/* Who may hit whom: opposite teams, and only players break props. */
static bool teams_can_hit(const entity_t *const attacker,
                          const entity_t *const target)
{
    if (target->team == TEAM_NEUTRAL)
    {
        return attacker->team == TEAM_PLAYERS;
    }
    return attacker->team != target->team;
}

/* Tests one attacker's active hitbox against every possible target. */
static void resolve_attack(game_t *const game, entity_t *const attacker,
                           const float delta_seconds)
{
    const attack_def_t *const attack = combat_get_attack(attacker->attack_id);
    if (attack->reach_max <= 0.0f ||
        combat_get_phase(attacker, NULL) != ATTACK_PHASE_ACTIVE)
    {
        return;
    }

    /* Multi hit attacks forget their victims every rehit_interval. */
    if ((attack->flags & ATTACK_FLAG_MULTI_HIT) != 0u)
    {
        attacker->rehit_timer -= delta_seconds;
        if (attacker->rehit_timer <= 0.0f)
        {
            attacker->hit_target_count = 0;
            attacker->rehit_timer += attack->rehit_interval / speed_of(attacker);
        }
    }

    const float reach_scale = attacker->reach_scale * attacker->scale;
    const float reach_min = attack->reach_min * reach_scale;
    const float reach_max = attack->reach_max * reach_scale;
    const float depth = attack->depth * attacker->scale;
    const float box_bottom = attacker->z + attack->z_min * attacker->scale;
    const float box_top = attacker->z + attack->z_max * attacker->scale;
    const bool is_area = (attack->flags & ATTACK_FLAG_AREA) != 0u;

    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const target = &game->entities[index];
        if (target == attacker || !teams_can_hit(attacker, target) ||
            !combat_is_hittable(target) ||
            already_hit(game, attacker, target))
        {
            continue;
        }

        const float raw_dx = target->x - attacker->x;
        const float forward = is_area ? fabsf(raw_dx)
                                      : raw_dx * (float)attacker->facing;
        const float body = target->radius * target->scale;
        if (forward + body < reach_min || forward - body > reach_max)
        {
            continue;
        }
        if (fabsf(target->y - attacker->y) > depth)
        {
            continue;
        }
        const float body_bottom = target->z;
        const float body_top = target->z + target->height * target->scale;
        if (body_top < box_bottom || body_bottom > box_top)
        {
            continue;
        }

        int direction = attacker->facing;
        if (is_area && fabsf(raw_dx) > 1.0f)
        {
            direction = raw_dx > 0.0f ? 1 : -1;
        }

        hit_desc_t hit;
        hit.source = attacker;
        hit.damage = (int)lroundf((float)attack->damage * attacker->damage_scale);
        if (hit.damage < 1)
        {
            hit.damage = 1;
        }
        hit.knockback = attack->knockback;
        hit.launch = attack->launch;
        hit.hitstun = attack->hitstun;
        hit.hitstop = attack->hitstop;
        hit.direction = direction;
        hit.knockdown = (attack->flags & ATTACK_FLAG_KNOCKDOWN) != 0u;
        hit.heavy = (attack->flags & ATTACK_FLAG_HEAVY) != 0u;
        hit.meter_gain = attack->meter_gain;

        remember_hit(game, attacker, target);
        if (combat_deal_hit(game, target, &hit))
        {
            attacker->attack_connected = true;
        }
    }
}

/* Enemies knocked flying by a player bowl over their friends. */
static void resolve_flying_body(game_t *const game, entity_t *const body)
{
    if (body->state != FIGHTER_STATE_KNOCKED ||
        fabsf(body->vx) < BODY_HIT_MIN_SPEED)
    {
        body->flags &= ~ENTITY_FLAG_FLYING_BODY;
        return;
    }

    entity_t *const credit = entity_from_handle(game, body->last_attacker);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const other = &game->entities[index];
        if (other == body || other->kind != ENTITY_KIND_ENEMY ||
            !combat_is_hittable(other) || already_hit(game, body, other))
        {
            continue;
        }
        const float reach = (body->radius * body->scale) +
                            (other->radius * other->scale);
        if (fabsf(other->x - body->x) > reach ||
            fabsf(other->y - body->y) > BODY_HIT_DEPTH ||
            body->z > other->height * other->scale)
        {
            continue;
        }

        hit_desc_t hit;
        hit.source = credit;
        hit.damage = BODY_HIT_DAMAGE;
        hit.knockback = 160.0f;
        hit.launch = 220.0f;
        hit.hitstun = 0.4f;
        hit.hitstop = 0.06f;
        hit.direction = body->vx > 0.0f ? 1 : -1;
        hit.knockdown = true;
        hit.heavy = true;
        hit.meter_gain = 0.03f;

        remember_hit(game, body, other);
        combat_deal_hit(game, other, &hit);
    }
}

void combat_update(game_t *const game, const float delta_seconds)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity) ||
            !entity_has_flag(entity, ENTITY_FLAG_FIGHTER) ||
            entity->hitstop_time > 0.0f)
        {
            continue;
        }
        if (entity->state == FIGHTER_STATE_ATTACK)
        {
            resolve_attack(game, entity, delta_seconds);
        }
        if (entity_has_flag(entity, ENTITY_FLAG_FLYING_BODY))
        {
            resolve_flying_body(game, entity);
        }
    }
}
