/*
 * citymesh.h
 * ----------------------------------------------------------------------------
 * Turns city_t into GPU meshes and textures, once at startup.
 *
 * Textures
 *   Three facade textures are painted pixel by pixel: an office curtain
 *   wall, apartment windows with sills, and corrugated industrial panels
 *   with strip windows.  Each is an 8 x 8 grid of window cells, one cell per
 *   floor and bay, so a wall's uvs are just its size in meters.  The alpha
 *   channel marks which windows have their lights on at night; buildings
 *   offset their uvs by whole cells so neighbors light up differently.
 *   Two soft round sprites (glow and smoke) are painted for effects.
 *
 * Geometry (per chunk and material)
 *   asphalt, raised blocks with curbs, lane dashes and crosswalks, the
 *   promenade and sea wall, every building piece (facade walls, roofs,
 *   parapets, gables) and every prop.
 * ----------------------------------------------------------------------------
 */

#ifndef CITYMESH_H
#define CITYMESH_H

#include "render.h"

void citymesh_make_textures(render_state_t *render);
void citymesh_build(game_t *game);
void citymesh_free(render_state_t *render);

#endif /* CITYMESH_H */
