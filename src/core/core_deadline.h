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

#define CORE_DEADLINE_WALL_MAX_S 86400      /* a wall-clock time further out is taken as a day from now */

typedef struct CoreDeadline
{
    int hasDeadline;
    uint32_t atMs;
} CoreDeadline;

/* atMs taken when there is no deadline yet or it is earlier than the one held. */
void CoreDeadline_Take(CoreDeadline *deadline, uint32_t atMs);

/* The monotonic time of wall-clock second atS, nowS being nowMs: nowMs when atS is not after nowS,
   at most nowMs plus CORE_DEADLINE_WALL_MAX_S seconds. */
uint32_t CoreDeadline_FromWall(int64_t atS, int64_t nowS, uint32_t nowMs);

#endif /* CORE_DEADLINE_H */
