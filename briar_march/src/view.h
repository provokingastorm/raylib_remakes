#ifndef BRIAR_MARCH_VIEW_H
#define BRIAR_MARCH_VIEW_H

#include "battle.h"
#include "raylib.h"

enum {
    screen_width = 1240, screen_height = 820, cell_size = 54,
    map_x = 32, map_y = 124, panel_x = 920, panel_width = 288
};

typedef enum { inspect, choose_move, choose_action, muster } input_mode;
typedef enum { no_overlay, field_guide, map_menu } overlay;

typedef struct {
    input_mode mode;
    overlay menu;
    movement reach;
    int selected, destination, purchase, focus, hover_cell, current_map;
    bool keyboard, muted;
    Vector2 pointer;
    float effect_time, effect_duration;
} view_state;

extern const Rectangle end_turn_button, muster_button, hold_button, capture_button;
extern const Rectangle guide_button, maps_button, close_menu_button, mute_button;

Rectangle map_choice(int index);
Rectangle unit_choice(int index);
int cell_at_pointer(const battle *game, Vector2 pointer);
void draw_game(const battle *game, const scenario *maps, const view_state *view);

#endif
