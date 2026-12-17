/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZIGBEE_REQUESTS_H
#define ZIGBEE_REQUESTS_H

/* The requests a network holds for its clients, from the moment one is taken until
   its outcome is known.

   A request is queued until the stack takes it, then sent until the stack confirms
   it under the tag given here. Every request taken leaves exactly once: confirmed by
   its tag, expired at its deadline, or flushed. The table never hands out the tag
   the stack keeps for its device object, nor the network's own, nor one a sent request
   still holds. Time is a parameter. */

#include <stdint.h>
#include "dc_status.h"
#include "zigbee_types.h"

#define ZIGBEE_REQUESTS_CAPACITY 32
#define ZIGBEE_REQUESTS_TAG_RESERVED 0xFFFF        /* the stack's ZB_STACK_TAG_DEVICE_OBJECT */
#define ZIGBEE_REQUESTS_TAG_PERMIT 0xFFFE          /* the network's own Mgmt_Permit_Joining_req, never a client's */
#define ZIGBEE_REQUEST_TIMEOUT_MS 30000        /* from taken to confirmed, retries and routing included */

typedef enum ZigbeeRequestsState
{
    ZIGBEE_REQUESTS_FREE = 0,
    ZIGBEE_REQUESTS_QUEUED = 1,
    ZIGBEE_REQUESTS_SENT = 2
} ZigbeeRequestsState;

typedef struct ZigbeeRequestsSlot
{
    ZigbeeRequestsState state;
    uint16_t stackTag;          /* while sent */
    uint32_t order;             /* taken order, so the oldest goes first */
    uint32_t deadlineMs;
    ZigbeeApsDataRequest request;
} ZigbeeRequestsSlot;

typedef struct ZigbeeRequests
{
    ZigbeeRequestsSlot slots[ZIGBEE_REQUESTS_CAPACITY];
    uint32_t count;
    uint32_t nextOrder;
    uint16_t nextStackTag;
    uint32_t refused;           /* takes that found the table full */
    uint32_t unknownConfirms;   /* confirms for no sent request: late after an expiry, or not ours */
} ZigbeeRequests;

void ZigbeeRequests_Init(ZigbeeRequests *flow);
uint32_t ZigbeeRequests_Count(const ZigbeeRequests *flow);

/* Queues a copy of request. DC_ERR_NO_SPACE when full, and nothing is taken. */
DcStatus ZigbeeRequests_Queue(ZigbeeRequests *flow, const ZigbeeApsDataRequest *request, uint32_t nowMs);
/* The oldest queued request, or 0. */
ZigbeeRequestsSlot *ZigbeeRequests_NextQueued(ZigbeeRequests *flow);
/* A tag for the next request handed to the stack: neither reserved nor held by a sent request. */
uint16_t ZigbeeRequests_FreeTag(const ZigbeeRequests *flow);
/* slot, queued, was taken by the stack under tag, which ZigbeeRequests_FreeTag gave. */
void ZigbeeRequests_MarkSent(ZigbeeRequests *flow, ZigbeeRequestsSlot *slot, uint16_t tag);

/* The sent request under stackTag leaves: 1 and its copy, or 0 when no sent request has the tag. */
int ZigbeeRequests_Confirm(ZigbeeRequests *flow, uint16_t stackTag, ZigbeeApsDataRequest *out);
/* A slot that leaves by itself; out holds the request. */
void ZigbeeRequests_Release(ZigbeeRequests *flow, ZigbeeRequestsSlot *slot, ZigbeeApsDataRequest *out);
/* One request past its deadline leaves: 1 and its copy, or 0 when none is. */
int ZigbeeRequests_PopExpired(ZigbeeRequests *flow, uint32_t nowMs, ZigbeeApsDataRequest *out);
/* One request, whatever its state, leaves: 1 and its copy, or 0 when the table is empty. */
int ZigbeeRequests_PopAny(ZigbeeRequests *flow, ZigbeeApsDataRequest *out);

#endif /* ZIGBEE_REQUESTS_H */
