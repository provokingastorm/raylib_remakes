/*
 * background.h
 * ----------------------------------------------------------------------------
 * Procedural night skies behind the courtyards, one look per district:
 *
 *   0  Outer Wall          cold blue night, pale moon, falling blossoms
 *   1  Festival Rooftops   plum dusk, lantern strings, drifting sparks
 *   2  Inner Keep          green mist, a huge moon, falling leaves
 *
 * The still layers (sky, moon, mountains, pagodas, town roofs) are painted
 * once into a render texture when the district changes; stars, clouds and
 * petals are drawn live on top.  Each district also owns the palette the
 * tile renderer uses, so terrain and sky always match.
 * ----------------------------------------------------------------------------
 */

#ifndef BACKGROUND_H
#define BACKGROUND_H

#include <stdbool.h>

#include "entity.h"

#define BACKGROUND_PETALS 40

typedef struct theme_s
{
    Color sky_top;
    Color sky_bottom;
    Color moon;
    Color far_hills;
    Color near_roofs;
    Color mist;
    Color petal;
    Color tile_face;        /* wall plaster                                  */
    Color tile_inner;       /* deep inside a wall mass                       */
    Color tile_edge;        /* outlines                                      */
    Color tile_cap;         /* roof tiles along exposed tops                 */
    Color accent;           /* HUD and menu highlights                       */
    Vector2 moon_position;
    float   moon_radius;
} theme_t;

typedef struct petal_s
{
    Vector2 position;
    float   fall_speed;
    float   drift;
    float   phase;
    float   size;
    float   angle;
    float   spin;
} petal_t;

typedef struct background_state_s
{
    bool            built;
    int             built_district;
    RenderTexture2D texture;        /* VIRTUAL_WIDTH x VIRTUAL_HEIGHT        */
    petal_t         petals[BACKGROUND_PETALS];
    float           time;
} background_state_t;

const theme_t *background_theme(int district);

/* Paints the still layers for `district` (no-op if already painted or when
 * running headless). */
void background_prepare(game_t *game, int district);

void background_update(game_t *game, float delta_seconds);

/* Draws the whole sky with its top edge at screen y = `top`. */
void background_draw(const game_t *game, float top);

void background_unload(game_t *game);

#endif /* BACKGROUND_H */
