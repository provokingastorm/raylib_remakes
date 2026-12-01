/*
 * save.h
 * ----------------------------------------------------------------------------
 * Progress on disk: the best lap and best time trial for every track, and
 * the best championship finish at every venue.  Stored as a small text file
 * in the working directory (roostertail_save.txt) so it is easy to inspect
 * or delete.
 *
 * Venue N unlocks (for both modes) when the cup at venue N - 1 has been
 * finished on the podium.
 * ----------------------------------------------------------------------------
 */

#ifndef SAVE_H
#define SAVE_H

#include <stdbool.h>

#include "config.h"

typedef struct save_state_s
{
    float best_lap[TRACK_COUNT];        /* seconds, 0 = none                */
    float best_time[TRACK_COUNT];       /* time trial total, 0 = none       */
    int   cup_best_place[VENUE_COUNT];  /* 1..6, 0 = never finished         */
    bool  unlock_all;                   /* dev toggle (F2 on the menus)     */
    bool  disabled;                     /* verify / capture runs never write */
} save_state_t;

void save_load(save_state_t *save);
void save_write(const save_state_t *save);

/* Each returns true when the value is a new record (and stores it). */
bool save_record_lap(save_state_t *save, int track_index, float seconds);
bool save_record_time(save_state_t *save, int track_index, float seconds);
bool save_record_cup(save_state_t *save, int venue, int place);

bool save_venue_unlocked(const save_state_t *save, int venue);

#endif /* SAVE_H */
