/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A state change (src/device/state_change.h), as deCONZ v2's StateChange sets and verifies
   items: its targets written in turn, the values waited for, one heard not at its value
   written again, one not heard read, the change's timeout, a write the device refuses, a
   target only its write's answer can verify, a change that verifies first, a move's long
   wait, targets given up, and one ended from outside. */

#include "dc_mem.h"
#include "harness.h"
#include "state_change.h"

static StateChange s_change;
static StateChangeAction s_action;
static uint32_t s_nowMs;

static void testEvent(StateChangeEventType type)
{
    StateChangeEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.nowMs = s_nowMs;
    StateChange_Handle(&s_change, &event, &s_action);
}

static void testHeard(uint32_t target, int isSynced)
{
    StateChangeEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = STATE_CHANGE_EV_HEARD;
    event.nowMs = s_nowMs;
    event.target = target;
    event.isSynced = isSynced;
    StateChange_Handle(&s_change, &event, &s_action);
}

static void testWritten(uint32_t target, uint8_t status)
{
    StateChangeEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = STATE_CHANGE_EV_WRITTEN;
    event.nowMs = s_nowMs;
    event.target = target;
    event.status = status;
    StateChange_Handle(&s_change, &event, &s_action);
}

static void testStartAs(uint32_t count, int isReadable, int isVerifyFirst, uint32_t stateTimeoutMs, uint32_t changeMs)
{
    StateChangeSpec spec;
    uint32_t i;

    Dc_memset(&spec, 0, sizeof(spec));
    spec.targetCount = count;
    spec.isVerifyFirst = isVerifyFirst;
    spec.stateTimeoutMs = stateTimeoutMs;
    spec.changeMs = changeMs;

    for (i = 0; i < STATE_CHANGE_TARGET_MAX; i++)
        spec.isReadable[i] = (uint8_t)isReadable;

    StateChange_Start(&s_change, &spec, s_nowMs);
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
    CHECK(StateChange_IsOpen(&s_change) && StateChange_WantsTurn(&s_change), "started to write: its turn wanted");
    CHECK(StateChange_Deadline(&s_change, &atMs) && atMs == 1000 + STATE_CHANGE_TIMEOUT_MS,
          "waiting for its turn, only the change's deadline");

    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_WRITE && s_action.target == 0, "the first target written");
    CHECK(StateChange_IsSending(&s_change) && !StateChange_WantsTurn(&s_change), "its confirm waited for");
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_NONE, "nothing more while it is out");

    testEvent(STATE_CHANGE_EV_CONFIRMED);
    CHECK(StateChange_WantsTurn(&s_change), "confirmed: the next wants a turn");
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_WRITE && s_action.target == 1, "the second written");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    CHECK(s_change.state == STATE_CHANGE_SYNC && StateChange_Deadline(&s_change, &atMs) &&
          atMs == s_nowMs + STATE_CHANGE_STATE_MS, "all written: the values waited for 5 s");

    testHeard(0, 1);
    CHECK(StateChange_IsOpen(&s_change) && !s_action.isDone, "one at its value: open still");
    testHeard(1, 1);
    CHECK(s_action.isDone && s_change.result == STATE_CHANGE_FINISHED && !StateChange_IsOpen(&s_change),
          "both: finished");
    CHECK(!StateChange_Deadline(&s_change, &atMs), "and no deadline");
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_NONE && !s_action.isDone, "an ended change does nothing");
}

static void testAgain(void)
{
    testStart(1, 0);
    testEvent(STATE_CHANGE_EV_TURN);
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    testHeard(0, 0);
    CHECK(StateChange_IsOpen(&s_change) && s_change.state == STATE_CHANGE_SYNC, "heard not at its value: waits");

    s_nowMs += STATE_CHANGE_STATE_MS;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    CHECK(StateChange_WantsTurn(&s_change) && s_change.state == STATE_CHANGE_CALL,
          "the wait over: written again, as deCONZ v2 calls its function again");
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_WRITE && s_change.writesSent == 2, "a second write");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    CHECK(s_change.targets[0].verified == STATE_CHANGE_UNKNOWN, "what was heard before it is no verdict");

    s_nowMs += STATE_CHANGE_STATE_MS;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    CHECK(s_change.state == STATE_CHANGE_READ, "not heard since: read");
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_READ && s_action.target == 0 && StateChange_IsSending(&s_change),
          "its read sent");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    CHECK(s_change.state == STATE_CHANGE_SYNC, "confirmed: its answer waited for as a value");
    testHeard(0, 1);
    CHECK(s_change.result == STATE_CHANGE_FINISHED, "the answer at its value: finished");
}

static void testNotSent(void)
{
    testStart(1, 0);
    testEvent(STATE_CHANGE_EV_TURN);
    testEvent(STATE_CHANGE_EV_NOT_CONFIRMED);
    CHECK(StateChange_WantsTurn(&s_change) && s_change.state == STATE_CHANGE_CALL, "not sent: written at the next turn");

    testEvent(STATE_CHANGE_EV_TURN);
    s_nowMs += STATE_CHANGE_CONFIRM_WITHIN_MS - 1;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    CHECK(StateChange_IsSending(&s_change), "its confirm waited for 20 s");
    s_nowMs += 1;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    CHECK(s_change.state == STATE_CHANGE_CALL, "no confirm by then: as one not sent");
}

static void testTimeout(void)
{
    uint32_t atMs;

    testStart(1, 0);
    s_nowMs += STATE_CHANGE_TIMEOUT_MS - 1;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    CHECK(StateChange_IsOpen(&s_change), "a device not sent to: open until the change's timeout");
    s_nowMs += 1;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    CHECK(s_action.isDone && s_change.result == STATE_CHANGE_FAILED, "then failed");

    s_nowMs = 0xfffff000u;
    testStartAs(1, 1, 1, 2000, 10000);
    CHECK(StateChange_Deadline(&s_change, &atMs) && atMs == 0xfffff000u + 2000u, "its own timeouts, across the wrap");
    s_nowMs += 2000;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    CHECK(s_change.state == STATE_CHANGE_READ, "verified first, nothing heard: read");
    s_nowMs += 8000;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    CHECK(s_change.result == STATE_CHANGE_FAILED, "failed after its 10 s");
}

static void testVerifyFirst(void)
{
    testStart(1, 1);
    CHECK(s_change.state == STATE_CHANGE_SYNC && !StateChange_WantsTurn(&s_change), "verify first: nothing sent");
    testHeard(0, 1);
    CHECK(s_change.result == STATE_CHANGE_FINISHED && s_change.writesSent == 0, "at its value already: never written");

    testStart(1, 1);
    testHeard(0, 0);
    s_nowMs += STATE_CHANGE_STATE_MS;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_WRITE, "another value: written");
}

static void testRefused(void)
{
    testStart(2, 0);
    testEvent(STATE_CHANGE_EV_TURN);
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    testWritten(0, 0);
    CHECK(StateChange_IsOpen(&s_change) && s_change.targets[0].verified == STATE_CHANGE_UNKNOWN,
          "SUCCESS for a readable target: still to be heard");
    testWritten(1, 0x87);
    CHECK(s_action.isDone && s_change.result == STATE_CHANGE_REFUSED && s_change.targets[1].status == 0x87,
          "INVALID_VALUE: refused, its status kept");

    testStartAs(1, 0, 0, 0, 0);
    testEvent(STATE_CHANGE_EV_TURN);
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    s_nowMs += STATE_CHANGE_STATE_MS;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    CHECK(s_change.state == STATE_CHANGE_CALL, "no read function and no answer: written again, never read");
    testEvent(STATE_CHANGE_EV_TURN);
    testWritten(0, 0);
    CHECK(s_change.result == STATE_CHANGE_FINISHED, "its SUCCESS verifies it");
}

/* A command's: its sends in order, its target only verified; heard not at its value, read
   back, and only when the read disagrees too the sends again; not heard, read and never
   sent for; a send the device refuses. */
static void testSends(void)
{
    StateChangeSpec spec;
    StateChangeEvent event;

    Dc_memset(&spec, 0, sizeof(spec));
    spec.targetCount = 1;
    spec.isReadable[0] = 1;
    spec.isBySend[0] = 1;
    spec.sendCount = 2;
    s_nowMs = 1000;
    StateChange_Start(&s_change, &spec, s_nowMs);
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_SEND && s_action.target == 0 && StateChange_IsSending(&s_change),
          "the first send sent");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_SEND && s_action.target == 1, "then the second");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    CHECK(s_change.state == STATE_CHANGE_SYNC && s_change.writesSent == 0 && s_change.sendsSent == 2,
          "both sent, its target never written: the value waited for");

    testHeard(0, 0);
    s_nowMs += STATE_CHANGE_STATE_MS;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_READ && s_change.sendsSent == 2,
          "heard not at its value, a report that may be stale: read back, not sent again");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    testHeard(0, 0);
    s_nowMs += STATE_CHANGE_STATE_MS;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_SEND && s_action.target == 0,
          "its read's answer not at its value either: the sends again");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    testEvent(STATE_CHANGE_EV_TURN);
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    s_nowMs += STATE_CHANGE_STATE_MS;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    CHECK(s_change.state == STATE_CHANGE_READ && s_change.sendsSent == 4, "not heard since: read, not sent again");
    testEvent(STATE_CHANGE_EV_TURN);
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    testHeard(0, 1);
    CHECK(s_change.result == STATE_CHANGE_FINISHED, "its answer at the value: finished");

    StateChange_Start(&s_change, &spec, s_nowMs);
    testEvent(STATE_CHANGE_EV_TURN);
    Dc_memset(&event, 0, sizeof(event));
    event.type = STATE_CHANGE_EV_SEND_STATUS;
    event.target = 0;
    event.status = 0x81;
    StateChange_Handle(&s_change, &event, &s_action);
    CHECK(s_action.isDone && s_change.result == STATE_CHANGE_REFUSED && s_change.sends[0].status == 0x81,
          "UNSUP_CLUSTER_COMMAND in a Default Response: refused");
}

/* A move of 5 min: its value waited for that long after its send, a read back the state's time,
   and the send again before the change's timeout, which allows two moves. */
static void testMove(void)
{
    StateChangeSpec spec;

    Dc_memset(&spec, 0, sizeof(spec));
    spec.targetCount = 1;
    spec.isReadable[0] = 1;
    spec.isBySend[0] = 1;
    spec.sendCount = 1;
    spec.moveMs = 301000;
    spec.changeMs = 2 * 301000 + STATE_CHANGE_TIMEOUT_MS;
    s_nowMs = 1000;
    StateChange_Start(&s_change, &spec, s_nowMs);
    testEvent(STATE_CHANGE_EV_TURN);
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    CHECK(s_change.state == STATE_CHANGE_SYNC && s_change.deadlineMs == s_nowMs + 301000,
          "sent: the value waited for as long as the move");
    testHeard(0, 0);
    s_nowMs = s_change.deadlineMs;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_READ, "heard not at it: read back");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    CHECK(s_change.state == STATE_CHANGE_SYNC && s_change.deadlineMs == s_nowMs + STATE_CHANGE_STATE_MS,
          "the read's answer waited for the state's time, not the move's again");
    testHeard(0, 0);
    s_nowMs = s_change.deadlineMs;
    testEvent(STATE_CHANGE_EV_DEADLINE);
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_SEND && StateChange_IsOpen(&s_change),
          "not at it either: the move sent again, well before the change's timeout");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    CHECK(s_change.deadlineMs == s_nowMs + 301000 && (int32_t)(s_change.endMs - s_change.deadlineMs) > 0,
          "and waited for as long again, judged before the change ends");
}

/* Its targets given up, as a later change undoes them: the sends still go, done once confirmed. */
static void testDropTargets(void)
{
    StateChangeSpec spec;

    Dc_memset(&spec, 0, sizeof(spec));
    spec.targetCount = 2;
    spec.isBySend[0] = 1;
    spec.isBySend[1] = 1;
    spec.sendCount = 2;
    s_nowMs = 1000;
    StateChange_Start(&s_change, &spec, s_nowMs);
    testEvent(STATE_CHANGE_EV_TURN);
    StateChange_DropTargets(&s_change);
    CHECK(s_change.targetCount == 0 && StateChange_IsSending(&s_change) && !StateChange_IsSentOnce(&s_change),
          "given up while its first send is out: that send still waited for");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    testEvent(STATE_CHANGE_EV_TURN);
    CHECK(s_action.type == STATE_CHANGE_ACT_SEND && s_action.target == 1, "then its second");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    CHECK(s_change.result == STATE_CHANGE_FINISHED && StateChange_IsSentOnce(&s_change),
          "both out: finished, nothing to verify");

    Dc_memset(&spec, 0, sizeof(spec));
    spec.targetCount = 1;
    StateChange_Start(&s_change, &spec, s_nowMs);
    StateChange_DropTargets(&s_change);
    CHECK(s_change.targetCount == 1, "a change without sends keeps its targets");
}

static void testEnd(void)
{
    StateChangeEvent event;

    testStart(1, 0);
    testEvent(STATE_CHANGE_EV_TURN);
    Dc_memset(&event, 0, sizeof(event));
    event.type = STATE_CHANGE_EV_END;
    event.result = STATE_CHANGE_CANCELLED;
    StateChange_Handle(&s_change, &event, &s_action);
    CHECK(s_action.isDone && s_change.result == STATE_CHANGE_CANCELLED && !StateChange_IsSending(&s_change),
          "cancelled while its write was out");
    testEvent(STATE_CHANGE_EV_CONFIRMED);
    CHECK(s_change.result == STATE_CHANGE_CANCELLED && !s_action.isDone, "its confirm changes nothing");

    testStart(STATE_CHANGE_TARGET_MAX + 3, 0);
    CHECK(s_change.targetCount == STATE_CHANGE_TARGET_MAX, "at most STATE_CHANGE_TARGET_MAX targets");
    testHeard(STATE_CHANGE_TARGET_MAX, 1);
    CHECK(StateChange_IsOpen(&s_change), "a target beyond them is none");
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
    testMove();
    testDropTargets();
    testEnd();
    return Harness_Finish("state_change");
}
