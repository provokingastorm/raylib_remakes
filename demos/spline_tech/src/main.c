#include "profile.h"

int main(void)
{
    InitWindow(PROFILE_WIDTH, PROFILE_HEIGHT, PROFILE_TITLE);
    SetTargetFPS(PROFILE_FPS);
    profile_t profile;
    profile_init(&profile);
    while (!WindowShouldClose())
    {
        profile_frame(&profile, GetFrameTime());
    }
    CloseWindow();
    return 0;
}
