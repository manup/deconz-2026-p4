/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The store of what HTTP sends over any sequence of writes, reads, retains and releases.

   Held: no two live objects share a chunk; their chunks sum to at most the top, which is
   at most the store's; every live object reads back, in pieces of any length, the
   octets it was written with, however often the store moved it; an id let go reads
   nothing; a write the store keeps is one that fit its room and found an entry. */

#include "dc_mem.h"
#include "fuzz.h"
#include "http_store.h"

#define FUZZ_STORE_CHUNKS 48u
#define FUZZ_STORE_IDS 96u                  /* every id kept, let go ones among them */

typedef struct FuzzObject
{
    uint32_t id;
    uint32_t length;
    uint8_t seed;
    uint32_t readers;                       /* 0: let go */
} FuzzObject;

static uint8_t s_memory[FUZZ_STORE_CHUNKS * HTTP_STORE_CHUNK];
static HttpStore s_store;
static FuzzObject s_objects[FUZZ_STORE_IDS];
static uint32_t s_count;

static void fuzzCheckLayout(void)
{
    uint32_t chunks = 0;
    const HttpStoreEntry *a;
    const HttpStoreEntry *b;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < HTTP_STORE_OBJECTS_MAX; i++)
    {
        a = &s_store.entries[i];

        if (a->readers == 0)
            continue;

        chunks += (a->length + HTTP_STORE_CHUNK - 1u) / HTTP_STORE_CHUNK;
        FUZZ_REQUIRE(a->length > 0 && a->offset + (a->length + HTTP_STORE_CHUNK - 1u) / HTTP_STORE_CHUNK <= s_store.top);

        for (j = i + 1u; j < HTTP_STORE_OBJECTS_MAX; j++)
        {
            b = &s_store.entries[j];

            if (b->readers == 0)
                continue;

            FUZZ_REQUIRE(a->offset + (a->length + HTTP_STORE_CHUNK - 1u) / HTTP_STORE_CHUNK <= b->offset ||
                         b->offset + (b->length + HTTP_STORE_CHUNK - 1u) / HTTP_STORE_CHUNK <= a->offset);
        }
    }

    FUZZ_REQUIRE(chunks <= s_store.top && s_store.top <= s_store.chunks);
}

static void fuzzCheckObject(const FuzzObject *object, uint32_t piece)
{
    uint8_t out[FUZZ_STORE_CHUNKS * HTTP_STORE_CHUNK];
    uint32_t offset = 0;
    uint32_t count;
    uint32_t i;

    if (object->readers == 0)
    {
        FUZZ_REQUIRE(HttpStore_Length(&s_store, object->id) == 0 &&
                     HttpStore_Read(&s_store, object->id, 0, out, sizeof(out)) == 0);
        return;
    }

    FUZZ_REQUIRE(HttpStore_Length(&s_store, object->id) == object->length);

    while ((count = HttpStore_Read(&s_store, object->id, offset, out + offset, piece)) > 0)
    {
        FUZZ_REQUIRE(count <= piece);
        offset += count;
    }

    FUZZ_REQUIRE(offset == object->length);

    for (i = 0; i < object->length; i++)
        FUZZ_REQUIRE(out[i] == (uint8_t)(i * 7u + object->seed));
}

static void fuzzWrite(FuzzInput *in)
{
    uint32_t length = ((uint32_t)Fuzz_Byte(in) << 4) | (Fuzz_Byte(in) & 0x0fu);
    uint16_t readers = (uint16_t)(1u + Fuzz_Byte(in) % 3u);
    uint8_t seed = Fuzz_Byte(in);
    uint32_t live = s_store.stats.live;
    uint32_t cap;
    uint8_t *room = HttpStore_Begin(&s_store, &cap);
    uint32_t id;
    uint32_t i;

    for (i = 0; i < length && i < cap; i++)
        room[i] = (uint8_t)(i * 7u + seed);

    id = HttpStore_Commit(&s_store, length, readers);

    if (length == 0 || length > cap || live == HTTP_STORE_OBJECTS_MAX)
    {
        FUZZ_REQUIRE(id == HTTP_STORE_NONE);
        return;
    }

    FUZZ_REQUIRE(id != HTTP_STORE_NONE);

    if (s_count < FUZZ_STORE_IDS)
    {
        s_objects[s_count].id = id;
        s_objects[s_count].length = length;
        s_objects[s_count].seed = seed;
        s_objects[s_count].readers = readers;
        s_count++;
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    FuzzObject *object;
    FuzzInput in;
    uint8_t op;
    uint32_t i;

    Fuzz_Begin(&in, data, size);
    HttpStore_Init(&s_store, s_memory, sizeof(s_memory));
    Dc_memset(s_objects, 0, sizeof(s_objects));
    s_count = 0;

    while (!Fuzz_AtEnd(&in))
    {
        op = Fuzz_Byte(&in);
        object = 0;

        if (s_count > 0)
            object = &s_objects[Fuzz_Byte(&in) % s_count];

        if (op % 4u == 0 || !object)
            fuzzWrite(&in);
        else if (op % 4u == 1)
            fuzzCheckObject(object, 1u + Fuzz_Byte(&in));
        else if (op % 4u == 2 && HttpStore_Retain(&s_store, object->id, 1))
        {
            FUZZ_REQUIRE(object->readers > 0);
            object->readers++;
        }
        else if (op % 4u == 3)
        {
            HttpStore_Release(&s_store, object->id);

            if (object->readers > 0)
                object->readers--;
        }

        fuzzCheckLayout();
    }

    /* everything kept reads back, the let go ones nothing; then let go, the store is empty */
    for (i = 0; i < s_count; i++)
    {
        fuzzCheckObject(&s_objects[i], 64);

        while (s_objects[i].readers > 0)
        {
            HttpStore_Release(&s_store, s_objects[i].id);
            s_objects[i].readers--;
        }
    }

    FUZZ_REQUIRE(s_store.stats.live == 0);
    HttpStore_Destroy(&s_store);
    return 0;
}
