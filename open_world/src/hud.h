/*
 * hud.h
 * ----------------------------------------------------------------------------
 * The heads-up display, drawn in UI units (UI_HEIGHT tall, as wide as the
 * window's aspect allows; see render_ui_scale).
 *
 *   top left       district name as you enter one, notices
 *   top center     mission timer, banners (MISSION PASSED ...)
 *   top right      money, clock, police heat
 *   center         crosshair, hit markers, damage direction arcs, prompts
 *   bottom left    minimap (rotates with the camera, GPS route to the
 *                  objective), health and armor
 *   bottom center  objective line, dialogue, subtitles
 *   bottom right   weapon and ammo, or speed and damage when driving
 *
 * Other systems talk to the HUD through the small "say something" calls
 * below; it keeps its own timers.
 * ----------------------------------------------------------------------------
 */

#ifndef HUD_H
#define HUD_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"

#define HUD_MAX_NOTICES   4
#define HUD_DAMAGE_ARCS   4
#define MINIMAP_SIZE      210

typedef struct hud_notice_s
{
    char  text[96];
    Color color;
    float timer;
} hud_notice_t;

typedef struct hud_state_s
{
    hud_notice_t    notices[HUD_MAX_NOTICES];
    char            banner_title[32];
    char            banner_text[96];
    Color           banner_color;
    float           banner_timer;
    char            subtitle[192];
    float           subtitle_timer;
    float           hit_marker_timer;
    bool            hit_marker_kill;
    bool            hit_marker_head;
    float           damage_angle[HUD_DAMAGE_ARCS];
    float           damage_timer[HUD_DAMAGE_ARCS];
    int             damage_next;
    int             money_shown;
    int             money_delta;
    float           money_timer;
    char            district_text[48];
    float           district_timer;
    int             particle_count;
    RenderTexture2D minimap;
    bool            minimap_ready;
} hud_state_t;

void hud_init(game_t *game);
void hud_shutdown(game_t *game);
void hud_reset(game_t *game);
void hud_update(game_t *game, float delta_seconds);
void hud_draw(game_t *game);

void hud_notify(game_t *game, const char *text, Color color);
void hud_banner(game_t *game, const char *title, const char *text, Color color);
void hud_subtitle(game_t *game, const char *text, float seconds);
void hud_hit_marker(game_t *game, bool kill, bool headshot);
void hud_damage_from(game_t *game, Vector3 source);

/* Draws the city map in world XZ units (call inside BeginMode2D).  Used by
 * the minimap and the full map screen. */
void hud_draw_map(const game_t *game, float pixels_per_meter, bool detailed);

/* GPS: road route from `from` to `to` drawn as a line (inside BeginMode2D). */
void hud_draw_route(const game_t *game, Vector3 from, Vector3 to, float width, Color color);

/* Draws text with the shared HUD style (default font, shadow). */
void hud_text(const char *text, float x, float y, float size, Color color);
void hud_text_centered(const char *text, float center_x, float y, float size, Color color);
void hud_text_right(const char *text, float right_x, float y, float size, Color color);

/* Button hint text for the current device ("E" or "Y" ...). */
const char *hud_key_interact(const game_t *game);

#endif /* HUD_H */
