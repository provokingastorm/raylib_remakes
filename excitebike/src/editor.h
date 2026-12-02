/*
 * editor.h
 * ----------------------------------------------------------------------------
 * The track editor: build a track, see every jump's flight as you shape it,
 * and ride it straight away.
 *
 * Screens
 *   EDITOR_SLOTS   six save slots (custom.c).  Start a slot blank or as a
 *                  copy of a built-in track, edit it, ride it, or clear it.
 *   EDITOR         the editor proper:
 *
 *     +---------------------------------------------------------------+
 *     | top bar: slot, name, venue, laps, length, problems, saved      |
 *     | live preview: the real renderer, plus the cursor, the         |
 *     | selection, every jump's flight at five speeds, problem marks  |
 *     +---------------------------------------------------------------+
 *     | overview: the whole lap, click to go anywhere                  |
 *     | profile:  the ground, one handle per cell edge; drag to draw   |
 *     | lanes:    far / middle / near surfaces; drag to paint          |
 *     | toolbar:  brushes, pieces, jump view, test rides               |
 *     | status:   messages and the cursor readout                      |
 *     +---------------------------------------------------------------+
 *
 *   The profile and lane strips use the world's own scale (one cell =
 *   CELL_WIDTH px) and scroll with the preview, lined up under the middle
 *   lane.
 *
 * How edits flow
 *   Every change goes through editor_command (keys, mouse and the capture
 *   script all call it).  A change edits the custom_track_t, then rebuilds
 *   its text, rebinds TRACK_CUSTOM and reloads game->track, so the preview,
 *   lint and jump flights always show exactly what a race would load.
 *   Each command (or mouse stroke) is one undo step.
 *
 * Checks, live
 *   - lint (track_check): walls, bales on slopes, bale walls, a busy start
 *   - jumps: every lip flown at 300..540 px/s with perfect air control (the
 *     same code as the --verify jump table); a lip with no clean speed is a
 *     problem.  Lips are re-flown a few per frame after each change.
 *   - C runs one autopilot lap headless and marks where it crashed.
 *
 * Test rides return to the editor: F5 practice from the cursor (no
 * countdown, already rolling), F6 time trial, F7 race against the rivals,
 * F8 watch the autopilot ride it.
 * ----------------------------------------------------------------------------
 */

#ifndef EDITOR_H
#define EDITOR_H

#include <stdbool.h>

#include "bike.h"
#include "custom.h"
#include "track.h"

#define EDITOR_JUMP_SPEEDS       5
#define EDITOR_CHECK_MARKS       8

/* ---- Layout (canvas pixels) ---------------------------------------------- */

#define EDITOR_TOP_BAR_HEIGHT    36
#define EDITOR_PANEL_TOP         396
#define EDITOR_OVERVIEW_TOP      402
#define EDITOR_OVERVIEW_HEIGHT   30
#define EDITOR_OVERVIEW_LEFT     16
#define EDITOR_OVERVIEW_WIDTH    1248
#define EDITOR_PROFILE_TOP       440
#define EDITOR_PROFILE_UNIT      6        /* px per height unit             */
#define EDITOR_PROFILE_BASE      (EDITOR_PROFILE_TOP + CUSTOM_MAX_HEIGHT * EDITOR_PROFILE_UNIT + 4)
#define EDITOR_LANES_TOP         572
#define EDITOR_LANE_HEIGHT       22
#define EDITOR_TOOLBAR_TOP       646
#define EDITOR_TOOLBAR_HEIGHT    34
#define EDITOR_STATUS_TOP        690

/* Clickable parts of the top bar. */
#define EDITOR_NAME_RECT         ((Rectangle){ 260.0f, 4.0f, 340.0f, 28.0f })
#define EDITOR_VENUE_RECT        ((Rectangle){ 612.0f, 4.0f, 170.0f, 28.0f })
#define EDITOR_LAPS_RECT         ((Rectangle){ 790.0f, 4.0f, 90.0f, 28.0f })

typedef enum editor_command_e
{
    EDITOR_CMD_MOVE = 0,         /* argument: cells; drops the selection     */
    EDITOR_CMD_MOVE_TO,          /* argument: cell (unwrapped)               */
    EDITOR_CMD_SELECT,           /* argument: cells; grows the selection     */
    EDITOR_CMD_SELECT_ALL,
    EDITOR_CMD_SELECT_NONE,
    EDITOR_CMD_LANE,             /* argument: -1 toward far, +1 toward near  */
    EDITOR_CMD_RAISE,            /* argument: height units (negative lowers) */
    EDITOR_CMD_LEVEL,            /* flatten the selection to its left edge   */
    EDITOR_CMD_PAINT,            /* argument: surface, in the cursor's lane  */
    EDITOR_CMD_PAINT_ALL,        /* argument: surface, in every lane         */
    EDITOR_CMD_BRUSH,            /* argument: surface for the mouse          */
    EDITOR_CMD_INSERT,           /* a flat cell at the cursor                */
    EDITOR_CMD_DELETE,           /* the cursor's cell, or the selection      */
    EDITOR_CMD_BACKSPACE,        /* the cell before the cursor               */
    EDITOR_CMD_COPY,
    EDITOR_CMD_CUT,
    EDITOR_CMD_PASTE,
    EDITOR_CMD_PIECE,            /* argument: +1 / -1 through the pieces     */
    EDITOR_CMD_PLACE_PIECE,
    EDITOR_CMD_UNDO,
    EDITOR_CMD_REDO,
    EDITOR_CMD_JUMP_VIEW,        /* all speeds / throttle / turbo / off      */
    EDITOR_CMD_NEXT_PROBLEM,
    EDITOR_CMD_VENUE,
    EDITOR_CMD_LAPS,
    EDITOR_CMD_RENAME,
    EDITOR_CMD_SAVE,
    EDITOR_CMD_EXPORT,
    EDITOR_CMD_CHECK,            /* one autopilot lap, headless              */
    EDITOR_CMD_PRACTICE,         /* ride from the cursor                     */
    EDITOR_CMD_TIME_TRIAL,
    EDITOR_CMD_RACE,
    EDITOR_CMD_WATCH,            /* the autopilot rides a time trial         */
    EDITOR_CMD_HELP,
    EDITOR_CMD_EXIT,
    EDITOR_CMD_COUNT
} editor_command_t;

typedef enum editor_jump_view_e
{
    EDITOR_JUMPS_ALL = 0,
    EDITOR_JUMPS_THROTTLE,
    EDITOR_JUMPS_TURBO,
    EDITOR_JUMPS_OFF,
    EDITOR_JUMPS_COUNT
} editor_jump_view_t;

typedef enum editor_drag_e
{
    EDITOR_DRAG_NONE = 0,
    EDITOR_DRAG_GROUND,          /* left drag on the profile: draw heights   */
    EDITOR_DRAG_LEVEL,           /* right drag on the profile: hold a height */
    EDITOR_DRAG_PAINT,           /* left drag on a lane: the brush           */
    EDITOR_DRAG_ERASE,           /* right drag on a lane: dirt               */
    EDITOR_DRAG_SELECT,          /* shift + drag                             */
    EDITOR_DRAG_OVERVIEW
} editor_drag_t;

typedef enum editor_slot_mode_e
{
    EDITOR_SLOTS_BROWSE = 0,
    EDITOR_SLOTS_NEW,            /* picking a template for an empty slot     */
    EDITOR_SLOTS_CONFIRM_CLEAR
} editor_slot_mode_t;

/* A toolbar button: drawn by editor_view.c, clicked in editor.c. */
typedef struct editor_button_s
{
    Rectangle        rect;
    editor_command_t command;
    int              argument;
    const char      *key;        /* the shortcut, shown on the button        */
    const char      *label;
} editor_button_t;

/* One lip flown at every preview speed. */
typedef struct editor_lip_s
{
    int         revision;        /* track revision these flights are for     */
    bool        any_clean;
    bike_jump_t jumps[EDITOR_JUMP_SPEEDS];
} editor_lip_t;

typedef struct editor_mark_s
{
    int           cell;
    int           lane;
    crash_cause_t cause;
} editor_mark_t;

/* The last autopilot check lap. */
typedef struct editor_check_s
{
    bool          done;
    int           revision;
    bool          finished;
    float         time;
    int           crashes;
    int           perfects;
    int           roughs;
    int           mark_count;
    editor_mark_t marks[EDITOR_CHECK_MARKS];
} editor_check_t;

typedef struct editor_state_s
{
    /* ---- The track ------------------------------------------------------ */
    int            slot;
    custom_track_t track;
    custom_text_t  text;                 /* bound as TRACK_CUSTOM            */
    int            revision;             /* bumped by every change           */
    bool           dirty;                /* changed since the last save      */

    /* ---- History -------------------------------------------------------- */
    custom_track_t undo[EDITOR_UNDO_DEPTH];
    custom_track_t redo[EDITOR_UNDO_DEPTH];
    int            undo_count;
    int            redo_count;

    /* ---- Cursor and view ------------------------------------------------ */
    int   cursor;                        /* cell, unwrapped: the view scrolls
                                            on past the start line           */
    int   lane;
    bool  has_selection;
    int   anchor;                        /* the selection's other end        */
    float view_x;                        /* world x at the profile's left    */
    float view_target;

    /* ---- Tools ---------------------------------------------------------- */
    int           brush;                 /* surface_t                        */
    int           piece;
    int           jump_view;             /* editor_jump_view_t               */
    bool          show_help;
    editor_drag_t drag;
    int           drag_boundary;
    int           drag_units;
    bool          stroke_open;           /* an undo step is open for a drag  */
    bool          renaming;
    char          rename_buffer[CUSTOM_NAME_LENGTH + 1];
    Vector2       mouse;                 /* canvas position                  */

    /* ---- Clipboard ------------------------------------------------------ */
    int           clip_count;
    unsigned char clip_heights[MAX_TRACK_CELLS];
    unsigned char clip_surfaces[LANE_COUNT][MAX_TRACK_CELLS];

    /* ---- Checks --------------------------------------------------------- */
    int             problem_count;       /* lint problems (may exceed the list) */
    track_problem_t problems[EDITOR_MAX_PROBLEMS];
    editor_lip_t    lips[MAX_TRACK_LIPS];
    bool            jumps_current;       /* every lip flown on this revision */
    int             bad_jumps;           /* lips with no clean speed         */
    editor_check_t  check;

    /* ---- Messages ------------------------------------------------------- */
    char  message[112];
    float message_time;
    bool  message_bad;

    /* ---- Test rides and the slot list ----------------------------------- */
    bool               testing;          /* a ride started here is running   */
    bool               return_to_slots;  /* ...from the slot list            */
    int                slot_cursor;
    editor_slot_mode_t slot_mode;
    int                new_cursor;       /* 0 blank, 1.. copy built-in N - 1 */
    bool               slot_used[CUSTOM_SLOT_COUNT];
    custom_track_t     slot_tracks[CUSTOM_SLOT_COUNT];
} editor_state_t;

/* ---- Slot list ----------------------------------------------------------- */

void editor_open_slots(game_t *game);
void editor_update_slots(game_t *game, float delta_seconds);
void editor_draw_slots(game_t *game);

/* ---- Editor -------------------------------------------------------------- */

/* Loads a slot (blank when empty) and opens the editor on it. */
void editor_open(game_t *game, int slot);

/* Fills a slot from a template (0 = blank, N = a copy of built-in track
 * N - 1), saves it and opens the editor on it. */
void editor_new_track(game_t *game, int slot, int template_index);

/* A test ride of the editor's track (EDITOR_CMD_PRACTICE, _TIME_TRIAL,
 * _RACE or _WATCH); `autopilot` lets the AI ride for the player. */
void editor_start_ride(game_t *game, editor_command_t kind, bool autopilot);

/* Keyboard and mouse, once per rendered frame (not per fixed step). */
void editor_handle_input(game_t *game);

/* Fixed step: view scrolling, messages, re-flying stale jumps. */
void editor_update(game_t *game, float delta_seconds);

void editor_draw(game_t *game);

void editor_command(game_t *game, editor_command_t command, int argument);

/* Serves the editor's track as TRACK_CUSTOM.  Called every frame. */
void editor_bind(game_t *game);

/* After a test ride: back to the editor (or the slot list). */
void editor_return_from_ride(game_t *game);

/* Saves unsaved edits when the game closes mid-edit. */
void editor_shutdown(game_t *game);

/* Loads a slot as TRACK_CUSTOM without opening the editor (--verify). */
bool editor_load_for_verify(game_t *game, int slot, char *error, int error_size);

/* ---- Shared with editor_view.c ------------------------------------------- */

extern const float editor_jump_speeds[EDITOR_JUMP_SPEEDS];

const editor_button_t *editor_buttons(int *out_count);
const char *editor_piece_name(int piece);
int  editor_piece_count(void);
int  editor_wrap_cell(const editor_state_t *editor, int cell);
bool editor_in_selection(const editor_state_t *editor, int cell);
void editor_selection_range(const editor_state_t *editor, int *out_first, int *out_last);

/* Canvas x of a cell's left edge in the profile and lanes (unwrapped). */
float editor_cell_screen_x(const editor_state_t *editor, int cell);

#endif /* EDITOR_H */
