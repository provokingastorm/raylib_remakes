/*
 * fighter.c
 * ----------------------------------------------------------------------------
 * Shared fighter state machine (see fighter.h for the state diagram).
 *
 * The state machine reads intent fields only.  It does not know whether a
 * human or a behavior tree is in control, which is what keeps players and
 * enemies playing by the same rules (same hitstun, same knockdowns, same
 * attack phases).
 * ----------------------------------------------------------------------------
 */

#include "fighter.h"

#include <math.h>
#include <stddef.h>

#include "petelib_random.h"

#include "audio.h"
#include "camera.h"
#include "combat.h"
#include "game.h"
#include "items.h"
#include "particles.h"
#include "projectile.h"
#include "roster.h"

#define MOVE_INPUT_THRESHOLD   0.15f
#define RUN_DUST_INTERVAL      0.14f
#define ENEMY_RUN_SPEED_SCALE  1.7f
#define ENEMY_GETUP_INVULNERABLE_SECONDS 0.20f

/* ========================================================================== */
/* Setup                                                                      */
/* ========================================================================== */

void fighter_setup_player(entity_t *const entity, const fighter_id_t fighter)
{
    const fighter_def_t *const def = roster_get_fighter(fighter);

    entity->team = TEAM_PLAYERS;
    entity->flags |= ENTITY_FLAG_FIGHTER | ENTITY_FLAG_HURTABLE |
                     ENTITY_FLAG_GRAVITY | ENTITY_FLAG_SHADOW |
                     ENTITY_FLAG_CLAMP_TO_FLOOR | ENTITY_FLAG_CLAMP_TO_SCREEN |
                     ENTITY_FLAG_FRICTION;
    entity->fighter_id = fighter;
    entity->health = def->max_health;
    entity->max_health = def->max_health;
    entity->walk_speed = def->walk_speed;
    entity->run_speed = def->run_speed;
    entity->depth_speed = def->depth_speed;
    entity->jump_speed = def->jump_speed;
    entity->damage_scale = def->damage_scale;
    entity->reach_scale = def->reach_scale;
    entity->attack_speed_scale = def->attack_speed_scale;
    entity->radius = DEFAULT_BODY_RADIUS * def->look.bulk;
    entity->scale = 1.0f;
    entity->special_meter = SPECIAL_METER_COST;
    fighter_set_state(entity, FIGHTER_STATE_IDLE);
}

void fighter_setup_enemy(entity_t *const entity, const enemy_type_t type,
                         const float health_scale)
{
    const enemy_def_t *const def = roster_get_enemy(type);

    entity->team = TEAM_ENEMIES;
    entity->flags |= ENTITY_FLAG_FIGHTER | ENTITY_FLAG_HURTABLE |
                     ENTITY_FLAG_GRAVITY | ENTITY_FLAG_SHADOW |
                     ENTITY_FLAG_CLAMP_TO_FLOOR | ENTITY_FLAG_FRICTION |
                     ENTITY_FLAG_SEPARATE;
    if (def->is_boss)
    {
        entity->flags |= ENTITY_FLAG_BOSS;
    }
    entity->enemy_type = type;
    entity->max_health = (int)lroundf((float)def->max_health * health_scale);
    entity->health = entity->max_health;
    entity->walk_speed = def->walk_speed;
    entity->run_speed = def->walk_speed * ENEMY_RUN_SPEED_SCALE;
    entity->depth_speed = def->depth_speed;
    entity->jump_speed = 0.0f;
    entity->scale = def->scale;
    entity->radius = DEFAULT_BODY_RADIUS * def->look.bulk;
    entity->score_value = def->score_value;
    fighter_set_state(entity, FIGHTER_STATE_IDLE);
}

/* ========================================================================== */
/* Small helpers                                                              */
/* ========================================================================== */

void fighter_set_state(entity_t *const entity, const fighter_state_t state)
{
    entity->state = state;
    entity->state_time = 0.0f;
}

bool fighter_is_actionable(const entity_t *const entity)
{
    return entity->state == FIGHTER_STATE_IDLE ||
           entity->state == FIGHTER_STATE_WALK ||
           entity->state == FIGHTER_STATE_RUN;
}

bool fighter_is_targetable(const entity_t *const entity)
{
    return entity_is_live(entity) && entity->health > 0 &&
           entity->state != FIGHTER_STATE_DEAD &&
           entity->state != FIGHTER_STATE_DROP_IN;
}

void fighter_face_toward(entity_t *const entity, const float target_x)
{
    if (fabsf(target_x - entity->x) > 1.0f)
    {
        entity->facing = target_x > entity->x ? 1 : -1;
    }
}

static float decay_timer(const float value, const float delta_seconds)
{
    return value > delta_seconds ? value - delta_seconds : 0.0f;
}

/* Boss rage: the last third of a boss fight is faster. */
static float speed_multiplier(const entity_t *const entity)
{
    if (entity_has_flag(entity, ENTITY_FLAG_BOSS) &&
        (float)entity->health <
            (float)entity->max_health * BOSS_ENRAGE_HEALTH_FRACTION)
    {
        return BOSS_ENRAGE_SPEED_SCALE;
    }
    return 1.0f;
}

/* ========================================================================== */
/* Starting actions                                                           */
/* ========================================================================== */

void fighter_start_attack(game_t *const game, entity_t *const entity,
                          const attack_id_t attack_id)
{
    const attack_def_t *const attack = combat_get_attack(attack_id);
    const bool was_running = entity->state == FIGHTER_STATE_RUN;

    entity->attack_id = attack_id;
    fighter_set_state(entity, FIGHTER_STATE_ATTACK);
    entity->hit_target_count = 0;
    entity->rehit_timer = 0.0f;
    entity->attack_connected = false;
    entity->attack_spawned = false;
    entity->intent_attack_buffer = 0.0f;
    entity->intent_special_buffer = 0.0f;

    if (entity->on_ground)
    {
        /* Dash attacks keep the run's momentum; everything else plants. */
        if (!(attack_id == ATTACK_DASH && was_running))
        {
            entity->vx = 0.0f;
        }
        entity->vy = 0.0f;
    }

    if ((attack->flags & ATTACK_FLAG_SPECIAL) != 0u)
    {
        /* Specials cost a meter bar, or a little health when empty. */
        if (entity->special_meter >= SPECIAL_METER_COST)
        {
            entity->special_meter -= SPECIAL_METER_COST;
        }
        else if (entity->health > SPECIAL_HEALTH_COST)
        {
            entity->health -= SPECIAL_HEALTH_COST;
        }
        audio_play(game, SFX_SPECIAL, 0.05f);
        particles_spawn_ring(game, entity->x, entity->y,
                             entity->z + 26.0f * entity->scale,
                             roster_get_fighter(entity->fighter_id)->hud_color,
                             30.0f);
    }
    else if (attack->reach_max > 0.0f)
    {
        audio_play(game, SFX_SWING, 0.15f);
    }
}

static void start_jump(game_t *const game, entity_t *const entity)
{
    const float speed = entity->state == FIGHTER_STATE_RUN ? entity->run_speed
                                                           : entity->walk_speed;
    fighter_set_state(entity, FIGHTER_STATE_JUMP);
    entity->vz = entity->jump_speed;
    entity->vx = entity->intent_move_x * speed;
    entity->vy = entity->intent_move_y * entity->depth_speed * 0.6f;
    entity->z = 0.5f;
    entity->on_ground = false;
    entity->intent_jump_buffer = 0.0f;
    audio_play(game, SFX_JUMP, 0.05f);
}

static void start_dodge(game_t *const game, entity_t *const entity)
{
    float direction_x = entity->intent_move_x;
    float direction_y = entity->intent_move_y;
    const float length = sqrtf(direction_x * direction_x +
                               direction_y * direction_y);
    if (length < MOVE_INPUT_THRESHOLD)
    {
        direction_x = (float)-entity->facing; /* back step */
        direction_y = 0.0f;
    }
    else
    {
        direction_x /= length;
        direction_y /= length;
    }

    fighter_set_state(entity, FIGHTER_STATE_DODGE);
    entity->vx = direction_x * DODGE_SPEED;
    entity->vy = direction_y * DODGE_SPEED * 0.6f;
    entity->intent_dodge_buffer = 0.0f;
    entity->dodge_cooldown = DODGE_SECONDS + DODGE_COOLDOWN_SECONDS;
    particles_spawn_dust(game, entity->x, entity->y, 3, 8.0f);
    audio_play(game, SFX_SWING, 0.1f);
}

/* Which attack the attack button means right now (players). */
static attack_id_t choose_player_attack(const entity_t *const entity)
{
    if (!entity->on_ground)
    {
        return entity->intent_move_y > 0.5f ? ATTACK_DIVE_KICK
                                            : ATTACK_JUMP_KICK;
    }
    if (entity->state == FIGHTER_STATE_RUN)
    {
        return ATTACK_DASH;
    }
    return ATTACK_JAB_1;
}

static void start_special(game_t *const game, entity_t *const entity)
{
    fighter_start_attack(game, entity,
                         roster_get_fighter(entity->fighter_id)->special_attack);
}

/* ========================================================================== */
/* State updates                                                              */
/* ========================================================================== */

/* IDLE / WALK / RUN: start actions or walk around. */
static void update_grounded(game_t *const game, entity_t *const entity)
{
    if (entity->intent_face != 0)
    {
        entity->facing = entity->intent_face;
    }

    /* AI picks exact attacks. */
    if (entity->intent_forced_attack != ATTACK_NONE)
    {
        const attack_id_t attack = entity->intent_forced_attack;
        entity->intent_forced_attack = ATTACK_NONE;
        fighter_start_attack(game, entity, attack);
        return;
    }

    if (entity->kind == ENTITY_KIND_PLAYER)
    {
        if (entity->intent_special_buffer > 0.0f)
        {
            start_special(game, entity);
            return;
        }
        if (entity->intent_jump_buffer > 0.0f)
        {
            start_jump(game, entity);
            return;
        }
        if (entity->intent_dodge_buffer > 0.0f && entity->dodge_cooldown <= 0.0f)
        {
            start_dodge(game, entity);
            return;
        }
        if (entity->intent_attack_buffer > 0.0f)
        {
            fighter_start_attack(game, entity, choose_player_attack(entity));
            return;
        }
    }

    const float move_x = entity->intent_move_x;
    const float move_y = entity->intent_move_y;
    const bool moving_x = fabsf(move_x) > MOVE_INPUT_THRESHOLD;
    const bool moving = moving_x || fabsf(move_y) > MOVE_INPUT_THRESHOLD;
    const bool running = entity->intent_run && moving_x;
    const float multiplier = speed_multiplier(entity);
    const float speed =
        (running ? entity->run_speed : entity->walk_speed) * multiplier;

    if (moving_x && entity->intent_face == 0)
    {
        entity->facing = move_x > 0.0f ? 1 : -1;
    }
    entity->vx = move_x * speed;
    entity->vy = move_y * entity->depth_speed * multiplier;

    const fighter_state_t wanted = !moving  ? FIGHTER_STATE_IDLE
                                   : running ? FIGHTER_STATE_RUN
                                             : FIGHTER_STATE_WALK;
    if (wanted != entity->state)
    {
        fighter_set_state(entity, wanted);
    }

    if (entity->state == FIGHTER_STATE_RUN &&
        fmodf(entity->state_time, RUN_DUST_INTERVAL) < FIXED_TIMESTEP)
    {
        particles_spawn_dust(game, entity->x - (float)entity->facing * 6.0f,
                             entity->y, 1, 4.0f);
    }
}

static void land(game_t *const game, entity_t *const entity)
{
    fighter_set_state(entity, FIGHTER_STATE_IDLE);
    entity->vx = 0.0f;
    entity->vy = 0.0f;
    particles_spawn_dust(game, entity->x, entity->y, 4, 10.0f);
    audio_play(game, SFX_LAND, 0.1f);
}

/* Voluntary jump: a little air steering, air attacks, land. */
static void update_jump(game_t *const game, entity_t *const entity,
                        const float delta_seconds)
{
    if (entity->just_landed || entity->on_ground)
    {
        land(game, entity);
        return;
    }

    const float steer = entity->walk_speed * AIR_CONTROL;
    entity->vx += entity->intent_move_x * steer * 4.0f * delta_seconds;
    const float max_speed = entity->run_speed;
    if (entity->vx > max_speed)
    {
        entity->vx = max_speed;
    }
    if (entity->vx < -max_speed)
    {
        entity->vx = -max_speed;
    }
    if (fabsf(entity->intent_move_x) > MOVE_INPUT_THRESHOLD)
    {
        entity->facing = entity->intent_move_x > 0.0f ? 1 : -1;
    }

    if (entity->kind == ENTITY_KIND_PLAYER)
    {
        if (entity->intent_special_buffer > 0.0f)
        {
            start_special(game, entity);
        }
        else if (entity->intent_attack_buffer > 0.0f)
        {
            fighter_start_attack(game, entity, choose_player_attack(entity));
        }
    }
}

/* Runs the attack's phases: lunges, projectile release, chains, ending. */
static void update_attack(game_t *const game, entity_t *const entity)
{
    const attack_def_t *const attack = combat_get_attack(entity->attack_id);
    const bool is_air = (attack->flags & ATTACK_FLAG_AIR) != 0u;
    const attack_phase_t phase = combat_get_phase(entity, NULL);

    if (is_air && (entity->just_landed || entity->on_ground) &&
        entity->state_time > FIXED_TIMESTEP)
    {
        entity->attack_id = ATTACK_NONE;
        land(game, entity);
        return;
    }

    if (phase == ATTACK_PHASE_ACTIVE)
    {
        if (!entity->attack_spawned)
        {
            entity->attack_spawned = true;
            if (attack->rise != 0.0f)
            {
                entity->vz = attack->rise;
                if (attack->rise > 0.0f)
                {
                    entity->z = entity->z > 1.0f ? entity->z : 1.0f;
                    entity->on_ground = false;
                }
            }
            if (attack->projectile != PROJECTILE_NONE)
            {
                projectile_spawn_from(game, entity, attack->projectile);
            }
            if ((attack->flags & ATTACK_FLAG_AREA) != 0u &&
                (attack->flags & ATTACK_FLAG_HEAVY) != 0u)
            {
                camera_shake(game, SHAKE_HEAVY);
                particles_spawn_ring(game, entity->x, entity->y, 0.0f,
                                     COLOR_SPARK,
                                     attack->reach_max * entity->scale);
                particles_spawn_dust(game, entity->x, entity->y, 8, 30.0f);
                audio_play(game, SFX_SHOCKWAVE, 0.05f);
            }
        }

        const bool lunge_stopped =
            (attack->flags & ATTACK_FLAG_STOP_ON_HIT) != 0u &&
            entity->attack_connected;
        if (attack->lunge > 0.0f && !lunge_stopped)
        {
            entity->vx = (float)entity->facing * attack->lunge *
                         speed_multiplier(entity);
        }
        else if (lunge_stopped && entity->on_ground)
        {
            entity->vx *= 0.5f;
        }
    }

    /* Combo strings: buffered attack during recovery continues the chain. */
    const bool can_chain = phase >= ATTACK_PHASE_RECOVERY && entity->on_ground;
    if (can_chain && attack->chain_next != ATTACK_NONE &&
        entity->intent_attack_buffer > 0.0f)
    {
        fighter_start_attack(game, entity, attack->chain_next);
        return;
    }

    /* Players may cancel a connected normal into their special. */
    if (entity->kind == ENTITY_KIND_PLAYER && entity->attack_connected &&
        phase >= ATTACK_PHASE_ACTIVE &&
        (attack->flags & ATTACK_FLAG_SPECIAL) == 0u &&
        entity->intent_special_buffer > 0.0f)
    {
        start_special(game, entity);
        return;
    }

    if (phase == ATTACK_PHASE_DONE)
    {
        entity->attack_id = ATTACK_NONE;
        if (entity->on_ground)
        {
            fighter_set_state(entity, FIGHTER_STATE_IDLE);
        }
        else
        {
            fighter_set_state(entity, FIGHTER_STATE_JUMP);
        }
    }
}

/* Airborne after a knockdown: one floor bump, then down (or dead). */
static void update_knocked(game_t *const game, entity_t *const entity)
{
    if (!entity->just_landed)
    {
        return;
    }

    if (!entity->has_bounced && entity->landing_speed > KNOCKDOWN_BOUNCE_MIN_FALL)
    {
        entity->has_bounced = true;
        entity->vz = KNOCKDOWN_BOUNCE_SPEED;
        entity->z = 0.5f;
        entity->on_ground = false;
        entity->vx *= 0.6f;
        particles_spawn_dust(game, entity->x, entity->y, 5, 14.0f);
        audio_play(game, SFX_LAND, 0.1f);
        camera_shake(game, SHAKE_LIGHT);
        return;
    }

    entity->juggle_count = 0;
    entity->flags &= ~ENTITY_FLAG_FLYING_BODY;
    entity->vx *= 0.5f;
    particles_spawn_dust(game, entity->x, entity->y, 4, 14.0f);
    fighter_set_state(entity, entity->health <= 0 ? FIGHTER_STATE_DEAD
                                                  : FIGHTER_STATE_DOWN);
}

/* A defeated enemy blinks out, maybe leaving loot behind. */
static void update_dead_enemy(game_t *const game, entity_t *const entity,
                              const float delta_seconds)
{
    entity->death_timer += delta_seconds;
    if (entity_has_flag(entity, ENTITY_FLAG_BOSS))
    {
        return; /* bosses stay down for the stage clear */
    }
    if (entity->death_timer < DEAD_DOWN_SECONDS + ENEMY_FADE_SECONDS)
    {
        return;
    }

    const enemy_def_t *const def = roster_get_enemy(entity->enemy_type);
    if (def->drop != PICKUP_NONE && pl_random_chance(def->drop_chance))
    {
        items_spawn_pickup(game, def->drop, entity->x, entity->y,
                           ENEMY_DROP_HEIGHT * 0.5f);
    }
    entity_destroy(entity);
}

static void update_one(game_t *const game, entity_t *const entity,
                       const float delta_seconds)
{
    entity->anim_time += delta_seconds;

    /* Hitstop freezes the whole fighter, timers included. */
    if (entity->hitstop_time > 0.0f)
    {
        entity->hitstop_time = decay_timer(entity->hitstop_time, delta_seconds);
        return;
    }

    entity->invulnerable_time = decay_timer(entity->invulnerable_time,
                                            delta_seconds);
    entity->hit_flash_time = decay_timer(entity->hit_flash_time, delta_seconds);
    entity->dodge_cooldown = decay_timer(entity->dodge_cooldown, delta_seconds);
    entity->intent_attack_buffer = decay_timer(entity->intent_attack_buffer,
                                               delta_seconds);
    entity->intent_jump_buffer = decay_timer(entity->intent_jump_buffer,
                                             delta_seconds);
    entity->intent_special_buffer = decay_timer(entity->intent_special_buffer,
                                                delta_seconds);
    entity->intent_dodge_buffer = decay_timer(entity->intent_dodge_buffer,
                                              delta_seconds);
    entity->state_time += delta_seconds;

    switch (entity->state)
    {
        case FIGHTER_STATE_IDLE:
        case FIGHTER_STATE_WALK:
        case FIGHTER_STATE_RUN:
            if (!entity->on_ground)
            {
                fighter_set_state(entity, FIGHTER_STATE_JUMP); /* walked off */
                break;
            }
            update_grounded(game, entity);
            break;

        case FIGHTER_STATE_JUMP:
            update_jump(game, entity, delta_seconds);
            break;

        case FIGHTER_STATE_ATTACK:
            update_attack(game, entity);
            break;

        case FIGHTER_STATE_HURT:
            entity->hitstun_time = decay_timer(entity->hitstun_time,
                                               delta_seconds);
            if (entity->hitstun_time <= 0.0f)
            {
                fighter_set_state(entity, FIGHTER_STATE_IDLE);
            }
            break;

        case FIGHTER_STATE_KNOCKED:
            update_knocked(game, entity);
            break;

        case FIGHTER_STATE_DOWN:
            if (entity->state_time >= DOWN_SECONDS)
            {
                fighter_set_state(entity, FIGHTER_STATE_GETUP);
            }
            break;

        case FIGHTER_STATE_GETUP:
            if (entity->state_time >= GETUP_SECONDS)
            {
                fighter_set_state(entity, FIGHTER_STATE_IDLE);
                entity->invulnerable_time =
                    entity->kind == ENTITY_KIND_PLAYER
                        ? GETUP_INVULNERABLE_SECONDS
                        : ENEMY_GETUP_INVULNERABLE_SECONDS;
            }
            break;

        case FIGHTER_STATE_DODGE:
            if (entity->state_time >= DODGE_SECONDS)
            {
                fighter_set_state(entity, FIGHTER_STATE_IDLE);
                entity->vx = 0.0f;
                entity->vy = 0.0f;
            }
            break;

        case FIGHTER_STATE_DEAD:
            if (entity->kind == ENTITY_KIND_ENEMY)
            {
                update_dead_enemy(game, entity, delta_seconds);
            }
            /* Players: player.c decides about lives and respawns. */
            break;

        case FIGHTER_STATE_DROP_IN:
            if (entity->just_landed || (entity->on_ground && entity->z <= 0.0f))
            {
                land(game, entity);
                camera_shake(game, SHAKE_LIGHT);
            }
            break;

        default:
            break;
    }
}

void fighter_update(game_t *const game, const float delta_seconds)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (entity_is_live(entity) &&
            entity_has_flag(entity, ENTITY_FLAG_FIGHTER))
        {
            update_one(game, entity, delta_seconds);
        }
    }
}
