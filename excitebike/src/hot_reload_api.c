#include "config.h"
#include "devtools.h"
#include "game.h"
#include "petelib_game_module.h"

#include <stdio.h>

typedef struct roostertail_module_state_s
{
    game_t game;
    capture_state_t capture;
    devtools_mode_t mode;
    bool verification_done;
    int verification_result;
}
roostertail_module_state_t;

static bool configure(int argc, char **argv, void *memory, pl_game_module_config_t *config)
{
    roostertail_module_state_t *state = (roostertail_module_state_t *)memory;
    state->mode = devtools_parse_args(argc, argv, &state->capture);
    config->windowed = state->mode != DEVTOOLS_MODE_VERIFY;
    config->width = WINDOW_WIDTH;
    config->height = WINDOW_HEIGHT;
    config->target_fps = state->mode == DEVTOOLS_MODE_CAPTURE ? 0 : TARGET_FRAMES_PER_SECOND;
    config->exit_key = KEY_NULL;
    config->window_flags = FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT |
                           (state->mode == DEVTOOLS_MODE_CAPTURE ? 0u : FLAG_VSYNC_HINT);
    config->audio_device = config->windowed;
    snprintf(config->title, sizeof(config->title), "%s", WINDOW_TITLE);
    return true;
}

static bool init(void *memory)
{
    roostertail_module_state_t *state = (roostertail_module_state_t *)memory;
    game_init(&state->game, state->mode == DEVTOOLS_MODE_VERIFY);
    if (state->mode == DEVTOOLS_MODE_CAPTURE)
    {
        SetMasterVolume(0.0f);
        SetRandomSeed(1234u);
        devtools_begin_capture(&state->game);
    }
    return true;
}

static bool frame(void *memory, float delta_seconds)
{
    roostertail_module_state_t *state = (roostertail_module_state_t *)memory;
    if (state->mode == DEVTOOLS_MODE_VERIFY)
    {
        if (!state->verification_done)
        {
            state->verification_done = true;
            state->verification_result = devtools_run_verify(&state->game, &state->capture);
            return false;
        }
        return false;
    }
    const bool capturing = state->mode == DEVTOOLS_MODE_CAPTURE;
    game_frame(&state->game, capturing ? FIXED_TIMESTEP : delta_seconds);
    return !capturing || devtools_capture_after_frame(&state->game, &state->capture);
}

static void shutdown(void *memory)
{
    game_shutdown(&((roostertail_module_state_t *)memory)->game);
}
static int exit_code(const void *memory)
{
    return ((const roostertail_module_state_t *)memory)->verification_result;
}

static const pl_game_module_api_t api =
{
    PL_GAME_MODULE_API_VERSION,
                                          1,
                                          sizeof(roostertail_module_state_t),
                                          configure,
                                          init,
                                          frame,
                                          shutdown,
                                          exit_code
                                          }
                                          ;
PL_GAME_MODULE_DEFINE_ENTRY(&api)
