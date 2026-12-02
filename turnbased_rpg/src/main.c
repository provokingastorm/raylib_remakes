#include "raylib.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#if defined(PL_GAME_MODULE_BUILDING)
#include "petelib_game_module.h"
#endif

#define WINDOW_WIDTH 960
#define WINDOW_HEIGHT 640
#define WINDOW_TITLE "Turn-Based RPG Battle"
#define PARTY_SIZE 3
#define ENEMY_SIZE 3
#define COMMAND_COUNT 4
#define ACTION_WINDOW_SECONDS 1.25f
#define TIMING_ZONE_START 0.68f
#define TIMING_ZONE_END 0.84f
#define PLAYER_TURN_SECONDS 0.52f
#define ENEMY_TURN_SECONDS 0.62f
#define MAX_LOG_LINES 4
#define LOG_LINE_LENGTH 96

typedef enum
{
    BATTLE_COMMAND,
    BATTLE_TARGET,
    BATTLE_ACTION_WINDOW,
    BATTLE_ENEMY_TURN,
    BATTLE_VICTORY,
    BATTLE_DEFEAT
}
BattlePhase;

typedef enum
{
    COMMAND_ATTACK,
    COMMAND_SKILL,
    COMMAND_ITEM,
    COMMAND_GUARD
}
BattleCommand;

typedef struct
{
    const char *name;
    const char *role;
    int hp;
    int max_hp;
    int fp;
    int max_fp;
    int attack;
    int skill_cost;
    Color color;
    bool guarded;
    bool acted;
}
PartyMember;

typedef struct
{
    const char *name;
    const char *kind;
    int hp;
    int max_hp;
    int attack;
    int defense;
    Color color;
    bool active;
}
Enemy;

typedef struct
{
    PartyMember party[PARTY_SIZE];
    Enemy enemies[ENEMY_SIZE];
    BattlePhase phase;
    BattleCommand command;
    int party_index;
    int target_index;
    int enemy_turn_index;
    int selected_command;
    float phase_timer;
    float action_timer;
    float message_timer;
    char message[LOG_LINE_LENGTH];
    char log[MAX_LOG_LINES][LOG_LINE_LENGTH];
    int log_count;
}
Battle;

static const char *COMMAND_NAMES[COMMAND_COUNT] =
{
    "Attack", "Skill", "Item", "Guard"
}
;

static const char *COMMAND_HINTS[COMMAND_COUNT] =
{
    "A reliable strike against one enemy.",
                                                    "Spend FP on your character's special move.",
                                                    "Use a tonic to restore an ally's HP.",
                                                    "Brace to reduce the next incoming hit."
                                                    }
                                                    ;

static const Color COLOR_BACKGROUND =
{
    22, 27, 47, 255
}
;
static const Color COLOR_PANEL =
{
    35, 43, 69, 255
}
;
static const Color COLOR_PANEL_LIGHT =
{
    49, 60, 91, 255
}
;
static const Color COLOR_GOLD =
{
    250, 203, 91, 255
}
;
static const Color COLOR_GREEN =
{
    108, 216, 137, 255
}
;
static const Color COLOR_RED =
{
    232, 103, 112, 255
}
;
static const Color COLOR_TEXT =
{
    241, 243, 250, 255
}
;
static const Color COLOR_MUTED =
{
    164, 176, 204, 255
}
;

static void initialize_battle(Battle *battle);
static void add_log(Battle *battle, const char *message);
static void set_message(Battle *battle, const char *message);
static int living_party_count(const Battle *battle);
static int living_enemy_count(const Battle *battle);
static int find_living_party(const Battle *battle, int start_index);
static int find_living_enemy(const Battle *battle, int start_index);
static void begin_party_turn(Battle *battle);
static void begin_enemy_turn(Battle *battle);
static void complete_player_action(Battle *battle, bool timed_success);
static void apply_enemy_turn(Battle *battle);
static void update_battle(Battle *battle, float delta_time);
static void draw_battle(const Battle *battle);
static void draw_bar(int x, int y, int width, int height, int value, int maximum, Color fill);

#if !defined(PL_GAME_MODULE_BUILDING)
int main(void)
{
    Battle battle;
    initialize_battle(&battle);

    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_TITLE);
    SetTargetFPS(60);

    while (!WindowShouldClose())
    {
        update_battle(&battle, GetFrameTime());

        BeginDrawing();
        ClearBackground(COLOR_BACKGROUND);
        draw_battle(&battle);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
#endif

static void initialize_battle(Battle *battle)
{
    memset(battle, 0, sizeof(*battle));

    battle->party[0] =
        (PartyMember)
        {
            "Mara", "HEALER", 34, 34, 8, 8, 7, 3, (Color)
            {
                241, 131, 126, 255
            }
            ,
                       false,  false
                       }
                       ;
    battle->party[1] =
        (PartyMember)
        {
            "Pip", "MAGE", 27, 27, 10, 10, 5, 4, (Color)
            {
                120, 183, 245, 255
            }
            ,
                       false, false
                       }
                       ;
    battle->party[2] =
        (PartyMember)
        {
            "Tink", "GUARDIAN", 42, 42, 6, 6, 9, 2, (Color)
            {
                240, 184, 92, 255
            }
            ,
                       false,  false
                       }
                       ;

    battle->enemies[0] =
        (Enemy)
        {
            "Mossback", "BRUTE", 38, 38, 8, 2, (Color)
            {
                132, 191, 126, 255
            }
            , true
        }
        ;
    battle->enemies[1] =
        (Enemy)
        {
            "Cinderwing", "FLIER", 29, 29, 7, 1, (Color)
            {
                236, 139, 102, 255
            }
            , true
        }
        ;
    battle->enemies[2] =
        (Enemy)
        {
            "Hexbell", "HEXER", 25, 25, 6, 0, (Color)
            {
                180, 137, 226, 255
            }
            , true
        }
        ;

    battle->phase = BATTLE_COMMAND;
    battle->party_index = 0;
    battle->target_index = 0;
    battle->selected_command = COMMAND_ATTACK;
    add_log(battle, "A strange trio blocks the road!");
    set_message(battle, "Choose an action for Mara.");
}

static void add_log(Battle *battle, const char *message)
{
    if (battle->log_count < MAX_LOG_LINES)
    {
        snprintf(battle->log[battle->log_count], LOG_LINE_LENGTH, "%s", message);
        battle->log_count++;
    }
    else
    {
        for (int line = 1; line < MAX_LOG_LINES; line++)
        {
            snprintf(battle->log[line - 1], LOG_LINE_LENGTH, "%s", battle->log[line]);
        }
        snprintf(battle->log[MAX_LOG_LINES - 1], LOG_LINE_LENGTH, "%s", message);
    }
}

static void set_message(Battle *battle, const char *message)
{
    snprintf(battle->message, sizeof(battle->message), "%s", message);
    battle->message_timer = 2.5f;
}

static int living_party_count(const Battle *battle)
{
    int count = 0;
    for (int index = 0; index < PARTY_SIZE; index++)
    {
        if (battle->party[index].hp > 0)
        {
            count++;
        }
    }
    return count;
}

static int living_enemy_count(const Battle *battle)
{
    int count = 0;
    for (int index = 0; index < ENEMY_SIZE; index++)
    {
        if (battle->enemies[index].active && battle->enemies[index].hp > 0)
        {
            count++;
        }
    }
    return count;
}

static int find_living_party(const Battle *battle, int start_index)
{
    for (int offset = 0; offset < PARTY_SIZE; offset++)
    {
        int index = (start_index + offset + PARTY_SIZE) % PARTY_SIZE;
        if (battle->party[index].hp > 0)
        {
            return index;
        }
    }
    return -1;
}

static int find_living_enemy(const Battle *battle, int start_index)
{
    for (int offset = 0; offset < ENEMY_SIZE; offset++)
    {
        int index = (start_index + offset + ENEMY_SIZE) % ENEMY_SIZE;
        if (battle->enemies[index].active && battle->enemies[index].hp > 0)
        {
            return index;
        }
    }
    return -1;
}

static void begin_party_turn(Battle *battle)
{
    battle->phase = BATTLE_COMMAND;
    battle->selected_command = COMMAND_ATTACK;
    battle->party_index = find_living_party(battle, 0);
    for (int index = 0; index < PARTY_SIZE; index++)
    {
        battle->party[index].acted = false;
    }
    if (battle->party_index >= 0)
    {
        char message[LOG_LINE_LENGTH];
        snprintf(message, sizeof(message), "Choose an action for %s.",
                 battle->party[battle->party_index].name);
        set_message(battle, message);
    }
}

static void begin_enemy_turn(Battle *battle)
{
    battle->phase = BATTLE_ENEMY_TURN;
    battle->enemy_turn_index = 0;
    battle->phase_timer = 0.0f;
    for (int index = 0; index < PARTY_SIZE; index++)
    {
        battle->party[index].guarded = false;
    }
    set_message(battle, "The enemies are taking their turn.");
}

static void complete_player_action(Battle *battle, bool timed_success)
{
    PartyMember *actor = &battle->party[battle->party_index];
    int target_index = battle->target_index;
    char message[LOG_LINE_LENGTH];

    if (battle->command == COMMAND_ATTACK)
    {
        Enemy *target = &battle->enemies[target_index];
        int damage = actor->attack + (timed_success ? 4 : 0) - target->defense;
        if (damage < 1)
        {
            damage = 1;
        }
        target->hp -= damage;
        if (target->hp <= 0)
        {
            target->hp = 0;
            target->active = false;
            snprintf(message, sizeof(message), "%s hits %s for %d. Knockout!", actor->name,
                     target->name, damage);
        }
        else
        {
            snprintf(message, sizeof(message), "%s hits %s for %d damage.", actor->name,
                     target->name, damage);
        }
        add_log(battle, message);
    }
    else if (battle->command == COMMAND_SKILL && strcmp(actor->name, "Mara") == 0)
    {
        PartyMember *ally = &battle->party[target_index];
        int healing = timed_success ? 18 : 13;
        int restored = ally->max_hp - ally->hp;
        if (restored > healing)
        {
            restored = healing;
        }
        ally->hp += restored;
        actor->fp -= actor->skill_cost;
        snprintf(message, sizeof(message), "Mara heals %s for %d HP.", ally->name, restored);
        add_log(battle, message);
    }
    else if (battle->command == COMMAND_SKILL && strcmp(actor->name, "Pip") == 0)
    {
        for (int index = 0; index < ENEMY_SIZE; index++)
        {
            Enemy *enemy = &battle->enemies[index];
            if (!enemy->active)
            {
                continue;
            }
            int damage = (timed_success ? 12 : 8) - enemy->defense;
            if (damage < 1)
            {
                damage = 1;
            }
            enemy->hp -= damage;
            if (enemy->hp <= 0)
            {
                enemy->hp = 0;
                enemy->active = false;
            }
        }
        actor->fp -= actor->skill_cost;
        snprintf(message, sizeof(message), "Pip casts Starfall on every enemy!");
        add_log(battle, message);
    }
    else if (battle->command == COMMAND_SKILL)
    {
        Enemy *target = &battle->enemies[target_index];
        int damage = 17 + (timed_success ? 5 : 0) - target->defense;
        if (damage < 1)
        {
            damage = 1;
        }
        target->hp -= damage;
        if (target->hp <= 0)
        {
            target->hp = 0;
            target->active = false;
        }
        actor->fp -= actor->skill_cost;
        snprintf(message, sizeof(message), "Tink uses Gearbreaker on %s for %d damage!",
                 target->name, damage);
        add_log(battle, message);
    }
    else if (battle->command == COMMAND_ITEM)
    {
        PartyMember *ally = &battle->party[target_index];
        int restored = ally->max_hp - ally->hp;
        if (restored > 18)
        {
            restored = 18;
        }
        ally->hp += restored;
        snprintf(message, sizeof(message), "%s uses a tonic on %s (%d HP).", actor->name,
                 ally->name, restored);
        add_log(battle, message);
    }
    else
    {
        actor->guarded = true;
        snprintf(message, sizeof(message), "%s braces for the next hit.", actor->name);
        add_log(battle, message);
    }

    actor->acted = true;
    battle->phase = BATTLE_COMMAND;
    battle->phase_timer = 0.0f;

    if (living_enemy_count(battle) == 0)
    {
        battle->phase = BATTLE_VICTORY;
        set_message(battle, "The path is clear! Press Enter to battle again.");
        return;
    }

    int next_index = -1;
    for (int offset = 1; offset <= PARTY_SIZE; offset++)
    {
        int candidate = (battle->party_index + offset) % PARTY_SIZE;
        if (battle->party[candidate].hp > 0 && !battle->party[candidate].acted)
        {
            next_index = candidate;
            break;
        }
    }

    if (next_index >= 0)
    {
        battle->party_index = next_index;
        battle->selected_command = COMMAND_ATTACK;
        snprintf(message, sizeof(message), "Choose an action for %s.",
                 battle->party[next_index].name);
        set_message(battle, message);
    }
    else
    {
        begin_enemy_turn(battle);
    }
}

static void apply_enemy_turn(Battle *battle)
{
    int enemy_index = battle->enemy_turn_index;
    Enemy *enemy = &battle->enemies[enemy_index];
    if (!enemy->active || enemy->hp <= 0 || living_party_count(battle) == 0)
    {
        return;
    }

    int target_index = GetRandomValue(0, PARTY_SIZE - 1);
    for (int attempt = 0; attempt < PARTY_SIZE && battle->party[target_index].hp <= 0; attempt++)
    {
        target_index = (target_index + 1) % PARTY_SIZE;
    }
    PartyMember *target = &battle->party[target_index];
    int damage = enemy->attack;

    if (strcmp(enemy->kind, "BRUTE") == 0)
    {
        damage += 2;
    }
    else if (strcmp(enemy->kind, "FLIER") == 0 && target->guarded)
    {
        damage += 2;
    }
    else if (strcmp(enemy->kind, "HEXER") == 0)
    {
        damage += 1;
    }

    if (target->guarded)
    {
        damage = (damage + 1) / 2;
    }
    target->hp -= damage;
    if (target->hp < 0)
    {
        target->hp = 0;
    }

    char message[LOG_LINE_LENGTH];
    if (strcmp(enemy->kind, "BRUTE") == 0)
    {
        snprintf(message, sizeof(message), "%s slams %s for %d damage.", enemy->name, target->name,
                 damage);
    }
    else if (strcmp(enemy->kind, "FLIER") == 0)
    {
        snprintf(message, sizeof(message), "%s swoops at %s for %d damage.", enemy->name,
                 target->name, damage);
    }
    else
    {
        snprintf(message, sizeof(message), "%s hexes %s for %d damage.", enemy->name, target->name,
                 damage);
    }
    add_log(battle, message);

    if (living_party_count(battle) == 0)
    {
        battle->phase = BATTLE_DEFEAT;
        set_message(battle, "Your party has fallen. Press Enter to try again.");
    }
}

static void update_battle(Battle *battle, float delta_time)
{
    if (battle->message_timer > 0.0f)
    {
        battle->message_timer -= delta_time;
    }

    if (battle->phase == BATTLE_VICTORY || battle->phase == BATTLE_DEFEAT)
    {
        if (IsKeyPressed(KEY_ENTER))
        {
            initialize_battle(battle);
        }
        return;
    }

    if (battle->phase == BATTLE_ACTION_WINDOW)
    {
        battle->action_timer += delta_time;
        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER))
        {
            float progress = battle->action_timer / ACTION_WINDOW_SECONDS;
            complete_player_action(battle,
                                   progress >= TIMING_ZONE_START && progress <= TIMING_ZONE_END);
        }
        else if (battle->action_timer >= ACTION_WINDOW_SECONDS)
        {
            complete_player_action(battle, false);
        }
        return;
    }

    if (battle->phase == BATTLE_ENEMY_TURN)
    {
        battle->phase_timer += delta_time;
        if (battle->phase_timer >= ENEMY_TURN_SECONDS)
        {
            battle->phase_timer = 0.0f;
            apply_enemy_turn(battle);
            battle->enemy_turn_index++;

            if (battle->phase == BATTLE_ENEMY_TURN && battle->enemy_turn_index >= ENEMY_SIZE)
            {
                begin_party_turn(battle);
            }
        }
        return;
    }

    if (battle->phase == BATTLE_COMMAND)
    {
        if (IsKeyPressed(KEY_UP))
        {
            battle->selected_command =
                (battle->selected_command + COMMAND_COUNT - 1) % COMMAND_COUNT;
        }
        if (IsKeyPressed(KEY_DOWN))
        {
            battle->selected_command = (battle->selected_command + 1) % COMMAND_COUNT;
        }
        if (IsKeyPressed(KEY_ENTER))
        {
            PartyMember *actor = &battle->party[battle->party_index];
            battle->command = (BattleCommand)battle->selected_command;
            bool needs_target =
                battle->command == COMMAND_ATTACK || battle->command == COMMAND_ITEM ||
                (battle->command == COMMAND_SKILL && strcmp(actor->name, "Mara") == 0) ||
                (battle->command == COMMAND_SKILL && strcmp(actor->name, "Tink") == 0);

            if (battle->command == COMMAND_SKILL && actor->fp < actor->skill_cost)
            {
                set_message(battle, "Not enough FP for that skill.");
                return;
            }

            if (needs_target)
            {
                battle->phase = BATTLE_TARGET;
                bool targets_party =
                    battle->command == COMMAND_ITEM ||
                    (battle->command == COMMAND_SKILL && strcmp(actor->name, "Mara") == 0);
                battle->target_index =
                    targets_party ? find_living_party(battle, 0) : find_living_enemy(battle, 0);
            }
            else if (battle->command == COMMAND_GUARD)
            {
                complete_player_action(battle, false);
            }
            else
            {
                battle->phase = BATTLE_ACTION_WINDOW;
                battle->action_timer = 0.0f;
            }
        }
        return;
    }

    if (battle->phase == BATTLE_TARGET)
    {
        bool targets_party = battle->command == COMMAND_ITEM ||
                             (battle->command == COMMAND_SKILL &&
                              strcmp(battle->party[battle->party_index].name, "Mara") == 0);
        int target_count = targets_party ? PARTY_SIZE : ENEMY_SIZE;
        if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT))
        {
            int direction = IsKeyPressed(KEY_RIGHT) ? 1 : -1;
            int next_index = battle->target_index;
            for (int attempt = 0; attempt < target_count; attempt++)
            {
                next_index = (next_index + direction + target_count) % target_count;
                bool target_alive = targets_party ? battle->party[next_index].hp > 0
                                                  : battle->enemies[next_index].active;
                if (target_alive)
                {
                    battle->target_index = next_index;
                    break;
                }
            }
        }

        if (IsKeyPressed(KEY_ENTER))
        {
            battle->phase = BATTLE_ACTION_WINDOW;
            battle->action_timer = 0.0f;
        }
    }
}

static void draw_bar(int x, int y, int width, int height, int value, int maximum, Color fill)
{
    float ratio = maximum > 0 ? (float)value / (float)maximum : 0.0f;
    if (ratio < 0.0f)
    {
        ratio = 0.0f;
    }
    if (ratio > 1.0f)
    {
        ratio = 1.0f;
    }
    DrawRectangle(x, y, width, height, (Color)
    {
        24, 29, 46, 255
    }
    );
    DrawRectangle(x, y, (int)(width * ratio), height, fill);
}

static void draw_battle(const Battle *battle)
{
    DrawText("THE BRAMBLE PASS", 40, 24, 16, COLOR_MUTED);
    DrawText("Turn Battle", 40, 46, 34, COLOR_TEXT);
    DrawText("PARTY", 48, 126, 17, COLOR_MUTED);
    DrawText("OPPONENTS", 600, 126, 17, COLOR_MUTED);

    for (int index = 0; index < PARTY_SIZE; index++)
    {
        const PartyMember *member = &battle->party[index];
        int y = 160 + index * 112;
        bool selected = battle->phase != BATTLE_VICTORY && battle->phase != BATTLE_DEFEAT &&
                        index == battle->party_index;
        DrawRectangleRounded((Rectangle)
        {
            40, (float)y, 390, 94
        }
        , 0.12f, 8,
                             selected ? COLOR_PANEL_LIGHT : COLOR_PANEL);
        DrawCircle(78, y + 45, 23, member->color);
        DrawText(TextFormat("%c", member->name[0]), 70, y + 34, 23, COLOR_BACKGROUND);
        DrawText(member->name, 116, y + 14, 22, COLOR_TEXT);
        DrawText(member->role, 116, y + 43, 12, COLOR_MUTED);
        DrawText(TextFormat("HP %d / %d", member->hp, member->max_hp), 278, y + 12, 14, COLOR_TEXT);
        draw_bar(278, y + 34, 124, 8, member->hp, member->max_hp,
                 member->hp <= 10 ? COLOR_RED : COLOR_GREEN);
        DrawText(TextFormat("FP %d / %d", member->fp, member->max_fp), 278, y + 52, 14,
                 COLOR_MUTED);
        if (member->guarded)
        {
            DrawText("GUARD", 116, y + 66, 12, COLOR_GOLD);
        }
        if (member->hp <= 0)
        {
            DrawText("DOWN", 212, y + 66, 12, COLOR_RED);
        }
        bool party_target_selected = battle->command == COMMAND_ITEM ||
                                     (battle->command == COMMAND_SKILL &&
                                      strcmp(battle->party[battle->party_index].name, "Mara") == 0);
        if (battle->phase == BATTLE_TARGET && party_target_selected &&
            index == battle->target_index)
        {
            DrawRectangleLinesEx((Rectangle)
            {
                36, (float)y - 4, 398, 102
            }
            , 3, COLOR_GOLD);
        }
    }

    for (int index = 0; index < ENEMY_SIZE; index++)
    {
        const Enemy *enemy = &battle->enemies[index];
        int x = 594 + (index % 2) * 164;
        int y = 164 + (index / 2) * 182;
        if (index == 2)
        {
            x = 676;
        }
        bool party_target_selected = battle->command == COMMAND_ITEM ||
                                     (battle->command == COMMAND_SKILL &&
                                      strcmp(battle->party[battle->party_index].name, "Mara") == 0);
        bool selected = battle->phase == BATTLE_TARGET && !party_target_selected &&
                        index == battle->target_index;

        DrawRectangleRounded((Rectangle)
        {
            (float)x, (float)y, 138, 148
        }
        , 0.12f, 8,
                             enemy->active ? COLOR_PANEL : (Color)
                             {
                                 29, 33, 48, 255
                             }
                             );
        DrawCircle(x + 69, y + 45, enemy->active ? 29 : 23,
                   enemy->active ? enemy->color : (Color)
                   {
                       72, 76, 89, 255
                   }
                   );
        DrawText(TextFormat("%c", enemy->name[0]), x + 60, y + 32, 27, COLOR_BACKGROUND);
        DrawText(enemy->name, x + 10, y + 84, 18, COLOR_TEXT);
        DrawText(enemy->kind, x + 10, y + 108, 12, COLOR_MUTED);
        draw_bar(x + 10, y + 130, 118, 7, enemy->hp, enemy->max_hp, COLOR_RED);
        if (!enemy->active)
        {
            DrawText("DEFEATED", x + 31, y + 58, 13, COLOR_TEXT);
        }
        if (selected)
        {
            DrawRectangleLinesEx((Rectangle)
            {
                (float)x - 4, (float)y - 4, 146, 156
            }
            , 3,
                                 COLOR_GOLD);
        }
    }

    DrawRectangleRounded((Rectangle)
    {
        40, 518, 880, 96
    }
    , 0.08f, 8, COLOR_PANEL);
    DrawText("BATTLE LOG", 58, 530, 12, COLOR_GOLD);
    int first_log = battle->log_count > 2 ? battle->log_count - 2 : 0;
    for (int index = first_log; index < battle->log_count; index++)
    {
        DrawText(battle->log[index], 58, 550 + (index - first_log) * 20, 15, COLOR_TEXT);
    }

    DrawText(battle->message, 40, 484, 16, COLOR_TEXT);

    if (battle->phase == BATTLE_COMMAND)
    {
        DrawRectangleRounded((Rectangle)
        {
            40, 364, 390, 110
        }
        , 0.08f, 8, COLOR_PANEL);
        for (int index = 0; index < COMMAND_COUNT; index++)
        {
            Color color = index == battle->selected_command ? COLOR_GOLD : COLOR_TEXT;
            DrawText(TextFormat("%s%s", index == battle->selected_command ? "> " : "  ",
                                COMMAND_NAMES[index]),
                     58, 378 + index * 22, 16, color);
        }
        DrawText(COMMAND_HINTS[battle->selected_command], 448, 416, 15, COLOR_MUTED);
        DrawText("ENTER: select", 448, 439, 13, COLOR_MUTED);
    }
    else if (battle->phase == BATTLE_TARGET)
    {
        DrawText("LEFT / RIGHT: choose target     ENTER: confirm", 448, 416, 15, COLOR_GOLD);
    }
    else if (battle->phase == BATTLE_ACTION_WINDOW)
    {
        int x = 470;
        int y = 414;
        int width = 380;
        DrawText("PRESS SPACE IN THE GOLD ZONE!", x, y - 28, 15, COLOR_TEXT);
        DrawRectangle(x, y, width, 18, (Color)
        {
            24, 29, 46, 255
        }
        );
        DrawRectangle(x + (int)(width * TIMING_ZONE_START), y,
                      (int)(width * (TIMING_ZONE_END - TIMING_ZONE_START)), 18, COLOR_GREEN);
        float progress = battle->action_timer / ACTION_WINDOW_SECONDS;
        if (progress > 1.0f)
        {
            progress = 1.0f;
        }
        DrawRectangle(x + (int)(width * progress) - 3, y - 6, 6, 30, COLOR_GOLD);
    }
    else if (battle->phase == BATTLE_ENEMY_TURN)
    {
        DrawText("Enemies are acting...", 448, 416, 17, COLOR_GOLD);
    }
    else
    {
        DrawRectangle(250, 250, 460, 86, COLOR_PANEL_LIGHT);
        const char *result = battle->phase == BATTLE_VICTORY ? "VICTORY!" : "DEFEAT";
        DrawText(result, 390, 266, 34, battle->phase == BATTLE_VICTORY ? COLOR_GOLD : COLOR_RED);
        DrawText("PRESS ENTER TO START AGAIN", 338, 310, 15, COLOR_TEXT);
    }

    DrawText("UP / DOWN: command     LEFT / RIGHT: target     SPACE: timed action", 40, 620, 12,
             COLOR_MUTED);
}

#if defined(PL_GAME_MODULE_BUILDING)
static bool module_configure(int argc, char **argv, void *memory, pl_game_module_config_t *config)
{
    (void)argc;
    (void)argv;
    (void)memory;
    config->windowed = true;
    config->width = WINDOW_WIDTH;
    config->height = WINDOW_HEIGHT;
    config->target_fps = 60;
    snprintf(config->title, sizeof(config->title), "%s", WINDOW_TITLE);
    return true;
}

static bool module_init(void *memory)
{
    initialize_battle((Battle *)memory);
    return true;
}

static bool module_frame(void *memory, float delta_seconds)
{
    Battle *battle = (Battle *)memory;
    update_battle(battle, delta_seconds);
    BeginDrawing();
    ClearBackground(COLOR_BACKGROUND);
    draw_battle(battle);
    EndDrawing();
    return true;
}

static void module_shutdown(void *memory)
{
    (void)memory;
}

static int module_exit_code(const void *memory)
{
    (void)memory;
    return 0;
}

static const pl_game_module_api_t game_api =
{
    PL_GAME_MODULE_API_VERSION,
                                               1,
                                               sizeof(Battle),
                                               module_configure,
                                               module_init,
                                               module_frame,
                                               module_shutdown,
                                               module_exit_code
                                               }
                                               ;
PL_GAME_MODULE_DEFINE_ENTRY(&game_api)
#endif
