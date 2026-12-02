#include "raylib.h"

#include <stdio.h>
#include <string.h>

#include "level_data.h"

#define EDITOR_WIDTH 1280
#define EDITOR_HEIGHT 820
#define CELL_SIZE 58.0f
#define GRID_X 72.0f
#define GRID_Y 126.0f
#define HISTORY_LIMIT 64
#define PALETTE_COUNT 18

typedef struct layout_snapshot_s
{
    char map[CITY_BLOCKS][CITY_BLOCKS + 1];
    unsigned int seed;
}
layout_snapshot_t;

typedef struct editor_s
{
    layout_snapshot_t history[HISTORY_LIMIT];
    layout_snapshot_t stroke_before;
    int history_count;
    int history_index;
    int selected;
    int cursor_x;
    int cursor_z;
    int last_painted_x;
    int last_painted_z;
    unsigned int seed;
    char map[CITY_BLOCKS][CITY_BLOCKS + 1];
    char status[192];
    bool stroke_active;
    bool stroke_changed;
    bool dirty;
}
editor_t;

typedef struct palette_entry_s
{
    char glyph;
    const char *name;
    Color color;
}
palette_entry_t;

static const palette_entry_t palette[PALETTE_COUNT] =
{
    {
        'H', "Houses",
        {
            174, 137, 107, 255
        }
    }
    ,
    {
        'R', "Apartments",
        {
            175, 111, 102, 255
        }
    }
    ,
    {
        'O', "Offices",
        {
            108, 135, 157, 255
        }
    }
    ,
    {
        'T', "Towers",
        {
            91, 144, 178, 255
        }
    }
    ,
    {
        'P', "Park",
        {
            92, 151, 89, 255
        }
    }
    ,
    {
        'L', "Plaza",
        {
            169, 165, 149, 255
        }
    }
    ,
    {
        'W', "Warehouses",
        {
            151, 131, 109, 255
        }
    }
    ,
    {
        'C', "Containers",
        {
            180, 90, 70, 255
        }
    }
    ,
    {
        'F', "Factory",
        {
            119, 124, 105, 255
        }
    }
    ,
    {
        'K', "Gang hideout",
        {
            180, 76, 84, 255
        }
    }
    ,
    {
        'D', "Lantern Diner",
        {
            247, 184, 84, 255
        }
    }
    ,
    {
        'A', "Hospital",
        {
            215, 232, 235, 255
        }
    }
    ,
    {
        '$', "Hardware shop",
        {
            114, 200, 124, 255
        }
    }
    ,
    {
        'G', "Teo's garage",
        {
            195, 134, 75, 255
        }
    }
    ,
    {
        'V', "Vane Tower",
        {
            156, 126, 214, 255
        }
    }
    ,
    {
        'Y', "Truck yard",
        {
            196, 145, 88, 255
        }
    }
    ,
    {
        'Q', "Tidewater HQ",
        {
            69, 172, 164, 255
        }
    }
    ,
    {
        'E', "Elm Commons",
        {
            87, 171, 102, 255
        }
    }
    ,
}
;

static district_t district_for(const int x, const int z)
{
    if (z >= 7)
        return DISTRICT_DOCKS;
    if (x <= 2)
        return DISTRICT_ELM;
    if (x >= 7)
        return DISTRICT_FOUNDRY;
    return DISTRICT_SPIRE;
}

static const char *editor_district_name(const district_t district)
{
    static const char *const names[DISTRICT_COUNT] =
    {
        "ELM HEIGHTS", "THE SPIRE", "FOUNDRY ROW",
                                                       "SALTMARSH DOCKS"
                                                       }
                                                       ;
    return names[district];
}

static int palette_index(const char glyph)
{
    for (int i = 0; i < PALETTE_COUNT; ++i)
        if (palette[i].glyph == glyph)
            return i;
    return 0;
}

static void snapshot_current(editor_t *editor, layout_snapshot_t *snapshot)
{
    memcpy(snapshot->map, editor->map, sizeof(snapshot->map));
    snapshot->seed = editor->seed;
}

static void restore_snapshot(editor_t *editor, const layout_snapshot_t *snapshot)
{
    memcpy(editor->map, snapshot->map, sizeof(editor->map));
    editor->seed = snapshot->seed;
}

static void history_push(editor_t *editor)
{
    if (editor->history_index + 1 < editor->history_count)
        editor->history_count = editor->history_index + 1;
    if (editor->history_count == HISTORY_LIMIT)
    {
        memmove(&editor->history[0], &editor->history[1],
                sizeof(editor->history[0]) * (HISTORY_LIMIT - 1));
        --editor->history_count;
        --editor->history_index;
    }
    snapshot_current(editor, &editor->history[editor->history_count]);
    editor->history_index = editor->history_count;
    ++editor->history_count;
    editor->dirty = true;
}

static void undo(editor_t *editor)
{
    if (editor->history_index > 0)
    {
        --editor->history_index;
        restore_snapshot(editor, &editor->history[editor->history_index]);
        editor->dirty = true;
        snprintf(editor->status, sizeof(editor->status), "Undo.");
    }
}

static void redo(editor_t *editor)
{
    if (editor->history_index + 1 < editor->history_count)
    {
        ++editor->history_index;
        restore_snapshot(editor, &editor->history[editor->history_index]);
        editor->dirty = true;
        snprintf(editor->status, sizeof(editor->status), "Redo.");
    }
}

static bool control_down(void)
{
    return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
}

static bool point_in_rect(Vector2 point, Rectangle rect)
{
    return point.x >= rect.x && point.x < rect.x + rect.width && point.y >= rect.y &&
           point.y < rect.y + rect.height;
}

static bool cell_from_mouse(Vector2 mouse, int *x, int *z)
{
    const float local_x = mouse.x - GRID_X;
    const float local_y = mouse.y - GRID_Y;
    if (local_x < 0.0f || local_y < 0.0f || local_x >= CELL_SIZE * CITY_BLOCKS ||
        local_y >= CELL_SIZE * CITY_BLOCKS)
        return false;
    *x = (int)(local_x / CELL_SIZE);
    *z = (int)(local_y / CELL_SIZE);
    return true;
}

static void paint_cell(editor_t *editor, const int x, const int z)
{
    if (x < 0 || x >= CITY_BLOCKS || z < 0 || z >= CITY_BLOCKS)
        return;
    if (editor->map[z][x] != palette[editor->selected].glyph)
    {
        editor->map[z][x] = palette[editor->selected].glyph;
        editor->stroke_changed = true;
    }
}

static void editor_load(editor_t *editor, const bool push_history)
{
    char loaded[CITY_BLOCKS][CITY_BLOCKS + 1];
    unsigned int seed = CITY_SEED;
    char error[160];
    char path[512];
    city_layout_app_path(path, sizeof(path));
    if (!FileExists(path) && FileExists(CITY_LEVEL_FILE_NAME))
        snprintf(path, sizeof(path), "%s", CITY_LEVEL_FILE_NAME);
    if (!city_layout_load(loaded, &seed, path, error, sizeof(error)))
    {
        snprintf(editor->status, sizeof(editor->status), "Load failed: %s", error);
        return;
    }
    memcpy(editor->map, loaded, sizeof(editor->map));
    editor->seed = seed;
    if (push_history)
        history_push(editor);
    editor->dirty = false;
    snprintf(editor->status, sizeof(editor->status), "Loaded %s.", CITY_LEVEL_FILE_NAME);
}

static bool editor_save(editor_t *editor)
{
    char error[160];
    char path[512];
    city_layout_app_path(path, sizeof(path));
    if (!city_layout_save((const char (*)[CITY_BLOCKS + 1]) editor->map, editor->seed, path, error,
                          sizeof(error)))
    {
        snprintf(editor->status, sizeof(editor->status), "Cannot save: %s", error);
        return false;
    }
    editor->dirty = false;
    snprintf(editor->status, sizeof(editor->status),
             "Saved next to the editor; launch Port Calder to play it.");
    return true;
}

static void reset_map(editor_t *editor)
{
    city_layout_default(editor->map);
    editor->seed = CITY_SEED;
    history_push(editor);
    snprintf(editor->status, sizeof(editor->status), "Restored the built-in Port Calder layout.");
}

static void editor_init(editor_t *editor)
{
    memset(editor, 0, sizeof(*editor));
    city_layout_default(editor->map);
    editor->seed = CITY_SEED;
    editor->selected = 0;
    editor->cursor_x = 0;
    editor->cursor_z = 0;
    editor->history_count = 1;
    editor->history_index = 0;
    snapshot_current(editor, &editor->history[0]);
    char path[512];
    city_layout_app_path(path, sizeof(path));
    if (!FileExists(path) && FileExists(CITY_LEVEL_FILE_NAME))
        snprintf(path, sizeof(path), "%s", CITY_LEVEL_FILE_NAME);
    if (FileExists(path))
    {
        editor_load(editor, false);
        editor->history_count = 1;
        editor->history_index = 0;
        snapshot_current(editor, &editor->history[0]);
    }
    else
    {
        snprintf(editor->status, sizeof(editor->status),
                 "Built-in layout loaded. Paint blocks, then save.");
    }
}

static void change_seed(editor_t *editor, const int direction, const unsigned int step)
{
    if (direction > 0)
        editor->seed += step;
    else
        editor->seed = editor->seed > step ? editor->seed - step : 1u;
    history_push(editor);
}

static void editor_update(editor_t *editor)
{
    if (control_down() && IsKeyPressed(KEY_Z))
    {
        undo(editor);
        return;
    }
    if (control_down() && IsKeyPressed(KEY_Y))
    {
        redo(editor);
        return;
    }
    if (control_down() && IsKeyPressed(KEY_S))
    {
        editor_save(editor);
        return;
    }
    if (control_down() && IsKeyPressed(KEY_O))
    {
        editor_load(editor, true);
        return;
    }
    if (control_down() && IsKeyPressed(KEY_R))
    {
        reset_map(editor);
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE))
    {
        CloseWindow();
        return;
    }
    if (IsKeyPressed(KEY_Q))
        editor->selected = (editor->selected + PALETTE_COUNT - 1) % PALETTE_COUNT;
    if (IsKeyPressed(KEY_E))
        editor->selected = (editor->selected + 1) % PALETTE_COUNT;
    if (IsKeyPressed(KEY_LEFT_BRACKET))
        change_seed(editor, -1, 1u);
    if (IsKeyPressed(KEY_RIGHT_BRACKET))
        change_seed(editor, 1, 1u);
    if (IsKeyPressed(KEY_MINUS))
        change_seed(editor, -1, 1000u);
    if (IsKeyPressed(KEY_EQUAL))
        change_seed(editor, 1, 1000u);

    if (IsKeyPressed(KEY_LEFT))
        editor->cursor_x = (editor->cursor_x + CITY_BLOCKS - 1) % CITY_BLOCKS;
    if (IsKeyPressed(KEY_RIGHT))
        editor->cursor_x = (editor->cursor_x + 1) % CITY_BLOCKS;
    if (IsKeyPressed(KEY_UP))
        editor->cursor_z = (editor->cursor_z + CITY_BLOCKS - 1) % CITY_BLOCKS;
    if (IsKeyPressed(KEY_DOWN))
        editor->cursor_z = (editor->cursor_z + 1) % CITY_BLOCKS;
    if (IsKeyPressed(KEY_ENTER))
    {
        editor->map[editor->cursor_z][editor->cursor_x] = palette[editor->selected].glyph;
        history_push(editor);
    }

    const Vector2 mouse = GetMousePosition();
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        for (int index = 0; index < PALETTE_COUNT; ++index)
        {
            const int column = index / 9;
            const int row = index % 9;
            const Rectangle button =
            {
                730.0f + (float)column * 244.0f, 244.0f + (float)row * 38.0f,
                                       224.0f, 32.0f
                                       }
                                       ;
            if (point_in_rect(mouse, button))
            {
                editor->selected = index;
                break;
            }
        }
        int x, z;
        if (cell_from_mouse(mouse, &x, &z))
        {
            editor->stroke_active = true;
            editor->stroke_changed = false;
            snapshot_current(editor, &editor->stroke_before);
            editor->last_painted_x = -1;
            editor->last_painted_z = -1;
            editor->cursor_x = x;
            editor->cursor_z = z;
        }
        if (point_in_rect(mouse, (Rectangle)
        {
            730, 664, 134, 40
        }
        ))
            editor_save(editor);
        if (point_in_rect(mouse, (Rectangle)
        {
            874, 664, 134, 40
        }
        ))
            editor_load(editor, true);
        if (point_in_rect(mouse, (Rectangle)
        {
            1018, 664, 134, 40
        }
        ))
            undo(editor);
        if (point_in_rect(mouse, (Rectangle)
        {
            1162, 664, 94, 40
        }
        ))
            redo(editor);
        if (point_in_rect(mouse, (Rectangle)
        {
            730, 714, 166, 40
        }
        ))
            reset_map(editor);
        if (point_in_rect(mouse, (Rectangle)
        {
            910, 714, 160, 40
        }
        ))
            change_seed(editor, -1, 1000u);
        if (point_in_rect(mouse, (Rectangle)
        {
            1084, 714, 160, 40
        }
        ))
            change_seed(editor, 1, 1000u);
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))
    {
        int x, z;
        if (cell_from_mouse(mouse, &x, &z))
        {
            editor->selected = palette_index(editor->map[z][x]);
            editor->cursor_x = x;
            editor->cursor_z = z;
        }
    }
    if (editor->stroke_active && IsMouseButtonDown(MOUSE_BUTTON_LEFT))
    {
        int x, z;
        if (cell_from_mouse(mouse, &x, &z) &&
            (x != editor->last_painted_x || z != editor->last_painted_z))
        {
            paint_cell(editor, x, z);
            editor->last_painted_x = x;
            editor->last_painted_z = z;
        }
    }
    if (editor->stroke_active && IsMouseButtonReleased(MOUSE_BUTTON_LEFT))
    {
        editor->stroke_active = false;
        if (editor->stroke_changed)
            history_push(editor);
    }
}

static void draw_button(Rectangle rect, const char *label, bool active)
{
    DrawRectangleRec(rect, active ? (Color)
    {
        39, 106, 127, 255
    }
    : (Color)
    {
        41, 48, 58, 255
    }
    );
    DrawRectangleLinesEx(rect, 1.0f, active ? SKYBLUE : (Color)
    {
        86, 98, 112, 255
    }
    );
    DrawText(label, (int)rect.x + 10, (int)rect.y + 11, 16, RAYWHITE);
}

static void draw_editor(const editor_t *editor)
{
    ClearBackground((Color)
    {
        18, 22, 29, 255
    }
    );
    DrawRectangleGradientH(0, 0, EDITOR_WIDTH, EDITOR_HEIGHT, (Color)
    {
        23, 31, 43, 255
    }
    ,
                           (Color)
                           {
                               32, 41, 53, 255
                           }
                           );
    DrawText("PORT CALDER  /  CITY EDITOR", 34, 25, 27, (Color)
    {
        246, 205, 126, 255
    }
    );
    DrawText("10 × 10 blocks  •  North is at the top  •  Drag to paint", 570, 31, 17,
             (Color)
             {
                 185, 196, 210, 255
             }
             );

    DrawText("CITY PLAN", (int)GRID_X, 94, 17, (Color)
    {
        144, 161, 182, 255
    }
    );
    for (int z = 0; z < CITY_BLOCKS; ++z)
    {
        for (int x = 0; x < CITY_BLOCKS; ++x)
        {
            const Rectangle tile =
            {
                GRID_X + (float)x * CELL_SIZE, GRID_Y + (float)z * CELL_SIZE,
                                     CELL_SIZE - 2, CELL_SIZE - 2
                                     }
                                     ;
            const int item = palette_index(editor->map[z][x]);
            DrawRectangleRec(tile, palette[item].color);
            DrawRectangleLinesEx(tile, 1.0f, (Color)
            {
                26, 33, 41, 255
            }
            );
            if (x == 0 || district_for(x, z) != district_for(x - 1, z))
                DrawLine((int)tile.x, (int)tile.y, (int)tile.x, (int)(tile.y + tile.height),
                         (Color)
                         {
                             236, 241, 247, 180
                         }
                         );
            if (z == 7)
                DrawLine((int)tile.x, (int)tile.y, (int)(tile.x + tile.width), (int)tile.y,
                         (Color)
                         {
                             236, 241, 247, 180
                         }
                         );
            DrawText(TextFormat("%c", editor->map[z][x]), (int)tile.x + 18, (int)tile.y + 12, 30,
                     (Color)
                     {
                         15, 22, 28, 255
                     }
                     );
            if (x == editor->cursor_x && z == editor->cursor_z)
                DrawRectangleLinesEx(
                    (Rectangle)
                    {
                        tile.x + 2, tile.y + 2, tile.width - 4, tile.height - 4
                    }
                    , 3.0f,
                    RAYWHITE);
        }
    }
    for (int x = 0; x < CITY_BLOCKS; ++x)
        DrawText(TextFormat("%d", x + 1), (int)(GRID_X + x * CELL_SIZE + 23), 108, 13, LIGHTGRAY);
    for (int z = 0; z < CITY_BLOCKS; ++z)
        DrawText(TextFormat("%d", z + 1), 48, (int)(GRID_Y + z * CELL_SIZE + 20), 13, LIGHTGRAY);

    DrawText("BLOCK PALETTE", 730, 94, 17, (Color)
    {
        144, 161, 182, 255
    }
    );
    DrawText(TextFormat("Selected: %c  %s", palette[editor->selected].glyph,
                        palette[editor->selected].name),
             730, 126, 22, RAYWHITE);
    DrawText(TextFormat("Cell %d, %d   •   %s", editor->cursor_x + 1, editor->cursor_z + 1,
                        editor_district_name(district_for(editor->cursor_x, editor->cursor_z))),
             730, 158, 16, (Color)
             {
                 174, 192, 211, 255
             }
             );
    for (int index = 0; index < PALETTE_COUNT; ++index)
    {
        const int column = index / 9;
        const int row = index % 9;
        const Rectangle button =
        {
            730.0f + (float)column * 244.0f, 244.0f + (float)row * 38.0f,
                                   224.0f, 32.0f
                                   }
                                   ;
        const bool selected = index == editor->selected;
        DrawRectangleRec(button,
                         selected ? (Color)
                         {
                             68, 88, 108, 255
                         }
                         : (Color)
                         {
                             38, 46, 56, 255
                         }
                         );
        DrawRectangleRec((Rectangle)
        {
            button.x + 5, button.y + 5, 22, 22
        }
        , palette[index].color);
        DrawRectangleLinesEx(button, selected ? 2.0f : 1.0f,
                             selected ? (Color)
                             {
                                 255, 210, 117, 255
                             }
                             : (Color)
                             {
                                 70, 82, 96, 255
                             }
                             );
        DrawText(TextFormat("%c", palette[index].glyph), (int)button.x + 10, (int)button.y + 7, 16,
                 BLACK);
        DrawText(palette[index].name, (int)button.x + 34, (int)button.y + 8, 15, RAYWHITE);
    }

    DrawRectangle(730, 194, 486, 38, (Color)
    {
        30, 36, 45, 255
    }
    );
    DrawText(TextFormat("SEED  %u", editor->seed), 744, 204, 19, (Color)
    {
        174, 211, 242, 255
    }
    );
    DrawText("[ / ] ±1     - / = ±1000", 925, 207, 14, LIGHTGRAY);

    char validation[160];
    const bool valid = city_layout_validate((const char (*)[CITY_BLOCKS + 1]) editor->map,
                                            validation, sizeof(validation));
    DrawRectangle(58, 726, 632, 54,
                  valid ? (Color)
                  {
                      26, 65, 49, 255
                  }
                  : (Color)
                  {
                      94, 51, 42, 255
                  }
                  );
    DrawText(valid ? "LAYOUT VALID" : "LAYOUT NEEDS ATTENTION", 72, 733, 16,
             valid ? (Color)
             {
                 134, 233, 169, 255
             }
             : (Color)
             {
                 255, 171, 139, 255
             }
             );
    DrawText(valid ? (editor->dirty ? "Unsaved changes" : "Ready to save") : validation, 72, 754,
             14, RAYWHITE);

    draw_button((Rectangle)
    {
        730, 664, 134, 40
    }
    , "Save  Ctrl+S", valid);
    draw_button((Rectangle)
    {
        874, 664, 134, 40
    }
    , "Load  Ctrl+O", true);
    draw_button((Rectangle)
    {
        1018, 664, 134, 40
    }
    , "Undo  Ctrl+Z", editor->history_index > 0);
    draw_button((Rectangle)
    {
        1162, 664, 94, 40
    }
    , "Redo",
                editor->history_index + 1 < editor->history_count);
    draw_button((Rectangle)
    {
        730, 714, 166, 40
    }
    , "Reset  Ctrl+R", true);
    draw_button((Rectangle)
    {
        910, 714, 160, 40
    }
    , "Seed -1000", true);
    draw_button((Rectangle)
    {
        1084, 714, 160, 40
    }
    , "Seed +1000", true);
    DrawText("Left click / drag: paint    Right click: sample block    Q/E: palette    Arrows + "
             "Enter: paint cell",
             730, 770, 13, (Color)
             {
                 168, 183, 198, 255
             }
             );
    DrawText(editor->status, 730, 796, 13, (Color)
    {
        220, 205, 156, 255
    }
    );
}

int main(void)
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(EDITOR_WIDTH, EDITOR_HEIGHT, "Port Calder - City Editor");
    SetWindowMinSize(EDITOR_WIDTH, EDITOR_HEIGHT);
    SetTargetFPS(60);

    editor_t editor;
    editor_init(&editor);
    while (!WindowShouldClose())
    {
        editor_update(&editor);
        BeginDrawing();
        draw_editor(&editor);
        EndDrawing();
    }
    CloseWindow();
    return 0;
}
