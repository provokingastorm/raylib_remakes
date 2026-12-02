#include <stdio.h>

#include "config.h"
#include "devtools.h"
#include "game.h"
#include "netgame.h"
#include "petelib_game_module.h"

typedef struct port_calder_module_state_s
{
    game_t game;
    capture_state_t capture;
    devtools_mode_t mode;
    bool verification_done;
    bool net_test_done;
    bool windowed;
    int result;
}
port_calder_module_state_t;

static bool configure(int argc, char **argv, void *memory, pl_game_module_config_t *config)
{
    port_calder_module_state_t *state = (port_calder_module_state_t *)memory;
    state->mode = devtools_parse_args(argc, argv, &state->capture);
    state->windowed = state->mode != DEVTOOLS_MODE_VERIFY &&
                      (state->mode != DEVTOOLS_MODE_NET_TEST || state->capture.folder[0] != '\0');
    config->windowed = state->windowed;
    config->width = WINDOW_WIDTH;
    config->height = WINDOW_HEIGHT;
    config->target_fps = state->mode == DEVTOOLS_MODE_CAPTURE ? 0 : TARGET_FRAMES_PER_SECOND;
    config->exit_key = KEY_NULL;
    config->window_flags = FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT |
                           (state->mode == DEVTOOLS_MODE_CAPTURE ? 0u : FLAG_VSYNC_HINT);
    config->audio_device = state->windowed;
    snprintf(config->title, sizeof(config->title), "%s", WINDOW_TITLE);
    return true;
}

static bool init(void *memory)
{
    port_calder_module_state_t *state = (port_calder_module_state_t *)memory;
    if (state->mode == DEVTOOLS_MODE_CAPTURE || state->mode == DEVTOOLS_MODE_NET_TEST)
    {
        if (state->mode == DEVTOOLS_MODE_CAPTURE)
        {
            SetMasterVolume(0.0f);
        }
        SetRandomSeed(state->capture.seed +
                      (state->capture.host ? 0u : (unsigned int)state->capture.join[0]));
    }
    state->game.scripted_input = state->mode == DEVTOOLS_MODE_CAPTURE ||
                                 (state->mode == DEVTOOLS_MODE_NET_TEST && state->windowed);
    game_init(&state->game, !state->windowed);
    if (state->mode == DEVTOOLS_MODE_CAPTURE)
    {
        devtools_begin_capture(&state->game, &state->capture);
    }
    if (state->mode == DEVTOOLS_MODE_NET_TEST)
    {
        state->result = devtools_run_net_test(&state->game, &state->capture);
        state->net_test_done = true;
    }
    return true;
}

static bool frame(void *memory, float delta_seconds)
{
    port_calder_module_state_t *state = (port_calder_module_state_t *)memory;
    if (state->mode == DEVTOOLS_MODE_VERIFY)
    {
        if (!state->verification_done)
        {
            state->verification_done = true;
            state->result = devtools_run_verify(&state->game, &state->capture);
            return false;
        }
        return false;
    }
    if (state->net_test_done)
    {
        return false;
    }
    const bool capturing = state->mode == DEVTOOLS_MODE_CAPTURE;
    game_frame(&state->game, capturing ? FIXED_TIMESTEP : delta_seconds);
    return !state->game.quit_requested &&
           (!capturing || devtools_capture_after_frame(&state->game, &state->capture));
}

static void shutdown(void *memory)
{
    game_shutdown(&((port_calder_module_state_t *)memory)->game);
}
static int exit_code(const void *memory)
{
    return ((const port_calder_module_state_t *)memory)->result;
}

static const pl_game_module_api_t api =
{
    PL_GAME_MODULE_API_VERSION,
                                          1,
                                          sizeof(port_calder_module_state_t),
                                          configure,
                                          init,
                                          frame,
                                          shutdown,
                                          exit_code
                                          }
                                          ;
PL_GAME_MODULE_DEFINE_ENTRY(&api)
