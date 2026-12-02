/*
 * race.h
 * ----------------------------------------------------------------------------
 * One race: the grid, the countdown, the clock, the running order, the
 * finish and the results.  A time trial is a race with one rider.
 *
 * Phases
 *   INTRO       riders on the grid, the camera settles
 *   COUNTDOWN   three lights; riders may rev but not move
 *   RUNNING     racing
 *   FINISHED    the player is across the line; the rest get a grace period
 *   OVER        results are final (game.c shows the results card)
 *
 * Within a step riders move first (rider.c), then the running order is
 * sorted: finished riders by finish time, everyone else by distance.
 * ----------------------------------------------------------------------------
 */

#ifndef RACE_H
#define RACE_H

#include <stdbool.h>

#include "entity.h"

typedef enum race_phase_e
{
    RACE_PHASE_INTRO = 0,
    RACE_PHASE_COUNTDOWN,
    RACE_PHASE_RUNNING,
    RACE_PHASE_FINISHED,
    RACE_PHASE_OVER
} race_phase_t;

typedef struct race_result_s
{
    int   roster_id;
    int   place;
    float time;            /* finish time, or an estimate when not finished  */
    float best_lap;
    bool  finished;
    int   crashes;
    int   perfects;
    int   points;          /* championship points earned (cup races)        */
} race_result_t;

typedef struct race_state_s
{
    race_phase_t    phase;
    float           phase_time;
    float           clock;                     /* seconds since the start    */
    bool            time_trial;
    bool            practice;                  /* editor test ride: starts at
                                                  practice_x, ends at the line */
    float           practice_x;
    int             practice_lane;
    int             track_index;
    int             rider_count;
    entity_handle_t riders[RIDER_COUNT];
    entity_handle_t player;
    int             order[RIDER_COUNT];         /* grid slots by position     */
    int             finished_count;
    int             player_place;
    int             countdown_step;            /* last light shown (3, 2, 1) */
    bool            final_lap_called;
    bool            autopilot;                 /* the AI rides for the player */
    race_result_t   results[RIDER_COUNT];      /* filled when the race ends  */
    bool            new_best_lap;
    bool            new_best_time;
} race_state_t;

/* Loads the track and puts the riders on the grid.  `grid` lists roster ids
 * front row first (the player must be in it); NULL = default grid.  A time
 * trial ignores the grid and races the player alone. */
void race_begin(game_t *game, int track_index, bool time_trial, const int *grid);

/* A practice ride (the editor's test ride): a one lap time trial that
 * starts at x in `lane`, already rolling at throttle speed with no
 * countdown, and ends at the finish line. */
void race_begin_practice(game_t *game, int track_index, float x, int lane);

/* One fixed step of the race (riders, order, finish, results). */
void race_update(game_t *game, float delta_seconds);

/* Grid slot -> rider (NULL if the slot is empty). */
entity_t *race_rider(game_t *game, int slot);
const entity_t *race_rider_const(const game_t *game, int slot);
entity_t *race_player(game_t *game);
const entity_t *race_player_const(const game_t *game);

/* Called by rider.c when a rider crosses the line on the final lap. */
void race_on_finish(game_t *game, entity_t *rider);

/* "1ST", "2ND", ... */
const char *race_ordinal(int place);

/* Championship points for a finishing place (1 based). */
int race_points_for_place(int place);

/* True once the results card should come up. */
bool race_results_ready(const game_t *game);

#endif /* RACE_H */
