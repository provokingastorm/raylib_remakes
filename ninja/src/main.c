/*
 * main.c
 * ----------------------------------------------------------------------------
 * Moonstep: an original single screen precision platformer written in C99
 * on raylib.  A night courier runs, wall jumps and swings across castle
 * courtyards to relight every paper lantern, then slips out through the
 * moon gate before the watch notices.
 *
 * Source map (one file per system)
 *   main.c        window, audio device, main loop, dev tool entry points
 *   game.c        game_t, screen flow, fixed timestep, system order
 *   entity.c      the fat entity pool and handles
 *   input.c       button bindings for petelib_input (keyboard + pads)
 *   stages.c      the twelve courtyards as text
 *   level.c       stage loading, tile queries, lanterns, charms, gate
 *   movement.c    courier physics (pure; shared with the solver)
 *   player.c      input -> movement, reactions, death, scarf
 *   guard.c       night watchmen (petelib behavior trees)
 *   hazards.c     blades, arrow traps, arrows and shuriken
 *   particles.c   dust, embers, sparks, cloth, debris, text
 *   background.c  procedural night skies and district palettes
 *   render.c      tiles, objects, the courier figure, glow, scaling
 *   hud.c         the ink band, icons, stage hints
 *   screens.c     title, stage select, pause, clear card, ending
 *   save.c        best times and charms on disk
 *   audio.c       synthesized sound effects and pentatonic music
 *   solver.c      A* route finder over the real physics; input bot
 *   devtools.c    --verify and --capture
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
    const devtools_mode_t mode = devtools_parse_args(argc, argv, &capture);

    if (mode == DEVTOOLS_MODE_VERIFY)
    {
        SetTraceLogLevel(LOG_WARNING);
        SetRandomSeed(1234u);
        game_init(&game, true);
        return devtools_run_verify(&game, &capture);
    }

    const bool capturing = mode == DEVTOOLS_MODE_CAPTURE;
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | (capturing ? 0u : FLAG_VSYNC_HINT));
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_TITLE);
    SetWindowMinSize(VIRTUAL_WIDTH / 2, VIRTUAL_HEIGHT / 2);
    SetExitKey(KEY_NULL); /* Escape pauses / backs out instead of quitting */
    SetTargetFPS(capturing ? 0 : TARGET_FRAMES_PER_SECOND);

    InitAudioDevice();
    if (capturing)
    {
        SetMasterVolume(0.0f);
        SetRandomSeed(1234u);
    }

    game_init(&game, false);
    if (capturing)
    {
        devtools_begin_capture(&game);
    }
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
