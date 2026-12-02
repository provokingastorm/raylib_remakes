#ifndef SURFER_AI_VIEW_H
#define SURFER_AI_VIEW_H

#include "surfer_ai.h"
#include "spline.h"

typedef struct rider_view_s
{
    surfer_ai_t ai;
    surf_board_t rider, other;
    surf_wave_t wave;
    float yaw, speed, altitude, vertical_speed, recovery, remainder;
    bool paused;
} rider_view_t;

void rider_view_init(rider_view_t *view);
void rider_view_frame(rider_view_t *view, const spline_t *surface, Vector2 stick, float seconds);

#endif
