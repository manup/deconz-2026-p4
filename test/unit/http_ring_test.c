/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A WebSocket client's queue of events (src/http/http_ring.h): entries out in the
   order they went in, each whole in one place; one that does not fit refused and the
   ring unchanged; the beginning used again once the oldest has left it. */

#include <string.h>
#include "harness.h"
#include "http_ring.h"

static uint8_t s_storage[64];
static HttpRing s_ring;

static int testPeekIs(const char *text)
{
    uint32_t length;
    const uint8_t *data = HttpRing_Peek(&s_ring, &length);

    return data && length == strlen(text) && memcmp(data, text, length) == 0;
}

static DcStatus testPut(const char *text)
{
    return HttpRing_Put(&s_ring, (const uint8_t *)text, (uint32_t)strlen(text));
}

static void testOrder(void)
{
    uint32_t length;

    HttpRing_Init(&s_ring, s_storage, sizeof(s_storage));
    CHECK(HttpRing_Peek(&s_ring, &length) == 0 && length == 0, "empty: nothing to peek");
    CHECK(testPut("one") == DC_OK && testPut("two") == DC_OK && testPut("three") == DC_OK, "three taken");
    CHECK(s_ring.count == 3 && s_ring.used == 3 * HTTP_RING_ENTRY_HEAD + 11, "counted, their heads with them");
    CHECK(testPeekIs("one"), "the oldest first");
    HttpRing_Drop(&s_ring);
    CHECK(testPeekIs("two"), "then the next");
    HttpRing_Drop(&s_ring);
    HttpRing_Drop(&s_ring);
    CHECK(s_ring.count == 0 && s_ring.used == 0 && HttpRing_Peek(&s_ring, &length) == 0, "all gone");
    HttpRing_Drop(&s_ring);
    CHECK(s_ring.count == 0, "a drop of nothing is nothing");
    CHECK(HttpRing_Put(&s_ring, (const uint8_t *)"", 0) == DC_OK && testPeekIs(""), "an empty entry is an entry");
}

static void testFull(void)
{
    static const char sixty[] = "012345678901234567890123456789012345678901234567890123456789";
    HttpRing before;

    HttpRing_Init(&s_ring, s_storage, sizeof(s_storage));
    CHECK(HttpRing_EntryMax(sizeof(s_storage)) == 60 && HttpRing_EntryMax(3) == 0, "the longest: the size less a head");
    CHECK(testPut(sixty) == DC_OK && s_ring.used == 64, "one that fills it");
    before = s_ring;
    CHECK(testPut("") == DC_ERR_NO_SPACE && memcmp(&before, &s_ring, sizeof(before)) == 0, "then none, the ring unchanged");
    HttpRing_Drop(&s_ring);
    CHECK(HttpRing_Put(&s_ring, (const uint8_t *)sixty, 61) == DC_ERR_NO_SPACE, "one past the longest, never");
}

static void testWrap(void)
{
    /* 20 + 20 + 20 octets of 64: the fourth goes to the beginning once the first left */
    static const char sixteen[] = "abcdefghijklmnop";
    HttpRing before;

    HttpRing_Init(&s_ring, s_storage, sizeof(s_storage));
    testPut(sixteen);
    testPut("BBBBBBBBBBBBBBBB");
    testPut("CCCCCCCCCCCCCCCC");
    before = s_ring;
    CHECK(testPut("DDDDDDDDDDDDDDDD") == DC_ERR_NO_SPACE && memcmp(&before, &s_ring, sizeof(before)) == 0,
          "four octets left at the end, none at the beginning: refused");
    HttpRing_Drop(&s_ring);
    CHECK(testPut("DDDDDDDDDDDDDDDD") == DC_OK && s_ring.isWrapped && s_ring.write == 20, "the first gone: at the beginning");
    CHECK(testPut("x") == DC_ERR_NO_SPACE, "and nothing between it and the oldest");
    CHECK(testPeekIs("BBBBBBBBBBBBBBBB"), "the order kept across the wrap");
    HttpRing_Drop(&s_ring);
    CHECK(testPeekIs("CCCCCCCCCCCCCCCC"), "and on");
    HttpRing_Drop(&s_ring);
    CHECK(!s_ring.isWrapped && s_ring.read == 0 && testPeekIs("DDDDDDDDDDDDDDDD"), "the wrapped one next, at 0");
    CHECK(testPut("EEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEE") == DC_OK, "the end's room used again after it");
    HttpRing_Drop(&s_ring);
    CHECK(testPeekIs("EEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEE"), "in order");
}

int main(void)
{
    testOrder();
    testFull();
    testWrap();
    return Harness_Finish("http_ring");
}
