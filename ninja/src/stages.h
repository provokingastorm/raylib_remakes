/*
 * stages.h
 * ----------------------------------------------------------------------------
 * Stage data: twelve hand made single screen courtyards in three districts.
 *
 * Each stage is GRID_HEIGHT text rows of GRID_WIDTH characters:
 *
 *   .  empty                    #  solid wall / roof
 *   =  wooden beam (one way)    x  spikes (point away from the solid
 *   C  crumbling roof tile         neighbor: below, above, left, right)
 *   D  taiko drum (spring)      >  <  v  ^  arrow trap firing that way
 *   o  rope ring                L  paper lantern (required)
 *   *  jade charm (optional)    G  moon gate (bottom tile; the tile above
 *   P  player start                must be empty)
 *   w  night watchman           h  blade sliding left / right
 *                               j  blade sliding up / down
 *
 * Every stage is checked by `moonstep --verify` (solver.c), which searches
 * for an input sequence that lights every lantern and reaches the gate.
 * ----------------------------------------------------------------------------
 */

#ifndef STAGES_H
#define STAGES_H

#include "config.h"

typedef struct stage_def_s
{
    const char *name;
    const char *hint;            /* teaching line shown when the stage opens */
    int         district;        /* 0 .. DISTRICT_COUNT - 1                  */
    float       par_seconds;     /* beat it to earn the moon seal            */
    const char *rows[GRID_HEIGHT];
} stage_def_t;

const stage_def_t *stages_get(int stage_index);

const char *stages_district_name(int district);

/* "1-3" style code: district number and position within it. */
void stages_code(int stage_index, char *buffer, int buffer_size);

/* How many times `glyph` appears in a stage (lanterns, charms, ...). */
int stages_count_glyph(int stage_index, char glyph);

#endif /* STAGES_H */
