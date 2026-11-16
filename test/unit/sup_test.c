/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/app/sup: every transition of the supervisor's state machine. */

#include "harness.h"
#include "sup.h"

static Sup s_sup;

static SupAction testEvent(SupEventKind kind, uint32_t component)
{
    SupEvent event;

    event.kind = kind;
    event.component = component;
    event.step = s_sup.step;
    return Sup_Handle(&s_sup, &event);
}

static SupAction testReport(SupEventKind kind, uint32_t component, uint32_t tag)
{
    SupEvent event;

    event.kind = kind;
    event.component = component;
    event.step = tag;
    return Sup_Handle(&s_sup, &event);
}

static SupAction testDeadline(uint32_t step)
{
    SupEvent event;

    event.kind = SUP_EVENT_DEADLINE;
    event.component = 0;
    event.step = step;
    return Sup_Handle(&s_sup, &event);
}

static int testIs(SupAction action, SupActionKind kind, uint32_t component)
{
    return action.kind == kind && action.component == component;
}

static void testNoComponents(void)
{
    Sup_Init(&s_sup, 0);
    CHECK(testEvent(SUP_EVENT_START, 0).kind == SUP_ACTION_NONE, "with no components a start has nothing to do");
    CHECK(s_sup.state == SUP_STATE_RUNNING, "and runs at once");
    CHECK(testEvent(SUP_EVENT_STOP, 0).kind == SUP_ACTION_DONE, "a stop is done at once");

    Sup_Init(&s_sup, 3);
    CHECK(testEvent(SUP_EVENT_STOP, 0).kind == SUP_ACTION_DONE, "a stop before the start is done at once");
}

static void testOrder(void)
{
    Sup_Init(&s_sup, 3);
    CHECK(testIs(testEvent(SUP_EVENT_START, 0), SUP_ACTION_START, 0), "the first component starts first");
    CHECK(testIs(testEvent(SUP_EVENT_STARTED, 0), SUP_ACTION_START, 1), "the next starts once it started");
    CHECK(testIs(testEvent(SUP_EVENT_STARTED, 1), SUP_ACTION_START, 2), "and the last");
    CHECK(testEvent(SUP_EVENT_STARTED, 2).kind == SUP_ACTION_NONE, "the last start");
    CHECK(s_sup.state == SUP_STATE_RUNNING, "makes it run");
    CHECK(testIs(testEvent(SUP_EVENT_STOP, 0), SUP_ACTION_STOP, 2), "a stop begins with the last component");
    CHECK(testIs(testEvent(SUP_EVENT_STOPPED, 2), SUP_ACTION_STOP, 1), "and goes down");
    CHECK(testIs(testEvent(SUP_EVENT_STOPPED, 1), SUP_ACTION_STOP, 0), "to the first");
    CHECK(testEvent(SUP_EVENT_STOPPED, 0).kind == SUP_ACTION_DONE, "which ends it");
    CHECK(s_sup.state == SUP_STATE_STOPPED && !s_sup.hasFailed, "stopped, no failure");
    CHECK(s_sup.step == 6, "one step per command");
}

static void testFailedStart(void)
{
    Sup_Init(&s_sup, 3);
    testEvent(SUP_EVENT_START, 0);
    testEvent(SUP_EVENT_STARTED, 0);
    CHECK(testIs(testEvent(SUP_EVENT_FAILED, 1), SUP_ACTION_STOP, 0), "a failed component is not stopped, the one below is");
    CHECK(testEvent(SUP_EVENT_STOPPED, 0).kind == SUP_ACTION_DONE, "then it ends");
    CHECK(s_sup.hasFailed, "after a failure");

    Sup_Init(&s_sup, 2);
    testEvent(SUP_EVENT_START, 0);
    CHECK(testEvent(SUP_EVENT_FAILED, 0).kind == SUP_ACTION_DONE, "the first failing ends it at once");
}

static void testStartDeadline(void)
{
    SupAction action;

    Sup_Init(&s_sup, 3);
    testEvent(SUP_EVENT_START, 0);
    action = testEvent(SUP_EVENT_STARTED, 0);
    CHECK(testDeadline(action.step - 1).kind == SUP_ACTION_NONE, "an earlier step's deadline is stale");
    CHECK(testIs(testDeadline(action.step), SUP_ACTION_STOP, 1), "a component late to start is stopped itself");
    CHECK(s_sup.hasFailed, "and counts as failed");
    CHECK(testEvent(SUP_EVENT_STARTED, 1).kind == SUP_ACTION_NONE, "its late start no longer counts");
    CHECK(testIs(testEvent(SUP_EVENT_STOPPED, 1), SUP_ACTION_STOP, 0), "its stop leads on down");
}

static void testStopDeadline(void)
{
    SupAction action;

    Sup_Init(&s_sup, 2);
    testEvent(SUP_EVENT_START, 0);
    testEvent(SUP_EVENT_STARTED, 0);
    testEvent(SUP_EVENT_STARTED, 1);
    action = testEvent(SUP_EVENT_STOP, 0);
    CHECK(testIs(testDeadline(action.step), SUP_ACTION_STOP, 0), "a component late to stop is given up on");
    CHECK(s_sup.stopsGivenUp == 1, "and counted");
    CHECK(!s_sup.hasFailed, "which is no failure");
    CHECK(testEvent(SUP_EVENT_STOPPED, 1).kind == SUP_ACTION_NONE, "its late stop no longer counts");
    CHECK(testEvent(SUP_EVENT_STOPPED, 0).kind == SUP_ACTION_DONE, "the stop still ends");
}

static void testStopWhileStarting(void)
{
    Sup_Init(&s_sup, 3);
    testEvent(SUP_EVENT_START, 0);
    testEvent(SUP_EVENT_STARTED, 0);
    CHECK(testEvent(SUP_EVENT_STOP, 0).kind == SUP_ACTION_NONE, "a stop waits for the starting component");
    CHECK(testIs(testEvent(SUP_EVENT_STARTED, 1), SUP_ACTION_STOP, 1), "which is then stopped first");
    CHECK(testIs(testEvent(SUP_EVENT_STOPPED, 1), SUP_ACTION_STOP, 0), "component 2 never started");
    CHECK(testEvent(SUP_EVENT_STOPPED, 0).kind == SUP_ACTION_DONE, "the stop ends");
    CHECK(!s_sup.hasFailed, "without a failure");
}

static void testFailureWhileRunning(void)
{
    Sup_Init(&s_sup, 2);
    testEvent(SUP_EVENT_START, 0);
    testEvent(SUP_EVENT_STARTED, 0);
    testEvent(SUP_EVENT_STARTED, 1);
    CHECK(testEvent(SUP_EVENT_FAILED, 5).kind == SUP_ACTION_NONE, "a failure from no component is ignored");
    CHECK(testIs(testEvent(SUP_EVENT_FAILED, 0), SUP_ACTION_STOP, 1), "a failure while running stops everything");
    CHECK(s_sup.hasFailed, "as a failure");
}

static void testStaleTag(void)
{
    Sup_Init(&s_sup, 2);
    testEvent(SUP_EVENT_START, 0);
    testEvent(SUP_EVENT_STARTED, 0);
    CHECK(testReport(SUP_EVENT_STARTED, 1, s_sup.step - 1).kind == SUP_ACTION_NONE,
          "an answer to an earlier command, from the right component, is stale");
    CHECK(s_sup.state == SUP_STATE_STARTING, "and changes nothing");
    testReport(SUP_EVENT_STARTED, 1, s_sup.step + 0x10000);
    CHECK(s_sup.state == SUP_STATE_RUNNING, "a tag is the step's low 16 bits: one equal in them is current");
}

static void testIgnored(void)
{
    Sup_Init(&s_sup, 2);
    CHECK(testEvent(SUP_EVENT_STARTED, 0).kind == SUP_ACTION_NONE, "a report before the start is ignored");
    testEvent(SUP_EVENT_START, 0);
    CHECK(testEvent(SUP_EVENT_STARTED, 1).kind == SUP_ACTION_NONE, "a report from a component not asked is ignored");
    CHECK(testEvent(SUP_EVENT_START, 0).kind == SUP_ACTION_NONE, "a second start is ignored");
    CHECK(s_sup.eventsIgnored == 3, "and counted");
    testEvent(SUP_EVENT_STOP, 0);
    testEvent(SUP_EVENT_FAILED, 0);
    CHECK(s_sup.state == SUP_STATE_STOPPED, "stopped");
    CHECK(testEvent(SUP_EVENT_START, 0).kind == SUP_ACTION_NONE, "nothing restarts a stopped supervisor");
}

int main(void)
{
    testNoComponents();
    testOrder();
    testFailedStart();
    testStartDeadline();
    testStopDeadline();
    testStopWhileStarting();
    testFailureWhileRunning();
    testIgnored();
    testStaleTag();
    return Harness_Finish("sup");
}
