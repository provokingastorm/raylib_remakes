/*
 * render.c
 * ----------------------------------------------------------------------------
 * Everything is basic raylib shapes: the player is a circle, grunts are
 * triangles, elites squares, cowards hexagons, grenades small circles.
 * ----------------------------------------------------------------------------
 */

#include "render.h"

#include <math.h>
#include <stdio.h>

#include "ai_plugin.h"
#include "raymath.h"
#include "world.h"

#define COLOR_BACKGROUND (Color){24, 26, 33, 255}
#define COLOR_GRID (Color){34, 37, 46, 255}
#define COLOR_PANEL (Color){16, 17, 22, 255}
#define COLOR_TEXT (Color){210, 214, 222, 255}
#define COLOR_DIM (Color){110, 114, 124, 255}
#define COLOR_OFF (Color){70, 72, 80, 255}
#define COLOR_ACTIVE (Color){255, 214, 80, 255}
#define COLOR_COOLDOWN (Color){110, 170, 255, 255}

#define PANEL_FONT 16
#define PANEL_LINE 19

/* ========================================================================== */
/* Shapes                                                                     */
/* ========================================================================== */

static int kind_sides(entity_kind_t kind)
{
    switch (kind)
    {
    case ENTITY_ELITE:
        return 4;
    case ENTITY_COWARD:
        return 6;
    default:
        return 3;
    }
}

static Color kind_color(entity_kind_t kind)
{
    switch (kind)
    {
    case ENTITY_ELITE:
        return (Color){220, 80, 110, 255};
    case ENTITY_COWARD:
        return (Color){110, 200, 120, 255};
    default:
        return (Color){240, 150, 60, 255};
    }
}

static const char *tag_name(unsigned int tags)
{
    if ((tags & TAG_COMBAT) != 0u)
    {
        return "COMBAT";
    }
    if ((tags & TAG_ALERT) != 0u)
    {
        return "ALERT";
    }
    return "IDLE";
}

static Color tag_color(unsigned int tags)
{
    if ((tags & TAG_COMBAT) != 0u)
    {
        return (Color){235, 90, 80, 255};
    }
    if ((tags & TAG_ALERT) != 0u)
    {
        return (Color){240, 200, 70, 255};
    }
    return (Color){120, 170, 120, 255};
}

static void draw_text_centered(const char *text, Vector2 center, int size, Color color)
{
    const int width = MeasureText(text, size);
    DrawText(text, (int)(center.x - (float)width * 0.5f), (int)center.y, size, color);
}

/* The running leaf (or the whole path with F1) under the shape. */
static void draw_agent_label(game_t *game, const entity_t *agent)
{
    const pl_behavior_tree_t *tree = &game->ai->tree;
    int path[PL_BEHAVIOR_MAX_DEPTH];
    const int length = pl_behavior_actor_get_active_path(&agent->brain, path, PL_BEHAVIOR_MAX_DEPTH);
    if (length <= 0)
    {
        return;
    }
    char text[160] = {0};
    if (game->show_paths)
    {
        int used = 0;
        for (int step = 1; step < length && used < (int)sizeof(text) - 1; ++step)
        {
            used += snprintf(text + used, sizeof(text) - (size_t)used, "%s%s",
                             step > 1 ? " > " : "", pl_behavior_get_node_name(tree, path[step]));
        }
    }
    else
    {
        snprintf(text, sizeof(text), "%s", pl_behavior_get_node_name(tree, path[length - 1]));
    }
    const Vector2 at = {agent->position.x, agent->position.y + agent->radius + 10.0f};
    draw_text_centered(text, at, 10, COLOR_DIM);
}

static void draw_agent(game_t *game, const entity_t *agent, bool is_selected)
{
    const Vector2 center = agent->position;
    const int sides = kind_sides(agent->kind);
    /* Squares look best flat-on with a separate facing tick. */
    const float rotation = agent->facing_degrees + (sides == 4 ? 45.0f : 0.0f);
    Color fill = kind_color(agent->kind);
    if (agent->hurt_flash > 0.0f)
    {
        fill = WHITE;
    }

    if (is_selected)
    {
        DrawCircleLinesV(center, SIGHT_RADIUS, Fade(COLOR_ACTIVE, 0.25f));
        DrawCircleV(center, agent->radius + 7.0f, Fade(COLOR_ACTIVE, 0.25f));
        if (agent->kind == ENTITY_ELITE)
        {
            DrawRing(center, GRENADE_MIN_RANGE, GRENADE_MAX_RANGE, 0.0f, 360.0f, 64,
                     Fade((Color){220, 80, 110, 255}, 0.06f));
        }
    }

    DrawPoly(center, sides, agent->radius, rotation, fill);
    DrawPolyLinesEx(center, sides, agent->radius, rotation, 2.0f,
                    tag_color(agent->brain.active_tags));

    const float facing = agent->facing_degrees * DEG2RAD;
    const Vector2 nose = {center.x + cosf(facing) * (agent->radius + 6.0f),
                          center.y + sinf(facing) * (agent->radius + 6.0f)};
    DrawLineEx(center, nose, 2.0f, RAYWHITE);

    /* Health bar. */
    const float bar_width = 30.0f;
    const Rectangle bar = {center.x - bar_width * 0.5f, center.y - agent->radius - 10.0f,
                           bar_width, 4.0f};
    DrawRectangleRec(bar, (Color){50, 50, 56, 255});
    DrawRectangleRec((Rectangle){bar.x, bar.y, bar.width * agent->health / AGENT_MAX_HEALTH,
                                 bar.height},
                     agent->health < FLEE_HEALTH ? RED : GREEN);

    if (agent->speech != NULL)
    {
        const Vector2 at = {center.x, center.y - agent->radius - 26.0f};
        draw_text_centered(agent->speech, at, 12, RAYWHITE);
    }
    draw_agent_label(game, agent);
}

static void draw_grenade(const entity_t *grenade)
{
    if (!grenade->has_exploded)
    {
        const float t = Clamp(grenade->flight_timer / GRENADE_FLIGHT_SECONDS, 0.0f, 1.0f);
        const float height = sinf(t * PI) * 50.0f;
        DrawCircleV(grenade->throw_to, GRENADE_BLAST_RADIUS, Fade(RED, 0.08f));
        DrawCircleV(grenade->position, grenade->radius * 0.8f, Fade(BLACK, 0.5f));
        DrawCircleV((Vector2){grenade->position.x, grenade->position.y - height}, grenade->radius,
                    (Color){90, 110, 70, 255});
        return;
    }
    const float t = grenade->blast_timer / GRENADE_BLAST_SECONDS;
    DrawCircleV(grenade->position, GRENADE_BLAST_RADIUS * (0.4f + 0.6f * t),
                Fade(ORANGE, 0.6f * (1.0f - t)));
    DrawCircleLinesV(grenade->position, GRENADE_BLAST_RADIUS, Fade(YELLOW, 1.0f - t));
}

static void draw_arena(game_t *game)
{
    DrawRectangle(0, 0, ARENA_WIDTH, SCREEN_HEIGHT, COLOR_BACKGROUND);
    for (int x = 0; x < ARENA_WIDTH; x += 40)
    {
        DrawLine(x, 0, x, SCREEN_HEIGHT, COLOR_GRID);
    }
    for (int y = 0; y < SCREEN_HEIGHT; y += 40)
    {
        DrawLine(0, y, ARENA_WIDTH, y, COLOR_GRID);
    }

    if (game->noise_ring_timer > 0.0f)
    {
        const float t = 1.0f - game->noise_ring_timer / 0.6f;
        DrawCircleLinesV(game->noise_ring_position, NOISE_RADIUS * t, Fade(SKYBLUE, 1.0f - t));
    }

    const entity_t *selected = game_get_entity(game, game->selected);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *entity = &game->entities[index];
        if (entity_is_agent(entity))
        {
            draw_agent(game, entity, entity == selected);
        }
    }
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *entity = &game->entities[index];
        if (entity->is_alive && entity->kind == ENTITY_GRENADE)
        {
            draw_grenade(entity);
        }
    }

    const entity_t *player = game_get_player(game);
    if (player != NULL)
    {
        const Color color = game->player_hit_flash > 0.0f ? RED : (Color){80, 150, 255, 255};
        DrawCircleV(player->position, player->radius, color);
        DrawCircleLinesV(player->position, player->radius + 3.0f, RAYWHITE);
    }

    DrawText(TextFormat("hits taken: %d", game->player_hits), 10, 10, 18, RAYWHITE);
    if (game->is_paused)
    {
        draw_text_centered("PAUSED", (Vector2){ARENA_WIDTH * 0.5f, 20.0f}, 24, COLOR_ACTIVE);
    }
}

/* ========================================================================== */
/* Tree panel                                                                 */
/* ========================================================================== */

static const char *type_label(const pl_behavior_node_t *node)
{
    switch (node->type)
    {
    case PL_BEHAVIOR_NODE_PRIORITY:
        return "PRIORITY";
    case PL_BEHAVIOR_NODE_SEQUENCE:
        return "SEQUENCE";
    case PL_BEHAVIOR_NODE_SEQUENCE_LOOP:
        return "LOOP";
    case PL_BEHAVIOR_NODE_RANDOM:
        return "RANDOM";
    case PL_BEHAVIOR_NODE_ONE_OFF_RANDOM:
        return "ONE-OFF";
    case PL_BEHAVIOR_NODE_IMPULSE:
        return "IMPULSE";
    default:
        return NULL;
    }
}

/* One line per node, children indented; impulses show their target. */
static int draw_tree_node(const pl_behavior_tree_t *tree, const pl_behavior_actor_t *brain,
                          int node_index, int depth, int y)
{
    const pl_behavior_node_t *node = &tree->nodes[node_index];
    const pl_behavior_node_state_t *state = &brain->node_states[node_index];
    const pl_behavior_node_config_t *config = &node->config;
    const int x = PANEL_X + 16 + depth * 18;

    const bool is_active = pl_behavior_actor_is_node_active(brain, node_index);
    const bool is_enabled = pl_behavior_style_is_enabled(brain->style, node_index);
    const bool is_tag_blocked =
        config->tag_mask != 0u && (config->tag_mask & brain->active_tags) == 0u;
    const float cooldown_left =
        (!state->is_active && state->has_run && config->cooldown_seconds > 0.0f)
            ? config->cooldown_seconds - (brain->time_seconds - state->last_exit_time_seconds)
            : 0.0f;

    Color color = COLOR_TEXT;
    char suffix[64] = {0};
    if (!is_enabled)
    {
        color = COLOR_OFF;
        snprintf(suffix, sizeof(suffix), "  [style: off]");
    }
    else if (is_active)
    {
        color = COLOR_ACTIVE;
        if (state->run_time_seconds > 0.0f)
        {
            snprintf(suffix, sizeof(suffix), "  %.1fs", (double)state->run_time_seconds);
        }
    }
    else if (cooldown_left > 0.0f)
    {
        color = COLOR_COOLDOWN;
        snprintf(suffix, sizeof(suffix), "  cooldown %.1fs", (double)cooldown_left);
    }
    else if (is_tag_blocked)
    {
        color = COLOR_DIM;
    }

    if (is_active)
    {
        DrawRectangle(PANEL_X + 6, y - 2, PANEL_WIDTH - 12, PANEL_LINE, Fade(COLOR_ACTIVE, 0.10f));
    }

    const char *type = type_label(node);
    const char *name = config->name != NULL ? config->name : "?";
    const char *marker = (config->flags & PL_BEHAVIOR_FLAG_NON_INTERRUPTIBLE) != 0u ? " (!)" : "";
    if (node->type == PL_BEHAVIOR_NODE_IMPULSE)
    {
        DrawText(TextFormat("%s -> %s%s", name,
                            pl_behavior_get_node_name(tree, node->impulse_target), suffix),
                 x, y, PANEL_FONT, color);
    }
    else if (type != NULL)
    {
        DrawText(TextFormat("%s  [%s]%s", name, type, suffix), x, y, PANEL_FONT, color);
    }
    else
    {
        DrawText(TextFormat("%s%s%s", name, marker, suffix), x, y, PANEL_FONT, color);
    }
    y += PANEL_LINE;

    for (int slot = 0; slot < node->child_count; ++slot)
    {
        y = draw_tree_node(tree, brain, node->children[slot], depth + 1, y);
    }
    return y;
}

static void draw_controls(int y)
{
    static const char *const lines[] = {
        "WASD / arrows   move (blue circle)",
        "Left click      hurt agent (HURT stimulus)",
        "Space           whistle (NOISE stimulus)",
        "Right click/Tab select agent for this panel",
        "1 / 2 / 3       spawn grunt / elite / coward",
        "F1 paths   P pause   R reset",
    };
    for (int index = 0; index < (int)(sizeof(lines) / sizeof(lines[0])); ++index)
    {
        DrawText(lines[index], PANEL_X + 16, y + index * 17, 14, COLOR_DIM);
    }
}

static void draw_panel(game_t *game)
{
    DrawRectangle(PANEL_X, 0, PANEL_WIDTH, SCREEN_HEIGHT, COLOR_PANEL);
    DrawLine(PANEL_X, 0, PANEL_X, SCREEN_HEIGHT, COLOR_GRID);

    const entity_t *agent = game_get_entity(game, game->selected);
    const ai_api_t *api =
        (const ai_api_t *)pl_plugin_get_api(&game->plugins, AI_PLUGIN_NAME, AI_PLUGIN_VERSION);
    int y = 14;
    DrawText("petelib behavior tree", PANEL_X + 16, y, 22, RAYWHITE);
    y += 28;
    DrawText(TextFormat("via plugin \"%s\" v%d", AI_PLUGIN_NAME, AI_PLUGIN_VERSION),
             PANEL_X + 16, y, 14, COLOR_DIM);
    y += 26;

    if (agent == NULL || api == NULL)
    {
        DrawText("Right click an agent to inspect it.", PANEL_X + 16, y, PANEL_FONT, COLOR_TEXT);
        draw_controls(SCREEN_HEIGHT - 112);
        return;
    }

    const pl_behavior_actor_t *brain = &agent->brain;
    DrawPoly((Vector2){(float)PANEL_X + 26.0f, (float)y + 9.0f}, kind_sides(agent->kind), 10.0f,
             agent->kind == ENTITY_ELITE ? 45.0f : -90.0f, kind_color(agent->kind));
    DrawText(TextFormat("%s #%d   hp %.0f", api->kind_name(agent->kind), game->selected.index,
                        (double)agent->health),
             PANEL_X + 44, y, 18, RAYWHITE);
    y += 26;

    DrawText("tag:", PANEL_X + 16, y, PANEL_FONT, COLOR_DIM);
    DrawText(tag_name(brain->active_tags), PANEL_X + 56, y, PANEL_FONT,
             tag_color(brain->active_tags));
    int x = PANEL_X + 160;
    DrawText("stimuli:", x, y, PANEL_FONT, COLOR_DIM);
    x += 70;
    if (pl_behavior_actor_has_stimulus(brain, STIMULUS_HURT))
    {
        DrawText(TextFormat("HURT %.1f", (double)brain->stimulus_remaining_seconds[STIMULUS_HURT]),
                 x, y, PANEL_FONT, RED);
        x += 86;
    }
    if (pl_behavior_actor_has_stimulus(brain, STIMULUS_NOISE))
    {
        DrawText(TextFormat("NOISE %.1f",
                            (double)brain->stimulus_remaining_seconds[STIMULUS_NOISE]),
                 x, y, PANEL_FONT, SKYBLUE);
    }
    y += 30;

    y = draw_tree_node(&game->ai->tree, brain, game->ai->tree.root, 0, y);

    y += 12;
    DrawText("yellow running   blue cooldown   grey wrong tag", PANEL_X + 16, y, 14, COLOR_DIM);
    y += 17;
    DrawText("dark: disabled by this style   (!) non-interruptible", PANEL_X + 16, y, 14,
             COLOR_DIM);
    draw_controls(SCREEN_HEIGHT - 112);
}

void render_frame(game_t *game)
{
    BeginDrawing();
    ClearBackground(COLOR_PANEL);
    draw_arena(game);
    draw_panel(game);
    EndDrawing();
}
