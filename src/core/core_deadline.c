/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_deadline.h"

void CoreDeadline_Take(CoreDeadline *deadline, uint32_t atMs)
{
    if (deadline->hasDeadline && (int32_t)(atMs - deadline->atMs) >= 0)
        return;

    deadline->hasDeadline = 1;
    deadline->atMs = atMs;
}

uint32_t CoreDeadline_FromWall(int64_t atS, int64_t nowS, uint32_t nowMs)
{
    int64_t inS = atS - nowS;

    if (inS <= 0)
        return nowMs;

    if (inS > CORE_DEADLINE_WALL_MAX_S)
        inS = CORE_DEADLINE_WALL_MAX_S;

    return nowMs + (uint32_t)(inS * 1000);
}
