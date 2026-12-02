#ifndef SURFER_PROFILE_H
#define SURFER_PROFILE_H

#include "ai_view.h"
#include "petelib_input.h"

enum
{
    PROFILE_KNOT_COUNT = 7,
    PROFILE_WIDTH = 800,
    PROFILE_HEIGHT = 360,
    PROFILE_FPS = 60
}
;
#define PROFILE_TITLE "Wave profile"

typedef struct profile_s
{
    float height[PROFILE_KNOT_COUNT];
    float a[PROFILE_KNOT_COUNT], b[PROFILE_KNOT_COUNT], c[PROFILE_KNOT_COUNT],
        d[PROFILE_KNOT_COUNT];
    int selected;
    bool show_rider;
    rider_view_t rider;
    pl_input_t input;
}
profile_t;

void profile_init(profile_t *profile);
void profile_frame(profile_t *profile, float seconds);
#endif
