/*
 * render.c
 * ----------------------------------------------------------------------------
 * World renderer (see render.h).
 *
 * Depth sorting
 *   In a belt scroller, whatever stands lower on the screen (larger floor y)
 *   is closer to the camera and must be drawn later.  Every frame the live
 *   entities are gathered into an index list and sorted by floor y; on ties
 *   props draw first and effects last so sparks sit on top of their victim.
 * ----------------------------------------------------------------------------
 */

#include "render.h"

#include <math.h>
#include <stdlib.h>

#include "ai.h"
#include "background.h"
#include "combat.h"
#include "game.h"
#include "items.h"
#include "particles.h"
#include "projectile.h"
#include "rig.h"
#include "roster.h"

#define SHADOW_MAX_HEIGHT     220.0f
#define SHADOW_WIDTH_SCALE    1.25f
#define SHADOW_HEIGHT_RATIO   0.32f

typedef struct draw_item_s
{
    int   index;
    float key;
} draw_item_t;

/* Small tie breaker so layers at the same depth draw in a fixed order. */
static float kind_bias(const entity_kind_t kind)
{
    switch (kind)
    {
        case ENTITY_KIND_PROP:       return 0.00f;
        case ENTITY_KIND_PICKUP:     return 0.01f;
        case ENTITY_KIND_ENEMY:      return 0.02f;
        case ENTITY_KIND_PLAYER:     return 0.03f;
        case ENTITY_KIND_PROJECTILE: return 0.04f;
        case ENTITY_KIND_PARTICLE:   return 0.05f;
        default:                     return 0.0f;
    }
}

static int compare_draw_items(const void *const a, const void *const b)
{
    const float key_a = ((const draw_item_t *)a)->key;
    const float key_b = ((const draw_item_t *)b)->key;
    if (key_a < key_b)
    {
        return -1;
    }
    return key_a > key_b ? 1 : 0;
}

Vector2 render_world_to_screen(const game_t *const game, const float x,
                               const float y, const float z)
{
    Vector2 screen;
    screen.x = floorf(x - game->camera.x + 0.5f);
    screen.y = floorf(y - z + 0.5f);
    return screen;
}

/* Soft oval on the floor; shrinks as the owner rises. */
static void draw_shadow(const game_t *const game, const entity_t *const entity)
{
    const float height = entity->z < SHADOW_MAX_HEIGHT ? entity->z : SHADOW_MAX_HEIGHT;
    const float shrink = 1.0f - height / (SHADOW_MAX_HEIGHT * 1.4f);
    const float width = entity->radius * entity->scale * SHADOW_WIDTH_SCALE * shrink +
                        3.0f;
    const Vector2 center = render_world_to_screen(game, entity->x, entity->y, 0.0f);
    DrawEllipse((int)center.x, (int)center.y, width, width * SHADOW_HEIGHT_RATIO,
                COLOR_SHADOW);
}

static void draw_entity(const game_t *const game, const entity_t *const entity)
{
    const Vector2 screen =
        render_world_to_screen(game, entity->x, entity->y, entity->z);
    switch (entity->kind)
    {
        case ENTITY_KIND_PLAYER:
        case ENTITY_KIND_ENEMY:
            rig_draw_entity(entity, roster_get_look(entity), screen);
            break;
        case ENTITY_KIND_PROJECTILE:
            projectile_draw(entity, screen);
            break;
        case ENTITY_KIND_PICKUP:
            items_draw_pickup(entity, screen, game->time);
            break;
        case ENTITY_KIND_PROP:
            items_draw_prop(entity, screen);
            break;
        case ENTITY_KIND_PARTICLE:
            particles_draw(entity, screen);
            break;
        default:
            break;
    }
}

/* F1 overlay: hurtboxes (green), live hitboxes (red), AI behavior names. */
static void draw_debug(const game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity) || !entity_has_flag(entity, ENTITY_FLAG_FIGHTER))
        {
            continue;
        }
        const float body = entity->radius * entity->scale;
        const float tall = entity->height * entity->scale;
        const Vector2 feet = render_world_to_screen(game, entity->x, entity->y,
                                                    entity->z);
        DrawRectangleLines((int)(feet.x - body), (int)(feet.y - tall),
                           (int)(body * 2.0f), (int)tall,
                           combat_is_hittable(entity) ? GREEN : DARKGREEN);

        if (entity->state == FIGHTER_STATE_ATTACK)
        {
            const attack_def_t *const attack = combat_get_attack(entity->attack_id);
            if (attack->reach_max > 0.0f)
            {
                const float scale = entity->scale * entity->reach_scale;
                const float near = attack->reach_min * scale;
                const float far = attack->reach_max * scale;
                const bool active =
                    combat_get_phase(entity, NULL) == ATTACK_PHASE_ACTIVE;
                const float left = entity->facing > 0 ? feet.x + near : feet.x - far;
                const float top = feet.y - attack->z_max * entity->scale;
                const float height = (attack->z_max - attack->z_min) * entity->scale;
                DrawRectangleLines((int)left, (int)top, (int)(far - near),
                                   (int)height, active ? RED : MAROON);
            }
        }
        if (entity->kind == ENTITY_KIND_ENEMY)
        {
            DrawText(ai_debug_behavior_name(game, entity),
                     (int)feet.x - 20, (int)(feet.y - tall) - 10, 10,
                     entity->ai_has_token ? YELLOW : RAYWHITE);
        }
    }
}

void render_world(game_t *const game)
{
    static draw_item_t items[MAX_ENTITIES];
    const stage_theme_t theme = level_get_stage(game->level.stage_index)->theme;

    Camera2D shake = { 0 };
    shake.offset = game->camera.shake_offset;
    shake.zoom = 1.0f;
    BeginMode2D(shake);

    background_draw(theme, game->camera.x, game->time);

    int count = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        if (entity_has_flag(entity, ENTITY_FLAG_SHADOW))
        {
            draw_shadow(game, entity);
        }
        items[count].index = index;
        items[count].key = entity->y + kind_bias(entity->kind);
        ++count;
    }
    qsort(items, (size_t)count, sizeof(items[0]), compare_draw_items);
    for (int item = 0; item < count; ++item)
    {
        draw_entity(game, &game->entities[items[item].index]);
    }

    background_draw_foreground(theme, game->camera.x, game->time);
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
    float scale = fminf(window_width / (float)VIRTUAL_WIDTH,
                        window_height / (float)VIRTUAL_HEIGHT);
    if (scale >= 1.0f)
    {
        scale = floorf(scale); /* whole pixels when the window allows it */
    }
    const float width = (float)VIRTUAL_WIDTH * scale;
    const float height = (float)VIRTUAL_HEIGHT * scale;

    const Rectangle source = { 0.0f, 0.0f, (float)VIRTUAL_WIDTH,
                               -(float)VIRTUAL_HEIGHT };
    const Rectangle dest = { floorf((window_width - width) * 0.5f),
                             floorf((window_height - height) * 0.5f), width, height };
    DrawTexturePro(game->target.texture, source, dest, (Vector2){ 0.0f, 0.0f },
                   0.0f, WHITE);
}
