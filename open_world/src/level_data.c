#include "level_data.h"

#include <stdio.h>
#include <string.h>

#include "config.h"

static const char *const default_layout[CITY_BLOCKS] =
{
    "HHAOPPOFWF", "HDRTOTOFKF", "RHEOTTKWFF", "$HRLTVTGFK", "HRHOTKOFFW",
    "RHROLOTKF$", "HRHOOOKWFF", "WLCWCWKCWL", "CKWCYCWLCW", "WCLQWCWCKC",
}
;

static district_t layout_district(const int x, const int z)
{
    if (z >= 7)
        return DISTRICT_DOCKS;
    if (x <= 2)
        return DISTRICT_ELM;
    if (x >= 7)
        return DISTRICT_FOUNDRY;
    return DISTRICT_SPIRE;
}

static bool known_glyph(const char glyph)
{
    return glyph != '\0' && glyph != ' ' && strchr("HROTP LWC FKDA$GVYQE", glyph) != NULL;
}

void city_layout_default(char layout[CITY_BLOCKS][CITY_BLOCKS + 1])
{
    for (int row = 0; row < CITY_BLOCKS; ++row)
    {
        memcpy(layout[row], default_layout[row], CITY_BLOCKS);
        layout[row][CITY_BLOCKS] = '\0';
    }
}

void city_layout_app_path(char *const path, const size_t capacity)
{
    const char *const directory = GetApplicationDirectory();
    snprintf(path, capacity, "%s%s", directory != NULL ? directory : "", CITY_LEVEL_FILE_NAME);
}

static void layout_error(char *const error, const size_t capacity, const char *const message)
{
    if (error != NULL && capacity > 0)
        snprintf(error, capacity, "%s", message);
}

bool city_layout_validate(const char layout[CITY_BLOCKS][CITY_BLOCKS + 1], char *const error,
                          const size_t error_capacity)
{
    int counts[256] =
    {
        0
    }
    ;
    int hideouts[DISTRICT_COUNT] =
    {
        0
    }
    ;
    int shops[DISTRICT_COUNT] =
    {
        0
    }
    ;
    for (int z = 0; z < CITY_BLOCKS; ++z)
    {
        for (int x = 0; x < CITY_BLOCKS; ++x)
        {
            const unsigned char glyph = (unsigned char)layout[z][x];
            if (!known_glyph((char)glyph))
            {
                if (error != NULL && error_capacity > 0)
                    snprintf(error, error_capacity, "Unknown block '%c' at row %d, column %d.",
                             glyph, z + 1, x + 1);
                return false;
            }
            counts[glyph]++;
            const district_t district = layout_district(x, z);
            if (glyph == 'K')
                hideouts[district]++;
            if (glyph == '$')
                shops[district]++;
        }
    }

    static const char unique[] = "DAGVYQE";
    for (size_t index = 0; index < sizeof(unique) - 1; ++index)
    {
        const char glyph = unique[index];
        if (counts[(unsigned char)glyph] != 1)
        {
            if (error != NULL && error_capacity > 0)
                snprintf(error, error_capacity, "Keep exactly one %c landmark (currently %d).",
                         glyph, counts[(unsigned char)glyph]);
            return false;
        }
    }
    if (shops[DISTRICT_ELM] != 1 || shops[DISTRICT_FOUNDRY] != 1 || shops[DISTRICT_SPIRE] != 0 ||
        shops[DISTRICT_DOCKS] != 0)
    {
        layout_error(error, error_capacity,
                     "Keep one Calder Hardware in Elm and one in Foundry Row.");
        return false;
    }
    for (int district = DISTRICT_SPIRE; district < DISTRICT_COUNT; ++district)
    {
        if (hideouts[district] != 3)
        {
            static const char *const names[DISTRICT_COUNT] =
            {
                "Elm", "Spire", "Foundry", "Docks"
            }
            ;
            if (error != NULL && error_capacity > 0)
                snprintf(error, error_capacity, "%s needs exactly three hideouts (currently %d).",
                         names[district], hideouts[district]);
            return false;
        }
    }

    if (error != NULL && error_capacity > 0)
        error[0] = '\0';
    return true;
}

bool city_layout_load(char layout[CITY_BLOCKS][CITY_BLOCKS + 1], unsigned int *const seed,
                      const char *const path, char *const error, const size_t error_capacity)
{
    FILE *const file = fopen(path, "r");
    if (file == NULL)
    {
        if (error != NULL && error_capacity > 0)
            snprintf(error, error_capacity, "Could not open %s.", path);
        return false;
    }

    char candidate[CITY_BLOCKS][CITY_BLOCKS + 1];
    unsigned int candidate_seed = CITY_SEED;
    int rows = 0;
    char line[128];
    while (fgets(line, sizeof(line), file) != NULL)
    {
        size_t length = strcspn(line, "\r\n");
        line[length] = '\0';
        if (length == 0 || line[0] == '#')
            continue;
        if (strncmp(line, "seed ", 5) == 0)
        {
            unsigned int parsed = 0;
            if (sscanf(line + 5, "%u", &parsed) != 1)
            {
                fclose(file);
                if (error != NULL && error_capacity > 0)
                    snprintf(error, error_capacity, "Invalid seed value.");
                return false;
            }
            candidate_seed = parsed;
            continue;
        }
        if (length != CITY_BLOCKS || rows >= CITY_BLOCKS)
        {
            fclose(file);
            if (error != NULL && error_capacity > 0)
                snprintf(error, error_capacity, "Expected exactly %d rows of %d block glyphs.",
                         CITY_BLOCKS, CITY_BLOCKS);
            return false;
        }
        memcpy(candidate[rows], line, CITY_BLOCKS);
        candidate[rows][CITY_BLOCKS] = '\0';
        ++rows;
    }
    fclose(file);
    if (rows != CITY_BLOCKS)
    {
        if (error != NULL && error_capacity > 0)
            snprintf(error, error_capacity, "Expected %d rows; found %d.", CITY_BLOCKS, rows);
        return false;
    }
    if (!city_layout_validate((const char (*)[CITY_BLOCKS + 1]) candidate, error, error_capacity))
        return false;
    memcpy(layout, candidate, sizeof(candidate));
    if (seed != NULL)
        *seed = candidate_seed;
    return true;
}

bool city_layout_save(const char layout[CITY_BLOCKS][CITY_BLOCKS + 1], const unsigned int seed,
                      const char *const path, char *const error, const size_t error_capacity)
{
    if (!city_layout_validate(layout, error, error_capacity))
        return false;
    char temporary[512];
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    FILE *const file = fopen(temporary, "w");
    if (file == NULL)
    {
        if (error != NULL && error_capacity > 0)
            snprintf(error, error_capacity, "Could not write %s.", temporary);
        return false;
    }
    fprintf(file, "# Port Calder city layout v1\nseed %u\n", seed);
    for (int row = 0; row < CITY_BLOCKS; ++row)
        fprintf(file, "%.*s\n", CITY_BLOCKS, layout[row]);
    const bool written = fclose(file) == 0;
    if (!written)
    {
        remove(temporary);
        if (error != NULL && error_capacity > 0)
            snprintf(error, error_capacity, "Could not replace %s.", path);
        return false;
    }
    remove(path);
    if (rename(temporary, path) != 0)
    {
        remove(temporary);
        if (error != NULL && error_capacity > 0)
            snprintf(error, error_capacity, "Could not replace %s.", path);
        return false;
    }
    if (error != NULL && error_capacity > 0)
        error[0] = '\0';
    return true;
}
