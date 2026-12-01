/*
 * turf.h
 * ----------------------------------------------------------------------------
 * Gang hideouts: the side content.
 *
 * Each of the three gang districts has three fenced hideout yards.  When the
 * player comes within HIDEOUT_SPAWN_RADIUS of a yard that still stands, its
 * crew spawns at the yard's guard posts (plus a lieutenant), loitering until
 * the player steps into the yard or starts shooting.  Kill them all and the
 * yard is cleared for good: cash, a save, and once all three yards in a
 * district fall, that gang's foot patrols stop appearing there.
 *
 * Walk away mid-fight and the survivors pack up; the yard is back to full
 * strength next time.
 * ----------------------------------------------------------------------------
 */

#ifndef TURF_H
#define TURF_H

#include <stdbool.h>

#include "city.h"
#include "entity.h"

typedef struct turf_state_s
{
    bool spawned[MAX_HIDEOUTS];
    int  alive[MAX_HIDEOUTS];
    bool alarmed[MAX_HIDEOUTS];
} turf_state_t;

void turf_update(game_t *game, float delta_seconds);

/* Removes any spawned crews (respawn, new game). */
void turf_reset(game_t *game);

int  turf_cleared_in_district(const game_t *game, district_t district);
int  turf_hideouts_in_district(const game_t *game, district_t district);
bool turf_district_liberated(const game_t *game, district_t district);

/* Group id carried by a hideout's crew. */
int turf_group(int hideout);

#endif /* TURF_H */
