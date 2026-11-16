/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/runtime/timer_table: deadlines, re-arming, stopping and the full table. */

#include "harness.h"
#include "timer_table.h"

static TimerTable s_table;

static void testExpiry(void)
{
    uint32_t owner;
    uint32_t timerId;

    TimerTable_Init(&s_table);
    TimerTable_Start(&s_table, 10, 1, 1000, 50);
    TimerTable_Start(&s_table, 10, 2, 1000, 20);

    CHECK(!TimerTable_TakeExpired(&s_table, 1019, &owner, &timerId), "nothing expires before its deadline");
    CHECK(TimerTable_TakeExpired(&s_table, 1100, &owner, &timerId) && timerId == 2, "the earliest deadline comes first");
    CHECK(TimerTable_TakeExpired(&s_table, 1100, &owner, &timerId) && timerId == 1 && owner == 10, "then the next");
    CHECK(!TimerTable_TakeExpired(&s_table, 1100, &owner, &timerId), "an expired timer is disarmed");
}

static void testRearmAndStop(void)
{
    uint32_t owner;
    uint32_t timerId;

    TimerTable_Init(&s_table);
    TimerTable_Start(&s_table, 10, 1, 0, 10);
    TimerTable_Start(&s_table, 10, 1, 5, 10);
    CHECK(!TimerTable_TakeExpired(&s_table, 14, &owner, &timerId), "re-arming moves the deadline");
    CHECK(TimerTable_TakeExpired(&s_table, 15, &owner, &timerId), "to the new one");
    CHECK(!TimerTable_TakeExpired(&s_table, 100, &owner, &timerId), "and keeps a single timer");

    TimerTable_Start(&s_table, 10, 1, 0, 10);
    TimerTable_Start(&s_table, 11, 1, 0, 10);
    TimerTable_Stop(&s_table, 10, 1);
    TimerTable_Stop(&s_table, 10, 7);
    CHECK(TimerTable_TakeExpired(&s_table, 10, &owner, &timerId) && owner == 11, "a stop takes only its owner's timer");
    CHECK(!TimerTable_TakeExpired(&s_table, 10, &owner, &timerId), "the stopped timer never expires");
}

static void testFull(void)
{
    uint32_t i;
    uint32_t owner;
    uint32_t timerId;

    TimerTable_Init(&s_table);

    for (i = 0; i < TIMER_MAX; i++)
        TimerTable_Start(&s_table, 1, i, 0, 10);

    CHECK(TimerTable_Start(&s_table, 1, TIMER_MAX, 0, 10) == DC_ERR_NO_SPACE, "a full table refuses a new timer");
    CHECK(TimerTable_Start(&s_table, 1, 0, 0, 20) == DC_OK, "but re-arms one it holds");
    CHECK(s_table.refused == 1, "the refusal is counted");
    TimerTable_TakeExpired(&s_table, 10, &owner, &timerId);
    CHECK(TimerTable_Start(&s_table, 1, TIMER_MAX, 0, 10) == DC_OK, "an expired timer frees its entry");
}

int main(void)
{
    testExpiry();
    testRearmAndStop();
    testFull();
    return Harness_Finish("timer_table");
}
