/*
 * custom.c
 * ----------------------------------------------------------------------------
 * Custom track model, text, slot files and export (see custom.h).
 * ----------------------------------------------------------------------------
 */

#include "custom.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FILE_MAGIC           "roostertail-track"
#define FILE_VERSION         1
#define LINE_LENGTH          (MAX_TRACK_CELLS + 64)
#define EXPORT_MIN_BLOCK     16      /* blocks in the export run 16..64 cells */
#define EXPORT_MAX_BLOCK     64
#define EXPORT_QUIET_RADIUS  3       /* flat, clear cells each side of a split */

static const char *const lane_keys[LANE_COUNT] = { "far", "middle", "near" };

/* ========================================================================== */
/* Glyphs                                                                     */
/* ========================================================================== */

char custom_height_glyph(const int units)
{
    const int clamped = units < 0 ? 0 : (units > CUSTOM_MAX_HEIGHT ? CUSTOM_MAX_HEIGHT : units);
    return clamped < 10 ? (char)('0' + clamped) : (char)('a' + clamped - 10);
}

char custom_surface_glyph(const int surface)
{
    switch (surface)
    {
        case SURFACE_MUD:   return 'm';
        case SURFACE_ROUGH: return 'r';
        case SURFACE_WATER: return 'w';
        case SURFACE_BALE:  return 'b';
        default:            return '.';
    }
}

static int height_from_glyph(const char glyph)
{
    if (glyph >= '0' && glyph <= '9')
    {
        return glyph - '0';
    }
    if (glyph >= 'a' && glyph <= 'a' + CUSTOM_MAX_HEIGHT - 10)
    {
        return 10 + (glyph - 'a');
    }
    return -1;
}

static int surface_from_glyph(const char glyph)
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

/* ========================================================================== */
/* Building                                                                   */
/* ========================================================================== */

void custom_make_blank(custom_track_t *const track, const char *const name)
{
    memset(track, 0, sizeof(*track));
    snprintf(track->name, sizeof(track->name), "%s", name != NULL ? name : "New Track");
    track->venue = 0;
    track->laps = 3;
    track->cell_count = EDITOR_BLANK_CELLS;
}

void custom_from_builtin(custom_track_t *const track, const int track_index)
{
    static track_state_t loaded;
    memset(track, 0, sizeof(*track));
    track_load(&loaded, track_index);
    const track_def_t *const def = tracks_get(track_index);
    snprintf(track->name, sizeof(track->name), "%.18s Remix", def != NULL ? def->name : "Track");
    track->venue = loaded.venue;
    track->laps = loaded.laps;
    track->cell_count = loaded.cell_count;
    for (int cell = 0; cell < loaded.cell_count; ++cell)
    {
        const int units = (int)(loaded.heights[cell] / HEIGHT_UNIT + 0.5f);
        track->heights[cell] = (unsigned char)(units > CUSTOM_MAX_HEIGHT ? CUSTOM_MAX_HEIGHT : units);
        for (int lane = 0; lane < LANE_COUNT; ++lane)
        {
            track->surfaces[lane][cell] = loaded.surfaces[lane][cell];
        }
    }
}

void custom_build_text(const custom_track_t *const track, custom_text_t *const text)
{
    const int count = track->cell_count < MAX_TRACK_CELLS ? track->cell_count : MAX_TRACK_CELLS;
    snprintf(text->name, sizeof(text->name), "%s", track->name);
    snprintf(text->blurb, sizeof(text->blurb), "A custom track, %d cells.", count);
    for (int cell = 0; cell < count; ++cell)
    {
        text->rows[0][cell] = custom_height_glyph(track->heights[cell]);
        for (int lane = 0; lane < LANE_COUNT; ++lane)
        {
            text->rows[1 + lane][cell] = custom_surface_glyph(track->surfaces[lane][cell]);
        }
    }
    for (int row = 0; row < TRACK_ROWS; ++row)
    {
        text->rows[row][count] = '\0';
        text->block.rows[row] = text->rows[row];
    }
    text->def.name = text->name;
    text->def.blurb = text->blurb;
    text->def.venue = track->venue;
    text->def.laps = track->laps;
    text->def.block_count = 1;
    text->def.blocks = &text->block;
}

float custom_lap_seconds(const custom_track_t *const track)
{
    return (float)track->cell_count * CELL_WIDTH / THROTTLE_SPEED;
}

/* ========================================================================== */
/* Slots                                                                      */
/* ========================================================================== */

void custom_slot_path(const int slot, char *const buffer, const int buffer_size)
{
    snprintf(buffer, (size_t)buffer_size, "roostertail_track_%d.txt", slot + 1);
}

bool custom_slot_exists(const int slot)
{
    char path[64];
    custom_slot_path(slot, path, (int)sizeof(path));
    FILE *const file = fopen(path, "rb");
    if (file == NULL)
    {
        return false;
    }
    fclose(file);
    return true;
}

static void set_error(char *const error, const int error_size, const char *const text)
{
    if (error != NULL && error_size > 0)
    {
        snprintf(error, (size_t)error_size, "%s", text);
    }
}

/* Strips the line ending and returns the value after `key` and spaces, or
 * NULL when the line is not that key. */
static const char *value_of(char *const line, const char *const key)
{
    const size_t key_length = strlen(key);
    if (strncmp(line, key, key_length) != 0 || !isspace((unsigned char)line[key_length]))
    {
        return NULL;
    }
    const char *value = line + key_length;
    while (*value == ' ' || *value == '\t')
    {
        ++value;
    }
    return value;
}

static void trim_line(char *const line)
{
    size_t length = strlen(line);
    while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r' ||
                          line[length - 1] == ' ' || line[length - 1] == '\t'))
    {
        line[--length] = '\0';
    }
}

bool custom_load(custom_track_t *const track, const int slot, char *const error,
                 const int error_size)
{
    char path[64];
    custom_slot_path(slot, path, (int)sizeof(path));
    custom_make_blank(track, "New Track");
    FILE *const file = fopen(path, "rb");
    if (file == NULL)
    {
        set_error(error, error_size, "empty slot");
        return false;
    }

    static char line[LINE_LENGTH];
    bool magic = false;
    bool have_heights = false;
    static char lanes[LANE_COUNT][MAX_TRACK_CELLS + 1];
    memset(lanes, 0, sizeof(lanes));
    while (fgets(line, (int)sizeof(line), file) != NULL)
    {
        trim_line(line);
        const char *value = NULL;
        if (strncmp(line, FILE_MAGIC, strlen(FILE_MAGIC)) == 0)
        {
            magic = true;
        }
        else if ((value = value_of(line, "name")) != NULL)
        {
            snprintf(track->name, sizeof(track->name), "%s", value);
        }
        else if ((value = value_of(line, "venue")) != NULL)
        {
            const int venue = atoi(value) - 1;
            track->venue = venue < 0 ? 0 : (venue >= VENUE_COUNT ? VENUE_COUNT - 1 : venue);
        }
        else if ((value = value_of(line, "laps")) != NULL)
        {
            const int laps = atoi(value);
            track->laps = laps < 1 ? 1 : (laps > 9 ? 9 : laps);
        }
        else if ((value = value_of(line, "heights")) != NULL)
        {
            int count = 0;
            for (const char *glyph = value; *glyph != '\0' && count < MAX_TRACK_CELLS; ++glyph)
            {
                const int units = height_from_glyph(*glyph);
                track->heights[count++] = (unsigned char)(units > 0 ? units : 0);
            }
            track->cell_count = count;
            have_heights = true;
        }
        else
        {
            for (int lane = 0; lane < LANE_COUNT; ++lane)
            {
                if ((value = value_of(line, lane_keys[lane])) != NULL)
                {
                    snprintf(lanes[lane], sizeof(lanes[lane]), "%s", value);
                }
            }
        }
    }
    fclose(file);

    if (!magic || !have_heights)
    {
        set_error(error, error_size, "not a track file");
        custom_make_blank(track, "New Track");
        return false;
    }
    if (track->cell_count < EDITOR_MIN_CELLS)
    {
        /* Too short to ride: pad it out with flat ground. */
        for (int cell = track->cell_count; cell < EDITOR_MIN_CELLS; ++cell)
        {
            track->heights[cell] = track->cell_count > 0 ? track->heights[0] : 0;
        }
        track->cell_count = EDITOR_MIN_CELLS;
    }
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        const int length = (int)strlen(lanes[lane]);
        for (int cell = 0; cell < track->cell_count; ++cell)
        {
            const int surface = cell < length ? surface_from_glyph(lanes[lane][cell]) : SURFACE_DIRT;
            track->surfaces[lane][cell] = (unsigned char)(surface > 0 ? surface : SURFACE_DIRT);
        }
    }
    set_error(error, error_size, "");
    return true;
}

bool custom_save(const custom_track_t *const track, const int slot)
{
    char path[64];
    custom_slot_path(slot, path, (int)sizeof(path));
    FILE *const file = fopen(path, "wb");
    if (file == NULL)
    {
        return false;
    }
    static custom_text_t text;
    custom_build_text(track, &text);
    fprintf(file, "%s %d\n", FILE_MAGIC, FILE_VERSION);
    fprintf(file, "name %s\n", track->name);
    fprintf(file, "venue %d\n", track->venue + 1);
    fprintf(file, "laps %d\n", track->laps);
    fprintf(file, "heights %s\n", text.rows[0]);
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        /* Trailing dirt is implied. */
        char *const row = text.rows[1 + lane];
        int length = (int)strlen(row);
        while (length > 0 && row[length - 1] == '.')
        {
            --length;
        }
        fprintf(file, "%-7s %.*s\n", lane_keys[lane], length, row);
    }
    const bool ok = ferror(file) == 0;
    fclose(file);
    return ok;
}

bool custom_delete(const int slot)
{
    char path[64];
    custom_slot_path(slot, path, (int)sizeof(path));
    return remove(path) == 0;
}

/* ========================================================================== */
/* Export                                                                     */
/* ========================================================================== */

/* A cell the export likes to split on: flat on both sides and clear. */
static bool quiet_cell(const custom_track_t *const track, const int cell)
{
    if (cell <= 0 || cell >= track->cell_count)
    {
        return false;
    }
    if (track->heights[cell - 1] != track->heights[cell])
    {
        return false;
    }
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        if (track->surfaces[lane][cell] != SURFACE_DIRT ||
            track->surfaces[lane][cell - 1] != SURFACE_DIRT)
        {
            return false;
        }
    }
    return true;
}

/* The middle of a flat, clear run: a split here never cuts a feature. */
static bool quiet_run(const custom_track_t *const track, const int cell)
{
    for (int offset = -EXPORT_QUIET_RADIUS; offset <= EXPORT_QUIET_RADIUS; ++offset)
    {
        if (!quiet_cell(track, cell + offset))
        {
            return false;
        }
    }
    return true;
}

/* Where the block starting at `first` should end: in a flat run at ground
 * level if there is one, else any flat run, else any quiet cell. */
static int export_block_length(const custom_track_t *const track, const int first)
{
    const int left = track->cell_count - first;
    if (left <= EXPORT_MAX_BLOCK)
    {
        return left;
    }
    /* Leave at least a short block behind, never a stub. */
    const int longest = left - EXPORT_MIN_BLOCK < EXPORT_MAX_BLOCK ? left - EXPORT_MIN_BLOCK
                                                                  : EXPORT_MAX_BLOCK;
    for (int pass = 0; pass < 3; ++pass)
    {
        for (int length = longest; length >= EXPORT_MIN_BLOCK; --length)
        {
            const int split = first + length;
            const bool ground = track->heights[split] == track->heights[0];
            if ((pass == 0 && quiet_run(track, split) && ground) ||
                (pass == 1 && quiet_run(track, split)) || (pass == 2 && quiet_cell(track, split)))
            {
                return length;
            }
        }
    }
    return longest > EXPORT_MIN_BLOCK ? longest : EXPORT_MIN_BLOCK;
}

static void make_identifier(const char *const name, char *const out, const int out_size)
{
    int used = 0;
    bool underscore = false;
    if (isdigit((unsigned char)name[0]))
    {
        used = snprintf(out, (size_t)out_size, "track_");
    }
    for (const char *c = name; *c != '\0' && used < out_size - 1; ++c)
    {
        if (isalnum((unsigned char)*c))
        {
            out[used++] = (char)tolower((unsigned char)*c);
            underscore = false;
        }
        else if (!underscore && used > 0)
        {
            out[used++] = '_';
            underscore = true;
        }
    }
    while (used > 0 && out[used - 1] == '_')
    {
        --used;
    }
    if (used == 0)
    {
        used = snprintf(out, (size_t)out_size, "custom_track");
    }
    out[used] = '\0';
}

static void write_block(FILE *const file, const custom_text_t *const text, const int first,
                        const int count)
{
    int lane_lengths[LANE_COUNT];
    bool all_dirt = true;
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        int length = count;
        while (length > 0 && text->rows[1 + lane][first + length - 1] == '.')
        {
            --length;
        }
        lane_lengths[lane] = length;
        all_dirt = all_dirt && length == 0;
    }
    if (all_dirt)
    {
        fprintf(file, "    { { \"%.*s\", NULL, NULL, NULL } },\n", count, text->rows[0] + first);
        return;
    }
    fprintf(file, "    { { \"%.*s\",\n", count, text->rows[0] + first);
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        const char *const end = lane == LANE_COUNT - 1 ? " } },\n" : ",\n";
        if (lane_lengths[lane] == 0)
        {
            fprintf(file, "        NULL%s", end);
        }
        else
        {
            fprintf(file, "        \"%.*s\"%s", lane_lengths[lane], text->rows[1 + lane] + first,
                    end);
        }
    }
}

bool custom_export_c(const custom_track_t *const track, const int slot, char *const out_path,
                     const int out_size)
{
    snprintf(out_path, (size_t)out_size, "roostertail_track_%d.export.c", slot + 1);
    FILE *const file = fopen(out_path, "wb");
    if (file == NULL)
    {
        return false;
    }
    static custom_text_t text;
    custom_build_text(track, &text);
    char identifier[64];
    make_identifier(track->name, identifier, (int)sizeof(identifier));

    fprintf(file, "/* \"%s\", exported from the Roostertail track editor (slot %d).\n", track->name,
            slot + 1);
    fprintf(file, " * Paste the array into tracks.c and the line below into track_defs[],\n");
    fprintf(file, " * then run `roostertail --verify`. */\n\n");
    fprintf(file, "static const track_block_t %s[] = {\n", identifier);
    int first = 0;
    while (first < track->cell_count)
    {
        const int count = export_block_length(track, first);
        write_block(file, &text, first, count);
        first += count;
    }
    fprintf(file, "};\n\n");
    fprintf(file, "/* { \"%s\", \"%s\", %d, %d, BLOCKS(%s) }, */\n", track->name, text.blurb,
            track->venue, track->laps, identifier);
    const bool ok = ferror(file) == 0;
    fclose(file);
    return ok;
}
