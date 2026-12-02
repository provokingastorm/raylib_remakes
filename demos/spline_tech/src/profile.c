#include "profile.h"
#include "raymath.h"

typedef enum profile_button_e
{
    PROFILE_LEFT,
    PROFILE_RIGHT,
    PROFILE_UP,
    PROFILE_DOWN,
    PROFILE_SWITCH_VIEW,
    PROFILE_RESET,
    PROFILE_PAUSE,
    PROFILE_PATROL,
    PROFILE_CHASE,
    PROFILE_AVOID,
    PROFILE_BUTTON_COUNT
}
profile_button_t;

static const float stations[PROFILE_KNOT_COUNT] =
{
    40, 160, 280, 400, 520, 640, 760
}
;

static const pl_input_binding_t bindings[PROFILE_BUTTON_COUNT] =
{
    [PROFILE_LEFT] =
    {
        .keys =
        {
            KEY_LEFT
        }
    }
    ,       [PROFILE_RIGHT] =
    {
        .keys =
        {
            KEY_RIGHT
        }
    }
    ,
    [PROFILE_UP] =
    {
        .keys =
        {
            KEY_UP
        }
    }
    ,           [PROFILE_DOWN] =
    {
        .keys =
        {
            KEY_DOWN
        }
    }
    ,
    [PROFILE_SWITCH_VIEW] =
    {
        .keys =
        {
            KEY_TAB
        }
    }
    , [PROFILE_RESET] =
    {
        .keys =
        {
            KEY_R
        }
    }
    ,
    [PROFILE_PAUSE] =
    {
        .keys =
        {
            KEY_SPACE
        }
    }
    ,     [PROFILE_PATROL] =
    {
        .keys =
        {
            KEY_ONE
        }
    }
    ,
    [PROFILE_CHASE] =
    {
        .keys =
        {
            KEY_TWO
        }
    }
    ,       [PROFILE_AVOID] =
    {
        .keys =
        {
            KEY_THREE
        }
    }
}
;

static const pl_input_config_t controls =
{
    .bindings = bindings,
                                            .button_count = PROFILE_BUTTON_COUNT,
                                            .left = PROFILE_LEFT,
                                            .right = PROFILE_RIGHT,
                                            .up = PROFILE_UP,
                                            .down = PROFILE_DOWN,
                                            .stick_deadzone = 0.25f,
                                            .stick_menu_threshold = 0.6f
                                            }
                                            ;

static spline_t profile_surface(profile_t *profile)
{
    return (
        spline_t)
        {
            stations, PROFILE_KNOT_COUNT, profile->a, profile->b, profile->c, profile->d
        }
        ;
}

void profile_init(profile_t *profile)
{
    *profile = (profile_t)
    {
        .height =
        {
            210, 220, 195, 115, 160, 215, 205
        }
        , .selected = -1
    }
    ;
    spline_t surface = profile_surface(profile);
    spline_compute(&surface, profile->height);
    rider_view_init(&profile->rider);
}

static void edit_surface(profile_t *profile, const spline_t *surface)
{
    Vector2 mouse = GetMousePosition();
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        for (int i = 0; i < PROFILE_KNOT_COUNT; ++i)
        {
            if (CheckCollisionPointCircle(mouse, (Vector2)
            {
                stations[i], profile->height[i]
            }
            , 12))
            {
                profile->selected = i;
            }
        }
    }
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT))
    {
        profile->selected = -1;
    }
    if (profile->selected >= 0)
    {
        profile->height[profile->selected] = Clamp(mouse.y, 60.0f, 310.0f);
        spline_compute(surface, profile->height);
    }
    DrawText("Wave profile", 32, 18, 24, RAYWHITE);
    DrawText("Drag a knot to change the surface     Tab   Watch surfer AI", 32, 328, 16, LIGHTGRAY);
    Vector2 previous =
    {
        stations[0], profile->height[0]
    }
    ;
    for (int pixel = (int)stations[0] + 1; pixel <= (int)stations[PROFILE_KNOT_COUNT - 1]; ++pixel)
    {
        float x = (float)pixel;
        Vector2 next =
        {
            x, spline_height(surface, x)
        }
        ;
        DrawLineEx(previous, next, 2, SKYBLUE);
        previous = next;
    }
    for (int i = 0; i < PROFILE_KNOT_COUNT; ++i)
    {
        DrawCircleV((Vector2)
        {
            stations[i], profile->height[i]
        }
        , 6, GOLD);
    }
}

static void rider_controls(rider_view_t *view, const pl_input_t *input)
{
    if (pl_input_pressed(input, PROFILE_RESET))
    {
        rider_view_init(view);
    }
    if (pl_input_pressed(input, PROFILE_PAUSE))
    {
        view->paused = !view->paused;
    }
    if (pl_input_pressed(input, PROFILE_PATROL))
    {
        view->ai.mode = SURF_MODE_PATROL;
    }
    if (pl_input_pressed(input, PROFILE_CHASE))
    {
        view->ai.mode = SURF_MODE_CHASE;
    }
    if (pl_input_pressed(input, PROFILE_AVOID))
    {
        view->ai.mode = SURF_MODE_AVOID;
    }
}

void profile_frame(profile_t *profile, float seconds)
{
    pl_input_poll(&profile->input, &controls);
    if (pl_input_pressed(&profile->input, PROFILE_SWITCH_VIEW))
    {
        profile->show_rider = !profile->show_rider;
        profile->selected = -1;
    }
    spline_t surface = profile_surface(profile);
    BeginDrawing();
    ClearBackground((Color)
    {
        19, 37, 49, 255
    }
    );
    if (profile->show_rider)
    {
        rider_controls(&profile->rider, &profile->input);
        Vector2 stick =
        {
            profile->input.move.x, -profile->input.move.y
        }
        ;
        rider_view_frame(&profile->rider, &surface, stick, seconds);
    }
    else
    {
        edit_surface(profile, &surface);
    }
    EndDrawing();
    pl_input_end_step(&profile->input);
}
