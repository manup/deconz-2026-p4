/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_DEADLINE_H
#define CORE_DEADLINE_H

/* The earliest of the behaviours' deadlines, which the core arms its one timer for. Times are the
   monotonic clock's milliseconds, compared across its wrap; a behaviour that keeps wall-clock
   seconds (schedules, rules) has its time turned into one. Pure: the caller's state and clocks. */

#include <stdint.h>

#define CORE_DEADLINE_WALL_MAX_S 86400      /* seconds; a wall-clock deadline further out is armed this far from now */

typedef struct CoreDeadline
{
    int isSet;
    uint32_t atMs;
} CoreDeadline;

/* atMs held when no deadline is held yet or it is earlier than the one held. */
void CoreDeadline_KeepEarlier(CoreDeadline *deadline, uint32_t atMs);

/* The monotonic time of wall-clock second atS, where nowS and nowMs are the same instant on the two
   clocks: nowMs when atS is not after nowS, at most CORE_DEADLINE_WALL_MAX_S seconds after nowMs. */
uint32_t CoreDeadline_FromWall(int64_t atS, int64_t nowS, uint32_t nowMs);

#endif /* CORE_DEADLINE_H */
