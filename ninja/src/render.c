/*
 * render.c
 * ----------------------------------------------------------------------------
 * World renderer (see render.h).
 * ----------------------------------------------------------------------------
 */

#include "render.h"

#include <math.h>
#include <stdio.h>

#include "petelib_text.h"

#include "background.h"
#include "game.h"
#include "guard.h"
#include "level.h"
#include "movement.h"
#include "particles.h"
#include "player.h"

#define PI_F 3.14159265f
#define CONE_RAYS 16

static const Color COLOR_SUIT =
{
    52, 58, 104, 255
}
;
static const Color COLOR_SUIT_DARK =
{
    28, 30, 56, 255
}
;
static const Color COLOR_SKIN =
{
    236, 210, 184, 255
}
;
static const Color COLOR_SCARF =
{
    214, 52, 64, 255
}
;
static const Color COLOR_SCARF_DARK =
{
    150, 30, 46, 255
}
;
static const Color COLOR_INK =
{
    12, 10, 22, 255
}
;
static const Color COLOR_STEEL =
{
    186, 192, 206, 255
}
;
static const Color COLOR_STEEL_DARK =
{
    92, 96, 112, 255
}
;
static const Color COLOR_WOOD =
{
    132, 92, 58, 255
}
;
static const Color COLOR_WOOD_LIGHT =
{
    176, 128, 82, 255
}
;
static const Color COLOR_WOOD_DARK =
{
    70, 46, 30, 255
}
;
static const Color COLOR_ROPE =
{
    150, 118, 80, 255
}
;

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

static Color with_alpha(const Color color, const float alpha)
{
    Color result = color;
    const float clamped = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
    result.a = (unsigned char)((float)color.a * clamped);
    return result;
}

static Color shade(const Color color, const float factor)
{
    Color result = color;
    result.r = (unsigned char)fminf(255.0f, (float)color.r * factor);
    result.g = (unsigned char)fminf(255.0f, (float)color.g * factor);
    result.b = (unsigned char)fminf(255.0f, (float)color.b * factor);
    return result;
}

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

static void capsule(const Vector2 a, const Vector2 b, const float thickness, const Color color)
{
    DrawLineEx(a, b, thickness, color);
    DrawCircleV(a, thickness * 0.5f, color);
    DrawCircleV(b, thickness * 0.5f, color);
}

static float tile_px(const int tile)
{
    return (float)(tile * TILE_SIZE);
}

/* ========================================================================== */
/* Static tiles (cached)                                                      */
/* ========================================================================== */

static bool blocks(const level_state_t *const level, const int tile_x, const int tile_y)
{
    const tile_type_t type = level_tile(level, tile_x, tile_y);
    return type == TILE_SOLID || type == TILE_TRAP || type == TILE_DRUM || type == TILE_CRUMBLE;
}

static void draw_wall_tile(const level_state_t *const level, const theme_t *const theme,
                           const int tile_x, const int tile_y)
{
    const float x = tile_px(tile_x);
    const float y = tile_px(tile_y);
    const float size = (float)TILE_SIZE;
    const bool open_up = !blocks(level, tile_x, tile_y - 1);
    const bool open_down = !blocks(level, tile_x, tile_y + 1);
    const bool open_left = !blocks(level, tile_x - 1, tile_y);
    const bool open_right = !blocks(level, tile_x + 1, tile_y);
    const bool interior = !open_up && !open_down && !open_left && !open_right;

    const Color face = interior ? theme->tile_inner : theme->tile_face;
    DrawRectangleRec((Rectangle)
    {
        x, y, size, size
    }
    , face);

    /* Stone courses with staggered joints. */
    const Color mortar = shade(face, 0.78f);
    DrawRectangleRec((Rectangle)
    {
        x, y + 15.0f, size, 1.0f
    }
    , mortar);
    DrawRectangleRec((Rectangle)
    {
        x, y + 31.0f, size, 1.0f
    }
    , mortar);
    const float joint_top = ((tile_x + tile_y) % 2 == 0) ? 8.0f : 24.0f;
    const float joint_bottom = ((tile_x + tile_y) % 2 == 0) ? 24.0f : 8.0f;
    DrawRectangleRec((Rectangle)
    {
        x + joint_top, y, 1.0f, 15.0f
    }
    , mortar);
    DrawRectangleRec((Rectangle)
    {
        x + joint_bottom, y + 16.0f, 1.0f, 15.0f
    }
    , mortar);

    if (open_left)
    {
        DrawRectangleRec((Rectangle)
        {
            x, y, 2.0f, size
        }
        , theme->tile_edge);
    }
    if (open_right)
    {
        DrawRectangleRec((Rectangle)
        {
            x + size - 2.0f, y, 2.0f, size
        }
        , theme->tile_edge);
    }
    if (open_down)
    {
        DrawRectangleRec((Rectangle)
        {
            x, y + size - 3.0f, size, 3.0f
        }
        , theme->tile_edge);
    }
    if (open_up)
    {
        /* A row of curved roof tiles along every exposed top. */
        DrawRectangleRec((Rectangle)
        {
            x, y, size, 7.0f
        }
        , theme->tile_cap);
        for (int scallop = 0; scallop < 4; ++scallop)
        {
            DrawCircleV((Vector2)
            {
                x + 4.0f + (float)scallop * 8.0f, y + 7.0f
            }
            , 4.0f,
                        theme->tile_cap);
            DrawRectangleRec((Rectangle)
            {
                x + 7.5f + (float)scallop * 8.0f, y + 2.0f, 1.0f, 8.0f
            }
            ,
                             shade(theme->tile_cap, 0.7f));
        }
        DrawRectangleRec((Rectangle)
        {
            x, y, size, 2.0f
        }
        , shade(theme->tile_cap, 1.35f));
    }
}

static void draw_beam_tile(const level_state_t *const level, const int tile_x, const int tile_y)
{
    const float x = tile_px(tile_x);
    const float y = tile_px(tile_y);
    const float size = (float)TILE_SIZE;
    DrawRectangleRec((Rectangle)
    {
        x, y, size, 9.0f
    }
    , COLOR_WOOD);
    DrawRectangleRec((Rectangle)
    {
        x, y, size, 2.0f
    }
    , COLOR_WOOD_LIGHT);
    DrawRectangleRec((Rectangle)
    {
        x, y + 8.0f, size, 1.0f
    }
    , COLOR_WOOD_DARK);
    DrawRectangleRec((Rectangle)
    {
        x + 3.0f, y + 4.0f, 10.0f, 1.0f
    }
    , COLOR_WOOD_DARK);
    DrawRectangleRec((Rectangle)
    {
        x + 18.0f, y + 5.0f, 9.0f, 1.0f
    }
    , COLOR_WOOD_DARK);
    if (!level_tile_is_one_way(level, tile_x - 1, tile_y))
    {
        DrawRectangleRec((Rectangle)
        {
            x + 2.0f, y + 9.0f, 3.0f, 5.0f
        }
        , COLOR_WOOD_DARK);
    }
    if (!level_tile_is_one_way(level, tile_x + 1, tile_y))
    {
        DrawRectangleRec((Rectangle)
        {
            x + size - 5.0f, y + 9.0f, 3.0f, 5.0f
        }
        , COLOR_WOOD_DARK);
    }
}

/* Maps a spike's local frame (u along its base, v up from the base) into
 * the world for any of the four directions. */
static Vector2 spike_point(const int tile_x, const int tile_y, const direction_t direction,
                           const float u, const float v)
{
    const float x = tile_px(tile_x);
    const float y = tile_px(tile_y);
    const float size = (float)TILE_SIZE;
    switch (direction)
    {
    case DIRECTION_DOWN:
        return (Vector2)
        {
            x + u, y + v
        }
        ;
    case DIRECTION_RIGHT:
        return (Vector2)
        {
            x + v, y + u
        }
        ;
    case DIRECTION_LEFT:
        return (Vector2)
        {
            x + size - v, y + u
        }
        ;
    case DIRECTION_UP:
    default:
        return (Vector2)
        {
            x + u, y + size - v
        }
        ;
    }
}

static void draw_spike_tile(const level_state_t *const level, const int tile_x, const int tile_y)
{
    const direction_t direction = (direction_t)level->tile_dir[tile_y][tile_x];
    for (int spike = 0; spike < 4; ++spike)
    {
        const float u = (float)spike * 8.0f;
        const Vector2 left = spike_point(tile_x, tile_y, direction, u + 0.5f, 0.0f);
        const Vector2 right = spike_point(tile_x, tile_y, direction, u + 7.5f, 0.0f);
        const Vector2 tip = spike_point(tile_x, tile_y, direction, u + 4.0f, 14.0f);
        const Vector2 middle = spike_point(tile_x, tile_y, direction, u + 4.0f, 0.0f);
        fill_triangle(left, middle, tip, COLOR_STEEL);
        fill_triangle(middle, right, tip, COLOR_STEEL_DARK);
    }
    const Vector2 base_a = spike_point(tile_x, tile_y, direction, 0.0f, 0.0f);
    const Vector2 base_b = spike_point(tile_x, tile_y, direction, (float)TILE_SIZE, 2.0f);
    DrawRectangleRec((Rectangle)
    {
        fminf(base_a.x, base_b.x), fminf(base_a.y, base_b.y),
                                  fmaxf(fabsf(base_b.x - base_a.x), 2.0f),
                                  fmaxf(fabsf(base_b.y - base_a.y), 2.0f)
                                  }
                                  ,
                     COLOR_STEEL_DARK);
}

static void draw_trap_face(const level_state_t *const level, const int tile_x, const int tile_y)
{
    const float x = tile_px(tile_x);
    const float y = tile_px(tile_y);
    DrawRectangleRec((Rectangle)
    {
        x + 4.0f, y + 4.0f, 24.0f, 24.0f
    }
    , (Color)
    {
        46, 40, 40, 255
    }
    );
    DrawRectangleLinesEx((Rectangle)
    {
        x + 4.0f, y + 4.0f, 24.0f, 24.0f
    }
    , 2.0f,
                         (Color)
                         {
                             120, 104, 84, 255
                         }
                         );
    const direction_t direction = (direction_t)level->tile_dir[tile_y][tile_x];
    Rectangle slit =
    {
        x + 12.0f, y + 12.0f, 8.0f, 8.0f
    }
    ;
    switch (direction)
    {
    case DIRECTION_RIGHT:
        slit = (Rectangle)
        {
            x + 22.0f, y + 13.0f, 10.0f, 6.0f
        }
        ;
        break;
    case DIRECTION_LEFT:
        slit = (Rectangle)
        {
            x, y + 13.0f, 10.0f, 6.0f
        }
        ;
        break;
    case DIRECTION_DOWN:
        slit = (Rectangle)
        {
            x + 13.0f, y + 22.0f, 6.0f, 10.0f
        }
        ;
        break;
    case DIRECTION_UP:
    default:
        slit = (Rectangle)
        {
            x + 13.0f, y, 6.0f, 10.0f
        }
        ;
        break;
    }
    DrawRectangleRec(slit, COLOR_INK);
}

static void rebuild_tile_cache(game_t *const game)
{
    const level_state_t *const level = &game->level;
    const theme_t *const theme = background_theme(level->district);
    BeginTextureMode(game->render.tile_cache);
    ClearBackground(BLANK);
    for (int tile_y = 0; tile_y < GRID_HEIGHT; ++tile_y)
    {
        for (int tile_x = 0; tile_x < GRID_WIDTH; ++tile_x)
        {
            switch (level_tile(level, tile_x, tile_y))
            {
            case TILE_SOLID:
                draw_wall_tile(level, theme, tile_x, tile_y);
                break;
            case TILE_TRAP:
                draw_wall_tile(level, theme, tile_x, tile_y);
                draw_trap_face(level, tile_x, tile_y);
                break;
            case TILE_ONE_WAY:
                draw_beam_tile(level, tile_x, tile_y);
                break;
            case TILE_SPIKES:
                draw_spike_tile(level, tile_x, tile_y);
                break;
            default:
                break;
            }
        }
    }
    EndTextureMode();
    game->level.tiles_dirty = false;
}

/* ========================================================================== */
/* Live tiles                                                                 */
/* ========================================================================== */

static void draw_crumble_tile(const game_t *const game, const int tile_x, const int tile_y)
{
    const level_state_t *const level = &game->level;
    const crumble_state_t state = (crumble_state_t)level->crumble[tile_y][tile_x];
    const float timer = level->tile_timer[tile_y][tile_x];
    float x = tile_px(tile_x);
    const float y = tile_px(tile_y);
    const float size = (float)TILE_SIZE;
    const Color clay =
    {
        168, 140, 112, 255
    }
    ;
    const Color crack =
    {
        70, 52, 40, 255
    }
    ;

    if (state == CRUMBLE_GONE)
    {
        const float ready = 1.0f - timer / CRUMBLE_RESPAWN_SECONDS;
        DrawRectangleLinesEx((Rectangle)
        {
            x + 2.0f, y + 2.0f, size - 4.0f, size - 4.0f
        }
        , 1.0f,
                             with_alpha(clay, 0.15f + 0.35f * ready));
        return;
    }
    if (state == CRUMBLE_CRACKING)
    {
        x += sinf(game->time * 70.0f + (float)tile_x) * 1.5f;
    }
    DrawRectangleRec((Rectangle)
    {
        x, y, size, size
    }
    , clay);
    DrawRectangleRec((Rectangle)
    {
        x, y, size, 3.0f
    }
    , shade(clay, 1.2f));
    DrawRectangleRec((Rectangle)
    {
        x, y + size - 3.0f, size, 3.0f
    }
    , shade(clay, 0.7f));
    DrawLineEx((Vector2)
    {
        x + 6.0f, y + 3.0f
    }
    , (Vector2)
    {
        x + 13.0f, y + 15.0f
    }
    , 1.5f, crack);
    DrawLineEx((Vector2)
    {
        x + 13.0f, y + 15.0f
    }
    , (Vector2)
    {
        x + 9.0f, y + 27.0f
    }
    , 1.5f, crack);
    DrawLineEx((Vector2)
    {
        x + 13.0f, y + 15.0f
    }
    , (Vector2)
    {
        x + 25.0f, y + 20.0f
    }
    , 1.5f, crack);
    if (state == CRUMBLE_CRACKING)
    {
        const float progress = 1.0f - timer / CRUMBLE_DELAY_SECONDS;
        DrawLineEx((Vector2)
        {
            x + 20.0f, y + 3.0f
        }
        , (Vector2)
        {
            x + 25.0f, y + 20.0f
        }
        , 2.0f,
                   crack);
        DrawRectangleRec((Rectangle)
        {
            x, y, size, size
        }
        , with_alpha(BLACK, 0.25f * progress));
    }
}

static void draw_drum_tile(const level_state_t *const level, const int tile_x, const int tile_y)
{
    const float x = tile_px(tile_x);
    const float y = tile_px(tile_y);
    const float bump = level->tile_timer[tile_y][tile_x];
    const float sink = bump * 4.0f;
    const Color lacquer =
    {
        176, 42, 44, 255
    }
    ;
    DrawRectangleRounded((Rectangle)
    {
        x + 1.0f, y + 6.0f + sink, 30.0f, 26.0f - sink
    }
    , 0.35f, 6,
                         lacquer);
    DrawRectangleRec((Rectangle)
    {
        x + 3.0f, y + 15.0f + sink * 0.5f, 26.0f, 3.0f
    }
    ,
                     shade(lacquer, 0.65f));
    for (int stud = 0; stud < 5; ++stud)
    {
        DrawCircleV((Vector2)
        {
            x + 5.0f + (float)stud * 5.5f, y + 9.0f + sink
        }
        , 1.3f,
                    (Color)
                    {
                        230, 200, 120, 255
                    }
                    );
        DrawCircleV((Vector2)
        {
            x + 5.0f + (float)stud * 5.5f, y + 28.0f
        }
        , 1.3f,
                    (Color)
                    {
                        230, 200, 120, 255
                    }
                    );
    }
    DrawRectangleRounded((Rectangle)
    {
        x, y + 2.0f + sink, 32.0f, 7.0f
    }
    , 0.8f, 6,
                         (Color)
                         {
                             232, 214, 176, 255
                         }
                         );
    DrawRectangleRounded((Rectangle)
    {
        x + 11.0f, y + 3.5f + sink, 10.0f, 4.0f
    }
    , 0.9f, 6,
                         (Color)
                         {
                             196, 60, 50, 255
                         }
                         );
}

static void draw_live_tiles(const game_t *const game)
{
    const level_state_t *const level = &game->level;
    for (int tile_y = 0; tile_y < GRID_HEIGHT; ++tile_y)
    {
        for (int tile_x = 0; tile_x < GRID_WIDTH; ++tile_x)
        {
            const tile_type_t type = level_tile(level, tile_x, tile_y);
            if (type == TILE_CRUMBLE)
            {
                draw_crumble_tile(game, tile_x, tile_y);
            }
            else if (type == TILE_DRUM)
            {
                draw_drum_tile(level, tile_x, tile_y);
            }
        }
    }
    for (int trap = 0; trap < level->trap_count; ++trap)
    {
        const float charge = level_trap_charge(level, trap);
        const Vector2 eye =
        {
            tile_px(level->traps[trap].tile_x) + 16.0f,
                              tile_px(level->traps[trap].tile_y) + 16.0f
                              }
                              ;
        DrawCircleV(eye, 3.5f, with_alpha((Color)
        {
            255, 70, 50, 255
        }
        , 0.35f + 0.65f * charge));
    }
}

/* ========================================================================== */
/* Static objects                                                             */
/* ========================================================================== */

static void draw_gate(const game_t *const game, const entity_t *const gate)
{
    const level_state_t *const level = &game->level;
    const theme_t *const theme = background_theme(level->district);
    const float cx = gate->x;
    const float cy = gate->y;
    const Vector2 hole =
    {
        cx, cy + 5.0f
    }
    ;
    const float radius = 21.0f;

    DrawRectangleRec((Rectangle)
    {
        cx - 27.0f, cy - 32.0f, 54.0f, 64.0f
    }
    ,
                     shade(theme->tile_face, 0.9f));
    DrawRectangleLinesEx((Rectangle)
    {
        cx - 27.0f, cy - 32.0f, 54.0f, 64.0f
    }
    , 2.0f,
                         theme->tile_edge);
    DrawRectangleRec((Rectangle)
    {
        cx - 31.0f, cy - 39.0f, 62.0f, 8.0f
    }
    , theme->tile_cap);
    for (int scallop = 0; scallop < 8; ++scallop)
    {
        DrawCircleV((Vector2)
        {
            cx - 27.0f + (float)scallop * 7.8f, cy - 31.0f
        }
        , 3.5f,
                    theme->tile_cap);
    }
    DrawRing(hole, radius, radius + 4.0f, 0.0f, 360.0f, 40, theme->tile_edge);

    if (level->gate_open)
    {
        const float open = fminf(1.0f, level->gate_open_time * 2.0f);
        DrawCircleV(hole, radius, with_alpha((Color)
        {
            214, 230, 255, 255
        }
        , 0.35f + 0.6f * open));
        for (int ray = 0; ray < 6; ++ray)
        {
            const float angle = game->time * 0.6f + (float)ray * (PI_F / 3.0f);
            const Vector2 tip =
            {
                hole.x + cosf(angle) * radius * 0.9f,
                                  hole.y + sinf(angle) * radius * 0.9f
                                  }
                                  ;
            DrawLineEx(hole, tip, 3.0f, with_alpha(WHITE, 0.35f * open));
        }
        DrawCircleV(hole, radius * 0.45f, with_alpha(WHITE, 0.8f * open));
    }
    else
    {
        DrawCircleV(hole, radius, (Color)
        {
            120, 110, 96, 255
        }
        );
        for (int bar = -2; bar <= 2; ++bar)
        {
            const float offset = (float)bar * 7.0f;
            const float half = sqrtf(fmaxf(0.0f, radius * radius - offset * offset));
            DrawLineEx((Vector2)
            {
                hole.x + offset, hole.y - half
            }
            ,
                       (Vector2)
                       {
                           hole.x + offset, hole.y + half
                       }
                       , 2.0f, COLOR_WOOD_DARK);
            DrawLineEx((Vector2)
            {
                hole.x - half, hole.y + offset
            }
            ,
                       (Vector2)
                       {
                           hole.x + half, hole.y + offset
                       }
                       , 2.0f, COLOR_WOOD_DARK);
        }
        /* Unlit lantern count on a little talisman. */
        char label[8];
        snprintf(label, sizeof(label), "%d", level->lantern_total - level->lanterns_lit);
        DrawRectangleRec((Rectangle)
        {
            cx - 7.0f, cy - 26.0f, 14.0f, 18.0f
        }
        ,
                         (Color)
                         {
                             236, 220, 180, 255
                         }
                         );
        DrawRectangleLinesEx((Rectangle)
        {
            cx - 7.0f, cy - 26.0f, 14.0f, 18.0f
        }
        , 1.0f,
                             COLOR_SCARF_DARK);
        DrawText(label, (int)(cx - (float)MeasureText(label, 10) * 0.5f), (int)(cy - 22.0f), 10,
                 COLOR_SCARF_DARK);
    }
}

/* Rope rings hang from a short chain when there is a ceiling close above. */
static void draw_anchors(const game_t *const game, const entity_t *const player)
{
    const level_state_t *const level = &game->level;
    int target = -1;
    if (player != NULL && player->player_state == PLAYER_STATE_ALIVE && player->hook_anchor < 0)
    {
        target = movement_find_anchor(level, (Vector2)
        {
            player->x, player->y
        }
        );
    }
    for (int index = 0; index < level->anchor_count; ++index)
    {
        const Vector2 ring = level->anchors[index];
        const float ceiling =
            level_raycast(level, ring, (Vector2)
            {
                0.0f, -1.0f
            }
            , 3.0f * TILE_SIZE);
        if (ceiling < 3.0f * TILE_SIZE)
        {
            for (float link = 10.0f; link < ceiling; link += 6.0f)
            {
                DrawRing((Vector2)
                {
                    ring.x, ring.y - link
                }
                , 1.0f, 2.5f, 0.0f, 360.0f, 10,
                         COLOR_STEEL_DARK);
            }
        }
        else
        {
            DrawRectangleRec((Rectangle)
            {
                ring.x - 5.0f, ring.y - 12.0f, 10.0f, 4.0f
            }
            ,
                             COLOR_STEEL_DARK);
        }
        DrawRing(ring, 5.5f, 8.5f, 0.0f, 360.0f, 24, COLOR_STEEL_DARK);
        DrawRing(ring, 5.5f, 7.0f, 200.0f, 320.0f, 12, COLOR_STEEL);
        if (index == target)
        {
            const float pulse = 0.5f + 0.5f * sinf(game->time * 10.0f);
            DrawRing(ring, 10.0f, 12.0f + pulse * 2.0f, 0.0f, 360.0f, 24,
                     with_alpha((Color)
                     {
                         255, 220, 140, 255
                     }
                     , 0.7f));
            const Vector2 hand = player_hand(player);
            const float dx = ring.x - hand.x;
            const float dy = ring.y - hand.y;
            const float length = sqrtf(dx * dx + dy * dy);
            for (float t = 12.0f; t < length - 12.0f; t += 10.0f)
            {
                DrawCircleV((Vector2)
                {
                    hand.x + dx / length * t, hand.y + dy / length * t
                }
                , 1.2f,
                            with_alpha((Color)
                            {
                                255, 220, 140, 255
                            }
                            , 0.5f));
            }
        }
    }
}

static void draw_blade_track(const entity_t *const blade)
{
    const Color track =
    {
        20, 16, 28, 140
    }
    ;
    if (blade->axis_vertical)
    {
        for (float y = blade->travel_min; y <= blade->travel_max; y += 8.0f)
        {
            DrawRectangleRec((Rectangle)
            {
                blade->x - 1.5f, y, 3.0f, 4.0f
            }
            , track);
        }
    }
    else
    {
        for (float x = blade->travel_min; x <= blade->travel_max; x += 8.0f)
        {
            DrawRectangleRec((Rectangle)
            {
                x, blade->y - 1.5f, 4.0f, 3.0f
            }
            , track);
        }
    }
}

/* ========================================================================== */
/* Objects                                                                    */
/* ========================================================================== */

static void draw_lantern(const game_t *const game, const entity_t *const lantern)
{
    const bool lit = entity_has_flag(lantern, ENTITY_FLAG_COLLECTED);
    const float sway = sinf(lantern->anim_time * 1.7f) * 2.5f;
    const float top_of_tile = floorf(lantern->y / (float)TILE_SIZE) * (float)TILE_SIZE;
    const Vector2 center =
    {
        lantern->x + sway, lantern->y
    }
    ;
    DrawLineEx((Vector2)
    {
        lantern->x, top_of_tile
    }
    , (Vector2)
    {
        center.x, center.y - 11.0f
    }
    , 1.0f,
               COLOR_INK);

    Color paper;
    if (lit)
    {
        const float flicker = 0.9f + 0.1f * sinf(game->time * 23.0f + lantern->anim_time * 3.0f);
        paper = shade((Color)
        {
            255, 176, 88, 255
        }
        , flicker);
    }
    else
    {
        paper = (Color)
        {
            120, 104, 112, 255
        }
        ;
    }
    DrawEllipse((int)center.x, (int)center.y, 9.0f, 11.0f, paper);
    if (lit)
    {
        DrawEllipse((int)center.x, (int)center.y, 5.0f, 8.0f, (Color)
        {
            255, 236, 170, 255
        }
        );
    }
    const Color rib = lit ? (Color)
    {
        200, 90, 40, 255
    }
    : (Color)
    {
        70, 60, 70, 255
    }
    ;
    for (int band = -1; band <= 1; ++band)
    {
        const float y = center.y + (float)band * 5.0f;
        const float half =
            9.0f *
            sqrtf(fmaxf(0.0f, 1.0f - ((float)band * 5.0f / 11.0f) * ((float)band * 5.0f / 11.0f)));
        DrawLineEx((Vector2)
        {
            center.x - half, y
        }
        , (Vector2)
        {
            center.x + half, y
        }
        , 1.0f, rib);
    }
    DrawRectangleRec((Rectangle)
    {
        center.x - 5.0f, center.y - 13.0f, 10.0f, 3.0f
    }
    , COLOR_INK);
    DrawRectangleRec((Rectangle)
    {
        center.x - 5.0f, center.y + 10.0f, 10.0f, 3.0f
    }
    , COLOR_INK);
    if (!lit)
    {
        /* Gentle pulse so unlit lanterns read as "go here". */
        const float pulse = 0.5f + 0.5f * sinf(game->time * 4.0f + lantern->anim_time);
        DrawRing(center, 14.0f, 15.5f, 0.0f, 360.0f, 24,
                 with_alpha((Color)
                 {
                     255, 210, 150, 255
                 }
                 , 0.15f + 0.25f * pulse));
    }
}

static void draw_charm(const entity_t *const charm)
{
    if (entity_has_flag(charm, ENTITY_FLAG_COLLECTED))
    {
        return;
    }
    const float bob = sinf(charm->anim_time * 2.4f) * 2.5f;
    const float spin = fabsf(cosf(charm->anim_time * 2.8f));
    const Vector2 center =
    {
        charm->x, charm->y + bob
    }
    ;
    const float width = 8.0f * (0.25f + 0.75f * spin);
    const Color jade =
    {
        92, 204, 150, 255
    }
    ;
    DrawEllipse((int)center.x, (int)center.y, width + 1.5f, 9.5f, (Color)
    {
        20, 70, 52, 255
    }
    );
    DrawEllipse((int)center.x, (int)center.y, width, 8.0f, jade);
    DrawEllipse((int)(center.x - width * 0.3f), (int)(center.y - 3.0f), width * 0.35f, 2.0f,
                (Color)
                {
                    200, 255, 225, 255
                }
                );
    DrawRectangleRec((Rectangle)
    {
        center.x - width * 0.25f, center.y - 2.0f, width * 0.5f, 4.0f
    }
    ,
                     (Color)
                     {
                         20, 70, 52, 255
                     }
                     );
}

static void draw_sight_cone(const game_t *const game, const entity_t *const guard)
{
    if (entity_has_flag(guard, ENTITY_FLAG_KNOCKED_OUT))
    {
        return;
    }
    const level_state_t *const level = &game->level;
    const Vector2 eye = guard_eye(guard);
    const float base = guard->facing > 0 ? 0.0f : PI_F;
    const Color color =
        guard->ai_alerted ? (Color)
        {
            255, 90, 70, 60
        }
        : (Color)
        {
            255, 230, 150, 38
        }
        ;
    Vector2 previous = eye;
    for (int ray = 0; ray <= CONE_RAYS; ++ray)
    {
        const float t = (float)ray / (float)CONE_RAYS;
        const float angle = base + (t * 2.0f - 1.0f) * GUARD_VIEW_HALF_ANGLE;
        const Vector2 direction =
        {
            cosf(angle), sinf(angle)
        }
        ;
        const float distance = level_raycast(level, eye, direction, GUARD_VIEW_DISTANCE);
        const Vector2 end =
        {
            eye.x + direction.x * distance, eye.y + direction.y * distance
        }
        ;
        if (ray > 0)
        {
            fill_triangle(eye, previous, end, color);
        }
        previous = end;
    }
}

static void draw_bubble(const Vector2 above, const char *const text, const Color ink)
{
    DrawRectangleRounded((Rectangle)
    {
        above.x - 8.0f, above.y - 20.0f, 16.0f, 18.0f
    }
    , 0.5f, 6,
                         (Color)
                         {
                             250, 246, 236, 255
                         }
                         );
    fill_triangle((Vector2)
    {
        above.x - 3.0f, above.y - 3.0f
    }
    ,
                  (Vector2)
                  {
                      above.x + 3.0f, above.y - 3.0f
                  }
                  , (Vector2)
                  {
                      above.x, above.y + 2.0f
                  }
                  ,
                  (Color)
                  {
                      250, 246, 236, 255
                  }
                  );
    DrawText(text, (int)(above.x - (float)MeasureText(text, 20) * 0.5f), (int)(above.y - 19.0f), 20,
             ink);
}

static void draw_guard(const game_t *const game, const entity_t *const guard)
{
    const Color tunic =
    {
        86, 70, 52, 255
    }
    ;
    const Color tunic_dark =
    {
        52, 40, 30, 255
    }
    ;
    const Color straw =
    {
        204, 172, 104, 255
    }
    ;
    const float facing = (float)guard->facing;
    const float feet = guard->y + guard->half_height;

    if (entity_has_flag(guard, ENTITY_FLAG_KNOCKED_OUT))
    {
        /* Flat on the floor, hat rolled away, stars circling. */
        DrawRectangleRounded((Rectangle)
        {
            guard->x - 15.0f, feet - 9.0f, 26.0f, 9.0f
        }
        , 0.6f, 6,
                             tunic);
        DrawCircleV((Vector2)
        {
            guard->x + 14.0f, feet - 5.0f
        }
        , 5.0f, COLOR_SKIN);
        fill_triangle((Vector2)
        {
            guard->x - 30.0f, feet
        }
        , (Vector2)
        {
            guard->x - 16.0f, feet
        }
        ,
                      (Vector2)
                      {
                          guard->x - 23.0f, feet - 7.0f
                      }
                      , straw);
        for (int star = 0; star < 3; ++star)
        {
            const float angle = game->time * 4.0f + (float)star * (2.0f * PI_F / 3.0f);
            DrawCircleV((Vector2)
            {
                guard->x + 14.0f + cosf(angle) * 9.0f,
                                   feet - 15.0f + sinf(angle) * 3.0f
                                   }
                                   ,
                        2.0f, (Color)
                        {
                            255, 236, 150, 255
                        }
                        );
        }
        return;
    }

    const bool walking = fabsf(guard->vx) > 1.0f;
    const float stride = walking ? sinf(guard->anim_time * 9.0f) * 5.0f : 0.0f;
    const Vector2 hip =
    {
        guard->x, feet - 11.0f
    }
    ;
    capsule(hip, (Vector2)
    {
        guard->x + stride, feet - 1.0f
    }
    , 4.0f, tunic_dark);
    capsule(hip, (Vector2)
    {
        guard->x - stride, feet - 1.0f
    }
    , 4.0f, tunic_dark);

    const Vector2 neck =
    {
        guard->x, feet - 23.0f
    }
    ;
    fill_triangle((Vector2)
    {
        guard->x - 9.0f, feet - 9.0f
    }
    ,
                  (Vector2)
                  {
                      guard->x + 9.0f, feet - 9.0f
                  }
                  , neck, tunic);
    DrawRectangleRec((Rectangle)
    {
        guard->x - 7.0f, feet - 23.0f, 14.0f, 14.0f
    }
    , tunic);
    DrawRectangleRec((Rectangle)
    {
        guard->x - 7.0f, feet - 13.0f, 14.0f, 2.0f
    }
    , tunic_dark);

    /* Lantern pole held forward. */
    const Vector2 hand =
    {
        guard->x + facing * 9.0f, feet - 17.0f
    }
    ;
    const Vector2 pole_tip =
    {
        guard->x + facing * 17.0f, feet - 30.0f
    }
    ;
    capsule((Vector2)
    {
        guard->x, feet - 20.0f
    }
    , hand, 3.0f, tunic_dark);
    DrawLineEx(hand, pole_tip, 2.0f, COLOR_WOOD_DARK);
    DrawEllipse((int)pole_tip.x, (int)(pole_tip.y + 6.0f), 3.5f, 4.5f,
                guard->ai_alerted ? (Color)
                {
                    255, 120, 90, 255
                }
                : (Color)
                {
                    255, 220, 140, 255
                }
                );

    const Vector2 head =
    {
        guard->x + facing * 1.0f, feet - 27.0f
    }
    ;
    DrawCircleV(head, 5.0f, COLOR_SKIN);
    DrawCircleV((Vector2)
    {
        head.x + facing * 2.5f, head.y
    }
    , 1.0f, COLOR_INK);
    fill_triangle((Vector2)
    {
        head.x - 13.0f, head.y - 2.0f
    }
    ,
                  (Vector2)
                  {
                      head.x + 13.0f, head.y - 2.0f
                  }
                  , (Vector2)
                  {
                      head.x, head.y - 11.0f
                  }
                  ,
                  straw);
    DrawLineEx((Vector2)
    {
        head.x - 13.0f, head.y - 2.0f
    }
    ,
               (Vector2)
               {
                   head.x + 13.0f, head.y - 2.0f
               }
               , 1.5f, shade(straw, 0.6f));

    const Vector2 above =
    {
        head.x, head.y - 14.0f
    }
    ;
    if (guard->ai_alerted)
    {
        draw_bubble(above, "!", (Color)
        {
            210, 40, 40, 255
        }
        );
    }
    else if (guard->ai_searching)
    {
        draw_bubble(above, "?", (Color)
        {
            60, 60, 110, 255
        }
        );
    }
}

static void draw_blade(const entity_t *const blade)
{
    const Vector2 center =
    {
        blade->x, blade->y
    }
    ;
    const float spin = blade->anim_time * 14.0f;
    DrawCircleV(center, BLADE_RADIUS + 2.0f, with_alpha(COLOR_STEEL, 0.15f));
    for (int arm = 0; arm < 4; ++arm)
    {
        const float angle = spin + (float)arm * (PI_F * 0.5f);
        const Vector2 tip =
        {
            center.x + cosf(angle) * BLADE_RADIUS,
                              center.y + sinf(angle) * BLADE_RADIUS
                              }
                              ;
        const Vector2 side_a =
        {
            center.x + cosf(angle + 0.9f) * 6.0f,
                                 center.y + sinf(angle + 0.9f) * 6.0f
                                 }
                                 ;
        const Vector2 side_b =
        {
            center.x + cosf(angle - 0.5f) * 5.0f,
                                 center.y + sinf(angle - 0.5f) * 5.0f
                                 }
                                 ;
        fill_triangle(side_a, side_b, tip, COLOR_STEEL);
    }
    DrawCircleV(center, 5.5f, COLOR_STEEL_DARK);
    DrawCircleV(center, 2.5f, COLOR_SCARF);
}

static void draw_projectile(const entity_t *const projectile)
{
    const Vector2 center =
    {
        projectile->x, projectile->y
    }
    ;
    if (projectile->projectile_type == PROJECTILE_ARROW)
    {
        const float length =
            sqrtf(projectile->vx * projectile->vx + projectile->vy * projectile->vy);
        const Vector2 direction =
            length > 0.0f ? (Vector2)
            {
                projectile->vx / length, projectile->vy / length
            }
                          : (Vector2)
                          {
                              1.0f, 0.0f
                          }
                          ;
        const Vector2 tail =
        {
            center.x - direction.x * 12.0f, center.y - direction.y * 12.0f
        }
        ;
        const Vector2 tip =
        {
            center.x + direction.x * 12.0f, center.y + direction.y * 12.0f
        }
        ;
        DrawLineEx(tail, tip, 2.0f, COLOR_WOOD_LIGHT);
        const Vector2 normal =
        {
            -direction.y, direction.x
        }
        ;
        fill_triangle((Vector2)
        {
            tip.x + direction.x * 4.0f, tip.y + direction.y * 4.0f
        }
        ,
                      (Vector2)
                      {
                          tip.x + normal.x * 3.5f, tip.y + normal.y * 3.5f
                      }
                      ,
                      (Vector2)
                      {
                          tip.x - normal.x * 3.5f, tip.y - normal.y * 3.5f
                      }
                      , COLOR_STEEL);
        DrawLineEx(tail,
                   (Vector2)
                   {
                       tail.x + direction.x * 5.0f + normal.x * 3.0f,
                              tail.y + direction.y * 5.0f + normal.y * 3.0f
                              }
                              ,
                   2.0f, (Color)
                   {
                       230, 230, 230, 255
                   }
                   );
        DrawLineEx(tail,
                   (Vector2)
                   {
                       tail.x + direction.x * 5.0f - normal.x * 3.0f,
                              tail.y + direction.y * 5.0f - normal.y * 3.0f
                              }
                              ,
                   2.0f, (Color)
                   {
                       230, 230, 230, 255
                   }
                   );
    }
    else
    {
        for (int arm = 0; arm < 4; ++arm)
        {
            const float angle = projectile->angle + (float)arm * (PI_F * 0.5f);
            const Vector2 tip =
            {
                center.x + cosf(angle) * 7.0f, center.y + sinf(angle) * 7.0f
            }
            ;
            const Vector2 side =
            {
                center.x + cosf(angle + 0.8f) * 3.0f,
                                   center.y + sinf(angle + 0.8f) * 3.0f
                                   }
                                   ;
            fill_triangle(center, side, tip, COLOR_STEEL);
        }
        DrawCircleV(center, 1.8f, COLOR_INK);
    }
}

/* ========================================================================== */
/* The courier                                                                */
/* ========================================================================== */

typedef struct pose_s
{
    Vector2 foot_back;
    Vector2 foot_front;
    Vector2 knee_back;
    Vector2 knee_front;
    Vector2 hand_back;
    Vector2 hand_front;
    float lean;   /* neck shift forward, px                        */
    float crouch; /* hip drop, px                                  */
}
pose_t;

/* Local frame: x forward (by facing), y up from the feet. */
static pose_t pick_pose(const entity_t *const player)
{
    pose_t pose =
    {
        {
            -3.5f, 0.0f
        }
        ,
        {
            3.5f, 0.0f
        }
        ,
        {
            -3.0f, 5.0f
        }
        ,
        {
            3.5f, 5.0f
        }
        ,
        {
            -6.0f, 9.0f
        }
        ,
        {
            6.0f, 9.0f
        }
        ,
        0.0f,
        0.0f,
    }
    ;
    const float speed = fabsf(player->vx);

    if (player->hook_anchor >= 0)
    {
        pose.hand_back = (Vector2)
        {
            1.0f, 26.0f
        }
        ;
        pose.hand_front = (Vector2)
        {
            3.0f, 26.0f
        }
        ;
        pose.foot_back = (Vector2)
        {
            -4.0f, 1.0f
        }
        ;
        pose.foot_front = (Vector2)
        {
            2.0f, -1.0f
        }
        ;
        pose.knee_back = (Vector2)
        {
            -1.0f, 5.0f
        }
        ;
        pose.knee_front = (Vector2)
        {
            5.0f, 5.0f
        }
        ;
        return pose;
    }
    if (!player->on_ground && player->wall_side != 0 && player->vy > 0.0f)
    {
        /* Back to the camera, palm on the wall. */
        pose.hand_front = (Vector2)
        {
            9.0f, 17.0f
        }
        ;
        pose.hand_back = (Vector2)
        {
            8.0f, 9.0f
        }
        ;
        pose.foot_front = (Vector2)
        {
            8.0f, 2.0f
        }
        ;
        pose.foot_back = (Vector2)
        {
            2.0f, 0.0f
        }
        ;
        pose.knee_front = (Vector2)
        {
            8.0f, 7.0f
        }
        ;
        pose.knee_back = (Vector2)
        {
            1.0f, 5.0f
        }
        ;
        return pose;
    }
    if (!player->on_ground)
    {
        if (player->vy < 0.0f)
        {
            pose.foot_back = (Vector2)
            {
                -5.0f, 4.0f
            }
            ;
            pose.foot_front = (Vector2)
            {
                3.0f, 6.0f
            }
            ;
            pose.knee_back = (Vector2)
            {
                -1.0f, 8.0f
            }
            ;
            pose.knee_front = (Vector2)
            {
                7.0f, 9.0f
            }
            ;
            pose.hand_back = (Vector2)
            {
                -8.0f, 13.0f
            }
            ;
            pose.hand_front = (Vector2)
            {
                7.0f, 20.0f
            }
            ;
        }
        else
        {
            pose.foot_back = (Vector2)
            {
                -6.0f, 0.0f
            }
            ;
            pose.foot_front = (Vector2)
            {
                6.0f, 2.0f
            }
            ;
            pose.knee_back = (Vector2)
            {
                -4.0f, 6.0f
            }
            ;
            pose.knee_front = (Vector2)
            {
                6.0f, 7.0f
            }
            ;
            pose.hand_back = (Vector2)
            {
                -9.0f, 19.0f
            }
            ;
            pose.hand_front = (Vector2)
            {
                9.0f, 18.0f
            }
            ;
        }
        pose.lean = player->vx * (float)player->facing / RUN_SPEED * 1.5f;
        return pose;
    }
    if (speed > 20.0f)
    {
        const float phase = player->run_cycle * 2.0f * PI_F;
        const float swing = sinf(phase);
        const float lift = cosf(phase);
        const float amount = fminf(1.0f, speed / RUN_SPEED);
        pose.foot_front = (Vector2)
        {
            swing * 8.0f * amount, fmaxf(0.0f, lift) * 5.0f * amount
        }
        ;
        pose.foot_back = (Vector2)
        {
            -swing * 8.0f * amount, fmaxf(0.0f, -lift) * 5.0f * amount
        }
        ;
        pose.knee_front =
            (Vector2)
            {
                pose.foot_front.x * 0.5f + 3.0f, 6.0f + pose.foot_front.y * 0.5f
            }
            ;
        pose.knee_back =
            (Vector2)
            {
                pose.foot_back.x * 0.5f + 3.0f, 6.0f + pose.foot_back.y * 0.5f
            }
            ;
        pose.hand_front = (Vector2)
        {
            -swing * 7.0f * amount + 2.0f, 11.0f
        }
        ;
        pose.hand_back = (Vector2)
        {
            swing * 7.0f * amount - 2.0f, 11.0f
        }
        ;
        pose.lean = 3.5f * amount;
        pose.crouch = fabsf(lift) * 1.0f;
        return pose;
    }
    /* Idle: slow breathing. */
    pose.crouch = sinf(player->anim_time * 2.5f) * 0.6f;
    return pose;
}

void render_draw_courier(const game_t *const game, const entity_t *const player)
{
    (void)game;
    float alpha = 1.0f;
    float scale = 1.0f;
    if (player->player_state == PLAYER_STATE_DEAD)
    {
        return;
    }
    if (player->player_state == PLAYER_STATE_EXITING)
    {
        const float t = fminf(1.0f, player->state_timer / EXIT_SECONDS);
        alpha = 1.0f - t;
        scale = 1.0f - 0.4f * t;
    }

    const pose_t pose = pick_pose(player);
    const float facing = (float)player->facing;
    const float stretch_y = (1.0f + player->squash) * scale;
    const float stretch_x = (1.0f - player->squash * 0.5f) * scale;
    const Vector2 feet =
    {
        player->x, player->y + player->half_height
    }
    ;

    /* Local (x forward, y up) -> world. */
#define LOCAL(lx, ly) ((Vector2) \
    { \
     feet.x + facing * (lx) * stretch_x, feet.y - (ly) * stretch_y \
    } \
    )

    const Color suit = with_alpha(COLOR_SUIT, alpha);
    const Color dark = with_alpha(COLOR_SUIT_DARK, alpha);

    /* Scarf first, so it trails behind the body. */
    for (int point = 0; point + 1 < SCARF_POINTS; ++point)
    {
        const float thickness = 4.5f - (float)point * 0.35f;
        DrawLineEx(player->scarf[point], player->scarf[point + 1], thickness,
                   with_alpha(point % 2 == 0 ? COLOR_SCARF : COLOR_SCARF_DARK, alpha));
        DrawCircleV(player->scarf[point + 1], thickness * 0.5f, with_alpha(COLOR_SCARF, alpha));
    }

    const Vector2 hip = LOCAL(0.0f, 10.0f - pose.crouch);
    const Vector2 neck = LOCAL(pose.lean, 19.0f - pose.crouch);
    const Vector2 head = LOCAL(pose.lean + 1.0f, 22.5f - pose.crouch);

    /* Far limbs darker. */
    capsule(hip, LOCAL(pose.knee_back.x, pose.knee_back.y), 3.4f, dark);
    capsule(LOCAL(pose.knee_back.x, pose.knee_back.y), LOCAL(pose.foot_back.x, pose.foot_back.y),
            3.0f, dark);
    capsule(neck, LOCAL(pose.hand_back.x, pose.hand_back.y), 2.8f, dark);

    capsule(hip, neck, 7.5f * stretch_x, suit);
    DrawLineEx(LOCAL(-3.5f, 11.0f - pose.crouch), LOCAL(3.5f, 11.0f - pose.crouch), 2.0f,
               with_alpha(COLOR_SCARF_DARK, alpha));

    capsule(hip, LOCAL(pose.knee_front.x, pose.knee_front.y), 3.4f, suit);
    capsule(LOCAL(pose.knee_front.x, pose.knee_front.y),
            LOCAL(pose.foot_front.x, pose.foot_front.y), 3.0f, suit);
    capsule(neck, LOCAL(pose.hand_front.x, pose.hand_front.y), 2.8f, suit);

    /* Hooded head with an eye slit. */
    DrawCircleV(head, 5.6f * scale, dark);
    const Vector2 band =
    {
        head.x + facing * 1.5f, head.y - 0.5f
    }
    ;
    DrawRectangleRec((Rectangle)
    {
        band.x - 3.5f * scale, band.y - 1.2f, 7.0f * scale, 2.6f
    }
    ,
                     with_alpha(COLOR_SKIN, alpha));
    DrawCircleV((Vector2)
    {
        band.x + facing * 1.8f, band.y
    }
    , 1.0f, with_alpha(COLOR_INK, alpha));
    /* Hood knot tails. */
    DrawLineEx((Vector2)
    {
        head.x - facing * 4.0f, head.y - 2.0f
    }
    ,
               (Vector2)
               {
                   head.x - facing * 9.0f, head.y - 4.0f + sinf(player->anim_time * 12.0f)
               }
               ,
               1.5f, dark);
#undef LOCAL
}

static void draw_rope(const game_t *const game, const entity_t *const player)
{
    if (player->hook_anchor < 0 || player->player_state != PLAYER_STATE_ALIVE)
    {
        return;
    }
    const Vector2 anchor = game->level.anchors[player->hook_anchor];
    const Vector2 hand = player_hand(player);
    const float dx = anchor.x - hand.x;
    const float dy = anchor.y - hand.y;
    const float distance = sqrtf(dx * dx + dy * dy);
    const float slack = fmaxf(0.0f, player->rope_length - distance);
    Vector2 previous = hand;
    for (int step = 1; step <= 10; ++step)
    {
        const float t = (float)step / 10.0f;
        const float sag = sinf(t * PI_F) * slack * 0.5f;
        const Vector2 point =
        {
            hand.x + dx * t, hand.y + dy * t + sag
        }
        ;
        DrawLineEx(previous, point, 2.0f, COLOR_ROPE);
        previous = point;
    }
    DrawCircleV(anchor, 3.0f, COLOR_STEEL);
}

/* ========================================================================== */
/* Glow and debug                                                             */
/* ========================================================================== */

static void draw_glow(const game_t *const game)
{
    const level_state_t *const level = &game->level;
    BeginBlendMode(BLEND_ADDITIVE);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        if (entity->kind == ENTITY_KIND_LANTERN && entity_has_flag(entity, ENTITY_FLAG_COLLECTED))
        {
            const float flicker = 0.85f + 0.15f * sinf(game->time * 17.0f + entity->anim_time);
            const float bloom = fminf(1.0f, entity->collected_time * 3.0f);
            DrawCircleGradient((int)entity->x, (int)entity->y, 80.0f * bloom,
                               with_alpha((Color)
                               {
                                   255, 150, 60, 255
                               }
                               , 0.32f * flicker),
                               (Color)
                               {
                                   0, 0, 0, 0
                               }
                               );
        }
        else if (entity->kind == ENTITY_KIND_GATE && level->gate_open)
        {
            const float pulse = 0.8f + 0.2f * sinf(game->time * 3.0f);
            DrawCircleGradient((int)entity->x, (int)(entity->y + 5.0f), 70.0f,
                               with_alpha((Color)
                               {
                                   150, 190, 255, 255
                               }
                               , 0.3f * pulse),
                               (Color)
                               {
                                   0, 0, 0, 0
                               }
                               );
        }
        else if (entity->kind == ENTITY_KIND_CHARM &&
                 !entity_has_flag(entity, ENTITY_FLAG_COLLECTED))
        {
            DrawCircleGradient((int)entity->x, (int)entity->y, 22.0f,
                               with_alpha((Color)
                               {
                                   80, 220, 150, 255
                               }
                               , 0.25f),
                               (Color)
                               {
                                   0, 0, 0, 0
                               }
                               );
        }
        else if (entity->kind == ENTITY_KIND_GUARD &&
                 !entity_has_flag(entity, ENTITY_FLAG_KNOCKED_OUT))
        {
            const Vector2 light =
            {
                entity->x + (float)entity->facing * 17.0f,
                                    entity->y + entity->half_height - 24.0f
                                    }
                                    ;
            DrawCircleGradient((int)light.x, (int)light.y, 26.0f,
                               with_alpha((Color)
                               {
                                   255, 200, 110, 255
                               }
                               , 0.25f),
                               (Color)
                               {
                                   0, 0, 0, 0
                               }
                               );
        }
    }
    for (int trap = 0; trap < level->trap_count; ++trap)
    {
        const float charge = level_trap_charge(level, trap);
        if (charge > 0.0f)
        {
            DrawCircleGradient((int)(tile_px(level->traps[trap].tile_x) + 16.0f),
                               (int)(tile_px(level->traps[trap].tile_y) + 16.0f), 24.0f,
                               with_alpha((Color)
                               {
                                   255, 60, 40, 255
                               }
                               , 0.45f * charge),
                               (Color)
                               {
                                   0, 0, 0, 0
                               }
                               );
        }
    }
    particles_draw_glow(game);
    EndBlendMode();
}

static void draw_debug(const game_t *const game)
{
    const level_state_t *const level = &game->level;
    for (int tile_y = 0; tile_y < GRID_HEIGHT; ++tile_y)
    {
        for (int tile_x = 0; tile_x < GRID_WIDTH; ++tile_x)
        {
            if (level_tile(level, tile_x, tile_y) == TILE_SPIKES)
            {
                DrawRectangleLinesEx(level_spike_box(level, tile_x, tile_y), 1.0f, RED);
            }
        }
    }
    DrawRectangleLinesEx(level->gate_rect, 1.0f, SKYBLUE);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity) || entity->kind == ENTITY_KIND_PARTICLE)
        {
            continue;
        }
        if (entity->kind == ENTITY_KIND_PLAYER || entity->kind == ENTITY_KIND_GUARD ||
            entity->kind == ENTITY_KIND_PROJECTILE)
        {
            DrawRectangleLinesEx(entity_rect(entity), 1.0f, LIME);
        }
        if (entity->kind == ENTITY_KIND_PLAYER)
        {
            DrawCircleLinesV((Vector2)
            {
                entity->x, entity->y
            }
            , HOOK_RANGE,
                             with_alpha(YELLOW, 0.4f));
            char text[64];
            snprintf(text, sizeof(text), "v=(%.0f,%.0f) g=%d w=%d", entity->vx, entity->vy,
                     entity->on_ground ? 1 : 0, entity->wall_side);
            DrawText(text, (int)entity->x - 40, (int)entity->y - 44, 10, YELLOW);
        }
        if (entity->kind == ENTITY_KIND_GUARD)
        {
            DrawText(guard_debug_state(game, entity), (int)entity->x - 20, (int)entity->y - 52, 10,
                     ORANGE);
        }
        if (entity->kind == ENTITY_KIND_BLADE)
        {
            DrawCircleLinesV((Vector2)
            {
                entity->x, entity->y
            }
            , BLADE_KILL_RADIUS, RED);
        }
    }
}

/* ========================================================================== */
/* Public API                                                                 */
/* ========================================================================== */

void render_init(game_t *const game)
{
    render_state_t *const render = &game->render;
    if (game->headless)
    {
        render->ready = false;
        return;
    }
    render->canvas = LoadRenderTexture(VIRTUAL_WIDTH, VIRTUAL_HEIGHT);
    SetTextureFilter(render->canvas.texture, TEXTURE_FILTER_BILINEAR);
    render->tile_cache = LoadRenderTexture(WORLD_WIDTH, WORLD_HEIGHT);
    render->ready = true;
}

void render_shutdown(game_t *const game)
{
    render_state_t *const render = &game->render;
    if (render->ready)
    {
        UnloadRenderTexture(render->tile_cache);
        UnloadRenderTexture(render->canvas);
        render->ready = false;
    }
}

void render_world(game_t *const game)
{
    if (!game->render.ready)
    {
        return;
    }
    const level_state_t *const level = &game->level;
    background_prepare(game, level->district);
    if (level->tiles_dirty)
    {
        rebuild_tile_cache(game);
    }

    Camera2D camera =
    {
        0
    }
    ;
    camera.offset = (Vector2)
    {
        game->shake_offset.x, (float)HUD_HEIGHT + game->shake_offset.y
    }
    ;
    camera.zoom = 1.0f;

    BeginMode2D(camera);
    background_draw(game, -(float)HUD_HEIGHT);

    entity_t *const player = player_get(game);

    /* Behind the tiles. */
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        if (entity->kind == ENTITY_KIND_GATE)
        {
            draw_gate(game, entity);
        }
        else if (entity->kind == ENTITY_KIND_BLADE)
        {
            draw_blade_track(entity);
        }
        else if (entity->kind == ENTITY_KIND_GUARD)
        {
            draw_sight_cone(game, entity);
        }
    }
    draw_anchors(game, player);
    particles_draw(game, true);

    const Rectangle source =
    {
        0.0f, 0.0f, (float)WORLD_WIDTH, -(float)WORLD_HEIGHT
    }
    ;
    DrawTextureRec(game->render.tile_cache.texture, source, (Vector2)
    {
        0.0f, 0.0f
    }
    , WHITE);
    draw_live_tiles(game);

    /* Objects. */
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        switch (entity->kind)
        {
        case ENTITY_KIND_LANTERN:
            draw_lantern(game, entity);
            break;
        case ENTITY_KIND_CHARM:
            draw_charm(entity);
            break;
        case ENTITY_KIND_GUARD:
            draw_guard(game, entity);
            break;
        case ENTITY_KIND_BLADE:
            draw_blade(entity);
            break;
        default:
            break;
        }
    }
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (entity_is_live(entity) && entity->kind == ENTITY_KIND_PROJECTILE)
        {
            draw_projectile(entity);
        }
    }
    if (player != NULL)
    {
        draw_rope(game, player);
        render_draw_courier(game, player);
    }
    particles_draw(game, false);
    draw_glow(game);
    if (game->debug_draw)
    {
        draw_debug(game);
    }
    EndMode2D();
}

void render_present(const game_t *const game)
{
    const float window_width = (float)GetScreenWidth();
    const float window_height = (float)GetScreenHeight();
    const float scale =
        fminf(window_width / (float)VIRTUAL_WIDTH, window_height / (float)VIRTUAL_HEIGHT);
    const float width = (float)VIRTUAL_WIDTH * scale;
    const float height = (float)VIRTUAL_HEIGHT * scale;
    const Rectangle source =
    {
        0.0f, 0.0f, (float)VIRTUAL_WIDTH, -(float)VIRTUAL_HEIGHT
    }
    ;
    const Rectangle dest =
    {
        floorf((window_width - width) * 0.5f),
                             floorf((window_height - height) * 0.5f), width, height
                             }
                             ;
    DrawTexturePro(game->render.canvas.texture, source, dest, (Vector2)
    {
        0.0f, 0.0f
    }
    , 0.0f, WHITE);
}
