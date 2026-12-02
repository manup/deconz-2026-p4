/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A device's items read (src/device/item_read.h), as legacy's poll states read them:
   which items are due, one read at a time, the
   confirm and the answer waited for, three attempts, a request the network did not
   take, an answer ahead of its confirm, and an attribute the device has not. */

#include <string.h>
#include "harness.h"
#include "item_read.h"

static ItemRead s_read;
static ItemReadAction s_action;
static uint32_t s_nowMs;

static void testEvent(ItemReadEventType type, uint32_t step)
{
    ItemReadEvent event;

    memset(&event, 0, sizeof(event));
    event.type = type;
    event.nowMs = s_nowMs;
    event.step = step;
    ItemRead_Handle(&s_read, &event, &s_action);
}

static void testAnswer(int isUnsupported)
{
    ItemReadEvent event;

    memset(&event, 0, sizeof(event));
    event.type = ITEM_READ_EV_ANSWERED;
    event.nowMs = s_nowMs;
    event.step = s_read.step;
    event.isUnsupported = isUnsupported;
    ItemRead_Handle(&s_read, &event, &s_action);
}

static void testDue(void)
{
    DdfItem ddf;
    DeviceItem beside;
    ModelItem item;

    memset(&ddf, 0, sizeof(ddf));
    memset(&item, 0, sizeof(item));
    memset(&beside, 0, sizeof(beside));
    beside.ddf = &ddf;
    ddf.refreshInterval = -1;
    CHECK(!ItemRead_IsDue(&item, &beside, 1000), "no read function: never");

    ddf.read.fn = DDF_FN_ZCL_ATTR;
    ddf.read.hasCluster = 1;
    ddf.read.cluster = 0x0006;
    CHECK(!ItemRead_IsDue(&item, &beside, 1000), "no attribute: never");
    ddf.read.atCount = 1;
    CHECK(ItemRead_IsDue(&item, &beside, 1000), "nothing heard of it: due");

    item.isHeard = 1;
    item.heardAtMs = 1000;
    CHECK(!ItemRead_IsDue(&item, &beside, 1000 + 29999) && ItemRead_IsDue(&item, &beside, 1000 + 30000),
          "no refresh.interval: 30 s after it was last heard");
    ddf.refreshInterval = 0;
    CHECK(!ItemRead_IsDue(&item, &beside, 1000 + 29999) && ItemRead_IsDue(&item, &beside, 1000 + 30000), "and 0 is 30 s too");
    ddf.refreshInterval = 360;
    CHECK(!ItemRead_IsDue(&item, &beside, 1000 + 359999) && ItemRead_IsDue(&item, &beside, 1000 + 360000), "else its own");
    CHECK(!ItemRead_IsDue(&item, &beside, 1000 + 1000), "a report just now: not due");
    item.heardAtMs = 0xfffff000u;
    CHECK(!ItemRead_IsDue(&item, &beside, 0x1000) && ItemRead_IsDue(&item, &beside, 0xfffff000u + 360000u), "across the clock's wrap");

    item.isHeard = 0;
    beside.isAnswered = 1;
    beside.answeredAtMs = 5000;
    CHECK(!ItemRead_IsDue(&item, &beside, 5000 + 359999) && ItemRead_IsDue(&item, &beside, 5000 + 360000),
          "answered, its value not set: due again only after its interval");
    item.isHeard = 1;
    beside.isAnswered = 0;

    beside.isUnsupported = 1;
    CHECK(!ItemRead_IsDue(&item, &beside, 0xfffff000u + 360000u), "unsupported: never again");
    beside.isUnsupported = 0;
    ddf.read.fn = DDF_FN_NONE;
    CHECK(!ItemRead_IsDue(&item, &beside, 0xfffff000u + 360000u), "\"none\": never");
    ddf.read.fn = DDF_FN_SCRIPTED;
    CHECK(ItemRead_IsDue(&item, &beside, 0xfffff000u + 360000u),
          "a scripted function's: due as any, the device layer asking its file for a frame");
}

static void testVisit(void)
{
    static const uint32_t items[] = { 7, 8, 9 };
    uint32_t atMs = 0;

    s_nowMs = 1000;
    ItemRead_Init(&s_read, 1);
    ItemRead_Visit(&s_read, items, 0, s_nowMs, &s_action);
    CHECK(s_action.type == ITEM_READ_ACT_NONE && !ItemRead_IsRunning(&s_read), "nothing due: no visit");

    ItemRead_Visit(&s_read, items, 3, s_nowMs, &s_action);
    CHECK(s_action.type == ITEM_READ_ACT_SEND && s_action.item == 7 && s_action.step == 1 &&
          s_action.deadlineMs == s_nowMs + ITEM_READ_CONFIRM_WITHIN_MS, "the first sent at once, its confirm waited 20 s");
    ItemRead_Visit(&s_read, items, 3, s_nowMs, &s_action);
    CHECK(s_action.type == ITEM_READ_ACT_NONE && s_read.head == 0, "a visit while one runs: nothing");

    testEvent(ITEM_READ_EV_CONFIRMED, 1);
    CHECK(s_action.type == ITEM_READ_ACT_WAIT && s_action.deadlineMs == s_nowMs + ITEM_READ_ANSWER_RX_ON_MS,
          "confirmed: its answer waited 2 s");
    testAnswer(0);
    CHECK(s_action.notes.isAnswered && s_action.notes.item == 7 && s_action.type == ITEM_READ_ACT_SEND &&
          s_action.item == 8 && s_action.step == 2, "answered: the next");

    /* no answer, three times */
    testEvent(ITEM_READ_EV_CONFIRMED, 2);
    s_nowMs += ITEM_READ_ANSWER_RX_ON_MS - 1;
    testEvent(ITEM_READ_EV_DEADLINE, 2);
    CHECK(s_action.type == ITEM_READ_ACT_NONE, "not before its time");
    s_nowMs++;
    testEvent(ITEM_READ_EV_DEADLINE, 2);
    CHECK(s_action.type == ITEM_READ_ACT_SEND && s_action.item == 8 && s_action.step == 3, "no answer: again");
    testEvent(ITEM_READ_EV_NOT_SENT, 3);
    CHECK(s_action.type == ITEM_READ_ACT_SEND && s_action.item == 8 && !s_action.notes.isGivenUp,
          "a confirm failed: again, the third");
    testEvent(ITEM_READ_EV_CONFIRMED, 2);
    CHECK(s_action.type == ITEM_READ_ACT_NONE && s_read.stale == 1, "a confirm of an older step is stale");
    s_nowMs += ITEM_READ_CONFIRM_WITHIN_MS;
    testEvent(ITEM_READ_EV_DEADLINE, s_read.step);
    CHECK(s_action.notes.isGivenUp && s_action.notes.item == 8 && s_action.item == 9,
          "no confirm: the third attempt failed, given up, the next");

    /* its answer ahead of its confirm, and the attribute the device has not */
    testAnswer(1);
    CHECK(s_action.notes.isAnswered && s_action.notes.isUnsupported && s_action.notes.item == 9 &&
          s_action.notes.isVisitDone && !ItemRead_IsRunning(&s_read) && !ItemRead_Deadline(&s_read, &atMs),
          "answered before its confirm, unsupported: the visit done");
    testEvent(ITEM_READ_EV_CONFIRMED, s_read.step);
    CHECK(s_action.type == ITEM_READ_ACT_NONE && s_read.stale == 2, "its late confirm is stale");
}

static void testBusy(void)
{
    static const uint32_t items[] = { 3 };

    s_nowMs = 5000;
    ItemRead_Init(&s_read, 0);
    ItemRead_Visit(&s_read, items, 1, s_nowMs, &s_action);
    testEvent(ITEM_READ_EV_BUSY, 1);
    CHECK(s_action.type == ITEM_READ_ACT_WAIT && s_action.deadlineMs == s_nowMs + ITEM_READ_ANSWER_RX_OFF_MS &&
          s_read.state == ITEM_READ_WAIT, "the network did not take it: a sleeper's answer time, 8 s, then again");
    s_nowMs += ITEM_READ_ANSWER_RX_OFF_MS;
    testEvent(ITEM_READ_EV_DEADLINE, 0);
    CHECK(s_action.type == ITEM_READ_ACT_SEND && s_action.item == 3 && s_action.step == 2, "sent again");
    testEvent(ITEM_READ_EV_BUSY, 2);
    s_nowMs += ITEM_READ_ANSWER_RX_OFF_MS;
    testEvent(ITEM_READ_EV_DEADLINE, 0);
    testEvent(ITEM_READ_EV_BUSY, 3);
    CHECK(s_action.notes.isGivenUp && s_action.notes.item == 3, "three times not taken: given up");
    s_nowMs += ITEM_READ_ANSWER_RX_OFF_MS;
    testEvent(ITEM_READ_EV_DEADLINE, 0);
    CHECK(s_action.notes.isVisitDone && !ItemRead_IsRunning(&s_read), "and the visit done");
}

/* A read the network held for a save of its state: never sent, so tried again after the
   answer's wait however often, no attempt counted, the device not taken for quiet and
   its reads not resting. */
static void testHeld(void)
{
    static const uint32_t items[] = { 3 };
    uint32_t i;

    s_nowMs = 5000;
    ItemRead_Init(&s_read, 1);
    ItemRead_Visit(&s_read, items, 1, s_nowMs, &s_action);

    for (i = 0; i < 2 * ITEM_READ_ATTEMPTS; i++)
    {
        testEvent(ITEM_READ_EV_HELD, s_read.step);
        s_nowMs += ITEM_READ_ANSWER_RX_ON_MS;
        testEvent(ITEM_READ_EV_DEADLINE, 0);
    }

    CHECK(s_action.type == ITEM_READ_ACT_SEND && s_action.item == 3 && s_read.queue[0].attempts == 0 &&
          !s_action.notes.isGivenUp, "held six times: sent again each time, no attempt counted");
    testAnswer(0);
    CHECK(s_action.notes.isVisitDone && !s_action.notes.isQuiet && s_read.quiet == 0, "answered then: no rest");
    testEvent(ITEM_READ_EV_HELD, s_read.step);
    CHECK(s_read.stale == 1, "a held confirm of no read waited for is stale");
}

/* A device that answers nothing: the visit ends with its first item given up, and the
   reads rest, 5 s, then 10 s, an hour at most; a frame from it ends the rest. */
static void testQuiet(void)
{
    static const uint32_t items[] = { 1, 2, 3 };
    uint32_t i;

    CHECK(ItemRead_RestMs(1) == 5000 && ItemRead_RestMs(2) == 10000 && ItemRead_RestMs(11) == 3600000u &&
          ItemRead_RestMs(0xffffffffu) == 3600000u, "5 s, 10 s, and an hour at most");

    s_nowMs = 100000;
    ItemRead_Init(&s_read, 1);
    ItemRead_Visit(&s_read, items, 3, s_nowMs, &s_action);

    for (i = 0; i < ITEM_READ_ATTEMPTS; i++)
    {
        testEvent(ITEM_READ_EV_CONFIRMED, s_read.step);
        s_nowMs += ITEM_READ_ANSWER_RX_ON_MS;
        testEvent(ITEM_READ_EV_DEADLINE, s_read.step);
    }

    CHECK(s_action.notes.isGivenUp && s_action.notes.isVisitDone && s_action.notes.isQuiet &&
          s_action.type == ITEM_READ_ACT_NONE && s_read.quiet == 1, "nothing answered: the visit ends with its first item");

    ItemRead_Visit(&s_read, items, 3, s_nowMs + 4999, &s_action);
    CHECK(s_action.type == ITEM_READ_ACT_NONE, "and the reads rest 5 s");
    s_nowMs += 5000;
    ItemRead_Visit(&s_read, items, 3, s_nowMs, &s_action);
    CHECK(s_action.type == ITEM_READ_ACT_SEND && s_action.item == 1, "then a visit");

    testEvent(ITEM_READ_EV_NOT_SENT, s_read.step);
    testEvent(ITEM_READ_EV_NOT_SENT, s_read.step);
    testEvent(ITEM_READ_EV_NOT_SENT, s_read.step);
    CHECK(s_read.quiet == 2 && s_read.restUntilMs == s_nowMs + 10000, "quiet again: 10 s");

    ItemRead_Heard(&s_read);
    ItemRead_Visit(&s_read, items, 3, s_nowMs, &s_action);
    CHECK(s_action.type == ITEM_READ_ACT_SEND && s_read.quiet == 0, "a frame from it: no rest");
    testAnswer(0);
    testEvent(ITEM_READ_EV_NOT_SENT, s_read.step);
    testEvent(ITEM_READ_EV_NOT_SENT, s_read.step);
    testEvent(ITEM_READ_EV_NOT_SENT, s_read.step);
    CHECK(s_action.notes.isGivenUp && s_action.type == ITEM_READ_ACT_SEND && s_action.item == 3,
          "one answered in the visit: a given-up item does not end it");
}

static void testQueueFull(void)
{
    uint32_t items[ITEM_READ_QUEUE_MAX + 3];
    uint32_t i;

    for (i = 0; i < ITEM_READ_QUEUE_MAX + 3; i++)
        items[i] = i;

    ItemRead_Init(&s_read, 1);
    ItemRead_Visit(&s_read, items, ITEM_READ_QUEUE_MAX + 3, s_nowMs, &s_action);
    CHECK(s_read.count == ITEM_READ_QUEUE_MAX && s_read.dropped == 3, "beyond the queue: left for a later visit");
}

int main(void)
{
    testDue();
    testVisit();
    testBusy();
    testHeld();
    testQuiet();
    testQueueFull();
    return Harness_Finish("item_read");
}
