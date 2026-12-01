/*
 * ai.c
 * ----------------------------------------------------------------------------
 * Enemy behavior trees (see ai.h for the tree layout).
 *
 * Behaviors never move an enemy directly.  They only write intent (move
 * direction, facing, forced attack) and the shared fighter state machine
 * does the rest, exactly as it does for players.
 *
 * petelib calls behaviors with a `void *context`, which is the enemy's
 * entity_t.  Behaviors also need the world (targets, camera, tokens), so
 * ai_update stores the game pointer in `active_game` for the duration of
 * the tick.  Nothing else in the game uses file scope state.
 * ----------------------------------------------------------------------------
 */

#include "ai.h"

#include <math.h>
#include <stddef.h>

#include "petelib_behavior.h"
#include "petelib_random.h"

#include "audio.h"
#include "camera.h"
#include "combat.h"
#include "fighter.h"
#include "game.h"
#include "level.h"
#include "roster.h"

#define MELEE_DEPTH_FRACTION     0.8f   /* of the attack's depth tolerance   */
#define MELEE_MIN_DISTANCE       2.0f
#define APPROACH_RANGE_FRACTION  0.75f
#define APPROACH_RUN_DISTANCE    200.0f
#define SURROUND_SPEED           0.55f
#define SURROUND_DEPTH_OFFSET    24.0f
#define CHARGE_MIN_DISTANCE      90.0f
#define CHARGE_MAX_DISTANCE      340.0f
#define CHARGE_DEPTH_TOLERANCE   12.0f
#define THROW_MIN_DISTANCE       100.0f
#define THROW_MAX_DISTANCE       330.0f
#define THROW_DEPTH_TOLERANCE    8.0f
#define SLAM_DISTANCE            110.0f
#define SLAM_DEPTH_TOLERANCE     40.0f
#define SUMMON_FIRST_THRESHOLD   0.66f
#define SUMMON_SECOND_THRESHOLD  0.33f
#define SCREEN_INSET             18.0f

/* ========================================================================== */
/* Shared tree and per type styles                                            */
/* ========================================================================== */

static pl_behavior_tree_t  behavior_tree;
static pl_behavior_style_t behavior_styles[ENEMY_TYPE_COUNT];
static bool                behavior_ready;
static game_t             *active_game;   /* valid only inside ai_update   */

typedef struct ai_nodes_s
{
    int root;
    int incapacitated;
    int enter_screen;
    int summon;
    int slam;
    int charge;
    int throw_bottle;
    int melee;
    int approach;
    int keep_distance;
    int surround;
    int idle;
} ai_nodes_t;

static ai_nodes_t nodes;

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

static entity_t *as_entity(void *const context)
{
    return (entity_t *)context;
}

static const enemy_def_t *def_of(const entity_t *const entity)
{
    return roster_get_enemy(entity->enemy_type);
}

static float clamp_float(const float value, const float low, const float high)
{
    return value < low ? low : (value > high ? high : value);
}

/* The enemy's current target, or NULL when it has none worth chasing. */
static entity_t *get_target(entity_t *const entity)
{
    entity_t *const target = entity_from_handle(active_game, entity->ai_target);
    if (target == NULL || !fighter_is_targetable(target))
    {
        return NULL;
    }
    return target;
}

/* Picks the closest targetable player (depth distance counts double). */
static void pick_target(entity_t *const entity)
{
    entity_t *best = NULL;
    float best_distance = 1.0e9f;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        entity_t *const player =
            entity_from_handle(active_game, active_game->players[slot].entity);
        if (player == NULL || !active_game->players[slot].joined ||
            !fighter_is_targetable(player))
        {
            continue;
        }
        const float distance = fabsf(player->x - entity->x) +
                               fabsf(player->y - entity->y) * 2.0f;
        if (distance < best_distance)
        {
            best_distance = distance;
            best = player;
        }
    }
    entity->ai_target = entity_get_handle(active_game, best);
}

/* ---- Attack tokens -------------------------------------------------------- */

static int count_tokens(void)
{
    int count = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &active_game->entities[index];
        if (entity_is_live(entity) && entity->kind == ENTITY_KIND_ENEMY &&
            entity->ai_has_token &&
            !entity_has_flag(entity, ENTITY_FLAG_BOSS))
        {
            ++count;
        }
    }
    return count;
}

static int max_tokens(void)
{
    return ATTACK_TOKENS_BASE + game_joined_player_count(active_game) - 1;
}

static bool can_take_token(const entity_t *const entity)
{
    return entity->ai_has_token || entity_has_flag(entity, ENTITY_FLAG_BOSS) ||
           count_tokens() < max_tokens();
}

static void take_token(entity_t *const entity)
{
    entity->ai_has_token = true;
}

static void release_token(entity_t *const entity)
{
    entity->ai_has_token = false;
}

/* ---- Movement ------------------------------------------------------------- */

/* Writes move intent toward a goal; returns true once it has arrived. */
static bool move_toward(entity_t *const entity, const float goal_x,
                        const float goal_y, const float speed_fraction)
{
    const float dx = goal_x - entity->x;
    const float dy = goal_y - entity->y;
    const bool arrived_x = fabsf(dx) <= AI_ARRIVE_DISTANCE;
    const bool arrived_y = fabsf(dy) <= AI_ARRIVE_DISTANCE * 0.5f;
    entity->intent_move_x =
        arrived_x ? 0.0f : clamp_float(dx / 24.0f, -1.0f, 1.0f) * speed_fraction;
    entity->intent_move_y =
        arrived_y ? 0.0f : clamp_float(dy / 12.0f, -1.0f, 1.0f) * speed_fraction;
    return arrived_x && arrived_y;
}

static void face(entity_t *const entity, const entity_t *const target)
{
    if (target != NULL && fabsf(target->x - entity->x) > 1.0f)
    {
        entity->intent_face = target->x > entity->x ? 1 : -1;
    }
}

/* Keeps a goal x inside the visible screen. */
static float clamp_to_view(const float x)
{
    return clamp_float(x, camera_left(active_game) + SCREEN_INSET,
                       camera_right(active_game) - SCREEN_INSET);
}

/* Which side of the target this enemy is standing on (-1 left, +1 right). */
static float side_of(const entity_t *const entity, const entity_t *const target)
{
    return entity->x < target->x ? -1.0f : 1.0f;
}

static bool in_melee_range(const entity_t *const entity,
                           const entity_t *const target,
                           const attack_id_t attack)
{
    const attack_def_t *const def = combat_get_attack(attack);
    const float dx = fabsf(target->x - entity->x);
    const float dy = fabsf(target->y - entity->y);
    return dx >= MELEE_MIN_DISTANCE &&
           dx <= combat_attack_range(entity, attack) &&
           dy <= def->depth * entity->scale * MELEE_DEPTH_FRACTION;
}

/* ---- Running one attack ----------------------------------------------------
 * Shared by every attacking behavior: request the attack, wait while the
 * fighter performs it (keeping the combo button "held" if a chain is
 * wanted), succeed once it is over. */

static void begin_attack_behavior(entity_t *const entity, const float chance)
{
    entity->ai_timer = 0.0f;
    entity->ai_attack_started = false;
    entity->ai_chain_wanted = pl_random_chance(chance);
}

static pl_behavior_status_t run_attack(entity_t *const entity,
                                       const attack_id_t attack,
                                       const float delta_seconds)
{
    entity->ai_timer += delta_seconds;
    if (entity->state == FIGHTER_STATE_ATTACK)
    {
        entity->ai_attack_started = true;
        if (entity->ai_chain_wanted)
        {
            entity->intent_attack_buffer = INPUT_BUFFER_SECONDS;
        }
        return PL_BEHAVIOR_STATUS_RUNNING;
    }
    if (entity->ai_attack_started)
    {
        return PL_BEHAVIOR_STATUS_SUCCEEDED; /* finished or interrupted */
    }
    if (!fighter_is_actionable(entity) ||
        entity->ai_timer > AI_ATTACK_START_TIMEOUT)
    {
        return PL_BEHAVIOR_STATUS_FAILED;
    }
    face(entity, get_target(entity));
    entity->intent_forced_attack = attack;
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* ========================================================================== */
/* Behaviors                                                                  */
/* ========================================================================== */

/* ---- incapacitated: hurt, knocked, down or getting up --------------------- */

static bool incapacitated_relevant(void *const context)
{
    const entity_t *const entity = as_entity(context);
    return !fighter_is_actionable(entity) &&
           entity->state != FIGHTER_STATE_ATTACK;
}

static pl_behavior_status_t incapacitated_update(void *const context,
                                                 const float delta_seconds)
{
    (void)context;
    (void)delta_seconds;
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* ---- enter_screen: walk in from beyond the edge --------------------------- */

static bool enter_relevant(void *const context)
{
    return as_entity(context)->ai_entering;
}

static pl_behavior_status_t enter_update(void *const context,
                                         const float delta_seconds)
{
    (void)delta_seconds;
    entity_t *const entity = as_entity(context);
    const float left = camera_left(active_game);
    const float right = camera_right(active_game);

    if (entity->x > left + SCREEN_INSET && entity->x < right - SCREEN_INSET)
    {
        entity->ai_entering = false;
        entity->flags |= ENTITY_FLAG_CLAMP_TO_SCREEN;
        return PL_BEHAVIOR_STATUS_SUCCEEDED;
    }
    const float goal_x = entity->x < left ? left + AI_ENTER_INSET
                                          : right - AI_ENTER_INSET;
    move_toward(entity, goal_x, entity->y, 1.0f);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* ---- summon: bosses call in the gang at health thresholds ----------------- */

static bool summon_relevant(void *const context)
{
    const entity_t *const entity = as_entity(context);
    const enemy_def_t *const def = def_of(entity);
    if (def->summon_type == ENEMY_TYPE_COUNT ||
        entity->ai_summons_used >= def->max_summons)
    {
        return false;
    }
    const float threshold = entity->ai_summons_used == 0 ? SUMMON_FIRST_THRESHOLD
                                                         : SUMMON_SECOND_THRESHOLD;
    return (float)entity->health < (float)entity->max_health * threshold;
}

static void summon_enter(void *const context)
{
    entity_t *const entity = as_entity(context);
    const enemy_def_t *const def = def_of(entity);
    begin_attack_behavior(entity, 0.0f);
    entity->ai_summons_used += 1;
    for (int index = 0; index < BOSS_SUMMON_COUNT; ++index)
    {
        level_spawn_enemy(active_game, def->summon_type,
                          (index % 2) == 0 ? SPAWN_SIDE_LEFT : SPAWN_SIDE_RIGHT,
                          0.25f + 0.5f * (float)index, 0.5f, true);
    }
    audio_play(active_game, SFX_BOSS_ROAR, 0.05f);
}

static pl_behavior_status_t summon_update(void *const context,
                                          const float delta_seconds)
{
    return run_attack(as_entity(context), ATTACK_BOSS_TAUNT, delta_seconds);
}

/* ---- slam: shockwave when players crowd the boss -------------------------- */

static bool slam_relevant(void *const context)
{
    entity_t *const entity = as_entity(context);
    const entity_t *const target = get_target(entity);
    return target != NULL && entity->ai_cooldown_slam <= 0.0f &&
           fabsf(target->x - entity->x) < SLAM_DISTANCE * entity->scale &&
           fabsf(target->y - entity->y) < SLAM_DEPTH_TOLERANCE;
}

static void slam_enter(void *const context)
{
    begin_attack_behavior(as_entity(context), 0.0f);
}

static pl_behavior_status_t slam_update(void *const context,
                                        const float delta_seconds)
{
    entity_t *const entity = as_entity(context);
    return run_attack(entity, def_of(entity)->slam_attack, delta_seconds);
}

static void slam_exit(void *const context, const pl_behavior_status_t status)
{
    (void)status;
    entity_t *const entity = as_entity(context);
    entity->ai_cooldown_slam = def_of(entity)->slam_cooldown;
}

/* ---- charge: long rush along a lined up lane ------------------------------ */

static bool charge_relevant(void *const context)
{
    entity_t *const entity = as_entity(context);
    const entity_t *const target = get_target(entity);
    if (target == NULL || entity->ai_cooldown_charge > 0.0f)
    {
        return false;
    }
    const float dx = fabsf(target->x - entity->x);
    return dx > CHARGE_MIN_DISTANCE && dx < CHARGE_MAX_DISTANCE &&
           fabsf(target->y - entity->y) < CHARGE_DEPTH_TOLERANCE;
}

static void charge_enter(void *const context)
{
    begin_attack_behavior(as_entity(context), 0.0f);
}

static pl_behavior_status_t charge_update(void *const context,
                                          const float delta_seconds)
{
    entity_t *const entity = as_entity(context);
    return run_attack(entity, def_of(entity)->charge_attack, delta_seconds);
}

static void charge_exit(void *const context, const pl_behavior_status_t status)
{
    (void)status;
    entity_t *const entity = as_entity(context);
    entity->ai_cooldown_charge = def_of(entity)->charge_cooldown;
}

/* ---- throw: lob a bottle from range --------------------------------------- */

static bool throw_relevant(void *const context)
{
    entity_t *const entity = as_entity(context);
    const entity_t *const target = get_target(entity);
    if (target == NULL || entity->ai_cooldown_ranged > 0.0f)
    {
        return false;
    }
    const float dx = fabsf(target->x - entity->x);
    return dx > THROW_MIN_DISTANCE && dx < THROW_MAX_DISTANCE &&
           fabsf(target->y - entity->y) < THROW_DEPTH_TOLERANCE;
}

static void throw_enter(void *const context)
{
    begin_attack_behavior(as_entity(context), 0.0f);
}

static pl_behavior_status_t throw_update(void *const context,
                                         const float delta_seconds)
{
    entity_t *const entity = as_entity(context);
    return run_attack(entity, def_of(entity)->ranged_attack, delta_seconds);
}

static void throw_exit(void *const context, const pl_behavior_status_t status)
{
    (void)status;
    entity_t *const entity = as_entity(context);
    entity->ai_cooldown_ranged = def_of(entity)->ranged_cooldown;
}

/* ---- melee: swing when in reach (holds an attack token) ------------------- */

static bool melee_relevant(void *const context)
{
    entity_t *const entity = as_entity(context);
    const entity_t *const target = get_target(entity);
    return target != NULL && entity->ai_cooldown_melee <= 0.0f &&
           in_melee_range(entity, target, def_of(entity)->melee_attack) &&
           can_take_token(entity);
}

static void melee_enter(void *const context)
{
    entity_t *const entity = as_entity(context);
    take_token(entity);
    begin_attack_behavior(entity, def_of(entity)->chain_chance);
}

static pl_behavior_status_t melee_update(void *const context,
                                         const float delta_seconds)
{
    entity_t *const entity = as_entity(context);
    return run_attack(entity, def_of(entity)->melee_attack, delta_seconds);
}

static void melee_exit(void *const context, const pl_behavior_status_t status)
{
    (void)status;
    entity_t *const entity = as_entity(context);
    release_token(entity);
    /* A little randomness keeps a crowd from swinging in lockstep. */
    entity->ai_cooldown_melee =
        def_of(entity)->melee_cooldown * pl_random_float_range(0.8f, 1.3f);
}

/* ---- approach: close in on the target (holds an attack token) ------------- */

static bool approach_relevant(void *const context)
{
    entity_t *const entity = as_entity(context);
    return get_target(entity) != NULL && can_take_token(entity);
}

static void approach_enter(void *const context)
{
    take_token(as_entity(context));
}

static pl_behavior_status_t approach_update(void *const context,
                                            const float delta_seconds)
{
    (void)delta_seconds;
    entity_t *const entity = as_entity(context);
    const entity_t *const target = get_target(entity);
    if (target == NULL)
    {
        return PL_BEHAVIOR_STATUS_FAILED;
    }
    const float range = combat_attack_range(entity, def_of(entity)->melee_attack);
    const float goal_x = clamp_to_view(target->x + side_of(entity, target) *
                                                       range *
                                                       APPROACH_RANGE_FRACTION);
    entity->intent_run = fabsf(goal_x - entity->x) > APPROACH_RUN_DISTANCE;
    move_toward(entity, goal_x, target->y, 1.0f);
    face(entity, target);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static void approach_exit(void *const context, const pl_behavior_status_t status)
{
    (void)status;
    release_token(as_entity(context));
}

/* ---- keep_distance: ranged enemies stay at throwing range ----------------- */

static bool keep_distance_relevant(void *const context)
{
    return get_target(as_entity(context)) != NULL;
}

static pl_behavior_status_t keep_distance_update(void *const context,
                                                 const float delta_seconds)
{
    (void)delta_seconds;
    entity_t *const entity = as_entity(context);
    const entity_t *const target = get_target(entity);
    if (target == NULL)
    {
        return PL_BEHAVIOR_STATUS_FAILED;
    }
    float side = side_of(entity, target);
    float goal_x = target->x + side * AI_RANGED_DISTANCE;
    if (goal_x < camera_left(active_game) + SCREEN_INSET ||
        goal_x > camera_right(active_game) - SCREEN_INSET)
    {
        side = -side; /* cornered: go around to the other side */
        goal_x = target->x + side * AI_RANGED_DISTANCE;
    }
    move_toward(entity, clamp_to_view(goal_x), target->y, 1.0f);
    face(entity, target);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* ---- surround: wait for a token at a polite distance ---------------------- */

static bool surround_relevant(void *const context)
{
    return get_target(as_entity(context)) != NULL;
}

static pl_behavior_status_t surround_update(void *const context,
                                            const float delta_seconds)
{
    (void)delta_seconds;
    entity_t *const entity = as_entity(context);
    const entity_t *const target = get_target(entity);
    if (target == NULL)
    {
        return PL_BEHAVIOR_STATUS_FAILED;
    }

    const float spread = (float)(entity->ai_slot % 3) * (AI_SURROUND_JITTER * 0.5f);
    float side = side_of(entity, target);
    float goal_x = target->x + side * (AI_SURROUND_DISTANCE + spread);
    if (goal_x < camera_left(active_game) + SCREEN_INSET ||
        goal_x > camera_right(active_game) - SCREEN_INSET)
    {
        side = -side;
        goal_x = target->x + side * (AI_SURROUND_DISTANCE + spread);
    }
    const float depth_offset =
        (entity->ai_slot % 2) == 0 ? SURROUND_DEPTH_OFFSET : -SURROUND_DEPTH_OFFSET;
    const float goal_y =
        clamp_float(target->y + depth_offset, FLOOR_TOP_Y, FLOOR_BOTTOM_Y);
    move_toward(entity, clamp_to_view(goal_x), goal_y, SURROUND_SPEED);
    face(entity, target);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* ---- idle ----------------------------------------------------------------- */

static pl_behavior_status_t idle_update(void *const context,
                                        const float delta_seconds)
{
    (void)context;
    (void)delta_seconds;
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* ========================================================================== */
/* Tree construction                                                          */
/* ========================================================================== */

static int add_action(const pl_behavior_node_config_t *const config)
{
    const int node = pl_behavior_add_action(&behavior_tree, config);
    pl_behavior_add_child(&behavior_tree, nodes.root, node);
    return node;
}

static void build_tree(void)
{
    pl_behavior_tree_init(&behavior_tree);

    const pl_behavior_node_config_t root_config = { .name = "root" };
    nodes.root = pl_behavior_add_decider(&behavior_tree,
                                         PL_BEHAVIOR_NODE_PRIORITY, &root_config);
    pl_behavior_set_root(&behavior_tree, nodes.root);

    /* Children in priority order: earlier entries interrupt later ones. */
    const pl_behavior_node_config_t incapacitated = {
        .name = "incapacitated",
        .relevance = incapacitated_relevant,
        .update = incapacitated_update,
    };
    nodes.incapacitated = add_action(&incapacitated);

    const pl_behavior_node_config_t enter_screen = {
        .name = "enter_screen",
        .relevance = enter_relevant,
        .update = enter_update,
    };
    nodes.enter_screen = add_action(&enter_screen);

    const pl_behavior_node_config_t summon = {
        .name = "summon",
        .relevance = summon_relevant,
        .enter = summon_enter,
        .update = summon_update,
        .flags = PL_BEHAVIOR_FLAG_NON_INTERRUPTIBLE,
    };
    nodes.summon = add_action(&summon);

    const pl_behavior_node_config_t slam = {
        .name = "slam",
        .relevance = slam_relevant,
        .enter = slam_enter,
        .update = slam_update,
        .exit = slam_exit,
        .flags = PL_BEHAVIOR_FLAG_NON_INTERRUPTIBLE,
    };
    nodes.slam = add_action(&slam);

    const pl_behavior_node_config_t charge = {
        .name = "charge",
        .relevance = charge_relevant,
        .enter = charge_enter,
        .update = charge_update,
        .exit = charge_exit,
        .flags = PL_BEHAVIOR_FLAG_NON_INTERRUPTIBLE,
    };
    nodes.charge = add_action(&charge);

    const pl_behavior_node_config_t throw_bottle = {
        .name = "throw",
        .relevance = throw_relevant,
        .enter = throw_enter,
        .update = throw_update,
        .exit = throw_exit,
        .flags = PL_BEHAVIOR_FLAG_NON_INTERRUPTIBLE,
    };
    nodes.throw_bottle = add_action(&throw_bottle);

    const pl_behavior_node_config_t melee = {
        .name = "melee",
        .relevance = melee_relevant,
        .enter = melee_enter,
        .update = melee_update,
        .exit = melee_exit,
        .flags = PL_BEHAVIOR_FLAG_NON_INTERRUPTIBLE,
    };
    nodes.melee = add_action(&melee);

    const pl_behavior_node_config_t approach = {
        .name = "approach",
        .relevance = approach_relevant,
        .enter = approach_enter,
        .update = approach_update,
        .exit = approach_exit,
        .max_run_seconds = 3.5f,
        .cooldown_seconds = 0.4f,
    };
    nodes.approach = add_action(&approach);

    const pl_behavior_node_config_t keep_distance = {
        .name = "keep_distance",
        .relevance = keep_distance_relevant,
        .update = keep_distance_update,
        .max_run_seconds = 2.5f,
    };
    nodes.keep_distance = add_action(&keep_distance);

    const pl_behavior_node_config_t surround = {
        .name = "surround",
        .relevance = surround_relevant,
        .update = surround_update,
        .max_run_seconds = 2.0f,
    };
    nodes.surround = add_action(&surround);

    const pl_behavior_node_config_t idle = {
        .name = "idle",
        .update = idle_update,
        .max_run_seconds = 0.5f,
    };
    nodes.idle = add_action(&idle);
}

/* One style per enemy type: switch off every branch the roster entry has no
 * move for.  This is what makes a punk a punk and a boss a boss. */
static void build_styles(void)
{
    for (int type = 0; type < ENEMY_TYPE_COUNT; ++type)
    {
        pl_behavior_style_t *const style = &behavior_styles[type];
        const enemy_def_t *const def = roster_get_enemy((enemy_type_t)type);
        pl_behavior_style_init(style, NULL);

        if (def->summon_type == ENEMY_TYPE_COUNT || def->max_summons <= 0)
        {
            pl_behavior_style_set(style, nodes.summon, PL_BEHAVIOR_STYLE_DISABLE);
        }
        if (def->slam_attack == ATTACK_NONE)
        {
            pl_behavior_style_set(style, nodes.slam, PL_BEHAVIOR_STYLE_DISABLE);
        }
        if (def->charge_attack == ATTACK_NONE)
        {
            pl_behavior_style_set(style, nodes.charge, PL_BEHAVIOR_STYLE_DISABLE);
        }
        if (def->ranged_attack == ATTACK_NONE)
        {
            pl_behavior_style_set(style, nodes.throw_bottle,
                                  PL_BEHAVIOR_STYLE_DISABLE);
            pl_behavior_style_set(style, nodes.keep_distance,
                                  PL_BEHAVIOR_STYLE_DISABLE);
        }
        else
        {
            /* Ranged enemies never walk up to brawl; they only swing at
             * players who come to them. */
            pl_behavior_style_set(style, nodes.approach,
                                  PL_BEHAVIOR_STYLE_DISABLE);
        }
        if (def->melee_attack == ATTACK_NONE)
        {
            pl_behavior_style_set(style, nodes.melee, PL_BEHAVIOR_STYLE_DISABLE);
            pl_behavior_style_set(style, nodes.approach,
                                  PL_BEHAVIOR_STYLE_DISABLE);
        }
    }
}

void ai_init(void)
{
    if (behavior_ready)
    {
        return;
    }
    build_tree();
    build_styles();
    behavior_ready = true;
}

/* ========================================================================== */
/* Runtime                                                                    */
/* ========================================================================== */

bool ai_attach_brain(game_t *const game, entity_t *const entity)
{
    for (int brain = 0; brain < MAX_BRAINS; ++brain)
    {
        if (!game->brain_used[brain])
        {
            game->brain_used[brain] = true;
            entity->brain_index = brain;
            pl_behavior_actor_init(&game->brains[brain], &behavior_tree,
                                   &behavior_styles[entity->enemy_type], entity);
            return true;
        }
    }
    return false;
}

static float cool(const float value, const float delta_seconds)
{
    return value > delta_seconds ? value - delta_seconds : 0.0f;
}

void ai_update(game_t *const game, const float delta_seconds)
{
    active_game = game;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity) || entity->kind != ENTITY_KIND_ENEMY ||
            entity->brain_index < 0)
        {
            continue;
        }

        /* Intent is rebuilt from scratch every tick. */
        entity->intent_move_x = 0.0f;
        entity->intent_move_y = 0.0f;
        entity->intent_run = false;
        entity->intent_face = 0;
        entity->intent_forced_attack = ATTACK_NONE;
        entity->intent_attack_buffer = 0.0f;

        if (entity->state == FIGHTER_STATE_DEAD)
        {
            release_token(entity);
            continue;
        }
        /* Frozen in hitstop: thinking resumes when the fighter does. */
        if (entity->hitstop_time > 0.0f)
        {
            continue;
        }

        entity->ai_cooldown_melee = cool(entity->ai_cooldown_melee, delta_seconds);
        entity->ai_cooldown_charge = cool(entity->ai_cooldown_charge, delta_seconds);
        entity->ai_cooldown_slam = cool(entity->ai_cooldown_slam, delta_seconds);
        entity->ai_cooldown_ranged = cool(entity->ai_cooldown_ranged, delta_seconds);

        entity->ai_retarget_timer -= delta_seconds;
        if (entity->ai_retarget_timer <= 0.0f || get_target(entity) == NULL)
        {
            pick_target(entity);
            entity->ai_retarget_timer = AI_RETARGET_SECONDS;
        }

        pl_behavior_actor_tick(&game->brains[entity->brain_index], delta_seconds);
    }
    active_game = NULL;
}

const char *ai_debug_behavior_name(const game_t *const game,
                                   const entity_t *const entity)
{
    if (entity->brain_index < 0)
    {
        return "";
    }
    int path[PL_BEHAVIOR_MAX_DEPTH];
    const int length = pl_behavior_actor_get_active_path(
        &game->brains[entity->brain_index], path, PL_BEHAVIOR_MAX_DEPTH);
    if (length <= 0)
    {
        return "-";
    }
    return pl_behavior_get_node_name(&behavior_tree, path[length - 1]);
}
