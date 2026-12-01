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

#define MISSION_MAX_STEPS     8
#define MISSION_MAX_LINES     6
#define MISSION_COUNT         7
#define MISSION_GROUP         5000

typedef enum contact_e
{
    CONTACT_INES = 0,
    CONTACT_TEO,
    CONTACT_COUNT
} contact_t;

typedef enum step_kind_e
{
    STEP_GOTO = 0,
    STEP_ENTER_CAR,
    STEP_DELIVER,
    STEP_CLEAR,
    STEP_KILL_BOSS,
    STEP_DESTROY_CARS,
    STEP_SURVIVE
} step_kind_t;

typedef struct mission_squad_s
{
    faction_t   faction;
    int         count;
    weapon_id_t weapons[3];        /* cycled through                         */
    float       spread;            /* meters around the spot                 */
    bool        use_guard_posts;   /* stand at the spot's guard markers      */
    bool        boss;              /* the first member is the named target   */
    const char *boss_name;
    bool        armored;
    bool        hostile_now;       /* attack on spawn, not on sight          */
} mission_squad_t;

typedef struct mission_step_s
{
    step_kind_t     kind;
    const char     *objective;
    spot_t          spot;
    float           radius;
    float           time_limit;     /* 0 = none                               */
    vehicle_model_t car_model;      /* ENTER_CAR / DESTROY_CARS               */
    int             count;          /* DESTROY_CARS: how many; SURVIVE: waves */
    float           seconds;        /* SURVIVE                                */
    mission_squad_t squad;          /* CLEAR / KILL_BOSS / guards / waves     */
    bool            squad_on_start; /* spawn `squad` when the step begins     */
    district_t      district;       /* DESTROY_CARS                           */
    faction_t       chasers;        /* DELIVER: a gang car gives chase        */
} mission_step_t;

typedef struct mission_def_s
{
    const char    *title;
    contact_t      contact;
    int            reward;
    const char    *speaker;
    const char    *lines[MISSION_MAX_LINES];
    const char    *outro;
    int            step_count;
    mission_step_t steps[MISSION_MAX_STEPS];
} mission_def_t;

typedef enum mission_phase_e
{
    MISSION_PHASE_IDLE = 0,       /* free roam, contacts waiting            */
    MISSION_PHASE_BRIEFING,       /* dialogue lines                         */
    MISSION_PHASE_RUNNING,
    MISSION_PHASE_PASSED,         /* banner, then idle                      */
    MISSION_PHASE_FAILED
} mission_phase_t;

typedef struct mission_state_s
{
    mission_phase_t phase;
    int             active;          /* mission index, -1 = none             */
    int             step;
    float           step_time;       /* seconds into the step                */
    float           phase_time;
    int             dialogue_line;   /* -1 = no dialogue on screen           */
    float           dialogue_time;
    entity_handle_t car;             /* ENTER_CAR / DELIVER                  */
    entity_handle_t boss;
    int             cars_destroyed;
    int             cars_total;
    int             waves_sent;
    float           wave_timer;
    const char     *fail_reason;
    int             group;           /* id on spawned entities               */
    bool            step_started;
    int             alive_count;     /* crew left standing (for the HUD)     */
} mission_state_t;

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

#endif /* MISSION_H */
