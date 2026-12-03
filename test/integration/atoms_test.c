/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The atom table of the program's size shared by threads under a u_threads mutex, as
   the process shares it (src/base/dc_atom.h): four threads add the same texts in
   different orders while a fifth reads, without the table's lock, the text of each
   id handed to it through a mailbox, as a message would carry it. Every thread gets
   the same id for a text, each text is kept once, and every id handed over reads as
   its text. Run in the thread sanitizer build, it checks the order the lock-free read
   relies on. */

#include "u_threads.h"
#include "harness.h"
#include "dc_atom.h"
#include "u_sstream_ex.h"

#define TEST_ADDERS 4
#define TEST_TEXTS 600
#define TEST_TEXT_MAX 16
#define TEST_HANDED (TEST_ADDERS * (TEST_TEXTS / 3))   /* every third text an adder adds */

/* What the adders hand the reader, as a queue of messages: the semaphore counts them. */
typedef struct TestMailbox
{
    U_Mutex mutex;
    U_Semaphore posted;
    uint32_t written;
    uint32_t read;
    DcAtom ids[TEST_HANDED];
    uint32_t texts[TEST_HANDED];
} TestMailbox;

typedef struct TestAdder
{
    uint32_t first;
    uint32_t failed;
    DcAtom ids[TEST_TEXTS];
} TestAdder;

static uint8_t s_pool[DC_ATOM_POOL_BYTES];
static uint32_t s_offsets[DC_ATOM_SLOTS / 2];
static uint16_t s_slots[DC_ATOM_SLOTS];
static U_Mutex s_tableMutex;
static DcAtoms s_atoms;
static TestMailbox s_mailbox;
static TestAdder s_adders[TEST_ADDERS];
static uint32_t s_readFailed;
static uint32_t s_read;

static void testLock(void *context)
{
    U_thread_mutex_lock((U_Mutex *)context);
}

static void testUnlock(void *context)
{
    U_thread_mutex_unlock((U_Mutex *)context);
}

static uint32_t testText(uint32_t index, char out[TEST_TEXT_MAX])
{
    U_SStream ss;

    U_sstream_init(&ss, out, TEST_TEXT_MAX);
    U_sstream_put_str(&ss, "attr/");
    U_sstream_put_ulonglong(&ss, index);
    return U_sstream_pos(&ss);
}

static void testPost(DcAtom id, uint32_t text)
{
    U_thread_mutex_lock(&s_mailbox.mutex);
    s_mailbox.ids[s_mailbox.written] = id;
    s_mailbox.texts[s_mailbox.written] = text;
    s_mailbox.written++;
    U_thread_mutex_unlock(&s_mailbox.mutex);
    U_thread_semaphore_post(&s_mailbox.posted);
}

static void testAdd(void *arg)
{
    TestAdder *adder = (TestAdder *)arg;
    char text[TEST_TEXT_MAX];
    uint32_t length;
    uint32_t index;
    uint32_t i;
    DcAtom id;

    for (i = 0; i < TEST_TEXTS; i++)
    {
        index = (adder->first + i * 7) % TEST_TEXTS;
        length = testText(index, text);

        if (DcAtoms_Add(&s_atoms, DcStr_Make(text, length), &id) != DC_OK)
        {
            adder->failed++;
            continue;
        }

        adder->ids[index] = id;

        if (i % 3 == 0)
            testPost(id, index);
    }
}

static void testRead(void *arg)
{
    char text[TEST_TEXT_MAX];
    uint32_t length;
    uint32_t index;
    DcAtom id;

    (void)arg;

    while (s_read < TEST_HANDED)
    {
        U_thread_semaphore_wait(&s_mailbox.posted);
        U_thread_mutex_lock(&s_mailbox.mutex);
        id = s_mailbox.ids[s_mailbox.read];
        index = s_mailbox.texts[s_mailbox.read];
        s_mailbox.read++;
        U_thread_mutex_unlock(&s_mailbox.mutex);

        /* the table's lock is not taken: the mailbox's ordered the id after its text */
        length = testText(index, text);

        if (!DcStr_Equal(DcAtoms_Text(&s_atoms, id), DcStr_Make(text, length)))
            s_readFailed++;

        s_read++;
    }
}

int main(void)
{
    U_Thread adders[TEST_ADDERS];
    U_Thread reader;
    DcAtomLock lock;
    DcAtomStats stats;
    uint32_t agreed = 0;
    uint32_t failed = 0;
    uint32_t i;
    uint32_t j;

    U_thread_mutex_init(&s_tableMutex);
    U_thread_mutex_init(&s_mailbox.mutex);
    U_thread_semaphore_init(&s_mailbox.posted, 0);
    lock.lock = testLock;
    lock.unlock = testUnlock;
    lock.context = &s_tableMutex;
    CHECK(DcAtoms_Init(&s_atoms, s_pool, sizeof(s_pool), s_offsets, s_slots, DC_ATOM_SLOTS, &lock) == DC_OK,
          "the program's table, with a mutex");

    U_thread_create(&reader, testRead, 0);

    for (i = 0; i < TEST_ADDERS; i++)
    {
        s_adders[i].first = i * (TEST_TEXTS / TEST_ADDERS);
        U_thread_create(&adders[i], testAdd, &s_adders[i]);
    }

    for (i = 0; i < TEST_ADDERS; i++)
        U_thread_join(&adders[i]);

    U_thread_join(&reader);

    for (j = 0; j < TEST_TEXTS; j++)
    {
        for (i = 1; i < TEST_ADDERS && s_adders[i].ids[j] == s_adders[0].ids[j]; i++)
        {
        }

        if (i == TEST_ADDERS && s_adders[0].ids[j] != 0)
            agreed++;
    }

    for (i = 0; i < TEST_ADDERS; i++)
        failed += s_adders[i].failed;

    DcAtoms_Stats(&s_atoms, &stats);
    CHECK(failed == 0 && agreed == TEST_TEXTS, "every thread got the same id for each text");
    CHECK(stats.count == TEST_TEXTS, "and each text was kept once");
    CHECK(s_read == TEST_HANDED && s_readFailed == 0,
          "every id handed to another thread reads there as its text, without the lock");

    U_thread_semaphore_destroy(&s_mailbox.posted);
    U_thread_mutex_destroy(&s_mailbox.mutex);
    U_thread_mutex_destroy(&s_tableMutex);
    return Harness_Finish("integration.atoms");
}
