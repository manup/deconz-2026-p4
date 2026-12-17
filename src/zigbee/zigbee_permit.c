/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_deadline.h"
#include "dc_mem.h"
#include "zigbee_permit.h"

void ZigbeePermit_Init(ZigbeePermit *permit)
{
    Dc_memset(permit, 0, sizeof(*permit));
    permit->state = ZIGBEE_PERMIT_CLOSED;
}

void ZigbeePermit_Set(ZigbeePermit *permit, uint8_t seconds, uint32_t nowMs)
{
    if (seconds != 0)
    {
        permit->state = ZIGBEE_PERMIT_OPEN;
        permit->isDue = 1;
        permit->untilMs = nowMs + (uint32_t)seconds * 1000u;
        return;
    }

    if (permit->state == ZIGBEE_PERMIT_OPEN)
        permit->state = ZIGBEE_PERMIT_CLOSING;

    permit->isDue = 0;
}

int ZigbeePermit_Due(ZigbeePermit *permit, uint32_t nowMs, uint8_t *seconds, uint8_t *sequence)
{
    uint32_t leftS;

    switch (permit->state)
    {
    case ZIGBEE_PERMIT_CLOSED:
        return 0;

    case ZIGBEE_PERMIT_CLOSING:
        *seconds = 0;
        *sequence = permit->sequence;
        return 1;

    case ZIGBEE_PERMIT_OPEN:
        break;
    }

    /* past its end, across the wrap of the millisecond clock */
    if (DcDeadline_IsReached(permit->untilMs, nowMs))
    {
        permit->state = ZIGBEE_PERMIT_CLOSED;
        permit->isDue = 0;
        return 0;
    }

    if (nowMs - permit->sentMs >= ZIGBEE_PERMIT_RESEND_MS)
        permit->isDue = 1;

    if (!permit->isDue)
        return 0;

    leftS = (permit->untilMs - nowMs + 999u) / 1000u;

    if (leftS > ZIGBEE_PERMIT_BROADCAST_MAX_S)
        leftS = ZIGBEE_PERMIT_BROADCAST_MAX_S;

    *seconds = (uint8_t)leftS;
    *sequence = permit->sequence;
    return 1;
}

void ZigbeePermit_Sent(ZigbeePermit *permit, uint32_t nowMs)
{
    if (permit->state == ZIGBEE_PERMIT_CLOSING)
        permit->state = ZIGBEE_PERMIT_CLOSED;

    permit->isDue = 0;
    permit->sentMs = nowMs;
    permit->sequence++;
}
