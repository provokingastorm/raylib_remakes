/*
 * net.h
 * ----------------------------------------------------------------------------
 * The thinnest possible UDP layer: non-blocking datagram sockets on
 * Winsock or BSD sockets, and IPv4 addresses.
 *
 * This header deliberately includes nothing from raylib, and net.c
 * includes nothing from the game: windows.h (pulled in by winsock2.h)
 * clashes with raylib names such as Rectangle, CloseWindow and DrawText,
 * so the two must never meet in one translation unit.
 *
 * The co-op protocol on top of this lives in netgame.c.
 * ----------------------------------------------------------------------------
 */

#ifndef NET_H
#define NET_H

#include <stdbool.h>

/* An IPv4 address and port, both in host byte order. */
typedef struct net_address_s
{
    unsigned int   host;
    unsigned short port;
} net_address_t;

typedef struct net_socket_s
{
    unsigned long long handle;
    bool               open;
} net_socket_t;

/* Opens a non-blocking UDP socket bound to `port` on every interface
 * (0 = let the system pick one).  False on failure. */
bool net_socket_open(net_socket_t *socket, unsigned short port);
void net_socket_close(net_socket_t *socket);

/* Sends one datagram.  False if the system refused it. */
bool net_send(net_socket_t *socket, const net_address_t *to, const void *data, int size);

/* Reads one waiting datagram.  Returns its size, or -1 when nothing is
 * waiting (or on error). */
int net_receive(net_socket_t *socket, net_address_t *from, void *buffer, int capacity);

/* "host", "host:port", "1.2.3.4" or "1.2.3.4:port" -> address.  Uses
 * `default_port` when none is given.  False if the name does not resolve. */
bool net_resolve(const char *text, unsigned short default_port, net_address_t *out);

bool net_address_equal(net_address_t a, net_address_t b);

/* "1.2.3.4:27960" */
void net_address_text(net_address_t address, char *buffer, int buffer_size);

/* The machine's own IPv4 addresses on the local network, for the host's
 * "tell your friends to join ..." line.  Returns how many were written. */
int net_local_addresses(net_address_t *out, int capacity);

/* Wall clock seconds (monotonic) and a sleep, for the headless co-op
 * test, which has no window and so no raylib timer. */
double net_time_seconds(void);
void net_sleep_seconds(double seconds);

#endif /* NET_H */
