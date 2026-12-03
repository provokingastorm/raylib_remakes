/*
 * breakables.h
 * ----------------------------------------------------------------------------
 * Street furniture that gives way: lamp posts, trees and traffic lights.
 *
 * A car that hits one faster than its kind's break speed knocks it over and
 * keeps going (slower: a tree costs more than a lamp post); explosions
 * flatten them too.  It tips over away from the hit and lies in the street;
 * a lamp's light goes out, a tree sheds leaves.  Fallen ones are put back
 * after a few minutes, once nobody is around to see it happen.
 *
 * What they are and where is city data (city.h: kind, base, yaw, size,
 * color, collision box); whether each one is standing lives here, in
 * game->breakables.  A fallen one's box stops being solid.  Standing ones
 * are drawn from per-chunk meshes that render.c rebuilds when
 * `dirty_chunks` says one in that chunk changed; falling and fallen ones
 * are drawn one by one.
 *
 * Co-op: the host decides; clients get the list of fallen ones in every
 * state snapshot and replay the fall (the host's sounds and particles
 * reach them as events).
 * ----------------------------------------------------------------------------
 */

#ifndef BREAKABLES_H
#define BREAKABLES_H

#include <stdbool.h>

#include "raylib.h"
#include "config.h"
#include "city.h"
#include "entity.h"

#define BREAKABLE_RESPAWN_SECONDS 180.0f /* down this long, and nobody near... */
#define BREAKABLE_RESPAWN_CLEAR 70.0f    /* ...within this many meters        */
#define BREAKABLE_MAX_DOWN 64            /* oldest goes back up past this     */

/* How each kind gives way. */
typedef struct breakable_kind_def_s
{
    float break_speed;  /* m/s: slower cars just bump off            */
    float keep_speed;   /* share of its speed the car keeps          */
    float fall_seconds; /* upright to lying down                     */
    float lie_angle;    /* radians from upright when it comes to rest */
} breakable_kind_def_t;

typedef struct breakable_state_s
{
    bool down;
    float fall_yaw; /* the way it fell                            */
    float time;     /* seconds since it was knocked down          */
} breakable_state_t;

typedef struct breakables_state_s
{
    breakable_state_t items[MAX_CITY_BREAKABLES];
    int down_count;
    unsigned long long dirty_chunks; /* render chunks to rebuild (bits) */
} breakables_state_t;

const breakable_kind_def_t *breakable_kind_def(breakable_kind_t kind);

/* Everything standing (new game, title screen). */
void breakables_reset(game_t *game);

/* Fall animation and putting things back up.  One fixed step. */
void breakables_update(game_t *game, float delta_seconds);

/* The breakable a city box belongs to, or -1. */
int breakables_from_box(const game_t *game, int box);

/* Knocks one over, falling along `direction` (XZ).  False if it was
 * already down. */
bool breakables_knock_down(game_t *game, int index, Vector3 direction);

/* Puts one back up. */
void breakables_restore(game_t *game, int index);

/* Explosions: everything within `radius` falls away from `position`. */
void breakables_blast(game_t *game, Vector3 position, float radius);

/* How far over it leans: 0 upright .. 1 lying down. */
float breakables_fall_amount(const game_t *game, int index);

/* Is street lamp `lamp` (an index into city->lamps) knocked down? */
bool breakables_lamp_down(const game_t *game, int lamp);

/* Co-op client: the host's list of fallen ones replaces ours. */
void breakables_apply_down_list(game_t *game, const unsigned short *indices, const float *yaws,
                                int count);

#endif /* BREAKABLES_H */
