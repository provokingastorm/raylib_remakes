/*
 * netgame.h
 * ----------------------------------------------------------------------------
 * Co-op over UDP: one host runs the world, up to MAX_PLAYERS - 1 clients
 * join it.
 *
 * Who does what
 *   The host runs the whole simulation exactly as offline play does, with
 *   one player character per slot (game->players).  A client runs no
 *   simulation at all: it keeps a mirror of the host's entity array,
 *   renders it, plays effects, and sends its controls.
 *
 *   Client -> host, every rendered frame (~60 Hz), one small datagram:
 *     the virtual controller (held buttons, a running count of presses per
 *     button so a lost packet never loses a press), the camera's look and
 *     aim ray, and the latest shop order.
 *
 *   Host -> each client, every NET_SNAPSHOT_STEPS steps (20 Hz): a
 *   snapshot, split into datagrams of at most NET_MAX_PACKET bytes.  Each
 *   datagram is a list of self-contained chunks, so they can arrive in any
 *   order and a lost one costs only what it carried:
 *     STATE     clock, crew roster, money and story progress, heat,
 *               mission, hideouts, and the client's own ammo
 *     MESSAGE   reliable messages (notices, banners, hit markers ...),
 *               resent until the client acknowledges them
 *     DESTROY   entities freed recently (sent for a second, redundantly)
 *     EVENT     effects and sounds since the last snapshot near the client
 *     ENTITY    one person, car, pickup or grenade near the client
 *
 * Handles
 *   The client mirrors the host's slots one for one, so an entity handle
 *   (index + generation) means the same thing on both machines.  Its own
 *   particles live in the slots above MAX_SIM_ENTITIES.
 *
 * Both machines must run the same build: the city is generated from the
 * same seed on each, and HELLO carries a fingerprint that must match.
 * ----------------------------------------------------------------------------
 */

#ifndef NETGAME_H
#define NETGAME_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"
#include "input.h"
#include "net.h"

#define NET_MAX_PACKET        1200
#define NET_MAX_CLIENTS       (MAX_PLAYERS - 1)
#define NET_MAX_EVENTS        512
#define NET_OUTBOX            64
#define NET_MESSAGE_BYTES     200
#define NET_DESTROY_HISTORY   512

typedef enum net_role_e
{
    NET_ROLE_OFFLINE = 0,
    NET_ROLE_HOST,
    NET_ROLE_CLIENT
} net_role_t;

/* Effects and sounds the host replays on clients. */
typedef enum net_event_kind_e
{
    NET_EVENT_TRACER = 0,   /* a: from, b: to, color                          */
    NET_EVENT_MUZZLE,       /* a: muzzle, b: direction, shooter               */
    NET_EVENT_SHELL,        /* a: position, b: side                           */
    NET_EVENT_IMPACT,       /* a: point, b: normal, count: flesh              */
    NET_EVENT_SPARKS,       /* a: point, b: normal, count                     */
    NET_EVENT_GLASS,        /* a: point, count                                */
    NET_EVENT_EXPLOSION,    /* a: position, value: radius                     */
    NET_EVENT_TEXT,         /* a: position, text, color                       */
    NET_EVENT_RING,         /* a: position, color, value: size                */
    NET_EVENT_SOUND,        /* a: position, count: sfx, value: volume, value2 */
    NET_EVENT_SOUND_2D      /* count: sfx, value2: pitch variation; everyone  */
} net_event_kind_t;

typedef struct net_event_s
{
    unsigned char kind;
    short         shooter;  /* entity index or -1                             */
    int           count;
    Vector3       a;
    Vector3       b;
    Color         color;
    float         value;
    float         value2;
    char          text[PARTICLE_TEXT_LENGTH];
} net_event_t;

/* Reliable host -> client messages. */
typedef enum net_message_kind_e
{
    NET_MESSAGE_NOTICE = 0, /* color, text                                    */
    NET_MESSAGE_BANNER,     /* color, title \0 text                           */
    NET_MESSAGE_SUBTITLE,   /* seconds, text                                  */
    NET_MESSAGE_HIT_MARKER, /* kill, headshot                                 */
    NET_MESSAGE_DAMAGE,     /* source position                                */
    NET_MESSAGE_SHAKE,      /* strength                                       */
    NET_MESSAGE_ENDING,     /* the story is over: roll the credits            */
    NET_MESSAGE_RESPAWNED   /* snap the camera to the new body                */
} net_message_kind_t;

typedef struct net_message_s
{
    unsigned int  id;
    unsigned char kind;
    int           length;
    unsigned char data[NET_MESSAGE_BYTES];
} net_message_t;

/* Host side: one per connected client. */
typedef struct net_client_s
{
    bool          connected;
    net_address_t address;
    int           slot;
    float         silence;                          /* seconds since a packet */
    unsigned int  input_sequence;
    unsigned char press_count[INPUT_BUTTON_COUNT];
    unsigned char weapon_count;
    unsigned int  buy_sequence;
    net_message_t outbox[NET_OUTBOX];
    unsigned int  next_message;                     /* id of the next message */
    unsigned int  acked_message;                    /* all ids <= this arrived */
} net_client_t;

typedef struct net_destroyed_s
{
    unsigned short index;
    unsigned short generation;
    unsigned int   tick;
} net_destroyed_t;

typedef struct net_state_s
{
    net_role_t   role;
    net_socket_t socket;
    char         name[PLAYER_NAME_LENGTH];
    char         status[128];        /* connection problems, for the title    */
    char         join_text[96];      /* host: "friends join at ..."           */
    bool         in_world_step;      /* host: effects now get replicated      */
    unsigned int bytes_sent;
    unsigned int bytes_received;
    float        rate_timer;
    unsigned int rate_sent;          /* bytes/s over the last second          */
    unsigned int rate_received;
    unsigned int rate_sent_count;
    unsigned int rate_received_count;

    /* ---- Host -------------------------------------------------------- */
    net_client_t    clients[NET_MAX_CLIENTS];
    unsigned int    tick;            /* snapshots sent                        */
    int             step_counter;
    net_event_t     events[NET_MAX_EVENTS];
    int             event_count;
    net_destroyed_t destroyed[NET_DESTROY_HISTORY];
    int             destroyed_next;

    /* ---- Client ------------------------------------------------------ */
    net_address_t server;
    bool          welcomed;
    bool          has_snapshot;
    float         connect_timer;     /* seconds spent trying to connect       */
    float         hello_timer;
    float         silence;
    unsigned int  input_sequence;
    unsigned char press_count[INPUT_BUTTON_COUNT];
    unsigned char weapon_count;
    int           weapon_slot;       /* the slot that went with weapon_count  */
    unsigned int  last_tick;         /* newest snapshot seen                  */
    float         snapshot_age;      /* seconds since it arrived              */
    unsigned int  messages_done;     /* every message id <= this was handled  */
    unsigned int  buy_sequence;
    int           buy_item;
    unsigned int  seen_tick[MAX_SIM_ENTITIES];
    float         send_timer;
    int           server_slot_count; /* players the host reports              */
    unsigned int  events_received;   /* counters for the co-op test           */
    unsigned int  messages_received;
    unsigned int  snapshots_received;
    float         simulated_loss;    /* testing: drop this share of sends     */
} net_state_t;

/* ---- Lifetime --------------------------------------------------------------- */

/* Opens the host socket.  The world must already be running (game_new or
 * game_continue).  False if the port is taken. */
bool netgame_host_start(game_t *game, unsigned short port);

/* Starts connecting to a host ("address" or "address:port").  The game
 * switches to playing once the host answers.  False if the address does
 * not resolve. */
bool netgame_join(game_t *game, const char *address, const char *name);

/* Says goodbye to the other side and closes the socket.  A client goes
 * back to the title with `reason` (may be NULL) on it. */
void netgame_stop(game_t *game, const char *reason);

/* ---- Per frame ----------------------------------------------------------------- */

/* Reads every waiting datagram: inputs on the host, snapshots on a
 * client.  Also notices silent peers. */
void netgame_receive(game_t *game, float frame_seconds);

/* Host: after each world step; sends snapshots every NET_SNAPSHOT_STEPS. */
void netgame_host_after_step(game_t *game);

/* Client: one fixed step of everything a client simulates by itself
 * (effects, walk cycles, timers) plus gathering presses for the host. */
void netgame_client_step(game_t *game, float delta_seconds);

/* Client: sends this frame's controls. */
void netgame_client_send(game_t *game, float frame_seconds);

/* Client: places a shop order (the host checks it and pays for it). */
void netgame_client_buy(game_t *game, int item);

/* ---- Hooks the simulation calls --------------------------------------- */

bool netgame_is_host(const game_t *game);
bool netgame_is_client(const game_t *game);

/* True while effects and sounds should be recorded for clients. */
bool netgame_recording(const game_t *game);
void netgame_record(game_t *game, const net_event_t *event);

/* An entity slot was freed (entity.c). */
void netgame_entity_freed(game_t *game, int index, unsigned int generation);

/* Sends a reliable message to the client in `slot`, or to every client
 * when slot is -1. */
void netgame_send_message(game_t *game, int slot, net_message_kind_t kind, const void *data, int length);

/* The HUD's notices, banners and subtitles, sent to every client. */
void netgame_broadcast_notice(game_t *game, const char *text, Color color);
void netgame_broadcast_banner(game_t *game, const char *title, const char *text, Color color);
void netgame_broadcast_subtitle(game_t *game, const char *text, float seconds);

/* Player feedback, routed to whichever machine that player sits at. */
void netgame_hit_marker(game_t *game, const entity_t *shooter, bool kill, bool headshot);
void netgame_player_hurt(game_t *game, const entity_t *victim, Vector3 from, float shake);
void netgame_player_notice(game_t *game, const entity_t *player, const char *text, Color color);

/* Bytes per second each way, for the debug overlay. */
void netgame_rates(const game_t *game, unsigned int *sent, unsigned int *received);

#endif /* NETGAME_H */
