/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/net/net_flow: order, tags, deadlines, the full table and every way out. */

#include <string.h>
#include "harness.h"
#include "net_flow.h"

static NetFlow s_flow;

static NetDataRequest testRequest(uint16_t tag)
{
    NetDataRequest request;

    memset(&request, 0, sizeof(request));
    request.tag = tag;
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = 0x1234;
    return request;
}

static void testOrderAndTags(void)
{
    NetDataRequest request;
    NetFlowSlot *slot;
    uint16_t first;
    uint16_t second;

    NetFlow_Init(&s_flow);
    request = testRequest(10);
    NetFlow_Take(&s_flow, &request, 0);
    request = testRequest(11);
    NetFlow_Take(&s_flow, &request, 0);

    slot = NetFlow_NextQueued(&s_flow);
    CHECK(slot && slot->request.tag == 10, "the oldest queued request goes first");
    first = NetFlow_FreeTag(&s_flow);
    NetFlow_MarkSent(&s_flow, slot, first);
    slot = NetFlow_NextQueued(&s_flow);
    CHECK(slot && slot->request.tag == 11, "then the next");
    second = NetFlow_FreeTag(&s_flow);
    NetFlow_MarkSent(&s_flow, slot, second);
    CHECK(first != second, "each sent request has a tag of its own");
    CHECK(!NetFlow_NextQueued(&s_flow), "nothing is left queued");

    CHECK(NetFlow_Confirm(&s_flow, second, &request) && request.tag == 11, "a confirm finds its request by the tag");
    CHECK(!NetFlow_Confirm(&s_flow, second, &request), "and only once");
    CHECK(s_flow.unknownConfirms == 1, "the second is counted as unknown");
    CHECK(NetFlow_Count(&s_flow) == 1, "one request is left");
}

static void testReservedTag(void)
{
    NetDataRequest request = testRequest(1);
    NetFlowSlot *slot;
    uint16_t tag;

    NetFlow_Init(&s_flow);
    s_flow.nextStackTag = NET_FLOW_TAG_RESERVED;
    NetFlow_Take(&s_flow, &request, 0);
    slot = NetFlow_NextQueued(&s_flow);
    tag = NetFlow_FreeTag(&s_flow);
    CHECK(tag != NET_FLOW_TAG_RESERVED, "the stack's own tag is never handed out");
    NetFlow_MarkSent(&s_flow, slot, tag);
    CHECK(tag == 0 && s_flow.nextStackTag == 1, "the tags wrap past it");
}

static void testTagsInUseAreSkipped(void)
{
    NetDataRequest request = testRequest(1);
    NetFlowSlot *slot;
    uint16_t held;

    NetFlow_Init(&s_flow);
    NetFlow_Take(&s_flow, &request, 0);
    NetFlow_Take(&s_flow, &request, 0);
    slot = NetFlow_NextQueued(&s_flow);
    held = NetFlow_FreeTag(&s_flow);
    NetFlow_MarkSent(&s_flow, slot, held);
    s_flow.nextStackTag = held;
    CHECK(NetFlow_FreeTag(&s_flow) != held, "a tag a sent request holds is not handed out again");
}

static void testFull(void)
{
    NetDataRequest request = testRequest(1);
    uint32_t i;

    NetFlow_Init(&s_flow);

    for (i = 0; i < NET_FLOW_CAPACITY; i++)
        NetFlow_Take(&s_flow, &request, 0);

    CHECK(NetFlow_Take(&s_flow, &request, 0) == DC_ERR_NO_SPACE, "a full table refuses");
    CHECK(s_flow.refused == 1 && NetFlow_Count(&s_flow) == NET_FLOW_CAPACITY, "counts it and takes nothing");
    NetFlow_TakeAny(&s_flow, &request);
    CHECK(NetFlow_Take(&s_flow, &request, 0) == DC_OK, "a request that left makes room");
}

static void testDeadlines(void)
{
    NetDataRequest request;
    NetFlowSlot *slot;

    NetFlow_Init(&s_flow);
    request = testRequest(1);
    NetFlow_Take(&s_flow, &request, 1000);
    request = testRequest(2);
    NetFlow_Take(&s_flow, &request, 5000);

    CHECK(!NetFlow_TakeExpired(&s_flow, 1000 + NET_REQUEST_TIMEOUT_MS - 1, &request), "nothing expires early");
    CHECK(NetFlow_TakeExpired(&s_flow, 1000 + NET_REQUEST_TIMEOUT_MS, &request) == NET_FLOW_LEFT_TIMEOUT && request.tag == 1,
          "a request expires at its deadline, timed out");
    CHECK(!NetFlow_TakeExpired(&s_flow, 1000 + NET_REQUEST_TIMEOUT_MS, &request), "the later one does not yet");
    slot = NetFlow_NextQueued(&s_flow);
    NetFlow_MarkSent(&s_flow, slot, NetFlow_FreeTag(&s_flow));
    CHECK(NetFlow_SentCount(&s_flow) == 1, "the stack has the one sent");
    CHECK(NetFlow_TakeExpired(&s_flow, 5000 + NET_REQUEST_TIMEOUT_MS, &request) == NET_FLOW_LEFT_TIMEOUT && request.tag == 2,
          "one the stack took times out at its deadline too");
    CHECK(NetFlow_SentCount(&s_flow) == 0, "and the stack has none of ours");

    NetFlow_Init(&s_flow);
    request = testRequest(3);
    NetFlow_Take(&s_flow, &request, 0xFFFFFF00);
    CHECK(!NetFlow_TakeExpired(&s_flow, 0x100, &request), "a deadline across the clock's wrap is not reached early");
    CHECK(NetFlow_TakeExpired(&s_flow, 0xFFFFFF00 + NET_REQUEST_TIMEOUT_MS, &request), "and is reached on time");
}

/* Requests held for a save: each marked once, and one still queued that its client
   sends again leaves as held at its held deadline, before the client's own wait ends;
   one sent after the hold, by its deadline as any other. */
static void testHeld(void)
{
    NetDataRequest request;
    NetFlowSlot *slot;

    NetFlow_Init(&s_flow);
    request = testRequest(1);
    request.isResent = 1;
    NetFlow_Take(&s_flow, &request, 1000);
    request = testRequest(2);
    request.isResent = 1;
    NetFlow_Take(&s_flow, &request, 1000);
    CHECK(!NetFlow_TakeExpired(&s_flow, 1000 + NET_HELD_TIMEOUT_MS, &request), "a request not held keeps its own deadline");
    CHECK(NetFlow_MarkHeld(&s_flow) == 2 && NetFlow_MarkHeld(&s_flow) == 0, "both queued are marked held, each once");
    request = testRequest(3);
    request.isResent = 1;
    NetFlow_Take(&s_flow, &request, 1000 + NET_HELD_TIMEOUT_MS);
    CHECK(NetFlow_MarkHeld(&s_flow) == 1, "one taken during the hold is marked when it waits");

    slot = NetFlow_NextQueued(&s_flow);
    NetFlow_MarkSent(&s_flow, slot, NetFlow_FreeTag(&s_flow));
    CHECK(!NetFlow_TakeExpired(&s_flow, 1000 + NET_HELD_TIMEOUT_MS - 1, &request), "none leaves before the held deadline");
    CHECK(NetFlow_TakeExpired(&s_flow, 1000 + NET_HELD_TIMEOUT_MS, &request) == NET_FLOW_LEFT_HELD && request.tag == 2,
          "one held and never sent leaves as held at it");
    CHECK(!NetFlow_TakeExpired(&s_flow, 1000 + NET_HELD_TIMEOUT_MS, &request), "the one sent after the hold does not");
    CHECK(NetFlow_TakeExpired(&s_flow, 1000 + 2 * NET_HELD_TIMEOUT_MS, &request) == NET_FLOW_LEFT_HELD && request.tag == 3,
          "the one taken during the hold leaves at its own held deadline");
    CHECK(NetFlow_TakeExpired(&s_flow, 1000 + NET_REQUEST_TIMEOUT_MS, &request) == NET_FLOW_LEFT_TIMEOUT && request.tag == 1,
          "and the one sent times out at its deadline");
    CHECK(NET_HELD_TIMEOUT_MS < NET_REQUEST_TIMEOUT_MS, "a held request leaves before any would time out");
}

/* One whose client never sends it again, an answer or a groupcast the client was told
   is done: held, it waits for the network's own deadline, and leaves as held only then. */
static void testHeldNotResent(void)
{
    NetDataRequest request;

    NetFlow_Init(&s_flow);
    request = testRequest(4);
    NetFlow_Take(&s_flow, &request, 1000);
    CHECK(NetFlow_MarkHeld(&s_flow) == 1, "held");
    CHECK(!NetFlow_TakeExpired(&s_flow, 1000 + NET_HELD_TIMEOUT_MS, &request) &&
              !NetFlow_TakeExpired(&s_flow, 1000 + NET_REQUEST_TIMEOUT_MS - 1, &request),
          "it does not leave at the held deadline, nor before the network's own");
    CHECK(NetFlow_TakeExpired(&s_flow, 1000 + NET_REQUEST_TIMEOUT_MS, &request) == NET_FLOW_LEFT_HELD && request.tag == 4,
          "at that, never sent, it leaves as held");
}

static void testFlushOrder(void)
{
    NetDataRequest request;

    NetFlow_Init(&s_flow);
    request = testRequest(5);
    NetFlow_Take(&s_flow, &request, 0);
    request = testRequest(6);
    NetFlow_Take(&s_flow, &request, 0);

    CHECK(NetFlow_TakeAny(&s_flow, &request) && request.tag == 5, "a flush takes the oldest first");
    CHECK(NetFlow_TakeAny(&s_flow, &request) && request.tag == 6, "then the next");
    CHECK(!NetFlow_TakeAny(&s_flow, &request) && NetFlow_Count(&s_flow) == 0, "until none is left");
}

int main(void)
{
    testOrderAndTags();
    testReservedTag();
    testTagsInUseAreSkipped();
    testFull();
    testDeadlines();
    testHeld();
    testHeldNotResent();
    testFlushOrder();
    return Harness_Finish("net_flow");
}
