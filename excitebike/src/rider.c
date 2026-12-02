/*
 * rider.c
 * ----------------------------------------------------------------------------
 * Riders in a race (see rider.h for the order of a step).
 * ----------------------------------------------------------------------------
 */

#include "rider.h"

#include <math.h>
#include <stdio.h>

#include "petelib_random.h"

#include "audio.h"
#include "game.h"
#include "input.h"
#include "particles.h"
#include "race.h"
#include "rival.h"
#include "roster.h"
#include "tracks.h"

#define BUMP_COOLDOWN 0.4f
#define BLOCKED_SECONDS 0.35f
#define WRECK_BOUNCE 0.35f
#define WRECK_SLIDE_DECEL 520.0f
#define HEARING_DISTANCE 900.0f
#define RIVAL_EVENT_VOLUME 0.55f
#define ROOST_INTERVAL 0.045f
#define ROOST_TURBO_INTERVAL 0.028f
#define EFFECT_DISTANCE 1100.0f /* skip particles for far riders      */
#define REMOUNT_MAX_HEAT 0.6f

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

static float clampf(const float value, const float low, const float high)
{
    return value < low ? low : (value > high ? high : value);
}

static bool is_player(const entity_t *const rider)
{
    return entity_has_flag(rider, ENTITY_FLAG_PLAYER);
}

/* Effects for rivals get quieter with distance from the player. */
static float event_volume(const game_t *const game, const entity_t *const rider)
{
    if (is_player(rider))
    {
        return 1.0f;
    }
    const entity_t *const player = race_player_const(game);
    if (player == NULL)
    {
        return RIVAL_EVENT_VOLUME;
    }
    const float distance = fabsf(rider->x - player->x);
    return clampf(1.0f - distance / HEARING_DISTANCE, 0.0f, 1.0f) * RIVAL_EVENT_VOLUME;
}

static bool near_camera(const game_t *const game, const entity_t *const rider)
{
    const float center = game->render.camera_x + (float)VIRTUAL_WIDTH * 0.5f;
    return fabsf(rider->x - center) < EFFECT_DISTANCE;
}

static bool changing_lanes(const entity_t *const rider)
{
    return fabsf(rider->z - track_lane_depth(rider->lane_target)) > 0.5f;
}

static Color surface_color(const game_t *const game, const surface_t surface)
{
    const venue_def_t *const venue = tracks_venue(game->track.venue);
    switch (surface)
    {
    case SURFACE_MUD:
        return venue->mud;
    case SURFACE_WATER:
        return venue->water;
    case SURFACE_ROUGH:
        return venue->rocks;
    default:
        return venue->soil_groove;
    }
}

const char *rider_crash_text(const crash_cause_t cause)
{
    switch (cause)
    {
    case CRASH_LANDING:
        return "WIPEOUT";
    case CRASH_CASED:
        return "CASED IT";
    case CRASH_LOOPED:
        return "LOOPED OUT";
    case CRASH_BALE:
        return "HAY BALE!";
    case CRASH_RIDER:
        return "TANGLED UP";
    default:
        return "DOWN";
    }
}

/* ========================================================================== */
/* Spawning and controls                                                      */
/* ========================================================================== */

entity_t *rider_spawn(game_t *const game, const int roster_id, const int grid_slot, const float x,
                      const int lane, const bool player)
{
    entity_t *const rider = entity_spawn(game, ENTITY_KIND_RIDER);
    if (rider == NULL)
    {
        return NULL;
    }
    rider->roster_id = roster_id;
    rider->grid_slot = grid_slot;
    rider->place = grid_slot + 1;
    rider->anim_time = (float)grid_slot * 0.37f;
    bike_place(rider, &game->track, x, lane);
    rider->engine_power = player ? 1.0f : roster_get(roster_id)->power[game->track.venue];
    if (player)
    {
        rider->flags |= ENTITY_FLAG_PLAYER;
    }
    if (!player || game->race.autopilot)
    {
        rival_attach(game, rider);
        if (player)
        {
            rider->flags |= ENTITY_FLAG_AUTOPILOT;
        }
    }
    return rider;
}

void rider_controls_from_input(const game_t *const game, bike_controls_t *const out_controls)
{
    const input_state_t *const input = &game->input;
    out_controls->throttle = input_held(game, INPUT_BUTTON_THROTTLE);
    out_controls->turbo = input_held(game, INPUT_BUTTON_TURBO);
    out_controls->lean = input->move.x;
    out_controls->lane_change = input->move.y < -0.5f ? -1 : (input->move.y > 0.5f ? 1 : 0);
}

static void gather_controls(game_t *const game, entity_t *const rider, const float delta_seconds,
                            bike_controls_t *const controls)
{
    if (entity_has_flag(rider, ENTITY_FLAG_FINISHED))
    {
        /* Cool down lap: roll to a stop. */
        controls->throttle = false;
        controls->turbo = false;
        controls->lean = 0.0f;
        controls->lane_change = 0;
        return;
    }
    if (!is_player(rider) || entity_has_flag(rider, ENTITY_FLAG_AUTOPILOT))
    {
        rival_think(game, rider, delta_seconds, controls);
        return;
    }
    rider_controls_from_input(game, controls);
}

/* True when a bike sits alongside in `lane`, so moving across would hit it. */
static bool lane_occupied(game_t *const game, const entity_t *const rider, const int lane)
{
    const float lane_z = track_lane_depth(lane);
    for (int slot = 0; slot < game->race.rider_count; ++slot)
    {
        const entity_t *const other = race_rider(game, slot);
        if (other == NULL || other == rider || other->crash_timer > 0.0f ||
            other->ghost_timer > 0.0f || rider->ghost_timer > 0.0f ||
            entity_has_flag(other, ENTITY_FLAG_FINISHED))
        {
            continue;
        }
        const bool in_lane =
            fabsf(other->z - lane_z) < SAME_LANE_DEPTH || other->lane_target == lane;
        if (in_lane && fabsf(other->x - rider->x) < BIKE_LENGTH + 4.0f &&
            fabsf(other->h - rider->h) < RIDER_HEIGHT)
        {
            return true;
        }
    }
    return false;
}

/* ========================================================================== */
/* Crashes                                                                    */
/* ========================================================================== */

static void bump_feedback(game_t *const game, entity_t *const rider)
{
    if (rider->bump_timer > 0.0f)
    {
        return;
    }
    rider->bump_timer = BUMP_COOLDOWN;
    const float volume = event_volume(game, rider);
    if (volume > 0.02f)
    {
        audio_play_volume(game, SFX_BUMP, 0.1f, volume);
    }
    if (near_camera(game, rider))
    {
        particles_dust(game, rider->x, rider->z, rider->h, 4,
                       tracks_venue(game->track.venue)->soil_top, 0.6f);
    }
}

static void start_crash(game_t *const game, entity_t *const rider)
{
    rider->crashes += 1;
    const float direction = pl_random_chance(0.5f) ? 1.0f : -1.0f;

    rider->wreck_x = rider->x;
    rider->wreck_h = rider->h + 8.0f;
    rider->wreck_vx = rider->speed * 0.75f;
    rider->wreck_vh = (rider->on_ground ? 120.0f : fmaxf(rider->vh * 0.4f, 60.0f)) + 140.0f;
    rider->wreck_angle = rider->pitch;
    rider->wreck_spin = direction * pl_random_float_range(5.0f, 9.0f);

    rider->body_x = rider->x - 4.0f;
    rider->body_h = rider->h + 34.0f;
    rider->body_vx = rider->speed * 0.95f + 30.0f;
    rider->body_vh = pl_random_float_range(220.0f, 300.0f);
    rider->body_angle = rider->pitch;
    rider->body_spin = -direction * pl_random_float_range(6.0f, 11.0f);

    const roster_entry_t *const entry = roster_get(rider->roster_id);
    const venue_def_t *const venue = tracks_venue(game->track.venue);
    if (near_camera(game, rider))
    {
        particles_dust(game, rider->x, rider->z, rider->h, 14, venue->soil_top, 1.3f);
        particles_sparks(game, rider->x, rider->z, rider->h + 10.0f, 8);
        particles_debris(game, rider->x, rider->z, rider->h + 12.0f, rider->speed, entry->bike, 5);
        if (rider->crash_cause == CRASH_BALE)
        {
            particles_straw(game, rider->x + BIKE_LENGTH * 0.5f, rider->z, rider->h + 12.0f, 22);
        }
    }

    const float volume = event_volume(game, rider);
    if (volume > 0.02f)
    {
        audio_play_volume(game, SFX_CRASH, 0.08f, volume);
        if (rider->crash_cause == CRASH_BALE)
        {
            audio_play_volume(game, SFX_BALE, 0.1f, volume);
        }
    }
    if (is_player(rider))
    {
        game_shake(game, SHAKE_CRASH);
        particles_text(game, rider->x, rider->z, rider->h + 70.0f,
                       rider_crash_text(rider->crash_cause), (Color)
                       {
                           255, 96, 80, 255
                       }
                       );
    }
}

void rider_force_crash(game_t *const game, entity_t *const rider, const crash_cause_t cause)
{
    if (rider->crash_timer > 0.0f)
    {
        return;
    }
    bike_crash(rider, cause);
    start_crash(game, rider);
}

/* Simple tumbling body: falls, bounces off the ground, slides to a stop. */
static void tumble(const track_state_t *const track, float *const x, float *const h,
                   float *const vx, float *const vh, float *const angle, float *const spin,
                   const float delta_seconds)
{
    *vh -= GRAVITY * delta_seconds;
    *x += *vx * delta_seconds;
    *h += *vh * delta_seconds;
    *angle += *spin * delta_seconds;
    const float ground = track_height_at(track, *x);
    if (*h <= ground)
    {
        *h = ground;
        if (*vh < 0.0f)
        {
            *vh = -*vh * WRECK_BOUNCE;
            *spin *= 0.6f;
        }
        if (*vh < 40.0f)
        {
            *vh = 0.0f;
        }
        *vx = *vx > WRECK_SLIDE_DECEL * delta_seconds ? *vx - WRECK_SLIDE_DECEL * delta_seconds
                                                      : 0.0f;
        *spin *= 0.9f;
    }
}

static bool remount_cell_safe(const track_state_t *const track, const int cell, const int lane)
{
    return fabsf(track_cell_slope(track, cell)) < 0.001f &&
           fabsf(track_cell_slope(track, cell + 1)) < 0.001f &&
           track_cell_surface(track, cell, lane) != SURFACE_BALE &&
           track_cell_surface(track, cell + 1, lane) != SURFACE_BALE &&
           track_cell_surface(track, cell + 2, lane) != SURFACE_BALE;
}

/* Back on the bike at the nearest flat, clear spot to where it came to
 * rest (preferring a little behind, never far ahead). */
static void remount(game_t *const game, entity_t *const rider)
{
    const track_state_t *const track = &game->track;
    const int base = (int)floorf(fmaxf(rider->wreck_x, rider->x) / CELL_WIDTH);
    int chosen_cell = base;
    int chosen_lane = rider->lane;
    bool found = false;

    for (int pass = 0; pass < 2 && !found; ++pass)
    {
        const int first = pass == 0 ? 0 : 1;
        const int last = pass == 0 ? REMOUNT_SEARCH_BACK : REMOUNT_SEARCH_AHEAD;
        for (int offset = first; offset <= last && !found; ++offset)
        {
            const int cell = pass == 0 ? base - offset : base + offset;
            for (int attempt = 0; attempt < LANE_COUNT && !found; ++attempt)
            {
                const int lane = (rider->lane + attempt) % LANE_COUNT;
                if (remount_cell_safe(track, cell, lane))
                {
                    chosen_cell = cell;
                    chosen_lane = lane;
                    found = true;
                }
            }
        }
    }

    const float heat = rider->heat;
    bike_place(rider, track, (float)chosen_cell * CELL_WIDTH + CELL_WIDTH * 0.5f, chosen_lane);
    rider->ghost_timer = GHOST_SECONDS;
    rider->heat = heat < REMOUNT_MAX_HEAT ? heat : REMOUNT_MAX_HEAT;
    rider->suspension = 0.5f;
}

static void update_crash(game_t *const game, entity_t *const rider, const float delta_seconds)
{
    const track_state_t *const track = &game->track;
    rider->crash_timer -= delta_seconds;
    tumble(track, &rider->wreck_x, &rider->wreck_h, &rider->wreck_vx, &rider->wreck_vh,
           &rider->wreck_angle, &rider->wreck_spin, delta_seconds);
    tumble(track, &rider->body_x, &rider->body_h, &rider->body_vx, &rider->body_vh,
           &rider->body_angle, &rider->body_spin, delta_seconds);
    if (rider->crash_timer <= 0.0f)
    {
        rider->crash_timer = 0.0f;
        remount(game, rider);
    }
}

/* ========================================================================== */
/* Events                                                                     */
/* ========================================================================== */

static void react_to_events(game_t *const game, entity_t *const rider, const unsigned int events)
{
    const venue_def_t *const venue = tracks_venue(game->track.venue);
    const float volume = event_volume(game, rider);
    const bool audible = volume > 0.02f;
    const bool visible = near_camera(game, rider);
    const bool player = is_player(rider);

    if ((events & BIKE_EVENT_CRASHED) != 0u)
    {
        start_crash(game, rider);
        return;
    }
    if ((events & BIKE_EVENT_TAKEOFF) != 0u)
    {
        if (audible)
        {
            audio_play_volume(game, SFX_TAKEOFF, 0.08f, volume * 0.7f);
        }
        if (visible)
        {
            particles_dust(game, rider->x - 12.0f, rider->z, rider->h, 5, venue->soil_top, 0.7f);
        }
    }
    if ((events & BIKE_EVENT_LANDED) != 0u)
    {
        const float impact = clampf(rider->air_time * 0.9f, 0.15f, 1.0f);
        rider->suspension = impact;
        if (visible)
        {
            const int count = 3 + (int)(impact * 10.0f);
            particles_dust(game, rider->x, rider->z, rider->h, count, venue->soil_top,
                           0.6f + impact);
        }
        switch (rider->last_landing)
        {
        case LANDING_PERFECT:
            rider->perfects += 1;
            if (audible)
            {
                audio_play_volume(game, SFX_PERFECT, 0.02f, volume);
            }
            if (player)
            {
                particles_text(game, rider->x, rider->z, rider->h + 64.0f, "PERFECT!",
                               (Color)
                               {
                                   255, 222, 96, 255
                               }
                               );
                game_shake(game, SHAKE_LANDING);
            }
            break;
        case LANDING_CLEAN:
            if (audible)
            {
                audio_play_volume(game, SFX_LAND, 0.1f, volume);
            }
            break;
        case LANDING_ROUGH:
            rider->roughs += 1;
            if (audible)
            {
                audio_play_volume(game, SFX_ROUGH, 0.08f, volume);
            }
            if (player)
            {
                particles_text(game, rider->x, rider->z, rider->h + 64.0f, "ROUGH",
                               (Color)
                               {
                                   255, 150, 70, 255
                               }
                               );
                game_shake(game, SHAKE_ROUGH);
            }
            break;
        case LANDING_HOP:
        default:
            if (audible)
            {
                audio_play_volume(game, SFX_LAND, 0.15f, volume * 0.45f);
            }
            break;
        }
    }
    if ((events & BIKE_EVENT_OVERHEATED) != 0u)
    {
        if (audible)
        {
            audio_play_volume(game, SFX_OVERHEAT, 0.0f, volume);
        }
        if (visible)
        {
            for (int puff = 0; puff < 6; ++puff)
            {
                particles_smoke(game, rider->x - 6.0f, rider->z, rider->h + 18.0f,
                                (Color)
                                {
                                    230, 230, 230, 200
                                }
                                , 1.4f);
            }
        }
        if (player)
        {
            particles_text(game, rider->x, rider->z, rider->h + 70.0f, "OVERHEAT!",
                           (Color)
                           {
                               255, 80, 60, 255
                           }
                           );
        }
    }
    if ((events & BIKE_EVENT_RECOVERED) != 0u && audible)
    {
        audio_play_volume(game, SFX_RECOVER, 0.0f, volume * 0.7f);
    }
    if ((events & BIKE_EVENT_ENTER_WATER) != 0u)
    {
        if (audible)
        {
            audio_play_volume(game, SFX_SPLASH, 0.12f, volume);
        }
        if (visible)
        {
            particles_splash(game, rider->x, rider->z, rider->h, 16, venue->water, rider->speed);
        }
    }
    if ((events & BIKE_EVENT_ENTER_MUD) != 0u)
    {
        if (audible)
        {
            audio_play_volume(game, SFX_MUD, 0.12f, volume);
        }
        if (visible)
        {
            particles_splash(game, rider->x, rider->z, rider->h, 12, venue->mud, rider->speed);
        }
    }
    if ((events & BIKE_EVENT_LANE_START) != 0u && player)
    {
        audio_play_volume(game, SFX_LANE, 0.05f, 0.35f);
    }
}

/* ========================================================================== */
/* Laps                                                                       */
/* ========================================================================== */

static void update_laps(game_t *const game, entity_t *const rider)
{
    if (entity_has_flag(rider, ENTITY_FLAG_FINISHED))
    {
        return;
    }
    const track_state_t *const track = &game->track;
    race_state_t *const race = &game->race;
    while (rider->x >= (float)(rider->laps_done + 1) * track->length)
    {
        rider->laps_done += 1;
        const float lap = race->clock - rider->lap_start;
        rider->last_lap = lap;
        if (rider->best_lap <= 0.0f || lap < rider->best_lap)
        {
            rider->best_lap = lap;
        }
        rider->lap_start = race->clock;

        if (rider->laps_done >= track->laps)
        {
            race_on_finish(game, rider);
            return;
        }
        if (is_player(rider))
        {
            const bool final_lap = rider->laps_done == track->laps - 1;
            audio_play(game, final_lap ? SFX_FINAL_LAP : SFX_LAP, 0.0f);
            if (final_lap)
            {
                race->final_lap_called = true;
                particles_text(game, rider->x + 120.0f, rider->z, rider->h + 90.0f, "FINAL LAP",
                               (Color)
                               {
                                   255, 255, 255, 255
                               }
                               );
            }
        }
    }
}

/* ========================================================================== */
/* Contact                                                                    */
/* ========================================================================== */

static bool can_touch(const entity_t *const rider)
{
    return rider != NULL && rider->crash_timer <= 0.0f && rider->ghost_timer <= 0.0f &&
           !entity_has_flag(rider, ENTITY_FLAG_FINISHED);
}

static void resolve_contact(game_t *const game)
{
    race_state_t *const race = &game->race;
    for (int first = 0; first < race->rider_count; ++first)
    {
        for (int second = first + 1; second < race->rider_count; ++second)
        {
            entity_t *const a = race_rider(game, first);
            entity_t *const b = race_rider(game, second);
            if (!can_touch(a) || !can_touch(b))
            {
                continue;
            }
            if (fabsf(a->z - b->z) > SAME_LANE_DEPTH || fabsf(a->h - b->h) > RIDER_HEIGHT)
            {
                continue;
            }
            const float dx = b->x - a->x;
            if (fabsf(dx) >= BIKE_LENGTH)
            {
                continue;
            }
            entity_t *const rear = dx >= 0.0f ? a : b;
            entity_t *const front = dx >= 0.0f ? b : a;

            /* Mostly side by side: whoever was moving across goes back. */
            if (fabsf(dx) < BIKE_LENGTH * 0.6f && (changing_lanes(a) || changing_lanes(b)))
            {
                entity_t *const mover = changing_lanes(a) ? a : b;
                mover->lane_target = mover->lane_from;
                bump_feedback(game, mover);
                continue;
            }

            const float closing = rear->speed - front->speed;
            if (closing > BUMP_CRASH_SPEED)
            {
                bike_crash(rear, CRASH_RIDER);
                start_crash(game, rear);
                if (front->bobble_timer < 0.25f)
                {
                    front->bobble_timer = 0.25f;
                }
                bump_feedback(game, front);
                continue;
            }
            rear->x = front->x - BIKE_LENGTH;
            if (rear->on_ground)
            {
                rear->h = track_height_at(&game->track, rear->x);
            }
            if (rear->speed > front->speed)
            {
                rear->speed = front->speed * 0.98f;
            }
            bump_feedback(game, rear);
        }
    }
}

/* ========================================================================== */
/* Presentation                                                               */
/* ========================================================================== */

static void update_presentation(game_t *const game, entity_t *const rider,
                                const float delta_seconds, const bool frozen)
{
    const venue_def_t *const venue = tracks_venue(game->track.venue);
    rider->anim_time += delta_seconds;
    rider->wheel_angle += rider->speed / WHEEL_RADIUS * delta_seconds;
    if (rider->wheel_angle > 1000.0f)
    {
        rider->wheel_angle -= 1000.0f;
    }
    const float lean_target = rider->crash_timer > 0.0f ? 0.0f : rider->ctl_lean;
    rider->lean_pose += (lean_target - rider->lean_pose) * clampf(8.0f * delta_seconds, 0.0f, 1.0f);
    rider->suspension *= expf(-7.0f * delta_seconds);
    if (rider->bump_timer > 0.0f)
    {
        rider->bump_timer -= delta_seconds;
    }
    if (rider->blocked_timer > 0.0f)
    {
        rider->blocked_timer -= delta_seconds;
    }
    if (rider->crash_timer > 0.0f || !near_camera(game, rider))
    {
        return;
    }

    const bool driving = (rider->ctl_throttle || rider->ctl_turbo) && bike_is_riding(rider) &&
                         rider->bobble_timer <= 0.0f;
    const float rear_x = rider->x - WHEEL_BASE * 0.5f;

    /* Roost from the rear wheel. */
    if (!frozen && rider->on_ground && driving && rider->speed > 40.0f)
    {
        rider->roost_timer -= delta_seconds;
        if (rider->roost_timer <= 0.0f)
        {
            rider->roost_timer = rider->ctl_turbo ? ROOST_TURBO_INTERVAL : ROOST_INTERVAL;
            const surface_t surface = track_surface_at(&game->track, rear_x, rider->lane);
            if (surface == SURFACE_WATER)
            {
                particles_splash(game, rear_x, rider->z, rider->h, 2, venue->water,
                                 -rider->speed * 0.3f);
            }
            else
            {
                particles_roost(game, rider, surface_color(game, surface),
                                rider->ctl_turbo ? 2 : 1);
            }
        }
    }

    /* Exhaust: blue-grey puffs when revving, white smoke when hot. */
    rider->exhaust_timer -= delta_seconds;
    if (rider->exhaust_timer <= 0.0f)
    {
        const float exhaust_x = rider->x - WHEEL_BASE * 0.6f;
        const float exhaust_h = rider->h + 16.0f;
        if (rider->stall_timer > 0.0f)
        {
            rider->exhaust_timer = 0.07f;
            particles_smoke(game, rider->x - 2.0f, rider->z, rider->h + 20.0f,
                            (Color)
                            {
                                220, 220, 220, 190
                            }
                            , 1.2f);
        }
        else if (rider->heat > HEAT_WARNING)
        {
            rider->exhaust_timer = 0.16f;
            particles_smoke(game, exhaust_x, rider->z, exhaust_h, (Color)
            {
                240, 240, 240, 150
            }
            ,
                            0.9f);
        }
        else if (driving)
        {
            rider->exhaust_timer = rider->ctl_turbo ? 0.09f : 0.16f;
            particles_smoke(game, exhaust_x, rider->z, exhaust_h, (Color)
            {
                150, 156, 170, 110
            }
            ,
                            0.6f);
        }
        else
        {
            rider->exhaust_timer = 0.3f;
        }
    }
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

void rider_update_all(game_t *const game, const float delta_seconds, const bool frozen)
{
    race_state_t *const race = &game->race;
    for (int slot = 0; slot < race->rider_count; ++slot)
    {
        entity_t *const rider = race_rider(game, slot);
        if (rider == NULL)
        {
            continue;
        }

        bike_controls_t controls =
        {
            false, false, 0.0f, 0
        }
        ;
        gather_controls(game, rider, delta_seconds, &controls);

        if (frozen)
        {
            /* On the grid: engines rev, nothing moves. */
            rider->ctl_throttle = controls.throttle || controls.turbo;
            rider->ctl_turbo = controls.turbo;
            rider->ctl_lean = 0.0f;
            update_presentation(game, rider, delta_seconds, true);
            continue;
        }

        if (rider->crash_timer > 0.0f)
        {
            update_crash(game, rider, delta_seconds);
            update_presentation(game, rider, delta_seconds, false);
            continue;
        }

        if (controls.lane_change != 0 && rider->on_ground && rider->lane == rider->lane_target)
        {
            int target = rider->lane + controls.lane_change;
            target = target < 0 ? 0 : (target >= LANE_COUNT ? LANE_COUNT - 1 : target);
            if (target != rider->lane && lane_occupied(game, rider, target))
            {
                controls.lane_change = 0;
                if (is_player(rider) && rider->blocked_timer <= 0.0f)
                {
                    audio_play_volume(game, SFX_BUMP, 0.05f, 0.5f);
                }
                rider->blocked_timer = BLOCKED_SECONDS;
            }
        }

        const unsigned int events = bike_step(&game->track, rider, &controls, delta_seconds);
        react_to_events(game, rider, events);
        update_laps(game, rider);
        update_presentation(game, rider, delta_seconds, false);
    }
    if (!frozen)
    {
        resolve_contact(game);
    }
}
