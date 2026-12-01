/*
 * save.h
 * ----------------------------------------------------------------------------
 * Story progress and its file on disk.
 *
 * progress_t is everything that survives quitting: money, how far the story
 * has got, which hideouts are cleared, the player's weapons, ammo and armor,
 * the time of day, and a few stats for the end credits.  It is written as
 * plain "key value" lines to port_calder_save.txt in the working directory
 * whenever something worth keeping happens (missions, hideouts, the shop,
 * quitting to the title).
 * ----------------------------------------------------------------------------
 */

#ifndef SAVE_H
#define SAVE_H

#include <stdbool.h>

#include "city.h"
#include "entity.h"

#define SAVE_FILE_NAME "port_calder_save.txt"

typedef struct progress_s
{
    bool  has_save;
    int   money;
    int   missions_done;
    bool  finished_story;
    bool  hideout_cleared[MAX_HIDEOUTS];
    bool  owned[WEAPON_COUNT];
    int   ammo[WEAPON_COUNT];
    float armor;
    float clock_hours;
    int   day;
    int   kills;
    int   headshots;
    int   deaths;
    int   shots;
    int   hits;
    int   cars_stolen;
    float play_seconds;
} progress_t;

/* A brand new game's progress. */
void save_new_progress(progress_t *progress);

/* Reads the save into game->progress; false (and a new game) if missing. */
bool save_read(game_t *game);

/* Writes game->progress (after copying the player's loadout into it). */
void save_write(game_t *game);

#endif /* SAVE_H */
