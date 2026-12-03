/*
 * hud.c
 * ----------------------------------------------------------------------------
 * Heads-up display and the shared map drawing (see hud.h).
 *
 * Everything is laid out in UI units and converted to pixels at draw time
 * (no Camera2D), so text stays crisp at any window size.
 * ----------------------------------------------------------------------------
 */

#include "hud.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "raymath.h"

#include "ai.h"
#include "combat.h"
#include "crowd.h"
#include "game.h"
#include "netgame.h"
#include "human.h"
#include "interior.h"
#include "mission.h"
#include "player.h"
#include "roads.h"
#include "turf.h"
#include "vehicle.h"
#include "weapon.h"
#include "world.h"

#define MINIMAP_METERS 230.0f
#define NOTICE_SECONDS 4.0f
#define BANNER_SECONDS 4.0f

static float ui_scale = 1.0f; /* pixels per UI unit, set each draw    */

/* ========================================================================== */
/* Drawing primitives in UI units                                             */
/* ========================================================================== */

static Color fade(const Color color, const float alpha)
{
    const float a = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
    return CLITERAL(Color)
    {
        color.r, color.g, color.b, (unsigned char)((float)color.a * a)
    }
    ;
}

static void ui_rect(const float x, const float y, const float w, const float h, const Color color)
{
    DrawRectangleRec(CLITERAL(Rectangle)
    {
        x * ui_scale, y * ui_scale, w * ui_scale, h * ui_scale
    }
    ,
                     color);
}

static void ui_rect_lines(const float x, const float y, const float w, const float h,
                          const float thickness, const Color color)
{
    DrawRectangleLinesEx(
        CLITERAL(Rectangle)
        {
            x * ui_scale, y * ui_scale, w * ui_scale, h * ui_scale
        }
        ,
        thickness * ui_scale, color);
}

static void ui_line(const float x0, const float y0, const float x1, const float y1,
                    const float thickness, const Color color)
{
    DrawLineEx(CLITERAL(Vector2)
    {
        x0 * ui_scale, y0 * ui_scale
    }
    ,
               CLITERAL(Vector2)
               {
                   x1 * ui_scale, y1 * ui_scale
               }
               , thickness * ui_scale, color);
}

static float text_width(const char *const text, const float size)
{
    return MeasureTextEx(GetFontDefault(), text, size * ui_scale, size * ui_scale / 10.0f).x /
           ui_scale;
}

void hud_text(const char *const text, const float x, const float y, const float size,
              const Color color)
{
    const Font font = GetFontDefault();
    const float px = size * ui_scale;
    const float spacing = px / 10.0f;
    const float shadow = fmaxf(1.0f, px / 12.0f);
    DrawTextEx(font, text, CLITERAL(Vector2)
    {
        x * ui_scale + shadow, y * ui_scale + shadow
    }
    , px,
               spacing, fade(BLACK, (float)color.a / 255.0f * 0.75f));
    DrawTextEx(font, text, CLITERAL(Vector2)
    {
        x * ui_scale, y * ui_scale
    }
    , px, spacing, color);
}

void hud_text_centered(const char *const text, const float center_x, const float y,
                       const float size, const Color color)
{
    hud_text(text, center_x - text_width(text, size) * 0.5f, y, size, color);
}

void hud_text_right(const char *const text, const float right_x, const float y, const float size,
                    const Color color)
{
    hud_text(text, right_x - text_width(text, size), y, size, color);
}

const char *hud_key_interact(const game_t *const game)
{
    return game->input.using_gamepad ? "Y" : "E";
}

/* ========================================================================== */
/* Messages                                                                   */
/* ========================================================================== */

void hud_init(game_t *const game)
{
    hud_state_t *const hud = &game->hud;
    hud->minimap_ready = false;
    if (game->headless)
    {
        return;
    }
    hud->minimap = LoadRenderTexture(MINIMAP_SIZE * 2, MINIMAP_SIZE * 2);
    SetTextureFilter(hud->minimap.texture, TEXTURE_FILTER_BILINEAR);
    hud->minimap_ready = true;
}

void hud_shutdown(game_t *const game)
{
    if (game->hud.minimap_ready)
    {
        UnloadRenderTexture(game->hud.minimap);
        game->hud.minimap_ready = false;
    }
}

void hud_reset(game_t *const game)
{
    hud_state_t *const hud = &game->hud;
    const RenderTexture2D minimap = hud->minimap;
    const bool ready = hud->minimap_ready;
    memset(hud, 0, sizeof(*hud));
    hud->minimap = minimap;
    hud->minimap_ready = ready;
    hud->money_shown = game->progress.money;
}

void hud_notify(game_t *const game, const char *const text, const Color color)
{
    if (game->net.in_world_step)
    {
        netgame_broadcast_notice(game, text, color);
    }
    hud_state_t *const hud = &game->hud;
    for (int index = HUD_MAX_NOTICES - 1; index > 0; --index)
    {
        hud->notices[index] = hud->notices[index - 1];
    }
    snprintf(hud->notices[0].text, sizeof(hud->notices[0].text), "%s", text);
    hud->notices[0].color = color;
    hud->notices[0].timer = NOTICE_SECONDS;
}

void hud_banner(game_t *const game, const char *const title, const char *const text,
                const Color color)
{
    if (game->net.in_world_step)
    {
        netgame_broadcast_banner(game, title, text, color);
    }
    hud_state_t *const hud = &game->hud;
    snprintf(hud->banner_title, sizeof(hud->banner_title), "%s", title);
    snprintf(hud->banner_text, sizeof(hud->banner_text), "%s", text != NULL ? text : "");
    hud->banner_color = color;
    hud->banner_timer = BANNER_SECONDS;
}

void hud_subtitle(game_t *const game, const char *const text, const float seconds)
{
    if (game->net.in_world_step)
    {
        netgame_broadcast_subtitle(game, text, seconds);
    }
    snprintf(game->hud.subtitle, sizeof(game->hud.subtitle), "%s", text);
    game->hud.subtitle_timer = seconds;
}

void hud_hit_marker(game_t *const game, const bool kill, const bool headshot)
{
    game->hud.hit_marker_timer = kill ? 0.35f : 0.18f;
    game->hud.hit_marker_kill = kill;
    game->hud.hit_marker_head = headshot;
}

void hud_damage_from(game_t *const game, const Vector3 source)
{
    hud_state_t *const hud = &game->hud;
    const entity_t *const player = game_player_const(game);
    if (player == NULL)
    {
        return;
    }
    const float angle =
        yaw_from_direction(source.x - player->position.x, source.z - player->position.z);
    const int slot = hud->damage_next;
    hud->damage_next = (slot + 1) % HUD_DAMAGE_ARCS;
    hud->damage_angle[slot] = angle;
    hud->damage_timer[slot] = 1.2f;
}

void hud_update(game_t *const game, const float dt)
{
    hud_state_t *const hud = &game->hud;
    for (int index = 0; index < HUD_MAX_NOTICES; ++index)
    {
        hud->notices[index].timer -= dt;
    }
    hud->banner_timer -= dt;
    hud->subtitle_timer -= dt;
    hud->hit_marker_timer -= dt;
    hud->district_timer -= dt;
    hud->money_timer -= dt;
    for (int index = 0; index < HUD_DAMAGE_ARCS; ++index)
    {
        hud->damage_timer[index] -= dt;
    }
    /* Roll the money counter toward the real figure. */
    const int difference = game->progress.money - hud->money_shown;
    if (difference != 0)
    {
        const int distance = difference > 0 ? difference : -difference;
        int step = (int)fmaxf(1.0f, (float)distance * dt * 6.0f);
        step = step > distance ? distance : step;
        hud->money_shown += difference > 0 ? step : -step;
    }
}

/* ========================================================================== */
/* Map                                                                        */
/* ========================================================================== */

static Color district_tint(const district_t district)
{
    switch (district)
    {
    case DISTRICT_SPIRE:
        return CLITERAL(Color)
        {
            86, 84, 104, 255
        }
        ;
    case DISTRICT_FOUNDRY:
        return CLITERAL(Color)
        {
            104, 92, 80, 255
        }
        ;
    case DISTRICT_DOCKS:
        return CLITERAL(Color)
        {
            80, 94, 102, 255
        }
        ;
    default:
        return CLITERAL(Color)
        {
            88, 100, 84, 255
        }
        ;
    }
}

void hud_draw_map(const game_t *const game, const float pixels_per_meter, const bool detailed)
{
    const city_t *const city = &game->city;
    DrawRectangleRec(
        CLITERAL(Rectangle)
        {
            -2000.0f, -2000.0f, 4000.0f + CITY_SIZE, 4000.0f + CITY_SIZE
        }
        ,
        CLITERAL(Color)
        {
            30, 58, 76, 255
        }
        );
    DrawRectangleRec(
        CLITERAL(Rectangle)
        {
            LAND_MIN, LAND_MIN, LAND_MAX - LAND_MIN, LAND_MAX - LAND_MIN
        }
        ,
        CLITERAL(Color)
        {
            120, 116, 108, 255
        }
        );
    DrawRectangleRec(CLITERAL(Rectangle)
    {
        -ROAD_HALF_WIDTH, -ROAD_HALF_WIDTH,
                                          CITY_SIZE + 2.0f * ROAD_HALF_WIDTH,
                                          CITY_SIZE + 2.0f * ROAD_HALF_WIDTH
                                          }
                                          ,
                     CLITERAL(Color)
                     {
                         46, 48, 52, 255
                     }
                     );
    for (int block_z = 0; block_z < CITY_BLOCKS; ++block_z)
    {
        for (int block_x = 0; block_x < CITY_BLOCKS; ++block_x)
        {
            const city_block_t *const block = &city->blocks[block_z][block_x];
            Color tint = district_tint(block->district);
            if (block->type == BLOCK_PARK || block->type == BLOCK_COMMONS)
            {
                tint = CLITERAL(Color)
                {
                    72, 116, 66, 255
                }
                ;
            }
            DrawRectangleRec(city_block_curb_rect(block_x, block_z), tint);
        }
    }
    if (detailed)
    {
        for (int index = 0; index < city->piece_count; ++index)
        {
            const city_piece_t *const piece = &city->pieces[index];
            if (piece->min.y > 1.0f)
            {
                continue;
            }
            const district_t district = city_district_at(city, piece->min.x, piece->min.z);
            const Color base = district_tint(district);
            const float height_shade = fminf(1.0f, 0.55f + (piece->max.y - piece->min.y) / 120.0f);
            DrawRectangleRec(
                CLITERAL(Rectangle)
                {
                    piece->min.x, piece->min.z, piece->max.x - piece->min.x,
                                     piece->max.z - piece->min.z
                                     }
                                     ,
                CLITERAL(Color)
                {
                    (unsigned char)((float)base.r * 0.6f * height_shade + 40.0f),
                                 (unsigned char)((float)base.g * 0.6f * height_shade + 40.0f),
                                 (unsigned char)((float)base.b * 0.6f * height_shade + 44.0f),
                                 255
                                 }
                                 );
        }
    }
    /* Uncleared hideouts glow in their gang's color. */
    for (int index = 0; index < city->hideout_count; ++index)
    {
        if (game->progress.hideout_cleared[index])
        {
            continue;
        }
        const city_hideout_t *const hideout = &city->hideouts[index];
        const Color color = faction_color(district_gang(hideout->district));
        const float half = hideout->radius - 4.0f;
        DrawRectangleLinesEx(CLITERAL(Rectangle)
        {
            hideout->center.x - half,
                                                  hideout->center.z - half, half * 2.0f,
                                                  half * 2.0f
                                                  }
                                                  ,
                             3.0f / pixels_per_meter, color);
        DrawRectangleRec(CLITERAL(Rectangle)
        {
            hideout->center.x - half, hideout->center.z - half,
                                              half * 2.0f, half * 2.0f
                                              }
                                              ,
                         fade(color, 0.25f));
    }
}

void hud_draw_route(const game_t *const game, const Vector3 from, const Vector3 to,
                    const float width, const Color color)
{
    (void)game;
    /* Close by: just point at it. */
    const float dx = to.x - from.x;
    const float dz = to.z - from.z;
    if (dx * dx + dz * dz < 70.0f * 70.0f)
    {
        DrawLineEx(CLITERAL(Vector2)
        {
            from.x, from.z
        }
        , CLITERAL(Vector2)
        {
            to.x, to.z
        }
        , width,
                   color);
        return;
    }
    const int start = road_nearest_node(from);
    const int goal = road_nearest_node(to);
    int nodes[MAX_ROUTE_NODES];
    const int count = road_find_route(start, goal, nodes, MAX_ROUTE_NODES);
    Vector2 previous =
    {
        from.x, from.z
    }
    ;
    const Vector3 first = road_node_position(start);
    DrawLineEx(previous, CLITERAL(Vector2)
    {
        first.x, first.z
    }
    , width, color);
    previous = CLITERAL(Vector2)
    {
        first.x, first.z
    }
    ;
    for (int index = 0; index < count; ++index)
    {
        const Vector3 node = road_node_position(nodes[index]);
        const Vector2 point =
        {
            node.x, node.z
        }
        ;
        DrawLineEx(previous, point, width, color);
        DrawCircleV(point, width * 0.5f, color);
        previous = point;
    }
    DrawLineEx(previous, CLITERAL(Vector2)
    {
        to.x, to.z
    }
    , width, color);
}

/* ========================================================================== */
/* Minimap                                                                    */
/* ========================================================================== */

static void blip(const Vector2 at, const float radius, const Color color)
{
    DrawCircleV(at, radius + 1.0f, BLACK);
    DrawCircleV(at, radius, color);
}

static void render_minimap(game_t *const game, const entity_t *const player)
{
    hud_state_t *const hud = &game->hud;
    const float size = (float)(MINIMAP_SIZE * 2);
    const bool driving = player->state == HUMAN_STATE_IN_VEHICLE;
    const float meters = MINIMAP_METERS * (driving ? 1.6f : 1.0f);
    const float ppm = size / meters;
    /* Indoors, the map shows where the door is. */
    const Vector3 center =
        interior_map_position(&game->city, entity_lerp_position(player, game->alpha));
    Camera2D camera;
    camera.target = CLITERAL(Vector2)
    {
        center.x, center.z
    }
    ;
    camera.offset = CLITERAL(Vector2)
    {
        size * 0.5f, size * 0.5f
    }
    ;
    camera.rotation = (game->camera.yaw - PI) * RAD2DEG;
    camera.zoom = ppm;

    BeginTextureMode(hud->minimap);
    ClearBackground(CLITERAL(Color)
    {
        30, 58, 76, 255
    }
    );
    BeginMode2D(camera);
    hud_draw_map(game, ppm, true);

    Vector3 objective;
    const bool has_objective = mission_objective_position(game, &objective);
    if (has_objective)
    {
        hud_draw_route(game, center, objective, 5.0f / ppm, CLITERAL(Color)
        {
            255, 210, 70, 220
        }
        );
    }
    else if (game->has_waypoint)
    {
        hud_draw_route(game, center, game->waypoint, 5.0f / ppm,
                       CLITERAL(Color)
                       {
                           190, 120, 255, 220
                       }
                       );
    }

    /* The rest of the crew, in their shirt colors. */
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const entity_t *const mate = game_slot_player_const(game, slot);
        if (mate == NULL || mate == player)
        {
            continue;
        }
        blip(CLITERAL(Vector2)
        {
            mate->position.x, mate->position.z
        }
        , 7.0f / ppm, BLACK);
        blip(CLITERAL(Vector2)
        {
            mate->position.x, mate->position.z
        }
        , 5.5f / ppm,
             human_alive(mate) ? game->players[slot].color : GRAY);
    }

    /* People worth knowing about. */
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const other = &game->entities[index];
        if (!entity_is_live(other) || other->kind != ENTITY_KIND_HUMAN || other == player ||
            !human_alive(other) || other->state == HUMAN_STATE_IN_VEHICLE ||
            (other->flags & ENTITY_FLAG_PLAYER) != 0u)
        {
            continue;
        }
        const float dx = other->position.x - center.x;
        const float dz = other->position.z - center.z;
        if (dx * dx + dz * dz > meters * meters)
        {
            continue;
        }
        Color color;
        if ((other->flags & ENTITY_FLAG_BOSS) != 0u)
        {
            color = CLITERAL(Color)
            {
                255, 60, 40, 255
            }
            ;
        }
        else if (combat_hostile(game, other, player))
        {
            color = CLITERAL(Color)
            {
                230, 50, 50, 255
            }
            ;
        }
        else if (other->faction == FACTION_POLICE)
        {
            color = CLITERAL(Color)
            {
                70, 120, 255, 255
            }
            ;
        }
        else
        {
            continue;
        }
        blip(CLITERAL(Vector2)
        {
            other->position.x, other->position.z
        }
        , 5.0f / ppm, color);
    }
    /* Police cars. */
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const car = &game->entities[index];
        if (entity_is_live(car) && car->kind == ENTITY_KIND_VEHICLE &&
            car->model == VEHICLE_POLICE && (car->flags & ENTITY_FLAG_SIREN) != 0u)
        {
            const bool phase = fmodf(car->siren_phase, 0.5f) < 0.25f;
            blip(CLITERAL(Vector2)
            {
                car->position.x, car->position.z
            }
            , 6.0f / ppm,
                 phase ? CLITERAL(Color)
                 {
                     255, 50, 50, 255
                 }
                       : CLITERAL(Color)
                       {
                           60, 110, 255, 255
                       }
                       );
        }
    }
    EndMode2D();

    /* Icons that should stay upright, clamped to the edge when off map. */
    const float radius = size * 0.5f - 14.0f;
    const Vector2 middle =
    {
        size * 0.5f, size * 0.5f
    }
    ;
    const struct
    {
        bool show;
        Vector3 where;
        Color color;
        const char *label;
    }
    icons[] =
    {
        {
            mission_offered_by(game, CONTACT_INES) >= 0, game->city.spots[SPOT_DINER],
          CLITERAL(Color)
          {
              255, 200, 60, 255
          }
          , "I"
          }
          ,
        {
            mission_offered_by(game, CONTACT_TEO) >= 0, game->city.spots[SPOT_GARAGE],
          CLITERAL(Color)
          {
              255, 200, 60, 255
          }
          , "T"
          }
          ,
        {
            true, game->city.spots[SPOT_SHOP_ELM], CLITERAL(Color)
            {
                80, 220, 110, 255
            }
            , "$"
        }
        ,
        {
            true, game->city.spots[SPOT_SHOP_FOUNDRY], CLITERAL(Color)
            {
                80, 220, 110, 255
            }
            , "$"
        }
        ,
        {
            true, game->city.spots[SPOT_HOSPITAL], CLITERAL(Color)
            {
                240, 240, 240, 255
            }
            , "+"
        }
        ,
        {
            game->has_waypoint, game->waypoint, CLITERAL(Color)
            {
                190, 120, 255, 255
            }
            , "W"
        }
        ,
        {
            has_objective, objective, CLITERAL(Color)
            {
                255, 220, 70, 255
            }
            , "!"
        }
        ,
    }
    ;
    for (int index = 0; index < (int)(sizeof(icons) / sizeof(icons[0])); ++index)
    {
        if (!icons[index].show)
        {
            continue;
        }
        Vector2 at = GetWorldToScreen2D(
            CLITERAL(Vector2)
            {
                icons[index].where.x, icons[index].where.z
            }
            , camera);
        const Vector2 offset = Vector2Subtract(at, middle);
        const float distance = Vector2Length(offset);
        const bool clamped = distance > radius;
        if (clamped)
        {
            if (index < 5 && !icons[index].show)
            {
                continue;
            }
            at = Vector2Add(middle, Vector2Scale(offset, radius / distance));
        }
        DrawCircleV(at, 13.0f, BLACK);
        DrawCircleV(at, 11.0f, icons[index].color);
        const int width = MeasureText(icons[index].label, 20);
        DrawText(icons[index].label, (int)(at.x - (float)width * 0.5f), (int)(at.y - 9.0f), 20,
                 BLACK);
    }

    /* The player arrow points where the player faces. */
    const Vector3 face = yaw_forward(
        player->state == HUMAN_STATE_IN_VEHICLE
            ? entity_lerp_yaw(entity_from_handle_const(game, player->vehicle), game->alpha)
            : player->yaw);
    const Vector2 tip_world =
    {
        center.x + face.x * 10.0f, center.z + face.z * 10.0f
    }
    ;
    const Vector2 tip_screen = GetWorldToScreen2D(tip_world, camera);
    Vector2 dir = Vector2Normalize(Vector2Subtract(tip_screen, middle));
    const Vector2 perp =
    {
        -dir.y, dir.x
    }
    ;
    const Vector2 tip = Vector2Add(middle, Vector2Scale(dir, 14.0f));
    const Vector2 left =
        Vector2Add(Vector2Subtract(middle, Vector2Scale(dir, 9.0f)), Vector2Scale(perp, 9.0f));
    const Vector2 right =
        Vector2Subtract(Vector2Subtract(middle, Vector2Scale(dir, 9.0f)), Vector2Scale(perp, 9.0f));
    DrawTriangle(tip, right, left, WHITE);
    DrawTriangle(tip, left, right, WHITE);
    DrawTriangleLines(tip, left, right, BLACK);

    /* North marker on the rim. */
    const Vector2 north_world =
    {
        center.x, center.z - 1000.0f
    }
    ;
    const Vector2 north_dir =
        Vector2Normalize(Vector2Subtract(GetWorldToScreen2D(north_world, camera), middle));
    const Vector2 north = Vector2Add(middle, Vector2Scale(north_dir, radius + 2.0f));
    DrawCircleV(north, 12.0f, CLITERAL(Color)
    {
        20, 20, 24, 255
    }
    );
    DrawText("N", (int)(north.x - 6.0f), (int)(north.y - 9.0f), 20, WHITE);
    EndTextureMode();
}

/* ========================================================================== */
/* HUD pieces                                                                 */
/* ========================================================================== */

static void draw_bar(const float x, const float y, const float w, const float h, const float value,
                     const Color color)
{
    ui_rect(x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f, fade(BLACK, 0.6f));
    ui_rect(x, y, w, h, fade(color, 0.25f));
    ui_rect(x, y, w * fmaxf(0.0f, fminf(1.0f, value)), h, color);
}

static void draw_minimap_panel(game_t *const game, const entity_t *const player)
{
    const float size = (float)MINIMAP_SIZE;
    const float x = 18.0f;
    const float y = UI_HEIGHT - size - 46.0f;
    if (game->hud.minimap_ready)
    {
        render_minimap(game, player);
        const Texture2D texture = game->hud.minimap.texture;
        ui_rect(x - 4.0f, y - 4.0f, size + 8.0f, size + 8.0f, fade(BLACK, 0.7f));
        DrawTexturePro(
            texture,
            CLITERAL(Rectangle)
            {
                0.0f, 0.0f, (float)texture.width, -(float)texture.height
            }
            ,
            CLITERAL(Rectangle)
            {
                x * ui_scale, y * ui_scale, size * ui_scale, size * ui_scale
            }
            ,
            CLITERAL(Vector2)
            {
                0.0f, 0.0f
            }
            , 0.0f, WHITE);
        ui_rect_lines(x - 2.0f, y - 2.0f, size + 4.0f, size + 4.0f, 2.0f,
                      CLITERAL(Color)
                      {
                          220, 220, 220, 160
                      }
                      );
    }
    /* Health and armor under the map. */
    draw_bar(x, y + size + 10.0f, size * 0.62f, 12.0f, player->health / player->max_health,
             player->health < player->max_health * 0.3f && fmodf((float)game->time, 0.6f) < 0.3f
                 ? CLITERAL(Color)
                 {
                     255, 80, 60, 255
                 }
                 : CLITERAL(Color)
                 {
                     90, 200, 100, 255
                 }
                 );
    draw_bar(x + size * 0.66f, y + size + 10.0f, size * 0.34f, 12.0f, player->armor / MAX_ARMOR,
             CLITERAL(Color)
             {
                 90, 150, 255, 255
             }
             );
    const char *const room = interior_title_at(&game->city, player->position);
    hud_text(room != NULL ? room
                          : district_name(city_district_at(&game->city, player->position.x,
                                                           player->position.z)),
             x, y - 26.0f, 16.0f, CLITERAL(Color)
             {
                 230, 230, 230, 220
             }
             );
}

static void draw_top_right(game_t *const game)
{
    const float right = render_ui_width() - 22.0f;
    char text[64];
    snprintf(text, sizeof(text), "$%d", game->hud.money_shown);
    hud_text_right(text, right, 16.0f, 34.0f, CLITERAL(Color)
    {
        110, 220, 120, 255
    }
    );
    const int hours = (int)game->clock_hours;
    const int minutes = (int)((game->clock_hours - (float)hours) * 60.0f);
    snprintf(text, sizeof(text), "%02d:%02d  DAY %d", hours, minutes, game->day);
    hud_text_right(text, right, 54.0f, 18.0f, CLITERAL(Color)
    {
        220, 220, 220, 220
    }
    );

    /* Heat badges. */
    const heat_state_t *const heat = &game->heat;
    for (int level = 0; level < HEAT_MAX_LEVEL; ++level)
    {
        const float bx = right - 30.0f - (float)(HEAT_MAX_LEVEL - 1 - level) * 34.0f;
        const float by = 80.0f;
        const bool on = level < heat->level;
        const bool searching = on && heat->evade_timer > 1.0f;
        Color color =
            on ? CLITERAL(Color)
            {
                80, 140, 255, 255
            }
            : CLITERAL(Color)
            {
                60, 60, 70, 150
            }
            ;
        if (on && heat->flash > 0.0f && fmodf(heat->flash, 0.3f) < 0.15f)
        {
            color = CLITERAL(Color)
            {
                255, 70, 60, 255
            }
            ;
        }
        if (searching && fmodf((float)game->time, 0.8f) < 0.4f)
        {
            color = fade(color, 0.45f);
        }
        ui_rect(bx, by, 28.0f, 28.0f, fade(BLACK, 0.6f));
        ui_rect(bx + 3.0f, by + 3.0f, 22.0f, 22.0f, color);
        ui_rect(bx + 10.0f, by + 7.0f, 8.0f, 14.0f, fade(WHITE, on ? 0.8f : 0.2f));
    }
    if (heat->level > 0 && heat->evade_timer > 1.0f)
    {
        draw_bar(right - 98.0f, 114.0f, 98.0f, 5.0f, heat->evade_timer / heat->evade_needed,
                 CLITERAL(Color)
                 {
                     150, 200, 255, 255
                 }
                 );
        hud_text_right("losing them", right, 122.0f, 14.0f, CLITERAL(Color)
        {
            180, 210, 255, 220
        }
        );
    }
}

static void draw_weapon_panel(game_t *const game, const entity_t *const player)
{
    const float right = render_ui_width() - 22.0f;
    const float bottom = UI_HEIGHT - 24.0f;
    char text[64];
    if (player->state == HUMAN_STATE_IN_VEHICLE)
    {
        const entity_t *const car = entity_from_handle_const(game, player->vehicle);
        if (car == NULL)
        {
            return;
        }
        snprintf(text, sizeof(text), "%d", (int)(fabsf(car->forward_speed) * 3.6f));
        hud_text_right(text, right - 50.0f, bottom - 52.0f, 48.0f, WHITE);
        hud_text_right("km/h", right, bottom - 32.0f, 18.0f, CLITERAL(Color)
        {
            200, 200, 200, 220
        }
        );
        /* The gun out of the window, or how to lean out with one. */
        if (player->aiming)
        {
            const weapon_def_t *const gun = weapon_def(player->weapon);
            if (player->infinite_ammo)
            {
                snprintf(text, sizeof(text), "%s  %d", gun->name, player->mag[player->weapon]);
            }
            else
            {
                snprintf(text, sizeof(text), "%s  %d / %d", gun->name, player->mag[player->weapon],
                         player->reserve[player->weapon]);
            }
            hud_text_right(text, right, bottom - 140.0f, 20.0f, WHITE);
        }
        else if (player->owned[WEAPON_PISTOL] || player->owned[WEAPON_SMG])
        {
            hud_text_right(game->input.using_gamepad ? "[LB] Lean out, [RB] fire"
                                                     : "[Right mouse] Lean out to shoot",
                           right, bottom - 140.0f, 16.0f, CLITERAL(Color){ 200, 200, 200, 170 });
        }
        hud_text_right(vehicle_def(car->model)->name, right, bottom - 78.0f, 20.0f,
                       CLITERAL(Color)
                       {
                           220, 220, 220, 220
                       }
                       );
        draw_bar(right - 160.0f, bottom - 8.0f, 160.0f, 7.0f, car->health / car->max_health,
                 car->burn_timer > 0.0f ? CLITERAL(Color)
                 {
                     255, 90, 40, 255
                 }
                                        : CLITERAL(Color)
                                        {
                                            230, 200, 90, 255
                                        }
                                        );
        if (car->burn_timer > 0.0f)
        {
            hud_text_right("ON FIRE - GET OUT!", right, bottom - 110.0f, 22.0f,
                           CLITERAL(Color)
                           {
                               255, 90, 40, 255
                           }
                           );
        }
        else if (player->vehicle_action == PLAYER_VEHICLE_ACTION_EXIT)
        {
            hud_text_right("GETTING OUT...", right, bottom - 110.0f, 18.0f,
                           CLITERAL(Color)
                           {
                               255, 210, 110, 255
                           }
                           );
        }
        else if (car->engine_health < 0.60f)
        {
            hud_text_right(car->engine_health < 0.25f ? "ENGINE CRITICAL" : "ENGINE DAMAGED",
                           right, bottom - 110.0f, 18.0f,
                           car->engine_health < 0.25f ? CLITERAL(Color)
                           {
                               255, 100, 80, 255
                           }
                                                      : CLITERAL(Color)
                                                      {
                                                          255, 190, 90, 255
                                                      }
                                                      );
        }
        else if (fminf(fminf(car->tire_health[VEHICLE_TIRE_FRONT_LEFT],
                             car->tire_health[VEHICLE_TIRE_FRONT_RIGHT]),
                       fminf(car->tire_health[VEHICLE_TIRE_REAR_LEFT],
                             car->tire_health[VEHICLE_TIRE_REAR_RIGHT])) < 0.35f)
        {
            hud_text_right("TIRE DAMAGE - REDUCED GRIP", right, bottom - 110.0f, 16.0f,
                           CLITERAL(Color)
                           {
                               255, 190, 90, 255
                           }
                           );
        }
        return;
    }
    const weapon_def_t *const def = weapon_def(player->weapon);
    if (player->weapon == WEAPON_GRENADE)
    {
        snprintf(text, sizeof(text), "%d", player->mag[WEAPON_GRENADE]);
    }
    else if (player->weapon == WEAPON_NONE)
    {
        snprintf(text, sizeof(text), "-");
    }
    else
    {
        snprintf(text, sizeof(text), "%d / %d", player->mag[player->weapon],
                 player->reserve[player->weapon]);
    }
    hud_text_right(text, right, bottom - 40.0f, 40.0f,
                   player->mag[player->weapon] == 0 && player->weapon != WEAPON_NONE
                       ? CLITERAL(Color)
                       {
                           255, 100, 80, 255
                       }
                       : WHITE);
    hud_text_right(def->name, right, bottom - 66.0f, 20.0f, CLITERAL(Color)
    {
        230, 210, 160, 230
    }
    );
    if (player->reload_timer > 0.0f)
    {
        draw_bar(right - 140.0f, bottom - 80.0f, 140.0f, 5.0f,
                 1.0f - player->reload_timer / def->reload_seconds,
                 CLITERAL(Color)
                 {
                     230, 210, 160, 255
                 }
                 );
    }
    /* Owned weapons with their hotkeys. */
    float x = right - 5.0f * 30.0f;
    for (int weapon = WEAPON_PISTOL; weapon < WEAPON_COUNT; ++weapon)
    {
        const bool owned = player->owned[weapon];
        const bool current = (int)player->weapon == weapon;
        ui_rect(
            x, bottom - 108.0f, 26.0f, 22.0f,
            fade(current ? CLITERAL(Color)
            {
                230, 200, 120, 255
            }
            : BLACK, current ? 0.85f : 0.5f));
        snprintf(text, sizeof(text), "%d", weapon);
        hud_text_centered(text, x + 13.0f, bottom - 104.0f, 16.0f,
                          owned ? (current ? BLACK : WHITE)
                                : CLITERAL(Color)
                                {
                                    120, 120, 120, 160
                                }
                                );
        x += 30.0f;
    }
}

static void draw_crosshair(game_t *const game, const entity_t *const player)
{
    const bool window_gun = player->state == HUMAN_STATE_IN_VEHICLE && player->aiming;
    if (player->state != HUMAN_STATE_ACTIVE && !window_gun)
    {
        return;
    }
    const float cx = render_ui_width() * 0.5f;
    const float cy = UI_HEIGHT * 0.5f;
    const weapon_def_t *const def = weapon_def(player->weapon);
    const float spread = (player->aiming ? def->spread_aim : def->spread_hip) + player->spread;
    const float gap = 4.0f + spread / tanf(game->camera.fov * 0.5f * DEG2RAD) * UI_HEIGHT * 0.5f;
    const Color color = player->aiming ? fade(WHITE, 0.95f) : fade(WHITE, 0.6f);
    const float length = 8.0f;
    if (player->weapon != WEAPON_NONE && player->weapon != WEAPON_GRENADE)
    {
        ui_line(cx - gap - length, cy, cx - gap, cy, 2.0f, color);
        ui_line(cx + gap, cy, cx + gap + length, cy, 2.0f, color);
        ui_line(cx, cy - gap - length, cx, cy - gap, 2.0f, color);
        ui_line(cx, cy + gap, cx, cy + gap + length, 2.0f, color);
    }
    ui_rect(cx - 1.5f, cy - 1.5f, 3.0f, 3.0f, color);

    if (game->hud.hit_marker_timer > 0.0f)
    {
        const Color marker = game->hud.hit_marker_kill   ? CLITERAL(Color)
        {
            255, 70, 60, 255
        }
                             : game->hud.hit_marker_head ? CLITERAL(Color)
                             {
                                 255, 220, 100, 255
                             }
                                                         : WHITE;
        const float a = 7.0f;
        const float b = 14.0f;
        ui_line(cx - b, cy - b, cx - a, cy - a, 2.5f, marker);
        ui_line(cx + b, cy - b, cx + a, cy - a, 2.5f, marker);
        ui_line(cx - b, cy + b, cx - a, cy + a, 2.5f, marker);
        ui_line(cx + b, cy + b, cx + a, cy + a, 2.5f, marker);
    }
}

static void draw_damage_arcs(game_t *const game)
{
    const hud_state_t *const hud = &game->hud;
    const float cx = render_ui_width() * 0.5f;
    const float cy = UI_HEIGHT * 0.5f;
    for (int index = 0; index < HUD_DAMAGE_ARCS; ++index)
    {
        if (hud->damage_timer[index] <= 0.0f)
        {
            continue;
        }
        /* Relative to where the camera looks: 0 = ahead (top of screen). */
        const float relative = wrap_angle(hud->damage_angle[index] - game->camera.yaw);
        const float screen_angle = -relative - PI * 0.5f;
        const float alpha = fminf(1.0f, hud->damage_timer[index]);
        for (int segment = -3; segment <= 3; ++segment)
        {
            const float a0 = screen_angle + (float)segment * 0.07f;
            const float a1 = a0 + 0.07f;
            ui_line(cx + cosf(a0) * 90.0f, cy + sinf(a0) * 90.0f, cx + cosf(a1) * 90.0f,
                    cy + sinf(a1) * 90.0f, 6.0f,
                    fade(CLITERAL(Color)
                    {
                        230, 40, 30, 255
                    }
                    ,
                         alpha * (1.0f - fabsf((float)segment) / 4.0f)));
        }
    }
}

static void draw_messages(game_t *const game, const entity_t *const player)
{
    hud_state_t *const hud = &game->hud;
    const float width = render_ui_width();
    const float cx = width * 0.5f;

    /* Notices, newest on top. */
    for (int index = 0; index < HUD_MAX_NOTICES; ++index)
    {
        const hud_notice_t *const notice = &hud->notices[index];
        if (notice->timer <= 0.0f)
        {
            continue;
        }
        hud_text(notice->text, 22.0f, 20.0f + (float)index * 26.0f, 20.0f,
                 fade(notice->color, fminf(1.0f, notice->timer)));
    }

    if (hud->banner_timer > 0.0f)
    {
        const float alpha = fminf(1.0f, hud->banner_timer * 2.0f) *
                            fminf(1.0f, (BANNER_SECONDS - hud->banner_timer) * 4.0f + 0.2f);
        ui_rect(0.0f, 150.0f, width, 92.0f, fade(BLACK, 0.45f * alpha));
        hud_text_centered(hud->banner_title, cx, 160.0f, 46.0f, fade(hud->banner_color, alpha));
        hud_text_centered(hud->banner_text, cx, 210.0f, 22.0f, fade(WHITE, alpha));
    }

    if (hud->district_timer > 0.0f)
    {
        hud_text_centered(
            hud->district_text, cx, 96.0f, 30.0f,
            fade(CLITERAL(Color)
            {
                240, 230, 200, 255
            }
            , fminf(1.0f, hud->district_timer)));
    }

    /* Mission objective and timer. */
    char buffer[160];
    const char *const objective = mission_objective_text(game, buffer, sizeof(buffer));
    if (objective != NULL)
    {
        hud_text_centered(objective, cx, UI_HEIGHT - 92.0f, 22.0f,
                          CLITERAL(Color)
                          {
                              255, 230, 140, 255
                          }
                          );
    }
    const float time_left = mission_time_left(game);
    if (time_left >= 0.0f)
    {
        char timer[32];
        snprintf(timer, sizeof(timer), "%d:%02d", (int)time_left / 60, (int)time_left % 60);
        hud_text_centered(timer, cx, 20.0f, 40.0f,
                          time_left < 15.0f ? CLITERAL(Color)
                          {
                              255, 90, 70, 255
                          }
                          : WHITE);
    }

    /* Dialogue box. */
    if (game->mission.dialogue_line >= 0)
    {
        const mission_def_t *const def = mission_def(game->mission.active);
        if (def != NULL)
        {
            const float box_w = fminf(width - 80.0f, 980.0f);
            const float box_x = cx - box_w * 0.5f;
            ui_rect(0.0f, 0.0f, width, 70.0f, BLACK);
            ui_rect(0.0f, UI_HEIGHT - 70.0f, width, 70.0f, BLACK);
            ui_rect(box_x, UI_HEIGHT - 200.0f, box_w, 112.0f, fade(BLACK, 0.7f));
            hud_text_centered(def->title, cx, 22.0f, 28.0f, CLITERAL(Color)
            {
                255, 210, 90, 255
            }
            );
            hud_text(def->speaker, box_x + 20.0f, UI_HEIGHT - 190.0f, 22.0f,
                     CLITERAL(Color)
                     {
                         255, 190, 90, 255
                     }
                     );
            hud_text(def->lines[game->mission.dialogue_line], box_x + 20.0f, UI_HEIGHT - 158.0f,
                     20.0f, WHITE);
            snprintf(buffer, sizeof(buffer), "[%s] continue", hud_key_interact(game));
            hud_text_right(buffer, box_x + box_w - 16.0f, UI_HEIGHT - 116.0f, 16.0f,
                           CLITERAL(Color)
                           {
                               200, 200, 200, 200
                           }
                           );
        }
        return;
    }

    if (hud->subtitle_timer > 0.0f)
    {
        hud_text_centered(hud->subtitle, cx, UI_HEIGHT - 130.0f, 20.0f,
                          fade(WHITE, fminf(1.0f, hud->subtitle_timer)));
    }

    /* Interaction prompt. */
    char prompt[96];
    if (player_interaction(game, prompt, sizeof(prompt)) != INTERACTION_NONE &&
        player->state == HUMAN_STATE_ACTIVE)
    {
        char line[128];
        snprintf(line, sizeof(line), "[%s] %s", hud_key_interact(game), prompt);
        const float w = text_width(line, 22.0f) + 24.0f;
        ui_rect(cx - w * 0.5f, UI_HEIGHT * 0.5f + 60.0f, w, 34.0f, fade(BLACK, 0.55f));
        hud_text_centered(line, cx, UI_HEIGHT * 0.5f + 66.0f, 22.0f, WHITE);
    }
    else if (player->state == HUMAN_STATE_ACTIVE)
    {
        /* Cover hints, smaller than interactions. */
        const char *const crouch_key = game->input.using_gamepad ? "B" : "C";
        char line[96] = "";
        if (player->in_cover)
        {
            snprintf(line, sizeof(line), "In cover: aim to pop up, [%s] to leave", crouch_key);
        }
        else if (player_cover_available(game, player))
        {
            snprintf(line, sizeof(line), "[%s] Take cover", crouch_key);
        }
        if (line[0] != '\0')
        {
            hud_text_centered(line, cx, UI_HEIGHT * 0.5f + 150.0f, 18.0f, fade(WHITE, 0.8f));
        }
    }
}

/* Co-op: everyone's name, health and whether they are down. */
static void draw_crew(game_t *const game)
{
    if (game_player_count(game) < 2)
    {
        return;
    }
    const float right = render_ui_width() - 22.0f;
    float y = 140.0f;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const player_slot_t *const seat = &game->players[slot];
        if (!seat->active)
        {
            continue;
        }
        const entity_t *const mate = entity_from_handle_const(game, seat->entity);
        const bool alive = mate != NULL && human_alive(mate);
        char line[48];
        snprintf(line, sizeof(line), "%s%s", seat->name, slot == game->local_slot ? " (you)" : "");
        hud_text_right(line, right - 70.0f, y, 16.0f,
                       alive ? seat->color : CLITERAL(Color)
                       {
                           150, 150, 150, 220
                       }
                       );
        if (alive)
        {
            draw_bar(
                right - 62.0f, y + 6.0f, 62.0f, 5.0f, mate->health / fmaxf(1.0f, mate->max_health),
                mate->health < mate->max_health * 0.3f ? CLITERAL(Color)
                {
                    240, 80, 70, 255
                }
                                                       : CLITERAL(Color)
                                                       {
                                                           120, 220, 120, 255
                                                       }
                                                       );
        }
        else
        {
            hud_text_right("down", right, y, 16.0f, CLITERAL(Color)
            {
                240, 90, 80, 230
            }
            );
        }
        y += 20.0f;
    }
}

static void draw_world_labels(game_t *const game, const entity_t *const player)
{
    /* Teammates' names over their heads. */
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const entity_t *const mate = game_slot_player_const(game, slot);
        if (mate == NULL || mate == player)
        {
            continue;
        }
        Vector3 head = entity_lerp_position(mate, game->alpha);
        if (mate->state == HUMAN_STATE_IN_VEHICLE)
        {
            const entity_t *const car = entity_from_handle_const(game, mate->vehicle);
            if (car != NULL)
            {
                head = entity_lerp_position(car, game->alpha);
                head.y += 0.6f;
            }
        }
        head.y += 2.15f;
        const float dx = head.x - player->position.x;
        const float dz = head.z - player->position.z;
        const float distance = sqrtf(dx * dx + dz * dz);
        Vector2 at;
        if (distance > 400.0f || !render_world_to_ui(game, head, &at))
        {
            continue;
        }
        char line[48];
        if (distance > 25.0f)
        {
            snprintf(line, sizeof(line), "%s  %dm", game->players[slot].name, (int)distance);
        }
        else
        {
            snprintf(line, sizeof(line), "%s", game->players[slot].name);
        }
        const float size = distance > 60.0f ? 14.0f : 18.0f;
        const Color color =
            human_alive(mate) ? game->players[slot].color : CLITERAL(Color)
            {
                160, 160, 160, 255
            }
            ;
        hud_text_centered(line, at.x + 1.0f, at.y + 1.0f, size, fade(BLACK, 0.7f));
        hud_text_centered(line, at.x, at.y, size, color);
    }

    /* Floating texts. */
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const p = &game->entities[index];
        if (!entity_is_live(p) || p->kind != ENTITY_KIND_PARTICLE ||
            p->particle_type != PARTICLE_TEXT)
        {
            continue;
        }
        Vector2 at;
        if (!render_world_to_ui(game, p->position, &at))
        {
            continue;
        }
        const float alpha = fminf(1.0f, p->lifetime / p->max_lifetime * 2.0f);
        hud_text_centered(p->text, at.x, at.y, 18.0f, fade(p->color, alpha));
    }
    /* Named targets: name and health bar. */
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const boss = &game->entities[index];
        if (!entity_is_live(boss) || boss->kind != ENTITY_KIND_HUMAN ||
            (boss->flags & ENTITY_FLAG_BOSS) == 0u || !human_alive(boss))
        {
            continue;
        }
        const float dx = boss->position.x - player->position.x;
        const float dz = boss->position.z - player->position.z;
        if (dx * dx + dz * dz > 50.0f * 50.0f)
        {
            continue;
        }
        Vector2 at;
        if (!render_world_to_ui(
                game,
                CLITERAL(Vector3)
                {
                    boss->position.x, boss->position.y + 2.6f, boss->position.z
                }
                ,
                &at))
        {
            continue;
        }
        const mission_def_t *const def = mission_def(game->mission.active);
        const char *name = "Lieutenant";
        if (def != NULL)
        {
            for (int step = 0; step < def->step_count; ++step)
            {
                if (def->steps[step].squad.boss_name != NULL)
                {
                    name = def->steps[step].squad.boss_name;
                }
            }
        }
        hud_text_centered(name, at.x, at.y - 22.0f, 18.0f, CLITERAL(Color)
        {
            255, 120, 100, 255
        }
        );
        draw_bar(at.x - 40.0f, at.y, 80.0f, 5.0f, boss->health / boss->max_health,
                 CLITERAL(Color)
                 {
                     255, 70, 50, 255
                 }
                 );
    }
    if (game->debug_draw)
    {
        for (int index = 0; index < MAX_ENTITIES; ++index)
        {
            const entity_t *const person = &game->entities[index];
            if (!entity_is_live(person) || person->kind != ENTITY_KIND_HUMAN ||
                person->brain_index < 0 || !human_alive(person))
            {
                continue;
            }
            const float dx = person->position.x - player->position.x;
            const float dz = person->position.z - player->position.z;
            if (dx * dx + dz * dz > 40.0f * 40.0f)
            {
                continue;
            }
            Vector2 at;
            if (render_world_to_ui(game,
                                   CLITERAL(Vector3)
                                   {
                                       person->position.x, person->position.y + 2.1f,
                                                      person->position.z
                                                      }
                                                      ,
                                   &at))
            {
                hud_text_centered(ai_debug_state(game, person), at.x, at.y, 14.0f, YELLOW);
            }
        }
    }
}

static void draw_debug_panel(game_t *const game)
{
    char text[160];
    int humans = 0;
    int cars = 0;
    int brains = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        humans += entity->kind == ENTITY_KIND_HUMAN ? 1 : 0;
        cars += entity->kind == ENTITY_KIND_VEHICLE ? 1 : 0;
    }
    for (int brain = 0; brain < MAX_BRAINS; ++brain)
    {
        brains += game->brain_used[brain] ? 1 : 0;
    }
    unsigned int sent = 0u;
    unsigned int received = 0u;
    netgame_rates(game, &sent, &received);
    snprintf(text, sizeof(text),
             "FPS %d  people %d  cars %d  particles %d  brains %d/%d  chunks %d  net %u/%u KB/s",
             GetFPS(), humans, cars, game->hud.particle_count, brains, MAX_BRAINS,
             game->render.chunks_drawn, sent / 1024u, received / 1024u);
    hud_text(text, 240.0f, UI_HEIGHT - 26.0f, 14.0f, YELLOW);
}

void hud_draw(game_t *const game)
{
    ui_scale = render_ui_scale();
    if (game->screen != GAME_SCREEN_PLAYING)
    {
        return;
    }
    entity_t *const player = game_player(game);
    if (player == NULL)
    {
        return;
    }
    draw_world_labels(game, player);
    if (game->mission.dialogue_line < 0 && human_alive(player))
    {
        draw_crosshair(game, player);
        draw_damage_arcs(game);
        draw_minimap_panel(game, player);
        draw_top_right(game);
        draw_crew(game);
        draw_weapon_panel(game, player);
    }
    draw_messages(game, player);
    if (game->debug_draw)
    {
        draw_debug_panel(game);
    }
}
