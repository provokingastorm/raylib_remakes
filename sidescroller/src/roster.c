/*
 * roster.c
 * ----------------------------------------------------------------------------
 * Character tables.  Every playable fighter and every enemy is one row of
 * data: stats, the attacks it may use and how it is dressed.
 *
 * Playable crew
 *   ROOK   balanced street boxer        special: Rising Hook (launcher)
 *   VEX    fast kickboxer               special: Cyclone (spinning juggle)
 *   BRAM   heavy dock worker with pipe  special: Ground Pound (area slam)
 *   JUNO   roller derby jammer          special: Skate Rush (rushing hits)
 *
 * The Grime Gang
 *   punks, slashers, bottle tossers and bruisers, led by three bosses.
 * ----------------------------------------------------------------------------
 */

#include "roster.h"

#include <stddef.h>

/* ========================================================================== */
/* Playable fighters                                                          */
/* ========================================================================== */

static const fighter_def_t fighter_defs[FIGHTER_COUNT] =
{
    [FIGHTER_ROOK] =
    {
        .name = "ROOK",
        .tagline = "Street boxer. Even all round.",
        .special_name = "RISING HOOK",
        .max_health = 100,
        .walk_speed = 92.0f,
        .run_speed = 178.0f,
        .depth_speed = 62.0f,
        .jump_speed = 430.0f,
        .damage_scale = 1.0f,
        .reach_scale = 1.0f,
        .attack_speed_scale = 1.0f,
        .stat_power = 3, .stat_speed = 3, .stat_range = 3,
        .special_attack = ATTACK_SPECIAL_RISING_HOOK,
        .hud_color =
        {
            230, 70, 60, 255
        }
        ,
        .look =
        {
            .skin =
            {
                176, 118, 84, 255
            }
            ,
            .hair =
            {
                30, 24, 22, 255
            }
            ,
            .top =
            {
                205, 52, 48, 255
            }
            ,
            .top_accent =
            {
                240, 236, 225, 255
            }
            ,
            .bottom =
            {
                48, 58, 92, 255
            }
            ,
            .shoes =
            {
                240, 240, 240, 255
            }
            ,
            .accent =
            {
                250, 210, 70, 255
            }
            ,
            .hair_style = HAIR_SHORT,
            .headwear = HEADWEAR_NONE,
            .weapon = WEAPON_NONE,
            .bulk = 1.05f,
            .gloves = true,
        }
        ,
    }
    ,
    [FIGHTER_VEX] =
    {
        .name = "VEX",
        .tagline = "Kickboxer. Fast and relentless.",
        .special_name = "CYCLONE",
        .max_health = 86,
        .walk_speed = 106.0f,
        .run_speed = 205.0f,
        .depth_speed = 72.0f,
        .jump_speed = 450.0f,
        .damage_scale = 0.85f,
        .reach_scale = 0.95f,
        .attack_speed_scale = 1.22f,
        .stat_power = 2, .stat_speed = 5, .stat_range = 2,
        .special_attack = ATTACK_SPECIAL_CYCLONE,
        .hud_color =
        {
            70, 215, 190, 255
        }
        ,
        .look =
        {
            .skin =
            {
                236, 196, 164, 255
            }
            ,
            .hair =
            {
                150, 70, 205, 255
            }
            ,
            .top =
            {
                38, 38, 50, 255
            }
            ,
            .top_accent =
            {
                70, 215, 190, 255
            }
            ,
            .bottom =
            {
                60, 180, 168, 255
            }
            ,
            .shoes =
            {
                30, 30, 36, 255
            }
            ,
            .accent =
            {
                70, 215, 190, 255
            }
            ,
            .hair_style = HAIR_SPIKY,
            .headwear = HEADWEAR_HEADBAND,
            .weapon = WEAPON_NONE,
            .bulk = 0.9f,
            .gloves = false,
        }
        ,
    }
    ,
    [FIGHTER_BRAM] =
    {
        .name = "BRAM",
        .tagline = "Dock worker. Slow, hits like a crane.",
        .special_name = "GROUND POUND",
        .max_health = 128,
        .walk_speed = 78.0f,
        .run_speed = 150.0f,
        .depth_speed = 54.0f,
        .jump_speed = 400.0f,
        .damage_scale = 1.32f,
        .reach_scale = 1.18f,
        .attack_speed_scale = 0.84f,
        .stat_power = 5, .stat_speed = 1, .stat_range = 4,
        .special_attack = ATTACK_SPECIAL_GROUND_POUND,
        .hud_color =
        {
            245, 150, 50, 255
        }
        ,
        .look =
        {
            .skin =
            {
                226, 170, 140, 255
            }
            ,
            .hair =
            {
                196, 108, 52, 255
            }
            ,
            .top =
            {
                92, 112, 62, 255
            }
            ,
            .top_accent =
            {
                245, 150, 50, 255
            }
            ,
            .bottom =
            {
                92, 72, 52, 255
            }
            ,
            .shoes =
            {
                70, 48, 34, 255
            }
            ,
            .accent =
            {
                62, 72, 96, 255
            }
            ,
            .hair_style = HAIR_SHORT,
            .headwear = HEADWEAR_BEANIE,
            .weapon = WEAPON_PIPE,
            .bulk = 1.32f,
            .gloves = false,
            .beard = true,
        }
        ,
    }
    ,
    [FIGHTER_JUNO] =
    {
        .name = "JUNO",
        .tagline = "Derby jammer. Long legs, longer reach.",
        .special_name = "SKATE RUSH",
        .max_health = 95,
        .walk_speed = 96.0f,
        .run_speed = 215.0f,
        .depth_speed = 64.0f,
        .jump_speed = 440.0f,
        .damage_scale = 0.95f,
        .reach_scale = 1.32f,
        .attack_speed_scale = 1.0f,
        .stat_power = 3, .stat_speed = 4, .stat_range = 5,
        .special_attack = ATTACK_SPECIAL_SKATE_RUSH,
        .hud_color =
        {
            245, 95, 160, 255
        }
        ,
        .look =
        {
            .skin =
            {
                122, 82, 62, 255
            }
            ,
            .hair =
            {
                26, 20, 26, 255
            }
            ,
            .top =
            {
                240, 92, 152, 255
            }
            ,
            .top_accent =
            {
                250, 245, 245, 255
            }
            ,
            .bottom =
            {
                34, 30, 44, 255
            }
            ,
            .shoes =
            {
                250, 250, 250, 255
            }
            ,
            .accent =
            {
                250, 222, 70, 255
            }
            ,
            .hair_style = HAIR_PONYTAIL,
            .headwear = HEADWEAR_HELMET,
            .weapon = WEAPON_NONE,
            .bulk = 0.95f,
            .skates = true,
        }
        ,
    }
    ,
}
;

/* ========================================================================== */
/* Enemies                                                                    */
/* ========================================================================== */

static const enemy_def_t enemy_defs[ENEMY_TYPE_COUNT] =
{
    [ENEMY_PUNK] =
    {
        .name = "PUNK",
        .max_health = 40,
        .walk_speed = 62.0f,
        .depth_speed = 42.0f,
        .scale = 1.0f,
        .hitstun_scale = 1.0f,
        .melee_attack = ATTACK_PUNK_JAB,
        .melee_cooldown = 1.1f,
        .chain_chance = 0.55f,
        .summon_type = ENEMY_TYPE_COUNT,
        .score_value = 100,
        .drop = PICKUP_COIN,
        .drop_chance = 0.20f,
        .look =
        {
            .skin =
            {
                214, 160, 120, 255
            }
            ,
            .hair =
            {
                110, 220, 80, 255
            }
            ,
            .top =
            {
                34, 32, 40, 255
            }
            ,
            .top_accent =
            {
                180, 180, 190, 255
            }
            ,
            .bottom =
            {
                80, 100, 140, 255
            }
            ,
            .shoes =
            {
                30, 26, 26, 255
            }
            ,
            .accent =
            {
                180, 180, 190, 255
            }
            ,
            .hair_style = HAIR_MOHAWK,
            .bulk = 1.0f,
        }
        ,
    }
    ,
    [ENEMY_SLASHER] =
    {
        .name = "SLASHER",
        .max_health = 32,
        .walk_speed = 84.0f,
        .depth_speed = 58.0f,
        .scale = 0.96f,
        .hitstun_scale = 1.0f,
        .melee_attack = ATTACK_SLASHER_LUNGE,
        .melee_cooldown = 1.5f,
        .chain_chance = 0.0f,
        .summon_type = ENEMY_TYPE_COUNT,
        .score_value = 150,
        .drop = PICKUP_SODA,
        .drop_chance = 0.15f,
        .look =
        {
            .skin =
            {
                160, 110, 80, 255
            }
            ,
            .hair =
            {
                40, 30, 24, 255
            }
            ,
            .top =
            {
                120, 122, 130, 255
            }
            ,
            .top_accent =
            {
                90, 92, 100, 255
            }
            ,
            .bottom =
            {
                40, 40, 46, 255
            }
            ,
            .shoes =
            {
                200, 60, 60, 255
            }
            ,
            .accent =
            {
                200, 60, 60, 255
            }
            ,
            .hair_style = HAIR_SHORT,
            .headwear = HEADWEAR_CAP,
            .weapon = WEAPON_KNIFE,
            .bulk = 0.9f,
        }
        ,
    }
    ,
    [ENEMY_TOSSER] =
    {
        .name = "TOSSER",
        .max_health = 34,
        .walk_speed = 66.0f,
        .depth_speed = 52.0f,
        .scale = 0.98f,
        .hitstun_scale = 1.0f,
        .melee_attack = ATTACK_PUNK_JAB,
        .melee_cooldown = 1.6f,
        .chain_chance = 0.0f,
        .ranged_attack = ATTACK_TOSSER_THROW,
        .ranged_cooldown = 2.2f,
        .summon_type = ENEMY_TYPE_COUNT,
        .score_value = 150,
        .drop = PICKUP_SODA,
        .drop_chance = 0.25f,
        .look =
        {
            .skin =
            {
                236, 200, 170, 255
            }
            ,
            .hair =
            {
                230, 200, 90, 255
            }
            ,
            .top =
            {
                240, 130, 40, 255
            }
            ,
            .top_accent =
            {
                250, 250, 250, 255
            }
            ,
            .bottom =
            {
                50, 50, 60, 255
            }
            ,
            .shoes =
            {
                240, 240, 240, 255
            }
            ,
            .accent =
            {
                60, 60, 130, 255
            }
            ,
            .hair_style = HAIR_SHORT,
            .headwear = HEADWEAR_BEANIE,
            .weapon = WEAPON_BOTTLE,
            .bulk = 0.95f,
        }
        ,
    }
    ,
    [ENEMY_BRUTE] =
    {
        .name = "BRUISER",
        .max_health = 115,
        .walk_speed = 46.0f,
        .depth_speed = 34.0f,
        .scale = 1.24f,
        .hitstun_scale = 0.7f,
        .melee_attack = ATTACK_BRUTE_HAYMAKER,
        .melee_cooldown = 1.8f,
        .chain_chance = 0.0f,
        .charge_attack = ATTACK_BRUTE_CHARGE,
        .charge_cooldown = 5.0f,
        .summon_type = ENEMY_TYPE_COUNT,
        .score_value = 400,
        .drop = PICKUP_NOODLES,
        .drop_chance = 0.55f,
        .look =
        {
            .skin =
            {
                190, 140, 110, 255
            }
            ,
            .hair =
            {
                60, 40, 30, 255
            }
            ,
            .top =
            {
                236, 232, 220, 255
            }
            ,
            .top_accent =
            {
                200, 196, 186, 255
            }
            ,
            .bottom =
            {
                56, 64, 52, 255
            }
            ,
            .shoes =
            {
                40, 34, 30, 255
            }
            ,
            .accent =
            {
                40, 40, 44, 255
            }
            ,
            .hair_style = HAIR_NONE,
            .bulk = 1.45f,
            .sunglasses = true,
            .beard = true,
        }
        ,
    }
    ,
    [ENEMY_BOSS_DOCKS] =
    {
        .name = "BIG OX",
        .max_health = 430,
        .walk_speed = 52.0f,
        .depth_speed = 40.0f,
        .scale = 1.42f,
        .hitstun_scale = 0.5f,
        .heavy_only_knockdown = true,
        .melee_attack = ATTACK_BOSS_SWING,
        .melee_cooldown = 1.3f,
        .charge_attack = ATTACK_BOSS_CHARGE,
        .charge_cooldown = 4.5f,
        .slam_attack = ATTACK_BOSS_SLAM,
        .slam_cooldown = 6.0f,
        .summon_type = ENEMY_TYPE_COUNT,
        .score_value = 3000,
        .drop = PICKUP_FEAST,
        .drop_chance = 1.0f,
        .is_boss = true,
        .look =
        {
            .skin =
            {
                200, 150, 116, 255
            }
            ,
            .hair =
            {
                70, 50, 40, 255
            }
            ,
            .top =
            {
                36, 52, 86, 255
            }
            ,
            .top_accent =
            {
                200, 170, 80, 255
            }
            ,
            .bottom =
            {
                44, 44, 52, 255
            }
            ,
            .shoes =
            {
                30, 26, 24, 255
            }
            ,
            .accent =
            {
                200, 170, 80, 255
            }
            ,
            .hair_style = HAIR_NONE,
            .headwear = HEADWEAR_CAP,
            .weapon = WEAPON_CHAIN,
            .bulk = 1.5f,
            .beard = true,
        }
        ,
    }
    ,
    [ENEMY_BOSS_MARKET] =
    {
        .name = "MADAME RAZOR",
        .max_health = 380,
        .walk_speed = 98.0f,
        .depth_speed = 70.0f,
        .scale = 1.12f,
        .hitstun_scale = 0.5f,
        .heavy_only_knockdown = true,
        .melee_attack = ATTACK_BOSS_FLURRY,
        .melee_cooldown = 1.2f,
        .charge_attack = ATTACK_SLASHER_LUNGE,
        .charge_cooldown = 2.6f,
        .summon_type = ENEMY_SLASHER,
        .max_summons = 2,
        .score_value = 3500,
        .drop = PICKUP_FEAST,
        .drop_chance = 1.0f,
        .is_boss = true,
        .look =
        {
            .skin =
            {
                240, 210, 190, 255
            }
            ,
            .hair =
            {
                200, 40, 60, 255
            }
            ,
            .top =
            {
                30, 24, 34, 255
            }
            ,
            .top_accent =
            {
                160, 60, 200, 255
            }
            ,
            .bottom =
            {
                30, 24, 34, 255
            }
            ,
            .shoes =
            {
                160, 60, 200, 255
            }
            ,
            .accent =
            {
                160, 60, 200, 255
            }
            ,
            .hair_style = HAIR_LONG,
            .weapon = WEAPON_KNIFE,
            .bulk = 0.95f,
            .sunglasses = true,
        }
        ,
    }
    ,
    [ENEMY_BOSS_KINGPIN] =
    {
        .name = "MARLOWE",
        .max_health = 540,
        .walk_speed = 64.0f,
        .depth_speed = 46.0f,
        .scale = 1.34f,
        .hitstun_scale = 0.45f,
        .heavy_only_knockdown = true,
        .melee_attack = ATTACK_BOSS_SWING,
        .melee_cooldown = 1.2f,
        .charge_attack = ATTACK_BOSS_CHARGE,
        .charge_cooldown = 5.0f,
        .slam_attack = ATTACK_BOSS_SLAM,
        .slam_cooldown = 5.5f,
        .summon_type = ENEMY_TOSSER,
        .max_summons = 2,
        .score_value = 5000,
        .drop = PICKUP_NONE,
        .drop_chance = 0.0f,
        .is_boss = true,
        .look =
        {
            .skin =
            {
                210, 168, 130, 255
            }
            ,
            .hair =
            {
                200, 200, 205, 255
            }
            ,
            .top =
            {
                232, 226, 210, 255
            }
            ,
            .top_accent =
            {
                200, 40, 50, 255
            }
            ,
            .bottom =
            {
                232, 226, 210, 255
            }
            ,
            .shoes =
            {
                60, 36, 30, 255
            }
            ,
            .accent =
            {
                50, 40, 40, 255
            }
            ,
            .hair_style = HAIR_SHORT,
            .headwear = HEADWEAR_FEDORA,
            .weapon = WEAPON_CANE,
            .bulk = 1.3f,
            .beard = true,
        }
        ,
    }
    ,
}
;

const fighter_def_t *roster_get_fighter(const fighter_id_t fighter)
{
    if (fighter < 0 || fighter >= FIGHTER_COUNT)
    {
        return &fighter_defs[FIGHTER_ROOK];
    }
    return &fighter_defs[fighter];
}

const enemy_def_t *roster_get_enemy(const enemy_type_t type)
{
    if (type < 0 || type >= ENEMY_TYPE_COUNT)
    {
        return &enemy_defs[ENEMY_PUNK];
    }
    return &enemy_defs[type];
}

const rig_look_t *roster_get_look(const entity_t *const entity)
{
    if (entity->kind == ENTITY_KIND_PLAYER)
    {
        return &roster_get_fighter(entity->fighter_id)->look;
    }
    return &roster_get_enemy(entity->enemy_type)->look;
}

const char *roster_get_name(const entity_t *const entity)
{
    if (entity->kind == ENTITY_KIND_PLAYER)
    {
        return roster_get_fighter(entity->fighter_id)->name;
    }
    return roster_get_enemy(entity->enemy_type)->name;
}
