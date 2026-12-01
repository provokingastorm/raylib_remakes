/*
 * roster.h
 * ----------------------------------------------------------------------------
 * Who races: the player and five rivals, each with colors, a number and a
 * riding personality.  The personality picks a petelib behavior style in
 * rival.c and a few numbers (how carefully they land, how hot they let the
 * engine run, how fast their bike is at each venue).
 * ----------------------------------------------------------------------------
 */

#ifndef ROSTER_H
#define ROSTER_H

#include "raylib.h"
#include "config.h"

#define ROSTER_PLAYER 0

typedef enum rider_style_e
{
    RIDER_STYLE_PRO = 0,      /* the autopilot: tidy, no grudges              */
    RIDER_STYLE_SMOOTH,       /* precise landings, steady turbo               */
    RIDER_STYLE_HOTHEAD,      /* turbo first, think later; overheats          */
    RIDER_STYLE_STRATEGIST,   /* manages heat, loves a cooling puddle         */
    RIDER_STYLE_BULLY,        /* moves across to block whoever is behind      */
    RIDER_STYLE_ROOKIE,       /* careful but sloppy in the air                */
    RIDER_STYLE_COUNT
} rider_style_t;

typedef struct roster_entry_s
{
    const char   *name;
    const char   *tag;                    /* three letters for the HUD        */
    int           number;
    Color         jersey;
    Color         pants;
    Color         helmet;
    Color         bike;
    rider_style_t style;
    float         aim_error;              /* worst landing aim miss, radians  */
    float         heat_limit;             /* backs off above this heat        */
    float         push_heat;              /* will turbo while below this      */
    float         power[VENUE_COUNT];     /* engine power at each venue       */
} roster_entry_t;

const roster_entry_t *roster_get(int roster_id);

#endif /* ROSTER_H */
