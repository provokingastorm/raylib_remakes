/*
 * items.c
 * ----------------------------------------------------------------------------
 * Pickups and breakable props (see items.h).
 * ----------------------------------------------------------------------------
 */

#include "items.h"

#include <math.h>
#include <stdio.h>

#include "audio.h"
#include "fighter.h"
#include "game.h"
#include "particles.h"
#include "player.h"

#define PICKUP_POP_SPEED 150.0f
#define PICKUP_BOUNCE 0.35f
#define PICKUP_RADIUS 6.0f
#define PICKUP_BOB_SPEED 4.0f
#define PICKUP_BOB_PIXELS 1.5f
#define PROP_WOBBLE_SPEED 60.0f
#define PROP_WOBBLE_PIXELS 2.0f
#define PROP_DEBRIS_COUNT 10

typedef struct pickup_info_s
{
    const char *name;
    int heal; /* health restored, -1 = full                    */
    int score;
    float meter;
}
pickup_info_t;

static const pickup_info_t pickup_infos[PICKUP_TYPE_COUNT] =
{
    [PICKUP_NONE] =
    {
        "", 0, 0, 0.0f
    }
    ,
    [PICKUP_SODA] =
    {
        "SODA", 20, 50, 0.0f
    }
    ,
    [PICKUP_NOODLES] =
    {
        "NOODLES", 45, 100, 0.0f
    }
    ,
    [PICKUP_FEAST] =
    {
        "FEAST", -1, 500, 0.0f
    }
    ,
    [PICKUP_COIN] =
    {
        "+250", 0, COIN_SCORE, 0.0f
    }
    ,
    [PICKUP_BATTERY] =
    {
        "POWER", 0, 100, 1.0f
    }
    ,
    [PICKUP_EXTRA_LIFE] =
    {
        "1UP", 0, 1000, 0.0f
    }
    ,
}
;

typedef struct prop_info_s
{
    int health;
    float radius;
    float height;
    Color body;
    Color trim;
}
prop_info_t;

static const prop_info_t prop_infos[PROP_TYPE_COUNT] =
{
    [PROP_CRATE] =
    {
        18, 12.0f, 26.0f,
        {
            176, 126, 70, 255
        }
        ,
        {
            120, 80, 44, 255
        }
    }
    ,
    [PROP_BARREL] =
    {
        24, 11.0f, 30.0f,
        {
            170, 60, 44, 255
        }
        ,
        {
            90, 84, 90, 255
        }
    }
    ,
    [PROP_TRASH_CAN] =
    {
        12, 10.0f, 26.0f,
        {
            140, 150, 156, 255
        }
        ,
        {
            96, 104, 110, 255
        }
    }
    ,
}
;

const char *items_pickup_name(const pickup_type_t type)
{
    if (type < 0 || type >= PICKUP_TYPE_COUNT)
    {
        return "";
    }
    return pickup_infos[type].name;
}

/* ========================================================================== */
/* Spawning                                                                   */
/* ========================================================================== */

entity_t *items_spawn_pickup(game_t *const game, const pickup_type_t type, const float x,
                             const float y, const float z)
{
    entity_t *const pickup = entity_spawn(game, ENTITY_KIND_PICKUP);
    if (pickup == NULL)
    {
        return NULL;
    }
    pickup->pickup_type = type;
    pickup->flags |= ENTITY_FLAG_GRAVITY | ENTITY_FLAG_SHADOW | ENTITY_FLAG_CLAMP_TO_FLOOR |
                     ENTITY_FLAG_FRICTION;
    pickup->x = x;
    pickup->y = y;
    pickup->z = z;
    pickup->radius = PICKUP_RADIUS;
    pickup->bounce = PICKUP_BOUNCE;
    if (z > 0.0f)
    {
        pickup->vz = PICKUP_POP_SPEED;
        pickup->on_ground = false;
    }
    pickup->lifetime = PICKUP_LIFETIME_SECONDS;
    pickup->max_lifetime = PICKUP_LIFETIME_SECONDS;
    return pickup;
}

entity_t *items_spawn_prop(game_t *const game, const prop_type_t type, const float x, const float y,
                           const pickup_type_t contents)
{
    entity_t *const prop = entity_spawn(game, ENTITY_KIND_PROP);
    if (prop == NULL)
    {
        return NULL;
    }
    const prop_info_t *const info = &prop_infos[type];
    prop->prop_type = type;
    prop->prop_contents = contents;
    prop->team = TEAM_NEUTRAL;
    prop->flags |= ENTITY_FLAG_HURTABLE | ENTITY_FLAG_SHADOW;
    prop->x = x;
    prop->y = y;
    prop->health = info->health;
    prop->max_health = info->health;
    prop->radius = info->radius;
    prop->height = info->height;
    return prop;
}

void items_break_prop(game_t *const game, entity_t *const prop)
{
    const prop_info_t *const info = &prop_infos[prop->prop_type];
    particles_spawn_debris(game, prop->x, prop->y, prop->height * 0.5f, info->body,
                           PROP_DEBRIS_COUNT);
    particles_spawn_debris(game, prop->x, prop->y, prop->height * 0.5f, info->trim,
                           PROP_DEBRIS_COUNT / 2);
    audio_play(game, SFX_BREAK, 0.1f);
    if (prop->prop_contents != PICKUP_NONE)
    {
        items_spawn_pickup(game, prop->prop_contents, prop->x, prop->y + 1.0f, prop->height * 0.5f);
    }
    entity_destroy(prop);
}

/* ========================================================================== */
/* Collection                                                                 */
/* ========================================================================== */

static void collect(game_t *const game, entity_t *const pickup, entity_t *const player)
{
    const pickup_info_t *const info = &pickup_infos[pickup->pickup_type];

    if (info->heal < 0)
    {
        player->health = player->max_health;
    }
    else if (info->heal > 0)
    {
        player->health += info->heal;
        if (player->health > player->max_health)
        {
            player->health = player->max_health;
        }
    }
    if (info->meter > 0.0f)
    {
        player->special_meter += info->meter;
        if (player->special_meter > SPECIAL_METER_MAX)
        {
            player->special_meter = SPECIAL_METER_MAX;
        }
    }
    player_add_score(game, player, info->score);

    sfx_id_t sound = SFX_PICKUP_FOOD;
    if (pickup->pickup_type == PICKUP_COIN || pickup->pickup_type == PICKUP_BATTERY)
    {
        sound = SFX_PICKUP_COIN;
    }
    if (pickup->pickup_type == PICKUP_EXTRA_LIFE)
    {
        game->players[player->player_index].lives += 1;
        sound = SFX_ONE_UP;
    }
    audio_play(game, sound, 0.0f);
    particles_spawn_text(game, pickup->x, pickup->y, 34.0f, info->name, COLOR_GOLD);
    entity_destroy(pickup);
}

void items_update(game_t *const game, const float delta_seconds)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const item = &game->entities[index];
        if (!entity_is_live(item))
        {
            continue;
        }

        if (item->kind == ENTITY_KIND_PROP)
        {
            item->hit_flash_time =
                item->hit_flash_time > delta_seconds ? item->hit_flash_time - delta_seconds : 0.0f;
            continue;
        }
        if (item->kind != ENTITY_KIND_PICKUP)
        {
            continue;
        }

        item->anim_time += delta_seconds;
        item->lifetime -= delta_seconds;
        if (item->lifetime <= 0.0f)
        {
            entity_destroy(item);
            continue;
        }
        if (item->z > 12.0f)
        {
            continue; /* still flying out of a crate */
        }

        for (int slot = 0; slot < MAX_PLAYERS; ++slot)
        {
            entity_t *const player = player_get_entity(game, slot);
            if (player == NULL || !fighter_is_targetable(player) ||
                fabsf(player->x - item->x) > PICKUP_REACH_X ||
                fabsf(player->y - item->y) > PICKUP_REACH_DEPTH)
            {
                continue;
            }
            collect(game, item, player);
            break;
        }
    }
}

/* ========================================================================== */
/* Drawing                                                                    */
/* ========================================================================== */

static void draw_soda(const Vector2 p)
{
    DrawRectangle((int)p.x - 4, (int)p.y - 11, 8, 11, COLOR_INK);
    DrawRectangle((int)p.x - 3, (int)p.y - 10, 6, 9, (Color)
    {
        220, 50, 50, 255
    }
    );
    DrawRectangle((int)p.x - 3, (int)p.y - 7, 6, 2, RAYWHITE);
    DrawRectangle((int)p.x - 2, (int)p.y - 11, 4, 1, LIGHTGRAY);
}

static void draw_noodles(const Vector2 p)
{
    const Vector2 a =
    {
        p.x - 7.0f, p.y - 12.0f
    }
    ;
    const Vector2 b =
    {
        p.x - 4.0f, p.y
    }
    ;
    const Vector2 c =
    {
        p.x + 4.0f, p.y
    }
    ;
    const Vector2 d =
    {
        p.x + 7.0f, p.y - 12.0f
    }
    ;
    DrawTriangle((Vector2)
    {
        a.x - 1, a.y - 1
    }
    , (Vector2)
    {
        b.x - 1, b.y + 1
    }
    ,
                 (Vector2)
                 {
                     c.x + 1, c.y + 1
                 }
                 , COLOR_INK);
    DrawTriangle((Vector2)
    {
        a.x - 1, a.y - 1
    }
    , (Vector2)
    {
        c.x + 1, c.y + 1
    }
    ,
                 (Vector2)
                 {
                     d.x + 1, d.y - 1
                 }
                 , COLOR_INK);
    DrawTriangle(a, b, c, RAYWHITE);
    DrawTriangle(a, c, d, RAYWHITE);
    DrawRectangle((int)p.x - 6, (int)p.y - 12, 12, 2, (Color)
    {
        210, 50, 50, 255
    }
    );
    DrawLineEx((Vector2)
    {
        p.x - 1, p.y - 11
    }
    , (Vector2)
    {
        p.x + 4, p.y - 18
    }
    , 1.0f,
               (Color)
               {
                   200, 160, 90, 255
               }
               );
    DrawLineEx((Vector2)
    {
        p.x + 1, p.y - 11
    }
    , (Vector2)
    {
        p.x + 6, p.y - 17
    }
    , 1.0f,
               (Color)
               {
                   200, 160, 90, 255
               }
               );
}

static void draw_feast(const Vector2 p)
{
    DrawEllipse((int)p.x, (int)p.y - 2, 10, 4, COLOR_INK);
    DrawEllipse((int)p.x, (int)p.y - 2, 9, 3, RAYWHITE);
    DrawEllipse((int)p.x, (int)p.y - 7, 7, 5, COLOR_INK);
    DrawEllipse((int)p.x, (int)p.y - 7, 6, 4, (Color)
    {
        190, 110, 50, 255
    }
    );
    DrawEllipse((int)p.x - 2, (int)p.y - 9, 2, 1, (Color)
    {
        230, 170, 100, 255
    }
    );
    DrawLineEx((Vector2)
    {
        p.x + 5, p.y - 8
    }
    , (Vector2)
    {
        p.x + 9, p.y - 12
    }
    , 2.0f, RAYWHITE);
}

static void draw_coin(const Vector2 p, const float time)
{
    const float width = fabsf(sinf(time * 5.0f)) * 5.0f + 1.0f;
    DrawEllipse((int)p.x, (int)p.y - 6, width + 1.0f, 6.0f, COLOR_INK);
    DrawEllipse((int)p.x, (int)p.y - 6, width, 5.0f, COLOR_GOLD);
    DrawEllipse((int)p.x, (int)p.y - 6, width * 0.5f, 3.0f, (Color)
    {
        255, 240, 150, 255
    }
    );
}

static void draw_battery(const Vector2 p)
{
    DrawRectangle((int)p.x - 5, (int)p.y - 13, 10, 13, COLOR_INK);
    DrawRectangle((int)p.x - 4, (int)p.y - 12, 8, 11, COLOR_METER);
    DrawRectangle((int)p.x - 2, (int)p.y - 15, 4, 2, COLOR_INK);
    DrawTriangle((Vector2)
    {
        p.x + 1, p.y - 11
    }
    , (Vector2)
    {
        p.x - 3, p.y - 5
    }
    ,
                 (Vector2)
                 {
                     p.x + 1, p.y - 6
                 }
                 , COLOR_GOLD);
    DrawTriangle((Vector2)
    {
        p.x - 1, p.y - 7
    }
    , (Vector2)
    {
        p.x - 1, p.y - 2
    }
    ,
                 (Vector2)
                 {
                     p.x + 3, p.y - 7
                 }
                 , COLOR_GOLD);
}

static void draw_heart(const Vector2 p, const float time)
{
    const float pulse = 1.0f + 0.15f * sinf(time * 8.0f);
    const float r = 3.5f * pulse;
    const Color red =
    {
        235, 60, 80, 255
    }
    ;
    DrawCircleV((Vector2)
    {
        p.x - r * 0.9f, p.y - 9
    }
    , r + 1.0f, COLOR_INK);
    DrawCircleV((Vector2)
    {
        p.x + r * 0.9f, p.y - 9
    }
    , r + 1.0f, COLOR_INK);
    DrawTriangle((Vector2)
    {
        p.x - r * 2.0f - 1, p.y - 8
    }
    , (Vector2)
    {
        p.x, p.y + 1
    }
    ,
                 (Vector2)
                 {
                     p.x + r * 2.0f + 1, p.y - 8
                 }
                 , COLOR_INK);
    DrawCircleV((Vector2)
    {
        p.x - r * 0.9f, p.y - 9
    }
    , r, red);
    DrawCircleV((Vector2)
    {
        p.x + r * 0.9f, p.y - 9
    }
    , r, red);
    DrawTriangle((Vector2)
    {
        p.x - r * 2.0f, p.y - 8
    }
    , (Vector2)
    {
        p.x, p.y
    }
    ,
                 (Vector2)
                 {
                     p.x + r * 2.0f, p.y - 8
                 }
                 , red);
}

void items_draw_pickup(const entity_t *const pickup, const Vector2 screen, const float time)
{
    /* Blink during the last seconds before it disappears. */
    if (pickup->lifetime < PICKUP_BLINK_SECONDS && fmodf(pickup->lifetime, 0.2f) < 0.1f)
    {
        return;
    }
    Vector2 p = screen;
    if (pickup->on_ground)
    {
        p.y -= PICKUP_BOB_PIXELS + PICKUP_BOB_PIXELS * sinf(pickup->anim_time * PICKUP_BOB_SPEED);
    }

    switch (pickup->pickup_type)
    {
    case PICKUP_SODA:
        draw_soda(p);
        break;
    case PICKUP_NOODLES:
        draw_noodles(p);
        break;
    case PICKUP_FEAST:
        draw_feast(p);
        break;
    case PICKUP_COIN:
        draw_coin(p, time);
        break;
    case PICKUP_BATTERY:
        draw_battery(p);
        break;
    case PICKUP_EXTRA_LIFE:
        draw_heart(p, time);
        break;
    default:
        break;
    }
}

static void draw_crate(const Rectangle box, const prop_info_t *const info)
{
    DrawRectangleRec((Rectangle)
    {
        box.x - 1, box.y - 1, box.width + 2, box.height + 2
    }
    , COLOR_INK);
    DrawRectangleRec(box, info->body);
    DrawRectangleLinesEx(box, 2.0f, info->trim);
    DrawLineEx((Vector2)
    {
        box.x + 2, box.y + 2
    }
    ,
               (Vector2)
               {
                   box.x + box.width - 2, box.y + box.height - 2
               }
               , 2.0f, info->trim);
    DrawLineEx((Vector2)
    {
        box.x + box.width - 2, box.y + 2
    }
    ,
               (Vector2)
               {
                   box.x + 2, box.y + box.height - 2
               }
               , 2.0f, info->trim);
}

static void draw_barrel(const Rectangle box, const prop_info_t *const info)
{
    DrawRectangleRounded((Rectangle)
    {
        box.x - 1, box.y - 1, box.width + 2, box.height + 2
    }
    , 0.35f,
                         6, COLOR_INK);
    DrawRectangleRounded(box, 0.35f, 6, info->body);
    for (int band = 1; band <= 2; ++band)
    {
        const float y = box.y + box.height * (float)band / 3.0f;
        DrawRectangle((int)box.x, (int)y - 1, (int)box.width, 2, info->trim);
    }
    DrawRectangle((int)(box.x + box.width * 0.25f), (int)box.y + 2, 2, (int)box.height - 4,
                  (Color)
                  {
                      220, 110, 90, 255
                  }
                  );
}

static void draw_trash_can(const Rectangle box, const prop_info_t *const info)
{
    DrawRectangleRec((Rectangle)
    {
        box.x - 1, box.y, box.width + 2, box.height + 1
    }
    , COLOR_INK);
    DrawRectangleRec((Rectangle)
    {
        box.x, box.y + 1, box.width, box.height - 1
    }
    , info->body);
    for (int ridge = 1; ridge < 4; ++ridge)
    {
        const int x = (int)(box.x + box.width * (float)ridge / 4.0f);
        DrawLine(x, (int)box.y + 4, x, (int)(box.y + box.height) - 2, info->trim);
    }
    DrawRectangle((int)box.x - 3, (int)box.y - 3, (int)box.width + 6, 5, COLOR_INK);
    DrawRectangle((int)box.x - 2, (int)box.y - 2, (int)box.width + 4, 3, info->trim);
    DrawRectangle((int)(box.x + box.width * 0.5f) - 2, (int)box.y - 5, 4, 3, COLOR_INK);
}

void items_draw_prop(const entity_t *const prop, const Vector2 screen)
{
    const prop_info_t *const info = &prop_infos[prop->prop_type];
    float wobble = 0.0f;
    if (prop->hit_flash_time > 0.0f)
    {
        wobble = sinf(prop->hit_flash_time * PROP_WOBBLE_SPEED) * PROP_WOBBLE_PIXELS;
    }
    const float width = prop->radius * 2.0f;
    const Rectangle box =
    {
        screen.x - prop->radius + wobble, screen.y - prop->height, width,
                            prop->height
                            }
                            ;

    switch (prop->prop_type)
    {
    case PROP_CRATE:
        draw_crate(box, info);
        break;
    case PROP_BARREL:
        draw_barrel(box, info);
        break;
    case PROP_TRASH_CAN:
        draw_trash_can(box, info);
        break;
    default:
        break;
    }
    if (prop->hit_flash_time > 0.0f)
    {
        DrawRectangleRec(box, (Color)
        {
            255, 255, 255, 120
        }
        );
    }
}
