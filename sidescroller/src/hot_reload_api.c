#include "config.h"
#include "devtools.h"
#include "game.h"
#include "petelib_game_module.h"

#include <stdio.h>

typedef struct sidescroller_module_state_s
{
    game_t game;
    capture_state_t capture;
    bool capturing;
}
sidescroller_module_state_t;

static bool configure(int argc, char **argv, void *memory, pl_game_module_config_t *config)
{
    sidescroller_module_state_t *state = (sidescroller_module_state_t *)memory;
    state->capturing = devtools_parse_args(argc, argv, &state->capture);
    config->windowed = true;
    config->width = WINDOW_WIDTH;
    config->height = WINDOW_HEIGHT;
    config->target_fps = state->capturing ? 0 : TARGET_FRAMES_PER_SECOND;
    config->exit_key = KEY_NULL;
    config->window_flags = FLAG_WINDOW_RESIZABLE | (state->capturing ? 0u : FLAG_VSYNC_HINT);
    config->audio_device = true;
    snprintf(config->title, sizeof(config->title), "%s", WINDOW_TITLE);
    return true;
}

static bool init(void *memory)
{
    sidescroller_module_state_t *state = (sidescroller_module_state_t *)memory;
    if (state->capturing)
    {
        SetMasterVolume(0.0f);
        SetRandomSeed(1234u);
    }
    game_init(&state->game);
    return true;
}

static bool frame(void *memory, float delta_seconds)
{
    sidescroller_module_state_t *state = (sidescroller_module_state_t *)memory;
    game_frame(&state->game, state->capturing ? FIXED_TIMESTEP : delta_seconds);
    return !state->capturing || devtools_capture_after_frame(&state->game, &state->capture);
}

static void shutdown(void *memory)
{
    game_shutdown(&((sidescroller_module_state_t *)memory)->game);
}
static int exit_code(const void *memory)
{
    (void)memory;
    return 0;
}

static const pl_game_module_api_t api =
{
    PL_GAME_MODULE_API_VERSION,
                                          1,
                                          sizeof(sidescroller_module_state_t),
                                          configure,
                                          init,
                                          frame,
                                          shutdown,
                                          exit_code
                                          }
                                          ;
PL_GAME_MODULE_DEFINE_ENTRY(&api)
