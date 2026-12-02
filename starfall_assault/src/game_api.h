#ifndef STARFALL_GAME_API_H
#define STARFALL_GAME_API_H

#include <stdbool.h>
#include <stddef.h>

/* Bump this when the host/module contract or GameRuntime layout changes. */
#define STARFALL_GAME_API_VERSION 1u

typedef struct StarfallGameApi
{
    unsigned int version;
    size_t state_size;
    bool (*start)(void *state);
    bool (*frame)(void *state);
    void (*stop)(void *state);
}
StarfallGameApi;

#if defined(_WIN32)
#define STARFALL_GAME_EXPORT __declspec(dllexport)
#else
#define STARFALL_GAME_EXPORT __attribute__((visibility("default")))
#endif

STARFALL_GAME_EXPORT const StarfallGameApi *starfall_game_api(void);

#endif
