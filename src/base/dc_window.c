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
#include "dc_window.h"

void DcWindow_Open(DcWindow *window, uint32_t seconds, uint32_t nowMs)
{
    if (seconds > DC_WINDOW_SECONDS_MAX)
        seconds = DC_WINDOW_SECONDS_MAX;

    window->isOpen = seconds != 0;
    window->untilMs = nowMs + seconds * 1000u;
}

void DcWindow_CloseWhenEnded(DcWindow *window, uint32_t nowMs)
{
    if (window->isOpen && DcDeadline_IsReached(window->untilMs, nowMs))
        window->isOpen = 0;
}

uint32_t DcWindow_SecondsLeft(const DcWindow *window, uint32_t nowMs)
{
    if (!window->isOpen)
        return 0;

    if (DcDeadline_IsReached(window->untilMs, nowMs))
        return 0;

    return (window->untilMs - nowMs + 999u) / 1000u;
}
