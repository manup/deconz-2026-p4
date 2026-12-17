/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zigbee/zigbee_requests: order, tags, deadlines, the full table and every way out. */

#include "dc_mem.h"
#include "harness.h"
#include "zigbee_requests.h"

static ZigbeeRequests s_flow;

static ZigbeeApsDataRequest testRequest(uint16_t tag)
{
    ZigbeeApsDataRequest request;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = tag;
    request.dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    request.dstAddress = 0x1234;
    return request;
}

static void testOrderAndTags(void)
{
    ZigbeeApsDataRequest request;
    ZigbeeRequestsSlot *slot;
    uint16_t first;
    uint16_t second;

    ZigbeeRequests_Init(&s_flow);
    request = testRequest(10);
    ZigbeeRequests_Queue(&s_flow, &request, 0);
    request = testRequest(11);
    ZigbeeRequests_Queue(&s_flow, &request, 0);

    slot = ZigbeeRequests_NextQueued(&s_flow);
    CHECK(slot && slot->request.tag == 10, "the oldest queued request goes first");
    first = ZigbeeRequests_FreeTag(&s_flow);
    ZigbeeRequests_MarkSent(&s_flow, slot, first);
    slot = ZigbeeRequests_NextQueued(&s_flow);
    CHECK(slot && slot->request.tag == 11, "then the next");
    second = ZigbeeRequests_FreeTag(&s_flow);
    ZigbeeRequests_MarkSent(&s_flow, slot, second);
    CHECK(first != second, "each sent request has a tag of its own");
    CHECK(!ZigbeeRequests_NextQueued(&s_flow), "nothing is left queued");

    CHECK(ZigbeeRequests_Confirm(&s_flow, second, &request) && request.tag == 11, "a confirm finds its request by the tag");
    CHECK(!ZigbeeRequests_Confirm(&s_flow, second, &request), "and only once");
    CHECK(s_flow.unknownConfirms == 1, "the second is counted as unknown");
    CHECK(ZigbeeRequests_Count(&s_flow) == 1, "one request is left");
}

static void testReservedTag(void)
{
    ZigbeeApsDataRequest request = testRequest(1);
    ZigbeeRequestsSlot *slot;
    uint16_t tag;

    ZigbeeRequests_Init(&s_flow);
    s_flow.nextStackTag = ZIGBEE_REQUESTS_TAG_PERMIT;
    ZigbeeRequests_Queue(&s_flow, &request, 0);
    slot = ZigbeeRequests_NextQueued(&s_flow);
    tag = ZigbeeRequests_FreeTag(&s_flow);
    CHECK(tag != ZIGBEE_REQUESTS_TAG_PERMIT && tag != ZIGBEE_REQUESTS_TAG_RESERVED,
          "neither the network's own tag nor the stack's is handed out");
    ZigbeeRequests_MarkSent(&s_flow, slot, tag);
    CHECK(tag == 0 && s_flow.nextStackTag == 1, "the tags wrap past it");
}

static void testTagsInUseAreSkipped(void)
{
    ZigbeeApsDataRequest request = testRequest(1);
    ZigbeeRequestsSlot *slot;
    uint16_t held;

    ZigbeeRequests_Init(&s_flow);
    ZigbeeRequests_Queue(&s_flow, &request, 0);
    ZigbeeRequests_Queue(&s_flow, &request, 0);
    slot = ZigbeeRequests_NextQueued(&s_flow);
    held = ZigbeeRequests_FreeTag(&s_flow);
    ZigbeeRequests_MarkSent(&s_flow, slot, held);
    s_flow.nextStackTag = held;
    CHECK(ZigbeeRequests_FreeTag(&s_flow) != held, "a tag a sent request holds is not handed out again");
}

static void testFull(void)
{
    ZigbeeApsDataRequest request = testRequest(1);
    uint32_t i;

    ZigbeeRequests_Init(&s_flow);

    for (i = 0; i < ZIGBEE_REQUESTS_CAPACITY; i++)
        ZigbeeRequests_Queue(&s_flow, &request, 0);

    CHECK(ZigbeeRequests_Queue(&s_flow, &request, 0) == DC_ERR_NO_SPACE, "a full table refuses");
    CHECK(s_flow.refused == 1 && ZigbeeRequests_Count(&s_flow) == ZIGBEE_REQUESTS_CAPACITY, "counts it and takes nothing");
    ZigbeeRequests_PopAny(&s_flow, &request);
    CHECK(ZigbeeRequests_Queue(&s_flow, &request, 0) == DC_OK, "a request that left makes room");
}

static void testDeadlines(void)
{
    ZigbeeApsDataRequest request;

    ZigbeeRequests_Init(&s_flow);
    request = testRequest(1);
    ZigbeeRequests_Queue(&s_flow, &request, 1000);
    request = testRequest(2);
    ZigbeeRequests_Queue(&s_flow, &request, 5000);

    CHECK(!ZigbeeRequests_PopExpired(&s_flow, 1000 + ZIGBEE_REQUEST_TIMEOUT_MS - 1, &request), "nothing expires early");
    CHECK(ZigbeeRequests_PopExpired(&s_flow, 1000 + ZIGBEE_REQUEST_TIMEOUT_MS, &request) && request.tag == 1,
          "a request expires at its deadline");
    CHECK(!ZigbeeRequests_PopExpired(&s_flow, 1000 + ZIGBEE_REQUEST_TIMEOUT_MS, &request), "the later one does not yet");

    ZigbeeRequests_Init(&s_flow);
    request = testRequest(3);
    ZigbeeRequests_Queue(&s_flow, &request, 0xFFFFFF00);
    CHECK(!ZigbeeRequests_PopExpired(&s_flow, 0x100, &request), "a deadline across the clock's wrap is not reached early");
    CHECK(ZigbeeRequests_PopExpired(&s_flow, 0xFFFFFF00 + ZIGBEE_REQUEST_TIMEOUT_MS, &request), "and is reached on time");
}

static void testFlushOrder(void)
{
    ZigbeeApsDataRequest request;

    ZigbeeRequests_Init(&s_flow);
    request = testRequest(5);
    ZigbeeRequests_Queue(&s_flow, &request, 0);
    request = testRequest(6);
    ZigbeeRequests_Queue(&s_flow, &request, 0);

    CHECK(ZigbeeRequests_PopAny(&s_flow, &request) && request.tag == 5, "a flush takes the oldest first");
    CHECK(ZigbeeRequests_PopAny(&s_flow, &request) && request.tag == 6, "then the next");
    CHECK(!ZigbeeRequests_PopAny(&s_flow, &request) && ZigbeeRequests_Count(&s_flow) == 0, "until none is left");
}

int main(void)
{
    testOrderAndTags();
    testReservedTag();
    testTagsInUseAreSkipped();
    testFull();
    testDeadlines();
    testFlushOrder();
    return Harness_Finish("zigbee_requests");
}
