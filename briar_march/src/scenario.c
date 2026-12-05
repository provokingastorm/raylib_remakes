#include "battle.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { max_words = 14 };

typedef struct {
    FILE *file;
    const char *path;
    char line[256];
    char *words[max_words];
    int number, count;
    bool malformed;
} data_reader;

static const char terrain_ids[] = ".f^=~+";
static const char unit_ids[] = "wlos";

static FILE *open_data(const char *path)
{
#ifdef _MSC_VER
    FILE *file = NULL;
    return fopen_s(&file, path, "r") == 0 ? file : NULL;
#else
    return fopen(path, "r");
#endif
}

static bool data_result(data_reader *reader, const char *problem, char *error, size_t size)
{
    if (reader->file) fclose(reader->file);
    if (!problem) return true;
    snprintf(error, size, "%s:%d: %s", reader->path, reader->number, problem);
    return false;
}

static bool read_row(data_reader *reader)
{
    while (fgets(reader->line, sizeof reader->line, reader->file)) {
        ++reader->number;
        reader->count = 0;
        if (!strchr(reader->line, '\n') && !feof(reader->file)) {
            reader->malformed = true;
            return false;
        }
        char *comment = strchr(reader->line, '#');
        if (comment) *comment = '\0';
        char *word = reader->line;
        while (*word) {
            word += strspn(word, " \r\n\t");
            if (!*word) break;
            if (reader->count == max_words) {
                reader->malformed = true;
                return false;
            }
            reader->words[reader->count++] = word;
            word += strcspn(word, " \r\n\t");
            if (*word) *word++ = '\0';
        }
        if (reader->count) return true;
    }
    reader->malformed = ferror(reader->file) != 0;
    return false;
}

static int symbol_id(const char *symbols, char symbol)
{
    const char *found = symbol ? strchr(symbols, symbol) : NULL;
    return found ? (int)(found - symbols) : -1;
}

static int word_id(const char *symbols, const char *word)
{
    return strlen(word) == 1 ? symbol_id(symbols, word[0]) : -1;
}

static bool copy_name(char *name, size_t capacity, const char *word)
{
    size_t length = strlen(word);
    if (length >= capacity) return false;
    memcpy(name, word, length + 1);
    return true;
}

static bool read_int(const char *word, int min, int max, int *out)
{
    char *end;
    long value = strtol(word, &end, 10);
    if (end == word || *end || value < min || value > max) return false;
    *out = (int)value;
    return true;
}

static bool read_economy(rules *out, const data_reader *row)
{
    char *const *w = row->words;
    return row->count == 6 &&
           read_int(w[1], 0, gold_limit, &out->starting_gold) &&
           read_int(w[2], 1, 500, &out->keep_income) &&
           read_int(w[3], 1, 500, &out->village_income) &&
           read_int(w[4], 0, 200, &out->village_heal) &&
           read_int(w[5], 1, 999, &out->keep_hp);
}

static bool read_terrain(rules *out, const data_reader *row)
{
    char *const *w = row->words;
    if (row->count != 7) return false;
    int id = word_id(terrain_ids, w[1]);
    if (id < 0) return false;
    terrain_rule *entry = &out->terrain[id];
    if (entry->name[0] || !copy_name(entry->name, sizeof entry->name, w[2])) return false;
    for (int i = 0; i < profile_count; ++i) {
        if (!read_int(w[3 + i], 0, 9, &entry->move[i])) return false;
    }
    return read_int(w[6], 0, 90, &entry->cover);
}

static bool read_unit(rules *out, const data_reader *row)
{
    const char *profiles[] = { "foot", "mounted", "wheeled" };
    char *const *w = row->words;
    if (row->count != 13) return false;
    int id = word_id(unit_ids, w[1]);
    if (id < 0) return false;
    unit_rule *entry = &out->unit[id];
    if (entry->name[0] || !copy_name(entry->name, sizeof entry->name, w[2])) return false;
    int profile = 0;
    while (profile < profile_count && strcmp(w[9], profiles[profile]) != 0) ++profile;
    if (profile == profile_count) return false;
    entry->profile = (move_profile)profile;
    int capture_flag, mobile_flag;
    if (!read_int(w[3], 1, gold_limit, &entry->cost) ||
        !read_int(w[4], 1, 300, &entry->hp) ||
        !read_int(w[5], 1, 200, &entry->power) ||
        !read_int(w[6], 1, 8, &entry->min_range) ||
        !read_int(w[7], entry->min_range, 8, &entry->max_range) ||
        !read_int(w[8], 1, 12, &entry->move) ||
        !read_int(w[10], 0, 1, &capture_flag) ||
        !read_int(w[11], 0, 1, &mobile_flag) ||
        !read_int(w[12], 1, 250, &entry->siege)) return false;
    entry->can_capture = capture_flag != 0;
    entry->mobile_fire = mobile_flag != 0;
    return true;
}

static bool read_matchup(rules *out, const data_reader *row)
{
    if (row->count != 2 + unit_kind_count) return false;
    int id = word_id(unit_ids, row->words[1]);
    if (id < 0 || out->unit[id].matchup[0]) return false;
    for (int i = 0; i < unit_kind_count; ++i) {
        if (!read_int(row->words[2 + i], 1, 250, &out->unit[id].matchup[i])) return false;
    }
    return true;
}

bool load_rules(rules *out, const char *path, char *error, size_t error_size)
{
    data_reader reader = { .path = path, .file = open_data(path) };
    if (!reader.file) return data_result(&reader, "could not open rules", error, error_size);
    *out = (rules){ 0 };
    while (read_row(&reader)) {
        const char *key = reader.words[0];
        bool valid = false;
        if (strcmp(key, "economy") == 0) valid = !out->keep_hp && read_economy(out, &reader);
        if (strcmp(key, "terrain") == 0) valid = read_terrain(out, &reader);
        if (strcmp(key, "unit") == 0) valid = read_unit(out, &reader);
        if (strcmp(key, "matchup") == 0) valid = read_matchup(out, &reader);
        if (!valid) return data_result(&reader, "invalid or duplicate rule", error, error_size);
    }
    bool complete = !reader.malformed && out->keep_hp > 0;
    for (int i = 0; i < terrain_count; ++i) complete = complete && out->terrain[i].name[0];
    for (int i = 0; i < unit_kind_count; ++i) {
        complete = complete && out->unit[i].name[0] && out->unit[i].matchup[0];
    }
    return data_result(&reader, complete ? NULL : "incomplete rules", error, error_size);
}

static bool read_map_name(scenario *out, const data_reader *row)
{
    if (row->count < 2 || strcmp(row->words[0], "name") != 0) return false;
    size_t length = 0;
    for (int i = 1; i < row->count; ++i) {
        size_t word_length = strlen(row->words[i]);
        if (length + word_length + (i > 1 ? 1u : 0u) >= sizeof out->name) return false;
        if (i > 1) out->name[length++] = ' ';
        memcpy(out->name + length, row->words[i], word_length + 1);
        length += word_length;
    }
    return true;
}

static bool read_tiles(scenario *out, const data_reader *row, int y)
{
    if (row->count != 1 || strlen(row->words[0]) != (size_t)out->width) return false;
    for (int x = 0; x < out->width; ++x) {
        char symbol = row->words[0][x];
        int cell = y * out->width + x;
        int terrain = symbol_id(terrain_ids, symbol);
        tile ground = { .terrain = field, .site = empty_site, .owner = neutral };
        if (terrain >= 0) ground.terrain = (terrain_kind)terrain;
        else if (symbol == '1' || symbol == '2') {
            ground.site = keep;
            ground.owner = symbol == '1' ? alder : ember;
            if (out->keeps[ground.owner] != no_cell) return false;
            out->keeps[ground.owner] = cell;
        } else if (symbol == 'a' || symbol == 'b' || symbol == 'v') {
            ground.site = village;
            ground.owner = symbol == 'v' ? neutral : (symbol == 'a' ? alder : ember);
        } else return false;
        out->tiles[cell] = ground;
    }
    return true;
}

static bool read_spawn(scenario *out, const rules *catalog, const data_reader *row, bool *used)
{
    int x, y;
    char *const *w = row->words;
    if (row->count != 4 || !read_int(w[2], 0, out->width - 1, &x) ||
        !read_int(w[3], 0, out->height - 1, &y)) return false;
    int faction = word_id("ab", w[0]);
    int kind = word_id(unit_ids, w[1]);
    if (faction < 0 || kind < 0) return false;
    int cell = y * out->width + x;
    tile ground = out->tiles[cell];
    const unit_rule *rule = &catalog->unit[kind];
    if (used[cell] || ground.site == keep || !catalog->terrain[ground.terrain].move[rule->profile]) {
        return false;
    }
    used[cell] = true;
    out->starting_units[out->starting_count++] = (unit){
        .cell = cell, .hp = rule->hp, .kind = (unit_kind)kind, .owner = (side)faction
    };
    return true;
}

bool load_scenario(scenario *out, const rules *catalog, const char *path,
                   char *error, size_t error_size)
{
    data_reader reader = { .path = path, .file = open_data(path) };
    if (!reader.file) return data_result(&reader, "could not open map", error, error_size);
    *out = (scenario){ .keeps = { no_cell, no_cell } };
    if (!read_row(&reader) || !read_map_name(out, &reader) ||
        !read_row(&reader) || reader.count != 3 || strcmp(reader.words[0], "size") ||
        !read_int(reader.words[1], 2, max_width, &out->width) ||
        !read_int(reader.words[2], 1, max_height, &out->height)) {
        return data_result(&reader, "expected a map name and valid size", error, error_size);
    }
    out->cell_count = out->width * out->height;
    for (int y = 0; y < out->height; ++y) {
        if (!read_row(&reader) || !read_tiles(out, &reader, y)) {
            return data_result(&reader, "invalid map terrain row", error, error_size);
        }
    }
    if (out->keeps[alder] == no_cell || out->keeps[ember] == no_cell) {
        return data_result(&reader, "the map needs a keep for each side", error, error_size);
    }
    bool used[max_cells] = { false };
    while (read_row(&reader)) {
        if (!read_spawn(out, catalog, &reader, used)) {
            return data_result(&reader, "invalid starting unit", error, error_size);
        }
    }
    return data_result(&reader, reader.malformed ? "invalid map data" : NULL, error, error_size);
}
