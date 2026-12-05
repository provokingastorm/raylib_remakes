#include "view.h"

#include <stdio.h>

const Rectangle end_turn_button = { 936, 670, 256, 34 };
const Rectangle muster_button = { 936, 606, 256, 36 };
const Rectangle hold_button = { 936, 599, 123, 39 };
const Rectangle capture_button = { 1069, 599, 123, 39 };
const Rectangle maps_button = { 934, 35, 108, 35 };
const Rectangle guide_button = { 1050, 35, 89, 35 };
const Rectangle mute_button = { 1147, 35, 61, 35 };
const Rectangle close_menu_button = { 923, 177, 35, 32 };

static const Color background = { 15, 23, 26, 255 };
static const Color panel = { 22, 33, 38, 255 };
static const Color rim = { 52, 70, 72, 255 };
static const Color ink = { 239, 231, 205, 255 };
static const Color dim = { 152, 173, 170, 255 };
static const Color gold = { 238, 197, 114, 255 };
static const Color navy = { 24, 35, 43, 255 };
static const Color factions[] = { { 102, 217, 207, 255 }, { 245, 130, 96, 255 },
                                  { 213, 195, 142, 255 } };

Rectangle unit_choice(int index)
{
    return (Rectangle){ 936, (float)(410 + 42 * index), 256, 36 };
}

Rectangle map_choice(int index)
{
    return (Rectangle){ 306, (float)(306 + 111 * index), 628, 93 };
}

static void label(const char *text, int x, int y, int size, Color color)
{
    DrawTextEx(GetFontDefault(), text, (Vector2){ (float)x, (float)y }, (float)size,
               size < 16 ? 1.0f : 1.3f, color);
}

static void center_label(const char *text, int x, int y, int size, Color color)
{
    float width = MeasureTextEx(GetFontDefault(), text, (float)size, size < 16 ? 1.0f : 1.3f).x;
    label(text, x - (int)(width / 2), y, size, color);
}

static void paint_box(Rectangle area, Color fill, Color outline)
{
    DrawRectangleRec(area, fill);
    DrawRectangleLinesEx(area, 1, outline);
}

static void button(Rectangle area, const char *text, const view_state *view, bool enabled,
                   bool accented)
{
    Color fill = accented ? (Color){ 40, 79, 75, 255 } : panel;
    Color outline = accented ? factions[alder] : rim;
    if (enabled && CheckCollisionPointRec(view->pointer, area)) fill = ColorBrightness(fill, .25f);
    paint_box(area, enabled ? fill : background, enabled ? outline : rim);
    center_label(text, (int)(area.x + area.width / 2), (int)(area.y + (area.height - 15) / 2),
                 15, enabled ? ink : dim);
}

static Vector2 cell_position(const battle *game, int cell)
{
    int width = game->scenario->width;
    return (Vector2){ (float)(map_x + cell % width * cell_size),
                      (float)(map_y + cell / width * cell_size) };
}

int cell_at_pointer(const battle *game, Vector2 pointer)
{
    float x = pointer.x - map_x;
    float y = pointer.y - map_y;
    if (x < 0 || y < 0 || x >= game->scenario->width * cell_size ||
        y >= game->scenario->height * cell_size) return no_cell;
    return (int)(y / cell_size) * game->scenario->width + (int)(x / cell_size);
}

static unsigned int detail(unsigned int seed)
{
    seed = (seed ^ (seed >> 16)) * 0x45d9f3bu;
    seed = (seed ^ (seed >> 16)) * 0x45d9f3bu;
    return seed ^ (seed >> 16);
}

static void tree(int x, int y)
{
    DrawRectangle(x - 9, y + 9, 22, 5, (Color){ 32, 64, 53, 255 });
    DrawRectangle(x - 2, y + 3, 4, 12, (Color){ 107, 93, 58, 255 });
    DrawRectangle(x - 9, y - 4, 18, 14, (Color){ 25, 65, 57, 255 });
    DrawRectangle(x - 6, y - 9, 12, 17, (Color){ 42, 91, 69, 255 });
    DrawRectangle(x - 3, y - 13, 6, 9, (Color){ 58, 110, 77, 255 });
    DrawRectangle(x - 9, y + 1, 7, 3, (Color){ 58, 110, 77, 255 });
}

static void rock(int x, int y, int size)
{
    DrawTriangle((Vector2){ (float)x, (float)(y - size) },
                 (Vector2){ (float)(x - size), (float)y },
                 (Vector2){ (float)(x + size), (float)y }, (Color){ 95, 110, 110, 255 });
    DrawTriangle((Vector2){ (float)x, (float)(y - size) },
                 (Vector2){ (float)(x - size), (float)y },
                 (Vector2){ (float)(x + 2), (float)y }, (Color){ 136, 140, 128, 255 });
    DrawRectangle(x - size, y, size * 2, 3, (Color){ 58, 75, 72, 255 });
}

static bool road_connection(const battle *game, int cell, int direction)
{
    int adjacent = cell_neighbor(game, cell, direction);
    if (adjacent == no_cell) return false;
    const tile *next = &game->tiles[adjacent];
    return next->terrain == road || next->terrain == bridge || next->site == keep;
}

static void draw_terrain(const battle *game, int cell, int x, int y)
{
    terrain_kind kind = game->tiles[cell].terrain;
    static const Color ground[] = {
        { 74, 111, 73, 255 }, { 55, 95, 69, 255 }, { 84, 101, 83, 255 },
        { 79, 112, 73, 255 }, { 37, 83, 105, 255 }, { 37, 83, 105, 255 }
    };
    Color base = ground[kind];
    int jitter = (int)(detail((unsigned int)cell + 10u) % 11u) - 5;
    base.r = (unsigned char)(base.r + jitter);
    base.g = (unsigned char)(base.g + jitter);
    base.b = (unsigned char)(base.b + jitter);
    DrawRectangle(x, y, cell_size, cell_size, base);
    bool water = kind == river || kind == bridge;
    for (unsigned int i = 0; i < 9; ++i) {
        unsigned int seed = detail((unsigned int)cell * 113u + i * 31u + 51u);
        int dx = 4 + (int)(seed % 43u);
        int dy = 3 + (int)((seed >> 8) % 46u);
        DrawRectangle(x + dx, y + dy, water ? 5 : 3, water ? 1 : 2,
                      ColorBrightness(base, i % 2 ? .12f : -.10f));
    }
    if (kind == forest) {
        tree(x + 13, y + 17);
        tree(x + 40, y + 22);
        tree(x + 23, y + 37);
        tree(x + 43, y + 40);
    } else if (kind == ridge) {
        rock(x + 22, y + 28, 15);
        rock(x + 39, y + 41, 12);
        rock(x + 12, y + 45, 6);
    } else if (kind == road) {
        bool connected = false;
        for (int direction = 0; direction < 4; ++direction) {
            if (!road_connection(game, cell, direction)) continue;
            connected = true;
            int dx = direction == 1 ? 27 : (direction == 3 ? 0 : 19);
            int dy = direction == 2 ? 27 : (direction == 0 ? 0 : 19);
            bool horizontal = direction % 2 != 0;
            DrawRectangle(x + dx, y + dy, horizontal ? 27 : 16, horizontal ? 16 : 27,
                          (Color){ 135, 128, 83, 255 });
        }
        if (connected) DrawRectangle(x + 19, y + 19, 16, 16, (Color){ 135, 128, 83, 255 });
        DrawRectangle(x + 20, y + 24, 4, 2, (Color){ 159, 146, 98, 255 });
        DrawRectangle(x + 30, y + 29, 3, 2, (Color){ 99, 107, 74, 255 });
    } else if (kind == bridge) {
        bool horizontal = road_connection(game, cell, 1) || road_connection(game, cell, 3);
        DrawRectangle(x + (horizontal ? 0 : 13), y + (horizontal ? 13 : 0),
                      horizontal ? 54 : 28, horizontal ? 28 : 54, (Color){ 68, 59, 51, 255 });
        for (int i = 0; i < 9; ++i) {
            int offset = 6 * i;
            DrawRectangle(x + (horizontal ? offset : 16), y + (horizontal ? 16 : offset),
                          horizontal ? 5 : 22, horizontal ? 22 : 5,
                          i % 2 ? (Color){ 145, 122, 79, 255 } : (Color){ 165, 139, 90, 255 });
        }
    }
    DrawRectangleLines(x, y, cell_size, cell_size, Fade(navy, .29f));
}

static void pennant(int x, int y, Color color)
{
    DrawRectangle(x, y, 2, 15, ink);
    DrawRectangle(x + 2, y, 11, 6, color);
    DrawRectangle(x + 2, y + 6, 7, 3, color);
}

static void meter(int x, int y, int width, int height, int current, int maximum, Color color)
{
    DrawRectangle(x, y, width, height, navy);
    DrawRectangle(x, y, width * current / maximum, height, color);
}

static void draw_site(const battle *game, int cell, int x, int y)
{
    const tile *ground = &game->tiles[cell];
    if (ground->site == empty_site) return;
    Color color = factions[ground->owner];
    if (ground->site == village) {
        DrawRectangle(x + 9, y + 14, 36, 31, (Color){ 107, 103, 67, 255 });
        DrawRectangle(x + 13, y + 23, 23, 16, (Color){ 186, 166, 111, 255 });
        DrawRectangle(x + 11, y + 20, 27, 7, ColorBrightness(color, -.27f));
        DrawRectangle(x + 16, y + 17, 17, 5, color);
        DrawRectangle(x + 20, y + 30, 6, 9, navy);
        pennant(x + 36, y + 10, color);
    } else {
        DrawRectangle(x + 6, y + 13, 42, 34, (Color){ 48, 64, 57, 255 });
        DrawRectangle(x + 8, y + 19, 38, 21, (Color){ 144, 151, 140, 255 });
        DrawRectangle(x + 8, y + 15, 9, 11, ink);
        DrawRectangle(x + 37, y + 15, 9, 11, ink);
        DrawRectangle(x + 19, y + 15, 16, 19, (Color){ 170, 176, 155, 255 });
        DrawRectangle(x + 18, y + 19, 18, 4, color);
        DrawRectangle(x + 23, y + 30, 9, 10, navy);
        pennant(x + 26, y + 4, color);
        meter(x + 7, y + 46, 40, 4, game->keep_hp[ground->owner], game->rules->keep_hp, color);
    }
}

static void draw_troop(const unit *troop, const unit_rule *rule, int x, int y, bool ghost)
{
    Color color = factions[troop->owner];
    if (ghost) color = Fade(color, .67f);
    else if (!troop->ready) color = ColorBrightness(color, -.31f);
    Color shadow = ghost ? Fade(navy, .7f) : navy;
    Color highlight = ghost ? Fade(ink, .74f) : ink;
    DrawEllipse(x + 27, y + 40, 17, 5, Fade(navy, .6f));
    if (troop->kind == outrider) {
        DrawRectangle(x + 10, y + 27, 29, 12, shadow);
        DrawRectangle(x + 11, y + 25, 26, 10, (Color){ 156, 111, 77, 255 });
        DrawRectangle(x + 35, y + 19, 8, 12, (Color){ 171, 126, 92, 255 });
        DrawRectangle(x + 37, y + 16, 4, 6, shadow);
        DrawRectangle(x + 14, y + 35, 4, 7, highlight);
        DrawRectangle(x + 33, y + 35, 4, 7, highlight);
        DrawRectangle(x + 15, y + 27, 13, 8, color);
        DrawRectangle(x + 29, y + 9, 2, 25, highlight);
        DrawRectangle(x + 29, y + 8, 3, 7, color);
    } else if (troop->kind == ballista) {
        DrawRectangle(x + 14, y + 24, 26, 14, (Color){ 133, 92, 71, 255 });
        DrawRectangle(x + 14, y + 24, 26, 4, color);
        DrawRectangle(x + 25, y + 13, 4, 22, highlight);
        DrawRectangle(x + 15, y + 17, 24, 3, color);
        DrawRectangle(x + 13, y + 20, 4, 7, color);
        DrawRectangle(x + 37, y + 20, 4, 7, color);
        DrawRectangle(x + 13, y + 32, 7, 9, shadow);
        DrawRectangle(x + 34, y + 32, 7, 9, shadow);
        DrawRectangle(x + 15, y + 35, 3, 3, highlight);
        DrawRectangle(x + 36, y + 35, 3, 3, highlight);
    }
    if (troop->kind != ballista) {
        int rider_y = troop->kind == outrider ? y - 7 : y;
        DrawRectangle(x + 19, rider_y + 21, 15, 13, shadow);
        DrawRectangle(x + 21, rider_y + 21, 11, 11, color);
        DrawRectangle(x + 21, rider_y + 13, 11, 9, shadow);
        DrawRectangle(x + 22, rider_y + 12, 9, 5, highlight);
        DrawRectangle(x + 24, rider_y + 17, 5, 4, (Color){ 217, 170, 126, 255 });
        if (troop->kind != outrider) {
            DrawRectangle(x + 19, y + 33, 6, 6, shadow);
            DrawRectangle(x + 29, y + 33, 6, 6, shadow);
        }
        if (troop->kind == warden) {
            DrawRectangle(x + 36, y + 13, 3, 18, highlight);
            DrawRectangle(x + 34, y + 26, 8, 2, gold);
            DrawRectangle(x + 14, y + 22, 10, 12, shadow);
            DrawRectangle(x + 15, y + 23, 8, 9, color);
            DrawRectangle(x + 18, y + 24, 2, 6, highlight);
        } else if (troop->kind == longbow) {
            DrawRectangle(x + 21, y + 10, 10, 5, color);
            DrawRectangle(x + 36, y + 13, 3, 19, gold);
            DrawRectangle(x + 34, y + 13, 3, 2, gold);
            DrawRectangle(x + 34, y + 30, 3, 2, gold);
            DrawRectangle(x + 34, y + 16, 1, 14, highlight);
        }
    }
    if (!ghost) {
        meter(x + 9, y + 44, 36, 4, troop->hp, rule->hp, factions[troop->owner]);
        if (troop->ready && troop->owner == alder) DrawRectangle(x + 8, y + 7, 5, 5, color);
    }
}

static void edge(Vector2 p, Color color)
{
    DrawRectangleLinesEx((Rectangle){ p.x + 2, p.y + 2, cell_size - 4, cell_size - 4 },
                         2, color);
}

static Vector2 mid_cell(const battle *game, int cell)
{
    Vector2 p = cell_position(game, cell);
    return (Vector2){ p.x + cell_size / 2, p.y + cell_size / 2 };
}

static void draw_route(const battle *game, const view_state *view, int destination)
{
    int path[max_cells];
    const unit *troop = &game->units[view->selected];
    int length = trace_movement(&view->reach, troop->cell, destination, path);
    for (int i = 1; i < length; ++i) {
        Vector2 from = mid_cell(game, path[i - 1]);
        Vector2 to = mid_cell(game, path[i]);
        DrawLineEx(from, to, 3, Fade(factions[alder], .82f));
        DrawRectangle((int)to.x - 3, (int)to.y - 3, 6, 6, factions[alder]);
    }
}

static void draw_tactical_marks(const battle *game, const view_state *view)
{
    for (int cell = 0; cell < game->scenario->cell_count; ++cell) {
        Vector2 p = cell_position(game, cell);
        Rectangle inset = { p.x + 2, p.y + 2, cell_size - 4, cell_size - 4 };
        if (view->mode == choose_move || view->mode == choose_action) {
            int origin = game->units[view->selected].cell;
            bool stop = can_stop(game, view->selected, &view->reach, cell);
            if (stop && view->mode == choose_move) {
                DrawRectangleRec(inset, Fade(factions[alder], .23f));
                DrawRectangle((int)p.x + 25, (int)p.y + 25, 4, 4, Fade(factions[alder], .7f));
            }
            if (cell == origin) edge(p, factions[alder]);
            if (view->mode == choose_action && cell == view->destination) {
                DrawRectangleRec(inset, Fade(factions[alder], .32f));
                edge(p, factions[alder]);
            }
            if (can_target(game, view->selected, view->destination, cell)) {
                DrawRectangleRec(inset, Fade(factions[ember], .20f));
                edge(p, factions[ember]);
                DrawRectangle((int)p.x + 23, (int)p.y + 3, 8, 5, factions[ember]);
            }
        }
        if (view->mode == muster && view->purchase >= 0 &&
            can_recruit(game, (unit_kind)view->purchase, cell)) {
            DrawRectangleRec(inset, Fade(gold, .24f));
            edge(p, gold);
            center_label("+", (int)p.x + 27, (int)p.y + 14, 24, gold);
        }
    }
    if (view->mode == choose_move && can_stop(game, view->selected, &view->reach, view->hover_cell)) {
        draw_route(game, view, view->hover_cell);
    }
    if (view->mode == choose_action) draw_route(game, view, view->destination);
}

static void draw_battlefield(const battle *game, const view_state *view)
{
    int width = game->scenario->width * cell_size;
    int height = game->scenario->height * cell_size;
    paint_box((Rectangle){ map_x - 3, map_y - 3, (float)(width + 6), (float)(height + 6) },
              navy, rim);
    for (int x = 0; x < game->scenario->width; ++x) {
        char column[] = { (char)('A' + x), '\0' };
        center_label(column, map_x + x * cell_size + cell_size / 2, map_y - 22, 13, dim);
    }
    for (int y = 0; y < game->scenario->height; ++y) {
        center_label(TextFormat("%d", y + 1), map_x - 17, map_y + y * cell_size + 20, 13, dim);
    }
    for (int cell = 0; cell < game->scenario->cell_count; ++cell) {
        Vector2 p = cell_position(game, cell);
        draw_terrain(game, cell, (int)p.x, (int)p.y);
        draw_site(game, cell, (int)p.x, (int)p.y);
    }
    draw_tactical_marks(game, view);

    const battle_event *event = &game->event;
    bool effect = view->effect_time < view->effect_duration;
    float travel = effect ? view->effect_time / .068f : 0;
    int step = (int)travel;
    bool moving = effect && event->path_length > 1 && step < event->path_length - 1;
    for (int i = 0; i < max_units; ++i) {
        const unit *troop = &game->units[i];
        if (!troop->hp) continue;
        Vector2 p = cell_position(game, troop->cell);
        if (moving && troop->cell == event->to) {
            Vector2 from = cell_position(game, event->path[step]);
            Vector2 to = cell_position(game, event->path[step + 1]);
            p.x = from.x + (to.x - from.x) * (travel - (float)step);
            p.y = from.y + (to.y - from.y) * (travel - (float)step);
        }
        draw_troop(troop, &game->rules->unit[troop->kind], (int)p.x, (int)p.y, false);
    }
    if (view->mode == choose_action && view->destination != game->units[view->selected].cell) {
        const unit *troop = &game->units[view->selected];
        Vector2 p = cell_position(game, view->destination);
        draw_troop(troop, &game->rules->unit[troop->kind], (int)p.x, (int)p.y, true);
    }
    if (view->hover_cell != no_cell) edge(cell_position(game, view->hover_cell), Fade(ink, .91f));
    if (!effect || !cell_valid(game, event->to)) return;
    edge(cell_position(game, event->to), factions[event->owner]);
    if (!moving && event->kind == attack) {
        Vector2 target = mid_cell(game, event->target);
        Vector2 from = mid_cell(game, event->to);
        DrawLineEx(from, target, 3, Fade(gold, .7f));
        edge(cell_position(game, event->target), gold);
        center_label(TextFormat("-%d", event->damage), (int)target.x, (int)target.y - 24, 21, ink);
        if (event->counter) {
            center_label(TextFormat("-%d", event->counter), (int)from.x, (int)from.y - 24, 18,
                         factions[ember]);
        }
    }
}

static void draw_header(const battle *game, const view_state *view)
{
    DrawRectangle(0, 0, screen_width, 88, panel);
    DrawLine(32, 87, 1208, 87, rim);
    paint_box((Rectangle){ 32, 26, 44, 44 }, navy, rim);
    pennant(47, 36, gold);
    DrawRectangle(43, 55, 18, 3, gold);
    label("BRIAR MARCH", 91, 24, 32, ink);
    label(game->scenario->name, 93, 60, 16, dim);
    button(maps_button, "Maps [F2]", view, true, false);
    button(guide_button, "Guide [H]", view, true, false);
    button(mute_button, view->muted ? "Muted" : "Sound", view, true, false);
}

static void draw_side_card(const battle *game, side owner, int y)
{
    paint_box((Rectangle){ 936, (float)y, 256, 66 }, background, rim);
    DrawRectangle(936, y, 3, 66, factions[owner]);
    label(side_name(owner), 948, y + 8, 19, factions[owner]);
    label(TextFormat("%d gold  +%d", game->gold[owner], battle_income(game, owner)),
          948, y + 33, 14, gold);
    label(TextFormat("KEEP %d", game->keep_hp[owner]), 1093, y + 12, 13, ink);
    meter(1093, y + 35, 85, 5, game->keep_hp[owner], game->rules->keep_hp, factions[owner]);
}

static void draw_piece_details(const battle *game, int index, int y)
{
    const unit *troop = &game->units[index];
    const unit_rule *rule = &game->rules->unit[troop->kind];
    label(TextFormat("%s %s", side_name(troop->owner), rule->name), 936, y, 20,
          factions[troop->owner]);
    label(TextFormat("HP  %d / %d", troop->hp, rule->hp), 936, y + 29, 14, ink);
    meter(1051, y + 33, 140, 5, troop->hp, rule->hp, factions[troop->owner]);
    label(TextFormat("MOVE %d    RANGE %d-%d", rule->move, rule->min_range, rule->max_range),
          936, y + 51, 14, dim);
    if (rule->can_capture) label("Can capture villages", 936, y + 72, 14, dim);
    if (!rule->mobile_fire) label("Must stand still to fire", 936, y + 72, 14, dim);
}

static void draw_inspection(const battle *game, const view_state *view)
{
    const tile *ground = &game->tiles[view->focus];
    const terrain_rule *terrain = &game->rules->terrain[ground->terrain];
    int width = game->scenario->width;
    label(TextFormat("%c%d  /  %s", 'A' + view->focus % width, view->focus / width + 1,
                     terrain->name), 936, 376, 19, ink);
    label(TextFormat("COVER %d%%", terrain->cover), 936, 403, 14, dim);
    if (ground->site == village) {
        label(TextFormat("%s village", side_name(ground->owner)), 936, 428, 16,
              factions[ground->owner]);
    }
    if (ground->site == keep) {
        label(TextFormat("%s Keep", side_name(ground->owner)), 936, 428, 19,
              factions[ground->owner]);
    }
    int index = game->occupants[view->focus];
    if (index != no_unit) draw_piece_details(game, index, 464);
    else {
        label("Destroy the enemy keep.", 936, 478, 17, ink);
        label("Villages provide gold and healing.", 936, 507, 14, dim);
    }
    bool active = game->active == alder && game->winner == neutral;
    button(muster_button, game->recruited && active ? "Recruited this turn" : "Recruit at keep [B]",
           view, active, false);
}

static void draw_orders(const battle *game, const view_state *view)
{
    draw_piece_details(game, view->selected, 376);
    if (view->mode == choose_move) {
        label("Pick a highlighted destination.", 936, 491, 14, ink);
        label("Select your own tile to stay put.", 936, 514, 14, dim);
    } else {
        label("Choose an action", 936, 494, 16, ink);
        label("Select an outlined enemy to strike.", 936, 519, 14, dim);
        bool claiming = can_capture(game, view->selected, view->destination);
        button(hold_button, "Hold [Enter]", view, true, false);
        button(capture_button, "Claim [C]", view, claiming, claiming);
    }
    combat result = forecast_combat(game, view->selected, view->destination, view->hover_cell);
    if (result.damage) {
        label(TextFormat("HIT %d     COUNTER %d", result.damage, result.counter),
              936, 554, 16, factions[ember]);
    }
}

static bool available_recruit(const battle *game, unit_kind kind)
{
    int home = game->scenario->keeps[alder];
    for (int d = 0; d < 4; ++d) {
        if (can_recruit(game, kind, cell_neighbor(game, home, d))) return true;
    }
    return false;
}

static void draw_muster(const battle *game, const view_state *view)
{
    label("Recruit at Alder Keep", 936, 376, 20, ink);
    for (int i = 0; i < unit_kind_count; ++i) {
        Rectangle area = unit_choice(i);
        bool enabled = available_recruit(game, (unit_kind)i);
        const unit_rule *rule = &game->rules->unit[i];
        button(area, TextFormat("%d   %s  /  %d gold", i + 1, rule->name, rule->cost), view,
               enabled, view->purchase == i);
    }
    if (game->recruited) label("One recruit per turn.", 936, 593, 15, dim);
    else if (view->purchase < 0) label("Pick a unit to see deployable tiles.", 936, 593, 14, dim);
    else if (available_recruit(game, (unit_kind)view->purchase)) {
        label("Deploy on a highlighted square.", 936, 593, 14, gold);
        label("Recruits act next turn.", 936, 616, 14, dim);
    } else label("Needs gold and a free adjacent tile.", 936, 593, 14, dim);
}

static void draw_sidebar(const battle *game, const view_state *view)
{
    paint_box((Rectangle){ panel_x, map_y, panel_width, 594 }, panel, rim);
    label(TextFormat("ROUND %02d", game->round), 936, 142, 18, ink);
    label(game->active == alder ? "YOUR TURN" : "EMBER TURN", 1070, 143, 15,
          factions[game->active]);
    draw_side_card(game, alder, 177);
    draw_side_card(game, ember, 252);
    DrawLine(936, 335, 1192, 335, rim);
    label(view->mode == muster ? "GARRISON" : (view->mode == inspect ? "INSPECT" : "FIELD ORDERS"),
          936, 350, 13, gold);
    if (view->mode == muster) draw_muster(game, view);
    else if (view->mode == inspect) draw_inspection(game, view);
    else draw_orders(game, view);
    DrawLine(936, 651, 1192, 651, rim);
    bool can_pass = game->active == alder && game->winner == neutral;
    const char *turn_text = game->winner != neutral ? "Battle resolved" :
                            (can_pass ? "End turn [Space]" : "Ember is moving...");
    button(end_turn_button, turn_text, view, can_pass, can_pass);
}

static void draw_dispatch(const battle *game)
{
    paint_box((Rectangle){ 32, 739, 1176, 49 }, panel, rim);
    DrawRectangle(32, 739, 4, 49, factions[game->active]);
    label(game->event.sequence ? game->event.text : "Alder begins the march.",
          48, 756, 17, ink);
    int ready = ready_count(game, game->active);
    label(TextFormat("%d %s ready", ready, ready == 1 ? "unit" : "units"), 1070, 757, 15,
          factions[game->active]);
    label("Arrows / click to inspect     Enter to select     Right click / Esc to go back",
          32, 798, 13, dim);
}

static void draw_overlay(const scenario *maps, const view_state *view)
{
    DrawRectangle(0, 88, screen_width, screen_height - 88, Fade(background, .86f));
    paint_box((Rectangle){ 282, 156, 696, 490 }, panel, gold);
    button(close_menu_button, "X", view, true, false);
    if (view->menu == map_menu) {
        label("Skirmish maps", 306, 181, 28, ink);
        label("Choose a battlefield to start a new match.", 306, 228, 18, dim);
        static const char *map_notes[] = {
            "Two crossings split the orchard road.",
            "Ridges overlook the central villages and wetland."
        };
        for (int i = 0; i < campaign_maps; ++i) {
            Rectangle area = map_choice(i);
            bool hover = CheckCollisionPointRec(view->pointer, area);
            paint_box(area, hover ? (Color){ 37, 65, 65, 255 } : background,
                      view->current_map == i ? factions[alder] : rim);
            label(TextFormat("%s  [%d]", maps[i].name, i + 1), 323, (int)area.y + 15, 22, ink);
            label(map_notes[i], 324, (int)area.y + 52, 16, dim);
        }
        label("Esc closes this menu.", 307, 598, 15, dim);
        return;
    }
    label("Field guide", 306, 181, 28, ink);
    label("Destroy Ember Keep to win.", 306, 233, 23, gold);
    const char *headings[] = { "Move & strike", "Claim villages", "Reinforce", "Pass the turn" };
    const char *lines[] = {
        "Select a ready unit, choose a tile, then hold or select an enemy.",
        "Wardens and Outriders can claim villages for income and healing.",
        "Select Alder Keep and deploy a recruit on a free adjacent square.",
        "End your turn with Space. New recruits act on your next turn."
    };
    for (int i = 0; i < 4; ++i) {
        int y = 280 + i * 72;
        label(headings[i], 306, y, 18, ink);
        label(lines[i], 306, y + 26, 16, dim);
    }
    label("Attacks can draw a counter if the defender survives and is in range.", 306, 588, 16, dim);
}

void draw_game(const battle *game, const scenario *maps, const view_state *view)
{
    ClearBackground(background);
    draw_header(game, view);
    draw_battlefield(game, view);
    draw_sidebar(game, view);
    draw_dispatch(game);
    if (game->winner != neutral && view->effect_time >= view->effect_duration) {
        paint_box((Rectangle){ 211, 344, 505, 142 }, panel, factions[game->winner]);
        center_label(game->winner == alder ? "ALDER VICTORY" : "EMBER VICTORY", 463, 369, 34,
                     factions[game->winner]);
        center_label("Choose Maps [F2] to play another skirmish.", 463, 431, 17, ink);
    }
    if (view->menu != no_overlay) draw_overlay(maps, view);
}
