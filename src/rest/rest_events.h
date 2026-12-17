/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_EVENTS_H
#define REST_EVENTS_H

/* The events of the REST API's sockets waiting for the http actor's place for the next, oldest
   first, each its text as it was written. Pure; the caller's struct. */

#include <stdint.h>

#define REST_EVENTS_MAX 32u             /* waiting for the place lent for the next */
#define REST_EVENT_BYTES 4096u          /* one at most: a request's targets with their values */
#define REST_EVENT_STALE_MS 10000u      /* one waiting longer is dropped: no socket was open for it */

typedef struct RestEvent
{
    uint32_t madeMs;
    uint8_t stream;                 /* the sockets it goes to: the requests', or deCONZ v2's */
    uint8_t wants;                  /* the kind a socket must take for it, 0 for none */
    uint32_t length;
    char text[REST_EVENT_BYTES];
} RestEvent;

typedef struct RestEvents
{
    uint32_t head;
    uint32_t count;
    uint32_t sent;
    uint32_t dropped;               /* the oldest when full, a stale one, one too long */
    uint32_t repeats;               /* the same as the newest waiting, left out */
    RestEvent entries[REST_EVENTS_MAX];
} RestEvents;

void RestEvents_Init(RestEvents *events);

/* The place the next event of stream and wants is written into, its text in it; the oldest
   dropped when as many wait as are kept. */
RestEvent *RestEvents_Next(RestEvents *events, uint8_t stream, uint8_t wants);

/* The event written into entry, of length, queued at nowMs; left out when it is the same as
   the newest waiting, which the sockets take last anyway. One the same as an older one is
   queued: what came between it may have said otherwise. 1 when queued. */
int RestEvents_Queue(RestEvents *events, RestEvent *entry, uint32_t length, uint32_t nowMs);

/* Those waiting longer than REST_EVENT_STALE_MS before nowMs dropped. */
void RestEvents_DropStale(RestEvents *events, uint32_t nowMs);

/* The oldest waiting, 0 when none. */
const RestEvent *RestEvents_Oldest(const RestEvents *events);

/* The oldest sent, its place free. */
void RestEvents_Sent(RestEvents *events);

int RestEvents_IsFull(const RestEvents *events);

#endif
