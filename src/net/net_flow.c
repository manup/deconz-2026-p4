/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "net_flow.h"

/* 1 when nowMs is at or past deadlineMs, read as a distance across the 49.7-day wrap */
static int netFlowReached(uint32_t nowMs, uint32_t deadlineMs)
{
    return (uint32_t)(nowMs - deadlineMs) < 0x80000000;
}

static int netFlowTagInUse(const NetFlow *flow, uint16_t tag)
{
    uint32_t i;

    for (i = 0; i < NET_FLOW_CAPACITY; i++)
    {
        if (flow->slots[i].state == NET_FLOW_SENT && flow->slots[i].stackTag == tag)
            return 1;
    }

    return 0;
}

static void netFlowFree(NetFlow *flow, NetFlowSlot *slot, NetDataRequest *out)
{
    *out = slot->request;
    slot->state = NET_FLOW_FREE;
    flow->count--;
}

/* 1 when order a was taken before order b, across the counter's wrap */
static int netFlowBefore(uint32_t a, uint32_t b)
{
    return (uint32_t)(a - b) >= 0x80000000;
}

/* The oldest taken slot, or the oldest queued one with onlyQueued; 0 when there is none. */
static NetFlowSlot *netFlowOldest(NetFlow *flow, int onlyQueued)
{
    NetFlowSlot *oldest = 0;
    NetFlowSlot *slot;
    uint32_t i;

    for (i = 0; i < NET_FLOW_CAPACITY; i++)
    {
        slot = &flow->slots[i];

        if (slot->state == NET_FLOW_FREE)
            continue;

        if (onlyQueued && slot->state != NET_FLOW_QUEUED)
            continue;

        if (!oldest || netFlowBefore(slot->order, oldest->order))
            oldest = slot;
    }

    return oldest;
}

void NetFlow_Init(NetFlow *flow)
{
    uint32_t i;

    for (i = 0; i < NET_FLOW_CAPACITY; i++)
        flow->slots[i].state = NET_FLOW_FREE;

    flow->count = 0;
    flow->nextOrder = 0;
    flow->nextStackTag = 1;
    flow->refused = 0;
    flow->unknownConfirms = 0;
}

uint32_t NetFlow_Count(const NetFlow *flow)
{
    return flow->count;
}

uint32_t NetFlow_SentCount(const NetFlow *flow)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < NET_FLOW_CAPACITY; i++)
    {
        if (flow->slots[i].state == NET_FLOW_SENT)
            count++;
    }

    return count;
}

DcStatus NetFlow_Take(NetFlow *flow, const NetDataRequest *request, uint32_t nowMs)
{
    NetFlowSlot *slot = 0;
    uint32_t i;

    for (i = 0; i < NET_FLOW_CAPACITY && !slot; i++)
    {
        if (flow->slots[i].state == NET_FLOW_FREE)
            slot = &flow->slots[i];
    }

    if (!slot)
    {
        flow->refused++;
        return DC_ERR_NO_SPACE;
    }

    slot->state = NET_FLOW_QUEUED;
    slot->isHeld = 0;
    slot->order = flow->nextOrder;
    slot->deadlineMs = nowMs + NET_REQUEST_TIMEOUT_MS;
    slot->heldDeadlineMs = slot->deadlineMs;

    if (request->isResent)
        slot->heldDeadlineMs = nowMs + NET_HELD_TIMEOUT_MS;
    slot->request = *request;
    flow->nextOrder++;
    flow->count++;
    return DC_OK;
}

NetFlowSlot *NetFlow_NextQueued(NetFlow *flow)
{
    return netFlowOldest(flow, 1);
}

uint16_t NetFlow_FreeTag(const NetFlow *flow)
{
    uint16_t tag = flow->nextStackTag;

    /* at most NET_FLOW_CAPACITY tags are held, so a free one is near */
    while (tag == NET_FLOW_TAG_RESERVED || netFlowTagInUse(flow, tag))
        tag++;

    return tag;
}

void NetFlow_MarkSent(NetFlow *flow, NetFlowSlot *slot, uint16_t tag)
{
    flow->nextStackTag = (uint16_t)(tag + 1);
    slot->state = NET_FLOW_SENT;
    slot->stackTag = tag;
}

int NetFlow_Confirm(NetFlow *flow, uint16_t stackTag, NetDataRequest *out)
{
    NetFlowSlot *slot;
    uint32_t i;

    for (i = 0; i < NET_FLOW_CAPACITY; i++)
    {
        slot = &flow->slots[i];

        if (slot->state == NET_FLOW_SENT && slot->stackTag == stackTag)
        {
            netFlowFree(flow, slot, out);
            return 1;
        }
    }

    flow->unknownConfirms++;
    return 0;
}

void NetFlow_Release(NetFlow *flow, NetFlowSlot *slot, NetDataRequest *out)
{
    netFlowFree(flow, slot, out);
}

uint32_t NetFlow_MarkHeld(NetFlow *flow)
{
    uint32_t marked = 0;
    uint32_t i;

    for (i = 0; i < NET_FLOW_CAPACITY; i++)
    {
        if (flow->slots[i].state == NET_FLOW_QUEUED && !flow->slots[i].isHeld)
        {
            flow->slots[i].isHeld = 1;
            marked++;
        }
    }

    return marked;
}

NetFlowLeft NetFlow_TakeExpired(NetFlow *flow, uint32_t nowMs, NetDataRequest *out)
{
    NetFlowSlot *slot;
    uint32_t i;

    for (i = 0; i < NET_FLOW_CAPACITY; i++)
    {
        slot = &flow->slots[i];

        if (slot->state == NET_FLOW_QUEUED && slot->isHeld && netFlowReached(nowMs, slot->heldDeadlineMs))
        {
            netFlowFree(flow, slot, out);
            return NET_FLOW_LEFT_HELD;
        }

        if (slot->state != NET_FLOW_FREE && netFlowReached(nowMs, slot->deadlineMs))
        {
            netFlowFree(flow, slot, out);
            return NET_FLOW_LEFT_TIMEOUT;
        }
    }

    return NET_FLOW_LEFT_NONE;
}

int NetFlow_TakeAny(NetFlow *flow, NetDataRequest *out)
{
    NetFlowSlot *slot;

    slot = netFlowOldest(flow, 0);

    if (!slot)
        return 0;

    netFlowFree(flow, slot, out);
    return 1;
}
