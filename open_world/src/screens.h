/*
 * screens.h
 * ----------------------------------------------------------------------------
 * Menus and full-screen overlays.
 *
 *   Title      over a slow flight above the city: continue, new game,
 *              controls, quit
 *   Pause      resume, map, controls, save and quit to title
 *   Map        the whole island: pan and zoom, district control, contacts,
 *              shops, hideouts, the objective; click (or confirm) to drop a
 *              waypoint that the minimap's GPS will route to
 *   Shop       Calder Hardware: guns, ammo, grenades, armor, first aid
 *   Death      "FLATLINED", then a respawn at the hospital
 *   Ending     credits and story stats after the last mission
 * ----------------------------------------------------------------------------
 */

#ifndef SCREENS_H
#define SCREENS_H

#include "entity.h"

/* Menu input for whichever screen or overlay is up.  Once per step. */
void screens_update(game_t *game, float delta_seconds);

/* Draws the active screen / overlay (after the HUD). */
void screens_draw(game_t *game);

/* Sells shop item `index` to `player` if they can have it.  The host
 * calls this for a co-op client's orders. */
bool screens_shop_buy(game_t *game, entity_t *player, int index);

#endif /* SCREENS_H */
