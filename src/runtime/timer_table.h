/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef TIMER_TABLE_H
#define TIMER_TABLE_H

/* The timer actor's table of one-shot timers, keyed by owner and timer id. Time is
   a parameter, so the table runs without a clock in tests. */

#include <stdint.h>
#include "dc_status.h"

#define TIMER_MAX 64

typedef struct TimerEntry
{
    int isArmed;
    uint32_t owner;
    uint32_t timerId;
    uint64_t deadlineMs;
} TimerEntry;

typedef struct TimerTable
{
    TimerEntry entries[TIMER_MAX];
    uint32_t refused;   /* starts that found the table full */
} TimerTable;

void TimerTable_Init(TimerTable *table);
/* Arms the timer, or re-arms it when it is already armed. DC_ERR_NO_SPACE when full. */
DcStatus TimerTable_Start(TimerTable *table, uint32_t owner, uint32_t timerId, uint64_t nowMs, uint32_t timeoutMs);
void TimerTable_Stop(TimerTable *table, uint32_t owner, uint32_t timerId);
/* 1 and the expired timer with the earliest deadline, disarmed; 0 when none expired. */
int TimerTable_TakeExpired(TimerTable *table, uint64_t nowMs, uint32_t *owner, uint32_t *timerId);

#endif /* TIMER_TABLE_H */
