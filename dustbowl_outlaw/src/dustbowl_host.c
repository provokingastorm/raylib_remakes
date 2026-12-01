/*
 * dustbowl_host.c
 * ----------------------------------------------------------------------------
 * Program entry point.  Owns everything that must outlive a hot reload: the
 * window, the main loop and the game's memory.  The game itself is reached
 * only through dustbowl_api_t (see dustbowl_api.h).
 *
 * With DUSTBOWL_HOT_RELOAD the game code lives in a shared library next to
 * this executable and is reloaded whenever it is rebuilt.  Without it the
 * game is linked in and nothing is ever reloaded.
 * ----------------------------------------------------------------------------
 */

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "raylib.h"

#include "dustbowl_api.h"

#if defined(DUSTBOWL_HOT_RELOAD)
#include "petelib_hot_reload.h"
#endif

/* Plenty for game_t; the host refuses to run a build that needs more. */
#define GAME_MEMORY_BYTES        (4 * 1024 * 1024)
#define HOST_PATH_MAX            512
#define FORCE_RESTART_KEY        KEY_F5   /* fresh game, keeps the code     */

/* Zeroed, suitably aligned storage for the game state.  Static because it
 * is large and must live for the whole run. */
typedef union game_memory_u
{
    unsigned char bytes[GAME_MEMORY_BYTES];
    long double   align_float;
    long long     align_integer;
    void         *align_pointer;
} game_memory_t;

static game_memory_t game_memory;

/* Checks that a game build fits the host before it is allowed to run. */
static bool is_api_usable(const dustbowl_api_t *const api)
{
    if (api->api_version != DUSTBOWL_API_VERSION)
    {
        TraceLog(LOG_ERROR, "HOST: game API version %d, host expects %d",
                 api->api_version, DUSTBOWL_API_VERSION);
        return false;
    }
    if (api->state_size > sizeof(game_memory.bytes))
    {
        TraceLog(LOG_ERROR, "HOST: game needs %zu bytes, host has %zu",
                 api->state_size, sizeof(game_memory.bytes));
        return false;
    }
    return true;
}

static void start_new_game(const dustbowl_api_t *const api)
{
    memset(&game_memory, 0, sizeof(game_memory));
    api->init(&game_memory);
}

int main(void)
{
#if defined(DUSTBOWL_HOT_RELOAD)
    /* The library sits next to the executable.  raylib's
     * GetApplicationDirectory needs no window, so it is safe to call here. */
    char library_path[HOST_PATH_MAX];
    snprintf(library_path, sizeof(library_path), "%s%s",
             GetApplicationDirectory(), DUSTBOWL_GAME_LIBRARY_FILE);

    static pl_hot_module_t game_module;
    if (!pl_hot_module_load(&game_module, library_path,
                            DUSTBOWL_API_ENTRY_NAME))
    {
        TraceLog(LOG_FATAL, "HOST: %s", pl_hot_module_get_last_error());
        return 1;
    }
    const dustbowl_api_t *api = (const dustbowl_api_t *)game_module.api;
#else
    const dustbowl_api_t *api = (const dustbowl_api_t *)dustbowl_get_api();
#endif

    if (!is_api_usable(api))
    {
        return 1;
    }

    /* raylib keeps the title pointer, so it must not point into the game
     * library, which a reload unloads. */
    static char window_title[DUSTBOWL_WINDOW_TITLE_MAX];
    snprintf(window_title, sizeof(window_title), "%s", api->window_title);

    InitWindow(api->window_width, api->window_height, window_title);
    SetTargetFPS(api->target_frames_per_second);
    SetRandomSeed((unsigned int)time(NULL));
    HideCursor(); /* the game draws its own crosshair */

#if defined(DUSTBOWL_HOT_RELOAD)
    /* Layout of the state in game_memory, to spot incompatible reloads. */
    int state_version = api->state_version;
    size_t state_size = api->state_size;
#endif
    start_new_game(api);

    while (!WindowShouldClose())
    {
#if defined(DUSTBOWL_HOT_RELOAD)
        if (pl_hot_module_poll(&game_module))
        {
            const dustbowl_api_t *const new_api =
                (const dustbowl_api_t *)game_module.api;
            if (!is_api_usable(new_api))
            {
                /* Cannot fall back: the old library is already unloaded. */
                break;
            }
            api = new_api;

            if (api->state_size != state_size ||
                api->state_version != state_version)
            {
                TraceLog(LOG_WARNING,
                         "HOST: game state layout changed, starting a new game");
                state_size = api->state_size;
                state_version = api->state_version;
                start_new_game(api);
            }
            else
            {
                api->on_reload(&game_memory);
            }
        }
#endif

        if (IsKeyPressed(FORCE_RESTART_KEY))
        {
            start_new_game(api);
        }

        api->update(&game_memory, GetFrameTime());

        BeginDrawing();
        api->draw(&game_memory);
        EndDrawing();
    }

    CloseWindow();
#if defined(DUSTBOWL_HOT_RELOAD)
    pl_hot_module_unload(&game_module);
#endif
    return 0;
}
