/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The supervisor's state machine under any sequence of events, stale, out of
   range and out of place ones included.

   Held after every event: a command names an existing component and a new step;
   once stopped, nothing more happens. Held at the end: a stop, followed only by
   deadlines, always ends, within two steps per component. */

#include "fuzz.h"
#include "sup.h"

#define FUZZ_SUP_COMPONENT_MAX 6

static SupAction fuzzHandle(Sup *sup, SupEventKind kind, uint32_t component, uint32_t step)
{
    SupEvent event;
    SupAction action;
    SupState before = sup->state;
    uint32_t stepBefore = sup->step;

    event.kind = kind;
    event.component = component;
    event.step = step;
    action = Sup_Handle(sup, &event);

    FUZZ_REQUIRE(sup->state <= SUP_STATE_STOPPED);

    if (action.kind == SUP_ACTION_START || action.kind == SUP_ACTION_STOP)
    {
        FUZZ_REQUIRE(action.component < sup->count);
        FUZZ_REQUIRE(action.step == stepBefore + 1 && action.step == sup->step);
        FUZZ_REQUIRE(action.component == sup->current);
    }
    else
    {
        FUZZ_REQUIRE(sup->step == stepBefore);
    }

    if (action.kind == SUP_ACTION_DONE)
        FUZZ_REQUIRE(sup->state == SUP_STATE_STOPPED);

    if (before == SUP_STATE_STOPPED)
        FUZZ_REQUIRE(action.kind == SUP_ACTION_NONE && sup->state == SUP_STATE_STOPPED);

    return action;
}

/* A stop, then every command left to run out: it must end. */
static void fuzzRequireStopEnds(Sup *sup)
{
    uint32_t bound = 2 * sup->count + 4;
    uint32_t i;

    fuzzHandle(sup, SUP_EVENT_STOP, 0, 0);

    for (i = 0; i < bound && sup->state != SUP_STATE_STOPPED; i++)
    {
        if (sup->state == SUP_STATE_IDLE || sup->state == SUP_STATE_RUNNING)
            fuzzHandle(sup, SUP_EVENT_STOP, 0, 0);
        else
            fuzzHandle(sup, SUP_EVENT_DEADLINE, 0, sup->step);
    }

    FUZZ_REQUIRE(sup->state == SUP_STATE_STOPPED);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    FuzzInput in;
    Sup sup;
    SupEventKind kind;
    uint8_t arg;

    Fuzz_Begin(&in, data, size);
    Sup_Init(&sup, Fuzz_Byte(&in) % (FUZZ_SUP_COMPONENT_MAX + 1));

    while (!Fuzz_AtEnd(&in))
    {
        kind = (SupEventKind)(Fuzz_Byte(&in) % 6);
        arg = Fuzz_Byte(&in);

        /* components one past the end, and deadlines of the current or an earlier step */
        fuzzHandle(&sup, kind, arg % (sup.count + 2), sup.step - arg % 3);
    }

    fuzzRequireStopEnds(&sup);
    return 0;
}
