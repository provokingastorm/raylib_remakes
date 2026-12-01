/*
 * player.h
 * ----------------------------------------------------------------------------
 * The player character: turning the virtual controller into the same
 * ctl_* fields every NPC uses, plus everything only the player does:
 * aiming through the crosshair, getting in and out of cars (pulling the
 * driver out if need be), talking to contacts, shopping, and the loadout
 * that is saved between sessions.
 *
 * The autopilot
 *   With ENTITY_FLAG_AUTOPILOT set, a simple bot plays instead of the
 *   keyboard: it walks to contacts, reads through dialogue, steals cars,
 *   drives with the traffic AI, and shoots whatever is hostile.  --verify
 *   uses it to play every mission start to finish, and --capture uses it to
 *   stage screenshots.
 * ----------------------------------------------------------------------------
 */

#ifndef PLAYER_H
#define PLAYER_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"

typedef enum interaction_e
{
    INTERACTION_NONE = 0,
    INTERACTION_ENTER_CAR,
    INTERACTION_EXIT_CAR,
    INTERACTION_CONTACT,
    INTERACTION_SHOP
} interaction_t;

/* Creates the player at a spot with the saved loadout. */
entity_t *player_spawn(game_t *game, Vector3 position, float yaw);

/* Input (or the autopilot) -> controls.  One fixed step. */
void player_update(game_t *game, float delta_seconds);

/* What pressing interact would do right now, with a prompt line. */
interaction_t player_interaction(game_t *game, char *prompt, int prompt_size);

/* Copies weapons, ammo and armor to / from the save. */
void player_store_loadout(game_t *game);
void player_apply_loadout(game_t *game, entity_t *player);

#endif /* PLAYER_H */
