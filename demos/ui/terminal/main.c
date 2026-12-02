#include "demo_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#define screen_width 1024
#define screen_height 559
#define max_terminal_lines 26
#define max_binary_lines 12
#define graph_node_count 9
#define graph_edge_count 18
#define TARGET_FPS 60
#define PANEL_ROUNDNESS 0.012f
#define PANEL_CORNER_SEGMENTS 3
#define PANEL_OUTLINE_THICKNESS 1.0f
#define METER_FILL_INSET 2
#define METER_FULL_PERCENT 100.0f
#define SOLID_FILL_STRIDE 0
#define SOLID_FILL_SEGMENT_WIDTH 0

static const Color background_color = { 4, 10, 7, 255 };
static const Color panel_inner_color = { 4, 13, 8, 255 };
static const Color green_color = { 74, 255, 117, 255 };
static const Color bright_green_color = { 107, 255, 137, 255 };
static const Color dim_green_color = { 29, 109, 48, 255 };
static const Color very_dim_green_color = { 12, 55, 26, 255 };
static const Color text_green_color = { 85, 220, 111, 255 };

static const ui_panel_style terminal_panel_style = {
    .fill_color = {5, 18, 11, 245},
    .outline_color = {29, 109, 48, 255},
    .roundness = PANEL_ROUNDNESS,
    .corner_segments = PANEL_CORNER_SEGMENTS,
    .outline_thickness = PANEL_OUTLINE_THICKNESS
};

static void draw_panel(Rectangle panel_rectangle, const char *title)
{
    ui_draw_panel(panel_rectangle, &terminal_panel_style);

    Rectangle inner_rectangle = {
        panel_rectangle.x + 5,
        panel_rectangle.y + 5,
        panel_rectangle.width - 10,
        panel_rectangle.height - 10
    };
    DrawRectangleLinesEx(inner_rectangle, 1.0f, very_dim_green_color);

    DrawLine(
        panel_rectangle.x + 7,
        panel_rectangle.y + 22,
        panel_rectangle.x + panel_rectangle.width - 7,
        panel_rectangle.y + 22,
        dim_green_color
    );

    DrawText(title, (int)panel_rectangle.x + 9, (int)panel_rectangle.y + 6, 10, bright_green_color);

    int controls_x = (int)(panel_rectangle.x + panel_rectangle.width - 27);
    DrawLine(controls_x, (int)panel_rectangle.y + 9, controls_x + 5, (int)panel_rectangle.y + 9, dim_green_color);
    DrawRectangleLines(controls_x + 9, (int)panel_rectangle.y + 7, 6, 6, dim_green_color);
    DrawLine(controls_x + 20, (int)panel_rectangle.y + 7, controls_x + 25, (int)panel_rectangle.y + 12, dim_green_color);
    DrawLine(controls_x + 25, (int)panel_rectangle.y + 7, controls_x + 20, (int)panel_rectangle.y + 12, dim_green_color);

}

static void draw_terminal_text(Rectangle area, int line_count, float scroll_phase)
{
    const char *lines[] = {
        "[ OK ] Mounted: /sys/firmware",
        "[ OK ] NUMA NODE P10 2145",
        "> 2NT PROCESS CONVENCED",
        "> ant_nth@hackbox:/tmp/root$ ps -aux | grep 'root'",
        "000000000008  st:15005 root 218:1  3  proce stte resventar",
        "000000000012  st:16008 root 218:1  7  proce stte resventar",
        "000000000017  st:16008 root 210:1  3  proce stte resventar",
        "000000000021  st:18008 root 218:1  8  proce stte resventar",
        "000000000025  st:19008 root 218:1  9  proce stte resventar",
        "000000000027  st:19008 root 218:1  19 proce stte resventar",
        "000000000032  st:19008 root 218:1  29 proce stte resventar",
        "000000000037  st:19008 root 218:1  50 proce stte resventar",
        "000000000042  st:19008 root 218:1  59 proce stte resventar",
        "000000000048  st:19008 root 218:1  99 proce stte resventar",
        "000000000052  st:19008 root 218:1  42 proce stte resventar",
        "000000000057  st:19008 root 218:1  37 proce stte resventar",
        "000000000062  st:19008 root 218:1  53 proce stte resventar",
        "000000000067  st:19008 root 218:1  18 proce stte resventar",
        "000000000073  st:19008 root 218:1  39 proce stte resventar",
        "000000000078  st:19008 root 218:1  73 proce stte resventar",
        "000000000084  st:19008 root 218:1  11 proce stte resventar",
        "000000000089  st:19008 root 218:1  25 proce stte resventar",
        "000000000094  st:19008 root 218:1  61 proce stte resventar",
        "000000000099  st:19008 root 218:1  32 proce stte resventar",
        "000000000105  st:19008 root 218:1  46 proce stte resventar",
        "000000000111  st:19008 root 218:1  54 proce stte resventar",
        "000000000116  st:19008 root 218:1  17 proce stte resventar",
        "000000000121  st:19008 root 218:1  28 proce stte resventar"
    };

    float line_height = 7.0f;
    int first_line = (int)fmodf(scroll_phase, 4.0f);
    for (int i = 0; i < line_count; ++i)
    {
        int source_index = (first_line + i) % (int)(sizeof(lines) / sizeof(lines[0]));
        DrawText(lines[source_index], (int)area.x, (int)(area.y + i * line_height), 7, text_green_color);
    }
}

static void draw_kernel_panel(Rectangle panel_rectangle, float time_value, int dense)
{
    draw_panel(panel_rectangle, "[SYSTEM_KERNEL_MONITOR] v2.1");
    Rectangle text_area = { panel_rectangle.x + 8, panel_rectangle.y + 29, panel_rectangle.width - 16, panel_rectangle.height - 36 };
    draw_terminal_text(text_area, dense, time_value * 0.25f);

    DrawRectangle(panel_rectangle.x + panel_rectangle.width - 31, panel_rectangle.y + 32, 21, 16, green_color);
    DrawRectangle(panel_rectangle.x + panel_rectangle.width - 31, panel_rectangle.y + 52, 21, 22, green_color);
    DrawRectangle(panel_rectangle.x + panel_rectangle.width - 29, panel_rectangle.y + 54, 17, 18, panel_inner_color);
    DrawCircle((int)panel_rectangle.x + panel_rectangle.width - 20, (int)panel_rectangle.y + 62, 3, green_color);
}

static void draw_metric_panel(Rectangle panel_rectangle, const char *title, float cpu_value, float memory_value, float network_value)
{
    draw_panel(panel_rectangle, title);

    const char *labels[] = { "CPU:", "MEM:", "NET:" };
    float values[] = { cpu_value, memory_value, network_value };
    int y_positions[] = { 33, 48, 63 };

    for (int i = 0; i < 3; ++i)
    {
        DrawText(labels[i], (int)panel_rectangle.x + 8, (int)panel_rectangle.y + y_positions[i], 9, text_green_color);
        Rectangle meter = { panel_rectangle.x + 36, panel_rectangle.y + y_positions[i] - 1, panel_rectangle.width - 67, 10 };
        DrawRectangleLinesEx(meter, 1.0f, dim_green_color);
        ui_draw_progress_fill(meter, METER_FILL_INSET, values[i] / METER_FULL_PERCENT,
                              SOLID_FILL_STRIDE, SOLID_FILL_SEGMENT_WIDTH, bright_green_color);
        char value_text[32];
        snprintf(value_text, sizeof(value_text), "%d%%", (int)values[i]);
        DrawText(value_text, (int)(meter.x + meter.width + 6), (int)meter.y - 1, 9, text_green_color);
    }
}

static void draw_scraper_panel(Rectangle panel_rectangle)
{
    draw_panel(panel_rectangle, "[RECON_SCRAPER]");
    const char *lines[] = {
        "GETTING IP ADDR... [192.168.1.1]",
        "SCANNING PORTS... [22, 88, 443 OPEN]",
        "SCANNING PORTS...",
        "FOUND FILES...",
        "SCANNING PORTS... [salt-overlord.294.3]",
        "SCAN IP ZONE... [192.168.34]",
        "FOUND FILES...",
        "  conf_backup_63-12.tar.gz",
        "  conf_backup_63-12.tar.gz",
        "  conf_backup_63-12.tar.gz",
        "  hq_pnl_off_63-12.tar.gz",
        "  hq_pnl_off_63-12.tar.gz",
        "  rtc-to-set/er",
        "  te_com_f9/lot",
        "  pent.gffe_9_tar"
    };
    for (int i = 0; i < 15; ++i)
    {
        DrawText(lines[i], (int)panel_rectangle.x + 8, (int)panel_rectangle.y + 31 + i * 8, 7, text_green_color);
    }
    DrawRectangle(panel_rectangle.x + panel_rectangle.width - 8, panel_rectangle.y + 88, 4, 98, green_color);
}

static void draw_packet_graph(Rectangle panel_rectangle, float time_value)
{
    draw_panel(panel_rectangle, "[PACKET_FLOW]");
    Rectangle graph = { panel_rectangle.x + 10, panel_rectangle.y + 34, panel_rectangle.width - 20, panel_rectangle.height - 45 };
    DrawRectangleLinesEx(graph, 1.0f, very_dim_green_color);

    Vector2 points[64];
    for (int i = 0; i < 64; ++i)
    {
        float wave_a = sinf(i * 0.43f + time_value * 1.2f) * 0.20f;
        float wave_b = sinf(i * 1.11f + time_value * 0.6f) * 0.10f;
        float pulse = ((i % 11) == 0) ? 0.15f : 0.0f;
        float normalized = 0.55f + wave_a + wave_b + pulse;
        points[i] = (Vector2){
            graph.x + i * graph.width / 63.0f,
            graph.y + graph.height * (1.0f - normalized)
        };
    }
    for (int i = 1; i < 64; ++i) DrawLineV(points[i - 1], points[i], green_color);
}

static void draw_raw_data_panel(Rectangle panel_rectangle, float time_value)
{
    draw_panel(panel_rectangle, "[RAW_DATA_STREAM]");
    const char *binary = "01010011 01000110 11110001 01011001 01011000 01010010 01010101 01001110";
    for (int row = 0; row < max_binary_lines; ++row)
    {
        char line[96];
        snprintf(line, sizeof(line), "%s %s", binary + ((row + (int)(time_value * 2.0f)) % 2) * 1, binary);
        DrawText(line, (int)panel_rectangle.x + 8, (int)panel_rectangle.y + 31 + row * 9, 7, text_green_color);
    }
}

static void draw_secure_shell_panel(Rectangle panel_rectangle)
{
    draw_panel(panel_rectangle, "[SECURE_SHELL] v4.21");
    DrawText("> connect server_gamma_7_secure", (int)panel_rectangle.x + 9, (int)panel_rectangle.y + 32, 8, text_green_color);
    DrawText("_", (int)panel_rectangle.x + 9, (int)panel_rectangle.y + 44, 8, bright_green_color);
}

static void draw_command_panel(Rectangle panel_rectangle, float time_value)
{
    draw_panel(panel_rectangle, "[CYBER_NET_ACCESS]");
    DrawText("adxn@hackbox:~$ ./ssh-brute.py -t 10.0.0.5 -u root", (int)panel_rectangle.x + 8, (int)panel_rectangle.y + 31, 7, text_green_color);
    DrawText("-w worldlist.txt", (int)panel_rectangle.x + 8, (int)panel_rectangle.y + 41, 7, text_green_color);
    DrawText("", (int)panel_rectangle.x + 8, (int)panel_rectangle.y + 51, 7, text_green_color);
    DrawText("[+] target online", (int)panel_rectangle.x + 8, (int)panel_rectangle.y + 61, 7, text_green_color);
    DrawText("[*] handshake...", (int)panel_rectangle.x + 8, (int)panel_rectangle.y + 71, 7, text_green_color);
    if (((int)(time_value * 2.0f)) % 2 == 0) DrawText("_", (int)panel_rectangle.x + 8, (int)panel_rectangle.y + 81, 7, bright_green_color);
}

static void draw_network_overview(Rectangle panel_rectangle, float time_value)
{
    draw_panel(panel_rectangle, "[NETWORK_OVERVIEW]");

    Vector2 nodes[graph_node_count] = {
        { panel_rectangle.x + 62,  panel_rectangle.y + 54 },
        { panel_rectangle.x + 138, panel_rectangle.y + 80 },
        { panel_rectangle.x + 208, panel_rectangle.y + 48 },
        { panel_rectangle.x + 257, panel_rectangle.y + 79 },
        { panel_rectangle.x + 164, panel_rectangle.y + 135 },
        { panel_rectangle.x + 92,  panel_rectangle.y + 119 },
        { panel_rectangle.x + 260, panel_rectangle.y + 128 },
        { panel_rectangle.x + 188, panel_rectangle.y + 90 },
        { panel_rectangle.x + 125, panel_rectangle.y + 109 }
    };

    int edges[graph_edge_count][2] = {
        {0,1},{0,2},{0,4},{1,2},{1,4},{1,5},{1,7},{2,3},{2,4},{2,7},
        {2,6},{3,6},{3,7},{4,5},{4,6},{4,7},{5,8},{7,8}
    };

    for (int i = 0; i < graph_edge_count; ++i)
    {
        DrawLineEx(nodes[edges[i][0]], nodes[edges[i][1]], 1.0f, dim_green_color);
    }

    for (int i = 0; i < graph_node_count; ++i)
    {
        float pulse = 1.0f + sinf(time_value * 2.0f + i) * 0.8f;
        DrawCircleV(nodes[i], 4.0f + pulse, panel_inner_color);
        DrawCircleLines((int)nodes[i].x, (int)nodes[i].y, 5.0f + pulse, green_color);
    }

    DrawRectangleLines((int)nodes[0].x - 16, (int)nodes[0].y - 12, 32, 21, green_color);
    DrawLine((int)nodes[0].x - 9, (int)nodes[0].y + 11, (int)nodes[0].x + 9, (int)nodes[0].y + 11, green_color);
    DrawLine((int)nodes[0].x, (int)nodes[0].y + 9, (int)nodes[0].x, (int)nodes[0].y + 15, green_color);

    DrawRectangle((int)nodes[5].x - 9, (int)nodes[5].y - 7, 18, 13, panel_inner_color);
    DrawRectangleLines((int)nodes[5].x - 9, (int)nodes[5].y - 7, 18, 13, green_color);
    DrawLine((int)nodes[5].x - 5, (int)nodes[5].y + 7, (int)nodes[5].x + 5, (int)nodes[5].y + 7, green_color);

    DrawText("DECRYPTION INITIATED:", (int)panel_rectangle.x + 10, (int)panel_rectangle.y + panel_rectangle.height - 44, 10, bright_green_color);
    Rectangle progress_bar = { panel_rectangle.x + 10, panel_rectangle.y + panel_rectangle.height - 27, panel_rectangle.width - 55, 20 };
    DrawRectangleLinesEx(progress_bar, 1.0f, dim_green_color);

    float progress = 0.67f + sinf(time_value * 0.55f) * 0.018f;
    int segments = 20;
    for (int i = 0; i < segments; ++i)
    {
        float segment_width = (progress_bar.width - 8) / segments;
        if ((float)i / segments < progress)
        {
            DrawRectangle(
                progress_bar.x + 4 + i * segment_width,
                progress_bar.y + 4,
                segment_width - 2,
                progress_bar.height - 8,
                bright_green_color
            );
        }
    }
    DrawText("67%", (int)(progress_bar.x + progress_bar.width + 5), (int)progress_bar.y + 3, 10, text_green_color);
}

static void draw_file_system_panel(Rectangle panel_rectangle)
{
    draw_panel(panel_rectangle, "[SECURE_SHELL]");
    for (int row = 0; row < 2; ++row)
    {
        for (int column = 0; column < 2; ++column)
        {
            float x = panel_rectangle.x + 9 + column * 31;
            float y = panel_rectangle.y + 39 + row * 28;
            DrawRectangleLines((int)x, (int)y, 20, 15, dim_green_color);
            DrawLine((int)x + 3, (int)y - 3, (int)x + 10, (int)y - 3, dim_green_color);
            DrawLine((int)x + 10, (int)y - 3, (int)x + 13, (int)y, dim_green_color);
        }
    }

    float server_x = panel_rectangle.x + 91;
    float server_y = panel_rectangle.y + 33;
    DrawRectangleLines((int)server_x, (int)server_y, 26, 62, dim_green_color);
    for (int i = 0; i < 4; ++i)
    {
        DrawLine((int)server_x + 4, (int)server_y + 12 + i * 12, (int)server_x + 22, (int)server_y + 12 + i * 12, green_color);
        DrawCircle((int)server_x + 7, (int)server_y + 7 + i * 12, 1.5f, green_color);
    }
    DrawLine((int)panel_rectangle.x + 62, (int)panel_rectangle.y + 48, (int)server_x, (int)panel_rectangle.y + 48, dim_green_color);
    DrawLine((int)panel_rectangle.x + 62, (int)panel_rectangle.y + 76, (int)server_x, (int)panel_rectangle.y + 76, dim_green_color);
}

static void draw_session_status(Rectangle panel_rectangle, float time_value)
{
    DrawRectangleLinesEx(panel_rectangle, 1.0f, dim_green_color);
    DrawText("SESSION TIME: 63:14:55", (int)panel_rectangle.x + 7, (int)panel_rectangle.y + 7, 8, text_green_color);
    DrawText("STATUS: ACTIVE [ENCRYPTED]", (int)panel_rectangle.x + 7, (int)panel_rectangle.y + 19, 8, bright_green_color);
    if (((int)(time_value * 4.0f)) % 2 == 0)
    {
        DrawRectangle((int)panel_rectangle.x + panel_rectangle.width - 7, (int)panel_rectangle.y + 7, 3, 3, bright_green_color);
    }
}

static void draw_background(float time_value)
{

    for (int i = 0; i < 20; ++i)
    {
        float offset = fmodf(time_value * (3.0f + i * 0.17f), 140.0f);
        DrawLine(
            0,
            (int)(i * 31 + offset),
            screen_width,
            (int)(i * 31 + offset - 80),
            (Color){ 5, 20, 11, 110 }
        );
    }

    DrawRectangleLinesEx((Rectangle){ 69, 8, 886, 535 }, 1.0f, (Color){ 13, 54, 27, 150 });
    DrawRectangleLinesEx((Rectangle){ 75, 14, 874, 523 }, 1.0f, (Color){ 8, 34, 17, 150 });
}

int main(void)
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(screen_width, screen_height, "Cyber Terminal Interface");
    SetTargetFPS(TARGET_FPS);

    float time_value = 0.0f;

    while (!WindowShouldClose())
    {
        float delta_time = GetFrameTime();
        time_value += delta_time;

        ui_viewport viewport = ui_make_viewport(screen_width, screen_height,
                                                GetScreenWidth(), GetScreenHeight(), false);

        BeginDrawing();
        ClearBackground(background_color);

        BeginMode2D(viewport.camera);
        draw_background(time_value);

        draw_kernel_panel((Rectangle){ 99, 33, 396, 235 }, time_value, max_terminal_lines);
        draw_metric_panel((Rectangle){ 527, 34, 157, 81 }, "[CYBER_NET_ACCESS]", 55, 75, 62);
        draw_scraper_panel((Rectangle){ 690, 33, 237, 212 });
        draw_packet_graph((Rectangle){ 199, 265, 170, 98 }, time_value);
        draw_kernel_panel((Rectangle){ 89, 292, 232, 249 }, time_value + 1.0f, 27);
        draw_metric_panel((Rectangle){ 728, 238, 184, 77 }, "", 55, 75, 62);
        draw_raw_data_panel((Rectangle){ 727, 318, 208, 185 }, time_value);
        draw_command_panel((Rectangle){ 296, 407, 292, 121 }, time_value);
        draw_secure_shell_panel((Rectangle){ 308, 454, 203, 93 });
        draw_network_overview((Rectangle){ 370, 143, 356, 260 }, time_value);
        draw_file_system_panel((Rectangle){ 610, 408, 199, 140 });
        draw_session_status((Rectangle){ 870, 511, 132, 34 }, time_value);

        EndMode2D();
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
