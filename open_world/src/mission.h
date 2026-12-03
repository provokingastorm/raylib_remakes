/*
 * mission.h
 * ----------------------------------------------------------------------------
 * Story missions: data (missions.c) and the runner (mission.c).
 *
 * A mission is offered by a contact standing at a spot (Ines at the Lantern
 * Diner, Teo at his garage).  Missions unlock in order.  Walking into the
 * contact's marker and pressing interact starts the next one: a few lines
 * of dialogue, then a list of steps, each with an objective line:
 *
 *   STEP_GOTO          reach a spot (on foot or driving)
 *   STEP_ENTER_CAR     get into the mission car (spawned at `spot`)
 *   STEP_DELIVER       bring the mission car to a spot in one piece
 *   STEP_CLEAR         kill everyone in a spawned squad
 *   STEP_KILL_BOSS     kill the named target (escorts optional)
 *   STEP_DESTROY_CARS  destroy N squad vehicles roaming a district
 *   STEP_SURVIVE       stay alive near a spot while waves arrive
 *   STEP_DISARM_BOMB   reach an interior device and disarm it before timeout
 *
 * Any step can carry a time limit.  Dying, running out of time, or losing
 * the mission car fails the mission; the contact will offer it again.
 *
 * Squads are data too (mission_squad_t): who, how many, what they carry,
 * where they stand.  Everything a mission spawns is flagged
 * ENTITY_FLAG_MISSION and carries the mission's group id, so the crowd and
 * traffic managers leave it alone and the runner can clean it up.
 * ----------------------------------------------------------------------------
 */

#ifndef MISSION_H
#define MISSION_H

#include <stdbool.h>

#include "city.h"
#include "entity.h"
#include "port_calder_types.h"

typedef enum mission_phase_e
{
    MISSION_PHASE_IDLE = 0, /* free roam, contacts waiting            */
    MISSION_PHASE_BRIEFING, /* dialogue lines                         */
    MISSION_PHASE_RUNNING,
    MISSION_PHASE_PASSED, /* banner, then idle                      */
    MISSION_PHASE_FAILED
}
mission_phase_t;

typedef struct mission_state_s
{
    mission_phase_t phase;
    int active; /* mission index, -1 = none             */
    int step;
    float step_time; /* seconds into the step                */
    float phase_time;
    int dialogue_line; /* -1 = no dialogue on screen           */
    float dialogue_time;
    entity_handle_t car; /* ENTER_CAR / DELIVER                  */
    entity_handle_t boss;
    int cars_destroyed;
    int cars_total;
    int waves_sent;
    float wave_timer;
    const char *fail_reason;
    int group; /* id on spawned entities               */
    bool step_started;
    int alive_count; /* crew left standing (for the HUD)     */
}
mission_state_t;

/* ---- Data (missions.c) ---------------------------------------------------- */

const mission_def_t *mission_def(int index);
const char *contact_name(contact_t contact);
spot_t contact_spot(contact_t contact);

/* ---- Runner (mission.c) --------------------------------------------------- */

void mission_reset(game_t *game);
void mission_update(game_t *game, float delta_seconds);

/* The mission a contact offers right now, or -1. */
int mission_offered_by(const game_t *game, contact_t contact);

/* Starts a mission (from the contact's marker). */
void mission_start(game_t *game, int index);

/* Fails the active mission (player died, quit...). */
void mission_fail(game_t *game, const char *reason);

/* Where the HUD should point: true and a position when there is a target. */
bool mission_objective_position(const game_t *game, Vector3 *out_position);

/* Current objective text, or NULL. */
const char *mission_objective_text(const game_t *game, char *buffer, int buffer_size);

/* Seconds left on a timed step, or < 0. */
float mission_time_left(const game_t *game);

/* Skips the dialogue line (interact / confirm). */
void mission_advance_dialogue(game_t *game);

/* Bomb objective queries used by the interior and player systems. */
bool mission_bomb_position(const game_t *game, Vector3 *out_position);
bool mission_bomb_targets_interior(const game_t *game, int interior);
bool mission_disarm_bomb(game_t *game, const entity_t *player);

#endif /* MISSION_H */
