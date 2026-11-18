/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Which client holds which event slot, under any lends, events, returns, starts, sends
   and drops.

   Held: a slot's count is the number of clients that hold it; a client holds at most
   two, never the same twice; the slots in use are those lent or held, never more than
   the cap; a call says free exactly the slots it took out of use, each once. */

#include "fuzz.h"
#include "http_events.h"

#define FUZZ_SLOTS 8u
#define FUZZ_CLIENTS 6u

static HttpEvents s_events;

static int fuzzInUse(uint32_t slot)
{
    return s_events.refs[slot] > 0 || s_events.lent == slot;
}

static void fuzzSnapshot(int *inUse)
{
    uint32_t i;

    for (i = 0; i < FUZZ_SLOTS; i++)
        inUse[i] = fuzzInUse(i);
}

static void fuzzCheck(void)
{
    uint32_t refs[FUZZ_SLOTS] = {0};
    uint32_t inUse = 0;
    HttpEventsClient *client;
    uint32_t i;

    for (i = 0; i < FUZZ_CLIENTS; i++)
    {
        client = &s_events.clients[i];
        FUZZ_REQUIRE(client->sending == HTTP_EVENTS_NONE || client->sending < FUZZ_SLOTS);
        FUZZ_REQUIRE(client->waiting == HTTP_EVENTS_NONE || client->waiting < FUZZ_SLOTS);
        FUZZ_REQUIRE(client->sending == HTTP_EVENTS_NONE || client->sending != client->waiting);

        if (client->sending != HTTP_EVENTS_NONE)
            refs[client->sending]++;

        if (client->waiting != HTTP_EVENTS_NONE)
            refs[client->waiting]++;
    }

    for (i = 0; i < FUZZ_SLOTS; i++)
    {
        FUZZ_REQUIRE(s_events.refs[i] == refs[i]);
        inUse += fuzzInUse(i);
    }

    FUZZ_REQUIRE(s_events.inUse == inUse && inUse <= s_events.cap);
}

/* What freed says is exactly what left use, once each. */
static void fuzzCheckFreed(const int *before, const uint32_t *slots, uint32_t count)
{
    uint32_t seen[FUZZ_SLOTS] = {0};
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        FUZZ_REQUIRE(slots[i] < FUZZ_SLOTS && before[slots[i]] && !fuzzInUse(slots[i]));
        seen[slots[i]]++;
        FUZZ_REQUIRE(seen[slots[i]] == 1);
    }

    for (i = 0; i < FUZZ_SLOTS; i++)
        FUZZ_REQUIRE(!before[i] || fuzzInUse(i) || seen[i] == 1);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    int before[FUZZ_SLOTS];
    HttpEventsFreed freed;
    FuzzInput in;
    uint32_t slot;
    uint32_t steps;
    uint8_t choice;
    uint32_t client;

    Fuzz_Begin(&in, data, size);
    HttpEvents_Init(&s_events, 1 + Fuzz_Byte(&in) % FUZZ_SLOTS);

    for (steps = 0; steps < 400 && !Fuzz_AtEnd(&in); steps++)
    {
        choice = Fuzz_Byte(&in);
        client = Fuzz_Byte(&in) % FUZZ_CLIENTS;
        fuzzSnapshot(before);
        freed.count = 0;

        switch (choice % 7)
        {
        case 0:
            /* the caller lends a slot of its own that is free, as the http actor does */
            for (slot = Fuzz_Byte(&in) % FUZZ_SLOTS; fuzzInUse(slot); slot = (slot + 1) % FUZZ_SLOTS)
            {
                if (s_events.inUse == FUZZ_SLOTS)
                    break;
            }

            if (HttpEvents_CanLend(&s_events) && !fuzzInUse(slot))
            {
                HttpEvents_Lend(&s_events, slot);
                FUZZ_REQUIRE(s_events.lent == slot);
            }
            break;
        case 1:
            if (s_events.lent != HTTP_EVENTS_NONE)
                FUZZ_REQUIRE(HttpEvents_Publish(&s_events, s_events.lent, Fuzz_Byte(&in) % (1u << FUZZ_CLIENTS), &freed));
            else
                FUZZ_REQUIRE(!HttpEvents_Publish(&s_events, Fuzz_Byte(&in) % FUZZ_SLOTS, 1, &freed));
            break;
        case 2:
            slot = s_events.lent;

            if (HttpEvents_Return(&s_events, Fuzz_Byte(&in) % FUZZ_SLOTS))
            {
                freed.slots[0] = slot;
                freed.count = 1;
            }
            break;
        case 3:
            slot = HttpEvents_Start(&s_events, client);
            FUZZ_REQUIRE(slot == HTTP_EVENTS_NONE || slot == s_events.clients[client].sending);
            break;
        case 4:
            slot = HttpEvents_Sent(&s_events, client);

            if (slot != HTTP_EVENTS_NONE)
            {
                freed.slots[0] = slot;
                freed.count = 1;
            }
            break;
        case 5:
            slot = HttpEvents_DropWaiting(&s_events, client);
            FUZZ_REQUIRE(s_events.clients[client].waiting == HTTP_EVENTS_NONE);

            if (slot != HTTP_EVENTS_NONE)
            {
                freed.slots[0] = slot;
                freed.count = 1;
            }
            break;
        default:
            HttpEvents_Drop(&s_events, client, &freed);
            FUZZ_REQUIRE(s_events.clients[client].sending == HTTP_EVENTS_NONE &&
                         s_events.clients[client].waiting == HTTP_EVENTS_NONE);
            break;
        }

        fuzzCheck();
        fuzzCheckFreed(before, freed.slots, freed.count);
    }

    return 0;
}
