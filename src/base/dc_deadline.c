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

int DcDeadline_IsReached(uint32_t atMs, uint32_t nowMs)
{
    return (int32_t)(nowMs - atMs) >= 0;
}

void DcDeadline_KeepEarlier(DcDeadline *deadline, uint32_t atMs)
{
    if (deadline->isSet && DcDeadline_IsReached(deadline->atMs, atMs))
        return;

    deadline->isSet = 1;
    deadline->atMs = atMs;
}

uint32_t DcDeadline_MonotonicOfWallSecond(int64_t atS, uint64_t wallMs, uint32_t monotonicMs)
{
    int64_t wallS = (int64_t)(wallMs / 1000u);
    int64_t inMs;

    if (atS - wallS > DC_DEADLINE_WALL_AHEAD_MAX_S)
        return monotonicMs + DC_DEADLINE_WALL_AHEAD_MAX_S * 1000u;

    inMs = atS * 1000 - (int64_t)wallMs;

    if (inMs <= 0)
        return monotonicMs;

    return monotonicMs + (uint32_t)inMs;
}

void DcWindow_Open(DcWindow *window, uint32_t seconds, uint32_t nowMs)
{
    if (seconds > DC_WINDOW_SECONDS_MAX)
        seconds = DC_WINDOW_SECONDS_MAX;

    window->isOpen = seconds != 0;
    window->untilMs = nowMs + seconds * 1000u;
}

uint32_t DcWindow_SecondsLeft(const DcWindow *window, uint32_t nowMs)
{
    if (!window->isOpen)
        return 0;

    if (DcDeadline_IsReached(window->untilMs, nowMs))
        return 0;

    return (window->untilMs - nowMs + 999u) / 1000u;
}
