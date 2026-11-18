/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_EVENTS_H
#define HTTP_EVENTS_H

/* Which WebSocket client holds which slot of an event that replaces the last, the web
   app's snapshot (http-plan.md §2). Pure: the http actor's slots and clients by index,
   no socket and no message; the caller's struct.

   A client holds at most two: the one it is sending, and the newest, waiting. A newer
   event takes the place of the one waiting, so a client that reads slowly skips to the
   newest and holds no other back. A slot is the events' while it is lent to the handler
   or held; it is free again when neither, and the call that frees it says so. At most
   cap slots are the events' at once, the rest kept for requests: at the cap, no slot is
   lent until a client lets one go. */

#include <stdint.h>

#define HTTP_EVENTS_SLOT_MAX 32u
#define HTTP_EVENTS_CLIENT_MAX 32u
#define HTTP_EVENTS_NONE 0xffffffffu

typedef struct HttpEventsClient
{
    uint32_t sending;
    uint32_t waiting;
} HttpEventsClient;

typedef struct HttpEvents
{
    uint32_t cap;
    uint32_t inUse;                 /* slots lent or held */
    uint32_t lent;                  /* the slot the handler writes the next event into */
    uint32_t refs[HTTP_EVENTS_SLOT_MAX];
    HttpEventsClient clients[HTTP_EVENTS_CLIENT_MAX];
    uint32_t replaced;              /* events a client skipped for a newer one */
} HttpEvents;

/* What a call let go: up to one slot per client and the one published. */
typedef struct HttpEventsFreed
{
    uint32_t count;
    uint32_t slots[HTTP_EVENTS_CLIENT_MAX + 1];
} HttpEventsFreed;

void HttpEvents_Init(HttpEvents *events, uint32_t cap);

/* 1 when a slot may be lent now: none is, and fewer than cap are the events'. */
int HttpEvents_CanLend(const HttpEvents *events);

/* slot lent to the handler for the next event. */
void HttpEvents_Lend(HttpEvents *events, uint32_t slot);

/* The slot lent, its event in it, to every client of clients (a bit each): each one's
   waiting event replaced by it. Slots no one holds any more are in freed, slot among
   them when no client took it. 0 for a slot not the one lent. */
int HttpEvents_Publish(HttpEvents *events, uint32_t slot, uint32_t clients, HttpEventsFreed *freed);

/* The slot lent, given back without an event to send: free. 0 for a slot not lent. */
int HttpEvents_Return(HttpEvents *events, uint32_t slot);

/* client's waiting slot made its sending one: the slot to send now. HTTP_EVENTS_NONE
   when none waits, or it still sends one. */
uint32_t HttpEvents_Start(HttpEvents *events, uint32_t client);

/* client has sent its slot: the slot, when no one holds it any more, else
   HTTP_EVENTS_NONE. */
uint32_t HttpEvents_Sent(HttpEvents *events, uint32_t client);

/* client closing: the slot waiting let go, which it will never send; the slot, when
   no one holds it any more, else HTTP_EVENTS_NONE. */
uint32_t HttpEvents_DropWaiting(HttpEvents *events, uint32_t client);

/* client gone: what it held let go, in freed. */
void HttpEvents_Drop(HttpEvents *events, uint32_t client, HttpEventsFreed *freed);

#endif /* HTTP_EVENTS_H */
