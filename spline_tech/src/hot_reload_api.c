#include "profile.h"
#include "petelib_game_module.h"

static bool configure(int argc, char **argv, void *memory, pl_game_module_config_t *config)
{
    (void)argc;
    (void)argv;
    (void)memory;
    *config = (pl_game_module_config_t)
    {
        .windowed = true,
                                         .width = PROFILE_WIDTH,
                                         .height = PROFILE_HEIGHT,
                                         .target_fps = PROFILE_FPS,
                                         .exit_key = KEY_ESCAPE,
                                         .title = PROFILE_TITLE
                                         }
                                         ;
    return true;
}

static bool init(void *memory)
{
    profile_init(memory);
    return true;
}

static bool frame(void *memory, float seconds)
{
    profile_frame(memory, seconds);
    return true;
}

static void shutdown(void *memory)
{
    (void)memory;
}

static int exit_code(const void *memory)
{
    (void)memory;
    return 0;
}

static const pl_game_module_api_t api =
{
    PL_GAME_MODULE_API_VERSION, 1, sizeof(profile_t), configure, init, frame, shutdown, exit_code
}
;
PL_GAME_MODULE_DEFINE_ENTRY(&api)
