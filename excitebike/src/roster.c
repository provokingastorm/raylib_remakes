/*
 * roster.c
 * ----------------------------------------------------------------------------
 * The six riders (see roster.h).  Rival power climbs with each venue so the
 * later cups are a real fight; the player's bike is always 1.0.
 * ----------------------------------------------------------------------------
 */

#include "roster.h"

static const roster_entry_t roster[ROSTER_COUNT] =
{
    {
        "You",
        "YOU",
        27,
        {
            240, 120, 34, 255
        }
        ,
        {
            44, 46, 54, 255
        }
        ,
        {
            250, 250, 245, 255
        }
        ,
        {
            240, 120, 34, 255
        }
        ,
        RIDER_STYLE_PRO,
        0.0f,
        0.74f,
        0.56f,
        {
            1.0f, 1.0f, 1.0f
        }
        ,
    }
    ,
    {
        "Juno Castellan",
        "JUN",
        8,
        {
            36, 178, 170, 255
        }
        ,
        {
            236, 240, 240, 255
        }
        ,
        {
            20, 96, 104, 255
        }
        ,
        {
            36, 178, 170, 255
        }
        ,
        RIDER_STYLE_SMOOTH,
        0.10f,
        0.78f,
        0.58f,
        {
            0.95f, 0.985f, 1.015f
        }
        ,
    }
    ,
    {
        "Rocco Tran",
        "ROC",
        14,
        {
            214, 40, 52, 255
        }
        ,
        {
            30, 30, 34, 255
        }
        ,
        {
            250, 210, 60, 255
        }
        ,
        {
            214, 40, 52, 255
        }
        ,
        RIDER_STYLE_HOTHEAD,
        0.22f,
        0.97f,
        0.82f,
        {
            0.955f, 0.99f, 1.02f
        }
        ,
    }
    ,
    {
        "Ida Mbeki",
        "IDA",
        3,
        {
            248, 204, 48, 255
        }
        ,
        {
            34, 44, 96, 255
        }
        ,
        {
            34, 44, 96, 255
        }
        ,
        {
            248, 204, 48, 255
        }
        ,
        RIDER_STYLE_STRATEGIST,
        0.14f,
        0.70f,
        0.50f,
        {
            0.95f, 0.985f, 1.015f
        }
        ,
    }
    ,
    {
        "Wes Calloway",
        "WES",
        22,
        {
            132, 70, 196, 255
        }
        ,
        {
            150, 220, 60, 255
        }
        ,
        {
            150, 220, 60, 255
        }
        ,
        {
            132, 70, 196, 255
        }
        ,
        RIDER_STYLE_BULLY,
        0.18f,
        0.84f,
        0.62f,
        {
            0.945f, 0.98f, 1.01f
        }
        ,
    }
    ,
    {
        "Pia Lindqvist",
        "PIA",
        51,
        {
            110, 180, 240, 255
        }
        ,
        {
            240, 120, 180, 255
        }
        ,
        {
            255, 255, 255, 255
        }
        ,
        {
            110, 180, 240, 255
        }
        ,
        RIDER_STYLE_ROOKIE,
        0.30f,
        0.66f,
        0.42f,
        {
            0.93f, 0.965f, 1.0f
        }
        ,
    }
    ,
}
;

const roster_entry_t *roster_get(const int roster_id)
{
    const int clamped =
        roster_id < 0 ? 0 : (roster_id >= ROSTER_COUNT ? ROSTER_COUNT - 1 : roster_id);
    return &roster[clamped];
}
