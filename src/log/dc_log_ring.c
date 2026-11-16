/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_log_ring.h"

void DcLogRing_Init(DcLogRing *ring)
{
    ring->first = 0;
    ring->count = 0;
    ring->refused = 0;
}

DcStatus DcLogRing_Put(DcLogRing *ring, const DcLogRecord *record)
{
    if (ring->count == DC_LOG_RING_MAX)
    {
        ring->refused++;
        return DC_ERR_NO_SPACE;
    }

    ring->records[(ring->first + ring->count) % DC_LOG_RING_MAX] = *record;
    ring->count++;
    return DC_OK;
}

int DcLogRing_Take(DcLogRing *ring, DcLogRecord *record)
{
    if (ring->count == 0)
        return 0;

    *record = ring->records[ring->first];
    ring->first = (ring->first + 1) % DC_LOG_RING_MAX;
    ring->count--;
    return 1;
}
