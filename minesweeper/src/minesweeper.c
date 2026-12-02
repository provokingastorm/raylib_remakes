 #include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <stdio.h>

#include "raylib.h"

#if defined(PL_GAME_MODULE_BUILDING)
#include "petelib_game_module.h"
#endif

/*
===============================================================================
Configuration
===============================================================================
*/

#define WINDOW_WIDTH                   1600
#define WINDOW_HEIGHT                   900

#define TARGET_FPS                      144

#define BOARD_ROWS                       16
#define BOARD_COLUMNS                    30

#define TOTAL_MINES                      99

#define CELL_SIZE_PIXELS                 42

#define BOARD_OFFSET_X                  120
#define BOARD_OFFSET_Y                  140

#define CELL_BORDER_THICKNESS          2.0f

#define GLOW_PULSE_SPEED               3.5f

#define MAX_REVEAL_QUEUE \
    (BOARD_ROWS * BOARD_COLUMNS)

#define FONT_SIZE_NUMBER                24

/*
===============================================================================
Theme
===============================================================================
*/

static const Color cyber_background =
{
    5, 8, 16, 255
};

static const Color cyber_panel =
{
    15, 20, 35, 255
};

static const Color cyber_cyan =
{
    0, 255, 255, 255
};

static const Color cyber_pink =
{
    255, 0, 160, 255
};

static const Color cyber_green =
{
    57, 255, 20, 255
};

static const Color cyber_red =
{
    255, 40, 40, 255
};

static const Color number_colors[9] =
{
    {255,255,255,255},
    {0,255,255,255},
    {57,255,20,255},
    {255,255,0,255},
    {255,128,0,255},
    {255,0,160,255},
    {255,0,0,255},
    {175,0,255,255},
    {255,255,255,255}
};

/*
===============================================================================
Types
===============================================================================
*/

typedef struct tile_t
{
    bool is_revealed;
    bool is_flagged;
    bool contains_mine;

    uint8_t neighboring_mines;

} tile_t;

typedef struct reveal_node_t
{
    int row;
    int column;

} reveal_node_t;

typedef enum game_status_t
{
    game_status_playing,
    game_status_won,
    game_status_lost

} game_status_t;

typedef struct game_board_t
{
    tile_t tiles[BOARD_ROWS][BOARD_COLUMNS];

    int revealed_tile_count;

} game_board_t;

typedef struct game_t
{
    game_board_t board;

    game_status_t status;

    bool first_click_completed;

} game_t;

/*
===============================================================================
Board Helpers
===============================================================================
*/

static bool board_position_inside(
    const int row,
    const int column)
{
    return row >= 0 &&
           row < BOARD_ROWS &&
           column >= 0 &&
           column < BOARD_COLUMNS;
}

static void board_clear(
    game_board_t * const board)
{
    memset(board, 0, sizeof(*board));
}

static void board_place_mines(
    game_board_t * const board,
    const int safe_row,
    const int safe_column)
{
    int mine_count = 0;

    while (mine_count < TOTAL_MINES)
    {
        const int row =
            GetRandomValue(0, BOARD_ROWS - 1);

        const int column =
            GetRandomValue(0, BOARD_COLUMNS - 1);

        tile_t * const tile =
            &board->tiles[row][column];

        if (tile->contains_mine)
        {
            continue;
        }

        if (row == safe_row &&
            column == safe_column)
        {
            continue;
        }

        tile->contains_mine = true;

        ++mine_count;
    }
}

static void board_generate_neighbor_counts(
    game_board_t * const board)
{
    for (int row = 0; row < BOARD_ROWS; ++row)
    {
        for (int column = 0; column < BOARD_COLUMNS; ++column)
        {
            tile_t * const tile =
                &board->tiles[row][column];

            if (tile->contains_mine)
            {
                continue;
            }

            uint8_t count = 0;

            for (int y = -1; y <= 1; ++y)
            {
                for (int x = -1; x <= 1; ++x)
                {
                    if (x == 0 && y == 0)
                    {
                        continue;
                    }

                    const int neighbor_row =
                        row + y;

                    const int neighbor_column =
                        column + x;

                    if (!board_position_inside(
                            neighbor_row,
                            neighbor_column))
                    {
                        continue;
                    }

                    if (board->tiles
                            [neighbor_row]
                            [neighbor_column]
                            .contains_mine)
                    {
                        ++count;
                    }
                }
            }

            tile->neighboring_mines = count;
        }
    }
}

static void board_initialize(
    game_board_t * const board,
    const int safe_row,
    const int safe_column)
{
    board_place_mines(
        board,
        safe_row,
        safe_column);

    board_generate_neighbor_counts(
        board);
}

static void board_flood_reveal(
    game_board_t * const board,
    const int start_row,
    const int start_column)
{
    reveal_node_t queue[MAX_REVEAL_QUEUE];

    int queue_head = 0;
    int queue_tail = 0;

    queue[queue_tail++] =
        (reveal_node_t)
        {
            start_row,
            start_column
        };

    while (queue_head < queue_tail)
    {
        const reveal_node_t current =
            queue[queue_head++];

        tile_t * const tile =
            &board->tiles
                [current.row]
                [current.column];

        if (tile->is_revealed)
        {
            continue;
        }

        if (tile->is_flagged)
        {
            continue;
        }

        tile->is_revealed = true;

        ++board->revealed_tile_count;

        if (tile->neighboring_mines > 0)
        {
            continue;
        }

        for (int y = -1; y <= 1; ++y)
        {
            for (int x = -1; x <= 1; ++x)
            {
                const int next_row =
                    current.row + y;

                const int next_column =
                    current.column + x;

                if (!board_position_inside(
                        next_row,
                        next_column))
                {
                    continue;
                }

                queue[queue_tail++] =
                    (reveal_node_t)
                    {
                        next_row,
                        next_column
                    };
            }
        }
    }
}

/*
===============================================================================
Rendering
===============================================================================
*/

static void draw_glow_rectangle(
    const Rectangle * const rectangle,
    const Color color)
{
    for (int layer = 8; layer > 0; --layer)
    {
        const float expansion =
            (float)layer * 2.0f;

        DrawRectangleRounded(
            (Rectangle)
            {
                rectangle->x - expansion,
                rectangle->y - expansion,
                rectangle->width + expansion * 2.0f,
                rectangle->height + expansion * 2.0f
            },
            0.18f,
            8,
            Fade(color, 0.03f));
    }
}

static void draw_mine(
    const Vector2 center)
{
    DrawCircleV(
        center,
        10.0f,
        cyber_pink);

    for (int index = 0; index < 8; ++index)
    {
        const float angle =
            DEG2RAD * (45.0f * index);

        const Vector2 end_position =
        {
            center.x + cosf(angle) * 16.0f,
            center.y + sinf(angle) * 16.0f
        };

        DrawLineEx(
            center,
            end_position,
            2.0f,
            cyber_pink);
    }
}

static void draw_tile(
    const tile_t * const tile,
    const Rectangle * const rectangle)
{
    if (!tile->is_revealed)
    {
        draw_glow_rectangle(
            rectangle,
            cyber_cyan);

        DrawRectangleRounded(
            *rectangle,
            0.18f,
            8,
            cyber_panel);

        DrawRectangleRoundedLinesEx(
            *rectangle,
            0.18f,
            8,
            CELL_BORDER_THICKNESS,
            cyber_cyan);

        if (tile->is_flagged)
        {
            DrawText(
                "F",
                rectangle->x + 12,
                rectangle->y + 4,
                28,
                cyber_green);
        }

        return;
    }

    DrawRectangleRounded(
        *rectangle,
        0.18f,
        8,
        Fade(cyber_cyan, 0.15f));

    if (tile->contains_mine)
    {
        draw_mine(
            (Vector2)
            {
                rectangle->x +
                rectangle->width * 0.5f,

                rectangle->y +
                rectangle->height * 0.5f
            });

        return;
    }

    if (tile->neighboring_mines > 0)
    {
        char text_buffer[4];

        snprintf(
            text_buffer,
            sizeof(text_buffer),
            "%d",
            tile->neighboring_mines);

        DrawText(
            text_buffer,
            rectangle->x + 12,
            rectangle->y + 6,
            FONT_SIZE_NUMBER,
            number_colors[
                tile->neighboring_mines]);
    }
}

/*
===============================================================================
Game
===============================================================================
*/

static void game_initialize(
    game_t * const game)
{
    memset(game, 0, sizeof(*game));

    board_clear(&game->board);

    game->status =
        game_status_playing;
}

static void game_check_win(
    game_t * const game)
{
    const int safe_tiles =
        (BOARD_ROWS * BOARD_COLUMNS)
        - TOTAL_MINES;

    if (game->board.revealed_tile_count >=
        safe_tiles)
    {
        game->status =
            game_status_won;
    }
}

static void game_reveal_tile(
    game_t * const game,
    const int row,
    const int column)
{
    tile_t * const tile =
        &game->board.tiles[row][column];

    if (!game->first_click_completed)
    {
        game->first_click_completed = true;

        board_initialize(
            &game->board,
            row,
            column);
    }

    if (tile->is_flagged)
    {
        return;
    }

    if (tile->contains_mine)
    {
        tile->is_revealed = true;

        game->status =
            game_status_lost;

        return;
    }

    board_flood_reveal(
        &game->board,
        row,
        column);

    game_check_win(game);
}

static void game_update(
    game_t * const game)
{
    if (game->status != game_status_playing)
    {
        return;
    }

    const Vector2 mouse_position =
        GetMousePosition();

    const int board_mouse_x =
        (int)((mouse_position.x -
        BOARD_OFFSET_X) /
        CELL_SIZE_PIXELS);

    const int board_mouse_y =
        (int)((mouse_position.y -
        BOARD_OFFSET_Y) /
        CELL_SIZE_PIXELS);

    if (!board_position_inside(
            board_mouse_y,
            board_mouse_x))
    {
        return;
    }

    if (IsMouseButtonPressed(
            MOUSE_BUTTON_LEFT))
    {
        game_reveal_tile(
            game,
            board_mouse_y,
            board_mouse_x);
    }

    if (IsMouseButtonPressed(
            MOUSE_BUTTON_RIGHT))
    {
        tile_t * const tile =
            &game->board.tiles
                [board_mouse_y]
                [board_mouse_x];

        if (!tile->is_revealed)
        {
            tile->is_flagged =
                !tile->is_flagged;
        }
    }
}

static void game_draw(
    const game_t * const game)
{
    const float pulse =
        (sinf(
            (float)GetTime() *
            GLOW_PULSE_SPEED)
        + 1.0f) * 0.5f;

    DrawText(
        "CYBER MINESWEEPER",
        120,
        60,
        40,
        Fade(cyber_cyan,
        0.6f + pulse * 0.4f));

    for (int row = 0;
         row < BOARD_ROWS;
         ++row)
    {
        for (int column = 0;
             column < BOARD_COLUMNS;
             ++column)
        {
            const Rectangle rectangle =
            {
                BOARD_OFFSET_X +
                column *
                CELL_SIZE_PIXELS,

                BOARD_OFFSET_Y +
                row *
                CELL_SIZE_PIXELS,

                CELL_SIZE_PIXELS - 2,
                CELL_SIZE_PIXELS - 2
            };

            draw_tile(
                &game->board.tiles[row][column],
                &rectangle);
        }
    }

    if (game->status ==
        game_status_won)
    {
        DrawText(
            "SYSTEM SECURED",
            1150,
            60,
            32,
            cyber_green);
    }

    if (game->status ==
        game_status_lost)
    {
        DrawText(
            "NETWORK BREACH",
            1150,
            60,
            32,
            cyber_red);
    }
}

/*
===============================================================================
Entry Point
===============================================================================
*/

#if !defined(PL_GAME_MODULE_BUILDING)
int main(void)
{
    InitWindow(
        WINDOW_WIDTH,
        WINDOW_HEIGHT,
        "Cyber Minesweeper");

    SetTargetFPS(
        TARGET_FPS);

    game_t game;

    game_initialize(&game);

    while (!WindowShouldClose())
    {
        game_update(&game);

        BeginDrawing();

        ClearBackground(
            cyber_background);

        game_draw(&game);

        EndDrawing();
    }

    CloseWindow();

    return 0;
}
#else
static bool module_configure(int argc, char **argv, void *memory, pl_game_module_config_t *config)
{
    (void)argc; (void)argv; (void)memory;
    config->windowed = true;
    config->width = WINDOW_WIDTH;
    config->height = WINDOW_HEIGHT;
    config->target_fps = TARGET_FPS;
    snprintf(config->title, sizeof(config->title), "Cyber Minesweeper");
    return true;
}
static bool module_init(void *memory)
{ game_initialize((game_t *)memory); return true; }
static bool module_frame(void *memory, float delta_seconds)
{
    (void)delta_seconds;
    game_t *game = (game_t *)memory;
    game_update(game);
    BeginDrawing();
    ClearBackground(cyber_background);
    game_draw(game);
    EndDrawing();
    return true;
}
static void module_shutdown(void *memory) { (void)memory; }
static int module_exit_code(const void *memory) { (void)memory; return 0; }
static const pl_game_module_api_t game_api = {
    PL_GAME_MODULE_API_VERSION, 1, sizeof(game_t), module_configure,
    module_init, module_frame, module_shutdown, module_exit_code
};
PL_GAME_MODULE_DEFINE_ENTRY(&game_api)
#endif
