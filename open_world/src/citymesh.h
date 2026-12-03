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

/* (Re)builds one chunk's mesh of standing lamp posts (lamps.c). */
void citymesh_build_lamps(game_t *game, int chunk);

/* A lamp post's parts, for drawing one that is falling: post, arm, bulb.
 * Sizes and offsets from the post's foot before its yaw. */
void citymesh_lamp_part(int part, Vector3 *size, Vector3 *offset);
void citymesh_free(render_state_t *render);

#endif /* CITYMESH_H */
