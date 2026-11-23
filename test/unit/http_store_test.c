/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The store of what HTTP sends (src/http/http_store.h): an object written in the room
   given, kept, read back in pieces and let go by each of its readers; an id let go
   finding nothing; the live objects slid down when room below them is free, their
   octets and ids the same; the top let down when the last are freed; a write too long,
   or with no entry free, refused. */

#include <string.h>
#include "harness.h"
#include "http_store.h"

#define TEST_CHUNKS 16u

static uint8_t s_memory[TEST_CHUNKS * HTTP_STORE_CHUNK];
static uint8_t s_big[2u * HTTP_STORE_OBJECTS_MAX * HTTP_STORE_CHUNK];
static HttpStore s_store;

/* An object of length octets, each its offset plus seed, kept for readers. */
static uint32_t testPut(uint32_t length, uint8_t seed, uint16_t readers)
{
    uint32_t cap;
    uint8_t *room = HttpStore_Begin(&s_store, &cap);
    uint32_t i;

    for (i = 0; i < length && i < cap; i++)
        room[i] = (uint8_t)(i + seed);

    return HttpStore_Commit(&s_store, length, readers);
}

/* 1 when the object reads back whole, in pieces of piece octets, as testPut wrote it. */
static int testReadsAs(uint32_t id, uint32_t length, uint8_t seed, uint32_t piece)
{
    uint8_t out[TEST_CHUNKS * HTTP_STORE_CHUNK];
    uint32_t offset = 0;
    uint32_t count;
    uint32_t i;

    if (HttpStore_Length(&s_store, id) != length)
        return 0;

    while ((count = HttpStore_Read(&s_store, id, offset, out + offset, piece)) > 0)
        offset += count;

    for (i = 0; i < length; i++)
    {
        if (out[i] != (uint8_t)(i + seed))
            return 0;
    }

    return offset == length;
}

static void testWriteAndRead(void)
{
    uint32_t cap;
    uint32_t id;

    HttpStore_Init(&s_store, s_memory, sizeof(s_memory));
    (void)HttpStore_Begin(&s_store, &cap);
    CHECK(cap == sizeof(s_memory) && HttpStore_Commit(&s_store, 0, 1) == HTTP_STORE_NONE,
          "empty: all the room is a writer's, and keeping nothing makes no object");

    id = testPut(150, 3, 1);
    CHECK(id != HTTP_STORE_NONE && s_store.top == 3 && s_store.stats.live == 1,
          "150 octets kept in three chunks");
    CHECK(testReadsAs(id, 150, 3, 7) && testReadsAs(id, 150, 3, 1000), "read back in pieces of any length");
    CHECK(HttpStore_Read(&s_store, id, 150, s_memory, 10) == 0, "nothing past its end");

    CHECK(HttpStore_Retain(&s_store, id, 1), "a reader more");
    HttpStore_Release(&s_store, id);
    CHECK(testReadsAs(id, 150, 3, 64), "one reader let go: still there for the other");
    HttpStore_Release(&s_store, id);
    CHECK(HttpStore_Length(&s_store, id) == 0 && HttpStore_Read(&s_store, id, 0, s_memory, 10) == 0 &&
          !HttpStore_Retain(&s_store, id, 1) && s_store.stats.live == 0 && s_store.stats.stale == 3,
          "the last let go: its id finds nothing, each call counted stale");
    HttpStore_Release(&s_store, id);
    CHECK(s_store.stats.stale == 4 && s_store.stats.live == 0, "and a release again changes nothing");

    id = testPut(10, 0, 1);
    CHECK(id != HTTP_STORE_NONE && (id & 0xffffu) == 1 && s_store.top == 1,
          "the freed top given again: the entry reused, the room from the start");
    HttpStore_Release(&s_store, id);
    HttpStore_Destroy(&s_store);
}

static void testCompaction(void)
{
    uint32_t a;
    uint32_t b;
    uint32_t c;
    uint32_t cap;

    HttpStore_Init(&s_store, s_memory, sizeof(s_memory));
    a = testPut(130, 1, 1);
    b = testPut(64, 2, 1);
    c = testPut(200, 3, 1);
    CHECK(s_store.top == 3 + 1 + 4, "three objects one after the other");

    HttpStore_Release(&s_store, b);
    (void)HttpStore_Begin(&s_store, &cap);
    CHECK(s_store.top == 7 && cap == (TEST_CHUNKS - 7) * HTTP_STORE_CHUNK && s_store.stats.compactions == 1 &&
          s_store.stats.movedChunks == 4,
          "a hole below the last: the next writer finds the live ones slid down, the hole's room its own");
    CHECK(HttpStore_Commit(&s_store, 0, 1) == HTTP_STORE_NONE, "it keeps nothing");
    CHECK(testReadsAs(a, 130, 1, 50) && testReadsAs(c, 200, 3, 33), "both read back as written, by the same ids");

    HttpStore_Release(&s_store, c);
    (void)HttpStore_Begin(&s_store, &cap);
    CHECK(s_store.top == 3 && s_store.stats.compactions == 1 && HttpStore_Commit(&s_store, 0, 1) == HTTP_STORE_NONE,
          "the last freed: the top let down to the one below, nothing moved");
    HttpStore_Release(&s_store, a);
    HttpStore_Destroy(&s_store);
}

static void testRefusals(void)
{
    uint32_t ids[HTTP_STORE_OBJECTS_MAX + 1u];
    uint32_t cap;
    uint32_t i;

    HttpStore_Init(&s_store, s_memory, sizeof(s_memory));
    (void)HttpStore_Begin(&s_store, &cap);
    CHECK(HttpStore_Commit(&s_store, cap + 1, 1) == HTTP_STORE_NONE && s_store.stats.refused == 1 &&
          s_store.top == 0, "longer than the room given: refused, nothing kept");
    CHECK(testPut(10, 0, 0) == HTTP_STORE_NONE && s_store.stats.refused == 2, "and of no reader");

    for (i = 0; i < TEST_CHUNKS + 1u; i++)
        ids[i] = testPut(1, 0, 1);

    CHECK(ids[TEST_CHUNKS - 1u] != HTTP_STORE_NONE && ids[TEST_CHUNKS] == HTTP_STORE_NONE && s_store.stats.refused == 3,
          "its 16 chunks full: a 17th object refused, no room left");
    HttpStore_Destroy(&s_store);

    HttpStore_Init(&s_store, s_big, sizeof(s_big));

    for (i = 0; i < HTTP_STORE_OBJECTS_MAX; i++)
        ids[i] = testPut(1, 0, 1);

    CHECK(ids[HTTP_STORE_OBJECTS_MAX - 1u] != HTTP_STORE_NONE && testPut(1, 0, 1) == HTTP_STORE_NONE &&
          s_store.stats.refused == 1 && s_store.stats.live == HTTP_STORE_OBJECTS_MAX,
          "in a larger store, an object more than it has entries for refused");
    HttpStore_Destroy(&s_store);
}

int main(void)
{
    testWriteAndRead();
    testCompaction();
    testRefusals();
    return Harness_Finish("unit.http_store");
}
