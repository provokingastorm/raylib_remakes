/*
 * render.h
 * ----------------------------------------------------------------------------
 * World renderer.  Everything is drawn procedurally from primitives; there
 * are no image files.
 *
 * Projection (config.h): an oblique view where the x-h plane at any depth
 * maps straight to the screen and depth slides things down and right.
 *
 * Painter's order, back to front
 *   sky and hills (background.c), far fence and crowd, then the track in
 *   three depth bands (one per lane).  After each band come the riders and
 *   particles in that lane, so a crest in a nearer lane correctly hides a
 *   rider behind it.  Then the cut face along the near edge, the near
 *   fence and foreground, and text particles last.
 *
 * Within a band, cells are drawn right to left and faces that point away
 * from the viewer are skipped, which is all the hidden surface work a
 * height field seen from the upper left needs.
 *
 * The game draws into a VIRTUAL_WIDTH x VIRTUAL_HEIGHT canvas, which
 * render_present scales into the window with letterboxing.
 * ----------------------------------------------------------------------------
 */

#ifndef RENDER_H
#define RENDER_H

#include <stdbool.h>

#include "entity.h"

typedef struct render_state_s
{
    bool            ready;
    RenderTexture2D canvas;           /* VIRTUAL_WIDTH x VIRTUAL_HEIGHT       */
    float           camera_x;         /* world x at the left screen edge      */
    float           camera_lift;      /* pushes the world down for big air    */
} render_state_t;

void render_init(game_t *game);
void render_shutdown(game_t *game);

/* Follows the player (call once per fixed step while racing). */
void render_update_camera(game_t *game, float delta_seconds);

/* Puts the camera on the player at once (race start). */
void render_snap_camera(game_t *game);

/* World -> canvas position. */
Vector2 render_project(const game_t *game, float x, float z, float h);

/* Draws the race: background, track, riders, particles. */
void render_world(game_t *game);

/* Draws a bike and rider in screen space.  `pitch` is radians nose up,
 * `scale` 1 = in race size.  Used by the race and by the menus. */
typedef struct rider_pose_s
{
    float pitch;
    float wheelie;         /* extra nose up around the rear wheel            */
    float lean;            /* -1 back .. +1 forward                          */
    float wheel_angle;
    float suspension;      /* 0..1 compressed                                */
    bool  standing;        /* off the seat (air, rough ground)               */
    bool  stalled;         /* hands off the bars, waving smoke away          */
    float alpha;
    float anim_time;
} rider_pose_t;

void render_draw_rider_figure(Vector2 ground_point, const rider_pose_t *pose, int roster_id,
                              float scale, Color tint);

/* Scales the canvas into the window. */
void render_present(const game_t *game);

/* A window position (the mouse) in canvas coordinates, undoing the scale
 * and letterbox of render_present. */
Vector2 render_window_to_canvas(Vector2 window_point);

/* Small helpers shared with the HUD and screens. */
Color render_with_alpha(Color color, float alpha);
Color render_shade(Color color, float factor);
Color render_mix(Color a, Color b, float t);
void  render_fill_triangle(Vector2 a, Vector2 b, Vector2 c, Color color);
void  render_fill_quad(Vector2 a, Vector2 b, Vector2 c, Vector2 d, Color color);

#endif /* RENDER_H */
