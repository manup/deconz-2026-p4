/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The request table under any sequence of takes, sends, confirms (right, stale or
   made up), expiries and flushes, with the clock moving.

   Held: every request taken leaves exactly once; a sent request's tag is neither the
   reserved one nor another sent request's; the count is what was taken less what
   left, and never above the capacity. */

#include "dc_mem.h"
#include "fuzz.h"
#include "zigbee_requests.h"

#define FUZZ_TAKEN_MAX 4096

typedef struct FuzzFlow
{
    ZigbeeRequests flow;
    uint8_t left[FUZZ_TAKEN_MAX];   /* by the client tag, which is the take's number */
    uint32_t taken;
    uint32_t leftCount;
    uint16_t sentTags[ZIGBEE_REQUESTS_CAPACITY];
    uint32_t sentCount;
} FuzzFlow;

static FuzzFlow s_fuzz;

static void fuzzLeave(const ZigbeeApsDataRequest *request)
{
    FUZZ_REQUIRE(request->tag < s_fuzz.taken);
    FUZZ_REQUIRE(s_fuzz.left[request->tag] == 0);
    s_fuzz.left[request->tag] = 1;
    s_fuzz.leftCount++;
}

static void fuzzRequireTags(void)
{
    const ZigbeeRequestsSlot *a;
    const ZigbeeRequestsSlot *b;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < ZIGBEE_REQUESTS_CAPACITY; i++)
    {
        a = &s_fuzz.flow.slots[i];

        if (a->state != ZIGBEE_REQUESTS_SENT)
            continue;

        FUZZ_REQUIRE(a->stackTag != ZIGBEE_REQUESTS_TAG_RESERVED);

        for (j = i + 1; j < ZIGBEE_REQUESTS_CAPACITY; j++)
        {
            b = &s_fuzz.flow.slots[j];
            FUZZ_REQUIRE(b->state != ZIGBEE_REQUESTS_SENT || b->stackTag != a->stackTag);
        }
    }
}

static void fuzzTake(uint32_t nowMs)
{
    ZigbeeApsDataRequest request;

    if (s_fuzz.taken == FUZZ_TAKEN_MAX)
        return;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = (uint16_t)s_fuzz.taken;

    if (ZigbeeRequests_Queue(&s_fuzz.flow, &request, nowMs) == DC_OK)
        s_fuzz.taken++;
    else
        FUZZ_REQUIRE(ZigbeeRequests_Count(&s_fuzz.flow) == ZIGBEE_REQUESTS_CAPACITY);
}

static void fuzzSend(void)
{
    ZigbeeRequestsSlot *slot;
    uint16_t tag;

    slot = ZigbeeRequests_NextQueued(&s_fuzz.flow);

    if (!slot)
        return;

    tag = ZigbeeRequests_FreeTag(&s_fuzz.flow);
    ZigbeeRequests_MarkSent(&s_fuzz.flow, slot, tag);

    if (s_fuzz.sentCount < ZIGBEE_REQUESTS_CAPACITY)
    {
        s_fuzz.sentTags[s_fuzz.sentCount] = tag;
        s_fuzz.sentCount++;
    }
}

/* A confirm for a tag that was sent once, maybe already confirmed, or for any tag. */
static void fuzzConfirm(uint8_t which, uint8_t made)
{
    ZigbeeApsDataRequest request;
    uint16_t tag = made;

    if (s_fuzz.sentCount != 0 && (which & 1))
        tag = s_fuzz.sentTags[which % s_fuzz.sentCount];

    if (ZigbeeRequests_Confirm(&s_fuzz.flow, tag, &request))
        fuzzLeave(&request);
}

static void fuzzStep(uint8_t op, uint8_t arg, uint32_t *nowMs)
{
    ZigbeeApsDataRequest request;

    switch (op % 6)
    {
    case 0:
        fuzzTake(*nowMs);
        break;

    case 1:
        fuzzSend();
        break;

    case 2:
        fuzzConfirm(arg, op);
        break;

    case 3:
        *nowMs += (uint32_t)arg * 500;

        while (ZigbeeRequests_PopExpired(&s_fuzz.flow, *nowMs, &request))
            fuzzLeave(&request);
        break;

    case 4:
        if (ZigbeeRequests_PopAny(&s_fuzz.flow, &request))
            fuzzLeave(&request);
        break;

    default:
        s_fuzz.flow.nextStackTag = (uint16_t)(0xFFF0 + arg % 32);
        break;
    }

    FUZZ_REQUIRE(ZigbeeRequests_Count(&s_fuzz.flow) == s_fuzz.taken - s_fuzz.leftCount);
    FUZZ_REQUIRE(ZigbeeRequests_Count(&s_fuzz.flow) <= ZIGBEE_REQUESTS_CAPACITY);
    fuzzRequireTags();
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    ZigbeeApsDataRequest request;
    FuzzInput in;
    uint32_t nowMs;
    uint8_t op;
    uint8_t arg;

    Fuzz_Begin(&in, data, size);
    Dc_memset(&s_fuzz, 0, sizeof(s_fuzz));
    ZigbeeRequests_Init(&s_fuzz.flow);
    nowMs = 0xFFFF0000u + Fuzz_Byte(&in);

    while (!Fuzz_AtEnd(&in))
    {
        op = Fuzz_Byte(&in);
        arg = Fuzz_Byte(&in);
        fuzzStep(op, arg, &nowMs);
    }

    /* the stop: whatever is left leaves now, and then every request taken has left */
    while (ZigbeeRequests_PopAny(&s_fuzz.flow, &request))
        fuzzLeave(&request);

    FUZZ_REQUIRE(s_fuzz.leftCount == s_fuzz.taken);
    return 0;
}
