#include "demo_ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_DRAW_CALLS 16
#define FLOAT_TOLERANCE 0.0001f

typedef enum draw_kind { rounded_body, outline, solid_fill } draw_kind;

typedef struct draw_call
{
    draw_kind kind;
    Rectangle bounds;
    Color tint;
} draw_call;

static draw_call calls[MAX_DRAW_CALLS];
static int call_count;

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static void capture_call(draw_kind kind, Rectangle bounds, Color tint)
{
    CHECK(call_count < MAX_DRAW_CALLS);
    calls[call_count++] = (draw_call){kind, bounds, tint};
}

void DrawRectangleRounded(Rectangle bounds, float roundness, int segments, Color tint)
{
    (void)roundness;
    (void)segments;
    capture_call(rounded_body, bounds, tint);
}

void DrawRectangleLinesEx(Rectangle bounds, float line_thick, Color tint)
{
    (void)line_thick;
    capture_call(outline, bounds, tint);
}

void DrawRectangle(int x, int y, int width, int height, Color tint)
{
    capture_call(solid_fill, (Rectangle){(float)x, (float)y, (float)width, (float)height}, tint);
}

static void check_close(float actual, float expected)
{
    CHECK(fabsf(actual - expected) < FLOAT_TOLERANCE);
}

static void test_viewport(void)
{
    ui_viewport viewport = ui_make_viewport(800, 400, 1000, 500, false);
    check_close(viewport.camera.zoom, 1.25f);
    check_close(viewport.camera.offset.x, 0.0f);
    check_close(viewport.camera.offset.y, 0.0f);

    viewport = ui_make_viewport(800, 400, 900, 400, true);
    check_close(viewport.camera.zoom, 1.0f);
    check_close(viewport.screen_bounds.x, 50.0f);
    check_close(viewport.screen_bounds.width, 800.0f);

    viewport = ui_make_viewport(800, 400, 800, 701, false);
    check_close(viewport.camera.offset.y, 150.5f);
    viewport = ui_make_viewport(800, 400, 800, 701, true);
    check_close(viewport.camera.offset.y, 150.0f);
    check_close(viewport.screen_bounds.y, viewport.camera.offset.y);

    viewport = ui_make_viewport(800, 400, 400, 400, true);
    check_close(viewport.camera.zoom, 0.5f);
    check_close(viewport.screen_bounds.height, 200.0f);
}

static void test_panel(void)
{
    Rectangle bounds = {10, 20, 80, 60};
    ui_panel_style style = {
        .fill_color = {10, 20, 30, 255},
        .outline_color = {40, 50, 60, 255},
        .shadow_color = {70, 80, 90, 255},
        .shadow_offset = {3, 4},
        .roundness = 0.5f,
        .corner_segments = 8,
        .outline_thickness = 1.0f
    };
    call_count = 0;
    ui_draw_panel(bounds, &style);
    CHECK(call_count == 3);
    CHECK(calls[0].kind == rounded_body && calls[0].tint.r == 70);
    check_close(calls[0].bounds.x, 13.0f);
    check_close(calls[0].bounds.y, 24.0f);
    CHECK(calls[1].kind == rounded_body && calls[1].tint.r == 10);
    CHECK(calls[2].kind == outline && calls[2].tint.r == 40);

    call_count = 0;
    style.shadow_color.a = 0;
    style.outline_thickness = 0.0f;
    ui_draw_panel(bounds, &style);
    CHECK(call_count == 1);
    CHECK(calls[0].kind == rounded_body && calls[0].tint.r == 10);
}

static void test_progress(void)
{
    Rectangle bounds = {10, 20, 28, 10};

    call_count = 0;
    ui_draw_progress_fill(bounds, 2, -1.0f, 0, 0, RED);
    ui_draw_progress_fill(bounds, 2, 0.0f, 0, 0, RED);
    ui_draw_progress_fill(bounds, 5, 0.5f, 0, 0, RED);
    ui_draw_progress_fill(bounds, 2, 0.5f, 3, 4, RED);
    CHECK(call_count == 0);

    ui_draw_progress_fill(bounds, 2, 2.0f, 0, 0, RED);
    CHECK(call_count == 1 && calls[0].kind == solid_fill);
    check_close(calls[0].bounds.x, 12.0f);
    check_close(calls[0].bounds.y, 22.0f);
    check_close(calls[0].bounds.width, 24.0f);
    check_close(calls[0].bounds.height, 6.0f);

    call_count = 0;
    ui_draw_progress_fill(bounds, 2, 0.5f, 5, 3, RED);
    CHECK(call_count == 3);
    check_close(calls[0].bounds.width, 3.0f);
    check_close(calls[2].bounds.x, 22.0f);
    check_close(calls[2].bounds.width, 2.0f);
}

int main(void)
{
    test_viewport();
    test_panel();
    test_progress();
    return EXIT_SUCCESS;
}
