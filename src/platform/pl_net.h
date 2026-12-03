/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef PL_NET_H
#define PL_NET_H

/* TCP and UDP sockets and the host's interfaces, the platform layer's own: pl_net_posix.c, or pl_net_win32.c,
   which answers DC_ERR_UNSUPPORTED. deCONZ v2's n_tcp is the inspiration, not the code.

   Every socket is non-blocking: an accept, a read or a write that would wait answers
   DC_ERR_WOULD_BLOCK, and Pl_Poll waits on many sockets at once, with a timeout, which is
   how a thread that serves them waits. A peer's close is DC_ERR_CLOSED, never a signal.
   Addresses are numeric, IPv4 or IPv6; Pl_AddressResolve alone asks the system's resolver
   for a name, and waits for it. The caller owns every struct; nothing is allocated. */

#include <stdint.h>
#include "dc_status.h"

#define PL_AF_IPV4 4
#define PL_AF_IPV6 6

#define PL_ADDRESS_TEXT_MAX 48      /* "[" an IPv6 address "]:" a port, and the terminator */

typedef struct PlAddress
{
    uint8_t family;                 /* PL_AF_*; 0 for none */
    uint8_t octets[16];             /* network order: 4 of them for IPv4 */
    uint16_t port;                  /* host order */
} PlAddress;

/* A socket: the system's handle while isOpen, opaque to the caller. */
typedef struct PlSocket
{
    uint64_t handle;
    int isOpen;
} PlSocket;

#define PL_POLL_READ 0x01           /* wants and ready: data, a connection to accept, or the peer's close */
#define PL_POLL_WRITE 0x02          /* wants and ready: room to write, or a connect that ended */
#define PL_POLL_ERROR 0x04          /* ready only: the socket failed or hung up */

typedef struct PlPoll
{
    PlSocket *socket;
    uint8_t wants;                  /* PL_POLL_READ, PL_POLL_WRITE */
    uint8_t ready;                  /* written by Pl_Poll */
} PlPoll;

#define PL_POLL_MAX 256

/* An IPv4 interface of the host's that is up: its address and its netmask's length. */
typedef struct PlInterface
{
    PlAddress address;
    uint8_t prefix;
    uint8_t isLoopback;
} PlInterface;

/* A numeric address, "127.0.0.1" or "::1", length octets of text, with port: DC_ERR_INVALID
   when it is neither. */
DcStatus Pl_AddressParse(const char *text, uint32_t length, uint16_t port, PlAddress *out);
/* A host's name, or a numeric address, length octets of text, as an address with port: the
   system resolver's first answer, IPv4 or IPv6, waited for. DC_ERR_NOT_FOUND when the name
   has none, DC_ERR_INVALID for no name. */
DcStatus Pl_AddressResolve(const char *name, uint32_t length, uint16_t port, PlAddress *out);
/* "a.b.c.d:port" or "[v6]:port", terminated: DC_ERR_NO_SPACE when cap is too small. */
DcStatus Pl_AddressText(const PlAddress *address, char *out, uint32_t cap);

/* A socket listening at address, port 0 for one the system picks (Pl_SocketAddress reads it):
   DC_ERR_IO when the address cannot be bound, as one in use. An IPv6 listener takes IPv6
   alone, so "::" and "0.0.0.0" listen on one port side by side. */
DcStatus Pl_TcpListen(PlSocket *out, const PlAddress *address, uint32_t backlog);
/* The next connection waiting on listener and its peer's address, or DC_ERR_WOULD_BLOCK. */
DcStatus Pl_TcpAccept(PlSocket *listener, PlSocket *out, PlAddress *peer);
/* A connection to address begun: DC_OK, the socket open, with the outcome to come, writable
   in Pl_Poll and then Pl_TcpConnected's; DC_ERR_IO when it cannot even begin. */
DcStatus Pl_TcpConnect(PlSocket *out, const PlAddress *address);
/* A connect's outcome: DC_OK connected, DC_ERR_WOULD_BLOCK not decided yet, DC_ERR_IO refused
   or failed. */
DcStatus Pl_TcpConnected(PlSocket *socket);
/* The address a socket is bound to, its port the one the system picked. */
DcStatus Pl_SocketAddress(const PlSocket *socket, PlAddress *out);

/* Up to cap octets: DC_OK and *got of at least 1; DC_ERR_WOULD_BLOCK when none is there;
   DC_ERR_CLOSED when the peer closed or reset; DC_ERR_IO else. */
DcStatus Pl_TcpRead(PlSocket *socket, uint8_t *out, uint32_t cap, uint32_t *got);
/* As much of data as the system takes now: DC_OK and *sent of at least 1, perhaps short of
   length; DC_ERR_WOULD_BLOCK when it takes none; DC_ERR_CLOSED when the peer is gone. */
DcStatus Pl_TcpWrite(PlSocket *socket, const uint8_t *data, uint32_t length, uint32_t *sent);
/* The socket's sending ended, what was written still sent and the peer told: it reads on. */
void Pl_TcpShutdownWrite(PlSocket *socket);
/* A UDP socket bound to address, port 0 for one the system picks, which other sockets may bind
   too, as every SSDP listener of a host binds 1900: DC_ERR_IO when it cannot be bound. */
DcStatus Pl_UdpOpen(PlSocket *out, const PlAddress *address);
/* The socket joined to an IPv4 multicast group on the interface the system routes the group by,
   its sends to the group heard by the host's own listeners too: DC_ERR_IO when it cannot be
   joined, as before a host has its route. */
DcStatus Pl_UdpJoin(PlSocket *socket, const PlAddress *group);
/* The host's address the system sends to an IPv4 address from, without sending: DC_ERR_IO when
   there is no route to it. */
DcStatus Pl_UdpSource(const PlAddress *to, PlAddress *out);
/* One datagram of length octets to address: DC_OK sent whole; DC_ERR_WOULD_BLOCK when the
   system takes none now; DC_ERR_IO else. */
DcStatus Pl_UdpSend(PlSocket *socket, const PlAddress *to, const uint8_t *data, uint32_t length);
/* The next datagram, its first cap octets, and its sender: DC_ERR_WOULD_BLOCK when none waits. */
DcStatus Pl_UdpReceive(PlSocket *socket, uint8_t *out, uint32_t cap, uint32_t *got, PlAddress *from);
/* The host's IPv4 interfaces that are up and running, at most max of them into out: their count. */
uint32_t Pl_NetInterfaces(PlInterface *out, uint32_t max);

/* Closes the socket, if open. */
void Pl_SocketClose(PlSocket *socket);

/* Waits until one of count entries is ready or timeoutMs pass, 0 to look without waiting,
   and writes each one's ready flags: *readyCount of them have some. A closed socket's entry
   is skipped. DC_ERR_INVALID for more than PL_POLL_MAX entries. A signal ending the wait
   early counts as the timeout. */
DcStatus Pl_Poll(PlPoll *entries, uint32_t count, uint32_t timeoutMs, uint32_t *readyCount);

#endif /* PL_NET_H */
