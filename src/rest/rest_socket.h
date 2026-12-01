/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_SOCKET_H
#define REST_SOCKET_H

/* The kinds of event a socket of legacy's stream asks for beyond legacy's own, p4's: its
   client sends a command, {"aps": true} for the APS events (rest_aps.h), {"graphics": true}
   for the graphic files' changes (rest_graphics_api.h), false to stop, both in one if it
   likes; each socket's kinds kept by its tag (http_msg.h), a command turning some on and
   others off. Pure; the caller's struct. */

#include <stdint.h>
#include "dc_str.h"

#define REST_SOCKET_APS 0x01u
#define REST_SOCKET_GRAPHICS 0x02u
#define REST_SOCKETS_MAX 32u            /* the http actor's connections */

typedef struct RestSockets
{
    uint32_t tags[REST_SOCKETS_MAX];
    uint8_t kinds[REST_SOCKETS_MAX];
} RestSockets;

/* A command: 1, and the kinds it turns on and those it turns off; 0 for any other text, a
   value neither true nor false among it. */
int RestSocket_Command(DcStr text, uint8_t *on, uint8_t *off);

void RestSockets_Init(RestSockets *sockets);

/* The kinds of the socket of tag once on are turned on and off off: those it had, none
   for a tag that came after another in its place. */
uint8_t RestSockets_Apply(RestSockets *sockets, uint32_t tag, uint8_t on, uint8_t off);

#endif /* REST_SOCKET_H */
