/*
 * background.h
 * ----------------------------------------------------------------------------
 * Procedural skies and scenery behind (and in front of) the track, one look
 * per venue: a sunset over layered mesas, rain over pine ridges, and a
 * starry night on the salt flats with floodlight towers.
 *
 * Hills are drawn from hashed noise in columns, so they tile forever and
 * scroll at their own parallax rate with no textures.  Weather (dust motes,
 * rain, stars) is a small array owned by this module.
 * ----------------------------------------------------------------------------
 */

#ifndef BACKGROUND_H
#define BACKGROUND_H

#include <stdbool.h>

#include "entity.h"

#define BACKGROUND_WEATHER_COUNT 120

typedef struct weather_mote_s
{
    float x, y;                 /* screen space                              */
    float speed;
    float size;
    float phase;
} weather_mote_t;

typedef struct background_state_s
{
    int            venue;
    float          time;
    weather_mote_t weather[BACKGROUND_WEATHER_COUNT];
} background_state_t;

/* Switches the scenery to a venue and reseeds the weather. */
void background_prepare(game_t *game, int venue);
void background_update(game_t *game, float delta_seconds);

/* Sky, celestial body, hills and far trackside items for a camera x. */
void background_draw_sky(const game_t *game, float camera_x, float lift);

/* Weather over everything (rain streaks, dust). */
void background_draw_weather(const game_t *game);

/* Deterministic hash noise in [0, 1) for scenery placement. */
float background_hash(int value, int salt);

#endif /* BACKGROUND_H */
