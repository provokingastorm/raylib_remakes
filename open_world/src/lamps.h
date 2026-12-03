/*
 * lamps.h
 * ----------------------------------------------------------------------------
 * Breakable street lamps.
 *
 * A car that hits a lamp post faster than walking pace knocks it over and
 * keeps going (a little slower); explosions flatten posts nearby.  The post
 * tips over away from the hit, sparks, and lies in the street with its light
 * out.  Knocked-down posts are put back after a few minutes, once nobody is
 * around to see it happen.
 *
 * The posts themselves are city data (city.h: base, yaw, collision box);
 * whether each one is standing lives here, in game->lamps.  A down post's
 * box stops being solid.  Standing posts are drawn from per-chunk meshes
 * that render.c rebuilds when `dirty_chunks` says a post in that chunk
 * changed; falling and fallen posts are drawn one by one.
 *
 * Co-op: the host decides; clients get the list of down posts in every
 * state snapshot and animate the fall themselves.
 * ----------------------------------------------------------------------------
 */

#ifndef LAMPS_H
#define LAMPS_H

#include <stdbool.h>

#include "raylib.h"
#include "config.h"
#include "entity.h"

#define LAMP_BREAK_SPEED     4.0f     /* m/s: slower cars just bump off     */
#define LAMP_FALL_SECONDS    0.7f     /* from upright to lying down         */
#define LAMP_RESPAWN_SECONDS 180.0f   /* down this long, and nobody near... */
#define LAMP_RESPAWN_CLEAR   70.0f    /* ...within this many meters         */
#define LAMP_MAX_DOWN        64       /* oldest goes back up past this      */

typedef struct lamp_state_s
{
    bool  down;
    float fall_yaw;   /* the way it fell                            */
    float time;       /* seconds since it was knocked down          */
} lamp_state_t;

typedef struct lamps_state_s
{
    lamp_state_t lamps[MAX_CITY_LAMPS];
    int          down_count;
    unsigned long long dirty_chunks;   /* render chunks to rebuild (bits) */
} lamps_state_t;

/* Every post standing (new game, title screen). */
void lamps_reset(game_t *game);

/* Fall animation and putting posts back up.  One fixed step. */
void lamps_update(game_t *game, float delta_seconds);

/* The lamp a city box belongs to, or -1. */
int lamps_from_box(const game_t *game, int box);

/* Knocks a post over, falling along `direction` (XZ).  False if it was
 * already down. */
bool lamps_knock_down(game_t *game, int lamp, Vector3 direction);

/* Puts a post back up. */
void lamps_restore(game_t *game, int lamp);

/* Explosions: every post within `radius` falls away from `position`. */
void lamps_blast(game_t *game, Vector3 position, float radius);

/* How far over a post leans: 0 upright .. 1 lying down. */
float lamps_fall_amount(const lamp_state_t *state);

/* Co-op client: the host's list of down posts replaces ours. */
void lamps_apply_down_list(game_t *game, const unsigned short *lamps, const float *yaws,
                           int count);

#endif /* LAMPS_H */
