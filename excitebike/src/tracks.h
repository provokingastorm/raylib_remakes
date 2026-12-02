/*
 * tracks.h
 * ----------------------------------------------------------------------------
 * The nine tracks and three venues, written as text.
 *
 * A track is a list of blocks.  Each block holds four rows of equal length,
 * one character per cell (CELL_WIDTH px):
 *
 *   row 0   heights      the ground height at the left edge of each cell:
 *                        '0'..'9' = 0..9, 'a'..'k' = 10..20, in units of
 *                        HEIGHT_UNIT px.  The ground runs in a straight
 *                        line from one cell edge to the next, so "0048c"
 *                        is a 45 degree ramp and "c0" a sheer drop.
 *   row 1   far lane     surfaces, one per cell:
 *   row 2   middle lane      '.' dirt    'm' mud      'r' ruts / rocks
 *   row 3   near lane        'w' water   'b' hay bale
 *
 * Blocks are concatenated in order and the whole thing loops: the last
 * height runs back into the first.  The start / finish line is the left
 * edge of cell 0.  The first and last START_STRAIGHT_CELLS cells must be
 * flat and clear (track_lint checks that and more).
 * ----------------------------------------------------------------------------
 */

#ifndef TRACKS_H
#define TRACKS_H

#include "raylib.h"
#include "config.h"

#define TRACK_ROWS 4

typedef struct track_block_s
{
    const char *rows[TRACK_ROWS];
} track_block_t;

typedef struct track_def_s
{
    const char          *name;
    const char          *blurb;          /* one line for the menus          */
    int                  venue;
    int                  laps;
    int                  block_count;
    const track_block_t *blocks;
} track_def_t;

/* Colors and names for one venue; background.c and render.c read these. */
typedef struct venue_def_s
{
    const char *name;
    const char *subtitle;
    Color       sky_top;
    Color       sky_bottom;
    Color       celestial;              /* sun or moon                       */
    Color       far_hills;
    Color       mid_hills;
    Color       near_hills;
    Color       soil_top;               /* the riding surface                */
    Color       soil_face;              /* the cut face at the near edge     */
    Color       soil_groove;            /* lane ruts                          */
    Color       mud;
    Color       water;
    Color       rocks;
    Color       fence;
    Color       fence_accent;
    Color       foreground;
    Color       ambient_tint;           /* multiplied over riders            */
    bool        night;
} venue_def_t;

/* 0..TRACK_COUNT-1 are the built-in tracks.  TRACK_CUSTOM is whatever the
 * track editor has bound (NULL when nothing is). */
const track_def_t *tracks_get(int track_index);
const venue_def_t *tracks_venue(int venue);

/* Binds the definition served as TRACK_CUSTOM.  The editor builds it from
 * its own text (custom.c) and rebinds it every frame, so it survives a hot
 * reload of this module's statics.  NULL unbinds. */
void tracks_bind_custom(const track_def_t *def);

/* Total cells in a track definition (sum of its block lengths). */
int tracks_cell_count(int track_index);

/* "1-2" style label: venue number, track number within the venue. */
void tracks_code(int track_index, char *buffer, int buffer_size);

#endif /* TRACKS_H */
