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
#include "net_permit.h"

void NetPermit_Init(NetPermit *permit)
{
    Dc_memset(permit, 0, sizeof(*permit));
    permit->state = NET_PERMIT_CLOSED;
}

void NetPermit_Set(NetPermit *permit, uint8_t seconds, uint32_t nowMs)
{
    if (seconds != 0)
    {
        permit->state = NET_PERMIT_OPEN;
        permit->isDue = 1;
        permit->untilMs = nowMs + (uint32_t)seconds * 1000u;
        return;
    }

    if (permit->state == NET_PERMIT_OPEN)
        permit->state = NET_PERMIT_CLOSING;

    permit->isDue = 0;
}

int NetPermit_Due(NetPermit *permit, uint32_t nowMs, uint8_t *seconds, uint8_t *sequence)
{
    uint32_t leftS;

    switch (permit->state)
    {
    case NET_PERMIT_CLOSED:
        return 0;

    case NET_PERMIT_CLOSING:
        *seconds = 0;
        *sequence = permit->sequence;
        return 1;

    case NET_PERMIT_OPEN:
        break;
    }

    /* past its end, across the wrap of the millisecond clock */
    if (DcDeadline_IsReached(permit->untilMs, nowMs))
    {
        permit->state = NET_PERMIT_CLOSED;
        permit->isDue = 0;
        return 0;
    }

    if (nowMs - permit->sentMs >= NET_PERMIT_RESEND_MS)
        permit->isDue = 1;

    if (!permit->isDue)
        return 0;

    leftS = (permit->untilMs - nowMs + 999u) / 1000u;

    if (leftS > NET_PERMIT_BROADCAST_MAX_S)
        leftS = NET_PERMIT_BROADCAST_MAX_S;

    *seconds = (uint8_t)leftS;
    *sequence = permit->sequence;
    return 1;
}

void NetPermit_Sent(NetPermit *permit, uint32_t nowMs)
{
    if (permit->state == NET_PERMIT_CLOSING)
        permit->state = NET_PERMIT_CLOSED;

    permit->isDue = 0;
    permit->sentMs = nowMs;
    permit->sequence++;
}
