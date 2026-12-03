/*
 * config.h
 * ----------------------------------------------------------------------------
 * Every tunable number of the demo in one place.
 * ----------------------------------------------------------------------------
 */

#ifndef BEHAVIOR_SHAPES_CONFIG_H
#define BEHAVIOR_SHAPES_CONFIG_H

/* Window: the arena on the left, the behavior tree panel on the right. */
#define SCREEN_WIDTH 1280
#define SCREEN_HEIGHT 720
#define ARENA_WIDTH 880
#define PANEL_X ARENA_WIDTH
#define PANEL_WIDTH (SCREEN_WIDTH - ARENA_WIDTH)

#define MAX_ENTITIES 64
#define START_AGENTS_PER_KIND 3

/* Player (the blue circle). */
#define PLAYER_RADIUS 14.0f
#define PLAYER_SPEED 230.0f
#define PLAYER_HIT_FLASH_SECONDS 0.35f

/* Agents (the shapes the behavior tree drives). */
#define AGENT_RADIUS 16.0f
#define AGENT_MAX_HEALTH 100.0f
#define AGENT_REGEN_PER_SECOND 4.0f
#define AGENT_CLICK_DAMAGE 25.0f
#define AGENT_SEPARATION 40.0f
#define AGENT_ARRIVE_DISTANCE 6.0f

#define GRUNT_SPEED 105.0f
#define ELITE_SPEED 125.0f
#define COWARD_SPEED 120.0f

/* Perception: what flips an agent's behavior tags. */
#define SIGHT_RADIUS 230.0f
#define ALERT_MEMORY_SECONDS 5.0f
#define NOISE_RADIUS 360.0f
#define NOISE_STIMULUS_SECONDS 0.25f
#define HURT_STIMULUS_SECONDS 1.6f

/* Combat behaviors. */
#define CHARGE_RADIUS 150.0f
#define CHARGE_SPEED_SCALE 1.9f
#define STRAFE_RADIUS 175.0f
#define COWER_TRIGGER_DISTANCE 170.0f /* cower when closer than this */
#define COWER_DISTANCE 215.0f         /* ...and back off to this      */
#define FLEE_HEALTH 35.0f
#define FLEE_SPEED_SCALE 1.5f
#define GRENADE_MIN_RANGE 110.0f
#define GRENADE_MAX_RANGE 260.0f
#define GRENADE_WINDUP_SECONDS 0.6f
#define GRENADE_FLIGHT_SECONDS 0.8f
#define GRENADE_BLAST_SECONDS 0.4f
#define GRENADE_BLAST_RADIUS 70.0f
#define GRENADE_COOLDOWN_SECONDS 4.0f

/* Idle behaviors. */
#define WANDER_RANGE 160.0f

#endif /* BEHAVIOR_SHAPES_CONFIG_H */
