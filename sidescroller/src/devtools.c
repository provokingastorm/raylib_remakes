/*
 * devtools.c
 * ----------------------------------------------------------------------------
 * Scripted screenshot capture (see devtools.h).
 * ----------------------------------------------------------------------------
 */

#include "devtools.h"

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "player.h"
#include "roster.h"

typedef enum capture_action_e
{
    CAPTURE_SHOT = 0,      /* save the canvas as <name>.png                 */
    CAPTURE_SELECT,        /* show the select screen with three seats       */
    CAPTURE_PLAY,          /* three bots start stage 1                      */
    CAPTURE_STAGE,         /* jump to stage `argument`                      */
    CAPTURE_BOSS,          /* jump to the boss wave of stage `argument`     */
    CAPTURE_DEBUG,         /* toggle the F1 overlay                         */
    CAPTURE_VICTORY,       /* show the victory screen                       */
    CAPTURE_END
} capture_action_t;

typedef struct capture_event_s
{
    int              frame;
    capture_action_t action;
    int              argument;
    const char      *name;
} capture_event_t;

static const capture_event_t capture_script[] = {
    { 50,   CAPTURE_SHOT,    0, "01_title" },
    { 60,   CAPTURE_SELECT,  0, NULL },
    { 110,  CAPTURE_SHOT,    0, "02_select" },
    { 120,  CAPTURE_PLAY,    0, NULL },
    { 210,  CAPTURE_SHOT,    0, "03_stage1_intro" },
    { 720,  CAPTURE_SHOT,    0, "04_stage1_fight" },
    { 1320, CAPTURE_SHOT,    0, "05_stage1_later" },
    { 1920, CAPTURE_SHOT,    0, "06_stage1_more" },
    { 2000, CAPTURE_STAGE,   1, NULL },
    { 2300, CAPTURE_SHOT,    0, "07_stage2" },
    { 2900, CAPTURE_SHOT,    0, "08_stage2_fight" },
    { 3000, CAPTURE_STAGE,   2, NULL },
    { 3300, CAPTURE_SHOT,    0, "09_stage3" },
    { 3900, CAPTURE_SHOT,    0, "10_stage3_fight" },
    { 4000, CAPTURE_BOSS,    0, NULL },
    { 4200, CAPTURE_SHOT,    0, "11_boss_warning" },
    { 4600, CAPTURE_SHOT,    0, "12_boss_fight" },
    { 5200, CAPTURE_SHOT,    0, "13_boss_later" },
    { 5300, CAPTURE_BOSS,    2, NULL },
    { 5900, CAPTURE_SHOT,    0, "14_kingpin" },
    { 6150, CAPTURE_DEBUG,   0, NULL },
    { 6200, CAPTURE_SHOT,    0, "15_debug_overlay" },
    { 6210, CAPTURE_DEBUG,   0, NULL },
    { 6300, CAPTURE_VICTORY, 0, NULL },
    { 6400, CAPTURE_SHOT,    0, "16_victory" },
    { 6410, CAPTURE_END,     0, NULL },
};

#define CAPTURE_EVENT_COUNT ((int)(sizeof(capture_script) / sizeof(capture_script[0])))

bool devtools_parse_args(const int argc, char **const argv,
                         capture_state_t *const capture)
{
    memset(capture, 0, sizeof(*capture));
    for (int index = 1; index < argc; ++index)
    {
        if (strcmp(argv[index], "--capture") == 0 && index + 1 < argc)
        {
            capture->enabled = true;
            strncpy(capture->folder, argv[index + 1], sizeof(capture->folder) - 1);
            capture->folder[sizeof(capture->folder) - 1] = '\0';
            ++index;
        }
    }
    return capture->enabled;
}

/* Seats three bots (no input device) on distinct fighters. */
static void seat_bots(game_t *const game)
{
    static const fighter_id_t picks[3] = { FIGHTER_ROOK, FIGHTER_JUNO, FIGHTER_BRAM };
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        game->players[slot].joined = false;
    }
    for (int bot = 0; bot < 3; ++bot)
    {
        const int slot = game_join_player(game, INPUT_DEVICE_NONE);
        game->players[slot].fighter = picks[bot];
        game->players[slot].confirmed = true;
    }
    game->demo_invincible = true;
}

static void respawn_everyone(game_t *const game)
{
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        game->players[slot].entity = ENTITY_HANDLE_NONE;
        game->players[slot].out = false;
    }
    player_spawn_all(game);
    game_set_screen(game, GAME_SCREEN_PLAYING);
}

static void jump_to_boss(game_t *const game, const int stage_index)
{
    const stage_def_t *const stage = level_get_stage(stage_index);
    const float lock_x = stage->waves[stage->wave_count - 1].lock_x;
    level_start_stage(game, stage_index);
    game->level.next_wave = stage->wave_count - 1;
    game->level.intro_timer = 0.0f;
    camera_reset(game, lock_x);
    game->camera.limit_x = lock_x;
    respawn_everyone(game);
}

static void print_summary(game_t *const game, const char *const name)
{
    int enemies = 0;
    int entities = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        ++entities;
        if (entity->kind == ENTITY_KIND_ENEMY && entity->health > 0)
        {
            ++enemies;
        }
    }
    printf("[capture] %-18s screen=%d stage=%d wave=%d/%d active=%d camera=%.0f "
           "entities=%d enemies=%d",
           name, (int)game->screen, game->level.stage_index + 1,
           game->level.next_wave, level_get_stage(game->level.stage_index)->wave_count,
           game->level.wave_active ? 1 : 0, game->camera.x, entities, enemies);
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const entity_t *const player = player_get_entity(game, slot);
        if (player != NULL)
        {
            printf(" %s=%d/%d", roster_get_name(player), player->health,
                   player->max_health);
        }
    }
    const entity_t *const boss = entity_from_handle(game, game->level.boss);
    if (boss != NULL)
    {
        printf(" boss=%s %d/%d", roster_get_name(boss), boss->health, boss->max_health);
    }
    printf("\n");
    fflush(stdout);
}

static void save_shot(game_t *const game, const capture_state_t *const capture,
                      const char *const name)
{
    char path[400];
    snprintf(path, sizeof(path), "%s/%s.png", capture->folder, name);
    Image image = LoadImageFromTexture(game->target.texture);
    ImageFlipVertical(&image);
    ExportImage(image, path);
    UnloadImage(image);
    print_summary(game, name);
}

bool devtools_capture_after_frame(game_t *const game,
                                  capture_state_t *const capture)
{
    capture->frame += 1;
    while (capture->next_event < CAPTURE_EVENT_COUNT &&
           capture_script[capture->next_event].frame <= capture->frame)
    {
        const capture_event_t *const event = &capture_script[capture->next_event];
        capture->next_event += 1;
        switch (event->action)
        {
            case CAPTURE_SHOT:
                save_shot(game, capture, event->name);
                break;
            case CAPTURE_SELECT:
                game_return_to_title(game);
                game_join_player(game, INPUT_DEVICE_KEYBOARD_A);
                game_join_player(game, INPUT_DEVICE_KEYBOARD_B);
                game_join_player(game, INPUT_DEVICE_GAMEPAD_0);
                game->players[0].confirmed = true;
                game->players[2].fighter = FIGHTER_JUNO;
                game_set_screen(game, GAME_SCREEN_SELECT);
                break;
            case CAPTURE_PLAY:
                game_return_to_title(game);
                seat_bots(game);
                game_start_new_game(game);
                break;
            case CAPTURE_STAGE:
                level_start_stage(game, event->argument);
                respawn_everyone(game);
                break;
            case CAPTURE_BOSS:
                jump_to_boss(game, event->argument);
                break;
            case CAPTURE_DEBUG:
                game->debug_draw = !game->debug_draw;
                break;
            case CAPTURE_VICTORY:
                entity_clear_all(game);
                game_set_screen(game, GAME_SCREEN_VICTORY);
                break;
            case CAPTURE_END:
            default:
                return false;
        }
    }
    return true;
}
