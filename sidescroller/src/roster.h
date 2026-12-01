/*
 * roster.h
 * ----------------------------------------------------------------------------
 * Character data: the four playable fighters and every enemy archetype.
 * Pure data tables; the systems (fighter.c, ai.c, rig.c) read them.
 * ----------------------------------------------------------------------------
 */

#ifndef ROSTER_H
#define ROSTER_H

#include <stdbool.h>

#include "entity.h"
#include "rig.h"

typedef struct fighter_def_s
{
    const char *name;
    const char *tagline;
    const char *special_name;
    int         max_health;
    float       walk_speed;
    float       run_speed;
    float       depth_speed;
    float       jump_speed;
    float       damage_scale;
    float       reach_scale;
    float       attack_speed_scale;
    int         stat_power;          /* 1..5, select screen bars only       */
    int         stat_speed;
    int         stat_range;
    attack_id_t special_attack;
    Color       hud_color;
    rig_look_t  look;
} fighter_def_t;

typedef struct enemy_def_s
{
    const char   *name;
    int           max_health;
    float         walk_speed;
    float         depth_speed;
    float         scale;
    float         hitstun_scale;      /* < 1 recovers from hits faster       */
    bool          heavy_only_knockdown;/* only HEAVY hits knock it down      */

    /* Attacks the AI may use (ATTACK_NONE = not available) and the minimum
     * time between uses. */
    attack_id_t   melee_attack;
    float         melee_cooldown;
    float         chain_chance;       /* chance to continue a combo string   */
    attack_id_t   charge_attack;
    float         charge_cooldown;
    attack_id_t   slam_attack;
    float         slam_cooldown;
    attack_id_t   ranged_attack;
    float         ranged_cooldown;

    enemy_type_t  summon_type;        /* ENEMY_TYPE_COUNT = never summons    */
    int           max_summons;

    int           score_value;
    pickup_type_t drop;
    float         drop_chance;
    bool          is_boss;
    rig_look_t    look;
} enemy_def_t;

const fighter_def_t *roster_get_fighter(fighter_id_t fighter);
const enemy_def_t   *roster_get_enemy(enemy_type_t type);

/* Look of whatever fighter entity this is (player or enemy). */
const rig_look_t *roster_get_look(const entity_t *entity);

/* Display name of a fighter entity (HUD, boss bar). */
const char *roster_get_name(const entity_t *entity);

#endif /* ROSTER_H */
