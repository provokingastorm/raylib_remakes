/*
 * main.c
 * ----------------------------------------------------------------------------
 * Port Calder: an original open world third person shooter written in C99
 * on raylib.  An island city of four districts, three gangs, a police force
 * that remembers what it saw, traffic, pedestrians, a day and night cycle,
 * seven story missions and nine hideouts to clear.
 *
 * Source map (one file per system)
 *   main.c        window, audio device, main loop, dev tool entry points
 *   game.c        game_t, screen flow, fixed timestep, world step order
 *   entity.c      the fat entity pool and handles
 *   input.c       keyboard / mouse / gamepads -> one virtual controller
 *   city.c        city storage, collision grid, raycasts, ground queries
 *   citygen.c     the text map and the block generators
 *   nav.c         Port Calder collision rasterizer for petelib A*
 *   roads.c       the road graph, lanes and routes
 *   human.c       shared person physics, looks, hit shape
 *   player.c      player controls, cars, contacts, shop, the autopilot
 *   ai.c          behavior tree AI for gangs, police and civilians
 *   weapon.c      the guns, firing, reloading
 *   combat.c      hit tests, damage, explosions, hostility
 *   vehicle.c     car physics, collisions, damage and fire
 *   traffic.c     traffic population and the NPC driver
 *   crowd.c       pedestrians, foot patrols, spawn helpers
 *   heat.c        police attention
 *   interior.c    building doors and the rooms behind them
 *   breakables.c  lamp posts and trees that cars can knock down
 *   turf.c        gang hideouts
 *   mission.c     the mission runner
 *   missions.c    the story, as data
 *   world.c       pickups, grenades, ambient emitters
 *   particles.c   effects
 *   camera.c      third person, chase, death and title cameras
 *   shaders.c     GLSL source
 *   meshbuild.c   triangle list builder
 *   citymesh.c    facade textures and the static city meshes
 *   models.c      people, cars and pickups from unit meshes
 *   render.c      lighting, sky and the 3D frame
 *   hud.c         heads-up display and the map drawing
 *   screens.c     title, pause, map, shop, death, ending
 *   save.c        progress on disk
 *   audio.c       synthesized effects, music and the engine / siren stream
 *   devtools.c    --verify, --capture and the co-op soak test
 *   netgame.c     co-op: snapshots out, controls in, mirrored world
 *                 (sockets and packets: petelib_net.h, petelib_packet.h)
 * ----------------------------------------------------------------------------
 */

#include <stdio.h>

#include "raylib.h"

#include "config.h"
#include "devtools.h"
#include "game.h"
#include "netgame.h"

/* game_t is large (the city, the nav grid and every entity live in it), so
 * it is static rather than on the stack. */
static game_t game;

int main(int argc, char **argv)
{
    capture_state_t capture;
    const devtools_mode_t mode = devtools_parse_args(argc, argv, &capture);

    if (mode == DEVTOOLS_MODE_NET_TEST)
    {
        SetTraceLogLevel(LOG_WARNING);
        SetRandomSeed(capture.seed + (capture.host ? 0u : (unsigned int)capture.join[0]));
        /* With --shots it opens a window to take pictures; otherwise headless. */
        const bool windowed = capture.folder[0] != '\0';
        if (windowed)
        {
            SetConfigFlags(FLAG_MSAA_4X_HINT);
            InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_TITLE);
            InitAudioDevice();
            SetMasterVolume(0.0f);
        }
        game.scripted_input = windowed;
        game_init(&game, !windowed);
        const int result = devtools_run_net_test(&game, &capture);
        if (windowed)
        {
            game_shutdown(&game);
            CloseAudioDevice();
            CloseWindow();
        }
        return result;
    }
    if (mode == DEVTOOLS_MODE_VERIFY)
    {
        SetTraceLogLevel(LOG_WARNING);
        SetRandomSeed(capture.seed);
        game_init(&game, true);
        return devtools_run_verify(&game, &capture);
    }

    const bool capturing = mode == DEVTOOLS_MODE_CAPTURE;
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | (capturing ? 0u : FLAG_VSYNC_HINT));
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_TITLE);
    SetWindowMinSize(640, 360);
    SetExitKey(KEY_NULL); /* Escape pauses instead of quitting */
    SetTargetFPS(capturing ? 0 : TARGET_FRAMES_PER_SECOND);

    InitAudioDevice();
    if (capturing)
    {
        SetMasterVolume(0.0f);
        SetRandomSeed(1234u);
    }

    /* A capture neither reads nor writes the player's save. */
    game.scripted_input = capturing;
    game_init(&game, false);
    if (capturing)
    {
        devtools_begin_capture(&game, &capture);
    }
    else
    {
        /* Co-op straight from the command line. */
        if (capture.name[0] != '\0')
        {
            snprintf(game.net.name, sizeof(game.net.name), "%s", capture.name);
        }
        if (capture.host)
        {
            if (game.progress.has_save)
            {
                game_continue(&game);
            }
            else
            {
                game_new(&game);
            }
            netgame_host_start(&game, capture.port);
        }
        else if (capture.join[0] != '\0')
        {
            netgame_join(&game, capture.join, game.net.name);
        }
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
