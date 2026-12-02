/*
 * background.c
 * ----------------------------------------------------------------------------
 * Procedural skies (see background.h).
 *
 * Every shape is placed with a small integer hash instead of the RNG, so a
 * district looks the same every time it is painted.
 * ----------------------------------------------------------------------------
 */

#include "background.h"

#include <math.h>

#include "petelib_random.h"

#include "game.h"

#define STAR_COUNT 90
#define CLOUD_COUNT 6
#define PI_F 3.14159265f

static const theme_t themes[DISTRICT_COUNT] =
{
    {
        /* Outer Wall */
      {
          10, 14, 36, 255
      }
      ,
      {
          44, 56, 104, 255
      }
      ,
      {
          246, 238, 206, 255
      }
      ,
      {
          30, 38, 78, 255
      }
      ,
      {
          18, 22, 48, 255
      }
      ,
      {
          120, 140, 200, 40
      }
      ,
      {
          255, 196, 214, 220
      }
      ,
      {
          66, 72, 102, 255
      }
      ,
      {
          42, 46, 70, 255
      }
      ,
      {
          22, 24, 40, 255
      }
      ,
      {
          104, 116, 152, 255
      }
      ,
      {
          255, 186, 96, 255
      }
      ,
      {
          980.0f, 150.0f
      }
      ,
      70.0f
      }
      ,
    {
        /* Festival Rooftops */
      {
          26, 10, 38, 255
      }
      ,
      {
          104, 44, 78, 255
      }
      ,
      {
          255, 218, 176, 255
      }
      ,
      {
          60, 26, 58, 255
      }
      ,
      {
          36, 14, 36, 255
      }
      ,
      {
          230, 130, 100, 38
      }
      ,
      {
          255, 170, 90, 230
      }
      ,
      {
          92, 64, 78, 255
      }
      ,
      {
          58, 38, 52, 255
      }
      ,
      {
          30, 16, 26, 255
      }
      ,
      {
          142, 72, 74, 255
      }
      ,
      {
          255, 128, 84, 255
      }
      ,
      {
          250.0f, 140.0f
      }
      ,
      58.0f
      }
      ,
    {
        /* Inner Keep */
      {
          6, 18, 26, 255
      }
      ,
      {
          28, 66, 72, 255
      }
      ,
      {
          224, 244, 232, 255
      }
      ,
      {
          16, 42, 48, 255
      }
      ,
      {
          8, 24, 30, 255
      }
      ,
      {
          150, 210, 196, 46
      }
      ,
      {
          196, 176, 96, 220
      }
      ,
      {
          62, 78, 80, 255
      }
      ,
      {
          38, 50, 52, 255
      }
      ,
      {
          16, 24, 26, 255
      }
      ,
      {
          80, 108, 102, 255
      }
      ,
      {
          150, 236, 204, 255
      }
      ,
      {
          700.0f, 120.0f
      }
      ,
      84.0f
      }
      ,
}
;

const theme_t *background_theme(int district)
{
    if (district < 0 || district >= DISTRICT_COUNT)
    {
        district = 0;
    }
    return &themes[district];
}

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

static float hash01(const int seed)
{
    unsigned int value = (unsigned int)seed * 747796405u + 2891336453u;
    value = ((value >> ((value >> 28u) + 4u)) ^ value) * 277803737u;
    value = (value >> 22u) ^ value;
    return (float)(value & 0xffffu) / 65535.0f;
}

static Color with_alpha(const Color color, const float alpha)
{
    Color result = color;
    result.a = (unsigned char)(255.0f * (alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha)));
    return result;
}

/* raylib wants counter clockwise triangles; accept either winding. */
static void fill_triangle(const Vector2 a, const Vector2 b, const Vector2 c, const Color color)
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

/* One stacked tower with upturned eaves. */
static void draw_pagoda(const float center_x, const float base_y, const float width,
                        const int tiers, const Color color)
{
    float y = base_y;
    for (int tier = 0; tier < tiers; ++tier)
    {
        const float shrink = 1.0f - 0.16f * (float)tier;
        const float body_width = width * 0.62f * shrink;
        const float body_height = 22.0f * (tier == 0 ? 1.3f : 1.0f);
        DrawRectangleRec(
            (Rectangle)
            {
                center_x - body_width * 0.5f, y - body_height, body_width, body_height
            }
            ,
            color);
        y -= body_height;

        const float roof_width = width * shrink;
        const float left = center_x - roof_width * 0.5f;
        const float right = center_x + roof_width * 0.5f;
        DrawRectangleRec((Rectangle)
        {
            left + 8.0f, y - 7.0f, roof_width - 16.0f, 7.0f
        }
        , color);
        fill_triangle((Vector2)
        {
            left, y - 13.0f
        }
        , (Vector2)
        {
            left + 12.0f, y
        }
        ,
                      (Vector2)
                      {
                          left + 12.0f, y - 7.0f
                      }
                      , color);
        fill_triangle((Vector2)
        {
            right, y - 13.0f
        }
        , (Vector2)
        {
            right - 12.0f, y
        }
        ,
                      (Vector2)
                      {
                          right - 12.0f, y - 7.0f
                      }
                      , color);
        fill_triangle((Vector2)
        {
            left + 8.0f, y - 7.0f
        }
        , (Vector2)
        {
            right - 8.0f, y - 7.0f
        }
        ,
                      (Vector2)
                      {
                          center_x, y - 20.0f
                      }
                      , color);
        y -= 12.0f;
    }
    DrawRectangleRec((Rectangle)
    {
        center_x - 1.5f, y - 26.0f, 3.0f, 30.0f
    }
    , color);
    DrawCircleV((Vector2)
    {
        center_x, y - 26.0f
    }
    , 3.0f, color);
}

/* A run of gabled town roofs along the bottom. */
static void draw_town(const float base_y, const Color color, const int seed)
{
    float x = -20.0f;
    int index = 0;
    while (x < (float)VIRTUAL_WIDTH + 20.0f)
    {
        const float width = 70.0f + hash01(seed + index * 3) * 90.0f;
        const float height = 30.0f + hash01(seed + index * 3 + 1) * 60.0f;
        const float top = base_y - height;
        DrawRectangleRec((Rectangle)
        {
            x, top, width, (float)VIRTUAL_HEIGHT - top
        }
        , color);
        fill_triangle(
            (Vector2)
            {
                x - 10.0f, top + 2.0f
            }
            , (Vector2)
            {
                x + width + 10.0f, top + 2.0f
            }
            ,
            (Vector2)
            {
                x + width * 0.5f, top - 22.0f - hash01(seed + index) * 10.0f
            }
            , color);
        x += width + 6.0f + hash01(seed + index * 3 + 2) * 30.0f;
        ++index;
    }
}

/* Paper lanterns strung across the sky (festival district). */
static void draw_lantern_strings(void)
{
    for (int string = 0; string < 3; ++string)
    {
        const float left_y = 210.0f + (float)string * 70.0f;
        const float right_y = 170.0f + (float)string * 90.0f;
        const float sag = 60.0f + (float)string * 10.0f;
        Vector2 previous =
        {
            0.0f, left_y
        }
        ;
        for (int step = 1; step <= 32; ++step)
        {
            const float t = (float)step / 32.0f;
            const Vector2 point =
            {
                t * (float)VIRTUAL_WIDTH,
                                    left_y + (right_y - left_y) * t + sinf(t * PI_F) * sag
                                    }
                                    ;
            DrawLineEx(previous, point, 1.5f, (Color)
            {
                30, 12, 26, 255
            }
            );
            if (step % 3 == 0)
            {
                /* Kept small and dusky so they never read as the stage's
                 * own lanterns. */
                DrawCircleV((Vector2)
                {
                    point.x, point.y + 8.0f
                }
                , 9.0f,
                            (Color)
                            {
                                200, 110, 90, 22
                            }
                            );
                DrawEllipse((int)point.x, (int)(point.y + 8.0f), 3.5f, 4.5f,
                            (Color)
                            {
                                150, 70, 76, 255
                            }
                            );
                DrawEllipse((int)point.x, (int)(point.y + 8.0f), 1.8f, 2.8f,
                            (Color)
                            {
                                196, 120, 104, 255
                            }
                            );
            }
            previous = point;
        }
    }
}

static void paint_static_layers(const theme_t *const theme, const int district)
{
    ClearBackground(theme->sky_bottom);
    DrawRectangleGradientV(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, theme->sky_top, theme->sky_bottom);

    /* Faint fixed stars (the twinkling ones are drawn live). */
    for (int star = 0; star < STAR_COUNT * 2; ++star)
    {
        const float x = hash01(district * 1000 + star * 2) * (float)VIRTUAL_WIDTH;
        const float y = hash01(district * 1000 + star * 2 + 1) * (float)VIRTUAL_HEIGHT * 0.45f;
        DrawPixelV((Vector2)
        {
            x, y
        }
        , with_alpha(WHITE, 0.25f + 0.3f * hash01(star)));
    }

    /* Moon and halo. */
    const Vector2 moon = theme->moon_position;
    for (int ring = 6; ring >= 1; --ring)
    {
        DrawCircleV(moon, theme->moon_radius * (1.0f + 0.35f * (float)ring),
                    with_alpha(theme->moon, 0.035f));
    }
    DrawCircleV(moon, theme->moon_radius, theme->moon);
    for (int crater = 0; crater < 6; ++crater)
    {
        const float angle = hash01(district * 50 + crater) * 2.0f * PI_F;
        const float distance = hash01(district * 50 + crater + 7) * theme->moon_radius * 0.6f;
        const Vector2 at =
        {
            moon.x + cosf(angle) * distance, moon.y + sinf(angle) * distance
        }
        ;
        DrawCircleV(at, theme->moon_radius * (0.08f + 0.12f * hash01(crater + 3)),
                    with_alpha((Color)
                    {
                        0, 0, 0, 255
                    }
                    , 0.06f));
    }

    if (district == 1)
    {
        draw_lantern_strings();
    }

    /* Far hills: a sum of sines, drawn as thin columns. */
    for (int column = 0; column < VIRTUAL_WIDTH; column += 4)
    {
        const float x = (float)column;
        const float height = 150.0f + 50.0f * sinf(x * 0.004f + (float)district) +
                             28.0f * sinf(x * 0.011f + 1.3f * (float)district) +
                             12.0f * sinf(x * 0.031f);
        const float top = (float)VIRTUAL_HEIGHT * 0.62f - height * 0.6f;
        DrawRectangleRec((Rectangle)
        {
            x, top, 4.0f, (float)VIRTUAL_HEIGHT - top
        }
        ,
                         theme->far_hills);
    }

    /* Mist band over the hills. */
    DrawRectangleGradientV(0, (int)((float)VIRTUAL_HEIGHT * 0.5f), VIRTUAL_WIDTH, 160,
                           with_alpha(theme->mist, 0.0f), theme->mist);

    /* Castle towers. */
    const Color tower =
    {
        (unsigned char)((theme->far_hills.r + theme->near_roofs.r) / 2),
                          (unsigned char)((theme->far_hills.g + theme->near_roofs.g) / 2),
                          (unsigned char)((theme->far_hills.b + theme->near_roofs.b) / 2), 255
                          }
                          ;
    for (int pagoda = 0; pagoda < 3; ++pagoda)
    {
        const float x =
            160.0f + (float)pagoda * 420.0f + (hash01(district * 10 + pagoda) - 0.5f) * 160.0f;
        const int tiers = 2 + (int)(hash01(district * 10 + pagoda + 5) * 3.0f);
        draw_pagoda(x, (float)VIRTUAL_HEIGHT * 0.78f, 90.0f + 30.0f * (float)tiers, tiers, tower);
    }

    draw_town((float)VIRTUAL_HEIGHT * 0.86f, theme->near_roofs, district * 77);

    /* Gentle darkening toward the bottom so the floor reads clearly. */
    DrawRectangleGradientV(0, VIRTUAL_HEIGHT - 220, VIRTUAL_WIDTH, 220, with_alpha(BLACK, 0.0f),
                           with_alpha(BLACK, 0.35f));
}

/* ========================================================================== */
/* Public API                                                                 */
/* ========================================================================== */

static void reset_petal(petal_t *const petal, const bool anywhere)
{
    petal->position.x = pl_random_float_range(-40.0f, (float)VIRTUAL_WIDTH + 40.0f);
    petal->position.y = anywhere ? pl_random_float_range(0.0f, (float)VIRTUAL_HEIGHT)
                                 : pl_random_float_range(-60.0f, -10.0f);
    petal->fall_speed = pl_random_float_range(18.0f, 42.0f);
    petal->drift = pl_random_float_range(-18.0f, 8.0f);
    petal->phase = pl_random_float_range(0.0f, 2.0f * PI_F);
    petal->size = pl_random_float_range(3.0f, 6.0f);
    petal->angle = pl_random_float_range(0.0f, 2.0f * PI_F);
    petal->spin = pl_random_float_range(-2.5f, 2.5f);
}

void background_prepare(game_t *const game, const int district)
{
    background_state_t *const background = &game->background;
    if (!background->built)
    {
        for (int index = 0; index < BACKGROUND_PETALS; ++index)
        {
            reset_petal(&background->petals[index], true);
        }
    }
    if (game->headless || (background->built && background->built_district == district))
    {
        return;
    }
    if (!background->built)
    {
        background->texture = LoadRenderTexture(VIRTUAL_WIDTH, VIRTUAL_HEIGHT);
        SetTextureFilter(background->texture.texture, TEXTURE_FILTER_BILINEAR);
    }
    BeginTextureMode(background->texture);
    paint_static_layers(background_theme(district), district);
    EndTextureMode();
    background->built = true;
    background->built_district = district;
}

void background_update(game_t *const game, const float delta_seconds)
{
    background_state_t *const background = &game->background;
    background->time += delta_seconds;
    for (int index = 0; index < BACKGROUND_PETALS; ++index)
    {
        petal_t *const petal = &background->petals[index];
        petal->phase += delta_seconds * 1.7f;
        petal->angle += petal->spin * delta_seconds;
        petal->position.x += (petal->drift + sinf(petal->phase) * 22.0f) * delta_seconds;
        petal->position.y += petal->fall_speed * delta_seconds;
        if (petal->position.y > (float)VIRTUAL_HEIGHT + 20.0f || petal->position.x < -60.0f ||
            petal->position.x > (float)VIRTUAL_WIDTH + 60.0f)
        {
            reset_petal(petal, false);
        }
    }
}

void background_draw(const game_t *const game, const float top)
{
    const background_state_t *const background = &game->background;
    const int district = background->built ? background->built_district : 0;
    const theme_t *const theme = background_theme(district);

    if (background->built)
    {
        const Rectangle source =
        {
            0.0f, 0.0f, (float)VIRTUAL_WIDTH, -(float)VIRTUAL_HEIGHT
        }
        ;
        const Rectangle dest =
        {
            0.0f, top, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT
        }
        ;
        DrawTexturePro(background->texture.texture, source, dest, (Vector2)
        {
            0.0f, 0.0f
        }
        , 0.0f,
                       WHITE);
    }
    else
    {
        DrawRectangleGradientV(0, (int)top, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, theme->sky_top,
                               theme->sky_bottom);
    }

    /* Twinkling stars. */
    for (int star = 0; star < STAR_COUNT; ++star)
    {
        const float x = hash01(district * 3000 + star * 2) * (float)VIRTUAL_WIDTH;
        const float y =
            top + hash01(district * 3000 + star * 2 + 1) * (float)VIRTUAL_HEIGHT * 0.42f;
        const float twinkle =
            0.5f + 0.5f * sinf(background->time * (1.0f + hash01(star) * 3.0f) + (float)star);
        const float size = 0.8f + hash01(star + 11) * 1.2f;
        DrawCircleV((Vector2)
        {
            x, y
        }
        , size, with_alpha(WHITE, 0.25f + 0.6f * twinkle));
    }

    /* Clouds sliding past the moon. */
    for (int cloud = 0; cloud < CLOUD_COUNT; ++cloud)
    {
        const float speed = 6.0f + hash01(cloud + district * 20) * 10.0f;
        const float span = (float)VIRTUAL_WIDTH + 400.0f;
        const float x =
            fmodf(hash01(cloud * 3 + district) * span + background->time * speed, span) - 200.0f;
        const float y = top + 60.0f + hash01(cloud * 5 + 1) * 200.0f;
        const Color shade = with_alpha(theme->sky_bottom, 0.35f);
        for (int puff = 0; puff < 4; ++puff)
        {
            DrawEllipse((int)(x + (float)puff * 34.0f), (int)(y + (puff % 2 == 0 ? 0.0f : -8.0f)),
                        46.0f, 14.0f, shade);
        }
    }

    /* Drifting petals / sparks / leaves. */
    for (int index = 0; index < BACKGROUND_PETALS; ++index)
    {
        const petal_t *const petal = &background->petals[index];
        const Rectangle rect =
        {
            petal->position.x, top + petal->position.y, petal->size,
                                 petal->size * 0.55f
                                 }
                                 ;
        DrawRectanglePro(rect, (Vector2)
        {
            petal->size * 0.5f, petal->size * 0.27f
        }
        ,
                         petal->angle * (180.0f / PI_F), theme->petal);
    }
}

void background_unload(game_t *const game)
{
    if (game->background.built)
    {
        UnloadRenderTexture(game->background.texture);
        game->background.built = false;
    }
}
