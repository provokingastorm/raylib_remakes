/*
 * race.c
 * ----------------------------------------------------------------------------
 * One race (see race.h).
 * ----------------------------------------------------------------------------
 */

#include "race.h"

#include <math.h>
#include <string.h>

#include "audio.h"
#include "bike.h"
#include "game.h"
#include "particles.h"
#include "rider.h"
#include "rival.h"
#include "roster.h"
#include "track.h"
#include "tracks.h"

#define GRID_FRONT_X       (-56.0f)
#define GRID_ROW_GAP       72.0f
#define MIN_ESTIMATE_SPEED 250.0f

static const int points_table[RIDER_COUNT] = { 10, 7, 5, 3, 2, 1 };

/* Front row first, three lanes per row: the player starts at the back in
 * the middle lane. */
static const int default_grid[RIDER_COUNT] = { 1, 2, 3, 4, ROSTER_PLAYER, 5 };

/* ========================================================================== */
/* Access                                                                     */
/* ========================================================================== */

entity_t *race_rider(game_t *const game, const int slot)
{
    if (slot < 0 || slot >= game->race.rider_count)
    {
        return NULL;
    }
    return entity_from_handle(game, game->race.riders[slot]);
}

const entity_t *race_rider_const(const game_t *const game, const int slot)
{
    if (slot < 0 || slot >= game->race.rider_count)
    {
        return NULL;
    }
    return entity_from_handle_const(game, game->race.riders[slot]);
}

entity_t *race_player(game_t *const game)
{
    return entity_from_handle(game, game->race.player);
}

const entity_t *race_player_const(const game_t *const game)
{
    return entity_from_handle_const(game, game->race.player);
}

const char *race_ordinal(const int place)
{
    switch (place)
    {
        case 1:  return "1ST";
        case 2:  return "2ND";
        case 3:  return "3RD";
        case 4:  return "4TH";
        case 5:  return "5TH";
        case 6:  return "6TH";
        default: return "--";
    }
}

int race_points_for_place(const int place)
{
    return place >= 1 && place <= RIDER_COUNT ? points_table[place - 1] : 0;
}

bool race_results_ready(const game_t *const game)
{
    return game->race.phase == RACE_PHASE_OVER && game->race.phase_time >= RACE_RESULTS_DELAY;
}

/* ========================================================================== */
/* Setup                                                                      */
/* ========================================================================== */

void race_begin(game_t *const game, const int track_index, const bool time_trial,
                const int *const grid)
{
    race_state_t *const race = &game->race;
    const bool autopilot = race->autopilot;
    memset(race, 0, sizeof(*race));
    race->autopilot = autopilot;
    race->track_index = track_index;
    race->time_trial = time_trial;
    race->player = ENTITY_HANDLE_NONE;

    entity_clear_all(game);
    track_load(&game->track, track_index);
    if (time_trial)
    {
        game->track.laps = TIME_TRIAL_LAPS;
    }

    if (time_trial)
    {
        entity_t *const player = rider_spawn(game, ROSTER_PLAYER, 0, GRID_FRONT_X, 1, true);
        race->riders[0] = entity_get_handle(game, player);
        race->player = race->riders[0];
        race->rider_count = 1;
    }
    else
    {
        for (int slot = 0; slot < RIDER_COUNT; ++slot)
        {
            const int roster_id = grid != NULL ? grid[slot] : default_grid[slot];
            const int row = slot / LANE_COUNT;
            const int lane = slot % LANE_COUNT;
            const float x = GRID_FRONT_X - (float)row * GRID_ROW_GAP;
            entity_t *const rider = rider_spawn(game, roster_id, slot, x, lane,
                                                roster_id == ROSTER_PLAYER);
            race->riders[slot] = entity_get_handle(game, rider);
            if (roster_id == ROSTER_PLAYER)
            {
                race->player = race->riders[slot];
            }
        }
        race->rider_count = RIDER_COUNT;
    }

    for (int slot = 0; slot < race->rider_count; ++slot)
    {
        race->order[slot] = slot;
    }
    const entity_t *const player = race_player_const(game);
    race->player_place = player != NULL ? player->place : 1;
    race->phase = RACE_PHASE_INTRO;
    race->countdown_step = 4;
}

void race_begin_practice(game_t *const game, const int track_index, const float x,
                         const int lane)
{
    race_begin(game, track_index, true, NULL);
    race_state_t *const race = &game->race;
    race->practice = true;
    race->practice_x = x;
    race->practice_lane = lane;
    game->track.laps = 1;

    entity_t *const player = race_player(game);
    if (player != NULL)
    {
        bike_place(player, &game->track, x, lane);
        player->speed = THROTTLE_SPEED;
    }
    race->phase = RACE_PHASE_RUNNING;
    race->phase_time = 0.0f;
    race->clock = 0.0f;
    race->countdown_step = 0;
}

/* ========================================================================== */
/* Running order                                                              */
/* ========================================================================== */

/* True when rider a is ahead of rider b. */
static bool ahead_of(const entity_t *const a, const entity_t *const b)
{
    const bool a_done = entity_has_flag(a, ENTITY_FLAG_FINISHED);
    const bool b_done = entity_has_flag(b, ENTITY_FLAG_FINISHED);
    if (a_done != b_done)
    {
        return a_done;
    }
    if (a_done)
    {
        return a->finish_time < b->finish_time;
    }
    return a->x > b->x;
}

static void sort_order(game_t *const game)
{
    race_state_t *const race = &game->race;
    for (int index = 1; index < race->rider_count; ++index)
    {
        const int slot = race->order[index];
        const entity_t *const rider = race_rider(game, slot);
        int position = index;
        while (position > 0 && rider != NULL)
        {
            const entity_t *const other = race_rider(game, race->order[position - 1]);
            if (other == NULL || !ahead_of(rider, other))
            {
                break;
            }
            race->order[position] = race->order[position - 1];
            --position;
        }
        race->order[position] = slot;
    }

    const int previous_place = race->player_place;
    for (int index = 0; index < race->rider_count; ++index)
    {
        entity_t *const rider = race_rider(game, race->order[index]);
        if (rider != NULL)
        {
            rider->place = index + 1;
            if (entity_has_flag(rider, ENTITY_FLAG_PLAYER))
            {
                race->player_place = index + 1;
            }
        }
    }

    /* The player just passed someone: they get the "overtaken" stimulus. */
    if (race->phase == RACE_PHASE_RUNNING && race->player_place < previous_place)
    {
        for (int place = race->player_place + 1; place <= previous_place; ++place)
        {
            entity_t *const passed = race_rider(game, race->order[place - 1]);
            if (passed != NULL && !entity_has_flag(passed, ENTITY_FLAG_PLAYER))
            {
                rival_notify_overtaken(game, passed);
            }
        }
        audio_play_volume(game, SFX_OVERTAKE, 0.03f, 0.6f);
    }
}

/* Rivals well behind the player get a little more engine, rivals well
 * ahead a little less, so the pack stays in sight. */
static void apply_rubber_band(game_t *const game)
{
    race_state_t *const race = &game->race;
    const entity_t *const player = race_player_const(game);
    if (race->time_trial || player == NULL)
    {
        return;
    }
    for (int slot = 0; slot < race->rider_count; ++slot)
    {
        entity_t *const rider = race_rider(game, slot);
        if (rider == NULL || entity_has_flag(rider, ENTITY_FLAG_PLAYER))
        {
            continue;
        }
        float band = -(rider->x - player->x) / RUBBER_BAND_DISTANCE;
        band = band < -1.0f ? -1.0f : (band > 1.0f ? 1.0f : band);
        rider->engine_power = roster_get(rider->roster_id)->power[game->track.venue] +
                              band * RUBBER_BAND_POWER;
    }
}

/* ========================================================================== */
/* Finishing                                                                  */
/* ========================================================================== */

void race_on_finish(game_t *const game, entity_t *const rider)
{
    race_state_t *const race = &game->race;
    if (entity_has_flag(rider, ENTITY_FLAG_FINISHED))
    {
        return;
    }
    rider->flags |= ENTITY_FLAG_FINISHED;
    rider->finish_time = race->clock;
    race->finished_count += 1;
    if (entity_has_flag(rider, ENTITY_FLAG_PLAYER))
    {
        sort_order(game);
        audio_play(game, SFX_FINISH, 0.0f);
        particles_confetti(game, rider->x + 60.0f, TRACK_DEPTH * 0.5f, rider->h + 120.0f, 60);
        if (!race->time_trial)
        {
            particles_text(game, rider->x + 40.0f, rider->z, rider->h + 90.0f,
                           race_ordinal(rider->place), (Color){ 255, 236, 140, 255 });
        }
    }
}

static void finalize(game_t *const game)
{
    race_state_t *const race = &game->race;
    sort_order(game);
    const float lap_length = game->track.length * (float)game->track.laps;
    float previous_time = 0.0f;
    for (int index = 0; index < race->rider_count; ++index)
    {
        const entity_t *const rider = race_rider(game, race->order[index]);
        race_result_t *const result = &race->results[index];
        memset(result, 0, sizeof(*result));
        if (rider == NULL)
        {
            continue;
        }
        result->roster_id = rider->roster_id;
        result->place = index + 1;
        result->finished = entity_has_flag(rider, ENTITY_FLAG_FINISHED);
        result->best_lap = rider->best_lap;
        result->crashes = rider->crashes;
        result->perfects = rider->perfects;
        result->points = race->time_trial ? 0 : points_table[index];
        if (result->finished)
        {
            result->time = rider->finish_time;
        }
        else
        {
            const float average = race->clock > 1.0f ? rider->x / race->clock : 0.0f;
            const float speed = average > MIN_ESTIMATE_SPEED ? average : MIN_ESTIMATE_SPEED;
            result->time = race->clock + fmaxf(0.0f, lap_length - rider->x) / speed;
        }
        if (result->time <= previous_time)
        {
            result->time = previous_time + 0.1f;
        }
        previous_time = result->time;
    }

    /* Records for the player. */
    const entity_t *const player = race_player_const(game);
    if (player != NULL && !race->autopilot)
    {
        if (player->best_lap > 0.0f)
        {
            race->new_best_lap = save_record_lap(&game->save, race->track_index, player->best_lap);
        }
        if (race->time_trial && entity_has_flag(player, ENTITY_FLAG_FINISHED))
        {
            race->new_best_time = save_record_time(&game->save, race->track_index,
                                                   player->finish_time);
        }
        save_write(&game->save);
    }

    race->phase = RACE_PHASE_OVER;
    race->phase_time = 0.0f;
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

void race_update(game_t *const game, const float delta_seconds)
{
    race_state_t *const race = &game->race;
    race->phase_time += delta_seconds;

    switch (race->phase)
    {
        case RACE_PHASE_INTRO:
            rider_update_all(game, delta_seconds, true);
            if (race->phase_time >= RACE_INTRO_SECONDS)
            {
                race->phase = RACE_PHASE_COUNTDOWN;
                race->phase_time = 0.0f;
            }
            break;

        case RACE_PHASE_COUNTDOWN:
        {
            rider_update_all(game, delta_seconds, true);
            if (race->phase_time >= RACE_COUNTDOWN_SECONDS)
            {
                race->phase = RACE_PHASE_RUNNING;
                race->phase_time = 0.0f;
                race->clock = 0.0f;
                race->countdown_step = 0;
                audio_play(game, SFX_GO, 0.0f);
                break;
            }
            const int step = 3 - (int)floorf(race->phase_time);
            if (step != race->countdown_step)
            {
                race->countdown_step = step;
                audio_play(game, SFX_COUNT_BEEP, 0.0f);
            }
            break;
        }

        case RACE_PHASE_RUNNING:
        case RACE_PHASE_FINISHED:
        case RACE_PHASE_OVER:
        {
            if (race->phase != RACE_PHASE_OVER)
            {
                race->clock += delta_seconds;
            }
            apply_rubber_band(game);
            rider_update_all(game, delta_seconds, false);
            sort_order(game);

            const entity_t *const player = race_player_const(game);
            const bool player_done = player == NULL ||
                                     entity_has_flag(player, ENTITY_FLAG_FINISHED);
            if (race->phase == RACE_PHASE_RUNNING)
            {
                if (player_done)
                {
                    race->phase = RACE_PHASE_FINISHED;
                    race->phase_time = 0.0f;
                }
                else if (race->clock > RACE_TIME_LIMIT)
                {
                    finalize(game);
                }
            }
            if (race->phase == RACE_PHASE_FINISHED &&
                (race->time_trial || race->finished_count >= race->rider_count ||
                 race->phase_time >= RACE_FINISH_GRACE_SECONDS))
            {
                finalize(game);
            }
            break;
        }

        default:
            break;
    }
}
