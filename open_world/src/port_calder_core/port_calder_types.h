#ifndef PORT_CALDER_TYPES_H
#define PORT_CALDER_TYPES_H

#include <stdbool.h>

#include "city.h"
#include "entity.h"

#define MISSION_MAX_STEPS 8
#define MISSION_MAX_LINES 6
#define MISSION_COUNT 8
#define MISSION_GROUP 5000

typedef enum contact_e
{
    CONTACT_INES = 0,
    CONTACT_TEO,
    CONTACT_COUNT
}
contact_t;

typedef enum step_kind_e
{
    STEP_GOTO = 0,
    STEP_ENTER_CAR,
    STEP_DELIVER,
    STEP_CLEAR,
    STEP_KILL_BOSS,
    STEP_DESTROY_CARS,
    STEP_SURVIVE,
    STEP_DISARM_BOMB
}
step_kind_t;

typedef struct mission_squad_s
{
    faction_t faction;
    int count;
    weapon_id_t weapons[3]; /* cycled through                         */
    float spread;           /* meters around the spot                 */
    bool use_guard_posts;   /* stand at the spot's guard markers      */
    bool boss;              /* the first member is the named target   */
    const char *boss_name;
    bool armored;
    bool hostile_now; /* attack on spawn, not on sight          */
}
mission_squad_t;

typedef struct mission_step_s
{
    step_kind_t kind;
    const char *objective;
    spot_t spot;
    float radius;
    float time_limit;          /* 0 = none                               */
    vehicle_model_t car_model; /* ENTER_CAR / DESTROY_CARS               */
    int count;                 /* DESTROY_CARS: how many; SURVIVE: waves */
    float seconds;             /* SURVIVE                                */
    mission_squad_t squad;     /* CLEAR / KILL_BOSS / guards / waves     */
    bool squad_on_start;       /* spawn `squad` when the step begins     */
    district_t district;       /* DESTROY_CARS                           */
    faction_t chasers;         /* DELIVER: a gang car gives chase        */
    int interior;              /* DISARM_BOMB: interior_id_t             */
    float target_x;            /* DISARM_BOMB: room-local X              */
    float target_z;            /* DISARM_BOMB: room-local Z              */
}
mission_step_t;

typedef struct mission_def_s
{
    const char *title;
    contact_t contact;
    int reward;
    const char *speaker;
    const char *lines[MISSION_MAX_LINES];
    const char *outro;
    int step_count;
    mission_step_t steps[MISSION_MAX_STEPS];
}
mission_def_t;

#endif /* PORT_CALDER_TYPES_H */
