/*
 * save.c
 * ----------------------------------------------------------------------------
 * Progress file (see save.h).
 *
 * Format, after a header line:
 *   track <index> <best lap seconds> <best time trial seconds>
 *   cup <venue> <best place>
 * Unknown or malformed lines are ignored, so an old or hand edited file
 * never stops the game from starting.
 * ----------------------------------------------------------------------------
 */

#include "save.h"

#include <stdio.h>
#include <string.h>

#define SAVE_FILE_NAME   "roostertail_save.txt"
#define SAVE_HEADER      "roostertail-save 1"

void save_load(save_state_t *const save)
{
    const bool disabled = save->disabled;
    const bool unlock_all = save->unlock_all;
    memset(save, 0, sizeof(*save));
    save->disabled = disabled;
    save->unlock_all = unlock_all;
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
        float lap = 0.0f;
        float total = 0.0f;
        int place = 0;
        if (sscanf(line, "track %d %f %f", &index, &lap, &total) == 3 && index >= 0 &&
            index < TRACK_COUNT)
        {
            save->best_lap[index] = lap > 0.0f ? lap : 0.0f;
            save->best_time[index] = total > 0.0f ? total : 0.0f;
        }
        else if (sscanf(line, "cup %d %d", &index, &place) == 2 && index >= 0 &&
                 index < VENUE_COUNT && place >= 0 && place <= RIDER_COUNT)
        {
            save->cup_best_place[index] = place;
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
    for (int index = 0; index < TRACK_COUNT; ++index)
    {
        fprintf(file, "track %d %.3f %.3f\n", index, save->best_lap[index],
                save->best_time[index]);
    }
    for (int venue = 0; venue < VENUE_COUNT; ++venue)
    {
        fprintf(file, "cup %d %d\n", venue, save->cup_best_place[venue]);
    }
    fclose(file);
}

bool save_record_lap(save_state_t *const save, const int track_index, const float seconds)
{
    if (track_index < 0 || track_index >= TRACK_COUNT || seconds <= 0.0f)
    {
        return false;
    }
    if (save->best_lap[track_index] <= 0.0f || seconds < save->best_lap[track_index])
    {
        save->best_lap[track_index] = seconds;
        return true;
    }
    return false;
}

bool save_record_time(save_state_t *const save, const int track_index, const float seconds)
{
    if (track_index < 0 || track_index >= TRACK_COUNT || seconds <= 0.0f)
    {
        return false;
    }
    if (save->best_time[track_index] <= 0.0f || seconds < save->best_time[track_index])
    {
        save->best_time[track_index] = seconds;
        return true;
    }
    return false;
}

bool save_record_cup(save_state_t *const save, const int venue, const int place)
{
    if (venue < 0 || venue >= VENUE_COUNT || place < 1)
    {
        return false;
    }
    if (save->cup_best_place[venue] == 0 || place < save->cup_best_place[venue])
    {
        save->cup_best_place[venue] = place;
        return true;
    }
    return false;
}

bool save_venue_unlocked(const save_state_t *const save, const int venue)
{
    if (venue <= 0 || save->unlock_all)
    {
        return true;
    }
    if (venue >= VENUE_COUNT)
    {
        return false;
    }
    const int previous = save->cup_best_place[venue - 1];
    return previous >= 1 && previous <= 3;
}
