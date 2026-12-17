/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_ACTOR_H
#define REST_ACTOR_H

/* The REST API's actor, on the core queue beside the model, so a request reads the model by
   function call on the thread that owns it: the http actor's handler for the API's site, a
   component of the supervisor. It starts once the keys of deCONZ v2's auth table are read.

   It answers the API's WebSocket handshakes and queues their events: a socket on
   /api/<key>/devices/requests, its key known, takes the handled requests' events alone; one on
   any other path is deCONZ v2's event stream. An event no socket took in REST_EVENT_STALE_MS is
   dropped. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"

/* After CoreActor_Init: it watches the model's events. httpPort, version and deviceName are
   what GET /config tells: the port its WebSocket is on, the program's version, the radio's
   name. */
DcStatus RestActor_Init(uint16_t httpPort, DcStr version, DcStr deviceName);

typedef struct RestActorStats
{
    uint32_t eventsSent;
    uint32_t eventsDropped;         /* the oldest when full, a stale one, one too long */
    uint32_t eventsRepeated;        /* the same as the newest waiting, left out */
    uint32_t apsSent;
    uint32_t apsDropped;            /* past the rate, the room, or stale */
    uint32_t keysMade;
    uint32_t writesLost;            /* keys made and not kept in zll.db */
} RestActorStats;

/* Its counters, read on the core queue. */
void RestActor_GetStats(RestActorStats *out);

#endif /* REST_ACTOR_H */
