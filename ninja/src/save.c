/*
 * save.c
 * ----------------------------------------------------------------------------
 * Progress file (see save.h).
 *
 * Format, one stage per line after a header:
 *   moonstep-save 1
 *   <stage index> <cleared 0/1> <best time seconds> <best charms>
 * Unknown or malformed lines are ignored, so an old or hand edited file
 * never stops the game from starting.
 * ----------------------------------------------------------------------------
 */

#include "save.h"

#include <stdio.h>
#include <string.h>

#define SAVE_FILE_NAME   "moonstep_save.txt"
#define SAVE_HEADER      "moonstep-save 1"

void save_load(save_state_t *const save)
{
    const bool disabled = save->disabled;
    memset(save, 0, sizeof(*save));
    save->disabled = disabled;
    if (disabled)
    {
        return;
    }

    FILE *const file = fopen(SAVE_FILE_NAME, "r");
    if (file == NULL)
    {
        return;
    }
    char line[128];
    while (fgets(line, sizeof(line), file) != NULL)
    {
        int index = 0;
        int cleared = 0;
        float best = 0.0f;
        int charms = 0;
        if (sscanf(line, "%d %d %f %d", &index, &cleared, &best, &charms) == 4 &&
            index >= 0 && index < STAGE_COUNT)
        {
            save->stages[index].cleared = cleared != 0;
            save->stages[index].best_time = best > 0.0f ? best : 0.0f;
            save->stages[index].best_charms = charms > 0 ? charms : 0;
        }
    }
    fclose(file);
}

void save_write(const save_state_t *const save)
{
    if (save->disabled)
    {
        return;
    }
    FILE *const file = fopen(SAVE_FILE_NAME, "w");
    if (file == NULL)
    {
        return;
    }
    fprintf(file, "%s\n", SAVE_HEADER);
    for (int index = 0; index < STAGE_COUNT; ++index)
    {
        const stage_record_t *const record = &save->stages[index];
        fprintf(file, "%d %d %.3f %d\n", index, record->cleared ? 1 : 0, record->best_time,
                record->best_charms);
    }
    fclose(file);
}

bool save_record_clear(save_state_t *const save, const int stage_index, const float seconds,
                       const int charms)
{
    if (stage_index < 0 || stage_index >= STAGE_COUNT)
    {
        return false;
    }
    stage_record_t *const record = &save->stages[stage_index];
    const bool new_best = !record->cleared || record->best_time <= 0.0f ||
                          seconds < record->best_time;
    record->cleared = true;
    if (new_best)
    {
        record->best_time = seconds;
    }
    if (charms > record->best_charms)
    {
        record->best_charms = charms;
    }
    save_write(save);
    return new_best;
}

bool save_stage_unlocked(const save_state_t *const save, const int stage_index)
{
    if (stage_index <= 0 || save->unlock_all)
    {
        return true;
    }
    if (stage_index >= STAGE_COUNT)
    {
        return false;
    }
    return save->stages[stage_index - 1].cleared || save->stages[stage_index].cleared;
}

int save_next_stage(const save_state_t *const save)
{
    for (int index = 0; index < STAGE_COUNT; ++index)
    {
        if (!save->stages[index].cleared && save_stage_unlocked(save, index))
        {
            return index;
        }
    }
    return STAGE_COUNT - 1;
}

int save_cleared_count(const save_state_t *const save)
{
    int count = 0;
    for (int index = 0; index < STAGE_COUNT; ++index)
    {
        if (save->stages[index].cleared)
        {
            ++count;
        }
    }
    return count;
}
