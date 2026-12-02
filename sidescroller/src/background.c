/*
 * background.c
 * ----------------------------------------------------------------------------
 * Procedural parallax backdrops (see background.h).
 *
 * Every layer is a row of "tiles".  Tile i of a layer always gets the same
 * hashed random numbers, so scenery is stable as the camera moves, and a
 * layer's parallax factor decides how fast its tiles slide by.
 * ----------------------------------------------------------------------------
 */

#include "background.h"

#include <math.h>

#include "config.h"

#define FLOOR_DRAW_TOP (FLOOR_TOP_Y - 14.0f) /* floor art starts above  */
                                             /* the walkable band       */

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

/* Integer hash (lowbias32): stable pseudo random numbers per tile. */
static unsigned int hash_u32(unsigned int value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return value;
}

/* 0..1 for (layer seed, tile index, channel). */
static float hash01(const unsigned int seed, const int tile, const int channel)
{
    const unsigned int mixed =
        hash_u32(seed * 7919u + (unsigned int)tile * 104729u + (unsigned int)channel * 31337u);
    return (float)(mixed & 0xffffu) / 65535.0f;
}

static Color rgb(const int r, const int g, const int b)
{
    Color color =
    {
        (unsigned char)r, (unsigned char)g, (unsigned char)b, 255
    }
    ;
    return color;
}

static Color with_alpha(const Color color, const unsigned char alpha)
{
    Color result = color;
    result.a = alpha;
    return result;
}

/* Calls through the visible tiles of a layer: first tile index and the
 * screen x where it starts. */
typedef struct tile_span_s
{
    int first;
    int count;
    float offset; /* screen x of tile `first` */
}
tile_span_t;

static tile_span_t visible_tiles(const float camera_x, const float parallax, const float tile_width)
{
    const float scroll = camera_x * parallax;
    tile_span_t span;
    span.first = (int)floorf(scroll / tile_width) - 1;
    span.offset = (float)span.first * tile_width - scroll;
    span.count = (int)ceilf((float)VIRTUAL_WIDTH / tile_width) + 3;
    return span;
}

static void draw_sky(const Color top, const Color bottom, const int height)
{
    DrawRectangleGradientV(0, 0, VIRTUAL_WIDTH, height, top, bottom);
}

/* Lit window grid on a building rectangle. */
static void draw_windows(const Rectangle building, const unsigned int seed, const int tile,
                         const Color lit, const float density, const float time)
{
    const int columns = (int)((building.width - 6.0f) / 7.0f);
    const int rows = (int)((building.height - 8.0f) / 9.0f);
    for (int row = 0; row < rows; ++row)
    {
        for (int column = 0; column < columns; ++column)
        {
            const float roll = hash01(seed, tile * 97 + row * 13 + column, 5);
            if (roll > density)
            {
                continue;
            }
            Color color = lit;
            /* A few windows flicker. */
            if (roll < density * 0.08f && sinf(time * 7.0f + (float)column) > 0.6f)
            {
                color = with_alpha(lit, 90);
            }
            DrawRectangle((int)(building.x + 4.0f + (float)column * 7.0f),
                          (int)(building.y + 5.0f + (float)row * 9.0f), 3, 4, color);
        }
    }
}

/* ========================================================================== */
/* Docks                                                                      */
/* ========================================================================== */

static void draw_docks(const float camera_x, const float time)
{
    const int horizon = 168;
    draw_sky(rgb(42, 30, 74), rgb(244, 126, 84), horizon);

    /* Setting sun with retro scanline cuts. */
    const Vector2 sun =
    {
        470.0f - camera_x * 0.02f, 150.0f
    }
    ;
    DrawCircleV(sun, 36.0f, rgb(255, 196, 112));
    for (int line = 0; line < 5; ++line)
    {
        const int y = 140 + line * 6;
        DrawRectangle((int)(sun.x - 40.0f), y, 80, 1 + line / 2, rgb(240, 120, 86));
    }

    /* Sea. */
    DrawRectangleGradientV(0, horizon, VIRTUAL_WIDTH, (int)FLOOR_DRAW_TOP - horizon,
                           rgb(70, 52, 104), rgb(28, 36, 70));
    for (int sparkle = 0; sparkle < 40; ++sparkle)
    {
        const float x =
            fmodf(hash01(11u, sparkle, 0) * 900.0f - camera_x * 0.3f + 900.0f * 4.0f, 900.0f) -
            100.0f;
        const float y = (float)horizon + 4.0f +
                        hash01(11u, sparkle, 1) * (FLOOR_DRAW_TOP - (float)horizon - 8.0f);
        const float width = 4.0f + 10.0f * hash01(11u, sparkle, 2);
        const unsigned char alpha =
            (unsigned char)(120.0f + 100.0f * sinf(time * 2.0f + (float)sparkle));
        DrawRectangle((int)x, (int)y, (int)width, 1, with_alpha(rgb(255, 180, 130), alpha));
    }

    /* Far cranes. */
    const Color crane = rgb(50, 34, 70);
    const tile_span_t cranes = visible_tiles(camera_x, 0.25f, 260.0f);
    for (int index = 0; index < cranes.count; ++index)
    {
        const int tile = cranes.first + index;
        if (hash01(21u, tile, 0) < 0.35f)
        {
            continue;
        }
        const float x = cranes.offset + (float)index * 260.0f + hash01(21u, tile, 1) * 80.0f;
        const float height = 90.0f + hash01(21u, tile, 2) * 40.0f;
        const float top = (float)horizon - height;
        DrawRectangle((int)x, (int)top, 6, (int)height, crane);
        DrawLineEx((Vector2)
        {
            x - 30.0f, top + 4.0f
        }
        , (Vector2)
        {
            x + 90.0f, top + 4.0f
        }
        , 4.0f,
                   crane);
        DrawLineEx((Vector2)
        {
            x + 3.0f, top - 14.0f
        }
        , (Vector2)
        {
            x + 90.0f, top + 4.0f
        }
        , 1.0f,
                   crane);
        DrawLineEx((Vector2)
        {
            x + 70.0f, top + 4.0f
        }
        , (Vector2)
        {
            x + 70.0f, top + 40.0f
        }
        , 1.0f,
                   crane);
        DrawRectangle((int)x + 64, (int)top + 40, 12, 8, crane);
    }

    /* Warehouses and container stacks. */
    const tile_span_t sheds = visible_tiles(camera_x, 0.6f, 180.0f);
    for (int index = 0; index < sheds.count; ++index)
    {
        const int tile = sheds.first + index;
        const float x = sheds.offset + (float)index * 180.0f;
        const float base = FLOOR_DRAW_TOP;
        if (hash01(31u, tile, 0) < 0.5f)
        {
            const float height = 54.0f + hash01(31u, tile, 1) * 30.0f;
            const Rectangle shed =
            {
                x + 10.0f, base - height, 150.0f, height
            }
            ;
            DrawRectangleRec(shed, rgb(74, 58, 82));
            DrawTriangle((Vector2)
            {
                shed.x - 4.0f, shed.y
            }
            ,
                         (Vector2)
                         {
                             shed.x + shed.width + 4.0f, shed.y
                         }
                         ,
                         (Vector2)
                         {
                             shed.x + shed.width * 0.5f, shed.y - 16.0f
                         }
                         , rgb(60, 44, 66));
            DrawRectangle((int)(shed.x + 50.0f), (int)(base - 40.0f), 48, 40, rgb(52, 40, 58));
            for (int slat = 0; slat < 6; ++slat)
            {
                DrawLine((int)(shed.x + 50.0f), (int)(base - 40.0f + (float)slat * 7.0f),
                         (int)(shed.x + 98.0f), (int)(base - 40.0f + (float)slat * 7.0f),
                         rgb(66, 52, 72));
            }
            DrawRectangle((int)(shed.x + 18.0f), (int)(shed.y + 12.0f), 18, 8, rgb(255, 200, 120));
        }
        else
        {
            static const Color container_colors[4] =
            {
                {
                    176, 64, 52, 255
                }
                ,
                {
                    46, 110, 140, 255
                }
                ,
                {
                    200, 150, 60, 255
                }
                ,
                {
                    70, 120, 80, 255
                }
                ,
            }
            ;
            const int stack = 1 + (int)(hash01(31u, tile, 2) * 2.99f);
            for (int level = 0; level < stack; ++level)
            {
                const Color color =
                    container_colors[(int)(hash01(31u, tile * 3 + level, 3) * 3.99f)];
                const Rectangle box =
                {
                    x + 20.0f + (float)(level % 2) * 12.0f,
                                        base - 26.0f * (float)(level + 1), 120.0f, 25.0f
                                        }
                                        ;
                DrawRectangleRec(box, color);
                for (int ridge = 1; ridge < 12; ++ridge)
                {
                    const int rx = (int)(box.x + (float)ridge * 10.0f);
                    DrawLine(rx, (int)box.y + 2, rx, (int)(box.y + box.height) - 2,
                             (Color)
                             {
                                 0, 0, 0, 50
                             }
                             );
                }
            }
        }
    }

    /* Wooden pier floor: rows of planks with staggered seams. */
    DrawRectangle(0, (int)FLOOR_DRAW_TOP, VIRTUAL_WIDTH, VIRTUAL_HEIGHT - (int)FLOOR_DRAW_TOP,
                  rgb(124, 84, 58));
    DrawRectangle(0, (int)FLOOR_DRAW_TOP, VIRTUAL_WIDTH, 3, rgb(84, 56, 40));
    for (int row = 0; row < 12; ++row)
    {
        const float y = FLOOR_DRAW_TOP + 4.0f + (float)row * 11.0f;
        DrawLine(0, (int)y, VIRTUAL_WIDTH, (int)y, rgb(98, 64, 44));
        const float row_offset = (float)(row % 3) * 22.0f;
        const tile_span_t seams = visible_tiles(camera_x, 1.0f, 66.0f);
        for (int index = 0; index < seams.count; ++index)
        {
            const float x = seams.offset + (float)index * 66.0f + row_offset;
            DrawLine((int)x, (int)y, (int)x, (int)(y + 11.0f), rgb(98, 64, 44));
        }
    }

    /* Bollards along the back edge. */
    const tile_span_t bollards = visible_tiles(camera_x, 1.0f, 230.0f);
    for (int index = 0; index < bollards.count; ++index)
    {
        const float x = bollards.offset + (float)index * 230.0f + 40.0f;
        DrawRectangle((int)x - 5, (int)FLOOR_DRAW_TOP - 8, 10, 12, rgb(40, 36, 44));
        DrawEllipse((int)x, (int)FLOOR_DRAW_TOP - 8, 7.0f, 3.0f, rgb(60, 56, 66));
    }
}

/* ========================================================================== */
/* Night market                                                               */
/* ========================================================================== */

static void draw_market(const float camera_x, const float time)
{
    draw_sky(rgb(12, 10, 32), rgb(52, 26, 70), (int)FLOOR_DRAW_TOP);

    /* Far apartment blocks. */
    const tile_span_t blocks = visible_tiles(camera_x, 0.2f, 90.0f);
    for (int index = 0; index < blocks.count; ++index)
    {
        const int tile = blocks.first + index;
        const float x = blocks.offset + (float)index * 90.0f;
        const float height = 90.0f + hash01(41u, tile, 0) * 80.0f;
        const Rectangle block =
        {
            x, 180.0f - height, 84.0f, height
        }
        ;
        DrawRectangleRec(block, rgb(30, 24, 52));
        draw_windows(block, 41u, tile, rgb(240, 200, 120), 0.35f, time);
    }

    /* Lantern strings. */
    const tile_span_t strings = visible_tiles(camera_x, 0.8f, 160.0f);
    for (int index = 0; index < strings.count; ++index)
    {
        const int tile = strings.first + index;
        const float x = strings.offset + (float)index * 160.0f;
        for (int bulb = 0; bulb <= 8; ++bulb)
        {
            const float t = (float)bulb / 8.0f;
            const float sag = 4.0f * t * (1.0f - t) * 22.0f;
            const Vector2 position =
            {
                x + t * 160.0f, 64.0f + sag
            }
            ;
            if (bulb < 8)
            {
                const float t2 = (float)(bulb + 1) / 8.0f;
                const float sag2 = 4.0f * t2 * (1.0f - t2) * 22.0f;
                DrawLineV(position, (Vector2)
                {
                    x + t2 * 160.0f, 64.0f + sag2
                }
                , rgb(30, 20, 30));
            }
            const bool red = ((bulb + tile) % 2) == 0;
            const Color glow = red ? rgb(255, 80, 70) : rgb(255, 190, 70);
            DrawCircleV(position, 6.0f, with_alpha(glow, 50));
            DrawCircleV(position, 3.0f, glow);
        }
    }

    /* Stalls with striped awnings and neon signs. */
    const tile_span_t stalls = visible_tiles(camera_x, 0.6f, 150.0f);
    for (int index = 0; index < stalls.count; ++index)
    {
        const int tile = stalls.first + index;
        const float x = stalls.offset + (float)index * 150.0f + 8.0f;
        const float base = FLOOR_DRAW_TOP;
        const bool teal = hash01(51u, tile, 0) < 0.5f;
        const Color stripe = teal ? rgb(50, 170, 160) : rgb(200, 50, 60);

        DrawRectangle((int)x, (int)base - 70, 134, 70, rgb(48, 34, 46));
        DrawRectangle((int)x + 6, (int)base - 30, 122, 30, rgb(96, 64, 50));
        DrawRectangle((int)x + 6, (int)base - 30, 122, 4, rgb(130, 90, 64));
        for (int goods = 0; goods < 8; ++goods)
        {
            const Color item =
                hash01(51u, tile * 11 + goods, 1) < 0.5f ? rgb(240, 180, 60) : rgb(220, 90, 70);
            DrawCircle((int)x + 14 + goods * 15, (int)base - 34, 4.0f, item);
        }
        for (int band = 0; band < 7; ++band)
        {
            const Color color = (band % 2) == 0 ? stripe : rgb(235, 230, 220);
            DrawRectangle((int)x + band * 20, (int)base - 84, 20, 14, color);
            DrawTriangle((Vector2)
            {
                x + (float)band * 20.0f, base - 70.0f
            }
            ,
                         (Vector2)
                         {
                             x + (float)band * 20.0f + 10.0f, base - 62.0f
                         }
                         ,
                         (Vector2)
                         {
                             x + (float)band * 20.0f + 20.0f, base - 70.0f
                         }
                         , color);
        }

        /* Neon sign: glowing outline box with abstract glyph bars. */
        const float flicker = sinf(time * 13.0f + (float)tile) > 0.92f ? 0.3f : 1.0f;
        const Color neon = teal ? rgb(255, 90, 200) : rgb(90, 230, 255);
        const Rectangle sign =
        {
            x + 30.0f, base - 120.0f, 74.0f, 24.0f
        }
        ;
        DrawRectangleRec((Rectangle)
        {
            sign.x - 3, sign.y - 3, sign.width + 6, sign.height + 6
        }
        ,
                         with_alpha(neon, (unsigned char)(40.0f * flicker)));
        DrawRectangleLinesEx(sign, 2.0f, with_alpha(neon, (unsigned char)(255.0f * flicker)));
        for (int glyph = 0; glyph < 4; ++glyph)
        {
            const float gx = sign.x + 10.0f + (float)glyph * 15.0f;
            const float tall = 6.0f + hash01(51u, tile * 5 + glyph, 2) * 8.0f;
            DrawRectangle((int)gx, (int)(sign.y + 18.0f - tall), 6, (int)tall,
                          with_alpha(neon, (unsigned char)(230.0f * flicker)));
        }
    }

    /* Wet stone tiles with neon reflections. */
    DrawRectangle(0, (int)FLOOR_DRAW_TOP, VIRTUAL_WIDTH, VIRTUAL_HEIGHT - (int)FLOOR_DRAW_TOP,
                  rgb(64, 58, 78));
    for (int row = 0; row < 9; ++row)
    {
        const float y = FLOOR_DRAW_TOP + (float)row * 14.0f;
        DrawLine(0, (int)y, VIRTUAL_WIDTH, (int)y, rgb(48, 44, 60));
        const tile_span_t tiles = visible_tiles(camera_x, 1.0f, 36.0f);
        for (int index = 0; index < tiles.count; ++index)
        {
            const float x = tiles.offset + (float)index * 36.0f + (float)(row % 2) * 18.0f;
            DrawLine((int)x, (int)y, (int)x, (int)(y + 14.0f), rgb(48, 44, 60));
        }
    }
    const tile_span_t puddles = visible_tiles(camera_x, 1.0f, 210.0f);
    for (int index = 0; index < puddles.count; ++index)
    {
        const int tile = puddles.first + index;
        const float x = puddles.offset + (float)index * 210.0f + hash01(61u, tile, 0) * 120.0f;
        const float y = FLOOR_TOP_Y + 10.0f + hash01(61u, tile, 1) * 90.0f;
        DrawEllipse((int)x, (int)y, 26.0f, 5.0f, with_alpha(rgb(120, 110, 170), 120));
        DrawEllipse((int)x - 4, (int)y - 1, 10.0f, 1.5f, with_alpha(rgb(255, 120, 220), 140));
    }
}

/* ========================================================================== */
/* Rooftops                                                                   */
/* ========================================================================== */

static void draw_rooftops(const float camera_x, const float time)
{
    draw_sky(rgb(8, 8, 26), rgb(38, 28, 70), (int)FLOOR_DRAW_TOP);

    /* Stars. */
    for (int star = 0; star < 70; ++star)
    {
        const float x =
            fmodf(hash01(71u, star, 0) * 1280.0f - camera_x * 0.02f + 1280.0f, 1280.0f) - 320.0f;
        const float y = hash01(71u, star, 1) * 150.0f;
        const float twinkle =
            0.5f + 0.5f * sinf(time * (1.0f + hash01(71u, star, 2) * 3.0f) + (float)star);
        DrawPixel((int)x, (int)y, with_alpha(RAYWHITE, (unsigned char)(80.0f + 175.0f * twinkle)));
    }

    /* Moon. */
    const Vector2 moon =
    {
        120.0f - camera_x * 0.02f, 60.0f
    }
    ;
    DrawCircleV(moon, 26.0f, with_alpha(rgb(250, 240, 210), 40));
    DrawCircleV(moon, 20.0f, rgb(246, 238, 214));
    DrawCircleV((Vector2)
    {
        moon.x - 6.0f, moon.y - 4.0f
    }
    , 4.0f, rgb(220, 212, 190));
    DrawCircleV((Vector2)
    {
        moon.x + 7.0f, moon.y + 6.0f
    }
    , 3.0f, rgb(220, 212, 190));

    /* Two skyline layers. */
    for (int layer = 0; layer < 2; ++layer)
    {
        const float parallax = layer == 0 ? 0.12f : 0.3f;
        const float width = layer == 0 ? 50.0f : 70.0f;
        const Color body = layer == 0 ? rgb(24, 22, 54) : rgb(18, 16, 40);
        const float base = layer == 0 ? 190.0f : FLOOR_DRAW_TOP - 20.0f;
        const tile_span_t span = visible_tiles(camera_x, parallax, width);
        for (int index = 0; index < span.count; ++index)
        {
            const int tile = span.first + index;
            const unsigned int seed = 81u + (unsigned int)layer;
            const float height =
                (layer == 0 ? 60.0f : 90.0f) + hash01(seed, tile, 0) * (layer == 0 ? 70.0f : 90.0f);
            const Rectangle tower =
            {
                span.offset + (float)index * width + 2.0f, base - height,
                                      width - 4.0f, height
                                      }
                                      ;
            DrawRectangleRec(tower, body);
            draw_windows(tower, seed, tile, layer == 0 ? rgb(120, 140, 220) : rgb(250, 210, 130),
                         layer == 0 ? 0.25f : 0.3f, time);
            if (hash01(seed, tile, 3) < 0.25f)
            {
                const float ax = tower.x + tower.width * 0.5f;
                DrawLine((int)ax, (int)tower.y, (int)ax, (int)tower.y - 18, body);
                if (sinf(time * 3.0f + (float)tile) > 0.0f)
                {
                    DrawCircle((int)ax, (int)tower.y - 18, 1.5f, rgb(255, 60, 60));
                }
            }
        }
    }

    /* Water towers and AC units behind the parapet. */
    const tile_span_t props = visible_tiles(camera_x, 0.7f, 200.0f);
    for (int index = 0; index < props.count; ++index)
    {
        const int tile = props.first + index;
        const float x = props.offset + (float)index * 200.0f + 30.0f;
        const float base = FLOOR_DRAW_TOP - 10.0f;
        if (hash01(91u, tile, 0) < 0.55f)
        {
            DrawLineEx((Vector2)
            {
                x + 4.0f, base
            }
            , (Vector2)
            {
                x + 8.0f, base - 30.0f
            }
            , 3.0f,
                       rgb(96, 80, 88));
            DrawLineEx((Vector2)
            {
                x + 40.0f, base
            }
            , (Vector2)
            {
                x + 36.0f, base - 30.0f
            }
            , 3.0f,
                       rgb(96, 80, 88));
            DrawLine((int)x + 6, (int)base - 14, (int)x + 38, (int)base - 14, rgb(96, 80, 88));
            DrawRectangle((int)x, (int)base - 70, 44, 42, rgb(110, 74, 56));
            DrawTriangle((Vector2)
            {
                x - 3.0f, base - 70.0f
            }
            , (Vector2)
            {
                x + 47.0f, base - 70.0f
            }
            ,
                         (Vector2)
                         {
                             x + 22.0f, base - 86.0f
                         }
                         , rgb(80, 54, 44));
            for (int band = 0; band < 3; ++band)
            {
                DrawLine((int)x, (int)base - 60 + band * 12, (int)x + 44,
                         (int)base - 60 + band * 12, rgb(80, 54, 44));
            }
        }
        else
        {
            DrawRectangle((int)x, (int)base - 22, 50, 22, rgb(130, 134, 146));
            DrawCircle((int)x + 16, (int)base - 11, 8.0f, rgb(90, 94, 104));
            DrawLine((int)x + 8, (int)base - 11, (int)x + 24, (int)base - 11, rgb(60, 64, 74));
            DrawRectangle((int)x + 30, (int)base - 18, 16, 14, rgb(110, 114, 126));
        }
    }

    /* Parapet wall with railing. */
    DrawRectangle(0, (int)FLOOR_DRAW_TOP - 10, VIRTUAL_WIDTH, 12, rgb(92, 84, 96));
    DrawRectangle(0, (int)FLOOR_DRAW_TOP - 10, VIRTUAL_WIDTH, 2, rgb(130, 120, 134));
    DrawLine(0, (int)FLOOR_DRAW_TOP - 24, VIRTUAL_WIDTH, (int)FLOOR_DRAW_TOP - 24, rgb(70, 64, 78));
    const tile_span_t posts = visible_tiles(camera_x, 1.0f, 40.0f);
    for (int index = 0; index < posts.count; ++index)
    {
        const float x = posts.offset + (float)index * 40.0f;
        DrawLine((int)x, (int)FLOOR_DRAW_TOP - 24, (int)x, (int)FLOOR_DRAW_TOP - 10,
                 rgb(70, 64, 78));
    }

    /* Gravel roof with tar seams. */
    DrawRectangle(0, (int)FLOOR_DRAW_TOP + 2, VIRTUAL_WIDTH, VIRTUAL_HEIGHT - (int)FLOOR_DRAW_TOP,
                  rgb(84, 80, 90));
    const tile_span_t gravel = visible_tiles(camera_x, 1.0f, 64.0f);
    for (int index = 0; index < gravel.count; ++index)
    {
        const int tile = gravel.first + index;
        const float x = gravel.offset + (float)index * 64.0f;
        for (int stone = 0; stone < 26; ++stone)
        {
            const float sx = x + hash01(101u, tile * 31 + stone, 0) * 64.0f;
            const float sy = FLOOR_DRAW_TOP + 4.0f +
                             hash01(101u, tile * 31 + stone, 1) *
                                 ((float)VIRTUAL_HEIGHT - FLOOR_DRAW_TOP - 4.0f);
            const Color color =
                hash01(101u, tile * 31 + stone, 2) < 0.5f ? rgb(70, 66, 76) : rgb(104, 100, 110);
            DrawRectangle((int)sx, (int)sy, 2, 1, color);
        }
        DrawLine((int)x, (int)FLOOR_DRAW_TOP + 2, (int)(x - 30.0f), VIRTUAL_HEIGHT,
                 rgb(60, 56, 64));
    }
}

/* ========================================================================== */
/* Foreground                                                                 */
/* ========================================================================== */

void background_draw_foreground(const stage_theme_t theme, const float camera_x, const float time)
{
    (void)time;
    const tile_span_t span = visible_tiles(camera_x, 1.35f, 560.0f);
    for (int index = 0; index < span.count; ++index)
    {
        const int tile = span.first + index;
        if (hash01(111u + (unsigned int)theme, tile, 0) < 0.45f)
        {
            continue;
        }
        const float x = span.offset + (float)index * 560.0f + 200.0f;
        switch (theme)
        {
        case STAGE_THEME_DOCKS:
            DrawRectangle((int)x, 300, 16, 60, rgb(60, 40, 30));
            DrawRectangle((int)x + 2, 300, 4, 60, rgb(84, 58, 44));
            DrawRectangle((int)x - 2, 318, 20, 4, rgb(190, 170, 120));
            break;
        case STAGE_THEME_MARKET:
            DrawRectangle((int)x, 250, 6, 110, rgb(30, 26, 36));
            DrawRectangle((int)x - 10, 250, 26, 8, rgb(30, 26, 36));
            DrawCircle((int)x + 3, 262, 5.0f, with_alpha(rgb(255, 210, 120), 180));
            break;
        case STAGE_THEME_ROOFTOPS:
        default:
            DrawRectangle((int)x, 318, 30, 42, rgb(70, 74, 86));
            DrawRectangle((int)x - 4, 312, 38, 8, rgb(96, 100, 112));
            DrawRectangle((int)x + 6, 300, 8, 14, rgb(96, 100, 112));
            break;
        }
    }
}

void background_draw(const stage_theme_t theme, const float camera_x, const float time)
{
    switch (theme)
    {
    case STAGE_THEME_MARKET:
        draw_market(camera_x, time);
        break;
    case STAGE_THEME_ROOFTOPS:
        draw_rooftops(camera_x, time);
        break;
    case STAGE_THEME_DOCKS:
    default:
        draw_docks(camera_x, time);
        break;
    }
}
