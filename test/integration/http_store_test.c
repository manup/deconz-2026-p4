/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The store of what HTTP sends (src/http/http_store.h) shared by two threads, as the
   handlers and the http actor share it: a writer keeps objects of many lengths and
   hands their ids to a reader through a mailbox, as a message would carry them; the
   reader copies each out in small pieces, the store compacting under it as the writer
   goes on, checks every octet and lets it go. Run in the thread sanitizer build, it
   checks the two locks the store relies on. */

#include "u_threads.h"
#include "harness.h"
#include "http_store.h"

#define TEST_OBJECTS 3000u
#define TEST_PENDING 24u                    /* ids handed, not yet read */
#define TEST_STORE_BYTES (64u * 1024)

typedef struct TestMailbox
{
    U_Mutex mutex;
    U_Semaphore posted;
    U_Semaphore room;
    uint32_t written;
    uint32_t read;
    uint32_t ids[TEST_PENDING];
    uint32_t lengths[TEST_PENDING];
    uint8_t seeds[TEST_PENDING];
} TestMailbox;

static uint8_t s_memory[TEST_STORE_BYTES];
static HttpStore s_store;
static TestMailbox s_mailbox;
static uint32_t s_refused;
static uint32_t s_wrong;
static uint32_t s_read;

static uint32_t testLength(uint32_t i)
{
    return 1u + (i * 2654435761u) % 6000u;
}

static void testWriter(void *context)
{
    uint32_t length;
    uint32_t cap;
    uint8_t *room;
    uint32_t id;
    uint32_t i;
    uint32_t k;

    (void)context;

    for (i = 0; i < TEST_OBJECTS; i++)
    {
        length = testLength(i);
        U_thread_semaphore_wait(&s_mailbox.room);

        /* a store full of objects not yet read: tried again once the reader lets one go */
        for (;;)
        {
            room = HttpStore_Begin(&s_store, &cap);

            for (k = 0; k < length && k < cap; k++)
                room[k] = (uint8_t)(k + i);

            id = HttpStore_Commit(&s_store, length, 1);

            if (id != HTTP_STORE_NONE)
                break;

            s_refused++;
            U_thread_msleep(1);
        }

        U_thread_mutex_lock(&s_mailbox.mutex);
        s_mailbox.ids[s_mailbox.written % TEST_PENDING] = id;
        s_mailbox.lengths[s_mailbox.written % TEST_PENDING] = length;
        s_mailbox.seeds[s_mailbox.written % TEST_PENDING] = (uint8_t)i;
        s_mailbox.written++;
        U_thread_mutex_unlock(&s_mailbox.mutex);
        U_thread_semaphore_post(&s_mailbox.posted);
    }
}

static void testReader(void *context)
{
    uint8_t piece[97];
    uint32_t length;
    uint32_t offset;
    uint32_t count;
    uint32_t id;
    uint32_t i;
    uint32_t k;
    uint8_t seed;

    (void)context;

    for (i = 0; i < TEST_OBJECTS; i++)
    {
        U_thread_semaphore_wait(&s_mailbox.posted);
        U_thread_mutex_lock(&s_mailbox.mutex);
        id = s_mailbox.ids[s_mailbox.read % TEST_PENDING];
        length = s_mailbox.lengths[s_mailbox.read % TEST_PENDING];
        seed = s_mailbox.seeds[s_mailbox.read % TEST_PENDING];
        s_mailbox.read++;
        U_thread_mutex_unlock(&s_mailbox.mutex);
        offset = 0;

        while ((count = HttpStore_Read(&s_store, id, offset, piece, sizeof(piece))) > 0)
        {
            for (k = 0; k < count; k++)
            {
                if (piece[k] != (uint8_t)(offset + k + seed))
                    s_wrong++;
            }

            offset += count;
        }

        if (offset != length)
            s_wrong++;

        s_read++;
        HttpStore_Release(&s_store, id);
        U_thread_semaphore_post(&s_mailbox.room);
    }
}

int main(void)
{
    HttpStoreStats stats;
    U_Thread writer;
    U_Thread reader;
    uint32_t i;

    HttpStore_Init(&s_store, s_memory, sizeof(s_memory));
    U_thread_mutex_init(&s_mailbox.mutex);
    U_thread_semaphore_init(&s_mailbox.posted, 0);
    U_thread_semaphore_init(&s_mailbox.room, 0);

    for (i = 0; i < TEST_PENDING; i++)
        U_thread_semaphore_post(&s_mailbox.room);

    CHECK(U_thread_create(&reader, testReader, 0) == 1 && U_thread_create(&writer, testWriter, 0) == 1,
          "a writer and a reader on threads of their own");
    U_thread_join(&writer);
    U_thread_join(&reader);
    HttpStore_GetStats(&s_store, &stats);
    CHECK(s_read == TEST_OBJECTS && s_wrong == 0, "every object read back whole, every octet as written");
    CHECK(stats.live == 0 && stats.committed == TEST_OBJECTS && stats.stale == 0,
          "each let go once, none left; no read of an id let go");
    CHECK(stats.compactions > 0, "the store compacted under the reader");
    HttpStore_Destroy(&s_store);
    return Harness_Finish("integration.http_store");
}
