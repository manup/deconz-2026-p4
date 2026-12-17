/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "zigbee_requests.h"

/* 1 when nowMs is at or past deadlineMs, read as a distance across the 49.7-day wrap */
static int zigbeeRequestsReached(uint32_t nowMs, uint32_t deadlineMs)
{
    return (uint32_t)(nowMs - deadlineMs) < 0x80000000;
}

static int zigbeeRequestsTagInUse(const ZigbeeRequests *flow, uint16_t tag)
{
    uint32_t i;

    for (i = 0; i < ZIGBEE_REQUESTS_CAPACITY; i++)
    {
        if (flow->slots[i].state == ZIGBEE_REQUESTS_SENT && flow->slots[i].stackTag == tag)
            return 1;
    }

    return 0;
}

static void zigbeeRequestsFree(ZigbeeRequests *flow, ZigbeeRequestsSlot *slot, ZigbeeApsDataRequest *out)
{
    *out = slot->request;
    slot->state = ZIGBEE_REQUESTS_FREE;
    flow->count--;
}

/* 1 when order a was taken before order b, across the counter's wrap */
static int zigbeeRequestsBefore(uint32_t a, uint32_t b)
{
    return (uint32_t)(a - b) >= 0x80000000;
}

/* The oldest taken slot, or the oldest queued one with onlyQueued; 0 when there is none. */
static ZigbeeRequestsSlot *zigbeeRequestsOldest(ZigbeeRequests *flow, int onlyQueued)
{
    ZigbeeRequestsSlot *oldest = 0;
    ZigbeeRequestsSlot *slot;
    uint32_t i;

    for (i = 0; i < ZIGBEE_REQUESTS_CAPACITY; i++)
    {
        slot = &flow->slots[i];

        if (slot->state == ZIGBEE_REQUESTS_FREE)
            continue;

        if (onlyQueued && slot->state != ZIGBEE_REQUESTS_QUEUED)
            continue;

        if (!oldest || zigbeeRequestsBefore(slot->order, oldest->order))
            oldest = slot;
    }

    return oldest;
}

void ZigbeeRequests_Init(ZigbeeRequests *flow)
{
    uint32_t i;

    for (i = 0; i < ZIGBEE_REQUESTS_CAPACITY; i++)
        flow->slots[i].state = ZIGBEE_REQUESTS_FREE;

    flow->count = 0;
    flow->nextOrder = 0;
    flow->nextStackTag = 1;
    flow->refused = 0;
    flow->unknownConfirms = 0;
}

uint32_t ZigbeeRequests_Count(const ZigbeeRequests *flow)
{
    return flow->count;
}

DcStatus ZigbeeRequests_Queue(ZigbeeRequests *flow, const ZigbeeApsDataRequest *request, uint32_t nowMs)
{
    ZigbeeRequestsSlot *slot = 0;
    uint32_t i;

    for (i = 0; i < ZIGBEE_REQUESTS_CAPACITY && !slot; i++)
    {
        if (flow->slots[i].state == ZIGBEE_REQUESTS_FREE)
            slot = &flow->slots[i];
    }

    if (!slot)
    {
        flow->refused++;
        return DC_ERR_NO_SPACE;
    }

    slot->state = ZIGBEE_REQUESTS_QUEUED;
    slot->order = flow->nextOrder;
    slot->deadlineMs = nowMs + ZIGBEE_REQUEST_TIMEOUT_MS;
    slot->request = *request;
    flow->nextOrder++;
    flow->count++;
    return DC_OK;
}

ZigbeeRequestsSlot *ZigbeeRequests_NextQueued(ZigbeeRequests *flow)
{
    return zigbeeRequestsOldest(flow, 1);
}

uint16_t ZigbeeRequests_FreeTag(const ZigbeeRequests *flow)
{
    uint16_t tag = flow->nextStackTag;

    /* at most ZIGBEE_REQUESTS_CAPACITY tags are held, so a free one is near */
    while (tag == ZIGBEE_REQUESTS_TAG_RESERVED || tag == ZIGBEE_REQUESTS_TAG_PERMIT || zigbeeRequestsTagInUse(flow, tag))
        tag++;

    return tag;
}

void ZigbeeRequests_MarkSent(ZigbeeRequests *flow, ZigbeeRequestsSlot *slot, uint16_t tag)
{
    flow->nextStackTag = (uint16_t)(tag + 1);
    slot->state = ZIGBEE_REQUESTS_SENT;
    slot->stackTag = tag;
}

int ZigbeeRequests_Confirm(ZigbeeRequests *flow, uint16_t stackTag, ZigbeeApsDataRequest *out)
{
    ZigbeeRequestsSlot *slot;
    uint32_t i;

    for (i = 0; i < ZIGBEE_REQUESTS_CAPACITY; i++)
    {
        slot = &flow->slots[i];

        if (slot->state == ZIGBEE_REQUESTS_SENT && slot->stackTag == stackTag)
        {
            zigbeeRequestsFree(flow, slot, out);
            return 1;
        }
    }

    flow->unknownConfirms++;
    return 0;
}

void ZigbeeRequests_Release(ZigbeeRequests *flow, ZigbeeRequestsSlot *slot, ZigbeeApsDataRequest *out)
{
    zigbeeRequestsFree(flow, slot, out);
}

int ZigbeeRequests_PopExpired(ZigbeeRequests *flow, uint32_t nowMs, ZigbeeApsDataRequest *out)
{
    ZigbeeRequestsSlot *slot;
    uint32_t i;

    for (i = 0; i < ZIGBEE_REQUESTS_CAPACITY; i++)
    {
        slot = &flow->slots[i];

        if (slot->state != ZIGBEE_REQUESTS_FREE && zigbeeRequestsReached(nowMs, slot->deadlineMs))
        {
            zigbeeRequestsFree(flow, slot, out);
            return 1;
        }
    }

    return 0;
}

int ZigbeeRequests_PopAny(ZigbeeRequests *flow, ZigbeeApsDataRequest *out)
{
    ZigbeeRequestsSlot *slot;

    slot = zigbeeRequestsOldest(flow, 0);

    if (!slot)
        return 0;

    zigbeeRequestsFree(flow, slot, out);
    return 1;
}
