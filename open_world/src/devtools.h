/*
 * devtools.h
 * ----------------------------------------------------------------------------
 * Command line developer tools.
 *
 *   --verify            headless checks, exit code 0 when everything passes:
 *                       1. the city: counts, every named spot and guard post
 *                          walkable and connected to the safehouse, parking
 *                          spots clear, hideouts present
 *                       2. paths: A* from the safehouse to each spot
 *                       3. traffic: 120 s of traffic and crowds around the
 *                          player; no car may leave the island, go NaN or
 *                          sit stuck for long
 *                       4. missions: the autopilot (god mode) plays each
 *                          story mission from its contact to MISSION PASSED
 *                       5. hideouts: the autopilot clears one per district
 *   --verify-mission N  only mission N (1-based) of step 4
 *   --seed N            random seed for the verify run (default 1234), to
 *                       try the same checks against different dice rolls
 *   --capture DIR       plays a scripted session at a fixed 1/60 s step and
 *                       saves PNG screenshots (title, streets by day and
 *                       night, aiming, a firefight, driving, a police chase,
 *                       an explosion, the map, the shop, dialogue, death)
 * ----------------------------------------------------------------------------
 */

#ifndef DEVTOOLS_H
#define DEVTOOLS_H

#include <stdbool.h>

#include "entity.h"

typedef enum devtools_mode_e
{
    DEVTOOLS_MODE_PLAY = 0,
    DEVTOOLS_MODE_VERIFY,
    DEVTOOLS_MODE_CAPTURE,
    DEVTOOLS_MODE_NET_TEST          /* --net-test: headless co-op bot     */
} devtools_mode_t;

typedef struct capture_state_s
{
    devtools_mode_t mode;
    char            folder[256];
    int             verify_mission;   /* -1 = all                          */
    unsigned int    seed;             /* --seed: RNG seed for verify       */
    bool            trace;            /* --trace: bot status every 10 s    */
    int             phase;
    int             frame;            /* frames in the current phase       */
    int             shots;

    /* Co-op from the command line. */
    bool            host;             /* --host [port]                     */
    unsigned short  port;
    char            join[128];        /* --join address[:port]             */
    char            name[16];         /* --name                            */
    float           net_seconds;      /* --seconds: net test length        */
    int             net_players;      /* --players: crew size to expect    */
    float           net_loss;         /* --loss: percent of sends dropped  */
} capture_state_t;

devtools_mode_t devtools_parse_args(int argc, char **argv, capture_state_t *capture);

/* Runs every headless check; returns the process exit code. */
int devtools_run_verify(game_t *game, const capture_state_t *capture);

/* Capture: call once after game_init, then after every frame.  Returns
 * false when the script is done. */
void devtools_begin_capture(game_t *game, capture_state_t *capture);
bool devtools_capture_after_frame(game_t *game, capture_state_t *capture);

/* Headless co-op soak: a bot host (--host) or a bot client (--join) that
 * plays for --seconds and checks what it saw.  Returns the exit code. */
int devtools_run_net_test(game_t *game, const capture_state_t *capture);

#endif /* DEVTOOLS_H */
