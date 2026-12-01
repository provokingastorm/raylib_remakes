/*
 * save.c
 * ----------------------------------------------------------------------------
 * Progress file reading and writing (see save.h).
 * ----------------------------------------------------------------------------
 */

#include "save.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "player.h"
#include "weapon.h"

void save_new_progress(progress_t *const progress)
{
    memset(progress, 0, sizeof(*progress));
    progress->money = START_MONEY;
    progress->owned[WEAPON_NONE] = true;
    progress->owned[WEAPON_PISTOL] = true;
    progress->ammo[WEAPON_PISTOL] = 48;
    progress->clock_hours = START_HOUR;
    progress->day = 1;
}

bool save_read(game_t *const game)
{
    progress_t *const progress = &game->progress;
    save_new_progress(progress);
    if (game->headless || game->scripted_input)
    {
        return false;
    }
    FILE *const file = fopen(SAVE_FILE_NAME, "r");
    if (file == NULL)
    {
        return false;
    }
    char key[64];
    char value[64];
    while (fscanf(file, "%63s %63s", key, value) == 2)
    {
        const int number = atoi(value);
        const float real = (float)atof(value);
        if (strcmp(key, "money") == 0)
        {
            progress->money = number;
        }
        else if (strcmp(key, "missions") == 0)
        {
            progress->missions_done = number;
        }
        else if (strcmp(key, "finished") == 0)
        {
            progress->finished_story = number != 0;
        }
        else if (strncmp(key, "hideout", 7) == 0)
        {
            const int index = atoi(key + 7);
            if (index >= 0 && index < MAX_HIDEOUTS)
            {
                progress->hideout_cleared[index] = number != 0;
            }
        }
        else if (strncmp(key, "owned", 5) == 0)
        {
            const int index = atoi(key + 5);
            if (index >= 0 && index < WEAPON_COUNT)
            {
                progress->owned[index] = number != 0;
            }
        }
        else if (strncmp(key, "ammo", 4) == 0)
        {
            const int index = atoi(key + 4);
            if (index >= 0 && index < WEAPON_COUNT)
            {
                progress->ammo[index] = number;
            }
        }
        else if (strcmp(key, "armor") == 0)
        {
            progress->armor = real;
        }
        else if (strcmp(key, "clock") == 0)
        {
            progress->clock_hours = real;
        }
        else if (strcmp(key, "day") == 0)
        {
            progress->day = number;
        }
        else if (strcmp(key, "kills") == 0)
        {
            progress->kills = number;
        }
        else if (strcmp(key, "headshots") == 0)
        {
            progress->headshots = number;
        }
        else if (strcmp(key, "deaths") == 0)
        {
            progress->deaths = number;
        }
        else if (strcmp(key, "shots") == 0)
        {
            progress->shots = number;
        }
        else if (strcmp(key, "hits") == 0)
        {
            progress->hits = number;
        }
        else if (strcmp(key, "cars") == 0)
        {
            progress->cars_stolen = number;
        }
        else if (strcmp(key, "seconds") == 0)
        {
            progress->play_seconds = real;
        }
    }
    fclose(file);
    progress->owned[WEAPON_NONE] = true;
    progress->owned[WEAPON_PISTOL] = true;
    progress->has_save = true;
    return true;
}

void save_write(game_t *const game)
{
    /* --verify and --capture never touch the player's save, and a co-op
     * client's progress is the host's. */
    if (game->headless || game->scripted_input || game->net.role == NET_ROLE_CLIENT)
    {
        return;
    }
    progress_t *const progress = &game->progress;
    player_store_loadout(game, 0);
    progress->clock_hours = game->clock_hours;
    progress->day = game->day;
    FILE *const file = fopen(SAVE_FILE_NAME, "w");
    if (file == NULL)
    {
        TraceLog(LOG_WARNING, "SAVE: could not write %s", SAVE_FILE_NAME);
        return;
    }
    fprintf(file, "money %d\n", progress->money);
    fprintf(file, "missions %d\n", progress->missions_done);
    fprintf(file, "finished %d\n", progress->finished_story ? 1 : 0);
    for (int index = 0; index < MAX_HIDEOUTS; ++index)
    {
        fprintf(file, "hideout%d %d\n", index, progress->hideout_cleared[index] ? 1 : 0);
    }
    for (int index = 0; index < WEAPON_COUNT; ++index)
    {
        fprintf(file, "owned%d %d\n", index, progress->owned[index] ? 1 : 0);
        fprintf(file, "ammo%d %d\n", index, progress->ammo[index]);
    }
    fprintf(file, "armor %.1f\n", progress->armor);
    fprintf(file, "clock %.3f\n", progress->clock_hours);
    fprintf(file, "day %d\n", progress->day);
    fprintf(file, "kills %d\n", progress->kills);
    fprintf(file, "headshots %d\n", progress->headshots);
    fprintf(file, "deaths %d\n", progress->deaths);
    fprintf(file, "shots %d\n", progress->shots);
    fprintf(file, "hits %d\n", progress->hits);
    fprintf(file, "cars %d\n", progress->cars_stolen);
    fprintf(file, "seconds %.1f\n", progress->play_seconds);
    fclose(file);
    progress->has_save = true;
}
