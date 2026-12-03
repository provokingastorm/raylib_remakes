/*
 * combat.h
 * ----------------------------------------------------------------------------
 * The rules of violence, in one place: what a bullet hits, what damage does
 * to people and cars, explosions, who is hostile to whom, and the side
 * effects every shot or kill has on the rest of the game (AI hearing it,
 * police attention, gang grudges, loot, stats, HUD feedback).
 * ----------------------------------------------------------------------------
 */

#ifndef COMBAT_H
#define COMBAT_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"

typedef enum damage_kind_e
{
    DAMAGE_BULLET = 0,
    DAMAGE_EXPLOSION,
    DAMAGE_VEHICLE, /* run over                                       */
    DAMAGE_FALL,    /* bailing out of a fast car                      */
    DAMAGE_FIRE
}
damage_kind_t;

typedef struct combat_hit_s
{
    bool hit;
    float distance;
    Vector3 point;
    Vector3 normal;
    int box; /* city box hit; -1 when the hit was an entity or no city box */
    entity_t *entity; /* person or vehicle hit; NULL = the city         */
    bool headshot;
}
combat_hit_t;

/* Nearest of: city boxes that block shots, people, vehicles.  `ignore` (may
 * be NULL) is skipped, along with the vehicle it sits in. */
combat_hit_t combat_raycast(game_t *game, Vector3 origin, Vector3 dir, float max_distance,
                            const entity_t *ignore);

void combat_damage_human(game_t *game, entity_t *victim, float amount, entity_handle_t attacker,
                         Vector3 point, Vector3 direction, bool headshot, damage_kind_t kind);

void combat_damage_vehicle(game_t *game, entity_t *vehicle, float amount, entity_handle_t attacker,
                           Vector3 point);

/* Damage and shove falling off with distance, blocked by walls. */
void combat_explosion(game_t *game, Vector3 position, float radius, float damage,
                      entity_handle_t attacker);

/* A shot was fired: everyone in earshot reacts. */
void combat_gunfire(game_t *game, entity_t *shooter, Vector3 position, float radius);

/* Does `a` want to attack `b`? */
bool combat_hostile(const game_t *game, const entity_t *a, const entity_t *b);

#endif /* COMBAT_H */
