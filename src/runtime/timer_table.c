/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "timer_table.h"

static TimerEntry *timerFind(TimerTable *table, uint32_t owner, uint32_t timerId)
{
    TimerEntry *e;
    uint32_t i;

    for (i = 0; i < TIMER_MAX; i++)
    {
        e = &table->entries[i];

        if (e->isArmed && e->owner == owner && e->timerId == timerId)
            return e;
    }

    return 0;
}

static TimerEntry *timerFindFree(TimerTable *table)
{
    uint32_t i;

    for (i = 0; i < TIMER_MAX; i++)
    {
        if (!table->entries[i].isArmed)
            return &table->entries[i];
    }

    return 0;
}

void TimerTable_Init(TimerTable *table)
{
    uint32_t i;

    for (i = 0; i < TIMER_MAX; i++)
        table->entries[i].isArmed = 0;

    table->refused = 0;
}

DcStatus TimerTable_Start(TimerTable *table, uint32_t owner, uint32_t timerId, uint64_t nowMs, uint32_t timeoutMs)
{
    TimerEntry *e;

    e = timerFind(table, owner, timerId);

    if (!e)
        e = timerFindFree(table);

    if (!e)
    {
        table->refused++;
        return DC_ERR_NO_SPACE;
    }

    e->isArmed = 1;
    e->owner = owner;
    e->timerId = timerId;
    e->deadlineMs = nowMs + timeoutMs;
    return DC_OK;
}

void TimerTable_Stop(TimerTable *table, uint32_t owner, uint32_t timerId)
{
    TimerEntry *e;

    e = timerFind(table, owner, timerId);

    if (e)
        e->isArmed = 0;
}

int TimerTable_TakeExpired(TimerTable *table, uint64_t nowMs, uint32_t *owner, uint32_t *timerId)
{
    TimerEntry *earliest = 0;
    TimerEntry *e;
    uint32_t i;

    for (i = 0; i < TIMER_MAX; i++)
    {
        e = &table->entries[i];

        if (e->isArmed && e->deadlineMs <= nowMs && (!earliest || e->deadlineMs < earliest->deadlineMs))
            earliest = e;
    }

    if (!earliest)
        return 0;

    earliest->isArmed = 0;
    *owner = earliest->owner;
    *timerId = earliest->timerId;
    return 1;
}
