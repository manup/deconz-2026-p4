/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "http_events.h"

void HttpEvents_Init(HttpEvents *events, uint32_t cap)
{
    uint32_t i;

    if (cap > HTTP_EVENTS_SLOT_MAX)
        cap = HTTP_EVENTS_SLOT_MAX;

    events->cap = cap;
    events->inUse = 0;
    events->lent = HTTP_EVENTS_NONE;
    events->replaced = 0;

    for (i = 0; i < HTTP_EVENTS_SLOT_MAX; i++)
        events->refs[i] = 0;

    for (i = 0; i < HTTP_EVENTS_CLIENT_MAX; i++)
    {
        events->clients[i].sending = HTTP_EVENTS_NONE;
        events->clients[i].waiting = HTTP_EVENTS_NONE;
    }
}

int HttpEvents_CanLend(const HttpEvents *events)
{
    return events->lent == HTTP_EVENTS_NONE && events->inUse < events->cap;
}

void HttpEvents_Lend(HttpEvents *events, uint32_t slot)
{
    if (slot >= HTTP_EVENTS_SLOT_MAX || !HttpEvents_CanLend(events))
        return;

    events->lent = slot;
    events->inUse++;
}

/* One hold on slot let go: 1 when it was the last. */
static int httpEventsRelease(HttpEvents *events, uint32_t slot)
{
    if (slot >= HTTP_EVENTS_SLOT_MAX || events->refs[slot] == 0)
        return 0;

    events->refs[slot]--;

    if (events->refs[slot] > 0 || events->lent == slot)
        return 0;

    events->inUse--;
    return 1;
}

static void httpEventsFreed(HttpEventsFreed *freed, uint32_t slot)
{
    if (freed->count < HTTP_EVENTS_CLIENT_MAX + 1)
    {
        freed->slots[freed->count] = slot;
        freed->count++;
    }
}

int HttpEvents_Publish(HttpEvents *events, uint32_t slot, uint32_t clients, HttpEventsFreed *freed)
{
    HttpEventsClient *client;
    uint32_t i;

    freed->count = 0;

    if (slot >= HTTP_EVENTS_SLOT_MAX || slot != events->lent)
        return 0;

    events->lent = HTTP_EVENTS_NONE;

    for (i = 0; i < HTTP_EVENTS_CLIENT_MAX; i++)
    {
        if (((clients >> i) & 1u) == 0)
            continue;

        client = &events->clients[i];

        if (client->waiting != HTTP_EVENTS_NONE)
        {
            events->replaced++;

            if (httpEventsRelease(events, client->waiting))
                httpEventsFreed(freed, client->waiting);
        }

        client->waiting = slot;
        events->refs[slot]++;
    }

    if (events->refs[slot] == 0)
    {
        events->inUse--;
        httpEventsFreed(freed, slot);
    }

    return 1;
}

int HttpEvents_Return(HttpEvents *events, uint32_t slot)
{
    if (slot >= HTTP_EVENTS_SLOT_MAX || slot != events->lent)
        return 0;

    events->lent = HTTP_EVENTS_NONE;
    events->inUse--;
    return 1;
}

uint32_t HttpEvents_Start(HttpEvents *events, uint32_t client)
{
    HttpEventsClient *at;

    if (client >= HTTP_EVENTS_CLIENT_MAX)
        return HTTP_EVENTS_NONE;

    at = &events->clients[client];

    if (at->sending != HTTP_EVENTS_NONE || at->waiting == HTTP_EVENTS_NONE)
        return HTTP_EVENTS_NONE;

    at->sending = at->waiting;
    at->waiting = HTTP_EVENTS_NONE;
    return at->sending;
}

uint32_t HttpEvents_Sent(HttpEvents *events, uint32_t client)
{
    uint32_t slot;

    if (client >= HTTP_EVENTS_CLIENT_MAX)
        return HTTP_EVENTS_NONE;

    slot = events->clients[client].sending;
    events->clients[client].sending = HTTP_EVENTS_NONE;

    if (!httpEventsRelease(events, slot))
        return HTTP_EVENTS_NONE;

    return slot;
}

uint32_t HttpEvents_DropWaiting(HttpEvents *events, uint32_t client)
{
    uint32_t slot;

    if (client >= HTTP_EVENTS_CLIENT_MAX)
        return HTTP_EVENTS_NONE;

    slot = events->clients[client].waiting;
    events->clients[client].waiting = HTTP_EVENTS_NONE;

    if (!httpEventsRelease(events, slot))
        return HTTP_EVENTS_NONE;

    return slot;
}

void HttpEvents_Drop(HttpEvents *events, uint32_t client, HttpEventsFreed *freed)
{
    HttpEventsClient *at;

    freed->count = 0;

    if (client >= HTTP_EVENTS_CLIENT_MAX)
        return;

    at = &events->clients[client];

    if (httpEventsRelease(events, at->sending))
        httpEventsFreed(freed, at->sending);

    if (httpEventsRelease(events, at->waiting))
        httpEventsFreed(freed, at->waiting);

    at->sending = HTTP_EVENTS_NONE;
    at->waiting = HTTP_EVENTS_NONE;
}
