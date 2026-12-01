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
 *   nav.c         walkability grid and A* for people on foot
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
 *   devtools.c    --verify and --capture
 * ----------------------------------------------------------------------------
 */

#include "raylib.h"

#include "config.h"
#include "devtools.h"
#include "game.h"

/* game_t is large (the city, the nav grid and every entity live in it), so
 * it is static rather than on the stack. */
static game_t game;

int main(int argc, char **argv)
{
    capture_state_t capture;
    const devtools_mode_t mode = devtools_parse_args(argc, argv, &capture);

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
