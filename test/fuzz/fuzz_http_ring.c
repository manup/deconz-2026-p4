/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A WebSocket client's queue of events under any puts and drops, beside a plain list of
   what was put.

   Held: what is peeked is the oldest entry of the list, octet for octet; an entry lies
   whole inside the storage; a refused put changes nothing; an entry that fits beside an
   empty ring is never refused; the octets counted are the entries' and their heads'. */

#include <string.h>
#include "fuzz.h"
#include "http_ring.h"

#define FUZZ_RING_SIZE 256u
#define FUZZ_LIST_MAX 128u

static uint8_t s_storage[FUZZ_RING_SIZE];
static HttpRing s_ring;
static uint8_t s_list[FUZZ_LIST_MAX][FUZZ_RING_SIZE];
static uint32_t s_lengths[FUZZ_LIST_MAX];
static uint32_t s_first;
static uint32_t s_count;

static void fuzzCheck(void)
{
    const uint8_t *data;
    uint32_t length;
    uint32_t used = 0;
    uint32_t i;

    FUZZ_REQUIRE(s_ring.count == s_count);

    for (i = 0; i < s_count; i++)
        used += HTTP_RING_ENTRY_HEAD + s_lengths[(s_first + i) % FUZZ_LIST_MAX];

    FUZZ_REQUIRE(s_ring.used == used && used <= FUZZ_RING_SIZE);
    data = HttpRing_Peek(&s_ring, &length);

    if (s_count == 0)
    {
        FUZZ_REQUIRE(!data);
        return;
    }

    FUZZ_REQUIRE(data && length == s_lengths[s_first]);
    FUZZ_REQUIRE(data >= s_storage + HTTP_RING_ENTRY_HEAD && data + length <= s_storage + FUZZ_RING_SIZE);
    FUZZ_REQUIRE(memcmp(data, s_list[s_first], length) == 0);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint8_t entry[FUZZ_RING_SIZE];
    HttpRing before;
    FuzzInput in;
    uint32_t length;
    uint32_t steps;
    uint8_t choice;
    DcStatus status;
    uint32_t i;

    Fuzz_Begin(&in, data, size);
    HttpRing_Init(&s_ring, s_storage, sizeof(s_storage));
    s_first = 0;
    s_count = 0;

    for (steps = 0; steps < 400 && !Fuzz_AtEnd(&in); steps++)
    {
        choice = Fuzz_Byte(&in);

        if (choice & 1)
        {
            if (s_count > 0)
            {
                HttpRing_Drop(&s_ring);
                s_first = (s_first + 1) % FUZZ_LIST_MAX;
                s_count--;
            }

            fuzzCheck();
            continue;
        }

        /* lengths of every size, short ones most */
        length = Fuzz_Byte(&in);

        if (choice & 2)
            length %= 24;

        for (i = 0; i < length; i++)
            entry[i] = (uint8_t)(choice + i);

        before = s_ring;
        status = HttpRing_Put(&s_ring, entry, length);

        if (status != DC_OK || s_count == FUZZ_LIST_MAX)
        {
            FUZZ_REQUIRE(status == DC_OK || memcmp(&before, &s_ring, sizeof(before)) == 0);
            FUZZ_REQUIRE(status == DC_OK || before.count > 0 || length > HttpRing_EntryMax(FUZZ_RING_SIZE));

            /* the list is full before the ring: the entry taken all the same is dropped */
            if (status == DC_OK)
                s_ring = before;

            fuzzCheck();
            continue;
        }

        memcpy(s_list[(s_first + s_count) % FUZZ_LIST_MAX], entry, length);
        s_lengths[(s_first + s_count) % FUZZ_LIST_MAX] = length;
        s_count++;
        fuzzCheck();
    }

    return 0;
}
