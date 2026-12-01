/*
 * netgame.c
 * ----------------------------------------------------------------------------
 * The co-op protocol (see netgame.h for the design).
 *
 *   1. Byte packing        little endian writer / reader
 *   2. Lifetime            host, join, stop
 *   3. Host                welcoming, inputs, snapshots
 *   4. Client              snapshots in, controls out, local effects
 *   5. Hooks               what the simulation calls while hosting
 * ----------------------------------------------------------------------------
 */

#include "netgame.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "camera.h"
#include "game.h"
#include "human.h"
#include "hud.h"
#include "mission.h"
#include "particles.h"
#include "player.h"
#include "save.h"
#include "screens.h"
#include "vehicle.h"
#include "weapon.h"
#include "world.h"

#define NET_MAGIC            0x50434F32u   /* "PCO2" */
#define NET_PROTOCOL         2u
#define CONNECT_SECONDS      10.0f
#define HELLO_INTERVAL       0.5f
#define SEND_INTERVAL        (1.0f / 61.0f)
#define ENTITY_EXPIRE_TICKS  16u           /* unseen this long: gone         */
#define DESTROY_KEEP_TICKS   24u           /* freed slots repeated this long */
#define POSITION_SCALE       32.0f         /* 1/32 m                         */

typedef enum packet_type_e
{
    PACKET_HELLO = 1,
    PACKET_WELCOME,
    PACKET_REJECT,
    PACKET_INPUT,
    PACKET_SNAPSHOT,
    PACKET_BYE
} packet_type_t;

typedef enum chunk_type_e
{
    CHUNK_END = 0,
    CHUNK_STATE,
    CHUNK_MESSAGE,
    CHUNK_DESTROY,
    CHUNK_EVENT,
    CHUNK_ENTITY
} chunk_type_t;

/* ========================================================================== */
/* 1. Byte packing                                                            */
/* ========================================================================== */

typedef struct writer_s
{
    unsigned char *data;
    int            size;
    int            capacity;
    bool           overflow;
} writer_t;

typedef struct reader_s
{
    const unsigned char *data;
    int                  size;
    int                  at;
    bool                 overflow;
} reader_t;

static void w_bytes(writer_t *const w, const void *const bytes, const int count)
{
    if (w->size + count > w->capacity)
    {
        w->overflow = true;
        return;
    }
    memcpy(w->data + w->size, bytes, (size_t)count);
    w->size += count;
}

static void w_u8(writer_t *const w, const unsigned int value)
{
    const unsigned char byte = (unsigned char)(value & 0xFFu);
    w_bytes(w, &byte, 1);
}

static void w_u16(writer_t *const w, const unsigned int value)
{
    const unsigned char bytes[2] = { (unsigned char)(value & 0xFFu), (unsigned char)((value >> 8) & 0xFFu) };
    w_bytes(w, bytes, 2);
}

static void w_u32(writer_t *const w, const unsigned int value)
{
    const unsigned char bytes[4] = { (unsigned char)(value & 0xFFu), (unsigned char)((value >> 8) & 0xFFu),
                                     (unsigned char)((value >> 16) & 0xFFu),
                                     (unsigned char)((value >> 24) & 0xFFu) };
    w_bytes(w, bytes, 4);
}

static void w_i16(writer_t *const w, const int value)
{
    const int clamped = value < -32768 ? -32768 : (value > 32767 ? 32767 : value);
    w_u16(w, (unsigned int)(clamped & 0xFFFF));
}

static void w_i8(writer_t *const w, const int value)
{
    const int clamped = value < -128 ? -128 : (value > 127 ? 127 : value);
    w_u8(w, (unsigned int)(clamped & 0xFF));
}

static void w_f32(writer_t *const w, const float value)
{
    unsigned int bits;
    memcpy(&bits, &value, sizeof(bits));
    w_u32(w, bits);
}

/* Quantized helpers. */
static void w_unit(writer_t *const w, const float value, const float max_value)
{
    const float t = max_value > 0.0f ? value / max_value : 0.0f;
    const float clamped = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    w_u8(w, (unsigned int)(clamped * 255.0f + 0.5f));
}

static void w_signed(writer_t *const w, const float value, const float max_value)
{
    const float t = value / max_value;
    const float clamped = t < -1.0f ? -1.0f : (t > 1.0f ? 1.0f : t);
    w_i8(w, (int)lroundf(clamped * 127.0f));
}

static void w_pos(writer_t *const w, const Vector3 p)
{
    w_i16(w, (int)lroundf(p.x * POSITION_SCALE));
    w_i16(w, (int)lroundf(p.y * POSITION_SCALE));
    w_i16(w, (int)lroundf(p.z * POSITION_SCALE));
}

static void w_vec3(writer_t *const w, const Vector3 v)
{
    w_f32(w, v.x);
    w_f32(w, v.y);
    w_f32(w, v.z);
}

static void w_angle(writer_t *const w, const float angle)
{
    float t = fmodf(angle, 2.0f * PI);
    if (t < 0.0f)
    {
        t += 2.0f * PI;
    }
    w_u16(w, (unsigned int)(t / (2.0f * PI) * 65535.0f + 0.5f));
}

static void w_color(writer_t *const w, const Color c)
{
    w_u8(w, c.r);
    w_u8(w, c.g);
    w_u8(w, c.b);
    w_u8(w, c.a);
}

static void w_handle(writer_t *const w, const entity_handle_t h)
{
    w_i16(w, h.index);
    w_u16(w, h.generation & 0xFFFFu);
}

static void w_string(writer_t *const w, const char *const text)
{
    const size_t length = text != NULL ? strlen(text) : 0u;
    const int count = length > 200u ? 200 : (int)length;
    w_u8(w, (unsigned int)count);
    w_bytes(w, text, count);
}

static const unsigned char *r_take(reader_t *const r, const int count)
{
    if (r->at + count > r->size)
    {
        r->overflow = true;
        r->at = r->size;
        return NULL;
    }
    const unsigned char *const at = r->data + r->at;
    r->at += count;
    return at;
}

static unsigned int r_u8(reader_t *const r)
{
    const unsigned char *const b = r_take(r, 1);
    return b != NULL ? b[0] : 0u;
}

static unsigned int r_u16(reader_t *const r)
{
    const unsigned char *const b = r_take(r, 2);
    return b != NULL ? (unsigned int)b[0] | ((unsigned int)b[1] << 8) : 0u;
}

static unsigned int r_u32(reader_t *const r)
{
    const unsigned char *const b = r_take(r, 4);
    return b != NULL ? (unsigned int)b[0] | ((unsigned int)b[1] << 8) | ((unsigned int)b[2] << 16) |
                           ((unsigned int)b[3] << 24)
                     : 0u;
}

static int r_i16(reader_t *const r)
{
    const unsigned int value = r_u16(r);
    return value >= 32768u ? (int)value - 65536 : (int)value;
}

static int r_i8(reader_t *const r)
{
    const unsigned int value = r_u8(r);
    return value >= 128u ? (int)value - 256 : (int)value;
}

static float r_f32(reader_t *const r)
{
    const unsigned int bits = r_u32(r);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return isfinite(value) ? value : 0.0f;
}

static float r_unit(reader_t *const r, const float max_value)
{
    return (float)r_u8(r) / 255.0f * max_value;
}

static float r_signed(reader_t *const r, const float max_value)
{
    return (float)r_i8(r) / 127.0f * max_value;
}

static Vector3 r_pos(reader_t *const r)
{
    Vector3 p;
    p.x = (float)r_i16(r) / POSITION_SCALE;
    p.y = (float)r_i16(r) / POSITION_SCALE;
    p.z = (float)r_i16(r) / POSITION_SCALE;
    return p;
}

static Vector3 r_vec3(reader_t *const r)
{
    Vector3 v;
    v.x = r_f32(r);
    v.y = r_f32(r);
    v.z = r_f32(r);
    return v;
}

static float r_angle(reader_t *const r)
{
    return wrap_angle((float)r_u16(r) / 65535.0f * 2.0f * PI);
}

static Color r_color(reader_t *const r)
{
    Color c;
    c.r = (unsigned char)r_u8(r);
    c.g = (unsigned char)r_u8(r);
    c.b = (unsigned char)r_u8(r);
    c.a = (unsigned char)r_u8(r);
    return c;
}

static entity_handle_t r_handle(reader_t *const r)
{
    entity_handle_t h;
    h.index = r_i16(r);
    h.generation = r_u16(r);
    if (h.index < 0 || h.index >= MAX_SIM_ENTITIES)
    {
        h.index = -1;
        h.generation = 0u;
    }
    return h;
}

static void r_string(reader_t *const r, char *const out, const int out_size)
{
    const int length = (int)r_u8(r);
    const unsigned char *const bytes = r_take(r, length);
    const int copy = bytes == NULL ? 0 : (length < out_size - 1 ? length : out_size - 1);
    if (copy > 0)
    {
        memcpy(out, bytes, (size_t)copy);
    }
    out[copy] = '\0';
}

static void begin_packet(writer_t *const w, unsigned char *const buffer, const packet_type_t type)
{
    w->data = buffer;
    w->size = 0;
    w->capacity = NET_MAX_PACKET;
    w->overflow = false;
    w_u32(w, NET_MAGIC);
    w_u8(w, (unsigned int)type);
}

static void send_packet(game_t *const game, const net_address_t *const to, const writer_t *const w)
{
    if (game->net.simulated_loss > 0.0f && (float)GetRandomValue(0, 9999) < game->net.simulated_loss * 10000.0f)
    {
        return;   /* --loss: pretend the network ate it */
    }
    if (!w->overflow && net_send(&game->net.socket, to, w->data, w->size))
    {
        game->net.bytes_sent += (unsigned int)w->size;
        game->net.rate_sent_count += (unsigned int)w->size;
    }
}

/* Same build, same city: anything else would desync silently. */
static unsigned int fingerprint(const game_t *const game)
{
    unsigned int hash = 2166136261u;
    const unsigned int parts[] = { NET_PROTOCOL,         (unsigned int)sizeof(entity_t),
                                   MAX_SIM_ENTITIES,     MAX_PLAYERS,
                                   MISSION_COUNT,        (unsigned int)game->city.box_count,
                                   (unsigned int)game->city.marker_count,
                                   (unsigned int)game->city.hideout_count };
    for (size_t index = 0; index < sizeof(parts) / sizeof(parts[0]); ++index)
    {
        hash = (hash ^ parts[index]) * 16777619u;
    }
    return hash;
}

/* ========================================================================== */
/* 2. Lifetime                                                                */
/* ========================================================================== */

bool netgame_is_host(const game_t *const game)
{
    return game->net.role == NET_ROLE_HOST;
}

bool netgame_is_client(const game_t *const game)
{
    return game->net.role == NET_ROLE_CLIENT;
}

bool netgame_host_start(game_t *const game, const unsigned short port)
{
    net_state_t *const net = &game->net;
    if (net->role != NET_ROLE_OFFLINE)
    {
        netgame_stop(game, NULL);
    }
    if (!net_socket_open(&net->socket, port))
    {
        snprintf(net->status, sizeof(net->status), "Could not open UDP port %u (already in use?)",
                 (unsigned int)port);
        return false;
    }
    net->role = NET_ROLE_HOST;
    net->tick = 0u;
    net->step_counter = 0;
    net->event_count = 0;
    net->destroyed_next = 0;
    memset(net->destroyed, 0, sizeof(net->destroyed));
    memset(net->clients, 0, sizeof(net->clients));
    net->status[0] = '\0';

    /* "Friends join at 192.168.1.20:27960" */
    net_address_t local[4];
    const int count = net_local_addresses(local, 4);
    if (count > 0)
    {
        local[0].port = port;
        char text[48];
        net_address_text(local[0], text, sizeof(text));
        snprintf(net->join_text, sizeof(net->join_text), "Co-op: friends join at %s", text);
    }
    else
    {
        snprintf(net->join_text, sizeof(net->join_text), "Co-op: hosting on port %u", (unsigned int)port);
    }
    hud_notify(game, net->join_text, CLITERAL(Color){ 140, 220, 255, 255 });
    return true;
}

bool netgame_join(game_t *const game, const char *const address, const char *const name)
{
    net_state_t *const net = &game->net;
    if (net->role != NET_ROLE_OFFLINE)
    {
        netgame_stop(game, NULL);
    }
    if (name != NULL && name[0] != '\0')
    {
        snprintf(net->name, sizeof(net->name), "%s", name);
    }
    if (!net_resolve(address, NET_DEFAULT_PORT, &net->server))
    {
        snprintf(net->status, sizeof(net->status), "Could not find \"%s\"", address);
        return false;
    }
    if (!net_socket_open(&net->socket, 0))
    {
        snprintf(net->status, sizeof(net->status), "Could not open a UDP socket");
        return false;
    }
    net->role = NET_ROLE_CLIENT;
    net->welcomed = false;
    net->has_snapshot = false;
    net->connect_timer = 0.0f;
    net->hello_timer = 0.0f;
    net->silence = 0.0f;
    net->input_sequence = 0u;
    memset(net->press_count, 0, sizeof(net->press_count));
    net->weapon_count = 0;
    net->weapon_slot = 0;
    net->last_tick = 0u;
    net->messages_done = 0u;
    net->buy_sequence = 0u;
    net->buy_item = -1;
    memset(net->seen_tick, 0, sizeof(net->seen_tick));
    char text[48];
    net_address_text(net->server, text, sizeof(text));
    snprintf(net->status, sizeof(net->status), "Connecting to %s ...", text);
    return true;
}

/* Back to an empty world on the title screen. */
static void client_reset_world(game_t *const game)
{
    entity_clear_all(game);
    game->player = ENTITY_HANDLE_NONE;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        game->players[slot].active = false;
        game->players[slot].entity = ENTITY_HANDLE_NONE;
    }
    game->local_slot = 0;
    game->paused = false;
    game->death_timer = 0.0f;
    game->ending_timer = 0.0f;
    mission_reset(game);
    heat_reset(game);
    hud_reset(game);
    save_read(game);   /* the title shows this machine's own save again */
    game_set_screen(game, GAME_SCREEN_TITLE);
}

void netgame_stop(game_t *const game, const char *const reason)
{
    net_state_t *const net = &game->net;
    unsigned char buffer[NET_MAX_PACKET];
    writer_t w;
    begin_packet(&w, buffer, PACKET_BYE);
    if (net->role == NET_ROLE_HOST)
    {
        for (int index = 0; index < NET_MAX_CLIENTS; ++index)
        {
            net_client_t *const client = &net->clients[index];
            if (client->connected)
            {
                send_packet(game, &client->address, &w);
                game_remove_player(game, client->slot);
                client->connected = false;
            }
        }
    }
    const bool was_client = net->role == NET_ROLE_CLIENT;
    if (was_client)
    {
        send_packet(game, &net->server, &w);
    }
    net_socket_close(&net->socket);
    net->role = NET_ROLE_OFFLINE;
    net->join_text[0] = '\0';
    net->in_world_step = false;
    if (reason != NULL)
    {
        snprintf(net->status, sizeof(net->status), "%s", reason);
    }
    else
    {
        net->status[0] = '\0';
    }
    if (was_client)
    {
        client_reset_world(game);
    }
}

void netgame_rates(const game_t *const game, unsigned int *const sent, unsigned int *const received)
{
    *sent = game->net.rate_sent;
    *received = game->net.rate_received;
}

/* ========================================================================== */
/* 3. Host                                                                    */
/* ========================================================================== */

static net_client_t *find_client(game_t *const game, const net_address_t *const address)
{
    for (int index = 0; index < NET_MAX_CLIENTS; ++index)
    {
        net_client_t *const client = &game->net.clients[index];
        if (client->connected && net_address_equal(client->address, *address))
        {
            return client;
        }
    }
    return NULL;
}

static void host_reject(game_t *const game, const net_address_t *const to, const char *const reason)
{
    unsigned char buffer[NET_MAX_PACKET];
    writer_t w;
    begin_packet(&w, buffer, PACKET_REJECT);
    w_string(&w, reason);
    send_packet(game, to, &w);
}

static void host_welcome(game_t *const game, const net_client_t *const client)
{
    unsigned char buffer[NET_MAX_PACKET];
    writer_t w;
    begin_packet(&w, buffer, PACKET_WELCOME);
    w_u8(&w, (unsigned int)client->slot);
    send_packet(game, &client->address, &w);
}

static void crew_notice(game_t *const game, const char *const text)
{
    const Color color = { 140, 220, 255, 255 };
    hud_notify(game, text, color);
    netgame_broadcast_notice(game, text, color);
}

static void host_drop(game_t *const game, net_client_t *const client, const char *const why)
{
    char text[96];
    snprintf(text, sizeof(text), "%s %s", game->players[client->slot].name, why);
    game_remove_player(game, client->slot);
    client->connected = false;
    crew_notice(game, text);
}

static void host_hello(game_t *const game, const net_address_t *const from, reader_t *const r)
{
    net_state_t *const net = &game->net;
    const unsigned int print = r_u32(r);
    char name[PLAYER_NAME_LENGTH];
    r_string(r, name, sizeof(name));
    net_client_t *const existing = find_client(game, from);
    if (existing != NULL)
    {
        host_welcome(game, existing);   /* our WELCOME got lost */
        return;
    }
    if (print != fingerprint(game))
    {
        host_reject(game, from, "Different game version: both players need the same build");
        return;
    }
    if (game->screen == GAME_SCREEN_TITLE || game_slot_player(game, 0) == NULL)
    {
        host_reject(game, from, "The host is not in a game right now");
        return;
    }
    for (int index = 0; index < NET_MAX_CLIENTS; ++index)
    {
        net_client_t *const client = &net->clients[index];
        if (client->connected)
        {
            continue;
        }
        const int slot = game_add_player(game, name, true, index);
        if (slot < 0)
        {
            break;
        }
        memset(client, 0, sizeof(*client));
        client->connected = true;
        client->address = *from;
        client->slot = slot;
        client->next_message = 1u;
        client->acked_message = 0u;
        host_welcome(game, client);
        char text[96];
        snprintf(text, sizeof(text), "%s joined the crew", game->players[slot].name);
        crew_notice(game, text);
        return;
    }
    host_reject(game, from, "The game is full");
}

static void host_input(game_t *const game, net_client_t *const client, reader_t *const r)
{
    const unsigned int sequence = r_u32(r);
    const unsigned int acked = r_u32(r);
    const unsigned int buy_sequence = r_u32(r);
    const int buy_item = (int)r_u8(r);
    if (sequence <= client->input_sequence && client->input_sequence != 0u)
    {
        return;   /* old or duplicated */
    }
    client->input_sequence = sequence;
    if (acked > client->acked_message && acked < client->next_message)
    {
        client->acked_message = acked;
    }

    player_slot_t *const seat = &game->players[client->slot];
    player_cmd_t *const cmd = &seat->cmd;
    cmd->active = r_u8(r) != 0u;
    cmd->move.x = r_signed(r, 1.0f);
    cmd->move.y = r_signed(r, 1.0f);
    cmd->accelerate = r_unit(r, 1.0f);
    cmd->brake = r_unit(r, 1.0f);
    const unsigned int held = r_u32(r);
    for (int button = 0; button < INPUT_BUTTON_COUNT; ++button)
    {
        cmd->held[button] = (held & (1u << button)) != 0u;
        const unsigned char count = (unsigned char)r_u8(r);
        /* Presses since the last packet we saw: none are lost with it. */
        if (count != client->press_count[button])
        {
            cmd->pressed[button] = true;
        }
        client->press_count[button] = count;
    }
    const unsigned char weapon_count = (unsigned char)r_u8(r);
    const int weapon_slot = (int)r_u8(r);
    if (weapon_count != client->weapon_count && weapon_slot > 0 && weapon_slot < WEAPON_COUNT)
    {
        cmd->weapon_slot = weapon_slot;
    }
    client->weapon_count = weapon_count;
    cmd->yaw = r_f32(r);
    cmd->pitch = r_f32(r);
    cmd->aim_offset = r_vec3(r);
    cmd->aim_dir = r_vec3(r);
    cmd->view_position = r_vec3(r);
    cmd->view_forward = r_vec3(r);
    if (r->overflow)
    {
        return;
    }
    /* Keep the aim ray sane whatever arrives. */
    const float length = sqrtf(cmd->aim_dir.x * cmd->aim_dir.x + cmd->aim_dir.y * cmd->aim_dir.y +
                               cmd->aim_dir.z * cmd->aim_dir.z);
    if (length < 0.5f || length > 1.5f)
    {
        cmd->aim_dir = yaw_forward(cmd->yaw);
    }
    if (fabsf(cmd->aim_offset.x) + fabsf(cmd->aim_offset.y) + fabsf(cmd->aim_offset.z) > 30.0f)
    {
        cmd->aim_offset = CLITERAL(Vector3){ 0.0f, 1.5f, 0.0f };
    }
    if (!cmd->active)
    {
        cmd->move = CLITERAL(Vector2){ 0.0f, 0.0f };
        cmd->accelerate = 0.0f;
        cmd->brake = 0.0f;
        memset(cmd->held, 0, sizeof(cmd->held));
    }

    /* A shop order, sent until we confirm it. */
    if (buy_sequence > client->buy_sequence)
    {
        client->buy_sequence = buy_sequence;
        entity_t *const player = game_slot_player(game, client->slot);
        if (player != NULL)
        {
            screens_shop_buy(game, player, buy_item);
        }
    }
}

static void host_packet(game_t *const game, const net_address_t *const from, reader_t *const r)
{
    const packet_type_t type = (packet_type_t)r_u8(r);
    if (type == PACKET_HELLO)
    {
        host_hello(game, from, r);
        return;
    }
    net_client_t *const client = find_client(game, from);
    if (client == NULL)
    {
        return;
    }
    client->silence = 0.0f;
    if (type == PACKET_INPUT)
    {
        host_input(game, client, r);
    }
    else if (type == PACKET_BYE)
    {
        host_drop(game, client, "left the crew");
    }
}

/* ---- Snapshot building ------------------------------------------------------ */

typedef struct snapshot_s
{
    game_t        *game;
    net_client_t  *client;
    unsigned char  buffer[NET_MAX_PACKET];
    writer_t       packet;
    int            packets;
} snapshot_t;

static void snapshot_begin(snapshot_t *const snap)
{
    begin_packet(&snap->packet, snap->buffer, PACKET_SNAPSHOT);
    w_u32(&snap->packet, snap->game->net.tick);
}

static void snapshot_flush(snapshot_t *const snap)
{
    if (snap->packet.size <= 9)
    {
        return;   /* header only */
    }
    w_u8(&snap->packet, CHUNK_END);
    send_packet(snap->game, &snap->client->address, &snap->packet);
    ++snap->packets;
    snapshot_begin(snap);
}

/* Appends one chunk, starting a new datagram when it would not fit. */
static void snapshot_add(snapshot_t *const snap, const writer_t *const chunk)
{
    if (chunk->overflow || chunk->size == 0)
    {
        return;
    }
    if (snap->packet.size + chunk->size + 1 > NET_MAX_PACKET)
    {
        snapshot_flush(snap);
    }
    w_bytes(&snap->packet, chunk->data, chunk->size);
}

static void write_handle_or_none(writer_t *const w, const game_t *const game, const entity_handle_t handle)
{
    w_handle(w, entity_from_handle_const(game, handle) != NULL ? handle : ENTITY_HANDLE_NONE);
}

static void write_state(snapshot_t *const snap, writer_t *const w)
{
    game_t *const game = snap->game;
    const net_client_t *const client = snap->client;
    const player_slot_t *const own = &game->players[client->slot];
    w_u8(w, CHUNK_STATE);
    w_u8(w, (unsigned int)client->slot);
    w_u32(w, client->buy_sequence);
    w_f32(w, game->clock_hours);
    w_u16(w, (unsigned int)game->day);

    /* The crew. */
    w_u8(w, (unsigned int)game_player_count(game));
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const player_slot_t *const seat = &game->players[slot];
        if (!seat->active)
        {
            continue;
        }
        w_u8(w, (unsigned int)slot);
        w_string(w, seat->name);
        w_color(w, seat->color);
        write_handle_or_none(w, game, seat->entity);
        w_f32(w, seat->death_timer);
    }

    /* Story progress (shared). */
    const progress_t *const p = &game->progress;
    w_u32(w, (unsigned int)p->money);
    w_u8(w, (unsigned int)p->missions_done);
    w_u8(w, p->finished_story ? 1u : 0u);
    unsigned int cleared = 0u;
    for (int index = 0; index < MAX_HIDEOUTS; ++index)
    {
        cleared |= p->hideout_cleared[index] ? (1u << index) : 0u;
    }
    w_u16(w, cleared);
    w_u32(w, (unsigned int)p->kills);
    w_u32(w, (unsigned int)p->headshots);
    w_u32(w, (unsigned int)p->deaths);
    w_u32(w, (unsigned int)p->shots);
    w_u32(w, (unsigned int)p->hits);
    w_u32(w, (unsigned int)p->cars_stolen);
    w_f32(w, p->play_seconds);

    /* Heat. */
    const heat_state_t *const heat = &game->heat;
    w_u8(w, (unsigned int)heat->level);
    w_f32(w, heat->evade_timer);
    w_f32(w, heat->evade_needed);
    w_f32(w, heat->flash);
    w_pos(w, heat->last_seen);

    /* The mission. */
    const mission_state_t *const m = &game->mission;
    w_u8(w, (unsigned int)m->phase);
    w_i8(w, m->active);
    w_u8(w, (unsigned int)m->step);
    w_f32(w, m->step_time);
    w_f32(w, m->phase_time);
    w_i8(w, m->dialogue_line);
    w_f32(w, m->dialogue_time);
    write_handle_or_none(w, game, m->car);
    write_handle_or_none(w, game, m->boss);
    w_u8(w, (unsigned int)m->cars_destroyed);
    w_u8(w, (unsigned int)m->cars_total);
    w_u8(w, (unsigned int)m->waves_sent);
    w_u32(w, (unsigned int)m->group);
    w_u16(w, (unsigned int)m->alive_count);
    w_string(w, m->fail_reason);

    /* Hideouts and gang tempers. */
    w_u8(w, (unsigned int)game->city.hideout_count);
    for (int index = 0; index < game->city.hideout_count; ++index)
    {
        w_u8(w, (game->turf.spawned[index] ? 1u : 0u) | (game->turf.alarmed[index] ? 2u : 0u));
        w_u8(w, (unsigned int)game->turf.alive[index]);
    }
    for (int faction = 0; faction < FACTION_COUNT; ++faction)
    {
        w_u8(w, (unsigned int)fminf(255.0f, game->faction_anger[faction]));
    }

    /* The client's own guns (only it needs the details). */
    const entity_t *const player = entity_from_handle_const(game, own->entity);
    w_u8(w, player != NULL ? 1u : 0u);
    if (player != NULL)
    {
        for (int weapon = 0; weapon < WEAPON_COUNT; ++weapon)
        {
            w_u8(w, player->owned[weapon] ? 1u : 0u);
            w_u16(w, (unsigned int)player->mag[weapon]);
            w_u16(w, (unsigned int)player->reserve[weapon]);
        }
        w_f32(w, player->reload_timer);
        w_f32(w, player->spread);
        w_f32(w, player->armor);
    }
}

static void write_entity(const game_t *const game, writer_t *const w, const entity_t *const e)
{
    const int index = (int)(e - game->entities);
    w_u8(w, CHUNK_ENTITY);
    w_u16(w, (unsigned int)index);
    w_u16(w, e->generation & 0xFFFFu);
    w_u8(w, (unsigned int)e->kind);
    w_u32(w, e->flags & ~ENTITY_FLAG_PENDING_DESTROY);
    w_pos(w, e->position);
    w_angle(w, e->yaw);
    w_i16(w, e->group);
    switch (e->kind)
    {
        case ENTITY_KIND_HUMAN:
            w_u8(w, (unsigned int)e->state);
            w_u8(w, (e->on_ground ? 1u : 0u) | (e->crouching ? 2u : 0u) | (e->aiming ? 4u : 0u) |
                        (e->sprinting ? 8u : 0u));
            w_unit(w, e->move_speed, 25.0f);
            w_signed(w, e->aim_pitch, 1.6f);
            w_unit(w, e->fall_angle, PI * 0.5f);
            w_angle(w, e->fall_yaw);
            w_unit(w, fmaxf(0.0f, e->hit_flash), 0.5f);
            w_u8(w, (unsigned int)fminf(255.0f, e->death_timer));
            w_u16(w, (unsigned int)fmaxf(0.0f, e->health));
            w_u16(w, (unsigned int)fmaxf(0.0f, e->max_health));
            w_u8(w, (unsigned int)fminf(255.0f, fmaxf(0.0f, e->armor)));
            w_u8(w, (unsigned int)e->faction);
            w_u8(w, (unsigned int)e->weapon);
            w_color(w, e->skin);
            w_color(w, e->shirt);
            w_color(w, e->pants);
            w_color(w, e->hair);
            w_u8(w, (unsigned int)e->outfit);
            write_handle_or_none(w, game, e->vehicle);
            w_u8(w, (unsigned int)e->seat);
            break;
        case ENTITY_KIND_VEHICLE:
            w_u8(w, (unsigned int)e->model);
            w_color(w, e->paint);
            w_signed(w, e->steer, 1.0f);
            w_i16(w, (int)lroundf(e->forward_speed * 100.0f));
            w_i16(w, (int)lroundf(e->velocity.x * 100.0f));
            w_i16(w, (int)lroundf(e->velocity.z * 100.0f));
            w_signed(w, e->body_pitch, 0.5f);
            w_signed(w, e->body_roll, 0.5f);
            w_unit(w, fmaxf(0.0f, e->burn_timer), CAR_BURN_SECONDS);
            w_i16(w, (int)e->wreck_timer);
            w_u16(w, (unsigned int)fmaxf(0.0f, e->health));
            w_u16(w, (unsigned int)fmaxf(0.0f, e->max_health));
            w_unit(w, fmaxf(0.0f, e->hit_flash), 0.5f);
            w_signed(w, e->ctl_throttle, 1.0f);
            w_u8(w, (e->horn_timer > 0.0f ? 1u : 0u));
            w_u8(w, (unsigned int)e->drive_mode);
            for (int seat = 0; seat <= MAX_SEATS; ++seat)
            {
                write_handle_or_none(w, game, e->occupants[seat]);
            }
            break;
        case ENTITY_KIND_PICKUP:
            w_u8(w, (unsigned int)e->pickup_kind);
            w_u8(w, (unsigned int)e->pickup_weapon);
            w_u16(w, (unsigned int)e->pickup_amount);
            w_f32(w, e->lifetime);
            break;
        case ENTITY_KIND_PROJECTILE:
            w_f32(w, e->spin);
            w_f32(w, e->fuse);
            break;
        default:
            break;
    }
}

static void write_event(writer_t *const w, const net_event_t *const e)
{
    w_u8(w, CHUNK_EVENT);
    w_u8(w, e->kind);
    w_pos(w, e->a);
    w_vec3(w, e->b);
    w_color(w, e->color);
    w_i16(w, e->count);
    w_f32(w, e->value);
    w_f32(w, e->value2);
    w_string(w, e->text);
}

/* Should this client hear about it at all? */
static bool relevant(const entity_t *const e, const Vector3 center, const game_t *const game)
{
    if (e->kind == ENTITY_KIND_NONE || e->kind == ENTITY_KIND_PARTICLE ||
        (e->flags & ENTITY_FLAG_PENDING_DESTROY) != 0u)
    {
        return false;
    }
    /* The crew, story targets and the cars the crew sits in go everywhere. */
    if ((e->flags & (ENTITY_FLAG_PLAYER | ENTITY_FLAG_BOSS)) != 0u ||
        ((e->flags & ENTITY_FLAG_MISSION) != 0u && e->group == game->mission.group && game->mission.group != 0))
    {
        return true;
    }
    if (e->kind == ENTITY_KIND_VEHICLE)
    {
        for (int seat = 0; seat <= MAX_SEATS; ++seat)
        {
            const entity_t *const rider = entity_from_handle_const(game, e->occupants[seat]);
            if (rider != NULL && (rider->flags & ENTITY_FLAG_PLAYER) != 0u)
            {
                return true;
            }
        }
    }
    const float dx = e->position.x - center.x;
    const float dz = e->position.z - center.z;
    const float distance_sq = dx * dx + dz * dz;
    float range = NET_RELEVANT_PEOPLE;
    if (e->kind == ENTITY_KIND_VEHICLE)
    {
        range = NET_RELEVANT_CARS;
    }
    else if (e->kind == ENTITY_KIND_PICKUP)
    {
        range = 120.0f;
    }
    return distance_sq < range * range;
}

static void host_send_snapshot(game_t *const game, net_client_t *const client)
{
    net_state_t *const net = &game->net;
    static snapshot_t snap;   /* ~1.3 KB, reused */
    snap.game = game;
    snap.client = client;
    snap.packets = 0;
    snapshot_begin(&snap);

    unsigned char scratch[NET_MAX_PACKET];
    writer_t chunk;
#define CHUNK_START() (chunk.data = scratch, chunk.size = 0, chunk.capacity = NET_MAX_PACKET - 16, chunk.overflow = false)

    CHUNK_START();
    write_state(&snap, &chunk);
    snapshot_add(&snap, &chunk);

    /* Reliable messages not yet acknowledged, oldest first. */
    for (unsigned int id = client->acked_message + 1u; id < client->next_message; ++id)
    {
        const net_message_t *const message = &client->outbox[id % NET_OUTBOX];
        if (message->id != id)
        {
            continue;
        }
        CHUNK_START();
        w_u8(&chunk, CHUNK_MESSAGE);
        w_u32(&chunk, message->id);
        w_u8(&chunk, message->kind);
        w_u8(&chunk, (unsigned int)message->length);
        w_bytes(&chunk, message->data, message->length);
        snapshot_add(&snap, &chunk);
    }

    /* Recently freed slots, a few per chunk. */
    CHUNK_START();
    int listed = 0;
    for (int index = 0; index < NET_DESTROY_HISTORY; ++index)
    {
        const net_destroyed_t *const d = &net->destroyed[index];
        if (d->tick == 0u || net->tick - d->tick > DESTROY_KEEP_TICKS)
        {
            continue;
        }
        if (listed == 0)
        {
            w_u8(&chunk, CHUNK_DESTROY);
            w_u8(&chunk, 0u);   /* count, patched below */
        }
        w_u16(&chunk, d->index);
        w_u16(&chunk, d->generation);
        ++listed;
        if (listed == 60)
        {
            chunk.data[1] = (unsigned char)listed;
            snapshot_add(&snap, &chunk);
            CHUNK_START();
            listed = 0;
        }
    }
    if (listed > 0)
    {
        chunk.data[1] = (unsigned char)listed;
        snapshot_add(&snap, &chunk);
    }

    const entity_t *const own = game_slot_player_const(game, client->slot);
    const Vector3 center = own != NULL ? own->position : game->city.spots[SPOT_SAFEHOUSE];

    /* Effects and sounds near the client. */
    for (int index = 0; index < net->event_count; ++index)
    {
        const net_event_t *const event = &net->events[index];
        if (event->kind != NET_EVENT_SOUND_2D)
        {
            const float dx = event->a.x - center.x;
            const float dz = event->a.z - center.z;
            if (dx * dx + dz * dz > NET_RELEVANT_EVENTS * NET_RELEVANT_EVENTS)
            {
                continue;
            }
        }
        CHUNK_START();
        write_event(&chunk, event);
        snapshot_add(&snap, &chunk);
    }

    /* Entities: the client's own character first, then everything near. */
    if (own != NULL)
    {
        CHUNK_START();
        write_entity(game, &chunk, own);
        snapshot_add(&snap, &chunk);
    }
    for (int index = 0; index < MAX_SIM_ENTITIES; ++index)
    {
        const entity_t *const e = &game->entities[index];
        if (e == own || !relevant(e, center, game))
        {
            continue;
        }
        /* Save bandwidth on what changes slowly or is far away: parked
         * cars and pickups every 4th snapshot, anything past 80 m every
         * other one (staggered by slot so the load stays even). */
        if ((e->flags & (ENTITY_FLAG_PLAYER | ENTITY_FLAG_BOSS)) == 0u)
        {
            const bool still = (e->kind == ENTITY_KIND_VEHICLE && fabsf(e->forward_speed) < 0.05f &&
                                e->burn_timer <= 0.0f && e->hit_flash <= 0.0f) ||
                               e->kind == ENTITY_KIND_PICKUP ||
                               (e->kind == ENTITY_KIND_HUMAN && e->state == HUMAN_STATE_DEAD &&
                                e->fall_angle >= PI * 0.5f - 0.01f);
            const float dx = e->position.x - center.x;
            const float dz = e->position.z - center.z;
            const bool far = dx * dx + dz * dz > 80.0f * 80.0f;
            if ((still && ((unsigned int)index + net->tick) % 4u != 0u) ||
                (far && ((unsigned int)index + net->tick) % 2u != 0u))
            {
                continue;
            }
        }
        CHUNK_START();
        write_entity(game, &chunk, e);
        snapshot_add(&snap, &chunk);
    }
#undef CHUNK_START
    snapshot_flush(&snap);
}

void netgame_host_after_step(game_t *const game)
{
    net_state_t *const net = &game->net;
    if (net->role != NET_ROLE_HOST)
    {
        return;
    }
    net->step_counter += 1;
    if (net->step_counter < NET_SNAPSHOT_STEPS)
    {
        return;
    }
    net->step_counter = 0;
    net->tick += 1u;
    for (int index = 0; index < NET_MAX_CLIENTS; ++index)
    {
        net_client_t *const client = &net->clients[index];
        if (client->connected)
        {
            host_send_snapshot(game, client);
        }
    }
    net->event_count = 0;
}

/* ========================================================================== */
/* 4. Client                                                                  */
/* ========================================================================== */

static void client_send_hello(game_t *const game)
{
    unsigned char buffer[NET_MAX_PACKET];
    writer_t w;
    begin_packet(&w, buffer, PACKET_HELLO);
    w_u32(&w, fingerprint(game));
    w_string(&w, game->net.name);
    send_packet(game, &game->net.server, &w);
}

static void read_state(game_t *const game, reader_t *const r, const bool newest)
{
    net_state_t *const net = &game->net;
    const int slot = (int)r_u8(r);
    const unsigned int buy_ack = r_u32(r);
    const float clock = r_f32(r);
    const int day = (int)r_u16(r);

    player_slot_t crew[MAX_PLAYERS];
    memset(crew, 0, sizeof(crew));
    const int count = (int)r_u8(r);
    for (int index = 0; index < count && !r->overflow; ++index)
    {
        const int at = (int)r_u8(r) % MAX_PLAYERS;
        player_slot_t *const seat = &crew[at];
        seat->active = true;
        r_string(r, seat->name, sizeof(seat->name));
        seat->color = r_color(r);
        seat->entity = r_handle(r);
        seat->death_timer = r_f32(r);
    }

    progress_t p = game->progress;
    p.money = (int)r_u32(r);
    p.missions_done = (int)r_u8(r);
    p.finished_story = r_u8(r) != 0u;
    const unsigned int cleared = r_u16(r);
    for (int index = 0; index < MAX_HIDEOUTS; ++index)
    {
        p.hideout_cleared[index] = (cleared & (1u << index)) != 0u;
    }
    p.kills = (int)r_u32(r);
    p.headshots = (int)r_u32(r);
    p.deaths = (int)r_u32(r);
    p.shots = (int)r_u32(r);
    p.hits = (int)r_u32(r);
    p.cars_stolen = (int)r_u32(r);
    p.play_seconds = r_f32(r);

    heat_state_t heat = game->heat;
    heat.level = (int)r_u8(r);
    heat.evade_timer = r_f32(r);
    heat.evade_needed = r_f32(r);
    heat.flash = r_f32(r);
    heat.last_seen = r_pos(r);

    mission_state_t m = game->mission;
    m.phase = (mission_phase_t)r_u8(r);
    m.active = r_i8(r);
    m.step = (int)r_u8(r);
    m.step_time = r_f32(r);
    m.phase_time = r_f32(r);
    m.dialogue_line = r_i8(r);
    m.dialogue_time = r_f32(r);
    m.car = r_handle(r);
    m.boss = r_handle(r);
    m.cars_destroyed = (int)r_u8(r);
    m.cars_total = (int)r_u8(r);
    m.waves_sent = (int)r_u8(r);
    m.group = (int)r_u32(r);
    m.alive_count = (int)r_u16(r);
    static char fail_reason[64];
    r_string(r, fail_reason, sizeof(fail_reason));

    turf_state_t turf = game->turf;
    const int hideouts = (int)r_u8(r);
    for (int index = 0; index < hideouts && index < MAX_HIDEOUTS; ++index)
    {
        const unsigned int bits = r_u8(r);
        turf.spawned[index] = (bits & 1u) != 0u;
        turf.alarmed[index] = (bits & 2u) != 0u;
        turf.alive[index] = (int)r_u8(r);
    }
    float anger[FACTION_COUNT];
    for (int faction = 0; faction < FACTION_COUNT; ++faction)
    {
        anger[faction] = (float)r_u8(r);
    }

    const bool has_loadout = r_u8(r) != 0u;
    bool owned[WEAPON_COUNT] = { false };
    int mag[WEAPON_COUNT] = { 0 };
    int reserve[WEAPON_COUNT] = { 0 };
    float reload_timer = 0.0f;
    float spread = 0.0f;
    float armor = 0.0f;
    if (has_loadout)
    {
        for (int weapon = 0; weapon < WEAPON_COUNT; ++weapon)
        {
            owned[weapon] = r_u8(r) != 0u;
            mag[weapon] = (int)r_u16(r);
            reserve[weapon] = (int)r_u16(r);
        }
        reload_timer = r_f32(r);
        spread = r_f32(r);
        armor = r_f32(r);
    }
    if (r->overflow || !newest)
    {
        return;
    }

    /* Everything parsed cleanly: take it. */
    game->local_slot = slot;
    if (buy_ack >= net->buy_sequence)
    {
        net->buy_item = -1;
    }
    game->clock_hours = clock;
    game->day = day;
    const int previous_count = net->server_slot_count;
    net->server_slot_count = count;
    for (int index = 0; index < MAX_PLAYERS; ++index)
    {
        player_slot_t *const seat = &game->players[index];
        seat->active = crew[index].active;
        seat->remote = index != slot;
        seat->entity = crew[index].entity;
        seat->color = crew[index].color;
        seat->death_timer = crew[index].death_timer;
        memcpy(seat->name, crew[index].name, sizeof(seat->name));
    }
    (void)previous_count;
    const entity_handle_t before = game->player;
    game->player = crew[slot].entity;
    game->death_timer = crew[slot].death_timer;
    game->progress = p;
    game->heat = heat;
    if (m.phase == MISSION_PHASE_BRIEFING && game->mission.phase != MISSION_PHASE_BRIEFING)
    {
        audio_play(game, SFX_MISSION_START, 0.0f);
    }
    m.fail_reason = fail_reason[0] != '\0' ? fail_reason : NULL;
    game->mission = m;
    game->turf = turf;
    memcpy(game->faction_anger, anger, sizeof(anger));

    entity_t *const player = game_player(game);
    if (has_loadout && player != NULL)
    {
        memcpy(player->owned, owned, sizeof(owned));
        memcpy(player->mag, mag, sizeof(mag));
        memcpy(player->reserve, reserve, sizeof(reserve));
        player->reload_timer = reload_timer;
        player->spread = spread;
        player->armor = armor;
    }
    if (player != NULL && !entity_handle_equals(before, game->player))
    {
        camera_snap(game);
    }
}

static void free_mirror(game_t *const game, const int index)
{
    entity_t *const e = &game->entities[index];
    e->kind = ENTITY_KIND_NONE;
    e->flags = ENTITY_FLAG_NONE;
}

static void read_entity(game_t *const game, reader_t *const r, const bool newest)
{
    net_state_t *const net = &game->net;
    const int index = (int)r_u16(r);
    const unsigned int generation = r_u16(r);
    const entity_kind_t kind = (entity_kind_t)r_u8(r);
    const unsigned int flags = r_u32(r);
    const Vector3 position = r_pos(r);
    const float yaw = r_angle(r);
    const int group = r_i16(r);
    if (index < 0 || index >= MAX_SIM_ENTITIES || kind <= ENTITY_KIND_NONE || kind >= ENTITY_KIND_PARTICLE)
    {
        r->overflow = true;
        return;
    }

    entity_t scratch;
    entity_t *const e = newest ? &game->entities[index] : &scratch;
    const bool fresh = e->kind != kind || e->generation != generation;
    if (fresh || !newest)
    {
        memset(e, 0, sizeof(*e));
        e->kind = kind;
        e->generation = generation;
        e->brain_index = -1;
        e->cover_box = -1;
        e->target = ENTITY_HANDLE_NONE;
        e->vehicle = ENTITY_HANDLE_NONE;
        e->owner = ENTITY_HANDLE_NONE;
        e->last_attacker = ENTITY_HANDLE_NONE;
        e->color = WHITE;
        e->size = 1.0f;
        e->accuracy = 1.0f;
        e->prev_position = position;
        e->prev_yaw = yaw;
    }
    else
    {
        e->prev_position = e->position;
        e->prev_yaw = e->yaw;
    }
    e->flags = flags;
    e->position = position;
    e->yaw = yaw;
    e->group = group;

    switch (kind)
    {
        case ENTITY_KIND_HUMAN:
        {
            e->state = (human_state_t)r_u8(r);
            const unsigned int bits = r_u8(r);
            e->on_ground = (bits & 1u) != 0u;
            e->crouching = (bits & 2u) != 0u;
            e->aiming = (bits & 4u) != 0u;
            e->sprinting = (bits & 8u) != 0u;
            e->ctl_crouch = e->crouching;
            e->move_speed = r_unit(r, 25.0f);
            e->aim_pitch = r_signed(r, 1.6f);
            e->fall_angle = r_unit(r, PI * 0.5f);
            e->fall_yaw = r_angle(r);
            const float flash = r_unit(r, 0.5f);
            e->hit_flash = flash > 0.0f ? flash : fminf(e->hit_flash, 0.0f);
            e->death_timer = (float)r_u8(r);
            e->health = (float)r_u16(r);
            e->max_health = (float)r_u16(r);
            e->armor = (float)r_u8(r);
            e->faction = (faction_t)r_u8(r);
            e->weapon = (weapon_id_t)(r_u8(r) % WEAPON_COUNT);
            e->skin = r_color(r);
            e->shirt = r_color(r);
            e->pants = r_color(r);
            e->hair = r_color(r);
            e->outfit = (int)r_u8(r);
            e->vehicle = r_handle(r);
            e->seat = (int)r_u8(r);
            e->owned[e->weapon] = true;
            break;
        }
        case ENTITY_KIND_VEHICLE:
            e->model = (vehicle_model_t)(r_u8(r) % VEHICLE_COUNT);
            e->paint = r_color(r);
            e->steer = r_signed(r, 1.0f);
            e->forward_speed = (float)r_i16(r) / 100.0f;
            e->velocity.x = (float)r_i16(r) / 100.0f;
            e->velocity.z = (float)r_i16(r) / 100.0f;
            e->body_pitch = r_signed(r, 0.5f);
            e->body_roll = r_signed(r, 0.5f);
            e->burn_timer = r_unit(r, CAR_BURN_SECONDS);
            e->wreck_timer = (float)r_i16(r);
            e->health = (float)r_u16(r);
            e->max_health = (float)r_u16(r);
            e->hit_flash = fmaxf(e->hit_flash, r_unit(r, 0.5f));
            e->ctl_throttle = r_signed(r, 1.0f);
            e->horn_timer = r_u8(r) != 0u ? 0.12f : 0.0f;
            e->drive_mode = (drive_mode_t)r_u8(r);
            for (int seat = 0; seat <= MAX_SEATS; ++seat)
            {
                e->occupants[seat] = r_handle(r);
            }
            break;
        case ENTITY_KIND_PICKUP:
            e->pickup_kind = (pickup_kind_t)r_u8(r);
            e->pickup_weapon = (weapon_id_t)(r_u8(r) % WEAPON_COUNT);
            e->pickup_amount = (int)r_u16(r);
            e->lifetime = r_f32(r);
            break;
        case ENTITY_KIND_PROJECTILE:
            e->spin = r_f32(r);
            e->fuse = r_f32(r);
            break;
        default:
            break;
    }
    if (r->overflow && newest)
    {
        free_mirror(game, index);
        return;
    }
    if (newest)
    {
        net->seen_tick[index] = net->last_tick;
    }
}

static void read_event(game_t *const game, reader_t *const r)
{
    net_event_t e;
    memset(&e, 0, sizeof(e));
    e.kind = (unsigned char)r_u8(r);
    e.a = r_pos(r);
    e.b = r_vec3(r);
    e.color = r_color(r);
    e.count = r_i16(r);
    e.value = r_f32(r);
    e.value2 = r_f32(r);
    r_string(r, e.text, sizeof(e.text));
    if (r->overflow)
    {
        return;
    }
    game->net.events_received += 1u;
    switch ((net_event_kind_t)e.kind)
    {
        case NET_EVENT_TRACER:
            particles_tracer(game, e.a, e.b, e.color);
            break;
        case NET_EVENT_MUZZLE:
        {
            particles_muzzle(game, e.a, e.b);
            /* Light up the shooter's gun and kick their arms. */
            entity_t *best = NULL;
            float best_distance = 1.6f * 1.6f;
            for (int index = 0; index < MAX_SIM_ENTITIES; ++index)
            {
                entity_t *const person = &game->entities[index];
                if (person->kind != ENTITY_KIND_HUMAN)
                {
                    continue;
                }
                const float dx = person->position.x - e.a.x;
                const float dz = person->position.z - e.a.z;
                if (dx * dx + dz * dz < best_distance)
                {
                    best_distance = dx * dx + dz * dz;
                    best = person;
                }
            }
            if (best != NULL)
            {
                best->muzzle_timer = 0.06f;
                best->recoil = 1.0f;
                if (best == game_player(game))
                {
                    camera_shake(game, weapon_def(best->weapon)->kick);
                }
            }
            break;
        }
        case NET_EVENT_SHELL:
            particles_shell(game, e.a, e.b);
            break;
        case NET_EVENT_IMPACT:
            particles_impact(game, e.a, e.b, e.count != 0);
            break;
        case NET_EVENT_SPARKS:
            particles_sparks(game, e.a, e.b, e.count);
            break;
        case NET_EVENT_GLASS:
            particles_glass(game, e.a, e.count);
            break;
        case NET_EVENT_EXPLOSION:
        {
            particles_explosion(game, e.a, e.value);
            const float dx = game->camera.position.x - e.a.x;
            const float dz = game->camera.position.z - e.a.z;
            camera_shake(game, fmaxf(0.0f, 9.0f - sqrtf(dx * dx + dz * dz) * 0.25f));
            break;
        }
        case NET_EVENT_TEXT:
            particles_text(game, e.a, e.text, e.color);
            break;
        case NET_EVENT_RING:
            particles_ring(game, e.a, e.color, e.value);
            break;
        case NET_EVENT_SOUND:
            if (e.count >= 0 && e.count < SFX_COUNT)
            {
                audio_play_at(game, (sfx_id_t)e.count, e.a, e.value, e.value2);
            }
            break;
        case NET_EVENT_SOUND_2D:
            if (e.count >= 0 && e.count < SFX_COUNT)
            {
                audio_play(game, (sfx_id_t)e.count, e.value2);
            }
            break;
        default:
            break;
    }
}

static void read_message(game_t *const game, reader_t *const r)
{
    net_state_t *const net = &game->net;
    const unsigned int id = r_u32(r);
    const unsigned int kind = r_u8(r);
    const int length = (int)r_u8(r);
    const unsigned char *const data = r_take(r, length);
    if (data == NULL || id != net->messages_done + 1u)
    {
        return;   /* seen already, or one before it is missing: it comes again */
    }
    net->messages_done = id;
    net->messages_received += 1u;
    reader_t m = { data, length, 0, false };
    char text[NET_MESSAGE_BYTES + 1];
    switch ((net_message_kind_t)kind)
    {
        case NET_MESSAGE_NOTICE:
        {
            const Color color = r_color(&m);
            r_string(&m, text, sizeof(text));
            hud_notify(game, text, color);
            break;
        }
        case NET_MESSAGE_BANNER:
        {
            const Color color = r_color(&m);
            char title[64];
            r_string(&m, title, sizeof(title));
            r_string(&m, text, sizeof(text));
            hud_banner(game, title, text, color);
            break;
        }
        case NET_MESSAGE_SUBTITLE:
        {
            const float seconds = r_f32(&m);
            r_string(&m, text, sizeof(text));
            hud_subtitle(game, text, seconds);
            break;
        }
        case NET_MESSAGE_HIT_MARKER:
        {
            const bool kill = r_u8(&m) != 0u;
            const bool head = r_u8(&m) != 0u;
            hud_hit_marker(game, kill, head);
            break;
        }
        case NET_MESSAGE_DAMAGE:
        {
            const Vector3 from = r_vec3(&m);
            const float shake = r_f32(&m);
            hud_damage_from(game, from);
            camera_shake(game, shake);
            break;
        }
        case NET_MESSAGE_SHAKE:
            camera_shake(game, r_f32(&m));
            break;
        case NET_MESSAGE_ENDING:
            game->ending_timer = 0.001f;
            break;
        case NET_MESSAGE_RESPAWNED:
            /* The new body arrives with the next STATE; read_state snaps
             * the camera when the handle changes. */
            break;
        default:
            break;
    }
}

static void client_snapshot(game_t *const game, reader_t *const r)
{
    net_state_t *const net = &game->net;
    const unsigned int tick = r_u32(r);
    bool newest = true;
    if (tick > net->last_tick)
    {
        net->snapshots_received += 1u;
        net->last_tick = tick;
        net->snapshot_age = 0.0f;
    }
    else if (tick < net->last_tick)
    {
        newest = false;   /* late: keep its effects and messages only */
    }

    while (!r->overflow && r->at < r->size)
    {
        const chunk_type_t chunk = (chunk_type_t)r_u8(r);
        switch (chunk)
        {
            case CHUNK_END:
                return;
            case CHUNK_STATE:
                read_state(game, r, newest);
                break;
            case CHUNK_MESSAGE:
                read_message(game, r);
                break;
            case CHUNK_DESTROY:
            {
                const int count = (int)r_u8(r);
                for (int item = 0; item < count; ++item)
                {
                    const int index = (int)r_u16(r);
                    const unsigned int generation = r_u16(r);
                    if (!r->overflow && index < MAX_SIM_ENTITIES && game->entities[index].kind != ENTITY_KIND_NONE &&
                        game->entities[index].generation == generation)
                    {
                        free_mirror(game, index);
                    }
                }
                break;
            }
            case CHUNK_EVENT:
                read_event(game, r);
                break;
            case CHUNK_ENTITY:
                read_entity(game, r, newest);
                break;
            default:
                return;   /* garbage: drop the rest */
        }
    }
}

static void client_packet(game_t *const game, reader_t *const r)
{
    net_state_t *const net = &game->net;
    const packet_type_t type = (packet_type_t)r_u8(r);
    net->silence = 0.0f;
    switch (type)
    {
        case PACKET_WELCOME:
            if (!net->welcomed)
            {
                net->welcomed = true;
                game->local_slot = (int)r_u8(r) % MAX_PLAYERS;
                snprintf(net->status, sizeof(net->status), "Joined. Waiting for the world ...");
            }
            break;
        case PACKET_REJECT:
        {
            char reason[96];
            r_string(r, reason, sizeof(reason));
            netgame_stop(game, reason);
            break;
        }
        case PACKET_SNAPSHOT:
            if (!net->welcomed)
            {
                break;
            }
            client_snapshot(game, r);
            if (!net->has_snapshot && game_player(game) != NULL)
            {
                /* First full view of the world: in we go. */
                net->has_snapshot = true;
                net->status[0] = '\0';
                game_set_screen(game, GAME_SCREEN_PLAYING);
                camera_snap(game);
                hud_notify(game, "Joined the crew. Ines is at the Lantern Diner (yellow marker).",
                           CLITERAL(Color){ 140, 220, 255, 255 });
            }
            break;
        case PACKET_BYE:
            netgame_stop(game, "The host ended the game");
            break;
        default:
            break;
    }
}

/* Mirrors the host has stopped sending have left our range. */
static void client_expire(game_t *const game)
{
    net_state_t *const net = &game->net;
    for (int index = 0; index < MAX_SIM_ENTITIES; ++index)
    {
        if (game->entities[index].kind != ENTITY_KIND_NONE &&
            net->last_tick - net->seen_tick[index] > ENTITY_EXPIRE_TICKS)
        {
            free_mirror(game, index);
        }
    }
}

void netgame_receive(game_t *const game, const float frame_seconds)
{
    net_state_t *const net = &game->net;
    if (net->role == NET_ROLE_OFFLINE)
    {
        return;
    }
    static unsigned char buffer[2048];
    net_address_t from;
    for (int guard = 0; guard < 4096 && net->role != NET_ROLE_OFFLINE; ++guard)
    {
        const int size = net_receive(&net->socket, &from, buffer, (int)sizeof(buffer));
        if (size < 0)
        {
            break;
        }
        net->bytes_received += (unsigned int)size;
        net->rate_received_count += (unsigned int)size;
        reader_t r = { buffer, size, 0, false };
        if (size < 5 || r_u32(&r) != NET_MAGIC)
        {
            continue;
        }
        if (net->role == NET_ROLE_HOST)
        {
            host_packet(game, &from, &r);
        }
        else if (net_address_equal(from, net->server))
        {
            client_packet(game, &r);
        }
    }

    const float dt = frame_seconds > 0.25f ? 0.25f : frame_seconds;
    net->rate_timer += dt;
    if (net->rate_timer >= 1.0f)
    {
        net->rate_sent = net->rate_sent_count;
        net->rate_received = net->rate_received_count;
        net->rate_sent_count = 0u;
        net->rate_received_count = 0u;
        net->rate_timer -= 1.0f;
    }

    if (net->role == NET_ROLE_HOST)
    {
        for (int index = 0; index < NET_MAX_CLIENTS; ++index)
        {
            net_client_t *const client = &net->clients[index];
            if (!client->connected)
            {
                continue;
            }
            client->silence += dt;
            if (client->silence > NET_TIMEOUT_SECONDS)
            {
                host_drop(game, client, "lost connection");
            }
        }
    }
    else if (net->role == NET_ROLE_CLIENT)
    {
        net->snapshot_age += dt;
        net->silence += dt;
        if (!net->has_snapshot)
        {
            net->connect_timer += dt;
            net->hello_timer -= dt;
            if (!net->welcomed && net->hello_timer <= 0.0f)
            {
                net->hello_timer = HELLO_INTERVAL;
                client_send_hello(game);
            }
            if (net->connect_timer > CONNECT_SECONDS)
            {
                netgame_stop(game, "No answer from the host. Check the address, and that the host's "
                                   "firewall lets UDP through.");
            }
        }
        else
        {
            client_expire(game);
            if (net->silence > NET_TIMEOUT_SECONDS)
            {
                netgame_stop(game, "Lost the connection to the host");
            }
        }
    }
}

void netgame_client_buy(game_t *const game, const int item)
{
    game->net.buy_sequence += 1u;
    game->net.buy_item = item;
}

/* Count presses for the host (it compares running counts, so a lost
 * packet never loses a press). */
static void gather_presses(game_t *const game)
{
    net_state_t *const net = &game->net;
    input_state_t *const input = &game->input;
    const bool live = game->screen == GAME_SCREEN_PLAYING && !game->paused && game->ending_timer <= 0.0f;
    if (!live)
    {
        return;
    }
    /* The shop opens here; the host only sees what we buy. */
    if (input->pressed[INPUT_BUTTON_INTERACT] && game->mission.dialogue_line < 0)
    {
        char prompt[96];
        if (player_interaction(game, prompt, sizeof(prompt)) == INTERACTION_SHOP)
        {
            input->pressed[INPUT_BUTTON_INTERACT] = false;
            game_set_screen(game, GAME_SCREEN_SHOP);
            return;
        }
    }
    for (int button = 0; button < INPUT_BUTTON_COUNT; ++button)
    {
        if (input->pressed[button])
        {
            net->press_count[button] = (unsigned char)(net->press_count[button] + 1u);
        }
    }
    if (input->weapon_slot > 0)
    {
        net->weapon_count = (unsigned char)(net->weapon_count + 1u);
        net->weapon_slot = input->weapon_slot;
    }
}

void netgame_client_step(game_t *const game, const float dt)
{
    gather_presses(game);

    /* "Entering ..." as the host would show it. */
    const entity_t *const me = game_player_const(game);
    if (me != NULL)
    {
        const district_t district = city_district_at(&game->city, me->position.x, me->position.z);
        if (district != game->last_district)
        {
            if (game->last_district != DISTRICT_COUNT)
            {
                snprintf(game->hud.district_text, sizeof(game->hud.district_text), "%s", district_name(district));
                game->hud.district_timer = 3.0f;
            }
            game->last_district = district;
        }
    }
    particles_update(game, dt);
    world_ambient(game, dt);

    /* What the host would animate between snapshots. */
    for (int index = 0; index < MAX_SIM_ENTITIES; ++index)
    {
        entity_t *const e = &game->entities[index];
        switch (e->kind)
        {
            case ENTITY_KIND_HUMAN:
                e->anim_phase += e->move_speed * dt * 2.4f;
                e->muzzle_timer -= dt;
                e->recoil = fmaxf(0.0f, e->recoil - dt * 8.0f);
                e->hit_flash -= dt;
                break;
            case ENTITY_KIND_VEHICLE:
                e->wheel_spin += e->forward_speed * dt / 0.34f;
                e->siren_phase += dt;
                e->hit_flash -= dt;
                vehicle_effects(game, e);
                break;
            case ENTITY_KIND_PICKUP:
                e->angle += dt * 2.0f;
                e->age += dt;
                break;
            case ENTITY_KIND_PROJECTILE:
                e->angle += e->spin * dt;
                break;
            default:
                break;
        }
    }
}

void netgame_client_send(game_t *const game, const float frame_seconds)
{
    net_state_t *const net = &game->net;
    if (net->role != NET_ROLE_CLIENT || !net->welcomed)
    {
        return;
    }
    net->send_timer += frame_seconds;
    if (net->send_timer < SEND_INTERVAL)
    {
        return;
    }
    net->send_timer = 0.0f;

    player_cmd_t cmd;
    player_local_cmd(game, &cmd);
    unsigned char buffer[NET_MAX_PACKET];
    writer_t w;
    begin_packet(&w, buffer, PACKET_INPUT);
    net->input_sequence += 1u;
    w_u32(&w, net->input_sequence);
    w_u32(&w, net->messages_done);
    w_u32(&w, net->buy_item >= 0 ? net->buy_sequence : 0u);
    w_u8(&w, net->buy_item >= 0 ? (unsigned int)net->buy_item : 0u);
    w_u8(&w, cmd.active ? 1u : 0u);
    w_signed(&w, cmd.move.x, 1.0f);
    w_signed(&w, cmd.move.y, 1.0f);
    w_unit(&w, cmd.accelerate, 1.0f);
    w_unit(&w, cmd.brake, 1.0f);
    unsigned int held = 0u;
    for (int button = 0; button < INPUT_BUTTON_COUNT; ++button)
    {
        held |= cmd.held[button] ? (1u << button) : 0u;
    }
    w_u32(&w, held);
    for (int button = 0; button < INPUT_BUTTON_COUNT; ++button)
    {
        w_u8(&w, net->press_count[button]);
    }
    w_u8(&w, net->weapon_count);
    w_u8(&w, (unsigned int)net->weapon_slot);
    w_f32(&w, cmd.yaw);
    w_f32(&w, cmd.pitch);
    w_vec3(&w, cmd.aim_offset);
    w_vec3(&w, cmd.aim_dir);
    w_vec3(&w, cmd.view_position);
    w_vec3(&w, cmd.view_forward);
    send_packet(game, &net->server, &w);
}

/* ========================================================================== */
/* 5. Hooks                                                                   */
/* ========================================================================== */

bool netgame_recording(const game_t *const game)
{
    return game->net.in_world_step && game->net.role == NET_ROLE_HOST;
}

void netgame_record(game_t *const game, const net_event_t *const event)
{
    net_state_t *const net = &game->net;
    if (net->event_count < NET_MAX_EVENTS)
    {
        net->events[net->event_count++] = *event;
    }
}

void netgame_entity_freed(game_t *const game, const int index, const unsigned int generation)
{
    net_state_t *const net = &game->net;
    if (index >= MAX_SIM_ENTITIES)
    {
        return;
    }
    net_destroyed_t *const d = &net->destroyed[net->destroyed_next];
    d->index = (unsigned short)index;
    d->generation = (unsigned short)(generation & 0xFFFFu);
    d->tick = net->tick + 1u;   /* the snapshot this lands in */
    net->destroyed_next = (net->destroyed_next + 1) % NET_DESTROY_HISTORY;
}

void netgame_send_message(game_t *const game, const int slot, const net_message_kind_t kind,
                          const void *const data, const int length)
{
    net_state_t *const net = &game->net;
    if (net->role != NET_ROLE_HOST || length > NET_MESSAGE_BYTES || length < 0)
    {
        return;
    }
    for (int index = 0; index < NET_MAX_CLIENTS; ++index)
    {
        net_client_t *const client = &net->clients[index];
        if (!client->connected || (slot >= 0 && client->slot != slot))
        {
            continue;
        }
        if (client->next_message - client->acked_message > NET_OUTBOX - 1u)
        {
            continue;   /* hopelessly behind: it will time out soon anyway */
        }
        net_message_t *const message = &client->outbox[client->next_message % NET_OUTBOX];
        message->id = client->next_message;
        message->kind = (unsigned char)kind;
        message->length = length;
        if (length > 0)
        {
            memcpy(message->data, data, (size_t)length);
        }
        client->next_message += 1u;
    }
}

static int pack_text(unsigned char *const out, const Color color, const char *const first,
                     const char *const second)
{
    writer_t w = { out, 0, NET_MESSAGE_BYTES, false };
    w_color(&w, color);
    w_string(&w, first);
    if (second != NULL)
    {
        w_string(&w, second);
    }
    return w.overflow ? 0 : w.size;
}

void netgame_broadcast_notice(game_t *const game, const char *const text, const Color color)
{
    unsigned char data[NET_MESSAGE_BYTES];
    const int length = pack_text(data, color, text, NULL);
    netgame_send_message(game, -1, NET_MESSAGE_NOTICE, data, length);
}

void netgame_broadcast_banner(game_t *const game, const char *const title, const char *const text,
                              const Color color)
{
    unsigned char data[NET_MESSAGE_BYTES];
    const int length = pack_text(data, color, title, text != NULL ? text : "");
    netgame_send_message(game, -1, NET_MESSAGE_BANNER, data, length);
}

void netgame_broadcast_subtitle(game_t *const game, const char *const text, const float seconds)
{
    unsigned char data[NET_MESSAGE_BYTES];
    writer_t w = { data, 0, NET_MESSAGE_BYTES, false };
    w_f32(&w, seconds);
    w_string(&w, text);
    netgame_send_message(game, -1, NET_MESSAGE_SUBTITLE, data, w.overflow ? 0 : w.size);
}

void netgame_hit_marker(game_t *const game, const entity_t *const shooter, const bool kill, const bool headshot)
{
    const int slot = game_slot_of(game, shooter);
    if (slot < 0)
    {
        return;
    }
    if (slot == game->local_slot)
    {
        hud_hit_marker(game, kill, headshot);
        return;
    }
    const unsigned char data[2] = { (unsigned char)(kill ? 1u : 0u), (unsigned char)(headshot ? 1u : 0u) };
    netgame_send_message(game, slot, NET_MESSAGE_HIT_MARKER, data, 2);
}

void netgame_player_hurt(game_t *const game, const entity_t *const victim, const Vector3 from, const float shake)
{
    const int slot = game_slot_of(game, victim);
    if (slot < 0)
    {
        return;
    }
    if (slot == game->local_slot)
    {
        hud_damage_from(game, from);
        camera_shake(game, shake);
        return;
    }
    unsigned char data[16];
    writer_t w = { data, 0, (int)sizeof(data), false };
    w_vec3(&w, from);
    w_f32(&w, shake);
    netgame_send_message(game, slot, NET_MESSAGE_DAMAGE, data, w.size);
}

void netgame_player_notice(game_t *const game, const entity_t *const player, const char *const text,
                           const Color color)
{
    const int slot = game_slot_of(game, player);
    if (slot < 0)
    {
        return;
    }
    if (slot == game->local_slot)
    {
        /* Just for us: keep hud_notify from sending it to everyone. */
        const bool recording = game->net.in_world_step;
        game->net.in_world_step = false;
        hud_notify(game, text, color);
        game->net.in_world_step = recording;
        return;
    }
    unsigned char data[NET_MESSAGE_BYTES];
    const int length = pack_text(data, color, text, NULL);
    netgame_send_message(game, slot, NET_MESSAGE_NOTICE, data, length);
}
