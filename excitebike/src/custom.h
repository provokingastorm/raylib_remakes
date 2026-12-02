/*
 * custom.h
 * ----------------------------------------------------------------------------
 * Custom tracks: the editable form of a track, its text, and the save slots
 * on disk.
 *
 * custom_track_t is what the editor changes: one height per cell boundary
 * (in HEIGHT_UNITs) and one surface per cell per lane.  To ride it,
 * custom_build_text turns it into exactly the text format the built-in
 * tracks use (tracks.h) and fills a track_def_t; tracks_bind_custom serves
 * that as TRACK_CUSTOM, so loading, lint, races and --verify treat a custom
 * track the same as a built-in one.
 *
 * Slot files
 *   roostertail_track_1.txt .. roostertail_track_6.txt in the working
 *   directory, next to roostertail_save.txt:
 *
 *       roostertail-track 1
 *       name Pebble Pass
 *       venue 1                     (1 Red Mesa, 2 Pine Hollow, 3 Salt Flats)
 *       laps 3
 *       heights 0000000000024200000000...
 *       far     .........mmmm
 *       middle  ...
 *       near    ...
 *
 *   The rows use the tracks.h glyphs.  Lane rows may be short (the rest is
 *   dirt), so the file can be edited by hand.
 *
 * Export
 *   custom_export_c writes roostertail_track_N.export.c: the track as a
 *   track_block_t array in the style of tracks.c, ready to paste in.
 * ----------------------------------------------------------------------------
 */

#ifndef CUSTOM_H
#define CUSTOM_H

#include <stdbool.h>

#include "config.h"
#include "track.h"
#include "tracks.h"

typedef struct custom_track_s
{
    char          name[CUSTOM_NAME_LENGTH + 1];
    int           venue;
    int           laps;
    int           cell_count;
    unsigned char heights[MAX_TRACK_CELLS];               /* 0..CUSTOM_MAX_HEIGHT */
    unsigned char surfaces[LANE_COUNT][MAX_TRACK_CELLS];  /* surface_t            */
} custom_track_t;

/* The track as text, plus the definition that points at it. */
typedef struct custom_text_s
{
    char          name[CUSTOM_NAME_LENGTH + 1];
    char          blurb[48];
    char          rows[TRACK_ROWS][MAX_TRACK_CELLS + 1];
    track_block_t block;
    track_def_t   def;
} custom_text_t;

/* A flat loop of EDITOR_BLANK_CELLS cells at Red Mesa. */
void custom_make_blank(custom_track_t *track, const char *name);

/* A copy of built-in track `track_index`. */
void custom_from_builtin(custom_track_t *track, int track_index);

/* Fills `text` (rows and def) from the track.  Bind &text->def with
 * tracks_bind_custom to ride it. */
void custom_build_text(const custom_track_t *track, custom_text_t *text);

/* Glyphs of the track text (tracks.h). */
char custom_height_glyph(int units);
char custom_surface_glyph(int surface);

/* ---- Slots (0 based) --------------------------------------------------- */

void custom_slot_path(int slot, char *buffer, int buffer_size);
bool custom_slot_exists(int slot);

/* Returns false (and leaves `track` blank) when the file is missing or
 * unreadable; `error` (may be NULL) says why. */
bool custom_load(custom_track_t *track, int slot, char *error, int error_size);
bool custom_save(const custom_track_t *track, int slot);
bool custom_delete(int slot);

/* Writes the tracks.c snippet; `out_path` receives the file name. */
bool custom_export_c(const custom_track_t *track, int slot, char *out_path, int out_size);

/* Approximate lap time at throttle speed, for menus. */
float custom_lap_seconds(const custom_track_t *track);

#endif /* CUSTOM_H */
