/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A stub, as pl_win32.c is, until a Windows toolchain is on the bench: every call
   answers DC_ERR_UNSUPPORTED. */

#include "pl_net.h"

DcStatus Pl_AddressResolve(const char *name, uint32_t length, uint16_t port, PlAddress *out)
{
    (void)name;
    (void)length;
    (void)port;
    (void)out;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_AddressParse(const char *text, uint32_t length, uint16_t port, PlAddress *out)
{
    (void)text;
    (void)length;
    (void)port;
    out->family = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_AddressText(const PlAddress *address, char *out, uint32_t cap)
{
    (void)address;

    if (cap > 0)
        out[0] = '\0';

    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_TcpListen(PlSocket *out, const PlAddress *address, uint32_t backlog)
{
    (void)address;
    (void)backlog;
    out->isOpen = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_TcpAccept(PlSocket *listener, PlSocket *out, PlAddress *peer)
{
    (void)listener;
    (void)peer;
    out->isOpen = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_TcpConnect(PlSocket *out, const PlAddress *address)
{
    (void)address;
    out->isOpen = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_TcpConnected(PlSocket *socket)
{
    (void)socket;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_SocketAddress(const PlSocket *socket, PlAddress *out)
{
    (void)socket;
    out->family = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_TcpRead(PlSocket *socket, uint8_t *out, uint32_t cap, uint32_t *got)
{
    (void)socket;
    (void)out;
    (void)cap;
    *got = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_TcpWrite(PlSocket *socket, const uint8_t *data, uint32_t length, uint32_t *sent)
{
    (void)socket;
    (void)data;
    (void)length;
    *sent = 0;
    return DC_ERR_UNSUPPORTED;
}

void Pl_TcpShutdownWrite(PlSocket *socket)
{
    (void)socket;
}

void Pl_SocketClose(PlSocket *socket)
{
    socket->isOpen = 0;
}

DcStatus Pl_Poll(PlPoll *entries, uint32_t count, uint32_t timeoutMs, uint32_t *readyCount)
{
    (void)entries;
    (void)count;
    (void)timeoutMs;
    *readyCount = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_UdpOpen(PlSocket *out, const PlAddress *address)
{
    (void)address;
    out->isOpen = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_UdpJoin(PlSocket *socket, const PlAddress *group)
{
    (void)socket;
    (void)group;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_UdpSource(const PlAddress *to, PlAddress *out)
{
    (void)to;
    (void)out;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_UdpSend(PlSocket *socket, const PlAddress *to, const uint8_t *data, uint32_t length)
{
    (void)socket;
    (void)to;
    (void)data;
    (void)length;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_UdpReceive(PlSocket *socket, uint8_t *out, uint32_t cap, uint32_t *got, PlAddress *from)
{
    (void)socket;
    (void)out;
    (void)cap;
    (void)from;
    *got = 0;
    return DC_ERR_UNSUPPORTED;
}

uint32_t Pl_NetInterfaces(PlInterface *out, uint32_t max)
{
    (void)out;
    (void)max;
    return 0;
}
