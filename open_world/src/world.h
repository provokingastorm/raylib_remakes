/*
 * world.h
 * ----------------------------------------------------------------------------
 * Small things that live in the world between the big systems: pickups
 * (cash, dropped guns, first aid, armor), thrown grenades, and ambient
 * emitters such as chimney smoke.
 * ----------------------------------------------------------------------------
 */

#ifndef WORLD_H
#define WORLD_H

#include "raylib.h"
#include "entity.h"

entity_t *world_spawn_pickup(game_t *game, pickup_kind_t kind, weapon_id_t weapon, int amount,
                             Vector3 position, float lifetime);

/* Place the fixed assault rifle and shotgun pickups for a new world. */
void world_spawn_starter_weapons(game_t *game);

/* What a person leaves behind: their gun, some cash, sometimes first aid. */
void world_drop_loot(game_t *game, const entity_t *victim);

void world_throw_grenade(game_t *game, entity_t *thrower, Vector3 from, Vector3 velocity);

/* Pickups (bob, collect, expire), grenades, ambient emitters. */
void world_update(game_t *game, float delta_seconds);

/* Chimney smoke and other scenery effects around the camera (a co-op
 * client runs only this part). */
void world_ambient(game_t *game, float delta_seconds);

/* What a pickup is, for the HUD prompt. */
const char *world_pickup_name(const entity_t *pickup);

#endif /* WORLD_H */
