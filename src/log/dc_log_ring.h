/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_LOG_RING_H
#define DC_LOG_RING_H

/* The log's record pool: a fixed ring, oldest first. A record put into a full ring
   is refused and counted, never overwriting one not yet written out. Not thread
   safe; dc_log.c serialises it. */

#include <stdint.h>
#include "dc_status.h"

#define DC_LOG_TEXT_MAX 160
#define DC_LOG_RING_MAX 256

typedef struct DcLogRecord
{
    uint64_t timeMs;
    uint8_t level;
    uint8_t component;
    uint16_t len;
    char text[DC_LOG_TEXT_MAX];
} DcLogRecord;

typedef struct DcLogRing
{
    DcLogRecord records[DC_LOG_RING_MAX];
    uint32_t first;
    uint32_t count;
    uint32_t refused;
} DcLogRing;

void DcLogRing_Init(DcLogRing *ring);
/* DC_ERR_NO_SPACE when full. */
DcStatus DcLogRing_Put(DcLogRing *ring, const DcLogRecord *record);
/* 1 and the oldest record, or 0 when empty. */
int DcLogRing_Take(DcLogRing *ring, DcLogRecord *record);

#endif /* DC_LOG_RING_H */
