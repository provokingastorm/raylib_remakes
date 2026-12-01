/*
 * save.h
 * ----------------------------------------------------------------------------
 * Progress on disk: which stages are cleared, the best time and the most
 * charms for each.  Stored as a small text file next to the executable's
 * working directory (moonstep_save.txt) so it is easy to inspect or delete.
 *
 * Stage N unlocks when stage N - 1 is cleared.
 * ----------------------------------------------------------------------------
 */

#ifndef SAVE_H
#define SAVE_H

#include <stdbool.h>

#include "config.h"

typedef struct stage_record_s
{
    bool  cleared;
    float best_time;        /* seconds, 0 = none                            */
    int   best_charms;
} stage_record_t;

typedef struct save_state_s
{
    stage_record_t stages[STAGE_COUNT];
    bool           unlock_all;    /* dev toggle (F2 on the stage select)    */
    bool           disabled;      /* capture / verify runs never write      */
} save_state_t;

void save_load(save_state_t *save);
void save_write(const save_state_t *save);

/* Records a clear.  Returns true when the time is a new best. */
bool save_record_clear(save_state_t *save, int stage_index, float seconds, int charms);

bool save_stage_unlocked(const save_state_t *save, int stage_index);

/* First stage that is unlocked but not cleared (or the last stage). */
int save_next_stage(const save_state_t *save);

int save_cleared_count(const save_state_t *save);

#endif /* SAVE_H */
