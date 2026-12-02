/*
 * main.c
 * ----------------------------------------------------------------------------
 * Roostertail: an original side-view motocross racer written in C99 on
 * raylib.  Six riders, three lanes, three venues.  Hit the ramps at the
 * right speed, match your wheels to the landing, keep the engine out of the
 * red and fight five rivals for the championship.
 *
 * Source map (one file per system)
 *   main.c        window, audio device, main loop, dev tool entry points
 *   game.c        game_t, screen flow, championship, fixed timestep
 *   entity.c      the fat entity pool and handles
 *   input.c       button bindings for petelib_input (keyboard + pads)
 *   tracks.c      the nine tracks and three venues as text
 *   track.c       track loading, lint and terrain queries
 *   bike.c        bike physics (pure; shared with the AI's look ahead)
 *   rider.c       controls, crashes, remounting, laps, bike contact
 *   race.c        grid, countdown, running order, finish, results
 *   roster.c      the player and the five rivals
 *   rival.c       rider AI (petelib behavior trees)
 *   particles.c   roost, dust, splashes, smoke, sparks, debris, text
 *   background.c  procedural skies, hills and weather per venue
 *   render.c      the oblique track, riders, bikes, camera, scaling
 *   hud.c         position, lap map, clock, heat gauge, start lights
 *   screens.c     title, pickers, pause, results, standings, trophy
 *   save.c        best laps, best times and cup finishes on disk
 *   audio.c       synthesized effects, engine stream and music
 *   custom.c      custom tracks: model, text, slot files, export
 *   editor.c      the track editor: commands, edits, undo, checks, input
 *   editor_view.c the track editor's drawing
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
