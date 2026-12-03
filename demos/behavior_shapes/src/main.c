/*
 * main.c
 * ----------------------------------------------------------------------------
 * Behavior Shapes: a sandbox for petelib's behavior tree, drawn with basic
 * shapes.  The AI is registered as a petelib plugin; the game only talks to
 * it through the plugin registry.
 *
 *   behavior_shapes               play
 *   behavior_shapes --frames N    run N frames with scripted input, print
 *                                 which behaviors ran, save smoke_test.png
 *                                 halfway through, and exit (smoke test)
 * ----------------------------------------------------------------------------
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ai_plugin.h"
#include "game.h"
#include "raylib.h"
#include "render.h"
#include "world.h"

static game_t game; /* large (every agent carries a full brain) */

static bool start_plugins(game_t *state)
{
    pl_plugin_registry_init(&state->plugins, state, NULL, 0);
    pl_plugin_t *plugin = pl_plugin_add_static(&state->plugins, ai_plugin_desc());
    if (plugin == NULL || !pl_plugin_start_all(&state->plugins))
    {
        fprintf(stderr, "behavior plugin failed: %s\n", pl_plugin_get_error(&state->plugins));
        return false;
    }
    state->ai = (struct ai_state_s *)plugin->context.state;
    return true;
}

/* Smoke test: walk the player around, whistle and poke agents, and record
 * every node that was ever active.  Fails if a behavior never ran. */
static int run_scripted(int frames)
{
    bool ever_active[PL_BEHAVIOR_MAX_NODES] = {false};
    const float delta = 1.0f / 60.0f;
    for (int frame = 0; frame < frames && !WindowShouldClose(); ++frame)
    {
        entity_t *player = game_get_player(&game);
        const float t = (float)frame * delta;
        player->position = (Vector2){ARENA_WIDTH * 0.5f + 300.0f * sinf(t * 0.4f),
                                     SCREEN_HEIGHT * 0.5f + 200.0f * sinf(t * 0.7f)};
        if (frame % 1200 == 600)
        {
            for (int index = 0; index < MAX_ENTITIES; ++index)
            {
                entity_t *agent = &game.entities[index];
                if (entity_is_agent(agent))
                {
                    agent->noise_position = player->position;
                    pl_behavior_actor_post_stimulus(&agent->brain, STIMULUS_NOISE, 6.0f);
                }
            }
        }
        if (frame % 600 == 300)
        {
            for (int index = 0; index < MAX_ENTITIES; ++index)
            {
                entity_t *agent = &game.entities[index];
                if (entity_is_agent(agent))
                {
                    agent->health -= AGENT_CLICK_DAMAGE;
                    pl_behavior_actor_post_stimulus(&agent->brain, STIMULUS_HURT,
                                                    HURT_STIMULUS_SECONDS);
                }
            }
        }
        world_update(&game, delta);
        for (int index = 0; index < MAX_ENTITIES; ++index)
        {
            const entity_t *agent = &game.entities[index];
            if (!entity_is_agent(agent))
            {
                continue;
            }
            for (int node = 0; node < game.ai->tree.node_count; ++node)
            {
                ever_active[node] |= pl_behavior_actor_is_node_active(&agent->brain, node);
            }
        }
        render_frame(&game);
        if (frame == frames / 2)
        {
            TakeScreenshot("smoke_test.png"); /* a frame to eyeball */
        }
    }

    int missing = 0;
    for (int node = 0; node < game.ai->tree.node_count; ++node)
    {
        printf("%-20s %s\n", pl_behavior_get_node_name(&game.ai->tree, node),
               ever_active[node] ? "ran" : "NEVER RAN");
        missing += ever_active[node] ? 0 : 1;
    }
    printf("player hits taken: %d\n", game.player_hits);
    return missing == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
    int scripted_frames = 0;
    for (int index = 1; index < argc; ++index)
    {
        if (strcmp(argv[index], "--frames") == 0 && index + 1 < argc)
        {
            scripted_frames = atoi(argv[++index]);
        }
    }

    /* The smoke test runs as fast as it can. */
    SetConfigFlags(scripted_frames > 0 ? FLAG_MSAA_4X_HINT : FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Behavior Shapes - petelib behavior tree demo");
    SetTargetFPS(scripted_frames > 0 ? 0 : 60);
    SetRandomSeed((unsigned int)time(NULL));

    if (!start_plugins(&game))
    {
        CloseWindow();
        return 1;
    }
    world_reset(&game);

    int result = 0;
    if (scripted_frames > 0)
    {
        result = run_scripted(scripted_frames);
    }
    else
    {
        while (!WindowShouldClose())
        {
            const float delta = GetFrameTime() > 0.05f ? 0.05f : GetFrameTime();
            world_handle_input(&game, delta);
            if (!game.is_paused)
            {
                world_update(&game, delta);
            }
            render_frame(&game);
        }
    }

    pl_plugin_stop_all(&game.plugins);
    CloseWindow();
    return result;
}
