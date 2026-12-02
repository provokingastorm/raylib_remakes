/*
 * track.c
 * ----------------------------------------------------------------------------
 * Track loading, lint and queries (see track.h; the text format is in
 * tracks.h).
 * ----------------------------------------------------------------------------
 */

#include "track.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "tracks.h"

/* ========================================================================== */
/* Glyphs                                                                     */
/* ========================================================================== */

/* '0'..'9', 'a'..'k' -> 0..20, anything else -1. */
static int height_of_glyph(const char glyph)
{
    if (glyph >= '0' && glyph <= '9')
    {
        return glyph - '0';
    }
    if (glyph >= 'a' && glyph <= 'k')
    {
        return 10 + (glyph - 'a');
    }
    return -1;
}

static int surface_of_glyph(const char glyph)
{
    switch (glyph)
    {
        case '.': return SURFACE_DIRT;
        case 'm': return SURFACE_MUD;
        case 'r': return SURFACE_ROUGH;
        case 'w': return SURFACE_WATER;
        case 'b': return SURFACE_BALE;
        default:  return -1;
    }
}

/* Lane rows may be shorter than the height row (or NULL): the rest is
 * plain dirt. */
static char lane_glyph(const char *const row, const int column)
{
    if (row == NULL)
    {
        return '.';
    }
    const int length = (int)strlen(row);
    return column < length ? row[column] : '.';
}

/* ========================================================================== */
/* Loading                                                                    */
/* ========================================================================== */

static void make_flat_loop(track_state_t *const track)
{
    track->cell_count = 64;
    track->length = (float)track->cell_count * CELL_WIDTH;
    memset(track->heights, 0, sizeof(track->heights));
    memset(track->surfaces, 0, sizeof(track->surfaces));
    track->lip_count = 0;
}

static void find_lips(track_state_t *const track)
{
    /* A slope break that throws a turbo bike upward faster than the launch
     * threshold counts as a lip. */
    const float threshold = LAUNCH_MIN_VERTICAL / TURBO_SPEED;
    track->lip_count = 0;
    for (int cell = 0; cell < track->cell_count && track->lip_count < MAX_TRACK_LIPS; ++cell)
    {
        const float before = track_cell_slope(track, cell - 1);
        const float after = track_cell_slope(track, cell);
        if (before - after >= threshold && before > -0.05f)
        {
            track_lip_t *const lip = &track->lips[track->lip_count++];
            lip->x = (float)cell * CELL_WIDTH;
            lip->slope_before = before;
            lip->slope_after = after;
            lip->height = track->heights[cell];
        }
    }
}

bool track_load(track_state_t *const track, const int track_index)
{
    memset(track, 0, sizeof(*track));
    track->track_index = track_index;
    track->laps = 3;

    const track_def_t *const def = tracks_get(track_index);
    if (def == NULL)
    {
        snprintf(track->error, sizeof(track->error), "no track %d", track_index);
        make_flat_loop(track);
        return false;
    }
    track->venue = def->venue;
    track->laps = def->laps > 0 ? def->laps : 3;

    int cell = 0;
    for (int block = 0; block < def->block_count; ++block)
    {
        const track_block_t *const rows = &def->blocks[block];
        const int length = rows->rows[0] != NULL ? (int)strlen(rows->rows[0]) : 0;
        for (int column = 0; column < length; ++column)
        {
            if (cell >= MAX_TRACK_CELLS)
            {
                snprintf(track->error, sizeof(track->error), "%s is longer than %d cells",
                         def->name, MAX_TRACK_CELLS);
                make_flat_loop(track);
                return false;
            }
            const int height = height_of_glyph(rows->rows[0][column]);
            track->heights[cell] = (float)(height > 0 ? height : 0) * HEIGHT_UNIT;
            for (int lane = 0; lane < LANE_COUNT; ++lane)
            {
                const int surface = surface_of_glyph(lane_glyph(rows->rows[1 + lane], column));
                track->surfaces[lane][cell] = (unsigned char)(surface > 0 ? surface : SURFACE_DIRT);
            }
            ++cell;
        }
    }
    if (cell < 2 * START_STRAIGHT_CELLS)
    {
        snprintf(track->error, sizeof(track->error), "%s is too short", def->name);
        make_flat_loop(track);
        return false;
    }

    track->cell_count = cell;
    track->heights[cell] = track->heights[0];
    track->length = (float)cell * CELL_WIDTH;
    find_lips(track);
    return true;
}

/* ========================================================================== */
/* Lint                                                                       */
/* ========================================================================== */

static int report_line(char *const report, const int report_size, const char *const text)
{
    const size_t used = strlen(report);
    if ((int)used + (int)strlen(text) + 2 < report_size)
    {
        snprintf(report + used, (size_t)report_size - used, "%s\n", text);
    }
    return 1;
}

int track_lint(const int track_index, char *const report, const int report_size)
{
    static track_state_t track;
    char line[160];
    int problems = 0;
    report[0] = '\0';

    const track_def_t *const def = tracks_get(track_index);
    if (def == NULL)
    {
        return report_line(report, report_size, "missing definition");
    }

    /* Text: equal rows and known glyphs. */
    for (int block = 0; block < def->block_count; ++block)
    {
        const track_block_t *const rows = &def->blocks[block];
        if (rows->rows[0] == NULL)
        {
            snprintf(line, sizeof(line), "block %d has no height row", block);
            problems += report_line(report, report_size, line);
            continue;
        }
        const int length = (int)strlen(rows->rows[0]);
        for (int column = 0; column < length; ++column)
        {
            if (height_of_glyph(rows->rows[0][column]) < 0)
            {
                snprintf(line, sizeof(line), "block %d column %d: bad height '%c'", block, column,
                         rows->rows[0][column]);
                problems += report_line(report, report_size, line);
            }
        }
        for (int lane = 0; lane < LANE_COUNT; ++lane)
        {
            const char *const row = rows->rows[1 + lane];
            if (row == NULL)
            {
                continue;
            }
            const int lane_length = (int)strlen(row);
            if (lane_length > length)
            {
                snprintf(line, sizeof(line), "block %d lane %d is longer (%d) than its heights (%d)",
                         block, lane, lane_length, length);
                problems += report_line(report, report_size, line);
            }
            for (int column = 0; column < lane_length; ++column)
            {
                if (surface_of_glyph(row[column]) < 0)
                {
                    snprintf(line, sizeof(line), "block %d lane %d column %d: bad surface '%c'",
                             block, lane, column, row[column]);
                    problems += report_line(report, report_size, line);
                }
            }
        }
    }

    if (!track_load(&track, track_index))
    {
        return problems + report_line(report, report_size, track.error);
    }

    static track_problem_t found[256];
    const int count = track_check(&track, found, (int)(sizeof(found) / sizeof(found[0])));
    for (int index = 0; index < count && index < (int)(sizeof(found) / sizeof(found[0])); ++index)
    {
        track_problem_text(&found[index], line, (int)sizeof(line));
        problems += report_line(report, report_size, line);
    }
    return problems + (count > 256 ? count - 256 : 0);
}

static int add_problem(track_problem_t *const problems, const int max_problems, const int count,
                       const track_problem_kind_t kind, const int cell, const int lane,
                       const float value)
{
    if (problems != NULL && count < max_problems)
    {
        problems[count].kind = kind;
        problems[count].cell = cell;
        problems[count].lane = lane;
        problems[count].value = value;
    }
    return count + 1;
}

int track_check(const track_state_t *const track, track_problem_t *const problems,
                const int max_problems)
{
    int count = 0;

    /* Start / finish straights. */
    const float start_height = track->heights[0];
    for (int offset = -START_STRAIGHT_CELLS; offset < START_STRAIGHT_CELLS; ++offset)
    {
        const int cell = (offset + track->cell_count) % track->cell_count;
        bool busy = fabsf(track->heights[cell] - start_height) > 0.01f ||
                    fabsf(track->heights[cell + 1] - start_height) > 0.01f;
        for (int lane = 0; lane < LANE_COUNT; ++lane)
        {
            busy = busy || track->surfaces[lane][cell] != SURFACE_DIRT;
        }
        if (busy)
        {
            count = add_problem(problems, max_problems, count, TRACK_PROBLEM_BUSY_START, cell, -1,
                                0.0f);
        }
    }

    for (int cell = 0; cell < track->cell_count; ++cell)
    {
        const float slope = track_cell_slope(track, cell);
        if (slope > MAX_CLIMB_SLOPE)
        {
            count = add_problem(problems, max_problems, count, TRACK_PROBLEM_WALL, cell, -1, slope);
        }
        int bales = 0;
        for (int lane = 0; lane < LANE_COUNT; ++lane)
        {
            if (track->surfaces[lane][cell] == SURFACE_BALE)
            {
                ++bales;
                if (fabsf(slope) > 0.001f)
                {
                    count = add_problem(problems, max_problems, count,
                                        TRACK_PROBLEM_BALE_ON_SLOPE, cell, lane, slope);
                }
            }
        }
        if (bales == LANE_COUNT)
        {
            count = add_problem(problems, max_problems, count, TRACK_PROBLEM_BALE_WALL, cell, -1,
                                0.0f);
        }
    }
    return count;
}

void track_problem_text(const track_problem_t *const problem, char *const buffer,
                        const int buffer_size)
{
    switch (problem->kind)
    {
        case TRACK_PROBLEM_BUSY_START:
            snprintf(buffer, (size_t)buffer_size,
                     "cell %d: the start straight must be flat and clear", problem->cell);
            break;
        case TRACK_PROBLEM_WALL:
            snprintf(buffer, (size_t)buffer_size, "cell %d: rising face too steep to ride (%.2f)",
                     problem->cell, problem->value);
            break;
        case TRACK_PROBLEM_BALE_ON_SLOPE:
            snprintf(buffer, (size_t)buffer_size, "cell %d lane %d: bale on a slope",
                     problem->cell, problem->lane);
            break;
        case TRACK_PROBLEM_BALE_WALL:
        default:
            snprintf(buffer, (size_t)buffer_size, "cell %d: bales block every lane",
                     problem->cell);
            break;
    }
}

/* ========================================================================== */
/* Queries                                                                    */
/* ========================================================================== */

float track_wrap(const track_state_t *const track, const float x)
{
    float wrapped = fmodf(x, track->length);
    if (wrapped < 0.0f)
    {
        wrapped += track->length;
    }
    if (wrapped >= track->length)
    {
        wrapped -= track->length;
    }
    return wrapped;
}

int track_cell_at(const track_state_t *const track, const float x)
{
    int cell = (int)(track_wrap(track, x) / CELL_WIDTH);
    if (cell >= track->cell_count)
    {
        cell = track->cell_count - 1;
    }
    return cell < 0 ? 0 : cell;
}

float track_height_at(const track_state_t *const track, const float x)
{
    const float wrapped = track_wrap(track, x);
    int cell = (int)(wrapped / CELL_WIDTH);
    if (cell >= track->cell_count)
    {
        cell = track->cell_count - 1;
    }
    const float fraction = (wrapped - (float)cell * CELL_WIDTH) / CELL_WIDTH;
    return track->heights[cell] + (track->heights[cell + 1] - track->heights[cell]) * fraction;
}

float track_cell_slope(const track_state_t *const track, const int cell)
{
    const int wrapped = ((cell % track->cell_count) + track->cell_count) % track->cell_count;
    return (track->heights[wrapped + 1] - track->heights[wrapped]) / CELL_WIDTH;
}

float track_slope_at(const track_state_t *const track, const float x)
{
    return track_cell_slope(track, track_cell_at(track, x));
}

surface_t track_cell_surface(const track_state_t *const track, const int cell, const int lane)
{
    const int wrapped = ((cell % track->cell_count) + track->cell_count) % track->cell_count;
    const int clamped_lane = lane < 0 ? 0 : (lane >= LANE_COUNT ? LANE_COUNT - 1 : lane);
    return (surface_t)track->surfaces[clamped_lane][wrapped];
}

surface_t track_surface_at(const track_state_t *const track, const float x, const int lane)
{
    return track_cell_surface(track, track_cell_at(track, x), lane);
}

float track_lane_depth(const int lane)
{
    return LANE_FIRST_DEPTH + (float)lane * LANE_SPACING;
}

int track_lane_from_depth(const float z)
{
    const int lane = (int)floorf((z - LANE_FIRST_DEPTH) / LANE_SPACING + 0.5f);
    return lane < 0 ? 0 : (lane >= LANE_COUNT ? LANE_COUNT - 1 : lane);
}

float track_next_lip(const track_state_t *const track, const float x, const float range,
                     int *const out_lip)
{
    const float wrapped = track_wrap(track, x);
    float best = -1.0f;
    for (int index = 0; index < track->lip_count; ++index)
    {
        float distance = track->lips[index].x - wrapped;
        if (distance < 0.0f)
        {
            distance += track->length;
        }
        if (distance <= range && (best < 0.0f || distance < best))
        {
            best = distance;
            if (out_lip != NULL)
            {
                *out_lip = index;
            }
        }
    }
    return best;
}

float track_scan_lane(const track_state_t *const track, const float x, const int lane,
                      const float range, const surface_t surface)
{
    const float wrapped = track_wrap(track, x);
    const int first = track_cell_at(track, x);
    if (track_cell_surface(track, first, lane) == surface)
    {
        return 0.0f;
    }
    const float cell_start = (float)first * CELL_WIDTH;
    for (int step = 1; step < MAX_TRACK_CELLS; ++step)
    {
        const float distance = cell_start + (float)step * CELL_WIDTH - wrapped;
        if (distance > range)
        {
            break;
        }
        if (track_cell_surface(track, first + step, lane) == surface)
        {
            return distance;
        }
    }
    return -1.0f;
}

float track_run_length(const track_state_t *const track, const float x, const int lane,
                       const surface_t surface)
{
    const float wrapped = track_wrap(track, x);
    const int first = track_cell_at(track, x);
    if (track_cell_surface(track, first, lane) != surface)
    {
        return 0.0f;
    }
    float length = (float)(first + 1) * CELL_WIDTH - wrapped;
    for (int step = 1; step < track->cell_count; ++step)
    {
        if (track_cell_surface(track, first + step, lane) != surface)
        {
            break;
        }
        length += CELL_WIDTH;
    }
    return length;
}

int track_lap_of(const track_state_t *const track, const float x)
{
    return (int)floorf(x / track->length);
}

float track_lap_fraction(const track_state_t *const track, const float x)
{
    return track_wrap(track, x) / track->length;
}
