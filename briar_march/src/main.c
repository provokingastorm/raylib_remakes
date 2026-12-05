#include "ai.h"
#include "view.h"
#include "petelib_synth.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    rules catalog;
    scenario maps[campaign_maps];
    battle match;
    commander opponent;
    view_state view;
    Sound sounds[event_count];
    bool audio_ready;
} session;

static bool load_data(session *app, const char *directory, char *error, size_t size)
{
    static const char *map_files[] = { "alder_ford.txt", "heathwatch.txt" };
    char path[1024];
    if (strlen(directory) + 32 >= sizeof path) {
        snprintf(error, size, "Data directory path is too long.");
        return false;
    }
    snprintf(path, sizeof path, "%s/rules.txt", directory);
    if (!load_rules(&app->catalog, path, error, size)) return false;
    for (int i = 0; i < campaign_maps; ++i) {
        snprintf(path, sizeof path, "%s/%s", directory, map_files[i]);
        if (!load_scenario(&app->maps[i], &app->catalog, path, error, size)) return false;
    }
    return true;
}

static void init_sound(session *app)
{
    static const pl_synth_voice_t voices[event_count] = {
        [hold] = { .oscillator = PL_SYNTH_OSCILLATOR_SINE, .frequency_start = 170,
                   .frequency_end = 96, .duration = .10f, .volume = .24f, .attack = .008f },
        [attack] = { .oscillator = PL_SYNTH_OSCILLATOR_NOISE, .duration = .21f, .volume = .32f,
                     .attack = .004f, .lowpass = 2000 },
        [capture] = { .oscillator = PL_SYNTH_OSCILLATOR_TRIANGLE, .frequency_start = 392,
                      .duration = .32f, .volume = .28f, .attack = .025f, .arp_count = 3,
                      .arp_step_seconds = .072f, .arp_ratios = { 1, 1.25f, 1.5f } },
        [recruit] = { .oscillator = PL_SYNTH_OSCILLATOR_TRIANGLE, .frequency_start = 294,
                      .duration = .25f, .volume = .23f, .attack = .015f, .arp_count = 2,
                      .arp_step_seconds = .09f, .arp_ratios = { 1, 1.5f } },
        [turn_change] = { .oscillator = PL_SYNTH_OSCILLATOR_SINE, .frequency_start = 330,
                          .duration = .32f, .volume = .24f, .attack = .02f, .arp_count = 2,
                          .arp_step_seconds = .11f, .arp_ratios = { 1, 1.33f } }
    };
    InitAudioDevice();
    app->audio_ready = IsAudioDeviceReady();
    if (!app->audio_ready) return;
    enum { sample_rate = 22050, sample_count = sample_rate / 3 };
    float buffer[sample_count];
    for (int i = 0; i < event_count; ++i) {
        memset(buffer, 0, sizeof buffer);
        pl_synth_render_voice(buffer, sample_count, 0, &voices[i], sample_rate, false);
        Wave wave = pl_synth_make_wave(buffer, sample_count, sample_rate);
        if (IsWaveValid(wave)) {
            app->sounds[i] = LoadSoundFromWave(wave);
            UnloadWave(wave);
        }
    }
}

static void close_sound(const session *app)
{
    if (!app->audio_ready) return;
    for (int i = 0; i < event_count; ++i) {
        if (IsSoundValid(app->sounds[i])) UnloadSound(app->sounds[i]);
    }
    CloseAudioDevice();
}

static void clear_selection(view_state *view)
{
    view->mode = inspect;
    view->selected = no_unit;
    view->destination = no_cell;
    view->purchase = -1;
}

static void start_match(session *app, int map_index)
{
    battle_start(&app->match, &app->catalog, &app->maps[map_index]);
    commander_init(&app->opponent, &app->match);
    view_state *view = &app->view;
    view->current_map = map_index;
    view->focus = app->match.scenario->keeps[alder];
    view->hover_cell = no_cell;
    view->effect_time = view->effect_duration = 0;
    view->menu = no_overlay;
    clear_selection(view);
}

static void show_event(session *app)
{
    view_state *view = &app->view;
    const battle_event *event = &app->match.event;
    float movement_time = event->path_length > 1 ? .068f * (event->path_length - 1) : 0.0f;
    static const float aftermath[event_count] = { .12f, .50f, .53f, .36f, .32f };
    view->effect_duration = movement_time + aftermath[event->kind];
    view->effect_time = 0;
    if (!view->muted && IsSoundValid(app->sounds[event->kind])) PlaySound(app->sounds[event->kind]);
}

static void submit(session *app, order command)
{
    if (!issue_order(&app->match, command)) return;
    clear_selection(&app->view);
    app->view.focus = command.destination;
}

static bool clicked(Vector2 pointer, Rectangle rectangle)
{
    return IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(pointer, rectangle);
}

static bool handle_overlay(session *app)
{
    view_state *view = &app->view;
    Vector2 pointer = view->pointer;
    if (IsKeyPressed(KEY_H) || clicked(pointer, guide_button)) {
        view->menu = view->menu == field_guide ? no_overlay : field_guide;
        return true;
    }
    if (IsKeyPressed(KEY_F2) || clicked(pointer, maps_button)) {
        view->menu = view->menu == map_menu ? no_overlay : map_menu;
        return true;
    }
    if (view->menu == no_overlay) return false;
    if (IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) ||
        clicked(pointer, close_menu_button)) view->menu = no_overlay;
    if (view->menu == map_menu) {
        for (int i = 0; i < campaign_maps; ++i) {
            if (clicked(pointer, map_choice(i)) || IsKeyPressed(KEY_ONE + i)) {
                start_match(app, i);
                return true;
            }
        }
    }
    return true;
}

static void update_cursor(const battle *game, view_state *view, Vector2 pointer)
{
    view->pointer = pointer;
    static const int directions[] = { KEY_UP, KEY_RIGHT, KEY_DOWN, KEY_LEFT };
    for (int i = 0; i < 4; ++i) {
        if (!IsKeyPressed(directions[i])) continue;
        int next = cell_neighbor(game, view->focus, i);
        if (next != no_cell) view->focus = next;
        view->keyboard = true;
    }
    if (GetMouseDelta().x || GetMouseDelta().y || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        view->keyboard = false;
    }
    view->hover_cell = view->keyboard ? view->focus : cell_at_pointer(game, pointer);
    if (view->hover_cell != no_cell) view->focus = view->hover_cell;
}

static void select_troop(const battle *game, view_state *view, int actor)
{
    view->mode = choose_move;
    view->selected = actor;
    view->destination = game->units[actor].cell;
    find_movement(game, actor, &view->reach);
}

static void cancel_selection(const battle *game, view_state *view)
{
    if (view->mode == choose_action) {
        view->mode = choose_move;
        view->destination = game->units[view->selected].cell;
    } else if (view->mode == muster && view->purchase >= 0) view->purchase = -1;
    else clear_selection(view);
}

static void handle_recruitment(session *app, int cell)
{
    view_state *view = &app->view;
    for (int i = 0; i < unit_kind_count; ++i) {
        if (clicked(view->pointer, unit_choice(i)) || IsKeyPressed(KEY_ONE + i)) {
            view->purchase = i;
            return;
        }
    }
    if (view->purchase >= 0 && cell != no_cell) {
        submit(app, (order){ recruit, view->purchase, cell, no_cell });
    }
}

static void handle_field_order(session *app, int cell, bool confirm)
{
    battle *game = &app->match;
    view_state *view = &app->view;
    int actor = view->selected;
    int from = view->mode == choose_action ? view->destination : game->units[actor].cell;
    if (can_target(game, actor, from, cell)) {
        submit(app, (order){ attack, actor, from, cell });
        return;
    }
    if (view->mode == choose_action) {
        if (clicked(view->pointer, capture_button) || IsKeyPressed(KEY_C)) {
            submit(app, (order){ capture, actor, from, no_cell });
            return;
        }
        if (clicked(view->pointer, hold_button) || (confirm && (cell == from || cell == no_cell))) {
            submit(app, (order){ hold, actor, from, no_cell });
            return;
        }
    }
    if (can_stop(game, actor, &view->reach, cell)) {
        view->mode = choose_action;
        view->destination = cell;
        return;
    }
    if (cell == no_cell) return;
    int occupant = game->occupants[cell];
    if (occupant != no_unit && game->units[occupant].owner == alder && game->units[occupant].ready) {
        select_troop(game, view, occupant);
    }
}

static void handle_input(session *app)
{
    battle *game = &app->match;
    view_state *view = &app->view;
    if (IsKeyPressed(KEY_M) || clicked(view->pointer, mute_button)) view->muted = !view->muted;
    if (handle_overlay(app)) return;
    if (game->winner != neutral || game->active != alder ||
        view->effect_time < view->effect_duration) return;
    if (IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        cancel_selection(game, view);
        return;
    }
    if (IsKeyPressed(KEY_SPACE) || clicked(view->pointer, end_turn_button)) {
        clear_selection(view);
        end_turn(game);
        return;
    }
    bool confirm = IsKeyPressed(KEY_ENTER);
    int cell = no_cell;
    if (confirm) cell = view->focus;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) cell = cell_at_pointer(game, view->pointer);
    if (IsKeyPressed(KEY_B) || (view->mode == inspect && clicked(view->pointer, muster_button)) ||
        cell == game->scenario->keeps[alder]) {
        clear_selection(view);
        view->mode = muster;
        view->focus = game->scenario->keeps[alder];
        return;
    }
    if (view->mode == muster) {
        handle_recruitment(app, cell);
    } else if (view->mode != inspect) {
        handle_field_order(app, cell, confirm);
    } else if (cell != no_cell) {
        int occupant = game->occupants[cell];
        if (occupant != no_unit && game->units[occupant].owner == alder && game->units[occupant].ready) {
            select_troop(game, view, occupant);
        }
    }
}

static Rectangle canvas_bounds(void)
{
    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    float scale = width / screen_width;
    if (height / screen_height < scale) scale = height / screen_height;
    float canvas_width = scale * screen_width;
    float canvas_height = scale * screen_height;
    return (Rectangle){ (width - canvas_width) / 2, (height - canvas_height) / 2,
                        canvas_width, canvas_height };
}

int main(int argc, char **argv)
{
    session *app = calloc(1, sizeof *app);
    if (!app) {
        fputs("Could not allocate game session.\n", stderr);
        return EXIT_FAILURE;
    }
    char default_directory[1024], error[1152];
    const char *directory = GetApplicationDirectory();
    int length = snprintf(default_directory, sizeof default_directory, "%sdata", directory);
    if (argc > 1) directory = argv[1];
    else if (length >= 0 && (size_t)length < sizeof default_directory) directory = default_directory;
    else directory = "";
    if (!load_data(app, directory, error, sizeof error)) {
        fprintf(stderr, "%s\n", error);
        free(app);
        return EXIT_FAILURE;
    }
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(screen_width, screen_height, "Briar March");
    if (!IsWindowReady()) {
        free(app);
        return EXIT_FAILURE;
    }
    SetWindowMinSize(744, 492);
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    RenderTexture2D canvas = LoadRenderTexture(screen_width, screen_height);
    if (!IsRenderTextureValid(canvas)) {
        CloseWindow();
        free(app);
        return EXIT_FAILURE;
    }
    SetTextureFilter(canvas.texture, TEXTURE_FILTER_BILINEAR);
    init_sound(app);
    start_match(app, 0);
    while (!WindowShouldClose()) {
        Rectangle bounds = canvas_bounds();
        Vector2 pointer = GetMousePosition();
        pointer.x = (pointer.x - bounds.x) * screen_width / bounds.width;
        pointer.y = (pointer.y - bounds.y) * screen_height / bounds.height;
        update_cursor(&app->match, &app->view, pointer);
        float dt = GetFrameTime();
        app->view.effect_time += dt < .05f ? dt : .05f;
        unsigned int previous = app->match.event.sequence;
        handle_input(app);
        if (app->view.menu == no_overlay && app->view.effect_time >= app->view.effect_duration &&
            previous == app->match.event.sequence) commander_step(&app->opponent);
        if (previous != app->match.event.sequence && app->match.event.sequence) show_event(app);

        BeginTextureMode(canvas);
        draw_game(&app->match, app->maps, &app->view);
        EndTextureMode();
        BeginDrawing();
        ClearBackground((Color){ 11, 16, 19, 255 });
        DrawTexturePro(canvas.texture, (Rectangle){ 0, 0, screen_width, -screen_height },
                       bounds, (Vector2){ 0, 0 }, 0, WHITE);
        EndDrawing();
    }
    close_sound(app);
    UnloadRenderTexture(canvas);
    CloseWindow();
    free(app);
    return EXIT_SUCCESS;
}
