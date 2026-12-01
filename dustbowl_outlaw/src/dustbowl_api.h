/*
 * dustbowl_api.h
 * ----------------------------------------------------------------------------
 * The boundary between the host executable (window, main loop, hot reload)
 * and the game code (dustbowl_outlaw.c + dustbowl_graphics.c).
 *
 * With DUSTBOWL_HOT_RELOAD the game code is built as a shared library and
 * the host reloads it whenever it is rebuilt; otherwise it is linked into the
 * executable and dustbowl_get_api is called directly.
 *
 * The host owns the game's memory and passes it in as an opaque pointer, so
 * the game state survives a reload.  Rules for code behind this API:
 *   - Keep all mutable state inside the game memory, never in globals or
 *     function-level statics (those are reset by a reload).
 *   - Never store pointers into the library in the game memory (function
 *     pointers, string literals, `static const` tables): the old library is
 *     unloaded on reload.  Store indices or enums instead.
 *   - Changing the layout of game_t is fine: the host notices the new
 *     state_size and starts a fresh game.  Bump DUSTBOWL_STATE_VERSION when
 *     the meaning of the data changes but the size does not.
 * ----------------------------------------------------------------------------
 */

#ifndef DUSTBOWL_API_H
#define DUSTBOWL_API_H

#include <stddef.h>

/* Bump when the dustbowl_api_t layout or the meaning of its fields changes. */
#define DUSTBOWL_API_VERSION    1

#define DUSTBOWL_API_ENTRY_NAME "dustbowl_get_api"
#define DUSTBOWL_WINDOW_TITLE_MAX 128

#if defined(DUSTBOWL_HOT_RELOAD) && defined(DUSTBOWL_BUILDING_GAME_LIBRARY)
    #if defined(_WIN32)
        #define DUSTBOWL_EXPORT __declspec(dllexport)
    #else
        #define DUSTBOWL_EXPORT __attribute__((visibility("default")))
    #endif
#else
    #define DUSTBOWL_EXPORT
#endif

typedef struct dustbowl_api_s
{
    int         api_version;      /* DUSTBOWL_API_VERSION                   */
    int         state_version;    /* see DUSTBOWL_STATE_VERSION             */
    size_t      state_size;       /* bytes of game memory the game needs    */

    /* Window settings, read once by the host before the window opens.
     * The title is copied by the host (it lives in the library). */
    int         window_width;
    int         window_height;
    int         target_frames_per_second;
    const char *window_title;

    /* Starts a brand new game in zeroed memory. */
    void (*init)(void *game_memory);

    /* Called after a new build is loaded into existing game memory. */
    void (*on_reload)(void *game_memory);

    /* One frame of simulation.  delta_seconds is the raw frame time. */
    void (*update)(void *game_memory, float delta_seconds);

    /* One frame of rendering, between BeginDrawing and EndDrawing. */
    void (*draw)(const void *game_memory);
} dustbowl_api_t;

/* The only symbol the host looks up in the game library.  Returned as
 * `const void *` to match petelib's pl_hot_module_entry_fn. */
DUSTBOWL_EXPORT const void *dustbowl_get_api(void);

#endif /* DUSTBOWL_API_H */
