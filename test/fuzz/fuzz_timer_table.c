/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The timer table against a model of it, under any sequence of starts, stops,
   clock advances and expiry takes, with more keys than the table has entries.

   Held: a start is refused exactly when the table is full of other timers; a take
   returns an armed, expired timer with the earliest deadline, or nothing when the
   model has none expired. */

#include "fuzz.h"
#include "timer_table.h"

#define FUZZ_OWNERS 16
#define FUZZ_IDS 8
#define FUZZ_KEYS (FUZZ_OWNERS * FUZZ_IDS)

typedef struct FuzzModel
{
    int isArmed[FUZZ_KEYS];
    uint64_t deadlineMs[FUZZ_KEYS];
    uint32_t armedCount;
} FuzzModel;

static TimerTable s_table;
static FuzzModel s_model;

static void fuzzStart(uint32_t key, uint64_t nowMs, uint32_t timeoutMs)
{
    DcStatus status;

    status = TimerTable_Start(&s_table, key / FUZZ_IDS, key % FUZZ_IDS, nowMs, timeoutMs);

    if (!s_model.isArmed[key] && s_model.armedCount == TIMER_MAX)
    {
        FUZZ_REQUIRE(status == DC_ERR_NO_SPACE);
        return;
    }

    FUZZ_REQUIRE(status == DC_OK);

    if (!s_model.isArmed[key])
        s_model.armedCount++;

    s_model.isArmed[key] = 1;
    s_model.deadlineMs[key] = nowMs + timeoutMs;
}

static void fuzzStop(uint32_t key)
{
    TimerTable_Stop(&s_table, key / FUZZ_IDS, key % FUZZ_IDS);

    if (s_model.isArmed[key])
        s_model.armedCount--;

    s_model.isArmed[key] = 0;
}

static void fuzzTake(uint64_t nowMs)
{
    uint64_t earliest = 0;
    int hasExpired = 0;
    uint32_t owner;
    uint32_t timerId;
    uint32_t key;

    for (key = 0; key < FUZZ_KEYS; key++)
    {
        if (s_model.isArmed[key] && s_model.deadlineMs[key] <= nowMs && (!hasExpired || s_model.deadlineMs[key] < earliest))
        {
            earliest = s_model.deadlineMs[key];
            hasExpired = 1;
        }
    }

    if (!TimerTable_TakeExpired(&s_table, nowMs, &owner, &timerId))
    {
        FUZZ_REQUIRE(!hasExpired);
        return;
    }

    FUZZ_REQUIRE(owner < FUZZ_OWNERS && timerId < FUZZ_IDS);
    key = owner * FUZZ_IDS + timerId;
    FUZZ_REQUIRE(hasExpired && s_model.isArmed[key] && s_model.deadlineMs[key] == earliest);
    s_model.isArmed[key] = 0;
    s_model.armedCount--;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    FuzzInput in;
    uint64_t nowMs = 0;
    uint32_t key;
    uint8_t op;
    uint8_t arg;

    Fuzz_Begin(&in, data, size);
    TimerTable_Init(&s_table);

    for (key = 0; key < FUZZ_KEYS; key++)
        s_model.isArmed[key] = 0;

    s_model.armedCount = 0;

    while (!Fuzz_AtEnd(&in))
    {
        op = Fuzz_Byte(&in);
        arg = Fuzz_Byte(&in);
        key = arg % FUZZ_KEYS;

        switch (op % 4)
        {
        case 0:
            fuzzStart(key, nowMs, Fuzz_Byte(&in) % 64);
            break;

        case 1:
            fuzzStop(key);
            break;

        case 2:
            nowMs += arg % 32;
            break;

        default:
            fuzzTake(nowMs);
            break;
        }
    }

    return 0;
}
