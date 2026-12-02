#include "raylib.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef PL_GAME_MODULE_BUILDING
#include "petelib_game_module.h"
#endif

#define SCREEN_WIDTH 960
#define SCREEN_HEIGHT 720
#define TARGET_FPS 60
#define WORLD_TOP 0.0f
#define WORLD_BOTTOM 690.0f
#define FLOOR_SPACING 92.0f
#define FLOOR_COUNT 74
#define MAX_PLATFORMS (FLOOR_COUNT * 2 + 1)
#define MAX_ENEMIES 16
#define MAX_BONUSES 12
#define PLAYER_COUNT 2
#define PLAYER_SIZE 56.0f
#define GRAVITY 1150.0f
#define JUMP_SPEED 530.0f
#define PLAYER_SPEED 260.0f
#define HAMMER_TIME 0.20f
#define HAMMER_COOLDOWN 0.36f
#define SCREEN_TITLE "Snow Climbers"

typedef enum ScreenMode
{
    SCREEN_TITLE_MODE,
    SCREEN_PLAYING,
    SCREEN_GAME_OVER,
    SCREEN_VICTORY
}
ScreenMode;

typedef struct Platform
{
    Rectangle bounds;
    int ice;
}
Platform;

typedef struct Climber
{
    Vector2 position; /* Bottom-center in world coordinates. */
    Vector2 velocity;
    int lives;
    int score;
    int facing;
    int player_index;
    bool grounded;
    bool active;
    bool was_jump_down;
    bool was_attack_down;
    float hammer_timer;
    float hammer_cooldown;
    float invulnerable_timer;
    float animation_time;
}
Climber;

typedef struct Enemy
{
    Vector2 position;
    float velocity_x;
    int direction;
    bool active;
    bool toppled;
    float topple_timer;
    float animation_time;
}
Enemy;

typedef struct Bonus
{
    Vector2 position;
    int sprite;
    bool active;
    float bob_time;
}
Bonus;

typedef struct GameState
{
    Texture2D sheet;
    Platform platforms[MAX_PLATFORMS];
    Enemy enemies[MAX_ENEMIES];
    Bonus bonuses[MAX_BONUSES];
    Climber players[PLAYER_COUNT];
    ScreenMode mode;
    float camera_y;
    float elapsed_time;
    int active_players;
    int level;
    int shared_score;
    bool assets_loaded;
}
GameState;

static Rectangle sprite_rect(float x, float y, float width, float height)
{
    return (Rectangle)
    {
        x, y, width, height
    }
    ;
}

static void draw_sprite(const GameState *game, Rectangle source, Rectangle destination, Color tint)
{
    DrawTexturePro(game->sheet, source, destination, (Vector2)
    {
        0.0f, 0.0f
    }
    , 0.0f, tint);
}

static float clampf(float value, float minimum, float maximum)
{
    if (value < minimum)
        return minimum;
    if (value > maximum)
        return maximum;
    return value;
}

static void make_world(GameState *game)
{
    memset(game->platforms, 0, sizeof(game->platforms));
    game->platforms[0] = (Platform)
    {
        {
            0.0f, WORLD_BOTTOM, SCREEN_WIDTH, 34.0f
        }
        , 1
    }
    ;
    for (int row = 1; row < FLOOR_COUNT; ++row)
    {
        const float y = WORLD_BOTTOM - row * FLOOR_SPACING;
        /* The ledges zig-zag up the mountain. Each jump can reach the next one. */
        const int x = 42 + ((row * 197 + (row / 4) * 83) % 618);
        const float width = (row % 5 == 0) ? 326.0f : 270.0f;
        game->platforms[row] = (Platform)
        {
            {
                (float)x, y, width, 30.0f
            }
            , (row % 3 != 0)
        }
        ;

        if (row % 6 == 3)
        {
            /* A shorter side ledge makes route choices and catches misses. */
            const int side_x = x < SCREEN_WIDTH / 2 ? 648 : 42;
            game->platforms[row + FLOOR_COUNT] =
                (Platform)
                {
                    {
                        (float)side_x, y + 38.0f, 206.0f, 25.0f
                    }
                    , 1
                }
                ;
        }
    }
}

static void spawn_climbers(GameState *game)
{
    for (int i = 0; i < PLAYER_COUNT; ++i)
    {
        Climber *player = &game->players[i];
        memset(player, 0, sizeof(*player));
        player->position = (Vector2)
        {
            i == 0 ? 360.0f : 510.0f, 650.0f
        }
        ;
        player->lives = 3;
        player->facing = i == 0 ? 1 : -1;
        player->player_index = i;
        player->active = i < game->active_players;
    }

    memset(game->enemies, 0, sizeof(game->enemies));
    for (int i = 0; i < MAX_ENEMIES; ++i)
    {
        const int row = 4 + i * 4;
        if (row >= FLOOR_COUNT)
            break;
        const Platform *platform = &game->platforms[row];
        Enemy *enemy = &game->enemies[i];
        enemy->position =
            (Vector2)
            {
                platform->bounds.x + 40.0f + (i * 37) % 125, platform->bounds.y - 27.0f
            }
            ;
        enemy->direction = (i % 2 == 0) ? 1 : -1;
        enemy->velocity_x = 45.0f + (i % 3) * 12.0f;
        enemy->active = true;
    }

    memset(game->bonuses, 0, sizeof(game->bonuses));
    for (int i = 0; i < MAX_BONUSES; ++i)
    {
        const int row = 2 + i * 6;
        if (row >= FLOOR_COUNT)
            break;
        const Platform *platform = &game->platforms[row];
        game->bonuses[i].position = (Vector2)
        {
            platform->bounds.x + platform->bounds.width * 0.52f,
                                               platform->bounds.y - 38.0f
                                               }
                                               ;
        game->bonuses[i].sprite = i % 8;
        game->bonuses[i].active = true;
    }
}

static void reset_round(GameState *game)
{
    game->camera_y = 0.0f;
    game->elapsed_time = 0.0f;
    game->level = 1;
    game->shared_score = 0;
    make_world(game);
    spawn_climbers(game);
    game->mode = SCREEN_PLAYING;
}

static bool load_assets(GameState *game)
{
    char path[512];
    snprintf(path, sizeof(path), "%sassets/ice_climber.png", GetApplicationDirectory());
    game->sheet = LoadTexture(path);
    game->assets_loaded = game->sheet.id != 0;
    if (game->assets_loaded)
    {
        SetTextureFilter(game->sheet, TEXTURE_FILTER_POINT);
    }
    return game->assets_loaded;
}

static void unload_assets(GameState *game)
{
    if (game->assets_loaded)
        UnloadTexture(game->sheet);
    game->assets_loaded = false;
}

static bool key_down(int player_index, bool jump)
{
    if (player_index == 0)
    {
        return jump ? (IsKeyDown(KEY_SPACE) || IsKeyDown(KEY_W))
                    : (IsKeyDown(KEY_Z) || IsKeyDown(KEY_LEFT_CONTROL));
    }
    return jump ? (IsKeyDown(KEY_UP) || IsKeyDown(KEY_RIGHT_SHIFT))
                : (IsKeyDown(KEY_ENTER) || IsKeyDown(KEY_RIGHT_CONTROL));
}

static float horizontal_input(int player_index)
{
    if (player_index == 0)
    {
        return (float)IsKeyDown(KEY_D) - (float)IsKeyDown(KEY_A);
    }
    return (float)IsKeyDown(KEY_RIGHT) - (float)IsKeyDown(KEY_LEFT);
}

static Rectangle player_bounds(const Climber *player)
{
    return (Rectangle)
    {
        player->position.x - PLAYER_SIZE * 0.30f,
                        player->position.y - PLAYER_SIZE * 0.83f, PLAYER_SIZE * 0.60f,
                        PLAYER_SIZE * 0.80f
                        }
                        ;
}

static void hit_player(GameState *game, Climber *player)
{
    if (player->invulnerable_timer > 0.0f || player->lives <= 0)
        return;
    player->lives--;
    player->invulnerable_timer = 1.8f;
    player->velocity = (Vector2)
    {
        -player->facing * 190.0f, -260.0f
    }
    ;
    if (player->lives <= 0)
    {
        player->active = false;
        if (!game->players[1 - player->player_index].active)
        {
            game->mode = SCREEN_GAME_OVER;
        }
    }
}

static void update_player(GameState *game, Climber *player, float dt)
{
    if (!player->active)
        return;
    const float horizontal = horizontal_input(player->player_index);
    const bool jump_pressed = key_down(player->player_index, true);
    const bool attack_pressed = key_down(player->player_index, false);
    player->animation_time += dt;
    player->hammer_timer = fmaxf(0.0f, player->hammer_timer - dt);
    player->hammer_cooldown = fmaxf(0.0f, player->hammer_cooldown - dt);
    player->invulnerable_timer = fmaxf(0.0f, player->invulnerable_timer - dt);

    player->velocity.x = horizontal * PLAYER_SPEED;
    if (horizontal != 0.0f)
        player->facing = horizontal > 0.0f ? 1 : -1;
    if (jump_pressed && !player->was_jump_down && player->grounded)
    {
        player->velocity.y = -JUMP_SPEED;
        player->grounded = false;
    }
    if (attack_pressed && !player->was_attack_down && player->hammer_cooldown <= 0.0f)
    {
        player->hammer_timer = HAMMER_TIME;
        player->hammer_cooldown = HAMMER_COOLDOWN;
    }
    player->was_jump_down = jump_pressed;
    player->was_attack_down = attack_pressed;

    const float old_bottom = player->position.y;
    player->velocity.y = fminf(player->velocity.y + GRAVITY * dt, 820.0f);
    player->position.x += player->velocity.x * dt;
    player->position.y += player->velocity.y * dt;
    player->position.x = clampf(player->position.x, 22.0f, SCREEN_WIDTH - 22.0f);
    player->grounded = false;

    for (int i = 0; i < MAX_PLATFORMS; ++i)
    {
        const Platform *platform = &game->platforms[i];
        if (platform->bounds.width <= 0.0f || player->velocity.y < 0.0f)
            continue;
        if (old_bottom <= platform->bounds.y && player->position.y >= platform->bounds.y &&
            player->position.x + 17.0f > platform->bounds.x &&
            player->position.x - 17.0f < platform->bounds.x + platform->bounds.width)
        {
            player->position.y = platform->bounds.y;
            player->velocity.y = 0.0f;
            player->grounded = true;
        }
    }

    if (player->position.y > WORLD_BOTTOM + 260.0f)
    {
        hit_player(game, player);
        player->position = (Vector2)
        {
            SCREEN_WIDTH * 0.5f, WORLD_BOTTOM - 45.0f
        }
        ;
        player->velocity = (Vector2)
        {
            0.0f, 0.0f
        }
        ;
        player->grounded = true;
    }

    if (player->hammer_timer > 0.0f)
    {
        const float hammer_x = player->position.x + player->facing * 36.0f;
        for (int i = 0; i < MAX_ENEMIES; ++i)
        {
            Enemy *enemy = &game->enemies[i];
            if (enemy->active && !enemy->toppled && fabsf(enemy->position.x - hammer_x) < 40.0f &&
                fabsf(enemy->position.y - (player->position.y - 28.0f)) < 38.0f)
            {
                enemy->toppled = true;
                enemy->topple_timer = 0.8f;
                game->shared_score += 300;
                player->score += 300;
            }
        }
    }

    const Rectangle bounds = player_bounds(player);
    for (int i = 0; i < MAX_BONUSES; ++i)
    {
        Bonus *bonus = &game->bonuses[i];
        const Rectangle bonus_bounds =
        {
            bonus->position.x - 14.0f, bonus->position.y - 14.0f,
                                         28.0f, 28.0f
                                         }
                                         ;
        if (bonus->active && CheckCollisionRecs(bounds, bonus_bounds))
        {
            bonus->active = false;
            game->shared_score += 500;
            player->score += 500;
        }
    }
}

static void update_enemies(GameState *game, float dt)
{
    for (int i = 0; i < MAX_ENEMIES; ++i)
    {
        Enemy *enemy = &game->enemies[i];
        if (!enemy->active)
            continue;
        enemy->animation_time += dt;
        if (enemy->toppled)
        {
            enemy->topple_timer -= dt;
            enemy->position.x += enemy->direction * 190.0f * dt;
            if (enemy->topple_timer <= 0.0f)
                enemy->active = false;
            continue;
        }

        enemy->position.x += enemy->direction * enemy->velocity_x * dt;
        const Platform *floor = NULL;
        for (int p = 0; p < MAX_PLATFORMS; ++p)
        {
            const Platform *candidate = &game->platforms[p];
            if (candidate->bounds.width > 0.0f &&
                fabsf(candidate->bounds.y - (enemy->position.y + 27.0f)) < 7.0f &&
                enemy->position.x >= candidate->bounds.x - 6.0f &&
                enemy->position.x <= candidate->bounds.x + candidate->bounds.width + 6.0f)
            {
                floor = candidate;
                break;
            }
        }
        if (floor == NULL || enemy->position.x < floor->bounds.x + 8.0f ||
            enemy->position.x > floor->bounds.x + floor->bounds.width - 8.0f)
        {
            enemy->direction *= -1;
        }
        enemy->position.x = clampf(enemy->position.x, 8.0f, SCREEN_WIDTH - 8.0f);

        const Rectangle enemy_bounds =
        {
            enemy->position.x - 14.0f, enemy->position.y - 17.0f,
                                         28.0f, 28.0f
                                         }
                                         ;
        for (int p = 0; p < PLAYER_COUNT; ++p)
        {
            Climber *player = &game->players[p];
            if (player->active && CheckCollisionRecs(player_bounds(player), enemy_bounds))
            {
                hit_player(game, player);
            }
        }
    }
}

static void update_game(GameState *game, float dt)
{
    if (game->mode == SCREEN_TITLE_MODE)
    {
        if (IsKeyPressed(KEY_C))
            game->active_players = game->active_players == 1 ? 2 : 1;
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE))
            reset_round(game);
        return;
    }
    if (game->mode == SCREEN_GAME_OVER || game->mode == SCREEN_VICTORY)
    {
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE))
        {
            game->mode = SCREEN_TITLE_MODE;
            game->active_players = 1;
        }
        return;
    }

    game->elapsed_time += dt;
    for (int p = 0; p < PLAYER_COUNT; ++p)
        update_player(game, &game->players[p], dt);
    update_enemies(game, dt);

    float highest = WORLD_BOTTOM;
    for (int p = 0; p < PLAYER_COUNT; ++p)
    {
        if (game->players[p].active && game->players[p].position.y < highest)
            highest = game->players[p].position.y;
    }
    const float camera_top = WORLD_BOTTOM - (FLOOR_COUNT - 1) * FLOOR_SPACING;
    const float desired_camera = clampf(highest - SCREEN_HEIGHT * 0.62f, camera_top, WORLD_TOP);
    game->camera_y += (desired_camera - game->camera_y) * fminf(1.0f, dt * 5.0f);
    game->level = 1 + (int)((WORLD_BOTTOM - highest) / 680.0f);

    if (highest < WORLD_BOTTOM - (FLOOR_COUNT - 2) * FLOOR_SPACING)
        game->mode = SCREEN_VICTORY;
}

static void draw_platform(const GameState *game, const Platform *platform, float y)
{
    if (platform->bounds.width <= 0.0f)
        return;
    const float tile = 48.0f;
    const Rectangle source =
        platform->ice ? sprite_rect(0, 235, 16, 16) : sprite_rect(0, 283, 16, 16);
    const Rectangle edge =
        platform->ice ? sprite_rect(32, 219, 16, 16) : sprite_rect(48, 283, 16, 16);
    DrawRectangle((int)platform->bounds.x, (int)y, (int)platform->bounds.width,
                  (int)platform->bounds.height,
                  platform->ice ? (Color)
                  {
                      125, 211, 255, 255
                  }
                  : (Color)
                  {
                      111, 69, 34, 255
                  }
                  );
    for (float x = platform->bounds.x; x < platform->bounds.x + platform->bounds.width; x += tile)
    {
        const float width = fminf(tile, platform->bounds.x + platform->bounds.width - x);
        draw_sprite(game, x < platform->bounds.x + 2.0f ? edge : source,
                    (Rectangle)
                    {
                        x, y, width, tile
                    }
                    , WHITE);
    }
}

static void draw_player(const GameState *game, const Climber *player)
{
    if (!player->active ||
        (player->invulnerable_timer > 0.0f && ((int)(player->invulnerable_timer * 12.0f) & 1)))
        return;
    const int frame = ((int)(player->animation_time * 8.0f) & 1);
    Rectangle source = sprite_rect(frame ? 38.0f : 0.0f, 0.0f, 30.0f, 38.0f);
    Rectangle destination =
    {
        player->position.x - PLAYER_SIZE * 0.5f,
                              player->position.y - PLAYER_SIZE, PLAYER_SIZE, PLAYER_SIZE
                              }
                              ;
    if (player->facing < 0)
        source.width = -source.width;
    if (player->hammer_timer > 0.0f)
    {
        destination.y -= 1.0f;
        destination.width += 8.0f;
    }
    draw_sprite(game, source, destination,
                player->player_index == 0 ? WHITE : (Color)
                {
                    255, 255, 255, 255
                }
                );
}

static void draw_enemy(const GameState *game, const Enemy *enemy)
{
    if (!enemy->active)
        return;
    Rectangle source =
        sprite_rect(242.0f + (float)(((int)(enemy->animation_time * 6.0f) & 1) * 30), 91, 30, 36);
    Rectangle destination =
    {
        enemy->position.x - 23, enemy->position.y - 30, 46, 40
    }
    ;
    if (enemy->direction < 0)
        source.width = -source.width;
    if (enemy->toppled)
        destination.y += 7.0f;
    draw_sprite(game, source, destination, WHITE);
}

static void draw_bonus(const GameState *game, Bonus *bonus)
{
    if (!bonus->active)
        return;
    static const int source_x[8] =
    {
        112, 145, 178, 211, 244, 277, 310, 343
    }
    ;
    static const int source_y[8] =
    {
        350, 350, 350, 350, 350, 350, 350, 350
    }
    ;
    bonus->bob_time += GetFrameTime();
    const float y = bonus->position.y + sinf(bonus->bob_time * 4.0f) * 3.0f;
    draw_sprite(game,
                sprite_rect((float)source_x[bonus->sprite], (float)source_y[bonus->sprite], 30, 35),
                (Rectangle)
                {
                    bonus->position.x - 21, y - 24, 42, 42
                }
                , WHITE);
}

static void draw_hud(const GameState *game)
{
    DrawRectangle(0, 0, SCREEN_WIDTH, 58, (Color)
    {
        8, 28, 75, 225
    }
    );
    DrawText(TextFormat("SCORE %06d", game->shared_score), 24, 14, 28, RAYWHITE);
    DrawText(TextFormat("MOUNTAIN %02d", game->level), 376, 17, 23, (Color)
    {
        126, 220, 255, 255
    }
    );
    DrawText(TextFormat("TIME %03d", (int)game->elapsed_time), 694, 17, 23, RAYWHITE);
    for (int p = 0; p < game->active_players; ++p)
    {
        const Climber *player = &game->players[p];
        DrawText(TextFormat("P%d", p + 1), 826 + p * 64, 18, 20, p == 0 ? SKYBLUE : GOLD);
        for (int life = 0; life < player->lives; ++life)
        {
            draw_sprite(game, sprite_rect(560, 425, 24, 28),
                        (Rectangle)
                        {
                            825 + p * 64 + life * 15.0f, 38, 17, 20
                        }
                        , WHITE);
        }
    }
}

static void draw_backdrop(void)
{
    ClearBackground((Color)
    {
        102, 202, 249, 255
    }
    );
    DrawRectangleGradientV(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, (Color)
    {
        79, 178, 238, 255
    }
    ,
                           (Color)
                           {
                               226, 247, 255, 255
                           }
                           );
    for (int i = 0; i < 4; ++i)
    {
        const int x = i * 280 - 70;
        DrawTriangle((Vector2)
        {
            (float)x, 530
        }
        , (Vector2)
        {
            (float)(x + 180), 210
        }
        ,
                     (Vector2)
                     {
                         (float)(x + 380), 530
                     }
                     , (Color)
                     {
                         185, 235, 255, 220
                     }
                     );
        DrawTriangle((Vector2)
        {
            (float)(x + 120), 410
        }
        , (Vector2)
        {
            (float)(x + 180), 210
        }
        ,
                     (Vector2)
                     {
                         (float)(x + 245), 410
                     }
                     , WHITE);
    }
}

static void draw_game(GameState *game)
{
    draw_backdrop();
    for (int i = 0; i < MAX_PLATFORMS; ++i)
    {
        Platform *platform = &game->platforms[i];
        const float y = platform->bounds.y - game->camera_y;
        if (y > -70.0f && y < SCREEN_HEIGHT + 70.0f)
            draw_platform(game, platform, y);
    }
    for (int i = 0; i < MAX_BONUSES; ++i)
    {
        Bonus *bonus = &game->bonuses[i];
        if (bonus->active && bonus->position.y - game->camera_y > -70.0f &&
            bonus->position.y - game->camera_y < SCREEN_HEIGHT + 70.0f)
        {
            const float old_y = bonus->position.y;
            bonus->position.y -= game->camera_y;
            draw_bonus(game, bonus);
            bonus->position.y = old_y;
        }
    }
    for (int i = 0; i < MAX_ENEMIES; ++i)
    {
        Enemy enemy = game->enemies[i];
        enemy.position.y -= game->camera_y;
        draw_enemy(game, &enemy);
    }
    for (int p = 0; p < PLAYER_COUNT; ++p)
    {
        Climber player = game->players[p];
        player.position.y -= game->camera_y;
        draw_player(game, &player);
    }
    draw_hud(game);
}

static void draw_title(const GameState *game)
{
    draw_backdrop();
    draw_sprite(game, sprite_rect(0, 434, 440, 150), (Rectangle)
    {
        100, 96, 550, 188
    }
    , WHITE);
    DrawText("A MOUNTAIN CLIMBING ARCADE ADVENTURE", 148, 320, 22, (Color)
    {
        16, 52, 123, 255
    }
    );
    DrawText("1 PLAYER", 345, 394, 28, game->active_players == 1 ? GOLD : WHITE);
    DrawText("2 PLAYERS", 480, 394, 28, game->active_players == 2 ? GOLD : WHITE);
    DrawText("PRESS C TO CHOOSE PLAYERS", 322, 438, 18, DARKBLUE);
    DrawText("ENTER / SPACE  START", 350, 492, 22, WHITE);
    DrawText("P1: A/D MOVE   SPACE JUMP   Z HAMMER", 260, 555, 18, (Color)
    {
        9, 50, 119, 255
    }
    );
    DrawText("P2: ARROWS MOVE   UP JUMP   ENTER HAMMER", 229, 583, 18, (Color)
    {
        9, 50, 119, 255
    }
    );
    draw_sprite(game, sprite_rect(0, 0, 30, 38), (Rectangle)
    {
        140, 581, 60, 70
    }
    , WHITE);
    draw_sprite(game, sprite_rect(38, 0, 30, 38), (Rectangle)
    {
        765, 571, 60, 70
    }
    , WHITE);
}

static void draw_end_screen(const GameState *game)
{
    draw_backdrop();
    DrawRectangle(130, 176, 700, 350, (Color)
    {
        8, 33, 92, 225
    }
    );
    const char *title = game->mode == SCREEN_VICTORY ? "SUMMIT REACHED!" : "GAME OVER";
    DrawText(title, 248, 231, 48, game->mode == SCREEN_VICTORY ? GOLD : RAYWHITE);
    DrawText(TextFormat("FINAL SCORE  %06d", game->shared_score), 305, 324, 28, SKYBLUE);
    DrawText("PRESS ENTER TO CLIMB AGAIN", 286, 411, 25, RAYWHITE);
    DrawText("THANKS FOR PLAYING SNOW CLIMBERS", 297, 475, 18, LIGHTGRAY);
}

static void render_frame(GameState *game)
{
    BeginDrawing();
    if (game->mode == SCREEN_PLAYING)
        draw_game(game);
    else if (game->mode == SCREEN_TITLE_MODE)
        draw_title(game);
    else
        draw_end_screen(game);
    EndDrawing();
}

static bool module_configure(int argc, char **argv, void *memory, pl_game_module_config_t *config)
{
    (void)argc;
    (void)argv;
    (void)memory;
    config->windowed = true;
    config->width = SCREEN_WIDTH;
    config->height = SCREEN_HEIGHT;
    config->target_fps = TARGET_FPS;
    config->exit_key = KEY_NULL;
    config->window_flags = FLAG_VSYNC_HINT;
    config->audio_device = false;
    snprintf(config->title, sizeof(config->title), "%s", SCREEN_TITLE);
    return true;
}

static bool module_init(void *memory)
{
    GameState *game = (GameState *)memory;
    game->active_players = 1;
    game->mode = SCREEN_TITLE_MODE;
    return load_assets(game);
}

static bool module_frame(void *memory, float delta_seconds)
{
    GameState *game = (GameState *)memory;
    const float dt = clampf(delta_seconds, 0.0f, 1.0f / 20.0f);
    update_game(game, dt);
    render_frame(game);
    return true;
}

static void module_shutdown(void *memory)
{
    unload_assets((GameState *)memory);
}

static int module_exit_code(const void *memory)
{
    (void)memory;
    return 0;
}

#ifdef PL_GAME_MODULE_BUILDING
static const pl_game_module_api_t game_api =
{
    PL_GAME_MODULE_API_VERSION,
                                               1,
                                               sizeof(GameState),
                                               module_configure,
                                               module_init,
                                               module_frame,
                                               module_shutdown,
                                               module_exit_code
                                               }
                                               ;
PL_GAME_MODULE_DEFINE_ENTRY(&game_api)
#else
int main(void)
{
    SetConfigFlags(FLAG_VSYNC_HINT);
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, SCREEN_TITLE);
    SetTargetFPS(TARGET_FPS);
    GameState game =
    {
        0
    }
    ;
    if (!module_init(&game))
    {
        TraceLog(LOG_FATAL, "Could not load assets/ice_climber.png");
        CloseWindow();
        return 1;
    }
    game.active_players = 1;
    game.mode = SCREEN_TITLE_MODE;
    while (!WindowShouldClose())
    {
        const float dt = clampf(GetFrameTime(), 0.0f, 1.0f / 20.0f);
        update_game(&game, dt);
        render_frame(&game);
    }
    module_shutdown(&game);
    CloseWindow();
    return 0;
}
#endif
