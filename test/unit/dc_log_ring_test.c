/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/log/dc_log_ring: order, the full-ring policy, and wrapping around. */

#include "harness.h"
#include "dc_log_ring.h"

static DcLogRing s_ring;

static DcLogRecord testRecord(uint64_t timeMs)
{
    DcLogRecord record;

    record.timeMs = timeMs;
    record.level = 0;
    record.component = 0;
    record.len = 0;
    record.text[0] = '\0';
    return record;
}

static void testOrder(void)
{
    DcLogRecord record = testRecord(1);

    DcLogRing_Init(&s_ring);
    CHECK(!DcLogRing_Take(&s_ring, &record), "an empty ring gives nothing");
    record = testRecord(1);
    DcLogRing_Put(&s_ring, &record);
    record = testRecord(2);
    DcLogRing_Put(&s_ring, &record);
    CHECK(DcLogRing_Take(&s_ring, &record) && record.timeMs == 1, "the oldest record comes first");
    CHECK(DcLogRing_Take(&s_ring, &record) && record.timeMs == 2, "then the next");
    CHECK(!DcLogRing_Take(&s_ring, &record), "and then nothing");
}

static void testFull(void)
{
    DcLogRecord record;
    uint32_t i;

    DcLogRing_Init(&s_ring);

    for (i = 0; i < DC_LOG_RING_MAX; i++)
    {
        record = testRecord(i);
        DcLogRing_Put(&s_ring, &record);
    }

    record = testRecord(9999);
    CHECK(DcLogRing_Put(&s_ring, &record) == DC_ERR_NO_SPACE, "a full ring refuses");
    CHECK(s_ring.refused == 1, "the refusal is counted");
    CHECK(DcLogRing_Take(&s_ring, &record) && record.timeMs == 0, "a refusal overwrites nothing");
}

static void testWrap(void)
{
    DcLogRecord record;
    uint32_t i;
    int isOrdered = 1;

    DcLogRing_Init(&s_ring);

    for (i = 0; i < 3 * DC_LOG_RING_MAX; i++)
    {
        record = testRecord(i);
        DcLogRing_Put(&s_ring, &record);

        if (!DcLogRing_Take(&s_ring, &record) || record.timeMs != i)
            isOrdered = 0;
    }

    CHECK(isOrdered, "records keep their order across many wraps");
    CHECK(s_ring.count == 0 && s_ring.refused == 0, "nothing is left or lost");
}

int main(void)
{
    testOrder();
    testFull();
    testWrap();
    return Harness_Finish("log_ring");
}
