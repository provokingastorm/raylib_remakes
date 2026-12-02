/*
 * tracks.c
 * ----------------------------------------------------------------------------
 * The three venues and their nine tracks, as text (the format is described
 * in tracks.h).  Lane rows may stop early: the rest of the block is dirt.
 *
 * Design notes
 *   - Take offs are short and fairly steep; landings are long, gentle down
 *     slopes, so there is a range of speeds that lands cleanly.
 *   - Every jump should have a clean landing somewhere between coasting
 *     (~300 px/s) and turbo (540 px/s).  `roostertail --verify` prints a
 *     jump table per track to check that.
 *   - Hazards are staggered across lanes so there is always a way through,
 *     and the cheapest lane changes as the race goes on.
 * ----------------------------------------------------------------------------
 */

#include "tracks.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* ========================================================================== */
/* Venue 1: Red Mesa (sunset desert)                                          */
/* ========================================================================== */

static const track_block_t sandstone_sprint[] =
{
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
    /* Two gentle rollers. */
    {
        {
            "000024200000000242000000", NULL, NULL, NULL
        }
    }
    ,
    /* A low tabletop with a long run out. */
    {
        {
            "0002466666666654321000000", NULL, NULL, NULL
        }
    }
    ,
    /* Mud on the far lane, ruts on the near one. */
    {
        {
            "0000000000000000000000", "...mmmmmmm", NULL, "...........rrrrrr"
        }
    }
    ,
    /* Hop chain. */
    {
        {
            "000121012101210000000", NULL, NULL, NULL
        }
    }
    ,
    /* The big hill: up, across the top, then a long ride down. */
    {
        {
            "00002468aaaaaaa98765432100000000", NULL, NULL, NULL
        }
    }
    ,
    /* Bale in the middle, a puddle near. */
    {
        {
            "000000000000000000000", NULL, "........bb", "...wwww"
        }
    }
    ,
    /* Table with a step down. */
    {
        {
            "0002468888888887654321000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
}
;

static const track_block_t coyote_wash[] =
{
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
    /* The dry wash: staggered puddles. */
    {
        {
            "000000000000000000000000", "....wwwwww", ".......wwwwww", "..........wwwwww"
        }
    }
    ,
    /* Rhythm bumps. */
    {
        {
            "00020202020202000000", NULL, NULL, NULL
        }
    }
    ,
    /* Up onto the shelf, across, and a short drop off. */
    {
        {
            "000246888888888888888876543210000000", NULL, NULL, NULL
        }
    }
    ,
    /* Rock garden. */
    {
        {
            "00000000000000000000", "......rrrrrrr", NULL, "..rrrrrrr"
        }
    }
    ,
    /* A kicker into a long landing. */
    {
        {
            "00036999987654321000000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "00000000000000000", "......bb", NULL, ".........mmmmm"
        }
    }
    ,
    /* Twin rollers, far enough apart to land between them. */
    {
        {
            "000246864200000000002468642000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
}
;

static const track_block_t butte_breaker[] =
{
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
    /* The first double: clear the gap at throttle, or case the steep face
     * of the landing ramp. */
    {
        {
            "000048c84000048cba98765432100000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "00000000000000000000", "..mmmmm", "....rrrrrr", NULL
        }
    }
    ,
    /* The butte: a long climb to a high plateau and a long way down. */
    {
        {
            "0002468acegggggggggggggfedcba9876543210000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "000000000000000000", NULL, "...wwwww", "......bb"
        }
    }
    ,
    /* Rollers with steep fronts and long backs. */
    {
        {
            "0003698765432100036987654321000000", NULL, NULL, NULL
        }
    }
    ,
    /* Plateau with a sheer drop. */
    {
        {
            "0002468aaaaaaaa00000000000", NULL, NULL, NULL
        }
    }
    ,
    /* The second double needs turbo. */
    {
        {
            "000048c840000000048cba98765432100000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
}
;

/* ========================================================================== */
/* Venue 2: Pine Hollow (wet forest)                                          */
/* ========================================================================== */

static const track_block_t loggers_loop[] =
{
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "000000000000000000000000", "..mmmmmmmm", "......mmmmmmmm", ".rrrr........mmmm"
        }
    }
    ,
    /* Log rollers. */
    {
        {
            "000242000242000242000000", NULL, NULL, NULL
        }
    }
    ,
    /* Table with mud on top in the near lane. */
    {
        {
            "000246888888888654321000000", NULL, NULL, "........mmmm"
        }
    }
    ,
    {
        {
            "0000000000000000000", ".......bb", "...rrrrrrrrr", "..........bb"
        }
    }
    ,
    /* One big roller. */
    {
        {
            "00036999876543210000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000000000", "wwwwwww", "..mmmmmmmmmm", "....wwwwwww"
        }
    }
    ,
    {
        {
            "00020202020202000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
}
;

static const track_block_t bog_rally[] =
{
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "00000000000000000000000000", "...mmmmmmmmmmmm", "........mmmmmmmmmmmm",
        "..wwww.......mmmmmmm"
        }
        }
        ,
    {
        {
            "00024666666666543210000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "000000000000000000000", "....bb.......mmmm", "..mmmmmmm", ".........bb"
        }
    }
    ,
    {
        {
            "0003699998765432100000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "00000000000000000000000", "wwwwwwwww", "...........rrrrrrrr", "mmmmmmmmmmmmm"
        }
    }
    ,
    {
        {
            "000242000242000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "000000000000000000000", ".........bb", "....bb", "..mmmmmmmmmm"
        }
    }
    ,
    {
        {
            "0002468aaaaaa98765432100000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
}
;

static const track_block_t timberline_doubles[] =
{
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
    /* Double. */
    {
        {
            "000048c84000048cba98765432100000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000", "....rrrrrr", "..mmmmm", NULL
        }
    }
    ,
    /* Rhythm: three rollers in a row. */
    {
        {
            "000242024202420000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000000", NULL, ".....bb", "...wwwww"
        }
    }
    ,
    /* Step up onto a ridge, then off the end of it. */
    {
        {
            "000048888888888888888800000000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "00000000000000000", "..mmmmmmm", "......rrrrrr", ".........bb"
        }
    }
    ,
    /* Long double: turbo or case it. */
    {
        {
            "000048c840000000048cba98765432100000000", NULL, NULL, NULL
        }
    }
    ,
    /* A table to finish the lap. */
    {
        {
            "0002466666666654321000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
}
;

/* ========================================================================== */
/* Venue 3: Salt Flats (night, under floodlights)                             */
/* ========================================================================== */

static const track_block_t lamplight_run[] =
{
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000000000000000", NULL, NULL, NULL
        }
    }
    ,
    /* Big turbo double into a long landing. */
    {
        {
            "000048c840000000048cba98765432100000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "00000000000000000000", "..rrrrrrr", "......wwwww", "...bb"
        }
    }
    ,
    {
        {
            "0002466666666666654321000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "000000000000000000000000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "00036999999998765432100000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000000", "......bb", "..rrrrrrr", NULL
        }
    }
    ,
    /* Throttle double. */
    {
        {
            "000048c84000048cba98765432100000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
}
;

static const track_block_t crystal_kickers[] =
{
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
    /* A pair of kickers. */
    {
        {
            "00036999987654321000036999987654321000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "00000000000000000000", ".rrrrrrrrr", "......bb", "..rrrrrrrrr"
        }
    }
    ,
    {
        {
            "000048c84000048cba98765432100000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "000020202020202000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000000", "....wwww", "........bb", "..mmmmmm"
        }
    }
    ,
    /* Climb to a high shelf and leap off it. */
    {
        {
            "0002468acccccc0000000000000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "000048c840000000048cba98765432100000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
}
;

static const track_block_t midnight_gauntlet[] =
{
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "000048c84000048cba98765432100000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "000000000000000000000", "..bb.......rrrrrr", "......bb", "...rrrrrr....bb"
        }
    }
    ,
    {
        {
            "000242024202420000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0002468acegggggggggfedcba987654321000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000000000", "...wwwwww", "mmmmmmm.....bb", ".......wwwwww"
        }
    }
    ,
    {
        {
            "000048c840000000048cba98765432100000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "00020202020202000000", NULL, NULL, NULL
        }
    }
    ,
    /* The bale gate: only the rutted middle lane is open. */
    {
        {
            "000000000000000000000000", "...........bb", ".......rrrrrrrr", "...........bb"
        }
    }
    ,
    {
        {
            "0002468aaaaaaaa000000000000000", NULL, NULL, NULL
        }
    }
    ,
    {
        {
            "0000000000000000", NULL, NULL, NULL
        }
    }
    ,
}
;

/* ========================================================================== */
/* Tables                                                                     */
/* ========================================================================== */

#define BLOCKS(array) (int)(sizeof(array) / sizeof(array[0])), array

static const track_def_t track_defs[TRACK_COUNT] =
{
    {
        "Sandstone Sprint", "Rollers, a table and the big hill.", 0, 3, BLOCKS(sandstone_sprint)
    }
    ,
    {
        "Coyote Wash", "Puddles, rhythm bumps and a rocky shelf.", 0, 3, BLOCKS(coyote_wash)
    }
    ,
    {
        "Butte Breaker", "Two doubles and a climb over the butte.", 0, 3, BLOCKS(butte_breaker)
    }
    ,
    {
        "Logger's Loop", "Mud ruts and log rollers under the pines.", 1, 3, BLOCKS(loggers_loop)
    }
    ,
    {
        "Bog Rally", "Pick the dry line through the bog.", 1, 3, BLOCKS(bog_rally)
    }
    ,
    {
        "Timberline Doubles", "A rhythm section and a long double.", 1, 3,
      BLOCKS(timberline_doubles)
      }
      ,
    {
        "Lamplight Run", "Flat out between the floodlights.", 2, 3, BLOCKS(lamplight_run)
    }
    ,
    {
        "Crystal Kickers", "Kicker after kicker on the salt.", 2, 3, BLOCKS(crystal_kickers)
    }
    ,
    {
        "Midnight Gauntlet", "Everything at once, in the dark.", 2, 3, BLOCKS(midnight_gauntlet)
    }
    ,
}
;

static const venue_def_t venue_defs[VENUE_COUNT] =
{
    {
        "Red Mesa",
        "Sunset in the canyon country",
        {
            52, 30, 84, 255
        }
        ,
        {
            250, 150, 92, 255
        }
        ,
        {
            255, 214, 132, 255
        }
        ,
        {
            150, 74, 96, 255
        }
        ,
        {
            170, 84, 72, 255
        }
        ,
        {
            104, 48, 54, 255
        }
        ,
        {
            206, 118, 70, 255
        }
        ,
        {
            142, 70, 46, 255
        }
        ,
        {
            178, 96, 58, 255
        }
        ,
        {
            98, 62, 42, 255
        }
        ,
        {
            96, 170, 200, 255
        }
        ,
        {
            128, 98, 82, 255
        }
        ,
        {
            120, 80, 54, 255
        }
        ,
        {
            236, 196, 120, 255
        }
        ,
        {
            70, 34, 40, 255
        }
        ,
        {
            255, 236, 220, 255
        }
        ,
        false,
    }
    ,
    {
        "Pine Hollow",
        "Rain in the high woods",
        {
            64, 86, 98, 255
        }
        ,
        {
            170, 190, 182, 255
        }
        ,
        {
            226, 234, 224, 255
        }
        ,
        {
            92, 116, 116, 255
        }
        ,
        {
            52, 82, 78, 255
        }
        ,
        {
            30, 50, 48, 255
        }
        ,
        {
            120, 88, 62, 255
        }
        ,
        {
            76, 54, 40, 255
        }
        ,
        {
            98, 70, 50, 255
        }
        ,
        {
            66, 48, 36, 255
        }
        ,
        {
            104, 138, 140, 255
        }
        ,
        {
            110, 108, 100, 255
        }
        ,
        {
            94, 66, 44, 255
        }
        ,
        {
            214, 182, 84, 255
        }
        ,
        {
            22, 36, 32, 255
        }
        ,
        {
            222, 232, 226, 255
        }
        ,
        false,
    }
    ,
    {
        "Salt Flats",
        "Floodlights on the dry lake",
        {
            8, 10, 30, 255
        }
        ,
        {
            44, 52, 104, 255
        }
        ,
        {
            232, 236, 255, 255
        }
        ,
        {
            34, 38, 76, 255
        }
        ,
        {
            26, 30, 60, 255
        }
        ,
        {
            16, 18, 40, 255
        }
        ,
        {
            214, 220, 230, 255
        }
        ,
        {
            146, 156, 178, 255
        }
        ,
        {
            184, 192, 206, 255
        }
        ,
        {
            128, 120, 112, 255
        }
        ,
        {
            70, 140, 220, 255
        }
        ,
        {
            160, 166, 180, 255
        }
        ,
        {
            60, 64, 90, 255
        }
        ,
        {
            90, 230, 255, 255
        }
        ,
        {
            14, 14, 30, 255
        }
        ,
        {
            200, 210, 255, 255
        }
        ,
        true,
    }
    ,
}
;

static const track_def_t *custom_def = NULL;

const track_def_t *tracks_get(const int track_index)
{
    if (track_index == TRACK_CUSTOM)
    {
        return custom_def;
    }
    if (track_index < 0 || track_index >= TRACK_COUNT)
    {
        return NULL;
    }
    return &track_defs[track_index];
}

void tracks_bind_custom(const track_def_t *const def)
{
    custom_def = def;
}

const venue_def_t *tracks_venue(const int venue)
{
    const int clamped = venue < 0 ? 0 : (venue >= VENUE_COUNT ? VENUE_COUNT - 1 : venue);
    return &venue_defs[clamped];
}

int tracks_cell_count(const int track_index)
{
    const track_def_t *const def = tracks_get(track_index);
    if (def == NULL)
    {
        return 0;
    }
    int cells = 0;
    for (int block = 0; block < def->block_count; ++block)
    {
        cells += def->blocks[block].rows[0] != NULL ? (int)strlen(def->blocks[block].rows[0]) : 0;
    }
    return cells;
}

void tracks_code(const int track_index, char *const buffer, const int buffer_size)
{
    const track_def_t *const def = tracks_get(track_index);
    if (def == NULL)
    {
        snprintf(buffer, (size_t)buffer_size, "?-?");
        return;
    }
    if (track_index == TRACK_CUSTOM)
    {
        snprintf(buffer, (size_t)buffer_size, "ED");
        return;
    }
    snprintf(buffer, (size_t)buffer_size, "%d-%d", def->venue + 1,
             track_index % TRACKS_PER_VENUE + 1);
}
