/*
 * render.c
 * ----------------------------------------------------------------------------
 * World renderer (see render.h for the projection and the draw order).
 * ----------------------------------------------------------------------------
 */

#include "render.h"

#include <math.h>
#include <stdio.h>

#include "petelib_text.h"

#include "background.h"
#include "bike.h"
#include "game.h"
#include "particles.h"
#include "race.h"
#include "rival.h"
#include "roster.h"
#include "track.h"
#include "tracks.h"

#define PI_F 3.14159265f
#define FACE_BASE (-24.0f) /* h of the bottom of the near bank    */
#define BAND_COUNT 3
#define ARCH_HEIGHT 196.0f
#define ARCH_BANNER 30.0f
#define FAR_FENCE_Z (-8.0f)
#define CROWD_Z (-46.0f)
#define NEAR_BARRIER_Z (TRACK_DEPTH + 34.0f)

static const float band_edges[BAND_COUNT + 1] =
{
    0.0f, 48.0f, 92.0f, TRACK_DEPTH
}
;

static const Color COLOR_TIRE =
{
    30, 30, 34, 255
}
;
static const Color COLOR_TIRE_KNOB =
{
    18, 18, 22, 255
}
;
static const Color COLOR_RIM =
{
    176, 180, 190, 255
}
;
static const Color COLOR_STEEL =
{
    196, 200, 210, 255
}
;
static const Color COLOR_STEEL_DARK =
{
    96, 100, 112, 255
}
;
static const Color COLOR_ENGINE =
{
    52, 54, 62, 255
}
;
static const Color COLOR_SEAT =
{
    26, 26, 30, 255
}
;
static const Color COLOR_BOOT =
{
    40, 40, 46, 255
}
;
static const Color COLOR_GLOVE =
{
    30, 30, 36, 255
}
;
static const Color COLOR_GOGGLE =
{
    24, 24, 34, 255
}
;
static const Color COLOR_STRAW =
{
    226, 194, 104, 255
}
;
static const Color COLOR_TWINE =
{
    120, 80, 40, 255
}
;

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

Color render_with_alpha(const Color color, const float alpha)
{
    Color result = color;
    const float clamped = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
    result.a = (unsigned char)((float)color.a * clamped);
    return result;
}

Color render_shade(const Color color, const float factor)
{
    Color result = color;
    result.r = (unsigned char)fminf(255.0f, fmaxf(0.0f, (float)color.r * factor));
    result.g = (unsigned char)fminf(255.0f, fmaxf(0.0f, (float)color.g * factor));
    result.b = (unsigned char)fminf(255.0f, fmaxf(0.0f, (float)color.b * factor));
    return result;
}

Color render_mix(const Color a, const Color b, const float t)
{
    const float clamped = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    Color result;
    result.r = (unsigned char)((float)a.r + ((float)b.r - (float)a.r) * clamped);
    result.g = (unsigned char)((float)a.g + ((float)b.g - (float)a.g) * clamped);
    result.b = (unsigned char)((float)a.b + ((float)b.b - (float)a.b) * clamped);
    result.a = (unsigned char)((float)a.a + ((float)b.a - (float)a.a) * clamped);
    return result;
}

static Color tint_color(const Color color, const Color tint)
{
    Color result;
    result.r = (unsigned char)((int)color.r * (int)tint.r / 255);
    result.g = (unsigned char)((int)color.g * (int)tint.g / 255);
    result.b = (unsigned char)((int)color.b * (int)tint.b / 255);
    result.a = color.a;
    return result;
}

void render_fill_triangle(const Vector2 a, const Vector2 b, const Vector2 c, const Color color)
{
    const float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (cross < 0.0f)
    {
        DrawTriangle(a, b, c, color);
    }
    else
    {
        DrawTriangle(a, c, b, color);
    }
}

void render_fill_quad(const Vector2 a, const Vector2 b, const Vector2 c, const Vector2 d,
                      const Color color)
{
    render_fill_triangle(a, b, c, color);
    render_fill_triangle(a, c, d, color);
}

static void capsule(const Vector2 a, const Vector2 b, const float thickness, const Color color)
{
    DrawLineEx(a, b, thickness, color);
    DrawCircleV(a, thickness * 0.5f, color);
    DrawCircleV(b, thickness * 0.5f, color);
}

static float cell_height(const track_state_t *const track, const int cell)
{
    const int wrapped = ((cell % track->cell_count) + track->cell_count) % track->cell_count;
    return track->heights[wrapped];
}

static int wrap_cell(const track_state_t *const track, const int cell)
{
    return ((cell % track->cell_count) + track->cell_count) % track->cell_count;
}

/* ========================================================================== */
/* Camera and projection                                                      */
/* ========================================================================== */

Vector2 render_project(const game_t *const game, const float x, const float z, const float h)
{
    Vector2 point;
    point.x = x - game->render.camera_x + z * DEPTH_SHEAR + game->shake_offset.x;
    point.y = TRACK_SCREEN_Y + z - h + game->render.camera_lift + game->shake_offset.y;
    return point;
}

void render_snap_camera(game_t *const game)
{
    const entity_t *const player = race_player_const(game);
    game->render.camera_x = player != NULL ? player->x - (float)VIRTUAL_WIDTH * CAMERA_LEAD : 0.0f;
    game->render.camera_lift = 0.0f;
}

void render_update_camera(game_t *const game, const float delta_seconds)
{
    const entity_t *const player = race_player_const(game);
    if (player == NULL)
    {
        return;
    }
    render_state_t *const render = &game->render;
    const float target = player->x - (float)VIRTUAL_WIDTH * CAMERA_LEAD;
    const float follow = CAMERA_FOLLOW_RATE * delta_seconds;
    render->camera_x += (target - render->camera_x) * (follow < 1.0f ? follow : 1.0f);

    const float top =
        player->crash_timer > 0.0f ? fmaxf(player->body_h, player->wreck_h) : player->h;
    const float helmet_y = TRACK_SCREEN_Y + player->z - top - 70.0f;
    const float lift_target = helmet_y < CAMERA_TOP_MARGIN ? CAMERA_TOP_MARGIN - helmet_y : 0.0f;
    const float lift = CAMERA_LIFT_RATE * delta_seconds;
    render->camera_lift += (lift_target - render->camera_lift) * (lift < 1.0f ? lift : 1.0f);
}

/* ========================================================================== */
/* Rider figure                                                               */
/* ========================================================================== */

/* Local figure space: x forward, y up, (0, 0) between the wheel contacts.
 * A wheelie turns everything about the rear contact, then pitch turns the
 * whole figure about the origin. */
typedef struct figure_xform_s
{
    Vector2 origin;
    float scale;
    float cos_pitch, sin_pitch;
    float cos_wheelie, sin_wheelie;
    Color tint;
    float alpha;
}
figure_xform_t;

static figure_xform_t make_xform(const Vector2 origin, const float pitch, const float wheelie,
                                 const float scale, const Color tint, const float alpha)
{
    figure_xform_t xform;
    xform.origin = origin;
    xform.scale = scale;
    xform.cos_pitch = cosf(pitch);
    xform.sin_pitch = sinf(pitch);
    xform.cos_wheelie = cosf(wheelie);
    xform.sin_wheelie = sinf(wheelie);
    xform.tint = tint;
    xform.alpha = alpha;
    return xform;
}

static Vector2 fx(const figure_xform_t *const xform, const float local_x, const float local_y)
{
    const float pivot_x = -WHEEL_BASE * 0.5f;
    const float px = local_x - pivot_x;
    const float py = local_y;
    const float wx = pivot_x + px * xform->cos_wheelie - py * xform->sin_wheelie;
    const float wy = px * xform->sin_wheelie + py * xform->cos_wheelie;
    const float rx = wx * xform->cos_pitch - wy * xform->sin_pitch;
    const float ry = wx * xform->sin_pitch + wy * xform->cos_pitch;
    return (Vector2)
    {
        xform->origin.x + rx * xform->scale, xform->origin.y - ry * xform->scale
    }
    ;
}

static Color fcolor(const figure_xform_t *const xform, const Color color)
{
    return render_with_alpha(tint_color(color, xform->tint), xform->alpha);
}

static void fline(const figure_xform_t *const xform, const float ax, const float ay, const float bx,
                  const float by, const float thickness, const Color color)
{
    capsule(fx(xform, ax, ay), fx(xform, bx, by), thickness * xform->scale, fcolor(xform, color));
}

static void fcircle(const figure_xform_t *const xform, const float x, const float y,
                    const float radius, const Color color)
{
    DrawCircleV(fx(xform, x, y), radius * xform->scale, fcolor(xform, color));
}

/* Convex polygon as a triangle fan; `points` holds x, y pairs. */
static void fpoly(const figure_xform_t *const xform, const float *const points, const int count,
                  const Color color)
{
    const Color shaded = fcolor(xform, color);
    const Vector2 first = fx(xform, points[0], points[1]);
    for (int index = 1; index + 1 < count; ++index)
    {
        render_fill_triangle(first, fx(xform, points[index * 2], points[index * 2 + 1]),
                             fx(xform, points[index * 2 + 2], points[index * 2 + 3]), shaded);
    }
}

static void draw_wheel(const figure_xform_t *const xform, const float cx, const float cy,
                       const float spin)
{
    const Vector2 center = fx(xform, cx, cy);
    const float radius = WHEEL_RADIUS * xform->scale;
    DrawCircleV(center, radius, fcolor(xform, COLOR_TIRE));
    for (int knob = 0; knob < 10; ++knob)
    {
        const float angle = spin + (float)knob * (2.0f * PI_F / 10.0f);
        DrawCircleV((Vector2)
        {
            center.x + cosf(angle) * radius * 0.93f,
                               center.y + sinf(angle) * radius * 0.93f
                               }
                               ,
                    1.6f * xform->scale, fcolor(xform, COLOR_TIRE_KNOB));
    }
    DrawRing(center, radius * 0.56f, radius * 0.70f, 0.0f, 360.0f, 20, fcolor(xform, COLOR_RIM));
    for (int spoke = 0; spoke < 6; ++spoke)
    {
        const float angle = spin + (float)spoke * (PI_F / 3.0f);
        DrawLineEx(center,
                   (Vector2)
                   {
                       center.x + cosf(angle) * radius * 0.6f,
                              center.y + sinf(angle) * radius * 0.6f
                              }
                              ,
                   1.0f, fcolor(xform, render_with_alpha(COLOR_RIM, 0.8f)));
    }
    DrawCircleV(center, 2.2f * xform->scale, fcolor(xform, COLOR_RIM));
}

static void draw_bike(const figure_xform_t *const xform, const rider_pose_t *const pose,
                      const roster_entry_t *const entry, const float pitch_on_screen)
{
    const float s = pose->suspension * 4.0f;
    const Color body = entry->bike;
    const Color body_light = render_shade(body, 1.25f);

    draw_wheel(xform, -WHEEL_BASE * 0.5f, WHEEL_RADIUS, pose->wheel_angle);
    draw_wheel(xform, WHEEL_BASE * 0.5f, WHEEL_RADIUS, pose->wheel_angle);

    /* Swingarm, shock, exhaust, engine, frame, fork. */
    fline(xform, -18.0f, 10.0f, -3.0f, 17.0f - s, 3.2f, COLOR_STEEL_DARK);
    fline(xform, -9.0f, 13.0f - s * 0.5f, -6.0f, 26.0f - s, 2.6f, entry->pants);
    fline(xform, 3.0f, 15.0f - s, -8.0f, 20.0f - s, 2.6f, COLOR_STEEL);
    fline(xform, -8.0f, 20.0f - s, -20.0f, 24.0f - s, 2.6f, COLOR_STEEL);
    const float muffler[] =
    {
        -28.0f, 22.0f - s, -15.0f, 23.0f - s,
                              -15.0f, 27.5f - s, -28.0f, 26.5f - s
                              }
                              ;
    fpoly(xform, muffler, 4, COLOR_STEEL_DARK);
    const float engine[] =
    {
        -6.0f, 11.0f - s, 7.0f, 11.0f - s, 8.0f, 21.0f - s, -5.0f, 22.0f - s
    }
    ;
    fpoly(xform, engine, 4, COLOR_ENGINE);
    fline(xform, -4.0f, 14.0f - s, 6.0f, 14.0f - s, 1.0f, COLOR_STEEL_DARK);
    fline(xform, -4.0f, 17.0f - s, 6.0f, 17.0f - s, 1.0f, COLOR_STEEL_DARK);
    fline(xform, -3.0f, 17.0f - s, 10.0f, 32.0f - s, 2.6f, COLOR_STEEL_DARK);
    fline(xform, WHEEL_BASE * 0.5f, WHEEL_RADIUS, 13.5f, 31.0f - s, 3.2f, COLOR_STEEL);
    fline(xform, 15.5f, 22.0f - s * 0.5f, 12.5f, 34.0f - s, 4.2f, COLOR_ENGINE);

    /* Plastics. */
    const float side_panel[] =
    {
        -31.0f,    31.0f - s, -14.0f,    29.5f - s, -4.0f,
                                 22.0f - s, -13.0f,    21.0f - s, -23.0f,    26.0f - s
                                 }
                                 ;
    fpoly(xform, side_panel, 5, body);
    const float seat[] =
    {
        -25.0f, 31.0f - s, 2.0f, 31.0f - s, 3.0f, 34.0f - s, -23.0f, 34.5f - s
    }
    ;
    fpoly(xform, seat, 4, COLOR_SEAT);
    const float tank[] =
    {
        0.0f, 30.5f - s, 13.0f, 34.0f - s, 15.0f, 28.0f - s, 6.0f, 21.0f - s
    }
    ;
    fpoly(xform, tank, 4, body);
    fline(xform, 2.0f, 29.0f - s, 11.0f, 32.0f - s, 1.6f, body_light);
    const float fender[] =
    {
        14.0f, 23.0f - s * 0.3f, 31.0f, 25.5f - s * 0.3f,
                             29.0f, 22.5f - s * 0.3f, 16.0f, 20.5f - s * 0.3f
                             }
                             ;
    fpoly(xform, fender, 4, body);

    /* Number plate. */
    const float plate[] =
    {
        12.0f, 34.0f - s, 16.5f, 39.5f - s, 19.0f, 32.0f - s, 15.0f, 27.5f - s
    }
    ;
    fpoly(xform, plate, 4, (Color)
    {
        246, 246, 240, 255
    }
    );
    if (xform->scale >= 0.9f)
    {
        char number[8];
        snprintf(number, sizeof(number), "%d", entry->number);
        const float font_size = 9.0f * xform->scale;
        const Vector2 size = MeasureTextEx(GetFontDefault(), number, font_size, 1.0f);
        DrawTextPro(GetFontDefault(), number, fx(xform, 15.4f, 33.4f - s),
                    (Vector2)
                    {
                        size.x * 0.5f, size.y * 0.5f
                    }
                    , pitch_on_screen, font_size, 1.0f,
                    fcolor(xform, (Color)
                    {
                        20, 20, 24, 255
                    }
                    ));
    }
    fline(xform, 10.0f, 37.0f - s, 16.0f, 39.5f - s, 2.0f, COLOR_ENGINE);
}

static void draw_rider_body(const figure_xform_t *const xform, const rider_pose_t *const pose,
                            const roster_entry_t *const entry)
{
    const float s = pose->suspension * 4.0f;
    const float lean = pose->lean;
    const Vector2 foot =
    {
        -2.0f, 15.0f - s
    }
    ;
    Vector2 hip;
    Vector2 shoulder;
    if (pose->standing)
    {
        hip = (Vector2)
        {
            -8.0f + lean * 5.0f, 40.0f - s
        }
        ;
        shoulder = (Vector2)
        {
            hip.x + 7.0f + lean * 8.0f, hip.y + 15.0f - fabsf(lean) * 2.0f
        }
        ;
    }
    else
    {
        hip = (Vector2)
        {
            -11.0f + lean * 4.0f, 34.5f - s
        }
        ;
        shoulder = (Vector2)
        {
            hip.x + 8.0f + lean * 7.0f, hip.y + 14.0f
        }
        ;
    }
    Vector2 hand =
    {
        13.0f, 38.5f - s
    }
    ;
    if (pose->stalled)
    {
        shoulder = (Vector2)
        {
            hip.x + 1.0f, hip.y + 16.0f
        }
        ;
        hand =
            (Vector2)
            {
                shoulder.x + 6.0f + sinf(pose->anim_time * 9.0f) * 4.0f, shoulder.y + 9.0f
            }
            ;
    }
    const Vector2 head =
    {
        shoulder.x + 4.0f + lean * 2.0f, shoulder.y + 9.0f
    }
    ;
    const Vector2 knee =
    {
        (hip.x + foot.x) * 0.5f + (pose->standing ? 6.0f : 8.0f),
                           (hip.y + foot.y) * 0.5f + (pose->standing ? 1.0f : 3.0f)
                           }
                           ;
    const Vector2 elbow =
    {
        (shoulder.x + hand.x) * 0.5f - 2.0f,
                            (shoulder.y + hand.y) * 0.5f - 4.0f
                            }
                            ;

    /* Leg and boot. */
    fline(xform, hip.x, hip.y, knee.x, knee.y, 7.0f, entry->pants);
    fline(xform, knee.x, knee.y, foot.x, foot.y, 6.0f, entry->pants);
    fline(xform, foot.x - 2.0f, foot.y, foot.x + 5.0f, foot.y - 1.0f, 5.0f, COLOR_BOOT);
    fline(xform, foot.x - 1.0f, foot.y + 4.0f, foot.x + 2.5f, foot.y + 4.0f, 2.0f,
          (Color)
          {
              230, 230, 230, 255
          }
          );

    /* Torso with a stripe, then the arm. */
    fline(xform, hip.x, hip.y, shoulder.x, shoulder.y, 10.0f, entry->jersey);
    fline(xform, hip.x + 1.0f, hip.y + 3.0f, shoulder.x - 1.0f, shoulder.y - 2.0f, 2.4f,
          render_shade(entry->jersey, 0.72f));
    fline(xform, shoulder.x, shoulder.y, elbow.x, elbow.y, 4.5f, entry->jersey);
    fline(xform, elbow.x, elbow.y, hand.x, hand.y, 4.0f, entry->jersey);
    fcircle(xform, hand.x, hand.y, 2.6f, COLOR_GLOVE);

    /* Helmet: shell, chin bar, peak, goggles, stripe. */
    fcircle(xform, head.x, head.y, 7.5f, entry->helmet);
    const float chin[] =
    {
        head.x + 2.0f, head.y - 3.0f, head.x + 9.0f, head.y - 4.5f,
                           head.x + 8.5f, head.y - 8.0f, head.x + 2.0f, head.y - 7.5f
                           }
                           ;
    fpoly(xform, chin, 4, render_shade(entry->helmet, 0.85f));
    const float peak[] =
    {
        head.x + 2.0f,  head.y + 6.5f, head.x + 12.0f, head.y + 4.5f,
                           head.x + 11.0f, head.y + 2.5f, head.x + 3.0f,  head.y + 3.5f
                           }
                           ;
    fpoly(xform, peak, 4, entry->jersey);
    fline(xform, head.x + 3.0f, head.y, head.x + 7.5f, head.y, 3.4f, COLOR_GOGGLE);
    fline(xform, head.x + 5.0f, head.y + 0.6f, head.x + 7.0f, head.y + 0.6f, 1.0f,
          (Color)
          {
              140, 200, 255, 255
          }
          );
    fline(xform, head.x - 6.0f, head.y + 2.0f, head.x + 1.0f, head.y + 7.0f, 2.0f, entry->pants);
}

/* A thrown rider, curled and flailing.  Origin is the hip. */
static void draw_tumbler(const figure_xform_t *const xform, const roster_entry_t *const entry,
                         const float time)
{
    const float flail = sinf(time * 14.0f) * 4.0f;
    const Vector2 hip =
    {
        0.0f, 0.0f
    }
    ;
    const Vector2 shoulder =
    {
        6.0f, 13.0f
    }
    ;
    const Vector2 head =
    {
        9.0f, 22.0f
    }
    ;
    fline(xform, hip.x, hip.y, 9.0f, -5.0f + flail * 0.5f, 7.0f, entry->pants);
    fline(xform, 9.0f, -5.0f + flail * 0.5f, 3.0f, -14.0f, 6.0f, entry->pants);
    fline(xform, hip.x, hip.y, -6.0f, -9.0f - flail * 0.4f, 7.0f, entry->pants);
    fline(xform, hip.x, hip.y, shoulder.x, shoulder.y, 10.0f, entry->jersey);
    fline(xform, shoulder.x, shoulder.y, 15.0f, 16.0f + flail, 4.5f, entry->jersey);
    fline(xform, shoulder.x, shoulder.y, -4.0f, 20.0f - flail, 4.5f, entry->jersey);
    fcircle(xform, head.x, head.y, 7.5f, entry->helmet);
    fline(xform, head.x + 3.0f, head.y, head.x + 7.5f, head.y, 3.4f, COLOR_GOGGLE);
}

void render_draw_rider_figure(const Vector2 ground_point, const rider_pose_t *const pose,
                              const int roster_id, const float scale, const Color tint)
{
    const roster_entry_t *const entry = roster_get(roster_id);
    const figure_xform_t xform =
        make_xform(ground_point, pose->pitch, pose->wheelie, scale, tint, pose->alpha);
    const float screen_degrees = -(pose->pitch + pose->wheelie) * 180.0f / PI_F;
    draw_bike(&xform, pose, entry, screen_degrees);
    draw_rider_body(&xform, pose, entry);
}

/* ========================================================================== */
/* Riders in the world                                                        */
/* ========================================================================== */

static void draw_shadow(const game_t *const game, const float x, const float z, const float h,
                        const float width)
{
    const float ground = track_height_at(&game->track, x);
    const float height = h - ground;
    const float shrink = 1.0f - fminf(0.6f, height / 300.0f);
    const Vector2 at = render_project(game, x, z, ground);
    DrawEllipse((int)at.x, (int)at.y, width * shrink, 5.0f * shrink,
                (Color)
                {
                    0, 0, 0, (unsigned char)(70.0f * shrink)
                }
                );
}

static void draw_rider_entity(const game_t *const game, const entity_t *const rider)
{
    const venue_def_t *const venue = tracks_venue(game->track.venue);
    const roster_entry_t *const entry = roster_get(rider->roster_id);

    if (rider->crash_timer > 0.0f)
    {
        draw_shadow(game, rider->wreck_x, rider->z, rider->wreck_h, 22.0f);
        draw_shadow(game, rider->body_x, rider->z, rider->body_h, 12.0f);
        rider_pose_t pose =
        {
            0
        }
        ;
        pose.wheel_angle = rider->anim_time * 4.0f;
        pose.alpha = 1.0f;
        const figure_xform_t wreck =
            make_xform(render_project(game, rider->wreck_x, rider->z, rider->wreck_h),
                       rider->wreck_angle, 0.0f, 1.0f, venue->ambient_tint, 1.0f);
        draw_bike(&wreck, &pose, entry, -rider->wreck_angle * 180.0f / PI_F);
        const figure_xform_t body =
            make_xform(render_project(game, rider->body_x, rider->z, rider->body_h + 8.0f),
                       rider->body_angle, 0.0f, 1.0f, venue->ambient_tint, 1.0f);
        draw_tumbler(&body, entry, rider->anim_time);
        return;
    }

    draw_shadow(game, rider->x, rider->z, rider->h, 26.0f);

    rider_pose_t pose =
    {
        0
    }
    ;
    const float wheelie = rider->on_ground ? rider->wheelie : 0.0f;
    pose.pitch = rider->pitch - wheelie;
    pose.wheelie = wheelie;
    pose.lean = rider->lean_pose;
    pose.wheel_angle = rider->wheel_angle;
    pose.suspension = rider->suspension;
    pose.anim_time = rider->anim_time;
    pose.stalled = rider->stall_timer > 0.0f;
    pose.standing = !rider->on_ground || rider->bobble_timer > 0.0f ||
                    track_surface_at(&game->track, rider->x, rider->lane) == SURFACE_ROUGH;
    pose.alpha = 1.0f;
    if (rider->ghost_timer > 0.0f)
    {
        pose.alpha = fmodf(rider->anim_time * 10.0f, 1.0f) < 0.5f ? 0.35f : 0.85f;
    }
    if (rider->bobble_timer > 0.0f)
    {
        pose.pitch +=
            sinf(rider->anim_time * 40.0f) * 0.07f * (rider->bobble_timer / BOBBLE_SECONDS);
    }

    const Vector2 ground = render_project(game, rider->x, rider->z, rider->h);
    if (venue->night)
    {
        /* Headlight beam. */
        const float angle = rider->pitch;
        const Vector2 lamp =
        {
            ground.x + cosf(angle) * 20.0f - sinf(angle) * 30.0f,
                               ground.y - sinf(angle) * 20.0f - cosf(angle) * 30.0f
                               }
                               ;
        const Vector2 far_top =
        {
            lamp.x + cosf(angle + 0.06f) * 120.0f,
                                  lamp.y - sinf(angle + 0.06f) * 120.0f
                                  }
                                  ;
        const Vector2 far_bottom =
        {
            lamp.x + cosf(angle - 0.2f) * 120.0f,
                                     lamp.y - sinf(angle - 0.2f) * 120.0f + 10.0f
                                     }
                                     ;
        BeginBlendMode(BLEND_ADDITIVE);
        render_fill_triangle(lamp, far_top, far_bottom,
                             render_with_alpha((Color)
                             {
                                 160, 150, 120, 22
                             }
                             , pose.alpha));
        DrawCircleV(lamp, 3.0f, render_with_alpha((Color)
        {
            255, 250, 220, 200
        }
        , pose.alpha));
        EndBlendMode();
    }
    render_draw_rider_figure(ground, &pose, rider->roster_id, 1.0f, venue->ambient_tint);
}

static int band_of_depth(const float z)
{
    if (z < band_edges[1])
    {
        return 0;
    }
    return z < band_edges[2] ? 1 : 2;
}

static void draw_riders_in_band(const game_t *const game, const int band)
{
    const entity_t *list[RIDER_COUNT];
    int count = 0;
    for (int slot = 0; slot < game->race.rider_count; ++slot)
    {
        const entity_t *const rider = race_rider_const(game, slot);
        if (rider == NULL || band_of_depth(rider->z) != band)
        {
            continue;
        }
        int position = count;
        while (position > 0 && list[position - 1]->z > rider->z)
        {
            list[position] = list[position - 1];
            --position;
        }
        list[position] = rider;
        ++count;
    }
    for (int index = 0; index < count; ++index)
    {
        draw_rider_entity(game, list[index]);
    }
}

/* ========================================================================== */
/* Track                                                                      */
/* ========================================================================== */

static void visible_cells(const game_t *const game, int *const first, int *const last)
{
    const float left = game->render.camera_x - TRACK_DEPTH * DEPTH_SHEAR - CELL_WIDTH * 2.0f;
    const float right = game->render.camera_x + (float)VIRTUAL_WIDTH + CELL_WIDTH * 2.0f;
    *first = (int)floorf(left / CELL_WIDTH);
    *last = (int)ceilf(right / CELL_WIDTH);
}

static Color surface_base(const venue_def_t *const venue, const surface_t surface)
{
    switch (surface)
    {
    case SURFACE_MUD:
        return venue->mud;
    case SURFACE_WATER:
        return venue->water;
    case SURFACE_ROUGH:
        return render_shade(venue->soil_top, 0.86f);
    default:
        return venue->soil_top;
    }
}

static void draw_cell_detail(const game_t *const game, const venue_def_t *const venue,
                             const int cell, const int band, const float xa, const float ha,
                             const float hb, const float z_far, const float z_near)
{
    const track_state_t *const track = &game->track;
    const surface_t surface = track_cell_surface(track, cell, band);
    const float lane_z = track_lane_depth(band);
    const float slope = (hb - ha) / CELL_WIDTH;
    const int wrapped = wrap_cell(track, cell);

    switch (surface)
    {
    case SURFACE_DIRT:
    case SURFACE_BALE:
    {
        /* Two tire ruts along the lane. */
        const Color rut = render_shade(venue->soil_groove, 0.92f);
        for (int side = -1; side <= 1; side += 2)
        {
            const float z = lane_z + (float)side * 7.0f;
            DrawLineEx(render_project(game, xa, z, ha),
                       render_project(game, xa + CELL_WIDTH, z, hb), 1.5f,
                       render_with_alpha(rut, 0.55f));
        }
        /* Pebbles. */
        for (int pebble = 0; pebble < 2; ++pebble)
        {
            const float px = xa + background_hash(wrapped * 7 + pebble, band + 3) * CELL_WIDTH;
            const float pz =
                z_far + background_hash(wrapped * 5 + pebble, band + 9) * (z_near - z_far);
            const float ph = ha + slope * (px - xa);
            DrawCircleV(render_project(game, px, pz, ph), 1.3f,
                        render_shade(venue->soil_top, 0.78f));
        }
        break;
    }
    case SURFACE_MUD:
    {
        const Color gloss = render_mix(venue->mud, WHITE, 0.25f);
        const float px = xa + background_hash(wrapped, band + 21) * CELL_WIDTH;
        const float pz = lane_z + (background_hash(wrapped, band + 23) - 0.5f) * 24.0f;
        const Vector2 at = render_project(game, px, pz, ha + slope * (px - xa));
        DrawEllipse((int)at.x, (int)at.y, 8.0f, 2.5f, render_with_alpha(gloss, 0.7f));
        DrawEllipse((int)(at.x - 6.0f), (int)(at.y + 8.0f), 5.0f, 2.0f,
                    render_shade(venue->mud, 0.8f));
        break;
    }
    case SURFACE_WATER:
    {
        const float ripple = sinf(game->background.time * 3.0f + (float)wrapped) * 4.0f;
        const Color shine = render_mix(venue->water, WHITE, 0.45f);
        DrawLineEx(render_project(game, xa + 4.0f, lane_z - 8.0f + ripple, ha),
                   render_project(game, xa + 20.0f, lane_z - 8.0f + ripple, ha), 2.0f,
                   render_with_alpha(shine, 0.8f));
        DrawLineEx(render_project(game, xa + 12.0f, lane_z + 8.0f - ripple, ha),
                   render_project(game, xa + 28.0f, lane_z + 8.0f - ripple, ha), 1.5f,
                   render_with_alpha(shine, 0.5f));
        break;
    }
    case SURFACE_ROUGH:
    {
        for (int rock = 0; rock < 4; ++rock)
        {
            const float px = xa + background_hash(wrapped * 3 + rock, band + 31) * CELL_WIDTH;
            const float pz =
                z_far + 4.0f +
                background_hash(wrapped * 11 + rock, band + 37) * (z_near - z_far - 8.0f);
            const float ph = ha + slope * (px - xa);
            const float size = 3.0f + background_hash(wrapped + rock, band + 41) * 3.0f;
            const Vector2 at = render_project(game, px, pz, ph);
            DrawEllipse((int)at.x, (int)at.y, size * 1.4f, size, venue->rocks);
            DrawEllipse((int)(at.x - size * 0.3f), (int)(at.y - size * 0.4f), size * 0.7f,
                        size * 0.4f, render_shade(venue->rocks, 1.3f));
        }
        break;
    }
    default:
        break;
    }
}

static void draw_start_line(const game_t *const game, const float xa, const float h,
                            const float z_far, const float z_near)
{
    const float square = 8.0f;
    int row = 0;
    for (float z = z_far; z < z_near - 0.5f; z += 11.0f, ++row)
    {
        const float z1 = fminf(z + 11.0f, z_near);
        for (int column = 0; column < 2; ++column)
        {
            const float x0 = xa + (float)column * square;
            const Color color = (row + column) % 2 == 0 ? (Color)
            {
                245, 245, 240, 255
            }
                                                        : (Color)
                                                        {
                                                            24, 24, 28, 255
                                                        }
                                                        ;
            render_fill_quad(
                render_project(game, x0, z, h), render_project(game, x0 + square, z, h),
                render_project(game, x0 + square, z1, h), render_project(game, x0, z1, h), color);
        }
    }
}

static void draw_track_band(const game_t *const game, const int band)
{
    const track_state_t *const track = &game->track;
    const venue_def_t *const venue = tracks_venue(track->venue);
    const float z_far = band_edges[band];
    const float z_near = band_edges[band + 1];
    const float band_tint = band == 1 ? 0.96f : (band == 2 ? 1.02f : 0.99f);
    int first = 0;
    int last = 0;
    visible_cells(game, &first, &last);

    for (int cell = last; cell >= first; --cell)
    {
        const float xa = (float)cell * CELL_WIDTH;
        const float xb = xa + CELL_WIDTH;
        const float ha = cell_height(track, cell);
        const float hb = cell_height(track, cell + 1);
        const float slope = (hb - ha) / CELL_WIDTH;
        /* Faces steeper than this point away from the viewer. */
        if (DEPTH_SHEAR * slope + 1.0f <= 0.0f)
        {
            continue;
        }
        const surface_t surface = track_cell_surface(track, cell, band);
        float light = 1.0f + slope * 0.28f;
        light = light < 0.62f ? 0.62f : (light > 1.25f ? 1.25f : light);
        const float stripe = (wrap_cell(track, cell) % 2 == 0) ? 1.0f : 0.965f;
        const Color color = render_shade(surface_base(venue, surface), light * stripe * band_tint);
        render_fill_quad(render_project(game, xa, z_far, ha), render_project(game, xb, z_far, hb),
                         render_project(game, xb, z_near, hb), render_project(game, xa, z_near, ha),
                         color);

        /* Groove along the far edge of the middle and near lanes. */
        if (band > 0)
        {
            DrawLineEx(render_project(game, xa, z_far, ha), render_project(game, xb, z_far, hb),
                       2.0f, render_shade(venue->soil_groove, 0.85f * light));
        }
        draw_cell_detail(game, venue, cell, band, xa, ha, hb, z_far, z_near);
        if (wrap_cell(track, cell) == 0)
        {
            draw_start_line(game, xa, ha, z_far, z_near);
        }
    }
}

static void draw_bales_in_band(const game_t *const game, const int band)
{
    const track_state_t *const track = &game->track;
    int first = 0;
    int last = 0;
    visible_cells(game, &first, &last);
    const float lane_z = track_lane_depth(band);
    for (int cell = last; cell >= first; --cell)
    {
        if (track_cell_surface(track, cell, band) != SURFACE_BALE)
        {
            continue;
        }
        const float x0 = (float)cell * CELL_WIDTH + 2.0f;
        const float x1 = x0 + CELL_WIDTH - 4.0f;
        const float z0 = lane_z - 16.0f;
        const float z1 = lane_z + 16.0f;
        const float h0 = cell_height(track, cell);
        const float h1 = h0 + BALE_HEIGHT;
        const Vector2 top_far_left = render_project(game, x0, z0, h1);
        const Vector2 top_far_right = render_project(game, x1, z0, h1);
        const Vector2 top_near_right = render_project(game, x1, z1, h1);
        const Vector2 top_near_left = render_project(game, x0, z1, h1);
        const Vector2 base_near_left = render_project(game, x0, z1, h0);
        const Vector2 base_near_right = render_project(game, x1, z1, h0);
        const Vector2 base_far_left = render_project(game, x0, z0, h0);
        render_fill_quad(top_far_left, top_near_left, base_near_left, base_far_left,
                         render_shade(COLOR_STRAW, 0.72f));
        render_fill_quad(top_near_left, top_near_right, base_near_right, base_near_left,
                         render_shade(COLOR_STRAW, 0.88f));
        render_fill_quad(top_far_left, top_far_right, top_near_right, top_near_left, COLOR_STRAW);
        for (int twine = 1; twine <= 2; ++twine)
        {
            const float tx = x0 + (x1 - x0) * (float)twine / 3.0f;
            DrawLineEx(render_project(game, tx, z0, h1), render_project(game, tx, z1, h1), 1.5f,
                       COLOR_TWINE);
            DrawLineEx(render_project(game, tx, z1, h1), render_project(game, tx, z1, h0), 1.5f,
                       COLOR_TWINE);
        }
    }
}

static void draw_near_face(const game_t *const game)
{
    const track_state_t *const track = &game->track;
    const venue_def_t *const venue = tracks_venue(track->venue);
    int first = 0;
    int last = 0;
    visible_cells(game, &first, &last);
    const Color strata = render_shade(venue->soil_face, 0.82f);
    const Color lip = render_shade(venue->soil_top, 1.08f);
    for (int cell = first; cell <= last; ++cell)
    {
        const float xa = (float)cell * CELL_WIDTH;
        const float xb = xa + CELL_WIDTH;
        const float ha = cell_height(track, cell);
        const float hb = cell_height(track, cell + 1);
        render_fill_quad(render_project(game, xa, TRACK_DEPTH, ha),
                         render_project(game, xb, TRACK_DEPTH, hb),
                         render_project(game, xb, TRACK_DEPTH, FACE_BASE),
                         render_project(game, xa, TRACK_DEPTH, FACE_BASE), venue->soil_face);
        const float low = fminf(ha, hb);
        for (float level = FACE_BASE + 9.0f; level < low - 2.0f; level += 22.0f)
        {
            DrawLineEx(render_project(game, xa, TRACK_DEPTH, level),
                       render_project(game, xb, TRACK_DEPTH, level), 2.0f, strata);
        }
        DrawLineEx(render_project(game, xa, TRACK_DEPTH, ha),
                   render_project(game, xb, TRACK_DEPTH, hb), 3.0f, lip);
    }
}

/* ========================================================================== */
/* Trackside                                                                  */
/* ========================================================================== */

static void draw_crowd(const game_t *const game, const venue_def_t *const venue)
{
    const float spacing = 13.0f;
    const float left = game->render.camera_x + CROWD_Z * DEPTH_SHEAR - 40.0f;
    const int first = (int)floorf(left / spacing);
    const int last = first + (int)((float)VIRTUAL_WIDTH / spacing) + 8;
    const float time = game->background.time;
    const int venue_index = game->track.venue;

    /* The bank they stand on. */
    const Vector2 bank_top = render_project(game, left, CROWD_Z - 18.0f, 0.0f);
    const Vector2 bank_bottom = render_project(game, left, FAR_FENCE_Z, 0.0f);
    DrawRectangleRec(
        (Rectangle)
        {
            0.0f, bank_top.y, (float)VIRTUAL_WIDTH, bank_bottom.y - bank_top.y + 2.0f
        }
        ,
        render_shade(venue->near_hills, 1.1f));

    for (int index = first; index <= last; ++index)
    {
        if (background_hash(index, 401) < 0.35f)
        {
            continue;
        }
        const float row = background_hash(index, 403) < 0.5f ? 0.0f : 9.0f;
        const float x = (float)index * spacing + background_hash(index, 405) * 6.0f;
        const float cheer = background_hash(index, 407) > 0.75f
                                ? fabsf(sinf(time * 6.0f + (float)index)) * 3.0f
                                : 0.0f;
        const Vector2 feet = render_project(game, x, CROWD_Z + row, cheer);
        const float shade = 0.55f + background_hash(index, 409) * 0.45f;
        Color shirt = render_mix(venue->fence_accent, (Color)
        {
            90, 110, 200, 255
        }
        ,
                                 background_hash(index, 411));
        shirt = render_shade(render_mix(shirt, venue->near_hills, 0.35f), shade);
        if (venue->night)
        {
            shirt = render_shade(shirt, 0.45f);
        }
        DrawRectangleRounded((Rectangle)
        {
            feet.x - 4.0f, feet.y - 18.0f, 8.0f, 14.0f
        }
        , 0.5f, 4,
                             shirt);
        DrawCircleV((Vector2)
        {
            feet.x, feet.y - 22.0f
        }
        , 3.6f,
                    render_shade((Color)
                    {
                        210, 170, 140, 255
                    }
                    , venue->night ? 0.5f : shade));
        if (cheer > 0.0f)
        {
            DrawLineEx((Vector2)
            {
                feet.x - 3.0f, feet.y - 16.0f
            }
            ,
                       (Vector2)
                       {
                           feet.x - 6.0f, feet.y - 27.0f - cheer
                       }
                       , 2.0f, shirt);
            DrawLineEx((Vector2)
            {
                feet.x + 3.0f, feet.y - 16.0f
            }
            ,
                       (Vector2)
                       {
                           feet.x + 6.0f, feet.y - 27.0f - cheer
                       }
                       , 2.0f, shirt);
        }
        if (venue_index == 1 && background_hash(index, 413) > 0.7f)
        {
            /* Umbrellas in the rain. */
            const Color canopy =
                render_mix((Color)
                {
                    200, 60, 60, 255
                }
                , (Color)
                {
                    60, 90, 200, 255
                }
                ,
                           background_hash(index, 415));
            DrawCircleSector((Vector2)
            {
                feet.x, feet.y - 26.0f
            }
            , 11.0f, 180.0f, 360.0f, 10,
                             canopy);
            DrawLineEx((Vector2)
            {
                feet.x, feet.y - 26.0f
            }
            , (Vector2)
            {
                feet.x, feet.y - 14.0f
            }
            ,
                       1.0f, (Color)
                       {
                           40, 40, 40, 255
                       }
                       );
        }
        if (venue->night && background_hash(index, 417) > 0.8f)
        {
            /* Glow sticks. */
            BeginBlendMode(BLEND_ADDITIVE);
            const Color glow = background_hash(index, 419) > 0.5f ? (Color)
            {
                90, 255, 200, 200
            }
                                                                  : (Color)
                                                                  {
                                                                      255, 90, 220, 200
                                                                  }
                                                                  ;
            const float wave = sinf(time * 5.0f + (float)index) * 5.0f;
            DrawLineEx((Vector2)
            {
                feet.x + 3.0f, feet.y - 17.0f
            }
            ,
                       (Vector2)
                       {
                           feet.x + 5.0f + wave, feet.y - 30.0f
                       }
                       , 2.5f, glow);
            EndBlendMode();
        }
    }
}

static void draw_far_fence(const game_t *const game, const venue_def_t *const venue)
{
    const float spacing = 48.0f;
    const float left = game->render.camera_x + FAR_FENCE_Z * DEPTH_SHEAR - spacing;
    const int first = (int)floorf(left / spacing);
    const int last = first + (int)((float)VIRTUAL_WIDTH / spacing) + 3;
    const Color post = render_shade(venue->fence, 0.8f);
    for (int index = first; index <= last; ++index)
    {
        const float x = (float)index * spacing;
        /* Boards hang between every other pair of posts. */
        if (index % 2 == 0)
        {
            const Color board = index % 4 == 0
                                    ? venue->fence_accent
                                    : render_mix(venue->fence_accent, venue->fence, 0.6f);
            render_fill_quad(render_project(game, x + 2.0f, FAR_FENCE_Z, 30.0f),
                             render_project(game, x + spacing - 2.0f, FAR_FENCE_Z, 30.0f),
                             render_project(game, x + spacing - 2.0f, FAR_FENCE_Z, 8.0f),
                             render_project(game, x + 2.0f, FAR_FENCE_Z, 8.0f), board);
            /* A simple chevron on the board. */
            const Color mark = render_shade(board, 0.7f);
            const float mid = x + spacing * 0.5f;
            DrawLineEx(render_project(game, mid - 12.0f, FAR_FENCE_Z, 26.0f),
                       render_project(game, mid, FAR_FENCE_Z, 19.0f), 3.0f, mark);
            DrawLineEx(render_project(game, mid, FAR_FENCE_Z, 19.0f),
                       render_project(game, mid - 12.0f, FAR_FENCE_Z, 12.0f), 3.0f, mark);
            DrawLineEx(render_project(game, mid + 2.0f, FAR_FENCE_Z, 26.0f),
                       render_project(game, mid + 14.0f, FAR_FENCE_Z, 19.0f), 3.0f, mark);
            DrawLineEx(render_project(game, mid + 14.0f, FAR_FENCE_Z, 19.0f),
                       render_project(game, mid + 2.0f, FAR_FENCE_Z, 12.0f), 3.0f, mark);
        }
        DrawLineEx(render_project(game, x, FAR_FENCE_Z, 0.0f),
                   render_project(game, x, FAR_FENCE_Z, 34.0f), 3.0f, post);
    }
    DrawLineEx(render_project(game, (float)first * spacing, FAR_FENCE_Z, 33.0f),
               render_project(game, (float)last * spacing, FAR_FENCE_Z, 33.0f), 2.0f, post);

    /* Flags on tall poles. */
    const float flag_spacing = CELL_WIDTH * 9.0f;
    const int flag_first = (int)floorf(left / flag_spacing);
    const int flag_last = flag_first + (int)((float)VIRTUAL_WIDTH / flag_spacing) + 3;
    for (int index = flag_first; index <= flag_last; ++index)
    {
        const float x = (float)index * flag_spacing;
        const Vector2 base = render_project(game, x, FAR_FENCE_Z - 4.0f, 0.0f);
        const Vector2 top = render_project(game, x, FAR_FENCE_Z - 4.0f, 78.0f);
        DrawLineEx(base, top, 2.0f, post);
        const float wave = sinf(game->background.time * 5.0f + (float)index) * 4.0f;
        const Color cloth = index % 2 == 0 ? venue->fence_accent : (Color)
        {
            235, 235, 230, 255
        }
        ;
        render_fill_triangle(top, (Vector2)
        {
            top.x + 26.0f, top.y + 6.0f + wave
        }
        ,
                             (Vector2)
                             {
                                 top.x, top.y + 14.0f
                             }
                             , cloth);
    }
}

static void draw_near_side(const game_t *const game, const venue_def_t *const venue)
{
    const Vector2 face_bottom = render_project(game, game->render.camera_x, TRACK_DEPTH, FACE_BASE);
    const float top = face_bottom.y;
    if (top < (float)VIRTUAL_HEIGHT)
    {
        DrawRectangleGradientV(0, (int)top, VIRTUAL_WIDTH, VIRTUAL_HEIGHT - (int)top + 1,
                               render_shade(venue->foreground, 1.3f), venue->foreground);
    }

    const float spacing = 64.0f;
    const float left = game->render.camera_x + NEAR_BARRIER_Z * DEPTH_SHEAR - spacing * 2.0f;
    const int first = (int)floorf(left / spacing) - 1;
    const int last = first + (int)((float)VIRTUAL_WIDTH / spacing) + 4;
    const int venue_index = game->track.venue;
    for (int index = first; index <= last; ++index)
    {
        const float x = (float)index * spacing;
        if (venue_index == 0)
        {
            /* Timber posts and a sagging rope. */
            const Vector2 base = render_project(game, x, NEAR_BARRIER_Z, FACE_BASE - 4.0f);
            const Vector2 head = render_project(game, x, NEAR_BARRIER_Z, FACE_BASE + 34.0f);
            DrawLineEx(base, head, 6.0f, venue->fence);
            DrawRectangleRec((Rectangle)
            {
                head.x - 4.0f, head.y - 2.0f, 8.0f, 4.0f
            }
            ,
                             render_shade(venue->fence, 1.2f));
            const Vector2 next =
                render_project(game, x + spacing, NEAR_BARRIER_Z, FACE_BASE + 30.0f);
            const Vector2 middle =
            {
                (head.x + next.x) * 0.5f, (head.y + next.y) * 0.5f + 8.0f
            }
            ;
            DrawLineEx((Vector2)
            {
                head.x, head.y + 4.0f
            }
            , middle, 2.0f, venue->fence_accent);
            DrawLineEx(middle, next, 2.0f, venue->fence_accent);
        }
        else if (venue_index == 1)
        {
            /* Stacked logs. */
            const Vector2 a = render_project(game, x, NEAR_BARRIER_Z, FACE_BASE + 4.0f);
            const Vector2 b = render_project(game, x + spacing, NEAR_BARRIER_Z, FACE_BASE + 4.0f);
            for (int log = 0; log < 2; ++log)
            {
                const float rise = (float)log * 12.0f;
                DrawLineEx((Vector2)
                {
                    a.x, a.y - rise
                }
                , (Vector2)
                {
                    b.x - 3.0f, b.y - rise
                }
                , 11.0f,
                           render_shade(venue->fence, 1.0f - (float)log * 0.12f));
                DrawCircleV((Vector2)
                {
                    b.x - 3.0f, b.y - rise
                }
                , 5.5f,
                            render_shade(venue->fence_accent, 0.9f));
            }
        }
        else
        {
            /* Tire stacks with a neon strip. */
            const Vector2 base = render_project(game, x, NEAR_BARRIER_Z, FACE_BASE);
            for (int tire = 0; tire < 3; ++tire)
            {
                DrawEllipse((int)base.x, (int)(base.y - 6.0f - (float)tire * 9.0f), 15.0f, 6.0f,
                            (Color)
                            {
                                20, 20, 26, 255
                            }
                            );
                DrawEllipseLines((int)base.x, (int)(base.y - 6.0f - (float)tire * 9.0f), 15.0f,
                                 6.0f, (Color)
                                 {
                                     60, 60, 74, 255
                                 }
                                 );
            }
        }
    }
    if (venue_index == 2)
    {
        BeginBlendMode(BLEND_ADDITIVE);
        const Vector2 a =
            render_project(game, (float)first * spacing, NEAR_BARRIER_Z, FACE_BASE + 30.0f);
        const Vector2 b =
            render_project(game, (float)last * spacing, NEAR_BARRIER_Z, FACE_BASE + 30.0f);
        DrawLineEx(a, b, 6.0f, render_with_alpha(venue->fence_accent, 0.25f));
        DrawLineEx(a, b, 2.0f, venue->fence_accent);
        EndBlendMode();
    }
}

/* A checkered rectangle in the x-h plane at depth z (faces the viewer, so
 * it projects without distortion). */
static void draw_checker_board(const game_t *const game, const float x0, const float x1,
                               const float z, const float h0, const float h1, const int columns,
                               const int rows)
{
    for (int column = 0; column < columns; ++column)
    {
        for (int row = 0; row < rows; ++row)
        {
            const float ax = x0 + (x1 - x0) * (float)column / (float)columns;
            const float bx = x0 + (x1 - x0) * (float)(column + 1) / (float)columns;
            const float ah = h0 + (h1 - h0) * (float)row / (float)rows;
            const float bh = h0 + (h1 - h0) * (float)(row + 1) / (float)rows;
            const Color color = (column + row) % 2 == 0 ? (Color)
            {
                245, 245, 240, 255
            }
                                                        : (Color)
                                                        {
                                                            24, 24, 28, 255
                                                        }
                                                        ;
            render_fill_quad(render_project(game, ax, z, bh), render_project(game, bx, z, bh),
                             render_project(game, bx, z, ah), render_project(game, ax, z, ah),
                             color);
        }
    }
}

/* Start / finish: a checkered board on two posts across the far fence, and
 * a flag on the near side.  The line itself is painted on the track. */
static void draw_arch(const game_t *const game, const bool front_part)
{
    const track_state_t *const track = &game->track;
    const float left = game->render.camera_x - 300.0f;
    const float right = game->render.camera_x + (float)VIRTUAL_WIDTH + 300.0f;
    const int first_lap = (int)floorf(left / track->length);
    const int last_lap = (int)floorf(right / track->length);
    const Color post = (Color)
    {
        70, 72, 84, 255
    }
    ;
    for (int lap = first_lap; lap <= last_lap; ++lap)
    {
        const float x = (float)lap * track->length;
        if (!front_part)
        {
            const float board_z = FAR_FENCE_Z - 10.0f;
            const float half = 76.0f;
            for (int side = -1; side <= 1; side += 2)
            {
                DrawLineEx(render_project(game, x + (float)side * (half - 6.0f), board_z, 0.0f),
                           render_project(game, x + (float)side * (half - 6.0f), board_z,
                                          ARCH_HEIGHT - ARCH_BANNER),
                           6.0f, post);
            }
            draw_checker_board(game, x - half, x + half, board_z, ARCH_HEIGHT - ARCH_BANNER * 2.0f,
                               ARCH_HEIGHT - ARCH_BANNER * 0.5f, 12, 3);
            continue;
        }
        const float near_z = TRACK_DEPTH + 16.0f;
        const Vector2 base = render_project(game, x, near_z, FACE_BASE);
        const Vector2 top = render_project(game, x, near_z, 70.0f);
        DrawLineEx(base, top, 5.0f, post);
        const float wave = sinf(game->background.time * 6.0f) * 3.0f;
        for (int column = 0; column < 4; ++column)
        {
            for (int row = 0; row < 3; ++row)
            {
                const float fx0 = top.x + 3.0f + (float)column * 8.0f;
                const float fy0 = top.y + (float)row * 7.0f + wave * (float)column * 0.3f;
                const Color color = (column + row) % 2 == 0 ? (Color)
                {
                    245, 245, 240, 255
                }
                                                            : (Color)
                                                            {
                                                                24, 24, 28, 255
                                                            }
                                                            ;
                DrawRectangleRec((Rectangle)
                {
                    fx0, fy0, 8.0f, 7.0f
                }
                , color);
            }
        }
    }
}

/* Floodlight pools on the salt at night. */
static void draw_light_pools(const game_t *const game)
{
    const float spacing = 700.0f;
    const float left = game->render.camera_x - spacing;
    const int first = (int)floorf(left / spacing);
    const int last = first + (int)((float)VIRTUAL_WIDTH / spacing) + 3;
    BeginBlendMode(BLEND_ADDITIVE);
    for (int index = first; index <= last; ++index)
    {
        const float x = (float)index * spacing + 300.0f;
        const Vector2 at =
            render_project(game, x, TRACK_DEPTH * 0.5f, track_height_at(&game->track, x));
        DrawEllipse((int)at.x, (int)at.y, 260.0f, 80.0f, (Color)
        {
            40, 52, 96, 34
        }
        );
        DrawEllipse((int)at.x, (int)at.y, 150.0f, 48.0f, (Color)
        {
            50, 64, 110, 30
        }
        );
    }
    EndBlendMode();
}

static void draw_markers(const game_t *const game)
{
    const race_state_t *const race = &game->race;
    const entity_t *const player = race_player_const(game);
    if (player == NULL || player->crash_timer > 0.0f)
    {
        return;
    }
    const Vector2 head = render_project(game, player->x, player->z, player->h + 78.0f);
    if (race->phase == RACE_PHASE_INTRO || race->phase == RACE_PHASE_COUNTDOWN)
    {
        const float bob = sinf(game->time * 6.0f) * 3.0f;
        const Color color = roster_get(player->roster_id)->jersey;
        render_fill_triangle((Vector2)
        {
            head.x - 8.0f, head.y + bob
        }
        ,
                             (Vector2)
                             {
                                 head.x + 8.0f, head.y + bob
                             }
                             ,
                             (Vector2)
                             {
                                 head.x, head.y + 10.0f + bob
                             }
                             , color);
        pl_draw_text_centered("YOU", (int)head.x, (int)(head.y - 20.0f + bob), 18, color, 2, BLACK);
    }
    if (player->blocked_timer > 0.0f)
    {
        pl_draw_text_centered("BLOCKED", (int)head.x, (int)head.y - 6, 16,
                              (Color)
                              {
                                  255, 110, 90, 255
                              }
                              , 2, BLACK);
    }
}

static void draw_debug(const game_t *const game)
{
    for (int slot = 0; slot < game->race.rider_count; ++slot)
    {
        const entity_t *const rider = race_rider_const(game, slot);
        if (rider == NULL)
        {
            continue;
        }
        const Vector2 head = render_project(game, rider->x, rider->z, rider->h + 92.0f);
        char text[64];
        snprintf(text, sizeof(text), "%s %s p%.2f h%.2f", roster_get(rider->roster_id)->tag,
                 rival_debug_state(game, rider), rider->engine_power, rider->heat);
        pl_draw_text_centered(text, (int)head.x, (int)head.y, 12, WHITE, 1, BLACK);
        if (!rider->on_ground && rider->crash_timer <= 0.0f)
        {
            const Vector2 mark = render_project(game, rider->landing_x, rider->z,
                                                track_height_at(&game->track, rider->landing_x));
            DrawLineEx((Vector2)
            {
                mark.x - 6.0f, mark.y - 6.0f
            }
            ,
                       (Vector2)
                       {
                           mark.x + 6.0f, mark.y + 6.0f
                       }
                       , 2.0f, YELLOW);
            DrawLineEx((Vector2)
            {
                mark.x - 6.0f, mark.y + 6.0f
            }
            ,
                       (Vector2)
                       {
                           mark.x + 6.0f, mark.y - 6.0f
                       }
                       , 2.0f, YELLOW);
        }
    }
    for (int lip = 0; lip < game->track.lip_count; ++lip)
    {
        const float lap_start =
            floorf(game->render.camera_x / game->track.length) * game->track.length;
        for (int repeat = 0; repeat < 2; ++repeat)
        {
            const float x =
                lap_start + (float)repeat * game->track.length + game->track.lips[lip].x;
            const Vector2 at = render_project(game, x, 0.0f, game->track.lips[lip].height);
            if (at.x > -20.0f && at.x < (float)VIRTUAL_WIDTH + 20.0f)
            {
                DrawCircleV(at, 4.0f, (Color)
                {
                    255, 60, 60, 255
                }
                );
            }
        }
    }
}

/* ========================================================================== */
/* Public                                                                     */
/* ========================================================================== */

void render_world(game_t *const game)
{
    const venue_def_t *const venue = tracks_venue(game->track.venue);
    background_draw_sky(game, game->render.camera_x, game->render.camera_lift);
    draw_crowd(game, venue);
    draw_far_fence(game, venue);
    draw_arch(game, false);

    for (int band = 0; band < BAND_COUNT; ++band)
    {
        draw_track_band(game, band);
        draw_bales_in_band(game, band);
        if (band == BAND_COUNT - 1)
        {
            draw_near_face(game);
        }
        draw_riders_in_band(game, band);
        particles_draw_band(game, band);
    }
    draw_near_side(game, venue);
    if (venue->night)
    {
        draw_light_pools(game);
    }
    draw_arch(game, true);
    particles_draw_band(game, 3);
    draw_markers(game);
    background_draw_weather(game);
    if (game->debug_draw)
    {
        draw_debug(game);
    }
}

void render_init(game_t *const game)
{
    render_state_t *const render = &game->render;
    render->ready = false;
    if (game->headless)
    {
        return;
    }
    render->canvas = LoadRenderTexture(VIRTUAL_WIDTH, VIRTUAL_HEIGHT);
    SetTextureFilter(render->canvas.texture, TEXTURE_FILTER_BILINEAR);
    render->ready = true;
}

void render_shutdown(game_t *const game)
{
    if (game->render.ready)
    {
        UnloadRenderTexture(game->render.canvas);
        game->render.ready = false;
    }
}

/* Where the canvas lands in the window (letterboxed, aspect kept). */
static Rectangle present_rect(void)
{
    const float window_width = (float)GetScreenWidth();
    const float window_height = (float)GetScreenHeight();
    const float scale =
        fminf(window_width / (float)VIRTUAL_WIDTH, window_height / (float)VIRTUAL_HEIGHT);
    const float width = (float)VIRTUAL_WIDTH * scale;
    const float height = (float)VIRTUAL_HEIGHT * scale;
    return (Rectangle)
    {
        floorf((window_width - width) * 0.5f),
                        floorf((window_height - height) * 0.5f), width, height
                        }
                        ;
}

void render_present(const game_t *const game)
{
    const Rectangle source =
    {
        0.0f, 0.0f, (float)VIRTUAL_WIDTH, -(float)VIRTUAL_HEIGHT
    }
    ;
    DrawTexturePro(game->render.canvas.texture, source, present_rect(), (Vector2)
    {
        0.0f, 0.0f
    }
    ,
                   0.0f, WHITE);
}

Vector2 render_window_to_canvas(const Vector2 window_point)
{
    const Rectangle dest = present_rect();
    if (dest.width <= 0.0f || dest.height <= 0.0f)
    {
        return window_point;
    }
    return (Vector2)
    {
        (window_point.x - dest.x) * (float)VIRTUAL_WIDTH / dest.width,
                      (window_point.y - dest.y) * (float)VIRTUAL_HEIGHT / dest.height
                      }
                      ;
}
