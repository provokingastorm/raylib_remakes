/*
 * traffic.h
 * ----------------------------------------------------------------------------
 * Cars that the player is not driving.
 *
 * Population
 *   Like the crowd, traffic lives in a bubble around the player: moving
 *   cars are spawned on lanes out of view and removed when far away, and
 *   parked cars appear at the city's parking markers (curbs and lots) as
 *   the player approaches.  Wrecks are cleared once nobody is looking.
 *
 * Driving (traffic_drive)
 *   An NPC driver follows the road graph: it holds the edge it is on
 *   (route_from -> route_to) and the node after that (route_next), aims at
 *   a point a little way down its lane and through the turn point, slows
 *   for corners, and brakes for anything in a corridor ahead of the bumper.
 *   If it is stuck behind something that will not move it backs up and
 *   tries again.
 *
 *   DRIVE_TRAFFIC   wander; at each node pick a random way on
 *   DRIVE_FLEE      the same, but fast (a scared driver)
 *   DRIVE_ROUTE     follow `route` to drive_goal, then stop
 *   DRIVE_RESPOND   police: route to the scene, stop and unload
 *   DRIVE_CHASE     police / gang pursuit: route toward the player, then
 *                   go straight for them; ram a car, unload near a person
 * ----------------------------------------------------------------------------
 */

#ifndef TRAFFIC_H
#define TRAFFIC_H

#include <stdbool.h>

#include "raylib.h"
#include "config.h"
#include "entity.h"

typedef enum traffic_signal_state_e
{
    TRAFFIC_SIGNAL_RED = 0,
    TRAFFIC_SIGNAL_YELLOW,
    TRAFFIC_SIGNAL_GREEN
}
traffic_signal_state_t;

typedef struct traffic_state_s
{
    float spawn_timer;
    entity_handle_t player_cars[MAX_PLAYERS]; /* last car each player drove: kept */
    int anchor_slot;                          /* whose surroundings get filled next   */
    float parking_cooldown[MAX_CITY_MARKERS];
    bool parking_used[MAX_CITY_MARKERS];
}
traffic_state_t;

void traffic_update(game_t *game, float delta_seconds);

/* Signal phase shared by drivers and rendered intersection lights. */
traffic_signal_state_t traffic_signal_state(const game_t *game, int node, bool east_west);

/* A car on the a->b lane, `distance` meters past a, with a driver of the
 * given faction (FACTION_NONE = civilian) and optional passengers. */
entity_t *traffic_spawn_car(game_t *game, vehicle_model_t model, int node_a, int node_b,
                            float distance, faction_t faction, int passengers, drive_mode_t mode);

/* A police cruiser on its way to `target`. */
entity_t *traffic_spawn_police_response(game_t *game, Vector3 target, int heat_level);

/* Heat is gone: cruisers go back to patrolling. */
void traffic_stand_down_police(game_t *game);

/* Points a driver at a destination (DRIVE_ROUTE / RESPOND / CHASE). */
void traffic_set_destination(game_t *game, entity_t *car, Vector3 goal, drive_mode_t mode);

/* One step of the driver AI for one car. */
void traffic_drive(game_t *game, entity_t *car, float delta_seconds);

/* Removes ambient cars (new game, respawn). */
void traffic_clear_ambient(game_t *game);

/* Seats an NPC driver and passengers in an existing car. */
void traffic_crew_car(game_t *game, entity_t *car, faction_t faction, int passengers);

#endif /* TRAFFIC_H */
