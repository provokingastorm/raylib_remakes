#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "game_api.h"
#include "petelib_hot_reload.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static void wait_a_frame(void) { Sleep(16); }
#else
#include <time.h>
static void wait_a_frame(void)
{
    const struct timespec delay = {0, 16000000L};
    nanosleep(&delay, NULL);
}
#endif

enum { host_state_capacity = 1024 * 1024 };

static bool accept_game_api(const void *raw_api, void *user)
{
    const StarfallGameApi *api = (const StarfallGameApi *)raw_api;
    const size_t capacity = *(const size_t *)user;
    return api->version == STARFALL_GAME_API_VERSION &&
           api->state_size > 0 && api->state_size <= capacity &&
           api->start != NULL && api->frame != NULL && api->stop != NULL;
}

static bool make_module_path(const char *program_path, char *out_path,
                             size_t out_size)
{
    const char *slash = strrchr(program_path, '/');
    const char *backslash = strrchr(program_path, '\\');
    const char *separator = (slash == NULL || (backslash != NULL && backslash > slash))
                                ? backslash
                                : slash;
    if (separator == NULL)
    {
        return snprintf(out_path, out_size, "starfall_game.%s",
#if defined(_WIN32)
                        "dll"
#elif defined(__APPLE__)
                        "dylib"
#else
                        "so"
#endif
                        ) > 0;
    }
    const size_t directory_length = (size_t)(separator - program_path);
    const char *extension =
#if defined(_WIN32)
        "dll";
#elif defined(__APPLE__)
        "dylib";
#else
        "so";
#endif
    const int written = snprintf(out_path, out_size, "%.*s%cstarfall_game.%s",
                                 (int)directory_length, program_path,
                                 *separator, extension);
    return written > 0 && (size_t)written < out_size;
}

int main(int argc, char **argv)
{
    (void)argc;
    char module_path[PL_HOT_RELOAD_MAX_PATH];
    if (!make_module_path(argv[0], module_path, sizeof(module_path)))
    {
        fprintf(stderr, "Could not create game module path.\n");
        return EXIT_FAILURE;
    }

    pl_hot_module_t module;
    if (!pl_hot_module_load(&module, module_path, "starfall_game_api"))
    {
        fprintf(stderr, "Could not load %s: %s\n", module_path,
                pl_hot_module_get_last_error());
        return EXIT_FAILURE;
    }

    size_t state_capacity = host_state_capacity;
    pl_hot_module_set_accept(&module, accept_game_api, &state_capacity);
    const StarfallGameApi *api = (const StarfallGameApi *)module.api;
    if (!accept_game_api(api, &state_capacity))
    {
        fprintf(stderr, "The game module has an incompatible API.\n");
        pl_hot_module_unload(&module);
        return EXIT_FAILURE;
    }

    void *state = calloc(1, state_capacity);
    if (state == NULL || !api->start(state))
    {
        fprintf(stderr, "Could not start the game module.\n");
        free(state);
        pl_hot_module_unload(&module);
        return EXIT_FAILURE;
    }

    bool game_running = true;
    bool game_stopped_for_reload = false;
    while (game_running)
    {
        if (!game_stopped_for_reload && !api->frame(state))
        {
            game_running = false;
            break;
        }

        const int load_count_before_poll = module.load_count;
        const bool reloaded = pl_hot_module_poll(&module);
        const bool build_rejected =
            !reloaded && module.load_count != load_count_before_poll;
        if (reloaded)
        {
            api = (const StarfallGameApi *)module.api;
            if (!api->start(state))
            {
                fprintf(stderr, "Reloaded game module could not start.\n");
                game_running = false;
                break;
            }
            game_stopped_for_reload = false;
        }
        else if (build_rejected)
        {
            fprintf(stderr, "Rejected game module update: %s\n",
                    pl_hot_module_get_last_error());
            if (game_stopped_for_reload && !api->start(state))
            {
                game_running = false;
                break;
            }
            game_stopped_for_reload = false;
        }
        else if (module.is_change_pending && !game_stopped_for_reload)
        {
            api->stop(state);
            game_stopped_for_reload = true;
        }
        else if (!module.is_change_pending && game_stopped_for_reload)
        {
            if (!api->start(state))
            {
                game_running = false;
                break;
            }
            game_stopped_for_reload = false;
        }

        if (game_stopped_for_reload)
        {
            wait_a_frame();
        }
    }

    if (!game_stopped_for_reload)
    {
        api->stop(state);
    }
    free(state);
    pl_hot_module_unload(&module);
    return EXIT_SUCCESS;
}
