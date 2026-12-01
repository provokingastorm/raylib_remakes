/*
 * heat.h
 * ----------------------------------------------------------------------------
 * Police attention ("heat"), from 0 (nobody cares) to HEAT_MAX_LEVEL.
 *
 * Crimes raise it, but only if someone sees them: an officer for most
 * crimes, though a civilian witness will phone in an assault or a murder
 * after a short delay.  Hurting police always counts.
 *
 *   level 1   officers nearby join in; two more arrive on foot
 *   level 2   cruisers chase and unload officers near the player
 *   level 3   more cruisers, rifles and body armor
 *
 * Losing the heat: once no officer has seen the player for a while (longer
 * at higher levels, quicker when far from where they were last seen) the
 * search is called off and the level drops to zero.
 * ----------------------------------------------------------------------------
 */

#ifndef HEAT_H
#define HEAT_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"

typedef enum crime_e
{
    CRIME_GUNFIRE = 0,
    CRIME_ASSAULT,
    CRIME_MURDER,
    CRIME_COP_ASSAULT,
    CRIME_COP_KILL,
    CRIME_CAR_THEFT
} crime_t;

typedef struct heat_state_s
{
    int     level;
    float   evade_timer;      /* seconds since an officer last saw the player */
    float   evade_needed;     /* for the HUD meter                            */
    Vector3 last_seen;
    float   dispatch_timer;
    float   report_timer;     /* > 0: a civilian is phoning it in             */
    int     report_level;
    float   flash;            /* HUD pulse when the level rises               */
    bool    seen_this_step;
} heat_state_t;

void heat_reset(game_t *game);
void heat_crime(game_t *game, crime_t crime, Vector3 position);
void heat_player_seen(game_t *game, Vector3 position);
void heat_raise_to(game_t *game, int level);
void heat_update(game_t *game, float delta_seconds);

#endif /* HEAT_H */
