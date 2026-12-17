/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_events: the events waiting, oldest first; one the same as the newest waiting
   left out, one the same as an older one queued, as what came between may have said
   otherwise; the oldest dropped when full, a stale one dropped; each counted. */

#include <string.h>
#include "harness.h"
#include "rest_events.h"

static RestEvents s_events;

static int testQueue(const char *text, uint32_t nowMs)
{
    RestEvent *entry = RestEvents_Next(&s_events, 2, 0);
    uint32_t length = (uint32_t)strlen(text);

    memcpy(entry->text, text, length);
    return RestEvents_Queue(&s_events, entry, length, nowMs);
}

/* The oldest waiting's text, sent; "" when none waits. */
static const char *testSend(void)
{
    static char text[64];
    const RestEvent *event = RestEvents_Oldest(&s_events);

    text[0] = '\0';

    if (!event)
        return text;

    memcpy(text, event->text, event->length);
    text[event->length] = '\0';
    RestEvents_Sent(&s_events);
    return text;
}

static void testRepeats(void)
{
    RestEvents_Init(&s_events);
    CHECK(testQueue("{\"on\":false}", 0) && testQueue("{\"on\":false}", 0) == 0 && s_events.repeats == 1,
          "the same as the newest waiting: left out, counted");

    /* a light switched off, on and off again while its events wait */
    RestEvents_Init(&s_events);
    CHECK(testQueue("{\"on\":false}", 0) && testQueue("{\"on\":true}", 0) && testQueue("{\"on\":false}", 0),
          "the same as an older one, another between: queued");
    CHECK(strcmp(testSend(), "{\"on\":false}") == 0 && strcmp(testSend(), "{\"on\":true}") == 0 &&
              strcmp(testSend(), "{\"on\":false}") == 0 && testSend()[0] == '\0' && s_events.sent == 3,
          "sent in order, the last the light's state now");

    RestEvents_Init(&s_events);
    (void)testQueue("{\"on\":true}", 0);
    CHECK(strcmp(testSend(), "{\"on\":true}") == 0 && testQueue("{\"on\":true}", 0),
          "the same as one sent already: queued, it waits no more");
}

static void testDrops(void)
{
    uint32_t i;

    RestEvents_Init(&s_events);

    for (i = 0; i < REST_EVENTS_MAX; i++)
    {
        RestEvent *entry = RestEvents_Next(&s_events, 2, 0);
        entry->text[0] = (char)('a' + i % 26);
        entry->text[1] = (char)('0' + i / 26);
        (void)RestEvents_Queue(&s_events, entry, 2, 0);
    }

    CHECK(RestEvents_IsFull(&s_events) && s_events.dropped == 0, "as many waiting as are kept");
    (void)testQueue("new", 0);
    CHECK(s_events.count == REST_EVENTS_MAX && s_events.dropped == 1 && strcmp(testSend(), "b0") == 0,
          "one more: the oldest dropped");

    RestEvents_Init(&s_events);
    (void)testQueue("old", 1000);
    (void)testQueue("new", 5000);
    RestEvents_DropStale(&s_events, 1000 + REST_EVENT_STALE_MS);
    CHECK(s_events.count == 2, "none dropped at the stale time itself");
    RestEvents_DropStale(&s_events, 1001 + REST_EVENT_STALE_MS);
    CHECK(s_events.dropped == 1 && strcmp(testSend(), "new") == 0, "past it: the stale one dropped, the newer kept");
}

int main(void)
{
    testRepeats();
    testDrops();
    return Harness_Finish("unit.rest_events");
}
