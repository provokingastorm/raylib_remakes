/*
 * editor.c
 * ----------------------------------------------------------------------------
 * Track editor logic: commands, the edits themselves, undo, live checks,
 * keyboard and mouse, test rides and the slot list (see editor.h; drawing
 * is in editor_view.c).
 * ----------------------------------------------------------------------------
 */

#include "editor.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "background.h"
#include "entity.h"
#include "game.h"
#include "input.h"
#include "race.h"
#include "render.h"
#include "tracks.h"

#define MESSAGE_SECONDS      5.0f
#define FOLLOW_LEFT          200.0f   /* keep the cursor this far inside the */
#define FOLLOW_RIGHT         420.0f   /* view (more room ahead for flights)  */
#define JUMP_TO_FRACTION     0.35f    /* where a jump puts the cursor        */
#define EDGE_SCROLL_ZONE     36.0f    /* dragging near an edge scrolls       */
#define EDGE_SCROLL_SPEED    9.0f     /* px per frame                        */
#define WHEEL_CELLS          3.0f
#define FAST_MOVE_CELLS      8
#define LAPS_MAX             5
#define CHECK_SECONDS        120.0f   /* the check lap gives up after this */

const float editor_jump_speeds[EDITOR_JUMP_SPEEDS] = { 300.0f, 360.0f, 430.0f, 480.0f, 540.0f };

/* ========================================================================== */
/* Pieces                                                                     */
/* ========================================================================== */

/* Ready-made features, as heights relative to the ground at the cursor
 * (tracks.h glyphs).  Each one returns to that height where it ends.  They
 * come from the built-in tracks, which --verify keeps rideable, and they
 * assume a few flat cells of run up. */
typedef struct editor_piece_s
{
    const char *name;
    const char *heights;
} editor_piece_t;

static const editor_piece_t pieces[] = {
    { "Roller",       "0242" },
    { "Rhythm",       "024202420242" },
    { "Bumps",        "020202020202" },
    { "Hop chain",    "012101210121" },
    { "Steep roller", "036987654321" },
    { "Kicker",       "036999987654321" },
    { "Table",        "024666666666654321" },
    { "Big table",    "02468888888887654321" },
    { "Hill",         "02468aaaaaaa987654321" },
    { "Butte",        "02468acegggggggggggggfedcba987654321" },
    { "Double",       "048c84000048cba987654321" },
    { "Turbo double", "048c840000000048cba987654321" },
    { "Step up",      "0488888888888888888" },
    { "Shelf drop",   "02468aaaaaaaa" },
};

#define PIECE_COUNT ((int)(sizeof(pieces) / sizeof(pieces[0])))

int editor_piece_count(void)
{
    return PIECE_COUNT;
}

const char *editor_piece_name(const int piece)
{
    return pieces[((piece % PIECE_COUNT) + PIECE_COUNT) % PIECE_COUNT].name;
}

/* ========================================================================== */
/* Toolbar                                                                    */
/* ========================================================================== */

#define TB_Y  ((float)EDITOR_TOOLBAR_TOP)
#define TB_H  ((float)EDITOR_TOOLBAR_HEIGHT)

static const editor_button_t buttons[] = {
    { { 16.0f, TB_Y, 70.0f, TB_H },   EDITOR_CMD_BRUSH, SURFACE_DIRT,  "1", "DIRT" },
    { { 90.0f, TB_Y, 70.0f, TB_H },   EDITOR_CMD_BRUSH, SURFACE_MUD,   "2", "MUD" },
    { { 164.0f, TB_Y, 70.0f, TB_H },  EDITOR_CMD_BRUSH, SURFACE_ROUGH, "3", "RUTS" },
    { { 238.0f, TB_Y, 70.0f, TB_H },  EDITOR_CMD_BRUSH, SURFACE_WATER, "4", "WATER" },
    { { 312.0f, TB_Y, 70.0f, TB_H },  EDITOR_CMD_BRUSH, SURFACE_BALE,  "5", "BALE" },
    { { 396.0f, TB_Y, 26.0f, TB_H },  EDITOR_CMD_PIECE, -1,            "Q", "<" },
    { { 548.0f, TB_Y, 26.0f, TB_H },  EDITOR_CMD_PIECE, 1,             "E", ">" },
    { { 578.0f, TB_Y, 80.0f, TB_H },  EDITOR_CMD_PLACE_PIECE, 0,       "P", "PLACE" },
    { { 670.0f, TB_Y, 124.0f, TB_H }, EDITOR_CMD_JUMP_VIEW, 0,         "J", "JUMPS" },
    { { 806.0f, TB_Y, 84.0f, TB_H },  EDITOR_CMD_PRACTICE, 0,          "F5", "RIDE" },
    { { 894.0f, TB_Y, 84.0f, TB_H },  EDITOR_CMD_TIME_TRIAL, 0,        "F6", "TRIAL" },
    { { 982.0f, TB_Y, 84.0f, TB_H },  EDITOR_CMD_RACE, 0,              "F7", "RACE" },
    { { 1070.0f, TB_Y, 90.0f, TB_H }, EDITOR_CMD_WATCH, 0,             "F8", "WATCH" },
    { { 1164.0f, TB_Y, 100.0f, TB_H }, EDITOR_CMD_CHECK, 0,            "C", "CHECK" },
};

const editor_button_t *editor_buttons(int *const out_count)
{
    *out_count = (int)(sizeof(buttons) / sizeof(buttons[0]));
    return buttons;
}

/* ========================================================================== */
/* Small helpers                                                              */
/* ========================================================================== */

static int clamp_int(const int value, const int low, const int high)
{
    return value < low ? low : (value > high ? high : value);
}

static int floor_div(const int value, const int divisor)
{
    const int quotient = value / divisor;
    return (value % divisor != 0 && ((value < 0) != (divisor < 0))) ? quotient - 1 : quotient;
}

int editor_wrap_cell(const editor_state_t *const editor, const int cell)
{
    const int count = editor->track.cell_count > 0 ? editor->track.cell_count : 1;
    return ((cell % count) + count) % count;
}

void editor_selection_range(const editor_state_t *const editor, int *const out_first,
                            int *const out_last)
{
    if (!editor->has_selection)
    {
        *out_first = editor->cursor;
        *out_last = editor->cursor;
        return;
    }
    *out_first = editor->anchor < editor->cursor ? editor->anchor : editor->cursor;
    *out_last = editor->anchor < editor->cursor ? editor->cursor : editor->anchor;
}

bool editor_in_selection(const editor_state_t *const editor, const int cell)
{
    if (!editor->has_selection)
    {
        return false;
    }
    int first = 0;
    int last = 0;
    editor_selection_range(editor, &first, &last);
    const int offset = editor_wrap_cell(editor, cell - first);
    return offset <= last - first;
}

float editor_cell_screen_x(const editor_state_t *const editor, const int cell)
{
    return (float)cell * CELL_WIDTH - editor->view_x;
}

/* Cells covered by the selection (or just the cursor), at most a lap. */
static int selection_count(const editor_state_t *const editor)
{
    int first = 0;
    int last = 0;
    editor_selection_range(editor, &first, &last);
    const int count = last - first + 1;
    return count < editor->track.cell_count ? count : editor->track.cell_count;
}

static void say_list(game_t *const game, const bool bad, const char *const format,
                     va_list args)
{
    editor_state_t *const editor = &game->editor;
    vsnprintf(editor->message, sizeof(editor->message), format, args);
    editor->message_time = MESSAGE_SECONDS;
    editor->message_bad = bad;
}

/* A status line message (red when `bad`). */
static void say(game_t *const game, const bool bad, const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    say_list(game, bad, format, args);
    va_end(args);
}

/* A refused action: red message and a bump. */
static void complain(game_t *const game, const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    say_list(game, true, format, args);
    va_end(args);
    audio_play(game, SFX_BUMP, 0.0f);
}

static const char *surface_name(const int surface)
{
    switch (surface)
    {
        case SURFACE_MUD:   return "mud";
        case SURFACE_ROUGH: return "ruts";
        case SURFACE_WATER: return "water";
        case SURFACE_BALE:  return "bales";
        default:            return "dirt";
    }
}

static const char *crash_text(const crash_cause_t cause)
{
    switch (cause)
    {
        case CRASH_LANDING: return "bad landing";
        case CRASH_CASED:   return "cased a landing";
        case CRASH_LOOPED:  return "looped out";
        case CRASH_BALE:    return "hit a bale";
        case CRASH_RIDER:   return "hit a rider";
        default:            return "crashed";
    }
}

/* ========================================================================== */
/* Slots (in memory when saving is off, so --capture never touches disk)      */
/* ========================================================================== */

static bool slot_load(game_t *const game, const int slot, custom_track_t *const out)
{
    editor_state_t *const editor = &game->editor;
    if (game->save.disabled)
    {
        if (editor->slot_used[slot])
        {
            *out = editor->slot_tracks[slot];
            return true;
        }
        return false;
    }
    return custom_load(out, slot, NULL, 0);
}

static bool slot_save(game_t *const game, const int slot, const custom_track_t *const track)
{
    editor_state_t *const editor = &game->editor;
    editor->slot_tracks[slot] = *track;
    editor->slot_used[slot] = true;
    return game->save.disabled || custom_save(track, slot);
}

static void slot_clear(game_t *const game, const int slot)
{
    editor_state_t *const editor = &game->editor;
    editor->slot_used[slot] = false;
    if (!game->save.disabled)
    {
        custom_delete(slot);
    }
}

static void read_slots(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    if (game->save.disabled)
    {
        return;
    }
    for (int slot = 0; slot < CUSTOM_SLOT_COUNT; ++slot)
    {
        editor->slot_used[slot] = custom_load(&editor->slot_tracks[slot], slot, NULL, 0);
    }
}

/* ========================================================================== */
/* Rebuilding after a change                                                  */
/* ========================================================================== */

void editor_bind(game_t *const game)
{
    if (game->editor.text.def.blocks != NULL)
    {
        tracks_bind_custom(&game->editor.text.def);
    }
}

/* Text, binding, the loaded track and lint, from editor->track. */
static void rebuild(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    custom_build_text(&editor->track, &editor->text);
    tracks_bind_custom(&editor->text.def);
    track_load(&game->track, TRACK_CUSTOM);
    editor->problem_count = track_check(&game->track, editor->problems, EDITOR_MAX_PROBLEMS);
    editor->jumps_current = false;
}

static void changed(game_t *const game)
{
    game->editor.revision += 1;
    game->editor.dirty = true;
    rebuild(game);
}

/* ========================================================================== */
/* History                                                                    */
/* ========================================================================== */

static void push_track(custom_track_t *const stack, int *const count,
                       const custom_track_t *const track)
{
    if (*count == EDITOR_UNDO_DEPTH)
    {
        memmove(stack, stack + 1, sizeof(custom_track_t) * (EDITOR_UNDO_DEPTH - 1));
        *count -= 1;
    }
    stack[*count] = *track;
    *count += 1;
}

static void begin_edit(editor_state_t *const editor)
{
    push_track(editor->undo, &editor->undo_count, &editor->track);
    editor->redo_count = 0;
}

static bool same_track(const custom_track_t *const a, const custom_track_t *const b)
{
    if (a->cell_count != b->cell_count || a->venue != b->venue || a->laps != b->laps ||
        strcmp(a->name, b->name) != 0)
    {
        return false;
    }
    const size_t count = (size_t)a->cell_count;
    if (memcmp(a->heights, b->heights, count) != 0)
    {
        return false;
    }
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        if (memcmp(a->surfaces[lane], b->surfaces[lane], count) != 0)
        {
            return false;
        }
    }
    return true;
}

/* Drops the undo step a stroke opened if the stroke changed nothing. */
static void close_stroke(editor_state_t *const editor)
{
    if (editor->stroke_open && editor->undo_count > 0 &&
        same_track(&editor->undo[editor->undo_count - 1], &editor->track))
    {
        editor->undo_count -= 1;
    }
    editor->stroke_open = false;
}

/* Moves the cursor (and the view with it) into lap 0 before the cell count
 * changes, so wrapping with the new count cannot shift it. */
static void settle_lap(editor_state_t *const editor)
{
    const int count = editor->track.cell_count;
    const int lap = floor_div(editor->cursor, count);
    if (lap != 0)
    {
        editor->cursor -= lap * count;
        editor->anchor -= lap * count;
        editor->view_x -= (float)(lap * count) * CELL_WIDTH;
        editor->view_target -= (float)(lap * count) * CELL_WIDTH;
    }
}

static void undo_or_redo(game_t *const game, const bool undo)
{
    editor_state_t *const editor = &game->editor;
    custom_track_t *const from = undo ? editor->undo : editor->redo;
    int *const from_count = undo ? &editor->undo_count : &editor->redo_count;
    custom_track_t *const to = undo ? editor->redo : editor->undo;
    int *const to_count = undo ? &editor->redo_count : &editor->undo_count;
    if (*from_count == 0)
    {
        complain(game, undo ? "Nothing to undo." : "Nothing to redo.");
        return;
    }
    settle_lap(editor);
    push_track(to, to_count, &editor->track);
    *from_count -= 1;
    editor->track = from[*from_count];
    editor->has_selection = false;
    const bool venue_changed = game->background.venue != editor->track.venue;
    changed(game);
    if (venue_changed)
    {
        background_prepare(game, editor->track.venue);
    }
    say(game, false, undo ? "Undone." : "Redone.");
    audio_play(game, SFX_MENU_BACK, 0.0f);
}

/* ========================================================================== */
/* Edits on the track                                                         */
/* ========================================================================== */

static void set_height(custom_track_t *const track, const int boundary, const int units)
{
    const int count = track->cell_count;
    track->heights[((boundary % count) + count) % count] =
        (unsigned char)clamp_int(units, 0, CUSTOM_MAX_HEIGHT);
}

static int get_height(const custom_track_t *const track, const int boundary)
{
    const int count = track->cell_count;
    return track->heights[((boundary % count) + count) % count];
}

/* Opens a gap of `count` cells at index `at` (0..cell_count). */
static bool open_cells(custom_track_t *const track, const int at, const int count)
{
    if (count <= 0 || track->cell_count + count > MAX_TRACK_CELLS)
    {
        return false;
    }
    const size_t tail = (size_t)(track->cell_count - at);
    memmove(&track->heights[at + count], &track->heights[at], tail);
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        memmove(&track->surfaces[lane][at + count], &track->surfaces[lane][at], tail);
    }
    track->cell_count += count;
    return true;
}

static void remove_cell(custom_track_t *const track, const int at)
{
    const size_t tail = (size_t)(track->cell_count - at - 1);
    memmove(&track->heights[at], &track->heights[at + 1], tail);
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        memmove(&track->surfaces[lane][at], &track->surfaces[lane][at + 1], tail);
    }
    track->cell_count -= 1;
}

/* Inserts cells at the cursor from heights (relative to the cursor's
 * ground) and surfaces (NULL = dirt).  The cursor moves past them. */
static bool insert_at_cursor(game_t *const game, const int count, const int *const relative,
                             const unsigned char (*const surfaces)[MAX_TRACK_CELLS],
                             bool *const out_clipped)
{
    editor_state_t *const editor = &game->editor;
    custom_track_t *const track = &editor->track;
    if (track->cell_count + count > MAX_TRACK_CELLS)
    {
        complain(game, "The track is full (%d cells).", MAX_TRACK_CELLS);
        return false;
    }
    settle_lap(editor);
    begin_edit(editor);
    const int at = editor_wrap_cell(editor, editor->cursor);
    const int base = track->heights[at];
    open_cells(track, at, count);
    bool clipped = false;
    for (int index = 0; index < count; ++index)
    {
        const int units = base + (relative != NULL ? relative[index] : 0);
        clipped = clipped || units < 0 || units > CUSTOM_MAX_HEIGHT;
        track->heights[at + index] = (unsigned char)clamp_int(units, 0, CUSTOM_MAX_HEIGHT);
        for (int lane = 0; lane < LANE_COUNT; ++lane)
        {
            track->surfaces[lane][at + index] =
                surfaces != NULL ? surfaces[lane][index] : (unsigned char)SURFACE_DIRT;
        }
    }
    editor->cursor = at + count;
    editor->has_selection = false;
    if (out_clipped != NULL)
    {
        *out_clipped = clipped;
    }
    changed(game);
    return true;
}

static void delete_selection(game_t *const game, const bool keep_quiet)
{
    editor_state_t *const editor = &game->editor;
    custom_track_t *const track = &editor->track;
    const int count = selection_count(editor);
    if (track->cell_count - count < EDITOR_MIN_CELLS)
    {
        complain(game, "A track needs at least %d cells.", EDITOR_MIN_CELLS);
        return;
    }
    settle_lap(editor);
    begin_edit(editor);
    int first = 0;
    int last = 0;
    editor_selection_range(editor, &first, &last);
    const int old_count = track->cell_count;
    int at = editor_wrap_cell(editor, first);
    for (int index = 0; index < count; ++index)
    {
        if (at >= track->cell_count)
        {
            at = 0;
        }
        remove_cell(track, at);
    }
    /* A span across the start line leaves the next cell at index 0. */
    editor->cursor = (first < 0 || last >= old_count) ? 0 : first;
    editor->has_selection = false;
    changed(game);
    if (!keep_quiet)
    {
        say(game, false, "Removed %d cell%s.", count, count == 1 ? "" : "s");
    }
}

static void copy_selection(game_t *const game, const bool keep_quiet)
{
    editor_state_t *const editor = &game->editor;
    int first = 0;
    int last = 0;
    editor_selection_range(editor, &first, &last);
    const int count = selection_count(editor);
    for (int index = 0; index < count; ++index)
    {
        const int cell = editor_wrap_cell(editor, first + index);
        editor->clip_heights[index] = editor->track.heights[cell];
        for (int lane = 0; lane < LANE_COUNT; ++lane)
        {
            editor->clip_surfaces[lane][index] = editor->track.surfaces[lane][cell];
        }
    }
    editor->clip_count = count;
    if (!keep_quiet)
    {
        say(game, false, "Copied %d cell%s.", count, count == 1 ? "" : "s");
    }
}

static void paste(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    if (editor->clip_count == 0)
    {
        complain(game, "Nothing copied yet: select cells and press Ctrl+C.");
        return;
    }
    static int relative[MAX_TRACK_CELLS];
    for (int index = 0; index < editor->clip_count; ++index)
    {
        relative[index] = (int)editor->clip_heights[index] - (int)editor->clip_heights[0];
    }
    bool clipped = false;
    if (insert_at_cursor(game, editor->clip_count, relative,
                         (const unsigned char (*)[MAX_TRACK_CELLS])editor->clip_surfaces, &clipped))
    {
        say(game, clipped, clipped ? "Pasted %d cells (some heights clipped at 0 or 20)."
                                   : "Pasted %d cells.",
            editor->clip_count);
    }
}

static void place_piece(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    const editor_piece_t *const piece = &pieces[((editor->piece % PIECE_COUNT) + PIECE_COUNT) %
                                                PIECE_COUNT];
    const int count = (int)strlen(piece->heights);
    int relative[64];
    for (int index = 0; index < count && index < 64; ++index)
    {
        const char glyph = piece->heights[index];
        relative[index] = glyph <= '9' ? glyph - '0' : 10 + (glyph - 'a');
    }
    bool clipped = false;
    if (insert_at_cursor(game, count, relative, NULL, &clipped))
    {
        say(game, clipped, clipped ? "%s placed, but it hit the height limit: lower the ground first."
                                   : "%s placed (%d cells).  Fly it in the preview, F5 to ride it.",
            piece->name, count);
        audio_play(game, SFX_LAND, 0.0f);
    }
}

static void raise_ground(game_t *const game, const int units)
{
    editor_state_t *const editor = &game->editor;
    begin_edit(editor);
    int first = 0;
    int last = 0;
    editor_selection_range(editor, &first, &last);
    /* A selection lifts the whole span: both edges of every cell in it. */
    int boundaries = editor->has_selection ? last - first + 2 : 1;
    if (boundaries > editor->track.cell_count)
    {
        boundaries = editor->track.cell_count;
    }
    for (int index = 0; index < boundaries; ++index)
    {
        set_height(&editor->track, first + index, get_height(&editor->track, first + index) + units);
    }
    changed(game);
}

static void level(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    begin_edit(editor);
    int first = 0;
    int last = 0;
    editor_selection_range(editor, &first, &last);
    const int target = get_height(&editor->track, first);
    const int boundaries = selection_count(editor);
    for (int index = 1; index <= boundaries; ++index)
    {
        set_height(&editor->track, first + index, target);
    }
    changed(game);
    say(game, false, "Levelled %d cell%s to height %d.", boundaries, boundaries == 1 ? "" : "s",
        target);
}

static void paint(game_t *const game, const int surface, const bool every_lane)
{
    editor_state_t *const editor = &game->editor;
    begin_edit(editor);
    int first = 0;
    int last = 0;
    editor_selection_range(editor, &first, &last);
    const int count = selection_count(editor);
    for (int index = 0; index < count; ++index)
    {
        const int cell = editor_wrap_cell(editor, first + index);
        for (int lane = 0; lane < LANE_COUNT; ++lane)
        {
            if (every_lane || lane == editor->lane)
            {
                editor->track.surfaces[lane][cell] = (unsigned char)surface;
            }
        }
    }
    editor->brush = surface;
    changed(game);
    static const char *const lane_names[LANE_COUNT] = { "far lane", "middle lane", "near lane" };
    say(game, false, "Painted %d cell%s with %s, %s.", count, count == 1 ? "" : "s",
        surface_name(surface), every_lane ? "across all lanes" : lane_names[editor->lane]);
}

/* ========================================================================== */
/* Checks                                                                     */
/* ========================================================================== */

static bool lip_stale(const editor_state_t *const editor, const int lip)
{
    return editor->lips[lip].revision != editor->revision;
}

static void fly_lip(game_t *const game, const int index)
{
    editor_state_t *const editor = &game->editor;
    editor_lip_t *const lip = &editor->lips[index];
    lip->any_clean = false;
    for (int speed = 0; speed < EDITOR_JUMP_SPEEDS; ++speed)
    {
        bike_fly_lip(&game->track, &game->track.lips[index], editor_jump_speeds[speed],
                     &lip->jumps[speed]);
        lip->any_clean = lip->any_clean || bike_jump_ok(&lip->jumps[speed]);
    }
    lip->revision = editor->revision;
}

static bool lip_in_view(const game_t *const game, const int index)
{
    const editor_state_t *const editor = &game->editor;
    const float length = game->track.length;
    const float left = editor->view_x - 900.0f;
    const float right = editor->view_x + (float)VIRTUAL_WIDTH + 64.0f;
    const float lap = floorf(editor->view_x / length);
    for (int repeat = -1; repeat <= 1; ++repeat)
    {
        const float x = (lap + (float)repeat) * length + game->track.lips[index].x;
        if (x >= left && x <= right)
        {
            return true;
        }
    }
    return false;
}

/* Re-flies stale lips, the ones in view first, a few per step. */
static void refresh_jumps(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    int budget = EDITOR_JUMP_BUDGET;
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int lip = 0; lip < game->track.lip_count && budget > 0; ++lip)
        {
            if (lip_stale(editor, lip) && (pass == 1 || lip_in_view(game, lip)))
            {
                fly_lip(game, lip);
                --budget;
            }
        }
    }
    bool current = true;
    int bad = 0;
    for (int lip = 0; lip < game->track.lip_count; ++lip)
    {
        if (lip_stale(editor, lip))
        {
            current = false;
        }
        else if (!editor->lips[lip].any_clean)
        {
            ++bad;
        }
    }
    editor->jumps_current = current;
    if (current)
    {
        editor->bad_jumps = bad;
    }
}

/* One headless autopilot lap; marks where it went down. */
static void run_check(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    const bool sound = game->audio.ready;
    game->audio.ready = false;
    game->race.autopilot = true;
    race_begin(game, TRACK_CUSTOM, true, NULL);
    game->track.laps = 1;

    editor_check_t *const check = &editor->check;
    memset(check, 0, sizeof(*check));
    check->done = true;
    check->revision = editor->revision;

    const int limit = (int)(CHECK_SECONDS / FIXED_TIMESTEP);
    bool was_down = false;
    for (int step = 0; step < limit && game->race.phase != RACE_PHASE_OVER; ++step)
    {
        game_step_race(game, FIXED_TIMESTEP);
        const entity_t *const player = race_player_const(game);
        const bool down = player != NULL && player->crash_timer > 0.0f;
        if (down && !was_down && check->mark_count < EDITOR_CHECK_MARKS)
        {
            editor_mark_t *const mark = &check->marks[check->mark_count++];
            mark->cell = track_cell_at(&game->track, player->x);
            mark->lane = player->lane;
            mark->cause = player->crash_cause;
        }
        was_down = down;
    }
    const entity_t *const player = race_player_const(game);
    if (player != NULL)
    {
        check->finished = entity_has_flag(player, ENTITY_FLAG_FINISHED);
        check->time = player->finish_time;
        check->crashes = player->crashes;
        check->perfects = player->perfects;
        check->roughs = player->roughs;
    }

    entity_clear_all(game);
    memset(&game->race, 0, sizeof(game->race));
    game->race.player = ENTITY_HANDLE_NONE;
    game->shake_strength = 0.0f;
    game->audio.ready = sound;
    rebuild(game);

    if (!check->finished)
    {
        say(game, true, "Autopilot did not finish a lap in %.0f s: look for a wall or a bale wall.",
            CHECK_SECONDS);
    }
    else if (check->crashes > 0)
    {
        say(game, true, "Autopilot lap %.1f s with %d crash%s: first at cell %d (%s).",
            check->time, check->crashes, check->crashes == 1 ? "" : "es",
            check->mark_count > 0 ? check->marks[0].cell : 0,
            check->mark_count > 0 ? crash_text(check->marks[0].cause) : "?");
    }
    else
    {
        say(game, false, "Autopilot lap %.1f s, no crashes (%d perfect, %d rough landings).",
            check->time, check->perfects, check->roughs);
        audio_play(game, SFX_PERFECT, 0.0f);
    }
}

/* Moves to the next cell after the cursor with a problem. */
static void next_problem(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    const int here = editor_wrap_cell(editor, editor->cursor);
    int best = -1;
    int lowest = -1;
    char reason[96] = "";
    char lowest_reason[96] = "";

    const int listed = editor->problem_count < EDITOR_MAX_PROBLEMS ? editor->problem_count
                                                                   : EDITOR_MAX_PROBLEMS;
    for (int index = 0; index < listed + game->track.lip_count; ++index)
    {
        int cell = 0;
        char text[96];
        if (index < listed)
        {
            cell = editor->problems[index].cell;
            track_problem_text(&editor->problems[index], text, (int)sizeof(text));
        }
        else
        {
            const int lip = index - listed;
            if (lip_stale(editor, lip) || editor->lips[lip].any_clean)
            {
                continue;
            }
            cell = (int)(game->track.lips[lip].x / CELL_WIDTH);
            snprintf(text, sizeof(text), "cell %d: no approach speed lands this jump cleanly",
                     cell);
        }
        if (cell > here && (best < 0 || cell < best))
        {
            best = cell;
            snprintf(reason, sizeof(reason), "%s", text);
        }
        if (lowest < 0 || cell < lowest)
        {
            lowest = cell;
            snprintf(lowest_reason, sizeof(lowest_reason), "%s", text);
        }
    }
    if (best < 0)
    {
        best = lowest;
        snprintf(reason, sizeof(reason), "%s", lowest_reason);
    }
    if (best < 0)
    {
        say(game, false, "No problems found.");
        return;
    }
    int delta = best - here;
    if (delta < 0)
    {
        delta += editor->track.cell_count;
    }
    editor->cursor += delta;
    editor->has_selection = false;
    say(game, true, "%s", reason);
}

/* ========================================================================== */
/* Rides                                                                      */
/* ========================================================================== */

static bool save_track(game_t *const game, const bool quiet)
{
    editor_state_t *const editor = &game->editor;
    if (!slot_save(game, editor->slot, &editor->track))
    {
        complain(game, "Could not write slot %d.", editor->slot + 1);
        return false;
    }
    editor->dirty = false;
    if (!quiet)
    {
        char path[64];
        custom_slot_path(editor->slot, path, (int)sizeof(path));
        if (game->save.disabled)
        {
            say(game, false, "Saved (in memory: this run never writes files).");
        }
        else
        {
            say(game, false, "Saved to %s.", path);
        }
        audio_play(game, SFX_MENU_CONFIRM, 0.0f);
    }
    return true;
}

void editor_start_ride(game_t *const game, const editor_command_t kind, const bool autopilot)
{
    editor_state_t *const editor = &game->editor;
    if (editor->dirty)
    {
        save_track(game, true);
    }
    editor->testing = true;
    editor->return_to_slots = false;
    editor->show_help = false;
    game->race.autopilot = autopilot;
    switch (kind)
    {
        case EDITOR_CMD_PRACTICE:
        {
            int cell = editor_wrap_cell(editor, editor->cursor) - EDITOR_PRACTICE_RUNUP;
            cell = cell < 0 ? 0 : cell;
            game_start_practice(game, TRACK_CUSTOM, (float)cell * CELL_WIDTH + 4.0f, editor->lane);
            break;
        }
        case EDITOR_CMD_RACE:
            game_start_exhibition(game, TRACK_CUSTOM);
            break;
        case EDITOR_CMD_TIME_TRIAL:
        case EDITOR_CMD_WATCH:
        default:
            game_start_time_trial(game, TRACK_CUSTOM);
            break;
    }
}

void editor_shutdown(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    const bool editing = game->screen == GAME_SCREEN_EDITOR || editor->testing;
    if (editing && editor->dirty && editor->text.def.blocks != NULL)
    {
        save_track(game, true);
    }
}

void editor_return_from_ride(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    /* Keep the ride's result for the status line. */
    const entity_t *const player = race_player_const(game);
    const bool finished = player != NULL && entity_has_flag(player, ENTITY_FLAG_FINISHED);
    const float ride_time = player != NULL ? player->finish_time : 0.0f;
    const int ride_crashes = player != NULL ? player->crashes : 0;
    const bool practice = game->race.practice;
    const bool race = !game->race.time_trial;
    const int place = player != NULL ? player->place : 0;
    entity_clear_all(game);
    memset(&game->race, 0, sizeof(game->race));
    game->race.player = ENTITY_HANDLE_NONE;
    game->cup.active = false;
    editor->testing = false;
    rebuild(game);
    background_prepare(game, editor->track.venue);
    if (editor->return_to_slots)
    {
        editor->return_to_slots = false;
        editor_open_slots(game);
        return;
    }
    game_set_screen(game, GAME_SCREEN_EDITOR);
    if (finished && race)
    {
        say(game, false, "Race: you finished %s in %.2f s with %d crash%s.", race_ordinal(place),
            ride_time, ride_crashes, ride_crashes == 1 ? "" : "es");
    }
    else if (finished)
    {
        say(game, ride_crashes > 0, "%s %.2f s with %d crash%s.", practice ? "Test ride:" : "Ride:",
            ride_time, ride_crashes, ride_crashes == 1 ? "" : "es");
    }
    else
    {
        say(game, false, "Back from the test ride.");
    }
}

/* ========================================================================== */
/* Commands                                                                   */
/* ========================================================================== */

/* Keeps the cursor inside the view while it moves by keys. */
static void follow_cursor(editor_state_t *const editor)
{
    const float x = (float)editor->cursor * CELL_WIDTH;
    const float right = (float)VIRTUAL_WIDTH - FOLLOW_RIGHT - CELL_WIDTH;
    if (x - editor->view_target < FOLLOW_LEFT)
    {
        editor->view_target = x - FOLLOW_LEFT;
    }
    if (x - editor->view_target > right)
    {
        editor->view_target = x - right;
    }
}

/* After a jump across the track: the cursor a third of the way in. */
static void center_cursor(editor_state_t *const editor)
{
    editor->view_target = (float)editor->cursor * CELL_WIDTH -
                          (float)VIRTUAL_WIDTH * JUMP_TO_FRACTION;
}

static void exit_editor(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    if (editor->dirty)
    {
        save_track(game, true);
    }
    editor->show_help = false;
    editor->renaming = false;
    editor_open_slots(game);
}

void editor_command(game_t *const game, const editor_command_t command, const int argument)
{
    editor_state_t *const editor = &game->editor;
    custom_track_t *const track = &editor->track;
    const int cursor_before = editor->cursor;
    switch (command)
    {
        case EDITOR_CMD_MOVE:
            editor->cursor += argument;
            editor->has_selection = false;
            break;
        case EDITOR_CMD_MOVE_TO:
            editor->cursor = argument;
            editor->has_selection = false;
            center_cursor(editor);
            break;
        case EDITOR_CMD_SELECT:
            if (!editor->has_selection)
            {
                editor->anchor = editor->cursor;
                editor->has_selection = true;
            }
            editor->cursor += argument;
            if (abs(editor->cursor - editor->anchor) >= track->cell_count)
            {
                editor->cursor = editor->anchor + (argument > 0 ? 1 : -1) * (track->cell_count - 1);
            }
            break;
        case EDITOR_CMD_SELECT_ALL:
            settle_lap(editor);
            editor->anchor = 0;
            editor->cursor = track->cell_count - 1;
            editor->has_selection = true;
            break;
        case EDITOR_CMD_SELECT_NONE:
            editor->has_selection = false;
            break;
        case EDITOR_CMD_LANE:
            editor->lane = clamp_int(editor->lane + argument, 0, LANE_COUNT - 1);
            break;
        case EDITOR_CMD_RAISE:
            raise_ground(game, argument);
            break;
        case EDITOR_CMD_LEVEL:
            level(game);
            break;
        case EDITOR_CMD_PAINT:
        case EDITOR_CMD_PAINT_ALL:
            paint(game, clamp_int(argument, 0, SURFACE_COUNT - 1), command == EDITOR_CMD_PAINT_ALL);
            break;
        case EDITOR_CMD_BRUSH:
            editor->brush = clamp_int(argument, 0, SURFACE_COUNT - 1);
            say(game, false, "Brush: %s.  Drag on a lane to paint, right drag to clear.",
                surface_name(editor->brush));
            break;
        case EDITOR_CMD_INSERT:
            if (insert_at_cursor(game, 1, NULL, NULL, NULL))
            {
                editor->cursor -= 1; /* stay on the new cell */
            }
            break;
        case EDITOR_CMD_DELETE:
            delete_selection(game, !editor->has_selection);
            break;
        case EDITOR_CMD_BACKSPACE:
            editor->has_selection = false;
            editor->cursor -= 1;
            delete_selection(game, true);
            break;
        case EDITOR_CMD_COPY:
            copy_selection(game, false);
            break;
        case EDITOR_CMD_CUT:
            copy_selection(game, true);
            delete_selection(game, true);
            say(game, false, "Cut %d cell%s.", editor->clip_count, editor->clip_count == 1 ? "" : "s");
            break;
        case EDITOR_CMD_PASTE:
            paste(game);
            break;
        case EDITOR_CMD_PIECE:
            editor->piece = ((editor->piece + argument) % PIECE_COUNT + PIECE_COUNT) % PIECE_COUNT;
            say(game, false, "Piece: %s (%d cells).  P places it at the cursor.",
                pieces[editor->piece].name, (int)strlen(pieces[editor->piece].heights));
            break;
        case EDITOR_CMD_PLACE_PIECE:
            place_piece(game);
            break;
        case EDITOR_CMD_UNDO:
        case EDITOR_CMD_REDO:
            undo_or_redo(game, command == EDITOR_CMD_UNDO);
            break;
        case EDITOR_CMD_JUMP_VIEW:
            editor->jump_view = (editor->jump_view + 1) % EDITOR_JUMPS_COUNT;
            break;
        case EDITOR_CMD_NEXT_PROBLEM:
            next_problem(game);
            center_cursor(editor);
            break;
        case EDITOR_CMD_VENUE:
            begin_edit(editor);
            track->venue = (track->venue + 1) % VENUE_COUNT;
            changed(game);
            background_prepare(game, track->venue);
            say(game, false, "Venue: %s.", tracks_venue(track->venue)->name);
            break;
        case EDITOR_CMD_LAPS:
            begin_edit(editor);
            track->laps = track->laps % LAPS_MAX + 1;
            changed(game);
            say(game, false, "Races on this track run %d lap%s (time trials always %d).",
                track->laps, track->laps == 1 ? "" : "s", TIME_TRIAL_LAPS);
            break;
        case EDITOR_CMD_RENAME:
            editor->renaming = true;
            snprintf(editor->rename_buffer, sizeof(editor->rename_buffer), "%s", track->name);
            break;
        case EDITOR_CMD_SAVE:
            save_track(game, false);
            break;
        case EDITOR_CMD_EXPORT:
        {
            if (game->save.disabled)
            {
                complain(game, "Export is off in this run (it never writes files).");
                break;
            }
            char path[96];
            if (custom_export_c(track, editor->slot, path, (int)sizeof(path)))
            {
                say(game, false, "Exported to %s: paste it into tracks.c.", path);
                audio_play(game, SFX_MENU_CONFIRM, 0.0f);
            }
            else
            {
                complain(game, "Could not write %s.", path);
            }
            break;
        }
        case EDITOR_CMD_CHECK:
            run_check(game);
            break;
        case EDITOR_CMD_PRACTICE:
        case EDITOR_CMD_TIME_TRIAL:
        case EDITOR_CMD_RACE:
        case EDITOR_CMD_WATCH:
            editor_start_ride(game, command, command == EDITOR_CMD_WATCH);
            return;
        case EDITOR_CMD_HELP:
            editor->show_help = !editor->show_help;
            break;
        case EDITOR_CMD_EXIT:
            exit_editor(game);
            return;
        case EDITOR_CMD_COUNT:
        default:
            break;
    }
    if (editor->cursor != cursor_before || command == EDITOR_CMD_SELECT_ALL)
    {
        follow_cursor(editor);
    }
}

/* ========================================================================== */
/* Opening                                                                    */
/* ========================================================================== */

void editor_open(game_t *const game, const int slot)
{
    editor_state_t *const editor = &game->editor;
    editor->slot = clamp_int(slot, 0, CUSTOM_SLOT_COUNT - 1);
    if (!slot_load(game, editor->slot, &editor->track))
    {
        char name[32];
        snprintf(name, sizeof(name), "Track %d", editor->slot + 1);
        custom_make_blank(&editor->track, name);
    }
    editor->undo_count = 0;
    editor->redo_count = 0;
    editor->cursor = 0;
    editor->lane = 1;
    editor->has_selection = false;
    editor->view_target = -320.0f;
    editor->view_x = editor->view_target;
    if (editor->brush == SURFACE_DIRT)
    {
        editor->brush = SURFACE_MUD;
    }
    editor->drag = EDITOR_DRAG_NONE;
    editor->stroke_open = false;
    editor->renaming = false;
    editor->show_help = false;
    editor->check.done = false;
    editor->testing = false;
    editor->revision += 1;
    editor->dirty = false;
    rebuild(game);
    background_prepare(game, editor->track.venue);
    game_set_screen(game, GAME_SCREEN_EDITOR);
    say(game, false, "Slot %d: %s.  Drag the profile to shape the ground; H shows every key.",
        editor->slot + 1, editor->track.name);
}

bool editor_load_for_verify(game_t *const game, const int slot, char *const error,
                            const int error_size)
{
    editor_state_t *const editor = &game->editor;
    editor->slot = slot;
    if (!custom_load(&editor->track, slot, error, error_size))
    {
        return false;
    }
    editor->revision += 1;
    rebuild(game);
    return true;
}

/* ========================================================================== */
/* Fixed step                                                                 */
/* ========================================================================== */

void editor_update(game_t *const game, const float delta_seconds)
{
    editor_state_t *const editor = &game->editor;
    if (editor->message_time > 0.0f)
    {
        editor->message_time -= delta_seconds;
    }
    const float follow = EDITOR_VIEW_FOLLOW_RATE * delta_seconds;
    editor->view_x += (editor->view_target - editor->view_x) * (follow < 1.0f ? follow : 1.0f);
    if (fabsf(editor->view_target - editor->view_x) < 0.25f)
    {
        editor->view_x = editor->view_target;
    }
    /* The preview sits over the middle lane of the profile. */
    game->render.camera_x = editor->view_x + track_lane_depth(1) * DEPTH_SHEAR;
    game->render.camera_lift = EDITOR_PREVIEW_LIFT;
    refresh_jumps(game);
}

/* ========================================================================== */
/* Mouse                                                                      */
/* ========================================================================== */

static bool shift_down(void)
{
    return IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
}

static bool control_down(void)
{
    return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
}

static bool key_hit(const int key)
{
    return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

static bool over_profile(const Vector2 mouse)
{
    return mouse.y >= (float)EDITOR_PROFILE_TOP - 4.0f &&
           mouse.y <= (float)EDITOR_PROFILE_BASE + 4.0f;
}

static bool over_lanes(const Vector2 mouse)
{
    return mouse.y >= (float)EDITOR_LANES_TOP &&
           mouse.y < (float)(EDITOR_LANES_TOP + LANE_COUNT * EDITOR_LANE_HEIGHT);
}

static bool over_overview(const Vector2 mouse)
{
    return mouse.y >= (float)EDITOR_OVERVIEW_TOP &&
           mouse.y <= (float)(EDITOR_OVERVIEW_TOP + EDITOR_OVERVIEW_HEIGHT) &&
           mouse.x >= (float)EDITOR_OVERVIEW_LEFT &&
           mouse.x <= (float)(EDITOR_OVERVIEW_LEFT + EDITOR_OVERVIEW_WIDTH);
}

static bool over_preview(const Vector2 mouse)
{
    return mouse.y >= (float)EDITOR_TOP_BAR_HEIGHT && mouse.y < (float)EDITOR_PANEL_TOP;
}

static int mouse_boundary(const editor_state_t *const editor, const Vector2 mouse)
{
    return (int)floorf((mouse.x + editor->view_x) / CELL_WIDTH + 0.5f);
}

static int mouse_cell(const editor_state_t *const editor, const Vector2 mouse)
{
    return (int)floorf((mouse.x + editor->view_x) / CELL_WIDTH);
}

static int mouse_units(const Vector2 mouse)
{
    const float units = ((float)EDITOR_PROFILE_BASE - mouse.y) / (float)EDITOR_PROFILE_UNIT;
    return clamp_int((int)floorf(units + 0.5f), 0, CUSTOM_MAX_HEIGHT);
}

static int mouse_lane(const Vector2 mouse)
{
    return clamp_int((int)((mouse.y - (float)EDITOR_LANES_TOP) / (float)EDITOR_LANE_HEIGHT), 0,
                     LANE_COUNT - 1);
}

/* Cell (unwrapped) and lane under the mouse in the preview: the lane whose
 * ground passes closest to the pointer. */
static void preview_pick(const game_t *const game, const Vector2 mouse, int *const out_cell,
                         int *const out_lane)
{
    float best = 1.0e9f;
    for (int lane = 0; lane < LANE_COUNT; ++lane)
    {
        const float z = track_lane_depth(lane);
        const float x = mouse.x + game->render.camera_x - z * DEPTH_SHEAR;
        const float ground_y = TRACK_SCREEN_Y + z - track_height_at(&game->track, x) +
                               game->render.camera_lift;
        const float distance = fabsf(mouse.y - ground_y);
        if (distance < best)
        {
            best = distance;
            *out_cell = (int)floorf(x / CELL_WIDTH);
            *out_lane = lane;
        }
    }
}

/* Draws ground from the last stroke point to (boundary, units). */
static void stroke_ground(game_t *const game, const int boundary, const int units)
{
    editor_state_t *const editor = &game->editor;
    const int from = editor->drag_boundary;
    const int span = boundary - from;
    const int steps = abs(span);
    bool any = false;
    for (int step = steps == 0 ? 0 : 1; step <= steps; ++step)
    {
        const float t = steps == 0 ? 1.0f : (float)step / (float)steps;
        const int at = from + (span < 0 ? -step : step);
        const int value = editor->drag == EDITOR_DRAG_LEVEL
                              ? editor->drag_units
                              : (int)floorf((float)editor->drag_units +
                                            (float)(units - editor->drag_units) * t + 0.5f);
        if (get_height(&editor->track, at) != value)
        {
            set_height(&editor->track, at, value);
            any = true;
        }
    }
    editor->drag_boundary = boundary;
    if (editor->drag != EDITOR_DRAG_LEVEL)
    {
        editor->drag_units = units;
    }
    if (any)
    {
        changed(game);
    }
}

static void stroke_paint(game_t *const game, const int cell, const int surface)
{
    editor_state_t *const editor = &game->editor;
    const int from = editor->drag_boundary;
    const int step = cell >= from ? 1 : -1;
    bool any = false;
    for (int at = from;; at += step)
    {
        unsigned char *const target = &editor->track.surfaces[editor->lane][editor_wrap_cell(editor, at)];
        if (*target != (unsigned char)surface)
        {
            *target = (unsigned char)surface;
            any = true;
        }
        if (at == cell)
        {
            break;
        }
    }
    editor->drag_boundary = cell;
    if (any)
    {
        changed(game);
    }
}

static void begin_drag(game_t *const game, const editor_drag_t drag)
{
    editor_state_t *const editor = &game->editor;
    editor->drag = drag;
    if (drag == EDITOR_DRAG_GROUND || drag == EDITOR_DRAG_LEVEL || drag == EDITOR_DRAG_PAINT ||
        drag == EDITOR_DRAG_ERASE)
    {
        begin_edit(editor);
        editor->stroke_open = true;
    }
}

static void handle_mouse(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    const Vector2 mouse = render_window_to_canvas(GetMousePosition());
    editor->mouse = mouse;
    const bool left_pressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const bool right_pressed = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);

    if (editor->show_help && (left_pressed || right_pressed))
    {
        editor->show_help = false;
        return;
    }

    /* ---- Start a drag or click a control -------------------------------- */
    if (editor->drag == EDITOR_DRAG_NONE && (left_pressed || right_pressed))
    {
        int count = 0;
        const editor_button_t *const list = editor_buttons(&count);
        for (int index = 0; index < count && left_pressed; ++index)
        {
            if (CheckCollisionPointRec(mouse, list[index].rect))
            {
                editor_command(game, list[index].command, list[index].argument);
                return;
            }
        }
        if (left_pressed && CheckCollisionPointRec(mouse, EDITOR_NAME_RECT))
        {
            editor_command(game, EDITOR_CMD_RENAME, 0);
            return;
        }
        if (left_pressed && CheckCollisionPointRec(mouse, EDITOR_VENUE_RECT))
        {
            editor_command(game, EDITOR_CMD_VENUE, 0);
            return;
        }
        if (left_pressed && CheckCollisionPointRec(mouse, EDITOR_LAPS_RECT))
        {
            editor_command(game, EDITOR_CMD_LAPS, 0);
            return;
        }

        if (over_overview(mouse) && left_pressed)
        {
            begin_drag(game, EDITOR_DRAG_OVERVIEW);
        }
        else if (over_profile(mouse))
        {
            const int boundary = mouse_boundary(editor, mouse);
            if (shift_down() && left_pressed)
            {
                editor->anchor = boundary;
                editor->cursor = boundary;
                editor->has_selection = true;
                begin_drag(game, EDITOR_DRAG_SELECT);
            }
            else
            {
                editor->has_selection = false;
                editor->cursor = boundary;
                editor->drag_boundary = boundary;
                editor->drag_units = right_pressed ? get_height(&editor->track, boundary)
                                                   : mouse_units(mouse);
                begin_drag(game, right_pressed ? EDITOR_DRAG_LEVEL : EDITOR_DRAG_GROUND);
                stroke_ground(game, boundary, editor->drag_units);
            }
        }
        else if (over_lanes(mouse))
        {
            const int cell = mouse_cell(editor, mouse);
            editor->lane = mouse_lane(mouse);
            if (shift_down() && left_pressed)
            {
                editor->anchor = cell;
                editor->cursor = cell;
                editor->has_selection = true;
                begin_drag(game, EDITOR_DRAG_SELECT);
            }
            else
            {
                editor->has_selection = false;
                editor->cursor = cell;
                editor->drag_boundary = cell;
                begin_drag(game, right_pressed ? EDITOR_DRAG_ERASE : EDITOR_DRAG_PAINT);
                stroke_paint(game, cell, right_pressed ? SURFACE_DIRT : editor->brush);
            }
        }
        else if (over_preview(mouse) && left_pressed)
        {
            int cell = editor->cursor;
            int lane = editor->lane;
            preview_pick(game, mouse, &cell, &lane);
            if (shift_down())
            {
                if (!editor->has_selection)
                {
                    editor->anchor = editor->cursor;
                }
                editor->has_selection = true;
            }
            else
            {
                editor->has_selection = false;
            }
            editor->cursor = cell;
            editor->lane = lane;
        }
    }

    /* ---- Continue the drag ---------------------------------------------- */
    const bool held = IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
    if (editor->drag != EDITOR_DRAG_NONE && held)
    {
        /* Dragging off either end scrolls the view. */
        if (editor->drag != EDITOR_DRAG_OVERVIEW)
        {
            if (mouse.x < EDGE_SCROLL_ZONE)
            {
                editor->view_target -= EDGE_SCROLL_SPEED;
            }
            else if (mouse.x > (float)VIRTUAL_WIDTH - EDGE_SCROLL_ZONE)
            {
                editor->view_target += EDGE_SCROLL_SPEED;
            }
        }
        switch (editor->drag)
        {
            case EDITOR_DRAG_GROUND:
            case EDITOR_DRAG_LEVEL:
            {
                const int boundary = mouse_boundary(editor, mouse);
                stroke_ground(game, boundary, mouse_units(mouse));
                editor->cursor = boundary;
                break;
            }
            case EDITOR_DRAG_PAINT:
            case EDITOR_DRAG_ERASE:
            {
                const int cell = mouse_cell(editor, mouse);
                stroke_paint(game, cell, editor->drag == EDITOR_DRAG_ERASE ? SURFACE_DIRT
                                                                           : editor->brush);
                editor->cursor = cell;
                break;
            }
            case EDITOR_DRAG_SELECT:
            {
                const int cell = over_profile(mouse) ? mouse_boundary(editor, mouse)
                                                     : mouse_cell(editor, mouse);
                if (abs(cell - editor->anchor) < editor->track.cell_count)
                {
                    editor->cursor = cell;
                }
                break;
            }
            case EDITOR_DRAG_OVERVIEW:
            {
                const float fraction = (mouse.x - (float)EDITOR_OVERVIEW_LEFT) /
                                       (float)EDITOR_OVERVIEW_WIDTH;
                const int count = editor->track.cell_count;
                const int cell = clamp_int((int)(fraction * (float)count), 0, count - 1);
                const int lap = floor_div(editor->cursor, count);
                editor_command(game, EDITOR_CMD_MOVE_TO, lap * count + cell);
                /* Jump straight there rather than gliding across the lap. */
                editor->view_target = (float)editor->cursor * CELL_WIDTH -
                                      (float)VIRTUAL_WIDTH * 0.5f;
                editor->view_x = editor->view_target;
                break;
            }
            case EDITOR_DRAG_NONE:
            default:
                break;
        }
    }
    else if (editor->drag != EDITOR_DRAG_NONE)
    {
        close_stroke(editor);
        editor->drag = EDITOR_DRAG_NONE;
    }

    /* ---- Wheel ---------------------------------------------------------- */
    const float wheel = GetMouseWheelMove();
    if (wheel != 0.0f && mouse.y < (float)EDITOR_TOOLBAR_TOP)
    {
        editor->view_target -= wheel * WHEEL_CELLS * CELL_WIDTH;
    }
}

/* ========================================================================== */
/* Keyboard                                                                   */
/* ========================================================================== */

static void handle_rename(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    size_t length = strlen(editor->rename_buffer);
    int character = GetCharPressed();
    while (character > 0)
    {
        if (character >= 32 && character < 127 && length < CUSTOM_NAME_LENGTH)
        {
            editor->rename_buffer[length++] = (char)character;
            editor->rename_buffer[length] = '\0';
        }
        character = GetCharPressed();
    }
    if (key_hit(KEY_BACKSPACE) && length > 0)
    {
        editor->rename_buffer[--length] = '\0';
    }
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER))
    {
        editor->renaming = false;
        if (length > 0 && strcmp(editor->rename_buffer, editor->track.name) != 0)
        {
            begin_edit(editor);
            snprintf(editor->track.name, sizeof(editor->track.name), "%s", editor->rename_buffer);
            changed(game);
            say(game, false, "Renamed to %s.", editor->track.name);
        }
    }
    else if (IsKeyPressed(KEY_ESCAPE))
    {
        editor->renaming = false;
    }
}

static void handle_keys(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    const bool shift = shift_down();
    if (control_down())
    {
        if (key_hit(KEY_Z))
        {
            editor_command(game, shift ? EDITOR_CMD_REDO : EDITOR_CMD_UNDO, 0);
        }
        if (key_hit(KEY_Y))
        {
            editor_command(game, EDITOR_CMD_REDO, 0);
        }
        if (IsKeyPressed(KEY_C))
        {
            editor_command(game, EDITOR_CMD_COPY, 0);
        }
        if (IsKeyPressed(KEY_X))
        {
            editor_command(game, EDITOR_CMD_CUT, 0);
        }
        if (key_hit(KEY_V))
        {
            editor_command(game, EDITOR_CMD_PASTE, 0);
        }
        if (IsKeyPressed(KEY_S))
        {
            editor_command(game, EDITOR_CMD_SAVE, 0);
        }
        if (IsKeyPressed(KEY_E))
        {
            editor_command(game, EDITOR_CMD_EXPORT, 0);
        }
        if (IsKeyPressed(KEY_A))
        {
            editor_command(game, EDITOR_CMD_SELECT_ALL, 0);
        }
        if (key_hit(KEY_LEFT))
        {
            editor_command(game, shift ? EDITOR_CMD_SELECT : EDITOR_CMD_MOVE, -FAST_MOVE_CELLS);
        }
        if (key_hit(KEY_RIGHT))
        {
            editor_command(game, shift ? EDITOR_CMD_SELECT : EDITOR_CMD_MOVE, FAST_MOVE_CELLS);
        }
        return;
    }

    const editor_command_t move = shift ? EDITOR_CMD_SELECT : EDITOR_CMD_MOVE;
    if (key_hit(KEY_LEFT) || key_hit(KEY_A))
    {
        editor_command(game, move, -1);
    }
    if (key_hit(KEY_RIGHT) || key_hit(KEY_D))
    {
        editor_command(game, move, 1);
    }
    if (IsKeyPressed(KEY_HOME))
    {
        settle_lap(editor);
        editor_command(game, EDITOR_CMD_MOVE_TO, 0);
    }
    if (IsKeyPressed(KEY_END))
    {
        settle_lap(editor);
        editor_command(game, EDITOR_CMD_MOVE_TO, editor->track.cell_count - 1);
    }
    if (key_hit(KEY_UP) || key_hit(KEY_W))
    {
        editor_command(game, EDITOR_CMD_LANE, -1);
    }
    if (key_hit(KEY_DOWN) || key_hit(KEY_S))
    {
        editor_command(game, EDITOR_CMD_LANE, 1);
    }
    if (key_hit(KEY_R))
    {
        editor_command(game, EDITOR_CMD_RAISE, 1);
    }
    if (key_hit(KEY_F))
    {
        editor_command(game, EDITOR_CMD_RAISE, -1);
    }
    static const int surface_keys[SURFACE_COUNT] = { KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR,
                                                     KEY_FIVE };
    for (int surface = 0; surface < SURFACE_COUNT; ++surface)
    {
        if (IsKeyPressed(surface_keys[surface]))
        {
            editor_command(game, shift ? EDITOR_CMD_PAINT_ALL : EDITOR_CMD_PAINT, surface);
        }
    }
    if (IsKeyPressed(KEY_G))
    {
        editor_command(game, EDITOR_CMD_LEVEL, 0);
    }
    if (key_hit(KEY_INSERT) || key_hit(KEY_I))
    {
        editor_command(game, EDITOR_CMD_INSERT, 0);
    }
    if (key_hit(KEY_DELETE))
    {
        editor_command(game, EDITOR_CMD_DELETE, 0);
    }
    if (key_hit(KEY_BACKSPACE))
    {
        editor_command(game, EDITOR_CMD_BACKSPACE, 0);
    }
    if (IsKeyPressed(KEY_Q))
    {
        editor_command(game, EDITOR_CMD_PIECE, -1);
    }
    if (IsKeyPressed(KEY_E))
    {
        editor_command(game, EDITOR_CMD_PIECE, 1);
    }
    if (IsKeyPressed(KEY_P))
    {
        editor_command(game, EDITOR_CMD_PLACE_PIECE, 0);
    }
    if (IsKeyPressed(KEY_J))
    {
        editor_command(game, EDITOR_CMD_JUMP_VIEW, 0);
    }
    if (IsKeyPressed(KEY_N))
    {
        editor_command(game, EDITOR_CMD_NEXT_PROBLEM, 0);
    }
    if (IsKeyPressed(KEY_V))
    {
        editor_command(game, EDITOR_CMD_VENUE, 0);
    }
    if (IsKeyPressed(KEY_L))
    {
        editor_command(game, EDITOR_CMD_LAPS, 0);
    }
    if (IsKeyPressed(KEY_F2))
    {
        editor_command(game, EDITOR_CMD_RENAME, 0);
        while (GetCharPressed() > 0)
        {
        }
    }
    if (IsKeyPressed(KEY_C))
    {
        editor_command(game, EDITOR_CMD_CHECK, 0);
    }
    if (IsKeyPressed(KEY_H))
    {
        editor_command(game, EDITOR_CMD_HELP, 0);
    }
    if (IsKeyPressed(KEY_F5))
    {
        editor_command(game, EDITOR_CMD_PRACTICE, 0);
    }
    else if (IsKeyPressed(KEY_F6))
    {
        editor_command(game, EDITOR_CMD_TIME_TRIAL, 0);
    }
    else if (IsKeyPressed(KEY_F7))
    {
        editor_command(game, EDITOR_CMD_RACE, 0);
    }
    else if (IsKeyPressed(KEY_F8))
    {
        editor_command(game, EDITOR_CMD_WATCH, 0);
    }
    else if (IsKeyPressed(KEY_ESCAPE))
    {
        if (editor->show_help)
        {
            editor->show_help = false;
        }
        else if (editor->has_selection)
        {
            editor->has_selection = false;
        }
        else
        {
            editor_command(game, EDITOR_CMD_EXIT, 0);
        }
    }
}

static void ride_slot(game_t *game, int slot);
static bool pad_hit(int button);

/* Raw keys on the slot list (once per frame, so a press never counts in
 * two fixed steps). */
static void handle_slot_keys(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    const int slot = editor->slot_cursor;
    if (!editor->slot_used[slot])
    {
        return;
    }
    if (editor->slot_mode == EDITOR_SLOTS_BROWSE &&
        (IsKeyPressed(KEY_R) || pad_hit(GAMEPAD_BUTTON_RIGHT_FACE_UP)))
    {
        audio_play(game, SFX_MENU_CONFIRM, 0.0f);
        ride_slot(game, slot);
    }
    else if (editor->slot_mode == EDITOR_SLOTS_BROWSE && IsKeyPressed(KEY_DELETE))
    {
        audio_play(game, SFX_MENU_MOVE, 0.0f);
        editor->slot_mode = EDITOR_SLOTS_CONFIRM_CLEAR;
    }
    else if (editor->slot_mode == EDITOR_SLOTS_CONFIRM_CLEAR && IsKeyPressed(KEY_DELETE))
    {
        slot_clear(game, slot);
        audio_play(game, SFX_CRASH, 0.0f);
        editor->slot_mode = EDITOR_SLOTS_BROWSE;
    }
}

/* A pad can move, shape, paint, ride and leave (the mouse and keyboard
 * do everything else). */
static bool pad_hit(const int button)
{
    return IsGamepadAvailable(0) && IsGamepadButtonPressed(0, button);
}

static void handle_pad(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    if (pad_hit(GAMEPAD_BUTTON_LEFT_FACE_LEFT))
    {
        editor_command(game, EDITOR_CMD_MOVE, -1);
    }
    if (pad_hit(GAMEPAD_BUTTON_LEFT_FACE_RIGHT))
    {
        editor_command(game, EDITOR_CMD_MOVE, 1);
    }
    if (pad_hit(GAMEPAD_BUTTON_LEFT_FACE_UP))
    {
        editor_command(game, EDITOR_CMD_LANE, -1);
    }
    if (pad_hit(GAMEPAD_BUTTON_LEFT_FACE_DOWN))
    {
        editor_command(game, EDITOR_CMD_LANE, 1);
    }
    if (pad_hit(GAMEPAD_BUTTON_RIGHT_FACE_DOWN))
    {
        editor_command(game, EDITOR_CMD_RAISE, 1);
    }
    if (pad_hit(GAMEPAD_BUTTON_RIGHT_FACE_LEFT))
    {
        editor_command(game, EDITOR_CMD_RAISE, -1);
    }
    if (pad_hit(GAMEPAD_BUTTON_RIGHT_FACE_UP))
    {
        editor_command(game, EDITOR_CMD_PAINT, editor->brush);
    }
    if (pad_hit(GAMEPAD_BUTTON_LEFT_TRIGGER_1) || pad_hit(GAMEPAD_BUTTON_RIGHT_TRIGGER_1))
    {
        const int step = pad_hit(GAMEPAD_BUTTON_LEFT_TRIGGER_1) ? -1 : 1;
        editor_command(game, EDITOR_CMD_BRUSH,
                       (editor->brush + step + SURFACE_COUNT) % SURFACE_COUNT);
    }
    if (pad_hit(GAMEPAD_BUTTON_MIDDLE_RIGHT))
    {
        editor_command(game, EDITOR_CMD_PRACTICE, 0);
    }
    else if (pad_hit(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT))
    {
        editor_command(game, EDITOR_CMD_EXIT, 0);
    }
}

void editor_handle_input(game_t *const game)
{
    if (game->headless)
    {
        return;
    }
    if (game->screen == GAME_SCREEN_EDITOR_SLOTS)
    {
        handle_slot_keys(game);
        return;
    }
    if (game->screen != GAME_SCREEN_EDITOR)
    {
        return;
    }
    if (game->editor.renaming)
    {
        handle_rename(game);
        return;
    }
    handle_mouse(game);
    if (game->screen == GAME_SCREEN_EDITOR && game->editor.drag == EDITOR_DRAG_NONE)
    {
        handle_keys(game);
    }
    if (game->screen == GAME_SCREEN_EDITOR && game->editor.drag == EDITOR_DRAG_NONE)
    {
        handle_pad(game);
    }
}

/* ========================================================================== */
/* Slot list                                                                  */
/* ========================================================================== */

void editor_open_slots(game_t *const game)
{
    editor_state_t *const editor = &game->editor;
    read_slots(game);
    editor->slot_mode = EDITOR_SLOTS_BROWSE;
    editor->slot_cursor = clamp_int(editor->slot_cursor, 0, CUSTOM_SLOT_COUNT - 1);
    background_prepare(game, 0);
    game_set_screen(game, GAME_SCREEN_EDITOR_SLOTS);
}

static void ride_slot(game_t *const game, const int slot)
{
    editor_state_t *const editor = &game->editor;
    if (!slot_load(game, slot, &editor->track))
    {
        return;
    }
    editor->slot = slot;
    editor->revision += 1;
    editor->dirty = false;
    rebuild(game);
    editor->testing = true;
    editor->return_to_slots = true;
    game->race.autopilot = false;
    game_start_time_trial(game, TRACK_CUSTOM);
}

void editor_new_track(game_t *const game, const int slot, const int template_index)
{
    custom_track_t *const fresh = &game->editor.slot_tracks[slot];
    if (template_index <= 0)
    {
        char name[32];
        snprintf(name, sizeof(name), "Track %d", slot + 1);
        custom_make_blank(fresh, name);
    }
    else
    {
        custom_from_builtin(fresh, template_index - 1);
    }
    slot_save(game, slot, fresh);
    editor_open(game, slot);
}

void editor_update_slots(game_t *const game, const float delta_seconds)
{
    (void)delta_seconds;
    editor_state_t *const editor = &game->editor;
    const int slot = editor->slot_cursor;
    switch (editor->slot_mode)
    {
        case EDITOR_SLOTS_BROWSE:
            if (input_pressed(game, INPUT_BUTTON_LEFT) || input_pressed(game, INPUT_BUTTON_RIGHT))
            {
                const int step = input_pressed(game, INPUT_BUTTON_LEFT) ? -1 : 1;
                editor->slot_cursor = (slot + step + CUSTOM_SLOT_COUNT) % CUSTOM_SLOT_COUNT;
                audio_play(game, SFX_MENU_MOVE, 0.0f);
            }
            if (input_pressed(game, INPUT_BUTTON_UP) || input_pressed(game, INPUT_BUTTON_DOWN))
            {
                editor->slot_cursor = (slot + CUSTOM_SLOT_COUNT / 2) % CUSTOM_SLOT_COUNT;
                audio_play(game, SFX_MENU_MOVE, 0.0f);
            }
            if (input_pressed(game, INPUT_BUTTON_CONFIRM))
            {
                audio_play(game, SFX_MENU_CONFIRM, 0.0f);
                if (editor->slot_used[slot])
                {
                    editor_open(game, slot);
                }
                else
                {
                    editor->slot_mode = EDITOR_SLOTS_NEW;
                    editor->new_cursor = 0;
                }
            }
            else if (input_pressed(game, INPUT_BUTTON_BACK))
            {
                audio_play(game, SFX_MENU_BACK, 0.0f);
                game_return_to_title(game);
            }
            break;

        case EDITOR_SLOTS_NEW:
            if (input_pressed(game, INPUT_BUTTON_UP) || input_pressed(game, INPUT_BUTTON_DOWN))
            {
                const int step = input_pressed(game, INPUT_BUTTON_UP) ? -1 : 1;
                editor->new_cursor = (editor->new_cursor + step + TRACK_COUNT + 1) % (TRACK_COUNT + 1);
                audio_play(game, SFX_MENU_MOVE, 0.0f);
            }
            if (input_pressed(game, INPUT_BUTTON_CONFIRM))
            {
                audio_play(game, SFX_MENU_CONFIRM, 0.0f);
                editor_new_track(game, slot, editor->new_cursor);
            }
            else if (input_pressed(game, INPUT_BUTTON_BACK))
            {
                audio_play(game, SFX_MENU_BACK, 0.0f);
                editor->slot_mode = EDITOR_SLOTS_BROWSE;
            }
            break;

        case EDITOR_SLOTS_CONFIRM_CLEAR:
        default:
            if (input_pressed(game, INPUT_BUTTON_CONFIRM))
            {
                slot_clear(game, slot);
                audio_play(game, SFX_CRASH, 0.0f);
                editor->slot_mode = EDITOR_SLOTS_BROWSE;
            }
            else if (input_pressed(game, INPUT_BUTTON_BACK))
            {
                audio_play(game, SFX_MENU_BACK, 0.0f);
                editor->slot_mode = EDITOR_SLOTS_BROWSE;
            }
            break;
    }
}
