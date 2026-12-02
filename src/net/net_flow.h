/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_FLOW_H
#define NET_FLOW_H

/* The requests a network holds for its clients, from the moment one is taken until
   its outcome is known.

   A request is queued until the stack takes it, then sent until the stack confirms
   it under the tag given here. Every request taken leaves exactly once: confirmed by
   its tag, expired at its deadline, or flushed. One marked held for a save of the
   network and still queued leaves as held: at NET_HELD_TIMEOUT_MS when its client sends
   it again, else at its deadline. The table never hands out the tag
   the stack keeps for its device object, nor one a sent request still holds. Time
   is a parameter. */

#include <stdint.h>
#include "dc_status.h"
#include "net_types.h"

#define NET_FLOW_CAPACITY 32
#define NET_FLOW_TAG_RESERVED 0xFFFF        /* the stack's ZB_STACK_TAG_DEVICE_OBJECT, which net.c asserts */
#define NET_REQUEST_TIMEOUT_MS 30000        /* from taken to confirmed, retries and routing included */

typedef enum NetFlowState
{
    NET_FLOW_FREE = 0,
    NET_FLOW_QUEUED = 1,
    NET_FLOW_SENT = 2
} NetFlowState;

/* How an expired request left. */
typedef enum NetFlowLeft
{
    NET_FLOW_LEFT_NONE = 0,
    NET_FLOW_LEFT_TIMEOUT = 1,      /* at its deadline */
    NET_FLOW_LEFT_HELD = 2          /* held and never sent, at its held deadline */
} NetFlowLeft;

typedef struct NetFlowSlot
{
    NetFlowState state;
    uint16_t stackTag;          /* while sent */
    int isHeld;                 /* it waited for a save while queued */
    uint32_t order;             /* taken order, so the oldest goes first */
    uint32_t deadlineMs;
    uint32_t heldDeadlineMs;
    NetDataRequest request;
} NetFlowSlot;

typedef struct NetFlow
{
    NetFlowSlot slots[NET_FLOW_CAPACITY];
    uint32_t count;
    uint32_t nextOrder;
    uint16_t nextStackTag;
    uint32_t refused;           /* takes that found the table full */
    uint32_t unknownConfirms;   /* confirms for no sent request: late after an expiry, or not ours */
} NetFlow;

void NetFlow_Init(NetFlow *flow);
uint32_t NetFlow_Count(const NetFlow *flow);
/* The requests the stack holds: sent, not yet confirmed. */
uint32_t NetFlow_SentCount(const NetFlow *flow);

/* Queues a copy of request. DC_ERR_NO_SPACE when full, and nothing is taken. */
DcStatus NetFlow_Take(NetFlow *flow, const NetDataRequest *request, uint32_t nowMs);
/* The oldest queued request, or 0. */
NetFlowSlot *NetFlow_NextQueued(NetFlow *flow);
/* A tag for the next request handed to the stack: neither reserved nor held by a sent request. */
uint16_t NetFlow_FreeTag(const NetFlow *flow);
/* slot, queued, was taken by the stack under tag, which NetFlow_FreeTag gave. */
void NetFlow_MarkSent(NetFlow *flow, NetFlowSlot *slot, uint16_t tag);

/* The sent request under stackTag leaves: 1 and its copy, or 0 when no sent request has the tag. */
int NetFlow_Confirm(NetFlow *flow, uint16_t stackTag, NetDataRequest *out);
/* A slot that leaves by itself; out holds the request. */
void NetFlow_Release(NetFlow *flow, NetFlowSlot *slot, NetDataRequest *out);
/* Every queued request marked held; how many were not before. */
uint32_t NetFlow_MarkHeld(NetFlow *flow);
/* One request past its deadline, or held past its held deadline, leaves: how, and its
   copy; NET_FLOW_LEFT_NONE when none is. */
NetFlowLeft NetFlow_TakeExpired(NetFlow *flow, uint32_t nowMs, NetDataRequest *out);
/* One request, whatever its state, leaves: 1 and its copy, or 0 when the table is empty. */
int NetFlow_TakeAny(NetFlow *flow, NetDataRequest *out);

#endif /* NET_FLOW_H */
