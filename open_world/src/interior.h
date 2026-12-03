/*
 * interior.h
 * ----------------------------------------------------------------------------
 * Building interiors: a few doors on the island that lead inside.
 *
 *   Safehouse          the Elm Heights walk-up next to the Lantern Diner
 *   Halden Building    an office floor in The Spire
 *   Workshop           a car workshop on Foundry Row
 *   The Brine Barrel   a dockside bar in Saltmarsh Docks
 *
 * How it works
 *   Each room is real geometry: solid furniture (the low pieces count as
 *   cover), walls that stop bullets and the camera, glowing lamps and
 *   screens.  The rooms are built far out at sea (config.h's
 *   INTERIOR_ZONE_*), past the fog from anywhere on the island, so walking
 *   through a door is a teleport to the room and back.
 *
 *   Doors are placed when the city is generated: for each room, the first
 *   block of the right kind in the right district with a street-facing wall
 *   whose sidewalk is clear.  A custom level without such a block simply
 *   has no door for that room.
 *
 *   While wanted, doors stay shut ("lose the police first").  Inside, the
 *   minimap, map and GPS work from the door outside, and the lighting is
 *   the room's own, whatever the hour.
 * ----------------------------------------------------------------------------
 */

#ifndef INTERIOR_H
#define INTERIOR_H

#include <stdbool.h>

#include "raylib.h"
#include "city.h"
#include "entity.h"

#define INTERIOR_DOOR_RADIUS 1.6f   /* how close to stand to use a door */

typedef enum interior_id_e
{
    INTERIOR_SAFEHOUSE = 0,
    INTERIOR_OFFICES,
    INTERIOR_WORKSHOP,
    INTERIOR_BAR,
    INTERIOR_APARTMENT
}
interior_id_t;

/* Places the doors and builds the rooms' collision.  citygen.c calls it
 * once the island is built (it needs the collision grid). */
void interiors_generate(city_t *city);

/* The interior a point is in, or -1 outside. */
int interior_at(const city_t *city, Vector3 position);

/* The room's name ("Safehouse"), or NULL outside. */
const char *interior_title_at(const city_t *city, Vector3 position);

/* Where a point is "on the map": the door outside for a point indoors,
 * otherwise the point itself. */
Vector3 interior_map_position(const city_t *city, Vector3 position);

/* A door within reach of `position`: its interior index, or -1.
 * `leaving` says whether it is the way out of a room.  Writes the prompt
 * ("Enter the safehouse", "Leave", or why it is shut); `usable` is false
 * when the door is shut. */
int interior_door_near(const game_t *game, Vector3 position, bool *leaving, bool *usable,
                       char *prompt, int prompt_size);

/* Walks `player` (seat `slot`) through the door near them.  False if there
 * is none or it is shut. */
bool interior_use_door(game_t *game, int slot, entity_t *player);

/* Rendering (render.c): GPU meshes for the rooms and the doors. */
void interior_build_meshes(game_t *game);
void interior_free_meshes(game_t *game);
void interior_draw(game_t *game);

#endif /* INTERIOR_H */
