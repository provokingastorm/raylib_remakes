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

#include "city.h"
#include "render.h"

void citymesh_make_textures(render_state_t *render);
void citymesh_build(game_t *game);

/* (Re)builds one chunk's mesh of standing lamp posts and trees. */
void citymesh_build_breakables(game_t *game, int chunk);

/* One box or upright cylinder of a breakable, from its foot before its
 * yaw (a cylinder's size is diameter, height, diameter). */
typedef struct breakable_part_s
{
    bool cylinder;
    Vector3 size;
    Vector3 offset;
    Color color;
    bool glow; /* a lamp's bulb: dark once it is down */
}
breakable_part_t;

/* The parts of `item`; returns how many (at most 4). */
int citymesh_breakable_parts(const city_breakable_t *item, breakable_part_t *parts);
void citymesh_free(render_state_t *render);

#endif /* CITYMESH_H */
