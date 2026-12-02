/*
 * track.h
 * ----------------------------------------------------------------------------
 * The loaded track: a closed loop described by one height per cell
 * boundary, plus one surface per cell for each of the three lanes.
 *
 *   heights[i]          height (px) at the left edge of cell i; cell i runs
 *                       straight from heights[i] to heights[i + 1], and
 *                       heights[cell_count] == heights[0] closes the loop.
 *   surfaces[lane][i]   what covers cell i in that lane (dirt, mud, ...).
 *   lips[]              every place where the ground drops away fast
 *                       enough to throw a bike into the air at speed; the
 *                       AI plans its speed for the next one.
 *
 * Ramps span every lane; mud, ruts, water and bales belong to one lane.
 * All queries take an unwrapped race distance x and wrap it themselves.
 * ----------------------------------------------------------------------------
 */

#ifndef TRACK_H
#define TRACK_H

#include <stdbool.h>

#include "config.h"

typedef enum surface_e
{
    SURFACE_DIRT = 0,
    SURFACE_MUD,            /* caps speed hard                               */
    SURFACE_ROUGH,          /* ruts and rocks: slows unless in a wheelie     */
    SURFACE_WATER,          /* caps speed a little, cools the engine fast    */
    SURFACE_BALE,           /* a hay bale wall: riding into it crashes       */
    SURFACE_COUNT
} surface_t;

typedef struct track_lip_s
{
    float x;                /* within one lap                                */
    float slope_before;     /* the face the bike leaves from                 */
    float slope_after;
    float height;
} track_lip_t;

typedef struct track_state_s
{
    int           track_index;
    int           venue;
    int           laps;
    int           cell_count;
    float         length;                         /* px per lap              */
    float         heights[MAX_TRACK_CELLS + 1];
    unsigned char surfaces[LANE_COUNT][MAX_TRACK_CELLS];
    int           lip_count;
    track_lip_t   lips[MAX_TRACK_LIPS];
    char          error[160];                     /* set when loading fails  */
} track_state_t;

/* Builds the track from its text (tracks.c).  On failure fills `error`,
 * leaves a flat loop so the game can still run, and returns false. */
bool track_load(track_state_t *track, int track_index);

/* A design mistake found in a loaded track (track_check). */
typedef enum track_problem_kind_e
{
    TRACK_PROBLEM_BUSY_START = 0,  /* the start / finish straight is not flat
                                      and clear                               */
    TRACK_PROBLEM_WALL,            /* a rising face too steep to ride up      */
    TRACK_PROBLEM_BALE_ON_SLOPE,   /* bales only stand on flat ground         */
    TRACK_PROBLEM_BALE_WALL        /* bales across every lane                 */
} track_problem_kind_t;

typedef struct track_problem_s
{
    track_problem_kind_t kind;
    int                  cell;
    int                  lane;     /* -1 = every lane                         */
    float                value;    /* the slope, for walls                    */
} track_problem_t;

/* Design checks on a loaded track: start straight, climbable faces, bales.
 * Writes up to `max_problems` (problems may be NULL) and returns how many
 * there are in all. */
int track_check(const track_state_t *track, track_problem_t *problems, int max_problems);

/* One line describing a problem, e.g. "cell 42: rising face too steep". */
void track_problem_text(const track_problem_t *problem, char *buffer, int buffer_size);

/* Checks a definition for design mistakes: the text itself (uneven rows,
 * unknown glyphs) and then track_check on the loaded result.  Writes one
 * line per problem into `report`; returns the number of problems. */
int track_lint(int track_index, char *report, int report_size);

/* ---- Queries ------------------------------------------------------------- */

float track_wrap(const track_state_t *track, float x);
int   track_cell_at(const track_state_t *track, float x);
float track_height_at(const track_state_t *track, float x);
float track_slope_at(const track_state_t *track, float x);
float track_cell_slope(const track_state_t *track, int cell);
surface_t track_surface_at(const track_state_t *track, float x, int lane);
surface_t track_cell_surface(const track_state_t *track, int cell, int lane);

/* Depth of a lane's center line, and the lane nearest a depth. */
float track_lane_depth(int lane);
int   track_lane_from_depth(float z);

/* Distance from x to the next lip within `range` (-1 = none). */
float track_next_lip(const track_state_t *track, float x, float range, int *out_lip);

/* Distance from x to the first cell in `lane` with `surface` within `range`
 * (0 when x is already on it, -1 = none). */
float track_scan_lane(const track_state_t *track, float x, int lane, float range,
                      surface_t surface);

/* Length of the run of `surface` cells starting at x in `lane` (px). */
float track_run_length(const track_state_t *track, float x, int lane, surface_t surface);

/* Lap number (0 based) and fraction of the lap for an unwrapped x. */
int   track_lap_of(const track_state_t *track, float x);
float track_lap_fraction(const track_state_t *track, float x);

#endif /* TRACK_H */
