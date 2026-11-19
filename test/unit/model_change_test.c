/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A state change (src/model/model_change.h), as legacy's StateChange sets and verifies
   items (docs/internals/state-change-parity.md): its targets written in turn, the values
   waited for, one heard not at its value written again, one not heard read, the
   change's timeout, a write the device refuses, a target only its write's answer can
   verify, a change that verifies first, and one ended from outside. */

#include <string.h>
#include "harness.h"
#include "model_change.h"

static ModelChange s_change;
static ModelChangeAction s_action;
static uint32_t s_nowMs;

static void testEvent(ModelChangeEventType type)
{
    ModelChangeEvent event;

    memset(&event, 0, sizeof(event));
    event.type = type;
    event.nowMs = s_nowMs;
    ModelChange_Handle(&s_change, &event, &s_action);
}

static void testHeard(uint32_t target, int isSynced)
{
    ModelChangeEvent event;

    memset(&event, 0, sizeof(event));
    event.type = MODEL_CHANGE_EV_HEARD;
    event.nowMs = s_nowMs;
    event.target = target;
    event.isSynced = isSynced;
    ModelChange_Handle(&s_change, &event, &s_action);
}

static void testWritten(uint32_t target, uint8_t status)
{
    ModelChangeEvent event;

    memset(&event, 0, sizeof(event));
    event.type = MODEL_CHANGE_EV_WRITTEN;
    event.nowMs = s_nowMs;
    event.target = target;
    event.status = status;
    ModelChange_Handle(&s_change, &event, &s_action);
}

static void testStartAs(uint32_t count, int isReadable, int isVerifyFirst, uint32_t stateMs, uint32_t changeMs)
{
    ModelChangeSpec spec;
    uint32_t i;

    memset(&spec, 0, sizeof(spec));
    spec.targetCount = count;
    spec.isVerifyFirst = isVerifyFirst;
    spec.stateMs = stateMs;
    spec.changeMs = changeMs;

    for (i = 0; i < MODEL_CHANGE_TARGET_MAX; i++)
        spec.isReadable[i] = (uint8_t)isReadable;

    ModelChange_Start(&s_change, &spec, s_nowMs);
}

static void testStart(uint32_t count, int isVerifyFirst)
{
    s_nowMs = 1000;
    testStartAs(count, 1, isVerifyFirst, 0, 0);
}

static void testWrites(void)
{
    uint32_t atMs;

    testStart(2, 0);
    CHECK(ModelChange_IsOpen(&s_change) && ModelChange_WantsTurn(&s_change), "started to write: its turn wanted");
    CHECK(ModelChange_Deadline(&s_change, &atMs) && atMs == 1000 + MODEL_CHANGE_TIMEOUT_MS,
          "waiting for its turn, only the change's deadline");

    testEvent(MODEL_CHANGE_EV_TURN);
    CHECK(s_action.type == MODEL_CHANGE_ACT_WRITE && s_action.target == 0, "the first target written");
    CHECK(ModelChange_IsSending(&s_change) && !ModelChange_WantsTurn(&s_change), "its confirm waited for");
    testEvent(MODEL_CHANGE_EV_TURN);
    CHECK(s_action.type == MODEL_CHANGE_ACT_NONE, "nothing more while it is out");

    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    CHECK(ModelChange_WantsTurn(&s_change), "confirmed: the next wants a turn");
    testEvent(MODEL_CHANGE_EV_TURN);
    CHECK(s_action.type == MODEL_CHANGE_ACT_WRITE && s_action.target == 1, "the second written");
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    CHECK(s_change.state == MODEL_CHANGE_SYNC && ModelChange_Deadline(&s_change, &atMs) &&
          atMs == s_nowMs + MODEL_CHANGE_STATE_MS, "all written: the values waited for 5 s");

    testHeard(0, 1);
    CHECK(ModelChange_IsOpen(&s_change) && !s_action.isDone, "one at its value: open still");
    testHeard(1, 1);
    CHECK(s_action.isDone && s_change.result == MODEL_CHANGE_FINISHED && !ModelChange_IsOpen(&s_change),
          "both: finished");
    CHECK(!ModelChange_Deadline(&s_change, &atMs), "and no deadline");
    testEvent(MODEL_CHANGE_EV_TURN);
    CHECK(s_action.type == MODEL_CHANGE_ACT_NONE && !s_action.isDone, "an ended change does nothing");
}

static void testAgain(void)
{
    testStart(1, 0);
    testEvent(MODEL_CHANGE_EV_TURN);
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    testHeard(0, 0);
    CHECK(ModelChange_IsOpen(&s_change) && s_change.state == MODEL_CHANGE_SYNC, "heard not at its value: waits");

    s_nowMs += MODEL_CHANGE_STATE_MS;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    CHECK(ModelChange_WantsTurn(&s_change) && s_change.state == MODEL_CHANGE_CALL,
          "the wait over: written again, as legacy calls its function again");
    testEvent(MODEL_CHANGE_EV_TURN);
    CHECK(s_action.type == MODEL_CHANGE_ACT_WRITE && s_change.writes == 2, "a second write");
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    CHECK(s_change.targets[0].verified == MODEL_CHANGE_UNKNOWN, "what was heard before it is no verdict");

    s_nowMs += MODEL_CHANGE_STATE_MS;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    CHECK(s_change.state == MODEL_CHANGE_READ, "not heard since: read");
    testEvent(MODEL_CHANGE_EV_TURN);
    CHECK(s_action.type == MODEL_CHANGE_ACT_READ && s_action.target == 0 && ModelChange_IsSending(&s_change),
          "its read sent");
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    CHECK(s_change.state == MODEL_CHANGE_SYNC, "confirmed: its answer waited for as a value");
    testHeard(0, 1);
    CHECK(s_change.result == MODEL_CHANGE_FINISHED, "the answer at its value: finished");
}

static void testNotSent(void)
{
    testStart(1, 0);
    testEvent(MODEL_CHANGE_EV_TURN);
    testEvent(MODEL_CHANGE_EV_NOT_SENT);
    CHECK(ModelChange_WantsTurn(&s_change) && s_change.state == MODEL_CHANGE_CALL, "not sent: written at the next turn");

    testEvent(MODEL_CHANGE_EV_TURN);
    s_nowMs += MODEL_CHANGE_CONFIRM_WITHIN_MS - 1;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    CHECK(ModelChange_IsSending(&s_change), "its confirm waited for 20 s");
    s_nowMs += 1;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    CHECK(s_change.state == MODEL_CHANGE_CALL, "no confirm by then: as one not sent");
}

static void testTimeout(void)
{
    uint32_t atMs;

    testStart(1, 0);
    s_nowMs += MODEL_CHANGE_TIMEOUT_MS - 1;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    CHECK(ModelChange_IsOpen(&s_change), "a device not sent to: open until the change's timeout");
    s_nowMs += 1;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    CHECK(s_action.isDone && s_change.result == MODEL_CHANGE_FAILED, "then failed");

    s_nowMs = 0xfffff000u;
    testStartAs(1, 1, 1, 2000, 10000);
    CHECK(ModelChange_Deadline(&s_change, &atMs) && atMs == 0xfffff000u + 2000u, "its own timeouts, across the wrap");
    s_nowMs += 2000;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    CHECK(s_change.state == MODEL_CHANGE_READ, "verified first, nothing heard: read");
    s_nowMs += 8000;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    CHECK(s_change.result == MODEL_CHANGE_FAILED, "failed after its 10 s");
}

static void testVerifyFirst(void)
{
    testStart(1, 1);
    CHECK(s_change.state == MODEL_CHANGE_SYNC && !ModelChange_WantsTurn(&s_change), "verify first: nothing sent");
    testHeard(0, 1);
    CHECK(s_change.result == MODEL_CHANGE_FINISHED && s_change.writes == 0, "at its value already: never written");

    testStart(1, 1);
    testHeard(0, 0);
    s_nowMs += MODEL_CHANGE_STATE_MS;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    testEvent(MODEL_CHANGE_EV_TURN);
    CHECK(s_action.type == MODEL_CHANGE_ACT_WRITE, "another value: written");
}

static void testRefused(void)
{
    testStart(2, 0);
    testEvent(MODEL_CHANGE_EV_TURN);
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    testWritten(0, 0);
    CHECK(ModelChange_IsOpen(&s_change) && s_change.targets[0].verified == MODEL_CHANGE_UNKNOWN,
          "SUCCESS for a readable target: still to be heard");
    testWritten(1, 0x87);
    CHECK(s_action.isDone && s_change.result == MODEL_CHANGE_REFUSED && s_change.targets[1].status == 0x87,
          "INVALID_VALUE: refused, its status kept");

    testStartAs(1, 0, 0, 0, 0);
    testEvent(MODEL_CHANGE_EV_TURN);
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    s_nowMs += MODEL_CHANGE_STATE_MS;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    CHECK(s_change.state == MODEL_CHANGE_CALL, "no read function and no answer: written again, never read");
    testEvent(MODEL_CHANGE_EV_TURN);
    testWritten(0, 0);
    CHECK(s_change.result == MODEL_CHANGE_FINISHED, "its SUCCESS verifies it");
}

/* A command's: its sends in order, its target only verified; heard not at its value, read
   back, and only when the read disagrees too the sends again; not heard, read and never
   sent for; a send the device refuses. */
static void testSends(void)
{
    ModelChangeSpec spec;
    ModelChangeEvent event;

    memset(&spec, 0, sizeof(spec));
    spec.targetCount = 1;
    spec.isReadable[0] = 1;
    spec.isBySend[0] = 1;
    spec.sendCount = 2;
    s_nowMs = 1000;
    ModelChange_Start(&s_change, &spec, s_nowMs);
    testEvent(MODEL_CHANGE_EV_TURN);
    CHECK(s_action.type == MODEL_CHANGE_ACT_SEND && s_action.target == 0 && ModelChange_IsSending(&s_change),
          "the first send sent");
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    testEvent(MODEL_CHANGE_EV_TURN);
    CHECK(s_action.type == MODEL_CHANGE_ACT_SEND && s_action.target == 1, "then the second");
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    CHECK(s_change.state == MODEL_CHANGE_SYNC && s_change.writes == 0 && s_change.sent == 2,
          "both sent, its target never written: the value waited for");

    testHeard(0, 0);
    s_nowMs += MODEL_CHANGE_STATE_MS;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    testEvent(MODEL_CHANGE_EV_TURN);
    CHECK(s_action.type == MODEL_CHANGE_ACT_READ && s_change.sent == 2,
          "heard not at its value, a report that may be stale: read back, not sent again");
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    testHeard(0, 0);
    s_nowMs += MODEL_CHANGE_STATE_MS;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    testEvent(MODEL_CHANGE_EV_TURN);
    CHECK(s_action.type == MODEL_CHANGE_ACT_SEND && s_action.target == 0,
          "its read's answer not at its value either: the sends again");
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    testEvent(MODEL_CHANGE_EV_TURN);
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    s_nowMs += MODEL_CHANGE_STATE_MS;
    testEvent(MODEL_CHANGE_EV_DEADLINE);
    CHECK(s_change.state == MODEL_CHANGE_READ && s_change.sent == 4, "not heard since: read, not sent again");
    testEvent(MODEL_CHANGE_EV_TURN);
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    testHeard(0, 1);
    CHECK(s_change.result == MODEL_CHANGE_FINISHED, "its answer at the value: finished");

    ModelChange_Start(&s_change, &spec, s_nowMs);
    testEvent(MODEL_CHANGE_EV_TURN);
    memset(&event, 0, sizeof(event));
    event.type = MODEL_CHANGE_EV_SEND_STATUS;
    event.target = 0;
    event.status = 0x81;
    ModelChange_Handle(&s_change, &event, &s_action);
    CHECK(s_action.isDone && s_change.result == MODEL_CHANGE_REFUSED && s_change.sends[0].status == 0x81,
          "UNSUP_CLUSTER_COMMAND in a Default Response: refused");
}

static void testEnd(void)
{
    ModelChangeEvent event;

    testStart(1, 0);
    testEvent(MODEL_CHANGE_EV_TURN);
    memset(&event, 0, sizeof(event));
    event.type = MODEL_CHANGE_EV_END;
    event.result = MODEL_CHANGE_CANCELLED;
    ModelChange_Handle(&s_change, &event, &s_action);
    CHECK(s_action.isDone && s_change.result == MODEL_CHANGE_CANCELLED && !ModelChange_IsSending(&s_change),
          "cancelled while its write was out");
    testEvent(MODEL_CHANGE_EV_CONFIRMED);
    CHECK(s_change.result == MODEL_CHANGE_CANCELLED && !s_action.isDone, "its confirm changes nothing");

    testStart(MODEL_CHANGE_TARGET_MAX + 3, 0);
    CHECK(s_change.targetCount == MODEL_CHANGE_TARGET_MAX, "at most MODEL_CHANGE_TARGET_MAX targets");
    testHeard(MODEL_CHANGE_TARGET_MAX, 1);
    CHECK(ModelChange_IsOpen(&s_change), "a target beyond them is none");
}

int main(void)
{
    testWrites();
    testAgain();
    testNotSent();
    testTimeout();
    testVerifyFirst();
    testRefused();
    testSends();
    testEnd();
    return Harness_Finish("model_change");
}
