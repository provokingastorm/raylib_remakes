/*
 * dustbowl_outlaw.c
 * ----------------------------------------------------------------------------
 * A small Nuclear Throne inspired top-down shooter with a Wild West theme,
 * written in C99 on top of raylib (4.0 or newer; developed against 5.0).
 *
 * You are a lone cowboy armed with a pump shotgun.  Outlaws and rattlesnakes
 * pour in from every direction across the dusty plains.  Survive as long as you
 * can and gun down as many as possible.
 *
 * Controls
 *   W A S D / arrow keys ..... move
 *   mouse .................... aim
 *   left mouse button ........ fire (hold for repeated fire)
 *   R ........................ reload
 *   Q / mouse wheel .......... switch weapon (once you own the pistol)
 *   ENTER .................... start / restart
 *   ESC ...................... quit
 *
 * Gameplay rules
 *   - The player has 100 health.
 *   - The shotgun holds 10 shells.  Each shell fires a spread of pellets.
 *   - Defeated bandits may drop an old frontier pistol.  It holds 12 rounds
 *     in a clip and fires single, accurate, hard-hitting shots.
 *   - When the magazine is empty the weapon reloads automatically.
 *   - Whiskey bottles dropped by defeated enemies restore some health.
 *
 * Code conventions
 *   - snake_case for every identifier we define (raylib's own API keeps its
 *     PascalCase names, we cannot change those).
 *   - No magic numbers: every tunable value is a #define near the top.
 *   - const is used on every variable that is never reassigned.
 *   - C has no references, so "pass by reference" is expressed with
 *     `const T *const` (read only) and `T *const` (mutable) pointers.  Tiny
 *     value types (Vector2, Color, int, float) are passed by value.
 *   - All visuals are drawn from raylib primitives, so no asset files needed.
 *
 * Build
 *   Uses CMake: the game links petelib (../petelib), which links raylib.
 *     cmake -S . -B build
 *     cmake --build build
 *
 * Hot reload (DUSTBOWL_HOT_RELOAD, on by default)
 *   This file and dustbowl_graphics.c build into the dustbowl_game shared
 *   library; dustbowl_host.c owns the window and the game memory and reloads
 *   the library whenever it changes.  While the game runs, rebuild just the
 *   game code and the change appears within a moment:
 *     cmake --build build --target dustbowl_game
 *   See dustbowl_api.h for the rules game code must follow.
 * ----------------------------------------------------------------------------
 */

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "raylib.h"
#include "raymath.h"

#include "petelib.h"

#include "dustbowl_api.h"
#include "dustbowl_graphics.h"
#include "dustbowl_outlaw.h"

/* ========================================================================== */
/* Weapon table                                                               */
/* ========================================================================== */

const weapon_definition_t weapon_definitions[WEAPON_TYPE_COUNT] =
{
    [WEAPON_TYPE_SHOTGUN] =
    {
        .display_name = "SHOTGUN",
                              .max_rounds = SHOTGUN_MAX_SHELLS,
                              .projectiles_per_shot = SHOTGUN_PELLETS_PER_SHOT,
                              .spread_radians = SHOTGUN_SPREAD_RADIANS,
                              .projectile_speed = SHOTGUN_PELLET_SPEED,
                              .projectile_speed_jitter = SHOTGUN_PELLET_SPEED_JITTER,
                              .projectile_lifetime_seconds = SHOTGUN_PELLET_LIFETIME,
                              .projectile_damage = SHOTGUN_PELLET_DAMAGE,
                              .projectile_knockback = PLAYER_PELLET_KNOCKBACK,
                              .fire_cooldown_seconds = SHOTGUN_FIRE_COOLDOWN,
                              .reload_seconds = SHOTGUN_RELOAD_SECONDS,
                              .recoil_knockback = SHOTGUN_RECOIL_KNOCKBACK,
                              .recoil_visual_pixels = GUN_RECOIL_VISUAL_PIXELS,
                              .screen_shake_on_fire = SHAKE_ON_FIRE,
                              .gun_start_offset = GUN_START_OFFSET,
                              .gun_total_length = GUN_TOTAL_LENGTH,
                              .hud_icon_width = SHELL_ICON_WIDTH,
                              .hud_icon_height = SHELL_ICON_HEIGHT,
                              .hud_icon_gap = SHELL_ICON_GAP,
                              .hud_icon_base_height = SHELL_BASE_HEIGHT
                              }
                              ,
    [WEAPON_TYPE_PISTOL] =
    {
        .display_name = "FRONTIER PISTOL",
                             .max_rounds = PISTOL_MAX_ROUNDS,
                             .projectiles_per_shot = PISTOL_BULLETS_PER_SHOT,
                             .spread_radians = PISTOL_SPREAD_RADIANS,
                             .projectile_speed = PISTOL_BULLET_SPEED,
                             .projectile_speed_jitter = PISTOL_BULLET_SPEED_JITTER,
                             .projectile_lifetime_seconds = PISTOL_BULLET_LIFETIME,
                             .projectile_damage = PISTOL_BULLET_DAMAGE,
                             .projectile_knockback = PISTOL_BULLET_KNOCKBACK,
                             .fire_cooldown_seconds = PISTOL_FIRE_COOLDOWN,
                             .reload_seconds = PISTOL_RELOAD_SECONDS,
                             .recoil_knockback = PISTOL_RECOIL_KNOCKBACK,
                             .recoil_visual_pixels = PISTOL_RECOIL_VISUAL_PIXELS,
                             .screen_shake_on_fire = PISTOL_SHAKE_ON_FIRE,
                             .gun_start_offset = PISTOL_START_OFFSET,
                             .gun_total_length = PISTOL_TOTAL_LENGTH,
                             .hud_icon_width = BULLET_ICON_WIDTH,
                             .hud_icon_height = BULLET_ICON_HEIGHT,
                             .hud_icon_gap = BULLET_ICON_GAP,
                             .hud_icon_base_height = BULLET_CASE_HEIGHT
                             }
}
;

const weapon_definition_t *get_equipped_weapon(const player_t *const player)
{
    return &weapon_definitions[player->equipped_weapon];
}

/* ========================================================================== */
/* Small utility helpers                                                      */
/* ========================================================================== */

/* Random numbers and vector math come from petelib (pl_ prefix). */

/* True when a world position (grown by margin) is inside the fenced area. */
static bool is_position_inside_playable_area(const Vector2 position, const float margin)
{
    const float min_x = WORLD_BORDER_THICKNESS + margin;
    const float min_y = WORLD_BORDER_THICKNESS + margin;
    const float max_x = WORLD_WIDTH_PIXELS - WORLD_BORDER_THICKNESS - margin;
    const float max_y = WORLD_HEIGHT_PIXELS - WORLD_BORDER_THICKNESS - margin;
    return position.x >= min_x && position.x <= max_x && position.y >= min_y && position.y <= max_y;
}

/* Keeps a circle of the given radius inside the fenced area. */
static void clamp_circle_to_playable_area(Vector2 *const position, const float radius)
{
    const float min_x = WORLD_BORDER_THICKNESS + radius;
    const float min_y = WORLD_BORDER_THICKNESS + radius;
    const float max_x = WORLD_WIDTH_PIXELS - WORLD_BORDER_THICKNESS - radius;
    const float max_y = WORLD_HEIGHT_PIXELS - WORLD_BORDER_THICKNESS - radius;
    position->x = Clamp(position->x, min_x, max_x);
    position->y = Clamp(position->y, min_y, max_y);
}

/* Pushes a moving circle out of every solid prop it overlaps. */
static void push_circle_out_of_props(Vector2 *const position, const float radius,
                                     const prop_t *const props, const int prop_count)
{
    for (int prop_index = 0; prop_index < prop_count; ++prop_index)
    {
        const prop_t *const prop = &props[prop_index];
        const Vector2 offset = Vector2Subtract(*position, prop->position);
        const float distance = Vector2Length(offset);
        const float minimum_distance = radius + prop->radius;

        if (distance < minimum_distance)
        {
            /* If centers coincide exactly, pick an arbitrary push direction. */
            const Vector2 push_direction = (distance > SMALL_DISTANCE_EPSILON)
                                               ? Vector2Scale(offset, 1.0f / distance)
                                               : (Vector2)
                                               {
                                                   1.0f, 0.0f
                                               }
                                               ;
            *position = Vector2Add(prop->position, Vector2Scale(push_direction, minimum_distance));
        }
    }
}

/* ========================================================================== */
/* Object pools: find a free slot                                             */
/* ========================================================================== */

static bullet_t *find_inactive_bullet(bullet_t *const bullets, const int count)
{
    for (int index = 0; index < count; ++index)
    {
        if (!bullets[index].is_active)
        {
            return &bullets[index];
        }
    }
    return NULL;
}

static enemy_t *find_inactive_enemy(enemy_t *const enemies, const int count)
{
    for (int index = 0; index < count; ++index)
    {
        if (!enemies[index].is_active)
        {
            return &enemies[index];
        }
    }
    return NULL;
}

static pickup_t *find_inactive_pickup(pickup_t *const pickups, const int count)
{
    for (int index = 0; index < count; ++index)
    {
        if (!pickups[index].is_active)
        {
            return &pickups[index];
        }
    }
    return NULL;
}

static particle_t *find_inactive_particle(particle_t *const particles, const int count)
{
    for (int index = 0; index < count; ++index)
    {
        if (!particles[index].is_active)
        {
            return &particles[index];
        }
    }
    return NULL;
}

/* ========================================================================== */
/* Particles                                                                  */
/* ========================================================================== */

/* Emits a burst of particles described by the config. */
static void spawn_particle_burst(game_t *const game, const Vector2 origin,
                                 const particle_burst_config_t *const config)
{
    for (int index = 0; index < config->particle_count; ++index)
    {
        particle_t *const particle = find_inactive_particle(game->particles, MAX_PARTICLES);
        if (particle == NULL)
        {
            return; /* pool exhausted, silently skip the remaining particles */
        }

        const float angle =
            config->direction_radians +
            pl_random_float_range(-config->cone_radians * HALF, config->cone_radians * HALF);
        const float speed = pl_random_float_range(config->min_speed, config->max_speed);
        const float lifetime =
            pl_random_float_range(config->min_lifetime_seconds, config->max_lifetime_seconds);

        particle->is_active = true;
        particle->position = origin;
        particle->velocity = Vector2Scale(pl_vector2_from_angle(angle), speed);
        particle->life_remaining_seconds = lifetime;
        particle->life_total_seconds = lifetime;
        particle->size_pixels = config->size_pixels;
        particle->color = config->color;
    }
}

/* Dust / blood burst that flies out in every direction. */
static void spawn_radial_burst(game_t *const game, const Vector2 origin, const int count,
                               const Color color)
{
    const particle_burst_config_t config =
    {
        .particle_count = count,
                                             .color = color,
                                             .direction_radians = 0.0f,
                                             .cone_radians = FULL_CIRCLE_RADIANS,
                                             .min_speed = BURST_MIN_SPEED,
                                             .max_speed = BURST_MAX_SPEED,
                                             .min_lifetime_seconds = BURST_MIN_LIFETIME,
                                             .max_lifetime_seconds = BURST_MAX_LIFETIME,
                                             .size_pixels = BURST_PARTICLE_SIZE
                                             }
                                             ;
    spawn_particle_burst(game, origin, &config);
}

/* Gun smoke that sprays forward out of the barrel. */
static void spawn_muzzle_smoke(game_t *const game, const Vector2 origin,
                               const float aim_angle_radians)
{
    const particle_burst_config_t config =
    {
        .particle_count = MUZZLE_SMOKE_PARTICLE_COUNT,
                                             .color = COLOR_DUST,
                                             .direction_radians = aim_angle_radians,
                                             .cone_radians = MUZZLE_SMOKE_CONE_RADIANS,
                                             .min_speed = SMOKE_MIN_SPEED,
                                             .max_speed = SMOKE_MAX_SPEED,
                                             .min_lifetime_seconds = SMOKE_MIN_LIFETIME,
                                             .max_lifetime_seconds = SMOKE_MAX_LIFETIME,
                                             .size_pixels = SMOKE_PARTICLE_SIZE
                                             }
                                             ;
    spawn_particle_burst(game, origin, &config);
}

/* A single brass shell casing ejected sideways from the shotgun. */
static void spawn_shell_casing(game_t *const game, const Vector2 origin,
                               const float aim_angle_radians)
{
    const particle_burst_config_t config =
    {
        .particle_count = 1,
                                             .color = COLOR_BRASS,
                                             .direction_radians =
                                                 aim_angle_radians + SHELL_CASING_EJECT_ANGLE,
                                             .cone_radians = MUZZLE_SMOKE_CONE_RADIANS,
                                             .min_speed = SHELL_CASING_SPEED * HALF,
                                             .max_speed = SHELL_CASING_SPEED,
                                             .min_lifetime_seconds = SHELL_CASING_LIFETIME * HALF,
                                             .max_lifetime_seconds = SHELL_CASING_LIFETIME,
                                             .size_pixels = SHELL_CASING_SIZE
                                             }
                                             ;
    spawn_particle_burst(game, origin, &config);
}

static void update_particles(game_t *const game, const float delta_seconds)
{
    for (int index = 0; index < MAX_PARTICLES; ++index)
    {
        particle_t *const particle = &game->particles[index];
        if (!particle->is_active)
        {
            continue;
        }

        particle->life_remaining_seconds -= delta_seconds;
        if (particle->life_remaining_seconds <= 0.0f)
        {
            particle->is_active = false;
            continue;
        }

        particle->position =
            Vector2Add(particle->position, Vector2Scale(particle->velocity, delta_seconds));
        particle->velocity = pl_decay_velocity(particle->velocity, PARTICLE_DRAG, delta_seconds);
    }
}

/* ========================================================================== */
/* Enemy helpers                                                              */
/* ========================================================================== */

static float get_enemy_radius(const enemy_t *const enemy)
{
    return (enemy->type == ENEMY_TYPE_BANDIT) ? BANDIT_RADIUS : SNAKE_RADIUS;
}

static void add_screen_shake(game_t *const game, const float magnitude)
{
    if (magnitude > game->shake_magnitude)
    {
        game->shake_magnitude = magnitude;
    }
}

/* Chooses a spawn spot just outside the visible area and activates an enemy. */
static void spawn_enemy(game_t *const game)
{
    enemy_t *const enemy = find_inactive_enemy(game->enemies, MAX_ENEMIES);
    if (enemy == NULL)
    {
        return; /* arena is full */
    }

    /* Try several random angles until one lands inside the fenced area. */
    Vector2 spawn_position =
    {
        0.0f, 0.0f
    }
    ;
    bool found_spawn_position = false;
    for (int attempt = 0; attempt < SPAWN_ATTEMPTS && !found_spawn_position; ++attempt)
    {
        const float angle = pl_random_float_range(0.0f, FULL_CIRCLE_RADIANS);
        const float distance = pl_random_float_range(SPAWN_DISTANCE_MIN, SPAWN_DISTANCE_MAX);
        const Vector2 candidate =
            Vector2Add(game->player.position, Vector2Scale(pl_vector2_from_angle(angle), distance));

        if (is_position_inside_playable_area(candidate, SPAWN_EDGE_MARGIN))
        {
            spawn_position = candidate;
            found_spawn_position = true;
        }
    }
    if (!found_spawn_position)
    {
        return;
    }

    /* Bandits become more common the longer the player survives. */
    const float bandit_chance =
        fminf(BANDIT_CHANCE_MAX,
              BANDIT_CHANCE_BASE + BANDIT_CHANCE_GROWTH_PER_SEC * game->survival_time_seconds);
    const bool is_bandit = pl_random_chance(bandit_chance);

    *enemy = (enemy_t)
    {
        0
    }
    ;
    enemy->is_active = true;
    enemy->type = is_bandit ? ENEMY_TYPE_BANDIT : ENEMY_TYPE_SNAKE;
    enemy->position = spawn_position;
    enemy->health = is_bandit ? BANDIT_MAX_HEALTH : SNAKE_MAX_HEALTH;
    enemy->strafe_direction = pl_random_chance(HALF) ? 1.0f : -1.0f;
    enemy->attack_cooldown_remaining_seconds =
        pl_random_float_range(0.0f, BANDIT_FIRST_SHOT_DELAY_MAX);
}

/* Fires one enemy bullet from the enemy towards the player. */
static void fire_enemy_bullet(game_t *const game, const enemy_t *const enemy)
{
    bullet_t *const bullet = find_inactive_bullet(game->enemy_bullets, MAX_ENEMY_BULLETS);
    if (bullet == NULL)
    {
        return;
    }

    const Vector2 to_player = Vector2Subtract(game->player.position, enemy->position);
    const float aim_angle =
        atan2f(to_player.y, to_player.x) +
        pl_random_float_range(-BANDIT_AIM_ERROR_RADIANS, BANDIT_AIM_ERROR_RADIANS);
    const Vector2 direction = pl_vector2_from_angle(aim_angle);

    bullet->is_active = true;
    bullet->position = Vector2Add(
        enemy->position, Vector2Scale(direction, BANDIT_RADIUS + BANDIT_GUN_LENGTH * HALF));
    bullet->velocity = Vector2Scale(direction, ENEMY_BULLET_SPEED);
    bullet->life_remaining_seconds = ENEMY_BULLET_LIFETIME;
}

/* ========================================================================== */
/* Player damage / death                                                      */
/* ========================================================================== */

static void damage_player(game_t *const game, const int damage_amount,
                          const Vector2 damage_source_position)
{
    player_t *const player = &game->player;
    if (player->invulnerable_remaining_seconds > 0.0f || player->health <= 0)
    {
        return;
    }

    player->health -= damage_amount;
    player->invulnerable_remaining_seconds = PLAYER_INVULNERABLE_SECONDS;

    /* Shove the player away from whatever hurt them. */
    const Vector2 away_direction =
        pl_vector2_safe_normalize(Vector2Subtract(player->position, damage_source_position));
    player->knockback_velocity = Vector2Add(
        player->knockback_velocity, Vector2Scale(away_direction, PLAYER_HIT_KNOCKBACK_SPEED));

    add_screen_shake(game, SHAKE_ON_PLAYER_HIT);
    spawn_radial_burst(game, player->position, PLAYER_HIT_PARTICLE_COUNT, COLOR_BLOOD);

    if (player->health <= 0)
    {
        player->health = 0;
        game->state = GAME_STATE_GAME_OVER;
    }
}

/* Places a pickup of the given type on the ground (if the pool has room). */
static void spawn_pickup(game_t *const game, const pickup_type_t type, const Vector2 position)
{
    pickup_t *const pickup = find_inactive_pickup(game->pickups, MAX_PICKUPS);
    if (pickup == NULL)
    {
        return;
    }
    pickup->is_active = true;
    pickup->type = type;
    pickup->position = position;
    pickup->bob_time_seconds = pl_random_float_range(0.0f, FULL_CIRCLE_RADIANS);
}

static bool is_pickup_type_on_ground(const game_t *const game, const pickup_type_t type)
{
    for (int index = 0; index < MAX_PICKUPS; ++index)
    {
        if (game->pickups[index].is_active && game->pickups[index].type == type)
        {
            return true;
        }
    }
    return false;
}

/* Marks an enemy dead, spawns effects and maybe drops a pickup. */
static void kill_enemy(game_t *const game, enemy_t *const enemy)
{
    enemy->is_active = false;
    game->enemies_defeated += 1;

    spawn_radial_burst(game, enemy->position, DEATH_DUST_PARTICLE_COUNT, COLOR_DUST);
    spawn_radial_burst(game, enemy->position, DEATH_BLOOD_PARTICLE_COUNT, COLOR_BLOOD);
    add_screen_shake(game, SHAKE_ON_ENEMY_DEATH);

    /* Bandits carry pistols: one may drop until the player owns one. */
    const bool can_drop_pistol = enemy->type == ENEMY_TYPE_BANDIT &&
                                 !game->player.is_weapon_owned[WEAPON_TYPE_PISTOL] &&
                                 !is_pickup_type_on_ground(game, PICKUP_TYPE_PISTOL);
    if (can_drop_pistol && pl_random_chance(PISTOL_DROP_CHANCE))
    {
        spawn_pickup(game, PICKUP_TYPE_PISTOL, enemy->position);
    }
    else if (pl_random_chance(PICKUP_DROP_CHANCE))
    {
        spawn_pickup(game, PICKUP_TYPE_WHISKEY, enemy->position);
    }
}

/* ========================================================================== */
/* Game setup                                                                 */
/* ========================================================================== */

static void reset_player(player_t *const player)
{
    *player = (player_t)
    {
        0
    }
    ;
    player->position = (Vector2)
    {
        WORLD_WIDTH_PIXELS * HALF, WORLD_HEIGHT_PIXELS * HALF
    }
    ;
    player->health = PLAYER_MAX_HEALTH;
    player->equipped_weapon = WEAPON_TYPE_SHOTGUN;
    player->is_weapon_owned[WEAPON_TYPE_SHOTGUN] = true;
    for (int weapon = 0; weapon < WEAPON_TYPE_COUNT; ++weapon)
    {
        player->rounds_loaded[weapon] = weapon_definitions[weapon].max_rounds;
    }
}

/* Scatters cacti, rocks and barrels, keeping the player spawn area clear. */
static void generate_props(game_t *const game)
{
    const Vector2 world_center =
    {
        WORLD_WIDTH_PIXELS * HALF, WORLD_HEIGHT_PIXELS * HALF
    }
    ;
    game->prop_count = 0;

    for (int attempt = 0; attempt < PROP_PLACEMENT_ATTEMPTS && game->prop_count < MAX_PROPS;
         ++attempt)
    {
        const Vector2 candidate =
        {
            pl_random_float_range(WORLD_BORDER_THICKNESS + PROP_EDGE_MARGIN,
                                  WORLD_WIDTH_PIXELS - WORLD_BORDER_THICKNESS - PROP_EDGE_MARGIN),
            pl_random_float_range(WORLD_BORDER_THICKNESS + PROP_EDGE_MARGIN,
                                  WORLD_HEIGHT_PIXELS - WORLD_BORDER_THICKNESS - PROP_EDGE_MARGIN)
        }
        ;
        if (Vector2Distance(candidate, world_center) < PROP_CLEAR_RADIUS_AT_SPAWN)
        {
            continue;
        }

        const prop_type_t type = (prop_type_t)GetRandomValue(0, PROP_TYPE_COUNT - 1);
        float radius = CACTUS_RADIUS;
        if (type == PROP_TYPE_ROCK)
        {
            radius = ROCK_RADIUS;
        }
        else if (type == PROP_TYPE_BARREL)
        {
            radius = BARREL_RADIUS;
        }

        prop_t *const prop = &game->props[game->prop_count];
        prop->type = type;
        prop->position = candidate;
        prop->radius = radius;
        game->prop_count += 1;
    }
}

/* Resets everything for a fresh run (also used once at program start). */
static void reset_game(game_t *const game)
{
    memset(game, 0, sizeof(*game));
    reset_player(&game->player);
    generate_props(game);

    game->state = GAME_STATE_PLAYING;
    game->enemy_spawn_timer_seconds = SPAWN_FIRST_DELAY_SECONDS;

    game->camera.offset = (Vector2)
    {
        SCREEN_WIDTH * HALF, SCREEN_HEIGHT * HALF
    }
    ;
    game->camera.target = game->player.position;
    game->camera.rotation = 0.0f;
    game->camera.zoom = 1.0f;
}

/* ========================================================================== */
/* Weapon logic                                                               */
/* ========================================================================== */

/* World position of the end of the barrel (muzzle). */
Vector2 get_player_muzzle_position(const player_t *const player)
{
    const weapon_definition_t *const weapon = get_equipped_weapon(player);
    const float distance =
        weapon->gun_start_offset - player->gun_recoil_offset_pixels + weapon->gun_total_length;
    const Vector2 aim_direction = pl_vector2_from_angle(player->aim_angle_radians);
    return Vector2Add(player->position, Vector2Scale(aim_direction, distance));
}

static void begin_reload(player_t *const player)
{
    const weapon_definition_t *const weapon = get_equipped_weapon(player);
    if (player->is_reloading ||
        player->rounds_loaded[player->equipped_weapon] >= weapon->max_rounds)
    {
        return;
    }
    player->is_reloading = true;
    player->reload_remaining_seconds = weapon->reload_seconds;
}

/* Switches weapons; an unfinished reload is abandoned. */
static void equip_weapon(player_t *const player, const weapon_type_t weapon)
{
    player->equipped_weapon = weapon;
    player->is_reloading = false;
    player->reload_remaining_seconds = 0.0f;
    player->gun_recoil_offset_pixels = 0.0f;
    player->fire_cooldown_remaining_seconds = WEAPON_SWAP_COOLDOWN_SECONDS;
}

/* Equips the next weapon the player owns (does nothing with only one). */
static void cycle_equipped_weapon(player_t *const player)
{
    for (int step = 1; step < WEAPON_TYPE_COUNT; ++step)
    {
        const weapon_type_t candidate =
            (weapon_type_t)(((int)player->equipped_weapon + step) % WEAPON_TYPE_COUNT);
        if (player->is_weapon_owned[candidate])
        {
            equip_weapon(player, candidate);
            return;
        }
    }
}

/* Spawns the equipped weapon's projectiles and applies recoil and effects. */
static void fire_equipped_weapon(game_t *const game)
{
    player_t *const player = &game->player;
    const weapon_definition_t *const weapon = get_equipped_weapon(player);
    const Vector2 muzzle_position = get_player_muzzle_position(player);

    for (int projectile_index = 0; projectile_index < weapon->projectiles_per_shot;
         ++projectile_index)
    {
        bullet_t *const bullet = find_inactive_bullet(game->player_bullets, MAX_PLAYER_BULLETS);
        if (bullet == NULL)
        {
            break;
        }

        const float spread_offset =
            pl_random_float_range(-weapon->spread_radians * HALF, weapon->spread_radians * HALF);
        const float speed = weapon->projectile_speed *
                            (1.0f + pl_random_float_range(-weapon->projectile_speed_jitter,
                                                          weapon->projectile_speed_jitter));
        const Vector2 direction = pl_vector2_from_angle(player->aim_angle_radians + spread_offset);

        bullet->is_active = true;
        bullet->position = muzzle_position;
        bullet->velocity = Vector2Scale(direction, speed);
        bullet->life_remaining_seconds = weapon->projectile_lifetime_seconds;
        bullet->damage = weapon->projectile_damage;
        bullet->knockback = weapon->projectile_knockback;
    }

    /* Recoil pushes the cowboy backwards. */
    const Vector2 recoil_direction =
        pl_vector2_from_angle(player->aim_angle_radians + HALF_CIRCLE_RADIANS);
    player->knockback_velocity = Vector2Add(
        player->knockback_velocity, Vector2Scale(recoil_direction, weapon->recoil_knockback));

    player->gun_recoil_offset_pixels = weapon->recoil_visual_pixels;
    player->muzzle_flash_remaining_seconds = MUZZLE_FLASH_SECONDS;

    spawn_muzzle_smoke(game, muzzle_position, player->aim_angle_radians);
    spawn_shell_casing(game, player->position, player->aim_angle_radians);
    add_screen_shake(game, weapon->screen_shake_on_fire);
}

/* ========================================================================== */
/* Update: player                                                             */
/* ========================================================================== */

static void update_player(game_t *const game, const float delta_seconds)
{
    player_t *const player = &game->player;

    /* --- aiming: the cowboy faces the mouse cursor in world space --- */
    const Vector2 mouse_world = GetScreenToWorld2D(GetMousePosition(), game->camera);
    const Vector2 to_mouse = Vector2Subtract(mouse_world, player->position);
    player->aim_angle_radians = atan2f(to_mouse.y, to_mouse.x);

    /* --- movement input --- */
    Vector2 input_direction =
    {
        0.0f, 0.0f
    }
    ;
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP))
    {
        input_direction.y -= 1.0f;
    }
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN))
    {
        input_direction.y += 1.0f;
    }
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))
    {
        input_direction.x -= 1.0f;
    }
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT))
    {
        input_direction.x += 1.0f;
    }

    const bool is_moving = Vector2LengthSqr(input_direction) > 0.0f;
    const Vector2 move_direction = pl_vector2_safe_normalize(input_direction);

    /* Total velocity is the input velocity plus any knockback. */
    const Vector2 total_velocity =
        Vector2Add(Vector2Scale(move_direction, PLAYER_MOVE_SPEED), player->knockback_velocity);
    player->position = Vector2Add(player->position, Vector2Scale(total_velocity, delta_seconds));
    player->knockback_velocity =
        pl_decay_velocity(player->knockback_velocity, PLAYER_KNOCKBACK_DECAY, delta_seconds);

    push_circle_out_of_props(&player->position, PLAYER_RADIUS, game->props, game->prop_count);
    clamp_circle_to_playable_area(&player->position, PLAYER_RADIUS);

    /* --- animation and timers --- */
    if (is_moving)
    {
        player->walk_cycle_radians += PLAYER_WALK_CYCLE_SPEED * delta_seconds;
    }
    player->fire_cooldown_remaining_seconds =
        fmaxf(0.0f, player->fire_cooldown_remaining_seconds - delta_seconds);
    player->invulnerable_remaining_seconds =
        fmaxf(0.0f, player->invulnerable_remaining_seconds - delta_seconds);
    player->muzzle_flash_remaining_seconds =
        fmaxf(0.0f, player->muzzle_flash_remaining_seconds - delta_seconds);
    player->gun_recoil_offset_pixels =
        fmaxf(0.0f, player->gun_recoil_offset_pixels - GUN_RECOIL_RECOVERY_SPEED * delta_seconds);

    /* --- weapon switching --- */
    if (IsKeyPressed(KEY_Q) || GetMouseWheelMove() != 0.0f)
    {
        cycle_equipped_weapon(player);
    }

    const weapon_definition_t *const weapon = get_equipped_weapon(player);
    int *const rounds_loaded = &player->rounds_loaded[player->equipped_weapon];

    /* --- reloading --- */
    if (IsKeyPressed(KEY_R))
    {
        begin_reload(player);
    }

    if (player->is_reloading)
    {
        player->reload_remaining_seconds -= delta_seconds;
        if (player->reload_remaining_seconds <= 0.0f)
        {
            player->is_reloading = false;
            *rounds_loaded = weapon->max_rounds;
        }
        return; /* cannot fire while reloading */
    }

    /* --- shooting --- */
    const bool wants_to_fire = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    if (wants_to_fire && player->fire_cooldown_remaining_seconds <= 0.0f)
    {
        if (*rounds_loaded > 0)
        {
            fire_equipped_weapon(game);
            *rounds_loaded -= 1;
            player->fire_cooldown_remaining_seconds = weapon->fire_cooldown_seconds;

            /* Automatically start reloading after the last round. */
            if (*rounds_loaded == 0)
            {
                begin_reload(player);
            }
        }
        else
        {
            begin_reload(player);
        }
    }
}

/* ========================================================================== */
/* Update: enemies                                                            */
/* ========================================================================== */

static void update_enemy(game_t *const game, enemy_t *const enemy, const float delta_seconds)
{
    const player_t *const player = &game->player;
    const float radius = get_enemy_radius(enemy);

    const Vector2 to_player = Vector2Subtract(player->position, enemy->position);
    const float distance_to_player = Vector2Length(to_player);
    const Vector2 direction_to_player = pl_vector2_safe_normalize(to_player);
    const Vector2 side_direction = pl_vector2_perpendicular(direction_to_player);

    enemy->animation_time_seconds += delta_seconds;
    enemy->facing_angle_radians = atan2f(to_player.y, to_player.x);
    enemy->hit_flash_remaining_seconds =
        fmaxf(0.0f, enemy->hit_flash_remaining_seconds - delta_seconds);

    Vector2 desired_velocity =
    {
        0.0f, 0.0f
    }
    ;

    if (enemy->type == ENEMY_TYPE_BANDIT)
    {
        /* Bandits keep a comfortable shooting distance and circle-strafe. */
        if (distance_to_player > BANDIT_PREFERRED_DISTANCE_MAX)
        {
            desired_velocity = Vector2Scale(direction_to_player, BANDIT_MOVE_SPEED);
        }
        else if (distance_to_player < BANDIT_PREFERRED_DISTANCE_MIN)
        {
            desired_velocity = Vector2Scale(direction_to_player, -BANDIT_MOVE_SPEED);
        }
        else
        {
            desired_velocity =
                Vector2Scale(side_direction, enemy->strafe_direction * BANDIT_MOVE_SPEED *
                                                 BANDIT_STRAFE_SPEED_FACTOR);
        }

        enemy->attack_cooldown_remaining_seconds -= delta_seconds;
        if (enemy->attack_cooldown_remaining_seconds <= 0.0f &&
            distance_to_player <= BANDIT_FIRE_RANGE)
        {
            fire_enemy_bullet(game, enemy);
            enemy->attack_cooldown_remaining_seconds =
                BANDIT_FIRE_INTERVAL + pl_random_float_range(0.0f, BANDIT_FIRE_INTERVAL_JITTER);
        }
    }
    else
    {
        /* Snakes slither straight at the player with a sideways wiggle. */
        const float wiggle = sinf(enemy->animation_time_seconds * SNAKE_WIGGLE_FREQUENCY);
        desired_velocity = Vector2Add(
            Vector2Scale(direction_to_player, SNAKE_MOVE_SPEED),
            Vector2Scale(side_direction, wiggle * SNAKE_MOVE_SPEED * SNAKE_WIGGLE_SIDE_SPEED));

        if (distance_to_player < radius + PLAYER_RADIUS)
        {
            damage_player(game, SNAKE_CONTACT_DAMAGE, enemy->position);
        }
    }

    /* Apply movement plus knockback from shotgun hits. */
    const Vector2 total_velocity = Vector2Add(desired_velocity, enemy->knockback_velocity);
    enemy->position = Vector2Add(enemy->position, Vector2Scale(total_velocity, delta_seconds));
    enemy->knockback_velocity =
        pl_decay_velocity(enemy->knockback_velocity, ENEMY_KNOCKBACK_DECAY, delta_seconds);

    /* Gentle separation so enemies do not stack on top of each other. */
    for (int other_index = 0; other_index < MAX_ENEMIES; ++other_index)
    {
        const enemy_t *const other = &game->enemies[other_index];
        if (other == enemy || !other->is_active)
        {
            continue;
        }
        const Vector2 offset = Vector2Subtract(enemy->position, other->position);
        const float distance = Vector2Length(offset);
        const float minimum_distance = radius + get_enemy_radius(other);
        if (distance < minimum_distance && distance > SMALL_DISTANCE_EPSILON)
        {
            const float overlap = minimum_distance - distance;
            const Vector2 push = Vector2Scale(Vector2Scale(offset, 1.0f / distance),
                                              overlap * ENEMY_SEPARATION_FACTOR);
            enemy->position = Vector2Add(enemy->position, push);
        }
    }

    push_circle_out_of_props(&enemy->position, radius, game->props, game->prop_count);
    clamp_circle_to_playable_area(&enemy->position, radius);
}

static void update_enemies(game_t *const game, const float delta_seconds)
{
    for (int index = 0; index < MAX_ENEMIES; ++index)
    {
        enemy_t *const enemy = &game->enemies[index];
        if (enemy->is_active)
        {
            update_enemy(game, enemy, delta_seconds);
        }
    }
}

/* Spawns enemies on a timer that gets shorter the longer the player lives. */
static void update_enemy_spawning(game_t *const game, const float delta_seconds)
{
    game->enemy_spawn_timer_seconds -= delta_seconds;
    if (game->enemy_spawn_timer_seconds > 0.0f)
    {
        return;
    }

    spawn_enemy(game);
    game->enemy_spawn_timer_seconds =
        fmaxf(SPAWN_INTERVAL_MIN,
              SPAWN_INTERVAL_START - SPAWN_INTERVAL_DECAY_PER_SEC * game->survival_time_seconds);
}

/* ========================================================================== */
/* Update: bullets and collisions                                             */
/* ========================================================================== */

/* Moves every bullet in a pool, expiring them on timeout, fence or props. */
static void update_bullet_pool(game_t *const game, bullet_t *const bullets, const int bullet_count,
                               const float delta_seconds)
{
    for (int index = 0; index < bullet_count; ++index)
    {
        bullet_t *const bullet = &bullets[index];
        if (!bullet->is_active)
        {
            continue;
        }

        bullet->position =
            Vector2Add(bullet->position, Vector2Scale(bullet->velocity, delta_seconds));
        bullet->life_remaining_seconds -= delta_seconds;

        bool should_deactivate = bullet->life_remaining_seconds <= 0.0f ||
                                 !is_position_inside_playable_area(bullet->position, 0.0f);

        for (int prop_index = 0; prop_index < game->prop_count && !should_deactivate; ++prop_index)
        {
            const prop_t *const prop = &game->props[prop_index];
            if (CheckCollisionPointCircle(bullet->position, prop->position, prop->radius))
            {
                spawn_radial_burst(game, bullet->position, PROP_HIT_PARTICLE_COUNT, COLOR_DUST);
                should_deactivate = true;
            }
        }

        if (should_deactivate)
        {
            bullet->is_active = false;
        }
    }
}

/* Player pellets versus enemies. */
static void resolve_player_bullet_hits(game_t *const game)
{
    for (int bullet_index = 0; bullet_index < MAX_PLAYER_BULLETS; ++bullet_index)
    {
        bullet_t *const bullet = &game->player_bullets[bullet_index];
        if (!bullet->is_active)
        {
            continue;
        }

        for (int enemy_index = 0; enemy_index < MAX_ENEMIES; ++enemy_index)
        {
            enemy_t *const enemy = &game->enemies[enemy_index];
            if (!enemy->is_active)
            {
                continue;
            }
            const float hit_distance = PLAYER_PELLET_RADIUS + get_enemy_radius(enemy);
            if (!CheckCollisionCircles(bullet->position, PLAYER_PELLET_RADIUS, enemy->position,
                                       hit_distance))
            {
                continue;
            }

            /* The pellet is consumed and damages the enemy. */
            bullet->is_active = false;
            enemy->health -= bullet->damage;
            enemy->hit_flash_remaining_seconds = ENEMY_HIT_FLASH_SECONDS;
            enemy->knockback_velocity = Vector2Add(
                enemy->knockback_velocity,
                Vector2Scale(pl_vector2_safe_normalize(bullet->velocity), bullet->knockback));
            spawn_radial_burst(game, bullet->position, HIT_PARTICLE_COUNT, COLOR_BLOOD);

            if (enemy->health <= 0)
            {
                kill_enemy(game, enemy);
            }
            break; /* one pellet can only hit one enemy */
        }
    }
}

/* Enemy bullets versus the player. */
static void resolve_enemy_bullet_hits(game_t *const game)
{
    for (int index = 0; index < MAX_ENEMY_BULLETS; ++index)
    {
        bullet_t *const bullet = &game->enemy_bullets[index];
        if (!bullet->is_active)
        {
            continue;
        }
        if (CheckCollisionCircles(bullet->position, ENEMY_BULLET_RADIUS, game->player.position,
                                  PLAYER_RADIUS))
        {
            bullet->is_active = false;
            damage_player(game, ENEMY_BULLET_DAMAGE, bullet->position);
        }
    }
}

/* ========================================================================== */
/* Update: pickups, camera, master update                                     */
/* ========================================================================== */

static void update_pickups(game_t *const game, const float delta_seconds)
{
    player_t *const player = &game->player;
    for (int index = 0; index < MAX_PICKUPS; ++index)
    {
        pickup_t *const pickup = &game->pickups[index];
        if (!pickup->is_active)
        {
            continue;
        }
        pickup->bob_time_seconds += delta_seconds * PICKUP_BOB_SPEED;

        if (!CheckCollisionCircles(pickup->position, PICKUP_RADIUS, player->position,
                                   PLAYER_RADIUS))
        {
            continue;
        }

        if (pickup->type == PICKUP_TYPE_PISTOL)
        {
            /* Grab the pistol with a full clip and draw it right away. */
            player->is_weapon_owned[WEAPON_TYPE_PISTOL] = true;
            player->rounds_loaded[WEAPON_TYPE_PISTOL] = PISTOL_MAX_ROUNDS;
            equip_weapon(player, WEAPON_TYPE_PISTOL);
            pickup->is_active = false;
        }
        else if (player->health < PLAYER_MAX_HEALTH)
        {
            /* Whiskey is only collected when it would actually help. */
            player->health =
                (int)fminf((float)PLAYER_MAX_HEALTH, (float)(player->health + PICKUP_HEAL_AMOUNT));
            pickup->is_active = false;
        }
    }
}

/* Smooth follow camera with mouse look-ahead and screen shake. */
static void update_camera(game_t *const game, const float delta_seconds)
{
    const Vector2 screen_center =
    {
        SCREEN_WIDTH * HALF, SCREEN_HEIGHT * HALF
    }
    ;
    const Vector2 mouse_offset_from_center = Vector2Subtract(GetMousePosition(), screen_center);
    const Vector2 desired_target = Vector2Add(
        game->player.position, Vector2Scale(mouse_offset_from_center, CAMERA_LOOKAHEAD_FACTOR));

    const float follow_amount = Clamp(CAMERA_FOLLOW_SMOOTHING * delta_seconds, 0.0f, 1.0f);
    game->camera.target = Vector2Lerp(game->camera.target, desired_target, follow_amount);

    /* Never show the empty space outside of the world. */
    const float half_view_width = SCREEN_WIDTH * HALF / game->camera.zoom;
    const float half_view_height = SCREEN_HEIGHT * HALF / game->camera.zoom;
    game->camera.target.x =
        Clamp(game->camera.target.x, half_view_width, WORLD_WIDTH_PIXELS - half_view_width);
    game->camera.target.y =
        Clamp(game->camera.target.y, half_view_height, WORLD_HEIGHT_PIXELS - half_view_height);

    /* Screen shake decays linearly and is applied only while rendering. */
    game->shake_magnitude =
        fmaxf(0.0f, game->shake_magnitude - SHAKE_DECAY_PER_SECOND * delta_seconds);
    game->shake_offset = (Vector2)
    {
        pl_random_float_range(-1.0f, 1.0f) * game->shake_magnitude,
                                    pl_random_float_range(-1.0f, 1.0f) * game->shake_magnitude
                                    }
                                    ;
}

static void update_playing(game_t *const game, const float delta_seconds)
{
    game->survival_time_seconds += delta_seconds;

    update_player(game, delta_seconds);
    update_enemy_spawning(game, delta_seconds);
    update_enemies(game, delta_seconds);
    update_bullet_pool(game, game->player_bullets, MAX_PLAYER_BULLETS, delta_seconds);
    update_bullet_pool(game, game->enemy_bullets, MAX_ENEMY_BULLETS, delta_seconds);
    resolve_player_bullet_hits(game);
    resolve_enemy_bullet_hits(game);
    update_pickups(game, delta_seconds);
}

static void update_game(game_t *const game, const float delta_seconds)
{
    switch (game->state)
    {
    case GAME_STATE_TITLE:
        if (IsKeyPressed(KEY_ENTER))
        {
            reset_game(game);
        }
        break;

    case GAME_STATE_PLAYING:
        update_playing(game, delta_seconds);
        break;

    case GAME_STATE_GAME_OVER:
        /* Let effects finish playing while the overlay is shown. */
        if (IsKeyPressed(KEY_ENTER))
        {
            reset_game(game);
        }
        break;
    }

    update_particles(game, delta_seconds);
    update_camera(game, delta_seconds);
}

/* ========================================================================== */
/* Game API (see dustbowl_api.h)                                              */
/* ========================================================================== */

/* The host hands the game an opaque block of memory; this is its layout. */
static game_t *as_game(void *const game_memory)
{
    return (game_t *)game_memory;
}

static void api_init(void *const game_memory)
{
    game_t *const game = as_game(game_memory);
    reset_game(game);
    game->state = GAME_STATE_TITLE; /* show the title screen first */
}

static void api_on_reload(void *const game_memory)
{
    (void)game_memory;
    TraceLog(LOG_INFO, "DUSTBOWL: game code reloaded");
}

static void api_update(void *const game_memory, const float delta_seconds)
{
    /* Clamp the frame time so a stall (or a reload) never teleports
     * entities. */
    update_game(as_game(game_memory), fminf(delta_seconds, MAX_FRAME_TIME_SECONDS));
}

static void api_draw(const void *const game_memory)
{
    draw_game((const game_t *)game_memory);
}

DUSTBOWL_EXPORT const void *dustbowl_get_api(void)
{
    static const dustbowl_api_t api =
    {
        .api_version = DUSTBOWL_API_VERSION,
                                        .state_version = DUSTBOWL_STATE_VERSION,
                                        .state_size = sizeof(game_t),
                                        .window_width = SCREEN_WIDTH,
                                        .window_height = SCREEN_HEIGHT,
                                        .target_frames_per_second = TARGET_FRAMES_PER_SECOND,
                                        .window_title = WINDOW_TITLE,
                                        .init = api_init,
                                        .on_reload = api_on_reload,
                                        .update = api_update,
                                        .draw = api_draw
                                        }
                                        ;
    return &api;
}
