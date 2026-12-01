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
#include "input.h"

typedef enum interaction_e
{
    INTERACTION_NONE = 0,
    INTERACTION_ENTER_CAR,
    INTERACTION_EXIT_CAR,
    INTERACTION_CONTACT,
    INTERACTION_SHOP
} interaction_t;

/* One fixed step of one player's controls.  The local player's command is
 * built from the virtual controller and the camera; a co-op client's
 * arrives over the network (netgame.c). */
typedef struct player_cmd_s
{
    bool    active;                       /* false: in a menu, hands off     */
    Vector2 move;                         /* x right, y forward, -1 .. 1     */
    float   accelerate;
    float   brake;
    bool    held[INPUT_BUTTON_COUNT];
    bool    pressed[INPUT_BUTTON_COUNT];  /* latched until a step uses them  */
    int     weapon_slot;                  /* 1..5 picked, else 0             */
    float   yaw;                          /* camera look                     */
    float   pitch;
    Vector3 aim_offset;                   /* camera aim origin - the player  */
    Vector3 aim_dir;
    Vector3 view_position;                /* camera, for "is it on screen"   */
    Vector3 view_forward;
} player_cmd_t;

/* A seat in the crew.  Slot 0 is whoever runs the world (the host, or the
 * only player offline); co-op clients take the others. */
typedef struct player_slot_s
{
    bool            active;
    bool            remote;               /* driven by a network client      */
    int             client;               /* netgame client index            */
    entity_handle_t entity;
    char            name[PLAYER_NAME_LENGTH];
    Color           color;
    player_cmd_t    cmd;
    float           death_timer;          /* > 0 while the death card is up  */
    bool            owned[WEAPON_COUNT];  /* loadout kept across deaths      */
    int             ammo[WEAPON_COUNT];
    float           armor;
} player_slot_t;

/* Creates the player of `slot` at a spot with that slot's loadout. */
entity_t *player_spawn(game_t *game, int slot, Vector3 position, float yaw);

/* Commands (or the autopilot) -> controls for every player.  One step. */
void player_update(game_t *game, float delta_seconds);

/* What the interact button would do for the local player right now; writes
 * the prompt text.  `player_interaction_for` asks for any player. */
interaction_t player_interaction(game_t *game, char *prompt, int prompt_size);
interaction_t player_interaction_for(game_t *game, const entity_t *player, char *prompt,
                                     int prompt_size);

/* True when crouching right now would take cover (a low crate, barrier,
 * barrel, planter or hedge within reach).
 *
 * Cover: crouch next to one to hug it.  Left / right slides along the
 * face and a little past each end to peek round; aiming or firing pops up
 * over the top; crouch again, jump, sprint or walk away to leave. */
bool player_cover_available(const game_t *game, const entity_t *player);

/* Loadout <-> a player slot.  Slot 0's loadout is also the saved one. */
void player_store_loadout(game_t *game, int slot);
void player_apply_loadout(game_t *game, int slot, entity_t *player);
void player_slot_reset_loadout(game_t *game, int slot);

/* The local player's command from the controller and camera. */
void player_local_cmd(game_t *game, player_cmd_t *cmd);

/* Clears the one-step presses after a step has seen them. */
void player_cmd_end_step(player_cmd_t *cmd);

#endif /* PLAYER_H */
