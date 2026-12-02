#include "ai_view.h"
#include "petelib_math.h"
#include "raymath.h"
#include <math.h>

static const float step_time = 1.f / 60;
static const float half_width = 58, half_depth = 20;
static const Rectangle water =
{
    40, 72, 720, 220
}
;
static Vector2 screen(Vector3 p)
{
    return (Vector2)
    {
        water.x + water.width * (0.5f + p.x / (2 * half_width)),
                      water.y + water.height * (0.5f - p.z / (2 * half_depth))
                      }
                      ;
}
static void draw_board(const surf_board_t *board, Color color)
{
    Vector2 center = screen(board->position);
    Vector2 nose =
    {
        board->forward.x, -board->forward.z
    }
    ;
    DrawCircleV(center, 5, color);
    DrawLineEx(center, Vector2Add(center, Vector2Scale(nose, 14)), 3, color);
}
static const char *phase_name(surf_phase_t phase)
{
    switch (phase)
    {
    case SURF_PHASE_STAND:
        return "Paddling";
    case SURF_PHASE_RIDE:
        return "Riding";
    case SURF_PHASE_APPROACH:
        return "Approaching lip";
    case SURF_PHASE_LAUNCH:
        return "Launching";
    case SURF_PHASE_AIR:
        return "Aerial";
    case SURF_PHASE_LAND:
        return "Aligning to land";
    }
    return "";
}

static float surface_height(const spline_t *surface, float z)
{
    const float t = Clamp((z + half_depth) / (2 * half_depth), 0.f, 1.f);
    const float station =
        surface->stations[0] + t * (surface->stations[surface->count - 1] - surface->stations[0]);
    return (240.f - spline_height(surface, station)) / 25.f;
}
static float surface_crest(const spline_t *surface)
{
    float best = -half_depth, peak = surface_height(surface, best);
    for (float z = best + 0.5f; z <= half_depth; z += 0.5f)
    {
        const float h = surface_height(surface, z);
        if (h > peak)
        {
            best = z;
            peak = h;
        }
    }
    return best;
}

static const surf_aerial_t aerials[] =
{
    {
        SURF_DIRECTION_LEFT, SURF_BUTTON_ACTION, SURF_BUTTON_GRAB, false
    }
    ,
    {
        SURF_DIRECTION_UP_RIGHT, SURF_BUTTON_ACTION, SURF_BUTTON_R1, true
    }
}
;

void rider_view_init(rider_view_t *view)
{
    *view =
        (rider_view_t)
        {
            .wave =
            {
                {
                    -47, 0, 0
                }
                ,
                {
                    45, 0, 0
                }
                ,
                {
                    52, 0, 0
                }
                ,
                {
                    66, 0, 0
                }
                , true
            }
        }
        ;
    surfer_ai_init(&view->ai, 937u, aerials, sizeof(aerials) / sizeof(aerials[0]));
    view->rider = surf_board_default();
    view->other = surf_board_default();
    view->rider.position = (Vector3)
    {
        16, 0, -8
    }
    ;
    view->other.position = (Vector3)
    {
        4, 0, -6
    }
    ;
    view->other.pose = SURF_POSE_RIDING;
    view->other.forward = (Vector3)
    {
        -1, 0, 0
    }
    ;
}

static void rider_view_step(rider_view_t *view, const spline_t *surface, float crest, Vector2 stick)
{
    view->other.velocity =
        Vector3Add((Vector3)
        {
            stick.x * 8, 0, stick.y * 8
        }
        , view->other.momentum);
    view->other.position =
        Vector3Add(view->other.position, Vector3Scale(view->other.velocity, step_time));
    view->other.position.x = Clamp(view->other.position.x, -half_width, half_width);
    view->other.position.z = Clamp(view->other.position.z, -half_depth, half_depth);
    view->other.position.y = surface_height(surface, view->other.position.z);
    view->other.momentum = Vector3Scale(view->other.momentum, 0.9f);
    if (Vector2LengthSqr(stick) > 0)
    {
        view->other.forward = Vector3Normalize(view->other.velocity);
    }

    view->rider.region = view->rider.position.z >= crest - 1.f ? SURF_REGION_LIP : SURF_REGION_FACE;
    view->rider.position.y = surface_height(surface, view->rider.position.z) + view->altitude;
    // Spawn prone riders in the pocket even if the edited crest is behind them.
    if (view->rider.pose == SURF_POSE_PRONE)
    {
        view->rider.region = SURF_REGION_POCKET;
    }
    surf_board_t observed = view->other;
    observed.momentum = observed.velocity;
    surf_contact_t contact =
        surfer_ai_poll(&view->ai, step_time, &view->rider, &view->wave, &observed);
    if (contact.wipeout)
    {
        view->rider.pose = SURF_POSE_WIPEOUT;
        view->rider.velocity = contact.board_momentum; // Unit mass in this adapter.
        view->other.momentum = Vector3Add(view->other.momentum, contact.other_impulse);
        view->recovery = 1.f;
        view->altitude = view->vertical_speed = 0;
        view->rider.airborne = false;
    }
    if (view->rider.pose == SURF_POSE_WIPEOUT)
    {
        view->rider.position =
            Vector3Add(view->rider.position, Vector3Scale(view->rider.velocity, step_time));
        view->recovery -= step_time;
        if (view->recovery <= 0)
        {
            view->rider.position = (Vector3)
            {
                view->other.position.x > 0 ? -16.f : 16.f, 0, -8
            }
            ;
            view->rider.pose = SURF_POSE_PRONE;
            view->speed = 0;
        }
        return;
    }
    const surf_input_t *pad = &view->ai.pad;
    if (view->ai.previous.buttons[SURF_BUTTON_POP_UP] && !pad->buttons[SURF_BUTTON_POP_UP])
    {
        view->rider.pose = SURF_POSE_RIDING;
    }
    view->yaw += pad->steer * (view->rider.airborne ? 6.f : 2.8f) * step_time;
    Vector2 heading = pl_vector2_from_angle(view->yaw);
    view->rider.forward = (Vector3)
    {
        heading.y, 0, heading.x
    }
    ;
    view->rider.right = (Vector3)
    {
        view->rider.forward.z, 0, -view->rider.forward.x
    }
    ;
    if (view->rider.pose != SURF_POSE_RIDING)
    {
        return;
    }
    if (view->ai.previous.buttons[SURF_BUTTON_JUMP] && !pad->buttons[SURF_BUTTON_JUMP] &&
        view->rider.region == SURF_REGION_LIP && !view->rider.airborne)
    {
        view->rider.takeoff = view->rider.forward;
        view->vertical_speed = 9;
        view->rider.airborne = true;
    }
    if (view->rider.airborne)
    {
        view->vertical_speed -= 9.81f * step_time;
        view->altitude = fmaxf(0.f, view->altitude + view->vertical_speed * step_time);
        view->rider.airborne = view->altitude > 0;
    }
    const float desired_speed = 6 - pad->pitch * 3;
    view->speed += (desired_speed - view->speed) * 3 * step_time;
    const Vector3 old = view->rider.position;
    view->rider.position =
        Vector3Add(old, Vector3Scale(view->rider.forward, view->speed * step_time));
    view->rider.position.x = Clamp(view->rider.position.x, -half_width, half_width);
    view->rider.position.z = Clamp(view->rider.position.z, -half_depth, half_depth);
    view->rider.position.y = surface_height(surface, view->rider.position.z) + view->altitude;
    view->rider.velocity =
        Vector3Scale(Vector3Subtract(view->rider.position, old), 1.f / step_time);
    view->rider.momentum = view->rider.velocity;
}

static void rider_view_draw(const rider_view_t *view)
{
    const char *mode = view->ai.mode == SURF_MODE_PATROL  ? "Patrol"
                       : view->ai.mode == SURF_MODE_CHASE ? "Chase"
                                                          : "Avoid";
    DrawText(
        TextFormat("%s   /   %s", mode,
                   view->rider.pose == SURF_POSE_WIPEOUT ? "Wipeout" : phase_name(view->ai.phase)),
        32, 16, 23, RAYWHITE);
    DrawText(view->paused ? "Paused" : "Gold: AI rider     Mint: other rider", 32, 47, 16,
             LIGHTGRAY);
    const Vector2 goal = screen(view->ai.target);
    if (view->ai.phase == SURF_PHASE_RIDE)
    {
        DrawCircleLines((int)goal.x, (int)goal.y, 7, SKYBLUE);
    }
    draw_board(&view->other, (Color)
    {
        97, 221, 171, 255
    }
    );
    draw_board(&view->rider, GOLD);
    DrawText("1 Patrol   2 Chase   3 Avoid     Arrows move other rider     Space pause     R reset",
             32, 303, 16, RAYWHITE);
    DrawText("Tab   Edit wave profile", 32, 329, 16, LIGHTGRAY);
}

void rider_view_frame(rider_view_t *view, const spline_t *surface, Vector2 stick, float seconds)
{
    const float crest = surface_crest(surface);
    view->wave.face_start.y = view->wave.face_stop.y = surface_height(surface, 0);
    stick = pl_vector2_safe_normalize(stick);
    if (!view->paused)
    {
        view->remainder += Clamp(seconds, 0.f, 0.1f);
    }
    while (view->remainder >= step_time)
    {
        rider_view_step(view, surface, crest, stick);
        view->remainder -= step_time;
    }
    DrawRectangleRec(water, (Color)
    {
        24, 68, 88, 255
    }
    );
    const float lip_y = screen((Vector3)
    {
        0, 0, crest
    }
    ).y;
    DrawLineEx((Vector2)
    {
        water.x, lip_y
    }
    , (Vector2)
    {
        water.x + water.width, lip_y
    }
    , 1, SKYBLUE);
    DrawText("lip", 44, (int)lip_y - 14, 12, SKYBLUE);
    rider_view_draw(view);
}
