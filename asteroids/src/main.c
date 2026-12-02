/*
 * Asteroids - raylib / C99 / MSVC
 *
 * Controls:
 *   Left/Right or A/D  - rotate ship
 *   Up or W             - thrust
 *   Space               - fire
 *   Enter               - restart after game over
 *   Esc                 - quit
 */

#include "raylib.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#if defined(PL_GAME_MODULE_BUILDING)
#include "petelib_game_module.h"
#endif

#define SCREEN_W 960
#define SCREEN_H 720

#define MAX_BULLETS 32
#define MAX_ASTEROIDS 64
#define SHIP_SIZE 14.0f
#define SHIP_TURN_SPEED 4.5f /* radians/sec */
#define SHIP_ACCEL 180.0f
#define SHIP_MAX_SPEED 340.0f
#define SHIP_DRAG 0.55f /* fraction of velocity lost per second */
#define BULLET_SPEED 480.0f
#define BULLET_LIFETIME 1.2f
#define SHIP_INVULN_TIME 2.0f
#define SHIP_RESPAWN_DELAY 1.2f

typedef struct Vec2f
{
    float x, y;
}
Vec2f;

typedef enum AsteroidSize
{
    AST_LARGE = 0,
    AST_MEDIUM,
    AST_SMALL,
    AST_SIZE_COUNT
}
AsteroidSize;

typedef struct Asteroid
{
    bool active;
    Vec2f pos;
    Vec2f vel;
    float rotation;
    float rotSpeed;
    AsteroidSize size;
    Vector2 shape[12];
    int shapeCount;
}
Asteroid;

typedef struct Bullet
{
    bool active;
    Vec2f pos;
    Vec2f vel;
    float life;
}
Bullet;

typedef struct Ship
{
    Vec2f pos;
    Vec2f vel;
    float rotation; /* radians, 0 = pointing up (screen -Y) */
    bool alive;
    bool thrusting;
    float invulnTimer;
    float respawnTimer;
}
Ship;

typedef struct GameState
{
    Ship ship;
    Bullet bullets[MAX_BULLETS];
    Asteroid asteroids[MAX_ASTEROIDS];
    int score;
    int lives;
    int level;
    bool gameOver;
}
GameState;

static float RandRangeF(float lo, float hi)
{
    float t = (float)GetRandomValue(0, 10000) / 10000.0f;
    return lo + t * (hi - lo);
}

static Vec2f Vec2fAdd(Vec2f a, Vec2f b)
{
    Vec2f r =
    {
        a.x + b.x, a.y + b.y
    }
    ;
    return r;
}

static Vec2f Vec2fScale(Vec2f a, float s)
{
    Vec2f r =
    {
        a.x * s, a.y * s
    }
    ;
    return r;
}

static void WrapPosition(Vec2f *p)
{
    if (p->x < 0.0f)
    {
        p->x += (float)SCREEN_W;
    }
    if (p->x >= (float)SCREEN_W)
    {
        p->x -= (float)SCREEN_W;
    }
    if (p->y < 0.0f)
    {
        p->y += (float)SCREEN_H;
    }
    if (p->y >= (float)SCREEN_H)
    {
        p->y -= (float)SCREEN_H;
    }
}

static float AsteroidRadius(AsteroidSize size)
{
    switch (size)
    {
    case AST_LARGE:
        return 46.0f;
    case AST_MEDIUM:
        return 28.0f;
    case AST_SMALL:
        return 14.0f;
    default:
        return 20.0f;
    }
}

static void BuildAsteroidShape(Asteroid *a)
{
    float radius = AsteroidRadius(a->size);
    a->shapeCount = GetRandomValue(8, 12);
    for (int i = 0; i < a->shapeCount; i++)
    {
        float angle = ((float)i / (float)a->shapeCount) * 2.0f * PI;
        float jitter = RandRangeF(0.72f, 1.15f);
        a->shape[i].x = cosf(angle) * radius * jitter;
        a->shape[i].y = sinf(angle) * radius * jitter;
    }
}

static void SpawnAsteroid(GameState *gs, Vec2f pos, AsteroidSize size)
{
    for (int i = 0; i < MAX_ASTEROIDS; i++)
    {
        Asteroid *a = &gs->asteroids[i];
        if (a->active)
        {
            continue;
        }

        a->active = true;
        a->pos = pos;
        a->size = size;

        float speed = RandRangeF(30.0f, 90.0f) + (float)(AST_SMALL - size) * 20.0f;
        float dir = RandRangeF(0.0f, 2.0f * PI);
        a->vel.x = cosf(dir) * speed;
        a->vel.y = sinf(dir) * speed;

        a->rotation = RandRangeF(0.0f, 2.0f * PI);
        a->rotSpeed = RandRangeF(-2.0f, 2.0f);

        BuildAsteroidShape(a);
        return;
    }
}

static void SpawnAsteroidWave(GameState *gs, int count)
{
    for (int i = 0; i < count; i++)
    {
        Vec2f pos;
        /* Spawn along the edges so the ship doesn't start boxed in */
        int edge = GetRandomValue(0, 3);
        switch (edge)
        {
        case 0:
            pos.x = 0.0f;
            pos.y = RandRangeF(0, SCREEN_H);
            break;
        case 1:
            pos.x = (float)SCREEN_W;
            pos.y = RandRangeF(0, SCREEN_H);
            break;
        case 2:
            pos.x = RandRangeF(0, SCREEN_W);
            pos.y = 0.0f;
            break;
        default:
            pos.x = RandRangeF(0, SCREEN_W);
            pos.y = (float)SCREEN_H;
            break;
        }
        SpawnAsteroid(gs, pos, AST_LARGE);
    }
}

static void ResetShip(Ship *ship)
{
    ship->pos.x = SCREEN_W / 2.0f;
    ship->pos.y = SCREEN_H / 2.0f;
    ship->vel.x = 0.0f;
    ship->vel.y = 0.0f;
    ship->rotation = 0.0f;
    ship->alive = true;
    ship->thrusting = false;
    ship->invulnTimer = SHIP_INVULN_TIME;
    ship->respawnTimer = 0.0f;
}

static void InitGame(GameState *gs)
{
    memset(gs, 0, sizeof(*gs));
    ResetShip(&gs->ship);
    gs->score = 0;
    gs->lives = 3;
    gs->level = 1;
    gs->gameOver = false;
    SpawnAsteroidWave(gs, 4 + gs->level);
}

static void FireBullet(GameState *gs)
{
    for (int i = 0; i < MAX_BULLETS; i++)
    {
        if (gs->bullets[i].active)
        {
            continue;
        }

        Vec2f dir =
        {
            sinf(gs->ship.rotation), -cosf(gs->ship.rotation)
        }
        ;
        Vec2f nose = Vec2fAdd(gs->ship.pos, Vec2fScale(dir, SHIP_SIZE));

        gs->bullets[i].active = true;
        gs->bullets[i].pos = nose;
        gs->bullets[i].vel = Vec2fAdd(gs->ship.vel, Vec2fScale(dir, BULLET_SPEED));
        gs->bullets[i].life = BULLET_LIFETIME;
        return;
    }
}

static void UpdateShip(GameState *gs, float dt)
{
    Ship *s = &gs->ship;

    if (!s->alive)
    {
        s->respawnTimer -= dt;
        if (s->respawnTimer <= 0.0f)
        {
            /* Only respawn if it's clear-ish near center; simple approach: just respawn */
            ResetShip(s);
        }
        return;
    }

    if (s->invulnTimer > 0.0f)
    {
        s->invulnTimer -= dt;
    }

    if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A))
    {
        s->rotation -= SHIP_TURN_SPEED * dt;
    }
    if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D))
    {
        s->rotation += SHIP_TURN_SPEED * dt;
    }

    s->thrusting = (IsKeyDown(KEY_UP) || IsKeyDown(KEY_W));
    if (s->thrusting)
    {
        Vec2f dir =
        {
            sinf(s->rotation), -cosf(s->rotation)
        }
        ;
        s->vel = Vec2fAdd(s->vel, Vec2fScale(dir, SHIP_ACCEL * dt));

        float speed = sqrtf(s->vel.x * s->vel.x + s->vel.y * s->vel.y);
        if (speed > SHIP_MAX_SPEED)
        {
            s->vel = Vec2fScale(s->vel, SHIP_MAX_SPEED / speed);
        }
    }

    /* drag */
    float dragFactor = 1.0f - SHIP_DRAG * dt;
    if (dragFactor < 0.0f)
    {
        dragFactor = 0.0f;
    }
    s->vel = Vec2fScale(s->vel, dragFactor);

    s->pos = Vec2fAdd(s->pos, Vec2fScale(s->vel, dt));
    WrapPosition(&s->pos);

    if (IsKeyPressed(KEY_SPACE))
    {
        FireBullet(gs);
    }
}

static void UpdateBullets(GameState *gs, float dt)
{
    for (int i = 0; i < MAX_BULLETS; i++)
    {
        Bullet *b = &gs->bullets[i];
        if (!b->active)
        {
            continue;
        }

        b->life -= dt;
        if (b->life <= 0.0f)
        {
            b->active = false;
            continue;
        }

        b->pos = Vec2fAdd(b->pos, Vec2fScale(b->vel, dt));
        WrapPosition(&b->pos);
    }
}

static void UpdateAsteroids(GameState *gs, float dt)
{
    for (int i = 0; i < MAX_ASTEROIDS; i++)
    {
        Asteroid *a = &gs->asteroids[i];
        if (!a->active)
        {
            continue;
        }

        a->pos = Vec2fAdd(a->pos, Vec2fScale(a->vel, dt));
        a->rotation += a->rotSpeed * dt;
        WrapPosition(&a->pos);
    }
}

static int ScoreForSize(AsteroidSize size)
{
    switch (size)
    {
    case AST_LARGE:
        return 20;
    case AST_MEDIUM:
        return 50;
    case AST_SMALL:
        return 100;
    default:
        return 0;
    }
}

static void BreakAsteroid(GameState *gs, Asteroid *a)
{
    gs->score += ScoreForSize(a->size);

    if (a->size != AST_SMALL)
    {
        AsteroidSize childSize = (AsteroidSize)(a->size + 1);
        for (int c = 0; c < 2; c++)
        {
            SpawnAsteroid(gs, a->pos, childSize);
        }
    }

    a->active = false;
}

static bool CircleHit(Vec2f a, float ra, Vec2f b, float rb)
{
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    float rr = ra + rb;
    return (dx * dx + dy * dy) <= (rr * rr);
}

static void HandleCollisions(GameState *gs)
{
    /* Bullets vs asteroids */
    for (int bi = 0; bi < MAX_BULLETS; bi++)
    {
        Bullet *b = &gs->bullets[bi];
        if (!b->active)
        {
            continue;
        }

        for (int ai = 0; ai < MAX_ASTEROIDS; ai++)
        {
            Asteroid *a = &gs->asteroids[ai];
            if (!a->active)
            {
                continue;
            }

            if (CircleHit(b->pos, 2.0f, a->pos, AsteroidRadius(a->size)))
            {
                b->active = false;
                BreakAsteroid(gs, a);
                break;
            }
        }
    }

    /* Ship vs asteroids */
    Ship *s = &gs->ship;
    if (s->alive && s->invulnTimer <= 0.0f)
    {
        for (int ai = 0; ai < MAX_ASTEROIDS; ai++)
        {
            Asteroid *a = &gs->asteroids[ai];
            if (!a->active)
            {
                continue;
            }

            if (CircleHit(s->pos, SHIP_SIZE * 0.6f, a->pos, AsteroidRadius(a->size)))
            {
                BreakAsteroid(gs, a);
                s->alive = false;
                s->respawnTimer = SHIP_RESPAWN_DELAY;
                gs->lives--;
                if (gs->lives < 0)
                {
                    gs->gameOver = true;
                }
                break;
            }
        }
    }
}

static bool AnyAsteroidsActive(const GameState *gs)
{
    for (int i = 0; i < MAX_ASTEROIDS; i++)
    {
        if (gs->asteroids[i].active)
        {
            return true;
        }
    }
    return false;
}

static void UpdateGame(GameState *gs, float dt)
{
    if (gs->gameOver)
    {
        if (IsKeyPressed(KEY_ENTER))
        {
            InitGame(gs);
        }
        return;
    }

    UpdateShip(gs, dt);
    UpdateBullets(gs, dt);
    UpdateAsteroids(gs, dt);
    HandleCollisions(gs);

    if (!AnyAsteroidsActive(gs))
    {
        gs->level++;
        SpawnAsteroidWave(gs, 4 + gs->level);
    }
}

static void DrawShip(const Ship *s)
{
    if (!s->alive)
    {
        return;
    }

    /* Blink while invulnerable */
    if (s->invulnTimer > 0.0f)
    {
        int blink = (int)(s->invulnTimer * 10.0f) % 2;
        if (blink == 0)
        {
            return;
        }
    }

    float c = cosf(s->rotation);
    float sn = sinf(s->rotation);

    /* Local-space triangle, nose pointing "up" (0,-1) before rotation */
    Vector2 nose =
    {
        0.0f, -SHIP_SIZE
    }
    ;
    Vector2 left =
    {
        -SHIP_SIZE * 0.65f, SHIP_SIZE * 0.75f
    }
    ;
    Vector2 right =
    {
        SHIP_SIZE * 0.65f, SHIP_SIZE * 0.75f
    }
    ;
    Vector2 tail =
    {
        0.0f, SHIP_SIZE * 0.25f
    }
    ;

#define ROTATE_TO_WORLD(p)                                                                         \
    (Vector2){ s->pos.x + ((p).x * c - (p).y * sn), s->pos.y + ((p).x * sn + (p).y * c) }

    Vector2 pNose = ROTATE_TO_WORLD(nose);
    Vector2 pLeft = ROTATE_TO_WORLD(left);
    Vector2 pRight = ROTATE_TO_WORLD(right);
    Vector2 pTail = ROTATE_TO_WORLD(tail);

    DrawTriangleLines(pNose, pLeft, pTail, WHITE);
    DrawTriangleLines(pNose, pTail, pRight, WHITE);

    if (s->thrusting)
    {
        Vector2 flame =
        {
            0.0f, SHIP_SIZE * (1.1f + RandRangeF(0.0f, 0.4f))
        }
        ;
        Vector2 pFlame = ROTATE_TO_WORLD(flame);
        DrawLineV(pTail, pFlame, ORANGE);
    }

#undef ROTATE_TO_WORLD
}

static void DrawAsteroid(const Asteroid *a)
{
    float c = cosf(a->rotation);
    float sn = sinf(a->rotation);

    Vector2 pts[12];
    for (int i = 0; i < a->shapeCount; i++)
    {
        float lx = a->shape[i].x;
        float ly = a->shape[i].y;
        pts[i].x = a->pos.x + (lx * c - ly * sn);
        pts[i].y = a->pos.y + (lx * sn + ly * c);
    }

    for (int i = 0; i < a->shapeCount; i++)
    {
        Vector2 p0 = pts[i];
        Vector2 p1 = pts[(i + 1) % a->shapeCount];
        DrawLineV(p0, p1, LIGHTGRAY);
    }
}

static void DrawGame(const GameState *gs)
{
    BeginDrawing();
    ClearBackground(BLACK);

    for (int i = 0; i < MAX_ASTEROIDS; i++)
    {
        if (gs->asteroids[i].active)
        {
            DrawAsteroid(&gs->asteroids[i]);
        }
    }

    for (int i = 0; i < MAX_BULLETS; i++)
    {
        if (gs->bullets[i].active)
        {
            DrawCircleV((Vector2)
            {
                gs->bullets[i].pos.x, gs->bullets[i].pos.y
            }
            , 2.0f, WHITE);
        }
    }

    DrawShip(&gs->ship);

    /* HUD */
    char buf[64];
    snprintf(buf, sizeof(buf), "Score: %d", gs->score);
    DrawText(buf, 12, 12, 20, WHITE);

    snprintf(buf, sizeof(buf), "Level: %d", gs->level);
    DrawText(buf, 12, 38, 20, WHITE);

    int livesToShow = gs->lives < 0 ? 0 : gs->lives;
    for (int i = 0; i < livesToShow; i++)
    {
        float x = (float)(SCREEN_W - 30 - i * 26);
        float y = 24.0f;
        Vector2 p0 =
        {
            x, y - 10
        }
        ;
        Vector2 p1 =
        {
            x - 8, y + 8
        }
        ;
        Vector2 p2 =
        {
            x + 8, y + 8
        }
        ;
        DrawTriangleLines(p0, p1, p2, WHITE);
    }

    if (gs->gameOver)
    {
        const char *msg = "GAME OVER";
        int w = MeasureText(msg, 48);
        DrawText(msg, (SCREEN_W - w) / 2, SCREEN_H / 2 - 60, 48, RED);

        const char *sub = "Press ENTER to restart";
        int w2 = MeasureText(sub, 20);
        DrawText(sub, (SCREEN_W - w2) / 2, SCREEN_H / 2, 20, LIGHTGRAY);
    }

    EndDrawing();
}

#if !defined(PL_GAME_MODULE_BUILDING)
int main(void)
{
    InitWindow(SCREEN_W, SCREEN_H, "Asteroids - raylib/C99");
    SetTargetFPS(60);
    SetRandomSeed((unsigned int)GetTime());

    GameState gs;
    InitGame(&gs);

    while (!WindowShouldClose())
    {
        float dt = GetFrameTime();
        UpdateGame(&gs, dt);
        DrawGame(&gs);
    }

    CloseWindow();
    return 0;
}
#else
static bool module_configure(int argc, char **argv, void *memory, pl_game_module_config_t *config)
{
    (void)argc;
    (void)argv;
    (void)memory;
    config->windowed = true;
    config->width = SCREEN_W;
    config->height = SCREEN_H;
    config->target_fps = 60;
    snprintf(config->title, sizeof(config->title), "Asteroids - raylib/C99");
    return true;
}
static bool module_init(void *memory)
{
    SetRandomSeed((unsigned int)GetTime());
    InitGame((GameState *)memory);
    return true;
}
static bool module_frame(void *memory, float delta_seconds)
{
    UpdateGame((GameState *)memory, delta_seconds);
    DrawGame((GameState *)memory);
    return true;
}
static void module_shutdown(void *memory)
{
    (void)memory;
}
static int module_exit_code(const void *memory)
{
    (void)memory;
    return 0;
}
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
#endif
