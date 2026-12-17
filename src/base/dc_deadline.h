/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_DEADLINE_H
#define DC_DEADLINE_H

#include <stdint.h>

#define DC_DEADLINE_WALL_AHEAD_MAX_S 86400
#define DC_WINDOW_SECONDS_MAX 2000000u

typedef struct DcDeadline
{
    int isSet;
    uint32_t atMs;
} DcDeadline;

int DcDeadline_IsReached(uint32_t atMs, uint32_t nowMs);
void DcDeadline_KeepEarlier(DcDeadline *deadline, uint32_t atMs);
uint32_t DcDeadline_MonotonicOfWallSecond(int64_t atS, uint64_t wallMs, uint32_t monotonicMs);

typedef struct DcWindow
{
    int isOpen;
    uint32_t untilMs;
} DcWindow;

/* Open for seconds from nowMs, at most DC_WINDOW_SECONDS_MAX; 0 closes it. */
void DcWindow_Open(DcWindow *window, uint32_t seconds, uint32_t nowMs);
/* The seconds it stays open at nowMs, rounded up; 0 when closed or past its end. */
uint32_t DcWindow_SecondsLeft(const DcWindow *window, uint32_t nowMs);

#endif /* DC_DEADLINE_H */
