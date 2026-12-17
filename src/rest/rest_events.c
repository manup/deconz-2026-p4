/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "rest_events.h"

void RestEvents_Init(RestEvents *events)
{
    events->head = 0;
    events->count = 0;
    events->sent = 0;
    events->dropped = 0;
    events->repeats = 0;
}

static void restEventsPop(RestEvents *events)
{
    events->head = (events->head + 1) % REST_EVENTS_MAX;
    events->count--;
}

RestEvent *RestEvents_Next(RestEvents *events, uint8_t stream, uint8_t wants)
{
    RestEvent *entry;

    if (events->count == REST_EVENTS_MAX)
    {
        restEventsPop(events);
        events->dropped++;
    }

    entry = &events->entries[(events->head + events->count) % REST_EVENTS_MAX];
    entry->stream = stream;
    entry->wants = wants;
    entry->length = 0;
    return entry;
}

int RestEvents_Queue(RestEvents *events, RestEvent *entry, uint32_t length, uint32_t nowMs)
{
    const RestEvent *newest;

    if (events->count > 0)
    {
        newest = &events->entries[(events->head + events->count - 1) % REST_EVENTS_MAX];

        if (newest->stream == entry->stream && newest->wants == entry->wants && newest->length == length &&
            Dc_memcmp(newest->text, entry->text, length) == 0)
        {
            events->repeats++;
            return 0;
        }
    }

    entry->madeMs = nowMs;
    entry->length = length;
    events->count++;
    return 1;
}

void RestEvents_DropStale(RestEvents *events, uint32_t nowMs)
{
    while (events->count > 0 && nowMs - events->entries[events->head].madeMs > REST_EVENT_STALE_MS)
    {
        restEventsPop(events);
        events->dropped++;
    }
}

const RestEvent *RestEvents_Oldest(const RestEvents *events)
{
    if (events->count == 0)
        return 0;

    return &events->entries[events->head];
}

void RestEvents_Sent(RestEvents *events)
{
    if (events->count == 0)
        return;

    restEventsPop(events);
    events->sent++;
}

int RestEvents_IsFull(const RestEvents *events)
{
    return events->count == REST_EVENTS_MAX;
}
