/*
 * missions.c
 * ----------------------------------------------------------------------------
 * The story, as data (see mission.h for the step kinds).
 *
 * Eight missions in order, from Ines at the Lantern Diner and Teo at his
 * garage on Foundry Row: take the docks back from the Tidewater Kings, break
 * the Cinder Crew's supply run, hold the diner, stop a bomb in a Spire
 * apartment, and finally go up against Silas Vane's Velvet Syndicate.
 *
 * To add a mission: append it here, bump MISSION_COUNT, and run --verify,
 * which plays every mission start to finish with the autopilot.
 * ----------------------------------------------------------------------------
 */

#include <stddef.h>

#include "interior.h"
#include "mission.h"

#define ANY_CAR VEHICLE_COUNT

static const mission_def_t missions[MISSION_COUNT] =
{
    /* 1 ------------------------------------------------------------------- */
    {
        "Old Haunts",
        CONTACT_INES,
        500,
        "Ines",
        {
            "Look who finally came home. Two years, and not one postcard.",
            "Port Calder isn't the town you left. Three crews carved it up while you were away.",
            "Tidewater Kings hold the docks. The Cinder Crew runs Foundry Row. Downtown is Silas "
            "Vane's.",
            "Teo still runs the garage on Foundry Row. Borrow a car and go see him. He has work.",
            NULL,
        }
        ,
        "Teo: Ines sent you? Then you're family. Come back when you want to earn.",
        2,
        {
            {
                .kind = STEP_ENTER_CAR,
              .objective = "Get a car (walk up to one and press E)",
              .car_model = ANY_CAR
              }
              ,
            {
                .kind = STEP_GOTO,
              .objective = "Drive to Teo's garage on Foundry Row",
              .spot = SPOT_GARAGE_DROP,
              .radius = 7.0f
              }
              ,
        }
        ,
    }
    ,
    /* 2 ------------------------------------------------------------------- */
    {
        "Wrong Neighborhood",
        CONTACT_INES,
        1000,
        "Ines",
        {
            "Tidewater boys are leaning on the shops around Elm Commons. My neighborhood.",
            "Go to the Commons and run them off. Permanently.",
            NULL,
        }
        ,
        "Ines: That's a start. They'll come back with friends. So will you.",
        1,
        {
            {
                .kind = STEP_CLEAR,
              .objective = "Run the Tidewater thugs out of Elm Commons",
              .spot = SPOT_COMMONS,
              .radius = 30.0f,
              .squad_on_start = true,
              .squad =
              {
                  FACTION_TIDEWATER,
                         6,
                         {
                             WEAPON_PISTOL, WEAPON_PISTOL, WEAPON_SHOTGUN
                         }
                         ,
                         6.0f,
                         true,
                         false,
                         NULL,
                         false,
                         false
                         }
                         }
                         ,
        }
        ,
    }
    ,
    /* 3 ------------------------------------------------------------------- */
    {
        "Salt in the Wound",
        CONTACT_TEO,
        1500,
        "Teo",
        {
            "The Kings run guns through the docks in a big box truck.",
            "It's sitting in their truck yard right now. Bring it to me in one piece.",
            "Don't let it get shot up. Trucks burn.",
            NULL,
        }
        ,
        "Teo: Beautiful. The Kings are going to be very upset with you.",
        2,
        {
            {
                .kind = STEP_ENTER_CAR,
              .objective = "Steal the Tidewater truck from the dock yard",
              .spot = SPOT_TRUCK,
              .car_model = VEHICLE_TRUCK,
              .squad_on_start = true,
              .squad =
              {
                  FACTION_TIDEWATER,
                         6,
                         {
                             WEAPON_PISTOL, WEAPON_SHOTGUN, WEAPON_PISTOL
                         }
                         ,
                         8.0f,
                         true,
                         false,
                         NULL,
                         false,
                         false
                         }
                         }
                         ,
            {
                .kind = STEP_DELIVER,
              .objective = "Deliver the truck to Teo's garage",
              .spot = SPOT_GARAGE_DROP,
              .radius = 8.0f,
              .chasers = FACTION_TIDEWATER
              }
              ,
        }
        ,
    }
    ,
    /* 4 ------------------------------------------------------------------- */
    {
        "Low Tide",
        CONTACT_INES,
        2500,
        "Ines",
        {
            "Marlo Quist runs the Tidewater Kings out of a warehouse on the south pier.",
            "Without him the Kings are just loud boys with boats. Go and end it.",
            NULL,
        }
        ,
        "Ines: Quist is gone. The docks can breathe. The Cinder Crew will be watching you now.",
        1,
        {
            {
                .kind = STEP_KILL_BOSS,
              .objective = "Kill Marlo Quist at the Tidewater pier",
              .spot = SPOT_TIDE_HQ,
              .radius = 35.0f,
              .squad_on_start = true,
              .squad =
              {
                  FACTION_TIDEWATER,
                         8,
                         {
                             WEAPON_SHOTGUN, WEAPON_PISTOL, WEAPON_SMG
                         }
                         ,
                         8.0f,
                         true,
                         true,
                         "Marlo Quist",
                         false,
                         false
                         }
                         }
                         ,
        }
        ,
    }
    ,
    /* 5 ------------------------------------------------------------------- */
    {
        "Slag",
        CONTACT_TEO,
        2500,
        "Teo",
        {
            "The Cinder Crew is moving guns across Foundry Row in three vans.",
            "Torch them before they finish the run. You have five minutes.",
            NULL,
        }
        ,
        "Teo: Ha! I can see the smoke from my roof.",
        1,
        {
            {
                .kind = STEP_DESTROY_CARS,
              .objective = "Destroy the Cinder Crew vans",
              .car_model = VEHICLE_VAN,
              .count = 3,
              .district = DISTRICT_FOUNDRY,
              .time_limit = 300.0f,
              .squad =
              {
                  FACTION_CINDER,
                         2,
                         {
                             WEAPON_SMG, WEAPON_SHOTGUN, WEAPON_SMG
                         }
                         ,
                         0.0f,
                         false,
                         false,
                         NULL,
                         false,
                         false
                         }
                         }
                         ,
        }
        ,
    }
    ,
    /* 6 ------------------------------------------------------------------- */
    {
        "Hold the Line",
        CONTACT_INES,
        3000,
        "Ines",
        {
            "They're coming for the diner. The Cinder Crew, and a lot of them.",
            "I'm not leaving. So you're not leaving either. Hold them off.",
            NULL,
        }
        ,
        "Ines: Still standing. Both of us. Now finish it. Vane is next.",
        2,
        {
            {
                .kind = STEP_GOTO,
              .objective = "Get back to the Lantern Diner",
              .spot = SPOT_DINER,
              .radius = 6.0f
              }
              ,
            {
                .kind = STEP_SURVIVE,
              .objective = "Defend the diner",
              .spot = SPOT_DINER,
              .radius = 40.0f,
              .seconds = 90.0f,
              .count = 4,
              .squad =
              {
                  FACTION_CINDER,
                         4,
                         {
                             WEAPON_SMG, WEAPON_SHOTGUN, WEAPON_SMG
                         }
                         ,
                         5.0f,
                         false,
                         false,
                         NULL,
                         false,
                         true
                         }
                         }
                         ,
        }
        ,
    }
    ,
    /* 7 ------------------------------------------------------------------- */
    {
        "The Last Minute",
        CONTACT_TEO,
        5000,
        "Teo",
        {
            "A Cinder crew left a package in a Spire walk-up. The wiring says it's meant to take the whole building with it.",
            "Get inside and disarm it. Their lookouts are still in the area, and the clock is already running.",
            NULL,
        },
        "Teo: You saved a lot of people today. Vane won't be happy you spoiled his cleanup.",
        1,
        {
            {
                .kind = STEP_DISARM_BOMB,
                .objective = "Enter the Spire apartment and disarm the bomb",
                .spot = SPOT_HEIST_APARTMENT,
                .time_limit = 180.0f,
                .interior = INTERIOR_APARTMENT,
                .target_x = 12.2f,
                .target_z = 9.1f,
                .squad_on_start = true,
                .squad =
                {
                    FACTION_CINDER,
                    5,
                    { WEAPON_SMG, WEAPON_SHOTGUN, WEAPON_PISTOL },
                    7.0f,
                    false,
                    false,
                    NULL,
                    false,
                    true
                }
            }
        }
    },
    /* 8 ------------------------------------------------------------------- */
    {
        "Glass Ceiling",
        CONTACT_INES,
        10000,
        "Ines",
        {
            "Silas Vane thinks his tower makes him untouchable.",
            "His people are dug in on the plaza. Get through them and he'll come down to see the "
            "noise.",
            "This is the last one. Make it count.",
            NULL,
        }
        ,
        "Ines: It's over. Port Calder belongs to the people who live in it again.",
        2,
        {
            {
                .kind = STEP_CLEAR,
              .objective = "Break through the Velvet guards at Vane Plaza",
              .spot = SPOT_VANE_PLAZA,
              .radius = 35.0f,
              .squad_on_start = true,
              .squad =
              {
                  FACTION_VELVET,
                         12,
                         {
                             WEAPON_SMG, WEAPON_RIFLE, WEAPON_SMG
                         }
                         ,
                         8.0f,
                         true,
                         false,
                         NULL,
                         true,
                         false
                         }
                         }
                         ,
            {
                .kind = STEP_KILL_BOSS,
              .objective = "Kill Silas Vane",
              .spot = SPOT_VANE_PLAZA,
              .radius = 35.0f,
              .squad_on_start = true,
              .squad =
              {
                  FACTION_VELVET,
                         5,
                         {
                             WEAPON_RIFLE, WEAPON_SMG, WEAPON_SHOTGUN
                         }
                         ,
                         6.0f,
                         false,
                         true,
                         "Silas Vane",
                         true,
                         true
                         }
                         }
                         ,
        }
        ,
    }
    ,
}
;

const mission_def_t *mission_def(const int index)
{
    if (index < 0 || index >= MISSION_COUNT)
    {
        return NULL;
    }
    return &missions[index];
}

const char *contact_name(const contact_t contact)
{
    return contact == CONTACT_TEO ? "Teo" : "Ines";
}

spot_t contact_spot(const contact_t contact)
{
    return contact == CONTACT_TEO ? SPOT_GARAGE : SPOT_DINER;
}
