#ifndef LEVEL_DATA_H
#define LEVEL_DATA_H

#include <stdbool.h>
#include <stddef.h>

#include "city.h"

#define CITY_LEVEL_FILE_NAME "port_calder_level.txt"

void city_layout_default(char layout[CITY_BLOCKS][CITY_BLOCKS + 1]);
void city_layout_app_path(char *path, size_t capacity);
bool city_layout_validate(const char layout[CITY_BLOCKS][CITY_BLOCKS + 1], char *error,
                          size_t error_capacity);
bool city_layout_load(char layout[CITY_BLOCKS][CITY_BLOCKS + 1], unsigned int *seed,
                      const char *path, char *error, size_t error_capacity);
bool city_layout_save(const char layout[CITY_BLOCKS][CITY_BLOCKS + 1], unsigned int seed,
                      const char *path, char *error, size_t error_capacity);
void city_generate_layout(city_t *city, unsigned int seed,
                          const char layout[CITY_BLOCKS][CITY_BLOCKS + 1]);

#endif
