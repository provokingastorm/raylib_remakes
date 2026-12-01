/*
 * main.c
 * ----------------------------------------------------------------------------
 * Back Alley Brawl: an original four player, belt scrolling beat 'em up
 * written in C99 on raylib.
 *
 * Source map (one file per system)
 *   main.c        window, audio device, main loop
 *   game.c        game_t, screen flow, fixed timestep, system order
 *   entity.c      the fat entity pool and handles
 *   input.c       keyboard / gamepad -> virtual pads
 *   player.c      pads -> player intent, lives, score, bots
 *   ai.c          behavior trees -> enemy intent
 *   fighter.c     shared fighter state machine
 *   combat.c      attack frame data, hitboxes, damage
 *   physics.c     2.5D movement, gravity, bounds, crowd spacing
 *   projectile.c  bottles and shockwaves
 *   items.c       pickups and breakable props
 *   particles.c   sparks, dust, debris, text
 *   level.c       stage data and the wave director
 *   camera.c      scrolling, locks, shake
 *   roster.c      fighter and enemy data
 *   rig.c         procedural skeleton characters
 *   background.c  procedural parallax stages
 *   render.c      depth sorted world drawing, window scaling
 *   hud.c         health bars, meters, banners
 *   screens.c     title, select, pause, clear, continue, victory
 *   audio.c       synthesized sound effects and music
 *   devtools.c    --capture screenshot script
 * ----------------------------------------------------------------------------
 */

#include "raylib.h"

#include "config.h"
#include "devtools.h"
#include "game.h"

/* game_t is large (the whole world lives in it), so it is static rather
 * than on the stack. */
static game_t game;

int main(int argc, char **argv)
{
    capture_state_t capture;
    const bool capturing = devtools_parse_args(argc, argv, &capture);

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | (capturing ? 0u : FLAG_VSYNC_HINT));
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_TITLE);
    SetWindowMinSize(VIRTUAL_WIDTH, VIRTUAL_HEIGHT);
    SetExitKey(KEY_NULL); /* Escape pauses / backs out instead of quitting */
    SetTargetFPS(capturing ? 0 : TARGET_FRAMES_PER_SECOND);

    InitAudioDevice();
    if (capturing)
    {
        SetMasterVolume(0.0f);
        SetRandomSeed(1234u);
    }

    game_init(&game);
    while (!WindowShouldClose() && !game.quit_requested)
    {
        /* Capture runs one fixed step per frame so it is deterministic. */
        game_frame(&game, capturing ? FIXED_TIMESTEP : GetFrameTime());
        if (capturing && !devtools_capture_after_frame(&game, &capture))
        {
            break;
        }
    }

    game_shutdown(&game);
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
