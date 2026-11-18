/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Which client holds which event slot (src/http/http_events.h): a slow client skips to
   the newest and holds the others back no more; a slot free exactly when no one holds
   it and it is not lent; the cap on the slots the events take. */

#include "harness.h"
#include "http_events.h"

static HttpEvents s_events;

static void testOne(void)
{
    HttpEventsFreed freed;

    HttpEvents_Init(&s_events, 3);
    CHECK(HttpEvents_CanLend(&s_events), "nothing lent: one may be");
    HttpEvents_Lend(&s_events, 5);
    CHECK(!HttpEvents_CanLend(&s_events) && s_events.inUse == 1, "one lent at a time");
    CHECK(!HttpEvents_Publish(&s_events, 4, 1, &freed), "a slot not the one lent is no event");
    CHECK(HttpEvents_Publish(&s_events, 5, 0x3, &freed) && freed.count == 0, "published to two clients");
    CHECK(s_events.refs[5] == 2 && HttpEvents_CanLend(&s_events), "held by both, and the next may be lent");

    CHECK(HttpEvents_Start(&s_events, 0) == 5 && HttpEvents_Start(&s_events, 0) == HTTP_EVENTS_NONE,
          "the first sends it, then has nothing more");
    CHECK(HttpEvents_Sent(&s_events, 0) == HTTP_EVENTS_NONE, "sent, the other still holds it");
    CHECK(HttpEvents_Start(&s_events, 1) == 5 && HttpEvents_Sent(&s_events, 1) == 5 && s_events.inUse == 0,
          "the second sent it too: free");

    HttpEvents_Lend(&s_events, 2);
    CHECK(HttpEvents_Publish(&s_events, 2, 0, &freed) && freed.count == 1 && freed.slots[0] == 2 &&
          s_events.inUse == 0, "an event no client takes is free at once");

    HttpEvents_Lend(&s_events, 2);
    CHECK(HttpEvents_Return(&s_events, 2) && s_events.inUse == 0 && HttpEvents_CanLend(&s_events),
          "a slot given back unused is free");
    CHECK(!HttpEvents_Return(&s_events, 2), "and only once");
}

static void testSlowClient(void)
{
    HttpEventsFreed freed;

    /* client 0 reads, client 1 sends its first and takes no more */
    HttpEvents_Init(&s_events, 3);
    HttpEvents_Lend(&s_events, 0);
    HttpEvents_Publish(&s_events, 0, 0x3, &freed);
    HttpEvents_Start(&s_events, 0);
    HttpEvents_Start(&s_events, 1);
    HttpEvents_Sent(&s_events, 0);

    HttpEvents_Lend(&s_events, 1);
    HttpEvents_Publish(&s_events, 1, 0x3, &freed);
    CHECK(HttpEvents_Start(&s_events, 0) == 1 && HttpEvents_Sent(&s_events, 0) == HTTP_EVENTS_NONE,
          "the reader has the second, the slow one still waits on it");
    CHECK(HttpEvents_Start(&s_events, 1) == HTTP_EVENTS_NONE, "the slow one still sends the first");

    HttpEvents_Lend(&s_events, 2);
    CHECK(HttpEvents_Publish(&s_events, 2, 0x3, &freed) && freed.count == 1 && freed.slots[0] == 1,
          "a third replaces what the slow one waited for: the second free");
    CHECK(s_events.replaced == 1 && s_events.inUse == 2, "one replaced; the first and third held");
    CHECK(HttpEvents_Start(&s_events, 0) == 2 && HttpEvents_Sent(&s_events, 0) == HTTP_EVENTS_NONE,
          "the reader goes on at the publisher's pace");

    CHECK(HttpEvents_DropWaiting(&s_events, 1) == 2 && s_events.refs[0] == 1,
          "the slow one closing: the newest it would never send let go, the one it sends still held");
    CHECK(HttpEvents_DropWaiting(&s_events, 1) == HTTP_EVENTS_NONE, "none waits then");
    HttpEvents_Lend(&s_events, 2);
    HttpEvents_Publish(&s_events, 2, 0x2, &freed);
    CHECK(HttpEvents_Sent(&s_events, 1) == 0, "the slow one done with the first: free");
    CHECK(HttpEvents_Start(&s_events, 1) == 2 && HttpEvents_Sent(&s_events, 1) == 2 && s_events.inUse == 0,
          "it skips to the newest");
}

static void testCap(void)
{
    HttpEventsFreed freed;

    /* three slow clients stuck on three slots, the cap three */
    HttpEvents_Init(&s_events, 3);
    HttpEvents_Lend(&s_events, 0);
    HttpEvents_Publish(&s_events, 0, 0x1, &freed);
    HttpEvents_Start(&s_events, 0);
    HttpEvents_Lend(&s_events, 1);
    HttpEvents_Publish(&s_events, 1, 0x2, &freed);
    HttpEvents_Start(&s_events, 1);
    HttpEvents_Lend(&s_events, 2);
    HttpEvents_Publish(&s_events, 2, 0x4, &freed);
    HttpEvents_Start(&s_events, 2);
    CHECK(!HttpEvents_CanLend(&s_events) && s_events.inUse == 3, "at the cap: none lent");
    HttpEvents_Lend(&s_events, 3);
    CHECK(s_events.lent == HTTP_EVENTS_NONE, "a lend past it is refused");

    HttpEvents_Drop(&s_events, 1, &freed);
    CHECK(freed.count == 1 && freed.slots[0] == 1 && HttpEvents_CanLend(&s_events), "one gone: its slot free, a lend again");

    HttpEvents_Lend(&s_events, 1);
    HttpEvents_Publish(&s_events, 1, 0x5, &freed);
    HttpEvents_Drop(&s_events, 0, &freed);
    CHECK(freed.count == 1 && freed.slots[0] == 0 && s_events.refs[1] == 1,
          "one dropped with a slot sending and one waiting: only the one it alone held is free");
    HttpEvents_Drop(&s_events, 2, &freed);
    CHECK(freed.count == 2 && s_events.inUse == 0, "the last gone: all free");
    HttpEvents_Drop(&s_events, 2, &freed);
    CHECK(freed.count == 0, "a drop of one holding nothing frees nothing");
}

int main(void)
{
    testOne();
    testSlowClient();
    testCap();
    return Harness_Finish("http_events");
}
