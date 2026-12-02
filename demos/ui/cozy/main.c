
#include "demo_ui.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define WINDOW_WIDTH 967
#define WINDOW_HEIGHT 333
#define WINDOW_TITLE "Cozy Retro UI - raylib C99"

#define TARGET_FPS 60
#define MIN_WINDOW_SCALE 0.65f
#define WINDOW_CORNER_SEGMENTS 8
#define WINDOW_ROUNDNESS 1.0f
#define PROGRESS_FILL_INSET 2
#define PROGRESS_SEGMENT_STRIDE 5
#define PROGRESS_SEGMENT_WIDTH 3

#define OUTLINE_THICKNESS 2.0f
#define SMALL_BORDER_RADIUS 6.0f
#define WINDOW_SHADOW_OFFSET 3
#define TITLE_BAR_HEIGHT 15

#define COLOR_BACKGROUND (Color){221, 211, 246, 255}
#define COLOR_PANEL (Color){251, 239, 220, 255}
#define COLOR_PANEL_LIGHT (Color){255, 247, 231, 255}
#define COLOR_OUTLINE (Color){91, 61, 42, 255}
#define COLOR_TEXT (Color){76, 49, 34, 255}
#define COLOR_MUTED (Color){133, 91, 63, 255}
#define COLOR_TEAL (Color){20, 184, 137, 255}
#define COLOR_TEAL_DARK (Color){0, 139, 101, 255}
#define COLOR_YELLOW (Color){250, 186, 57, 255}
#define COLOR_ORANGE (Color){239, 104, 43, 255}
#define COLOR_CORAL (Color){229, 91, 76, 255}
#define COLOR_PINK (Color){247, 183, 198, 255}
#define COLOR_FOLDER (Color){255, 202, 116, 255}
#define COLOR_FOLDER_DARK (Color){220, 157, 79, 255}
#define COLOR_WHITE (Color){255, 255, 255, 255}
#define COLOR_CHECKER_LIGHT (Color){239, 239, 239, 255}
#define COLOR_CHECKER_DARK (Color){213, 213, 213, 255}

#define FONT_SIZE_TINY 8
#define FONT_SIZE_SMALL 9
#define FONT_SIZE_NORMAL 11
#define FONT_SIZE_TITLE 12

#define CHAT_X 31
#define CHAT_Y 35
#define CHAT_WIDTH 164
#define CHAT_HEIGHT 180

#define MEDIA_X 220
#define MEDIA_Y 35
#define MEDIA_WIDTH 212
#define MEDIA_HEIGHT 145

#define INSTALL_X 460
#define INSTALL_Y 35
#define INSTALL_WIDTH 162
#define INSTALL_HEIGHT 78

#define FOLDER_ONE_X 670
#define FOLDER_ONE_Y 32
#define FOLDER_TWO_X 778
#define FOLDER_TWO_Y 32

#define ALERT_X 460
#define ALERT_Y 126
#define ALERT_WIDTH 164
#define ALERT_HEIGHT 77

#define ADDRESS_X 28
#define ADDRESS_Y 246
#define ADDRESS_WIDTH 214
#define ADDRESS_HEIGHT 87

#define DIALOG_X 271
#define DIALOG_Y 241
#define DIALOG_WIDTH 164
#define DIALOG_HEIGHT 77

#define LOGIN_X 460
#define LOGIN_Y 230
#define LOGIN_WIDTH 164
#define LOGIN_HEIGHT 94

#define SEARCH_X 225
#define SEARCH_Y 198
#define SEARCH_WIDTH 207
#define SEARCH_HEIGHT 24

#define RATING_X 655
#define RATING_Y 229
#define RATING_WIDTH 177
#define RATING_HEIGHT 31

#define NEW_ARRIVAL_X 713
#define NEW_ARRIVAL_Y 300
#define NEW_ARRIVAL_WIDTH 243
#define NEW_ARRIVAL_HEIGHT 28

#define ENVELOPE_X 878
#define ENVELOPE_Y 124
#define ENVELOPE_SIZE 73

#define STACK_X 657
#define STACK_Y 111
#define STACK_WIDTH 181
#define STACK_HEIGHT 92

#define HEART_CENTER_X 666
#define HEART_CENTER_Y 309

static const ui_panel_style cozy_panel_style = {
    .fill_color = {251, 239, 220, 255},
    .outline_color = {91, 61, 42, 255},
    .shadow_color = {133, 91, 63, 255},
    .shadow_offset = {WINDOW_SHADOW_OFFSET, WINDOW_SHADOW_OFFSET},
    .roundness = WINDOW_ROUNDNESS,
    .corner_segments = WINDOW_CORNER_SEGMENTS,
    .outline_thickness = OUTLINE_THICKNESS
};

static void draw_window_frame(Rectangle bounds, Color title_color, const char *title)
{
    ui_draw_panel(bounds, &cozy_panel_style);

    DrawRectangle(
        (int)bounds.x, (int)bounds.y,
        (int)bounds.width, TITLE_BAR_HEIGHT,
        title_color);

    DrawLine(
        (int)bounds.x, (int)(bounds.y + TITLE_BAR_HEIGHT),
        (int)(bounds.x + bounds.width), (int)(bounds.y + TITLE_BAR_HEIGHT),
        COLOR_OUTLINE);

    DrawText(title, (int)bounds.x + 6, (int)bounds.y + 3,
             FONT_SIZE_SMALL, COLOR_TEXT);

    DrawLine((int)(bounds.x + bounds.width - 24), (int)bounds.y + 7,
             (int)(bounds.x + bounds.width - 16), (int)bounds.y + 7, COLOR_OUTLINE);
    DrawLine((int)(bounds.x + bounds.width - 12), (int)bounds.y + 4,
             (int)(bounds.x + bounds.width - 6), (int)bounds.y + 10, COLOR_OUTLINE);
    DrawLine((int)(bounds.x + bounds.width - 6), (int)bounds.y + 4,
             (int)(bounds.x + bounds.width - 12), (int)bounds.y + 10, COLOR_OUTLINE);
}

static void draw_button(Rectangle bounds, const char *label)
{
    DrawRectangleRounded(bounds, 0.25f, 5, COLOR_PANEL_LIGHT);
    DrawRectangleLinesEx(bounds, OUTLINE_THICKNESS, COLOR_OUTLINE);

    int text_width = MeasureText(label, FONT_SIZE_SMALL);
    DrawText(label,
             (int)(bounds.x + (bounds.width - text_width) * 0.5f),
             (int)(bounds.y + 4),
             FONT_SIZE_SMALL,
             COLOR_TEXT);
}

static void draw_chat_window(void)
{
    draw_window_frame(
        (Rectangle){CHAT_X, CHAT_Y, CHAT_WIDTH, CHAT_HEIGHT},
        COLOR_TEAL,
        "Chat");

    DrawCircle(CHAT_X + 17, CHAT_Y + 29, 4, COLOR_TEXT);
    DrawCircle(CHAT_X + 17, CHAT_Y + 25, 2.5f, COLOR_TEXT);

    DrawRectangleRounded(
        (Rectangle){CHAT_X + 29, CHAT_Y + 21, 107, 16},
        0.4f, 6, COLOR_PANEL_LIGHT);
    DrawRectangleLinesEx(
        (Rectangle){CHAT_X + 29, CHAT_Y + 21, 107, 16},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawRectangleRounded(
        (Rectangle){CHAT_X + 29, CHAT_Y + 45, 108, 28},
        0.3f, 6, COLOR_PANEL_LIGHT);
    DrawRectangleLinesEx(
        (Rectangle){CHAT_X + 29, CHAT_Y + 45, 108, 28},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawRectangleRounded(
        (Rectangle){CHAT_X + 29, CHAT_Y + 82, 108, 16},
        0.4f, 6, COLOR_PANEL_LIGHT);
    DrawRectangleLinesEx(
        (Rectangle){CHAT_X + 29, CHAT_Y + 82, 108, 16},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawCircle(CHAT_X + 148, CHAT_Y + 91, 4, COLOR_TEXT);
    DrawCircle(CHAT_X + 148, CHAT_Y + 87, 2.5f, COLOR_TEXT);

    DrawRectangleRounded(
        (Rectangle){CHAT_X + 73, CHAT_Y + 106, 61, 15},
        0.4f, 6, COLOR_PANEL_LIGHT);
    DrawRectangleLinesEx(
        (Rectangle){CHAT_X + 73, CHAT_Y + 106, 61, 15},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawRectangleRounded(
        (Rectangle){CHAT_X + 29, CHAT_Y + 133, 108, 16},
        0.4f, 6, COLOR_PANEL_LIGHT);
    DrawRectangleLinesEx(
        (Rectangle){CHAT_X + 29, CHAT_Y + 133, 108, 16},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawRectangleRounded(
        (Rectangle){CHAT_X + 111, CHAT_Y + 162, 48, 13},
        0.4f, 6, COLOR_TEAL);
    DrawText("Send", CHAT_X + 122, CHAT_Y + 165, FONT_SIZE_TINY, COLOR_TEXT);
}

static void draw_checkerboard(Rectangle bounds)
{
    const int checker_size = 16;

    for (int row = 0; row < (int)(bounds.height / checker_size) + 1; row++)
    {
        for (int column = 0; column < (int)(bounds.width / checker_size) + 1; column++)
        {
            Color checker_color =
                ((row + column) % 2 == 0) ? COLOR_CHECKER_LIGHT : COLOR_CHECKER_DARK;

            DrawRectangle(
                (int)bounds.x + column * checker_size,
                (int)bounds.y + row * checker_size,
                checker_size, checker_size, checker_color);
        }
    }
}

static void draw_media_player(float animation_time)
{
    draw_window_frame(
        (Rectangle){MEDIA_X, MEDIA_Y, MEDIA_WIDTH, MEDIA_HEIGHT},
        COLOR_PANEL,
        "Media Player");

    Rectangle video_area = {
        MEDIA_X + 2, MEDIA_Y + TITLE_BAR_HEIGHT + 2,
        MEDIA_WIDTH - 4, 92
    };

    BeginScissorMode(
        (int)video_area.x, (int)video_area.y,
        (int)video_area.width, (int)video_area.height);

    draw_checkerboard(video_area);

    EndScissorMode();

    Vector2 triangle_center = {
        MEDIA_X + MEDIA_WIDTH * 0.5f,
        MEDIA_Y + 62
    };

    DrawTriangle(
        (Vector2){triangle_center.x - 9, triangle_center.y - 15},
        (Vector2){triangle_center.x - 9, triangle_center.y + 15},
        (Vector2){triangle_center.x + 14, triangle_center.y},
        COLOR_MUTED);

    Rectangle progress_background = {
        MEDIA_X + 4, MEDIA_Y + 111, MEDIA_WIDTH - 10, 9
    };

    DrawRectangleRounded(progress_background, 0.2f, 4, COLOR_PANEL_LIGHT);
    DrawRectangleLinesEx(progress_background, OUTLINE_THICKNESS, COLOR_OUTLINE);

    float progress = 0.18f + 0.20f * (sinf(animation_time * 0.8f) * 0.5f + 0.5f);
    DrawRectangle(
        (int)progress_background.x + 2,
        (int)progress_background.y + 2,
        (int)((progress_background.width - 4) * progress),
        5,
        COLOR_MUTED);

    DrawText("▶", MEDIA_X + 4, MEDIA_Y + 126, FONT_SIZE_NORMAL, COLOR_TEXT);
    DrawText("▮", MEDIA_X + 18, MEDIA_Y + 126, FONT_SIZE_SMALL, COLOR_TEXT);
    DrawText("▮", MEDIA_X + 28, MEDIA_Y + 126, FONT_SIZE_SMALL, COLOR_TEXT);
    DrawText("◀", MEDIA_X + 153, MEDIA_Y + 126, FONT_SIZE_SMALL, COLOR_TEXT);
    DrawText("◒", MEDIA_X + 174, MEDIA_Y + 126, FONT_SIZE_NORMAL, COLOR_TEXT);
    DrawText("↗", MEDIA_X + 190, MEDIA_Y + 126, FONT_SIZE_NORMAL, COLOR_TEXT);
}

static void draw_installation_window(float animation_time)
{
    draw_window_frame(
        (Rectangle){INSTALL_X, INSTALL_Y, INSTALL_WIDTH, INSTALL_HEIGHT},
        COLOR_YELLOW,
        "Installation 60%");

    Rectangle progress_bar = {
        INSTALL_X + 16, INSTALL_Y + 29, 128, 14
    };

    DrawRectangleRounded(progress_bar, 0.2f, 5, COLOR_PANEL_LIGHT);
    DrawRectangleLinesEx(progress_bar, OUTLINE_THICKNESS, COLOR_OUTLINE);

    float progress = 0.55f + 0.10f * (sinf(animation_time * 0.7f) * 0.5f + 0.5f);
    ui_draw_progress_fill(progress_bar, PROGRESS_FILL_INSET, progress,
                          PROGRESS_SEGMENT_STRIDE, PROGRESS_SEGMENT_WIDTH, COLOR_YELLOW);

    draw_button(
        (Rectangle){INSTALL_X + 51, INSTALL_Y + 55, 56, 15},
        "Cancel");
}

static void draw_folder_icon(int x, int y, float scale)
{
    float width = 70 * scale;
    float height = 48 * scale;

    DrawRectangleRounded(
        (Rectangle){x, y + 8 * scale, width, height - 8 * scale},
        0.08f, 5, COLOR_FOLDER);

    DrawRectangleRounded(
        (Rectangle){x, y, 29 * scale, 17 * scale},
        0.15f, 5, COLOR_FOLDER);

    DrawRectangleLinesEx(
        (Rectangle){x, y + 8 * scale, width, height - 8 * scale},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawLine(
        x, y + 17 * scale,
        x + width, y + 17 * scale,
        COLOR_FOLDER_DARK);
}

static void draw_alert_stack(void)
{
    for (int layer = 3; layer >= 0; layer--)
    {
        float offset = layer * 5.0f;

        DrawRectangleRounded(
            (Rectangle){STACK_X + offset, STACK_Y - offset,
                        STACK_WIDTH - 15, STACK_HEIGHT},
            SMALL_BORDER_RADIUS, 8, COLOR_PANEL);

        DrawRectangleLinesEx(
            (Rectangle){STACK_X + offset, STACK_Y - offset,
                        STACK_WIDTH - 15, STACK_HEIGHT},
            OUTLINE_THICKNESS, COLOR_CORAL);
    }

    DrawRectangleRounded(
        (Rectangle){STACK_X, STACK_Y, STACK_WIDTH - 20, STACK_HEIGHT - 4},
        SMALL_BORDER_RADIUS, 8, COLOR_PANEL);

    DrawRectangleLinesEx(
        (Rectangle){STACK_X, STACK_Y, STACK_WIDTH - 20, STACK_HEIGHT - 4},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawRectangle(
        STACK_X, STACK_Y, STACK_WIDTH - 20, TITLE_BAR_HEIGHT, COLOR_CORAL);

    DrawLine(
        STACK_X + STACK_WIDTH - 43, STACK_Y + 7,
        STACK_X + STACK_WIDTH - 36, STACK_Y + 7,
        COLOR_OUTLINE);

    DrawCircle(STACK_X + 81, STACK_Y + 35, 14, COLOR_ORANGE);
    DrawCircleLines(STACK_X + 81, STACK_Y + 35, 14, COLOR_OUTLINE);
    DrawText("!", STACK_X + 78, STACK_Y + 27, 18, COLOR_TEXT);

    draw_button(
        (Rectangle){STACK_X + 52, STACK_Y + 59, 57, 16},
        "OK");
}

static void draw_envelope_icon(void)
{
    Rectangle envelope = {
        ENVELOPE_X, ENVELOPE_Y, ENVELOPE_SIZE, ENVELOPE_SIZE
    };

    DrawRectangleRounded(envelope, 0.08f, 5, COLOR_PANEL_LIGHT);
    DrawRectangleLinesEx(envelope, OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawTriangle(
        (Vector2){envelope.x, envelope.y + 4},
        (Vector2){envelope.x + envelope.width * 0.5f, envelope.y + 42},
        (Vector2){envelope.x + envelope.width, envelope.y + 4},
        COLOR_FOLDER);

    DrawTriangle(
        (Vector2){envelope.x, envelope.y + envelope.height},
        (Vector2){envelope.x + 27, envelope.y + 42},
        (Vector2){envelope.x, envelope.y + 20},
        COLOR_FOLDER);

    DrawTriangle(
        (Vector2){envelope.x + envelope.width, envelope.y + envelope.height},
        (Vector2){envelope.x + 46, envelope.y + 42},
        (Vector2){envelope.x + envelope.width, envelope.y + 20},
        COLOR_FOLDER);

    DrawLine(
        envelope.x, envelope.y + envelope.height,
        envelope.x + 27, envelope.y + 42,
        COLOR_OUTLINE);

    DrawLine(
        envelope.x + envelope.width, envelope.y + envelope.height,
        envelope.x + 46, envelope.y + 42,
        COLOR_OUTLINE);
}

static void draw_address_window(float scroll_position)
{
    draw_window_frame(
        (Rectangle){ADDRESS_X, ADDRESS_Y, ADDRESS_WIDTH, ADDRESS_HEIGHT},
        COLOR_CORAL,
        "Address:");

    DrawRectangle(
        ADDRESS_X + 52, ADDRESS_Y + 18, 151, 14, COLOR_PANEL_LIGHT);

    DrawRectangleLinesEx(
        (Rectangle){ADDRESS_X + 52, ADDRESS_Y + 18, 151, 14},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawText("http://", ADDRESS_X + 56, ADDRESS_Y + 21, FONT_SIZE_TINY, COLOR_MUTED);

    DrawRectangle(
        ADDRESS_X + 5, ADDRESS_Y + 37, ADDRESS_WIDTH - 10, 45, COLOR_PANEL_LIGHT);

    DrawRectangleLinesEx(
        (Rectangle){ADDRESS_X + 5, ADDRESS_Y + 37, ADDRESS_WIDTH - 10, 45},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    for (int row = 0; row < 4; row++)
    {
        float y = ADDRESS_Y + 42 + row * 10 + scroll_position;
        if (y > ADDRESS_Y + 37 && y < ADDRESS_Y + 80)
        {
            DrawLine(
                ADDRESS_X + 10, (int)y,
                ADDRESS_X + 155, (int)y,
                COLOR_MUTED);
        }
    }

    DrawRectangle(
        ADDRESS_X + ADDRESS_WIDTH - 12,
        ADDRESS_Y + 37,
        7, 45,
        COLOR_PANEL);

    DrawRectangleRounded(
        (Rectangle){ADDRESS_X + ADDRESS_WIDTH - 13,
                    ADDRESS_Y + 53 + scroll_position,
                    9, 18},
        0.4f, 5, COLOR_CORAL);
}

static void draw_confirmation_dialog(void)
{
    draw_window_frame(
        (Rectangle){DIALOG_X, DIALOG_Y, DIALOG_WIDTH, DIALOG_HEIGHT},
        COLOR_ORANGE,
        "");

    DrawCircle(DIALOG_X + 81, DIALOG_Y + 35, 13, COLOR_CORAL);
    DrawCircleLines(DIALOG_X + 81, DIALOG_Y + 35, 13, COLOR_OUTLINE);

    DrawLine(DIALOG_X + 75, DIALOG_Y + 29,
             DIALOG_X + 87, DIALOG_Y + 41, COLOR_WHITE);
    DrawLine(DIALOG_X + 87, DIALOG_Y + 29,
             DIALOG_X + 75, DIALOG_Y + 41, COLOR_WHITE);

    draw_button(
        (Rectangle){DIALOG_X + 18, DIALOG_Y + 54, 55, 18},
        "OK");

    draw_button(
        (Rectangle){DIALOG_X + 92, DIALOG_Y + 54, 58, 18},
        "Help");
}

static void draw_login_window(void)
{
    draw_window_frame(
        (Rectangle){LOGIN_X, LOGIN_Y, LOGIN_WIDTH, LOGIN_HEIGHT},
        COLOR_YELLOW,
        "");

    DrawText("Login", LOGIN_X + 29, LOGIN_Y + 22, FONT_SIZE_SMALL, COLOR_TEXT);

    DrawRectangle(
        LOGIN_X + 29, LOGIN_Y + 36, 94, 13, COLOR_PANEL_LIGHT);

    DrawRectangleLinesEx(
        (Rectangle){LOGIN_X + 29, LOGIN_Y + 36, 94, 13},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawRectangle(
        LOGIN_X + 29, LOGIN_Y + 57, 94, 13, COLOR_PANEL_LIGHT);

    DrawRectangleLinesEx(
        (Rectangle){LOGIN_X + 29, LOGIN_Y + 57, 94, 13},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawText("••••••", LOGIN_X + 34, LOGIN_Y + 59, FONT_SIZE_SMALL, COLOR_TEXT);

    draw_button(
        (Rectangle){LOGIN_X + 48, LOGIN_Y + 76, 56, 15},
        "Ok");
}

static void draw_search_box(void)
{
    DrawRectangleRounded(
        (Rectangle){SEARCH_X, SEARCH_Y, SEARCH_WIDTH, SEARCH_HEIGHT},
        0.2f, 5, COLOR_PANEL_LIGHT);

    DrawRectangleLinesEx(
        (Rectangle){SEARCH_X, SEARCH_Y, SEARCH_WIDTH, SEARCH_HEIGHT},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawRectangle(
        SEARCH_X + 2, SEARCH_Y + 2, 21, 20, COLOR_YELLOW);

    DrawCircle(SEARCH_X + 10, SEARCH_Y + 10, 5, COLOR_TEXT);
    DrawLine(SEARCH_X + 14, SEARCH_Y + 14,
             SEARCH_X + 18, SEARCH_Y + 18, COLOR_TEXT);

    DrawLine(
        SEARCH_X + 29, SEARCH_Y + 5,
        SEARCH_X + 29, SEARCH_Y + 19,
        COLOR_MUTED);
}

static void draw_star(Vector2 center, float radius, Color fill_color)
{
    Vector2 points[10];

    for (int point_index = 0; point_index < 10; point_index++)
    {
        float angle = -PI / 2.0f + point_index * PI / 5.0f;
        float point_radius = (point_index % 2 == 0) ? radius : radius * 0.42f;

        points[point_index] = (Vector2){
            center.x + cosf(angle) * point_radius,
            center.y + sinf(angle) * point_radius
        };
    }

    DrawPoly(center, 5, radius, -90.0f, fill_color);
    DrawPolyLinesEx(center, 5, radius, -90.0f, OUTLINE_THICKNESS, COLOR_OUTLINE);

    /* Add a small inner cutout to give the star a softer retro appearance. */
    for (int point_index = 0; point_index < 10; point_index++)
    {
        points[point_index] = points[point_index];
    }
}

static void draw_rating_bar(void)
{
    DrawRectangleRounded(
        (Rectangle){RATING_X, RATING_Y, RATING_WIDTH, RATING_HEIGHT},
        0.45f, 8, COLOR_PANEL_LIGHT);

    DrawRectangleLinesEx(
        (Rectangle){RATING_X, RATING_Y, RATING_WIDTH, RATING_HEIGHT},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    const int star_spacing = 31;

    for (int star_index = 0; star_index < 5; star_index++)
    {
        Color star_color = (star_index < 4) ? COLOR_YELLOW : COLOR_PANEL_LIGHT;

        draw_star(
            (Vector2){RATING_X + 24 + star_index * star_spacing,
                      RATING_Y + 15},
            9.0f,
            star_color);
    }
}

static void draw_heart_icon(float pulse)
{
    float size = 1.0f + pulse * 0.08f;
    float center_x = HEART_CENTER_X;
    float center_y = HEART_CENTER_Y;

    DrawCircle(center_x - 7 * size, center_y - 3 * size,
               8 * size, COLOR_ORANGE);
    DrawCircle(center_x + 7 * size, center_y - 3 * size,
               8 * size, COLOR_ORANGE);

    DrawTriangle(
        (Vector2){center_x - 15 * size, center_y - 1 * size},
        (Vector2){center_x + 15 * size, center_y - 1 * size},
        (Vector2){center_x, center_y + 16 * size},
        COLOR_ORANGE);

    DrawCircleLines(
        center_x - 7 * size, center_y - 3 * size,
        8 * size, COLOR_OUTLINE);

    DrawCircleLines(
        center_x + 7 * size, center_y - 3 * size,
        8 * size, COLOR_OUTLINE);
}

static void draw_new_arrival_label(void)
{
    DrawRectangleRounded(
        (Rectangle){NEW_ARRIVAL_X, NEW_ARRIVAL_Y,
                    NEW_ARRIVAL_WIDTH, NEW_ARRIVAL_HEIGHT},
        0.15f, 5, COLOR_PANEL_LIGHT);

    DrawRectangleLinesEx(
        (Rectangle){NEW_ARRIVAL_X, NEW_ARRIVAL_Y,
                    NEW_ARRIVAL_WIDTH, NEW_ARRIVAL_HEIGHT},
        OUTLINE_THICKNESS, COLOR_OUTLINE);

    DrawText(
        "NEW ARRIVAL... |",
        NEW_ARRIVAL_X + 12,
        NEW_ARRIVAL_Y + 8,
        FONT_SIZE_NORMAL,
        COLOR_TEXT);
}

static void draw_background(void)
{
    ClearBackground(COLOR_BACKGROUND);

    /* Very subtle horizontal bands recreate the soft paper-like background. */
    for (int band_index = 0; band_index < WINDOW_HEIGHT; band_index += 4)
    {
        if (band_index % 12 == 0)
        {
            DrawLine(
                0, band_index,
                WINDOW_WIDTH, band_index,
                (Color){216, 205, 241, 90});
        }
    }
}

int main(void)
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_TITLE);
    SetWindowMinSize((int)ceilf(WINDOW_WIDTH * MIN_WINDOW_SCALE),
                     (int)ceilf(WINDOW_HEIGHT * MIN_WINDOW_SCALE));
    SetTargetFPS(TARGET_FPS);

    float animation_time = 0.0f;

    while (!WindowShouldClose())
    {
        float frame_time = GetFrameTime();
        animation_time += frame_time;

        float heart_pulse = sinf(animation_time * 3.0f) * 0.5f + 0.5f;
        float address_scroll = sinf(animation_time * 1.2f) * 2.0f;

        ui_viewport viewport = ui_make_viewport(WINDOW_WIDTH, WINDOW_HEIGHT,
                                                GetScreenWidth(), GetScreenHeight(), true);
        Rectangle screen_bounds = viewport.screen_bounds;

        BeginDrawing();

        ClearBackground(COLOR_BACKGROUND);

        BeginScissorMode((int)screen_bounds.x, (int)screen_bounds.y,
                         (int)screen_bounds.width, (int)screen_bounds.height);

        BeginMode2D(viewport.camera);

        draw_background();

        draw_chat_window();
        draw_media_player(animation_time);
        draw_installation_window(animation_time);

        draw_folder_icon(FOLDER_ONE_X, FOLDER_ONE_Y, 1.0f);
        draw_folder_icon(FOLDER_TWO_X, FOLDER_TWO_Y, 1.15f);

        draw_alert_stack();
        draw_envelope_icon();

        draw_address_window(address_scroll);
        draw_confirmation_dialog();
        draw_login_window();

        draw_search_box();
        draw_rating_bar();
        draw_heart_icon(heart_pulse);
        draw_new_arrival_label();

        EndMode2D();
        EndScissorMode();

        EndDrawing();
    }

    CloseWindow();
    return EXIT_SUCCESS;
}
