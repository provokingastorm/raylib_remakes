/*
 * render.h
 * ----------------------------------------------------------------------------
 * Drawing the world.
 *
 * The frame
 *   1. sky        fullscreen gradient, sun / moon, stars (sky shader)
 *   2. city       static chunk meshes, culled by distance and view
 *   3. dynamic    people, cars, pickups, grenades (models.c), built from a
 *                 handful of unit meshes with per-part transforms
 *   4. decals     blob shadows (alpha) and, at night, pools of street light
 *                 and headlight beams (additive)
 *   5. effects    particles as billboards, tracers as camera-facing strips,
 *                 mission markers
 *   6. 2D         HUD and screens (hud.c, screens.c)
 *
 * Lighting comes from the time of day: a sun that sets into a warm dusk and
 * a moonlit night, when windows, lamps and signs light up.  The fog color
 * is the sky's horizon color so the edge of the draw distance disappears.
 *
 * The static city is split into RENDER_CHUNKS x RENDER_CHUNKS chunks, each
 * with one mesh per material (plain, office, apartment, industrial
 * facades), so a frame is ~100 draw calls for the whole skyline.
 * ----------------------------------------------------------------------------
 */

#ifndef RENDER_H
#define RENDER_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"

#define RENDER_CHUNKS 6
#define RENDER_CHUNK_SIZE 128.0f
#define RENDER_CHUNK_ORIGIN (-64.0f)

typedef enum render_material_e
{
    RENDER_MATERIAL_PLAIN = 0,
    RENDER_MATERIAL_OFFICE,
    RENDER_MATERIAL_APARTMENT,
    RENDER_MATERIAL_INDUSTRIAL,
    RENDER_MATERIAL_COUNT
}
render_material_t;

typedef struct render_chunk_s
{
    Mesh meshes[RENDER_MATERIAL_COUNT];
    bool has[RENDER_MATERIAL_COUNT];
    Mesh breakables; /* standing lamps and trees, rebuilt when one falls */
    bool has_breakables;
    Vector3 center;
    float radius;
}
render_chunk_t;

typedef struct render_state_s
{
    bool ready;

    /* Shaders and their uniform locations. */
    Shader world;
    int loc_sun_dir;
    int loc_sun_color;
    int loc_ambient_sky;
    int loc_ambient_ground;
    int loc_fog_color;
    int loc_fog_range;
    int loc_view_pos;
    int loc_night;
    int loc_lights;
    int loc_time;
    Shader sky;
    int loc_sky_resolution;
    int loc_sky_forward;
    int loc_sky_right;
    int loc_sky_up;
    int loc_sky_tan;
    int loc_sky_sun;
    int loc_sky_top;
    int loc_sky_horizon;
    int loc_sky_sun_color;
    int loc_sky_night;
    int loc_sky_dusk;
    int loc_sky_time;

    /* Textures and materials. */
    Texture2D facades[RENDER_MATERIAL_COUNT];
    Texture2D glow;  /* soft round falloff                */
    Texture2D smoke; /* puffy round blob                  */
    Material materials[RENDER_MATERIAL_COUNT];
    Material decal_material; /* world shader + glow texture       */

    /* Geometry. */
    render_chunk_t chunks[RENDER_CHUNKS * RENDER_CHUNKS];
    Mesh water;
    Mesh unit_cube; /* 1 m cube, base at y = 0           */
    Mesh unit_cube_glow;
    Mesh unit_cylinder; /* radius 0.5, height 1, base at 0   */
    Mesh unit_quad;     /* flat 1 x 1 on y = 0, centered     */
    Mesh unit_quad_additive;
    Mesh interior_rooms[MAX_INTERIORS]; /* interior.c                 */
    bool interior_has_room[MAX_INTERIORS];
    Mesh interior_doors;                /* every door on the island   */
    bool interior_has_doors;

    /* This frame's lighting. */
    Vector3 sun_dir;
    Vector3 sun_color;
    Vector3 sky_top;
    Vector3 sky_horizon;
    Vector3 ambient_sky;
    Vector3 ambient_ground;
    float night;
    float lights; /* city lights: 0 off .. 1 all on, ahead of night */
    float dusk;   /* sunset / sunrise glow, 0 .. 1                    */
    float fog_near;
    float fog_far;
    int chunks_drawn;
}
render_state_t;

void render_init(game_t *game);
void render_shutdown(game_t *game);

/* Draws the whole frame (3D world, then HUD / screens). */
void render_frame(game_t *game);

/* Unit mesh helpers for models.c: draws `mesh` with the plain material,
 * tinted, under `transform`. */
void render_draw_mesh(const game_t *game, Mesh mesh, Matrix transform, Color color);

/* HUD scale: screen pixels per UI unit, and the UI width in UI units. */
float render_ui_scale(void);
float render_ui_width(void);

/* World point to UI coordinates; false when behind the camera. */
bool render_world_to_ui(const game_t *game, Vector3 point, Vector2 *out_ui);

#endif /* RENDER_H */
