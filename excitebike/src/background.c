/*
 * background.c
 * ----------------------------------------------------------------------------
 * Procedural skies, hills and weather (see background.h).
 *
 * Every layer is a function of (world column, salt) through a hash, so the
 * scenery is endless, needs no storage and is the same every time a track
 * is visited.
 * ----------------------------------------------------------------------------
 */

#include "background.h"

#include <math.h>

#include "petelib_random.h"

#include "game.h"
#include "render.h"
#include "tracks.h"

#define COLUMN_WIDTH 8.0f
#define HORIZON_OFFSET 0.0f /* hills sit on the track's far edge     */
#define PI_F 3.14159265f

/* ========================================================================== */
/* Noise                                                                      */
/* ========================================================================== */

float background_hash(const int value, const int salt)
{
    unsigned int bits = (unsigned int)value * 374761393u + (unsigned int)salt * 668265263u;
    bits = (bits ^ (bits >> 13)) * 1274126177u;
    bits ^= bits >> 16;
    return (float)(bits & 0xffffu) / 65536.0f;
}

static float smooth_noise(const float t, const int salt)
{
    const float cell = floorf(t);
    const float fraction = t - cell;
    const float eased = fraction * fraction * (3.0f - 2.0f * fraction);
    const float a = background_hash((int)cell, salt);
    const float b = background_hash((int)cell + 1, salt);
    return a + (b - a) * eased;
}

/* ========================================================================== */
/* State                                                                      */
/* ========================================================================== */

void background_prepare(game_t *const game, const int venue)
{
    background_state_t *const state = &game->background;
    state->venue = venue;
    for (int index = 0; index < BACKGROUND_WEATHER_COUNT; ++index)
    {
        weather_mote_t *const mote = &state->weather[index];
        mote->x = pl_random_float_range(0.0f, (float)VIRTUAL_WIDTH);
        mote->y = pl_random_float_range(0.0f, (float)VIRTUAL_HEIGHT);
        mote->speed = pl_random_float_range(0.6f, 1.4f);
        mote->size = pl_random_float_range(0.6f, 1.6f);
        mote->phase = pl_random_float_range(0.0f, 6.28f);
    }
}

void background_update(game_t *const game, const float delta_seconds)
{
    background_state_t *const state = &game->background;
    state->time += delta_seconds;
    for (int index = 0; index < BACKGROUND_WEATHER_COUNT; ++index)
    {
        weather_mote_t *const mote = &state->weather[index];
        if (state->venue == 1)
        {
            /* Rain falls fast and slants left. */
            mote->y += 700.0f * mote->speed * delta_seconds;
            mote->x -= 160.0f * mote->speed * delta_seconds;
        }
        else if (state->venue == 0)
        {
            /* Dust motes drift on the evening wind. */
            mote->x -= 30.0f * mote->speed * delta_seconds;
            mote->y += sinf(state->time * 0.8f + mote->phase) * 6.0f * delta_seconds;
        }
        if (mote->y > (float)VIRTUAL_HEIGHT)
        {
            mote->y -= (float)VIRTUAL_HEIGHT;
        }
        if (mote->x < 0.0f)
        {
            mote->x += (float)VIRTUAL_WIDTH;
        }
    }
}

/* ========================================================================== */
/* Layers                                                                     */
/* ========================================================================== */

/* Rolling ridge: noise heights in columns, filled down to `bottom`. */
static void draw_ridge(const float scroll, const float base_y, const float amplitude,
                       const float frequency, const Color color, const int salt, const float bottom)
{
    const float offset = fmodf(scroll, COLUMN_WIDTH);
    const float first_world = scroll - offset;
    for (float sx = -offset; sx < (float)VIRTUAL_WIDTH + COLUMN_WIDTH; sx += COLUMN_WIDTH)
    {
        const float world = first_world + (sx + offset);
        const float h0 = smooth_noise(world * frequency, salt) * amplitude +
                         smooth_noise(world * frequency * 3.1f, salt + 7) * amplitude * 0.25f;
        const float h1 =
            smooth_noise((world + COLUMN_WIDTH) * frequency, salt) * amplitude +
            smooth_noise((world + COLUMN_WIDTH) * frequency * 3.1f, salt + 7) * amplitude * 0.25f;
        render_fill_quad((Vector2)
        {
            sx, base_y - h0
        }
        , (Vector2)
        {
            sx + COLUMN_WIDTH, base_y - h1
        }
        ,
                         (Vector2)
                         {
                             sx + COLUMN_WIDTH, bottom
                         }
                         , (Vector2)
                         {
                             sx, bottom
                         }
                         , color);
    }
}

/* Flat topped mesas with steep sides and banded rock. */
static void draw_mesas(const float scroll, const float base_y, const float scale, const Color color,
                       const int salt)
{
    const float segment = 260.0f * scale;
    const int first = (int)floorf(scroll / segment) - 1;
    const int last = first + (int)((float)VIRTUAL_WIDTH / segment) + 3;
    const Color cap = render_shade(color, 1.18f);
    const Color band = render_shade(color, 0.86f);
    for (int index = first; index <= last; ++index)
    {
        if (background_hash(index, salt) < 0.3f)
        {
            continue;
        }
        const float left =
            (float)index * segment - scroll + background_hash(index, salt + 1) * segment * 0.3f;
        const float width = segment * (0.45f + background_hash(index, salt + 2) * 0.6f);
        const float height = (50.0f + background_hash(index, salt + 3) * 90.0f) * scale;
        const float slant = 18.0f * scale;
        const Vector2 top_left =
        {
            left + slant, base_y - height
        }
        ;
        const Vector2 top_right =
        {
            left + width - slant, base_y - height
        }
        ;
        render_fill_quad(top_left, top_right, (Vector2)
        {
            left + width, base_y
        }
        ,
                         (Vector2)
                         {
                             left, base_y
                         }
                         , color);
        DrawRectangleRec(
            (Rectangle)
            {
                top_left.x, top_left.y, top_right.x - top_left.x, 4.0f * scale
            }
            , cap);
        for (int stripe = 1; stripe < 4; ++stripe)
        {
            const float y = top_left.y + height * (float)stripe * 0.22f;
            const float inset = slant * (1.0f - (float)stripe * 0.22f);
            DrawRectangleRec((Rectangle)
            {
                left + inset, y, width - inset * 2.0f, 2.0f * scale
            }
            ,
                             band);
        }
    }
}

/* A ridge of pines: rolling ground with tree triangles on it. */
static void draw_pines(const float scroll, const float base_y, const float tree_height,
                       const float spacing, const Color color, const int salt, const float bottom)
{
    draw_ridge(scroll, base_y, tree_height * 0.6f, 0.004f, color, salt, bottom);
    const int first = (int)floorf(scroll / spacing) - 2;
    const int last = first + (int)((float)VIRTUAL_WIDTH / spacing) + 4;
    for (int index = first; index <= last; ++index)
    {
        if (background_hash(index, salt + 11) < 0.15f)
        {
            continue;
        }
        const float world = (float)index * spacing;
        const float x = world - scroll + background_hash(index, salt + 12) * spacing * 0.5f;
        const float ground =
            base_y - (smooth_noise(world * 0.004f, salt) * tree_height * 0.6f +
                      smooth_noise(world * 0.004f * 3.1f, salt + 7) * tree_height * 0.15f);
        const float height = tree_height * (0.6f + background_hash(index, salt + 13) * 0.7f);
        const float half = height * 0.22f;
        render_fill_triangle((Vector2)
        {
            x, ground - height
        }
        , (Vector2)
        {
            x - half, ground + 2.0f
        }
        ,
                             (Vector2)
                             {
                                 x + half, ground + 2.0f
                             }
                             , color);
        render_fill_triangle((Vector2)
        {
            x, ground - height * 0.75f
        }
        ,
                             (Vector2)
                             {
                                 x - half * 1.25f, ground - height * 0.2f
                             }
                             ,
                             (Vector2)
                             {
                                 x + half * 1.25f, ground - height * 0.2f
                             }
                             , color);
    }
}

/* Jagged mountains: straight lines between hashed peaks. */
static void draw_mountains(const float scroll, const float base_y, const float amplitude,
                           const Color color, const int salt, const float bottom)
{
    const float spacing = 110.0f;
    const int first = (int)floorf(scroll / spacing) - 1;
    const int last = first + (int)((float)VIRTUAL_WIDTH / spacing) + 3;
    for (int index = first; index < last; ++index)
    {
        const float x0 = (float)index * spacing - scroll;
        const float x1 = x0 + spacing;
        const float h0 = (0.25f + background_hash(index, salt) * 0.75f) * amplitude;
        const float h1 = (0.25f + background_hash(index + 1, salt) * 0.75f) * amplitude;
        render_fill_quad((Vector2)
        {
            x0, base_y - h0
        }
        , (Vector2)
        {
            x1, base_y - h1
        }
        ,
                         (Vector2)
                         {
                             x1, bottom
                         }
                         , (Vector2)
                         {
                             x0, bottom
                         }
                         , color);
    }
}

static void draw_cacti(const float scroll, const float base_y, const Color color, const int salt)
{
    const float spacing = 150.0f;
    const int first = (int)floorf(scroll / spacing) - 1;
    const int last = first + (int)((float)VIRTUAL_WIDTH / spacing) + 3;
    for (int index = first; index <= last; ++index)
    {
        if (background_hash(index, salt) < 0.55f)
        {
            continue;
        }
        const float x = (float)index * spacing - scroll + background_hash(index, salt + 1) * 80.0f;
        const float height = 34.0f + background_hash(index, salt + 2) * 30.0f;
        const float y = base_y + 4.0f;
        DrawRectangleRounded((Rectangle)
        {
            x - 4.0f, y - height, 8.0f, height
        }
        , 0.9f, 4, color);
        const float arm = height * 0.45f;
        DrawRectangleRounded((Rectangle)
        {
            x - 13.0f, y - height * 0.55f - arm * 0.6f, 6.0f, arm
        }
        ,
                             0.9f, 4, color);
        DrawRectangleRec((Rectangle)
        {
            x - 13.0f, y - height * 0.55f, 10.0f, 5.0f
        }
        , color);
        if (background_hash(index, salt + 3) > 0.4f)
        {
            DrawRectangleRounded(
                (Rectangle)
                {
                    x + 7.0f, y - height * 0.7f - arm * 0.5f, 6.0f, arm * 0.8f
                }
                , 0.9f, 4,
                color);
            DrawRectangleRec((Rectangle)
            {
                x + 3.0f, y - height * 0.7f + arm * 0.2f, 10.0f, 5.0f
            }
            ,
                             color);
        }
    }
}

static void draw_clouds(const float scroll, const float time, const Color color, const float y,
                        const int salt)
{
    const float spacing = 320.0f;
    const float drift = scroll + time * 12.0f;
    const int first = (int)floorf(drift / spacing) - 1;
    const int last = first + (int)((float)VIRTUAL_WIDTH / spacing) + 3;
    for (int index = first; index <= last; ++index)
    {
        if (background_hash(index, salt) < 0.35f)
        {
            continue;
        }
        const float x = (float)index * spacing - drift;
        const float cy = y + background_hash(index, salt + 1) * 60.0f;
        const float width = 90.0f + background_hash(index, salt + 2) * 120.0f;
        DrawEllipse((int)x, (int)cy, width, 16.0f, color);
        DrawEllipse((int)(x - width * 0.35f), (int)(cy + 4.0f), width * 0.5f, 12.0f, color);
        DrawEllipse((int)(x + width * 0.3f), (int)(cy - 6.0f), width * 0.55f, 14.0f, color);
    }
}

static void draw_floodlights(const float scroll, const float base_y, const float time,
                             const Color pole)
{
    const float spacing = 760.0f;
    const int first = (int)floorf(scroll / spacing) - 1;
    const int last = first + (int)((float)VIRTUAL_WIDTH / spacing) + 3;
    for (int index = first; index <= last; ++index)
    {
        const float x = (float)index * spacing - scroll + 200.0f;
        const float top = base_y - 230.0f;
        DrawRectangleRec((Rectangle)
        {
            x - 3.0f, top, 6.0f, base_y - top
        }
        , pole);
        DrawLineEx((Vector2)
        {
            x - 20.0f, base_y
        }
        , (Vector2)
        {
            x, top + 40.0f
        }
        , 2.0f, pole);
        DrawLineEx((Vector2)
        {
            x + 20.0f, base_y
        }
        , (Vector2)
        {
            x, top + 40.0f
        }
        , 2.0f, pole);
        DrawRectangleRec((Rectangle)
        {
            x - 28.0f, top - 16.0f, 56.0f, 18.0f
        }
        , pole);
        BeginBlendMode(BLEND_ADDITIVE);
        const float flicker = 0.92f + 0.08f * sinf(time * 7.0f + (float)index);
        for (int lamp = 0; lamp < 4; ++lamp)
        {
            const Vector2 at =
            {
                x - 21.0f + (float)lamp * 14.0f, top - 7.0f
            }
            ;
            DrawCircleV(at, 9.0f, (Color)
            {
                120, 160, 255, (unsigned char)(70.0f * flicker)
            }
            );
            DrawCircleV(at, 4.0f, (Color)
            {
                230, 240, 255, (unsigned char)(230.0f * flicker)
            }
            );
        }
        /* The light falls in a wide cone toward the track. */
        render_fill_triangle((Vector2)
        {
            x - 20.0f, top
        }
        , (Vector2)
        {
            x + 20.0f, top
        }
        ,
                             (Vector2)
                             {
                                 x + 160.0f, base_y + 140.0f
                             }
                             , (Color)
                             {
                                 60, 80, 140, 26
                             }
                             );
        render_fill_triangle((Vector2)
        {
            x - 20.0f, top
        }
        , (Vector2)
        {
            x + 160.0f, base_y + 140.0f
        }
        ,
                             (Vector2)
                             {
                                 x - 180.0f, base_y + 140.0f
                             }
                             , (Color)
                             {
                                 60, 80, 140, 26
                             }
                             );
        EndBlendMode();
    }
}

/* ========================================================================== */
/* Public                                                                     */
/* ========================================================================== */

void background_draw_sky(const game_t *const game, const float camera_x, const float lift)
{
    const background_state_t *const state = &game->background;
    const venue_def_t *const venue = tracks_venue(state->venue);
    const float horizon = TRACK_SCREEN_Y + lift + HORIZON_OFFSET;
    const float bottom = (float)VIRTUAL_HEIGHT;

    DrawRectangleGradientV(0, 0, VIRTUAL_WIDTH, (int)horizon, venue->sky_top, venue->sky_bottom);
    DrawRectangleRec((Rectangle)
    {
        0.0f, horizon, (float)VIRTUAL_WIDTH, bottom - horizon
    }
    ,
                     venue->near_hills);

    switch (state->venue)
    {
    case 0:
    {
        /* A big low sun cut by bands of sky. */
        const Vector2 sun =
        {
            (float)VIRTUAL_WIDTH * 0.68f, horizon - 150.0f + lift * 0.3f
        }
        ;
        BeginBlendMode(BLEND_ADDITIVE);
        DrawCircleV(sun, 190.0f, (Color)
        {
            255, 150, 80, 22
        }
        );
        DrawCircleV(sun, 130.0f, (Color)
        {
            255, 170, 90, 30
        }
        );
        EndBlendMode();
        DrawCircleV(sun, 92.0f, venue->celestial);
        for (int band = 0; band < 5; ++band)
        {
            const float y = sun.y + 20.0f + (float)band * 16.0f;
            const float thickness = 2.0f + (float)band * 1.6f;
            const Color sky =
                render_mix(venue->sky_top, venue->sky_bottom, (y + thickness * 0.5f) / horizon);
            DrawRectangleRec((Rectangle)
            {
                sun.x - 100.0f, y, 200.0f, thickness
            }
            , sky);
        }
        draw_clouds(camera_x * 0.05f, state->time, (Color)
        {
            255, 190, 170, 60
        }
        , 110.0f, 3);
        draw_mesas(camera_x * 0.08f, horizon - 60.0f + lift * 0.2f, 0.8f, venue->far_hills, 21);
        draw_mesas(camera_x * 0.18f, horizon - 22.0f + lift * 0.5f, 1.15f, venue->mid_hills, 33);
        draw_ridge(camera_x * 0.4f, horizon + lift * 0.0f, 26.0f, 0.006f, venue->near_hills, 47,
                   bottom);
        draw_cacti(camera_x * 0.4f, horizon - 14.0f, render_shade(venue->near_hills, 0.8f), 51);
        break;
    }
    case 1:
    {
        const Vector2 sun =
        {
            (float)VIRTUAL_WIDTH * 0.3f, 130.0f + lift * 0.2f
        }
        ;
        DrawCircleV(sun, 60.0f, render_with_alpha(venue->celestial, 0.35f));
        draw_clouds(camera_x * 0.04f, state->time, (Color)
        {
            120, 138, 140, 140
        }
        , 70.0f, 5);
        draw_clouds(camera_x * 0.07f, state->time * 1.4f, (Color)
        {
            96, 114, 120, 150
        }
        , 130.0f, 9);
        draw_ridge(camera_x * 0.06f, horizon - 110.0f + lift * 0.2f, 90.0f, 0.003f,
                   venue->far_hills, 61, bottom);
        draw_pines(camera_x * 0.16f, horizon - 50.0f + lift * 0.5f, 70.0f, 18.0f, venue->mid_hills,
                   73, bottom);
        draw_pines(camera_x * 0.38f, horizon - 6.0f, 110.0f, 30.0f, venue->near_hills, 89, bottom);
        break;
    }
    case 2:
    default:
    {
        for (int index = 0; index < BACKGROUND_WEATHER_COUNT; ++index)
        {
            const weather_mote_t *const star = &state->weather[index];
            const float y = star->y * 0.5f;
            if (y > horizon - 60.0f)
            {
                continue;
            }
            const float twinkle =
                0.55f + 0.45f * sinf(state->time * 2.0f * star->speed + star->phase);
            const float x = fmodf(star->x - camera_x * 0.01f + (float)VIRTUAL_WIDTH * 4.0f,
                                  (float)VIRTUAL_WIDTH);
            DrawCircleV((Vector2)
            {
                x, y
            }
            , star->size, render_with_alpha(WHITE, twinkle * 0.9f));
        }
        const Vector2 moon =
        {
            (float)VIRTUAL_WIDTH * 0.8f, 120.0f + lift * 0.2f
        }
        ;
        BeginBlendMode(BLEND_ADDITIVE);
        DrawCircleV(moon, 80.0f, (Color)
        {
            120, 140, 220, 24
        }
        );
        EndBlendMode();
        DrawCircleV(moon, 38.0f, venue->celestial);
        DrawCircleV((Vector2)
        {
            moon.x - 12.0f, moon.y - 8.0f
        }
        , 7.0f,
                    (Color)
                    {
                        200, 206, 230, 255
                    }
                    );
        DrawCircleV((Vector2)
        {
            moon.x + 10.0f, moon.y + 12.0f
        }
        , 5.0f,
                    (Color)
                    {
                        204, 210, 234, 255
                    }
                    );
        DrawCircleV((Vector2)
        {
            moon.x + 14.0f, moon.y - 14.0f
        }
        , 3.0f,
                    (Color)
                    {
                        206, 212, 236, 255
                    }
                    );
        draw_mountains(camera_x * 0.05f, horizon - 40.0f + lift * 0.2f, 120.0f, venue->far_hills,
                       101, bottom);
        draw_mountains(camera_x * 0.12f, horizon - 10.0f + lift * 0.4f, 60.0f, venue->mid_hills,
                       113, bottom);
        draw_floodlights(camera_x * 0.55f, horizon - 8.0f, state->time,
                         render_shade(venue->near_hills, 1.5f));
        break;
    }
    }
}

void background_draw_weather(const game_t *const game)
{
    const background_state_t *const state = &game->background;
    if (state->venue == 1)
    {
        for (int index = 0; index < BACKGROUND_WEATHER_COUNT; ++index)
        {
            const weather_mote_t *const drop = &state->weather[index];
            const Vector2 head =
            {
                drop->x, drop->y
            }
            ;
            const Vector2 tail =
            {
                drop->x + 6.0f * drop->speed, drop->y - 26.0f * drop->speed
            }
            ;
            DrawLineEx(tail, head, drop->size, (Color)
            {
                200, 220, 230, 70
            }
            );
        }
    }
    else if (state->venue == 0)
    {
        for (int index = 0; index < BACKGROUND_WEATHER_COUNT / 2; ++index)
        {
            const weather_mote_t *const mote = &state->weather[index];
            DrawCircleV((Vector2)
            {
                mote->x, mote->y
            }
            , mote->size * 1.2f,
                        (Color)
                        {
                            255, 220, 170, 40
                        }
                        );
        }
    }
}
