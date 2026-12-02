/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The save policy over a run of captures: counters moving by any amount, writes
   that succeed or fail, the identity changing, time passing.

   Held: whenever no write is due, no outgoing counter (a key's, a link key's, the
   routing sequence) is NET_SAVE_COUNTER_MARGIN or more past the state last written,
   so a restore, which moves them forward by the bank, never lands behind what was
   sent; no send is then held, a hold coming only past the margin; and a change of
   identity is never left unwritten. */

#include <string.h>
#include "fuzz.h"
#include "net_save.h"

#define FUZZ_KEYS 2
#define FUZZ_PAIRS 6

static NetSaved s_written;
static NetSaved s_now;
static Security_KeyState s_live;

/* The counters of now as the stack's security keeps them. */
static void fuzzLive(void)
{
    const Zb_State *s = &s_now.state;
    uint32_t i;

    memset(&s_live, 0, sizeof(s_live));
    s_live.keyCount = s->keyCount;
    s_live.keyPairCount = s->pairCount;

    for (i = 0; i < s->keyCount; i++)
    {
        s_live.keySeqNumber[i] = s->keys[i].keySeqNumber;
        s_live.outgoingFrameCounter[i] = s->keys[i].outgoingFrameCounter;
    }

    for (i = 0; i < s->pairCount; i++)
    {
        s_live.keyPairDeviceIeee[i] = s->pairs[i].deviceIeee;
        s_live.keyPairOutgoingFrameCounter[i] = s->pairs[i].outgoingFrameCounter;
    }
}

static void fuzzRequireCountersNear(const Zb_State *written, const Zb_State *now)
{
    uint32_t i;

    FUZZ_REQUIRE((uint32_t)(now->nwkRoutingSequenceNumber - written->nwkRoutingSequenceNumber) < NET_SAVE_COUNTER_MARGIN);

    for (i = 0; i < now->keyCount; i++)
        FUZZ_REQUIRE((uint32_t)(now->keys[i].outgoingFrameCounter - written->keys[i].outgoingFrameCounter) <
                     NET_SAVE_COUNTER_MARGIN);

    for (i = 0; i < now->pairCount; i++)
        FUZZ_REQUIRE((uint32_t)(now->pairs[i].outgoingFrameCounter - written->pairs[i].outgoingFrameCounter) <
                     NET_SAVE_COUNTER_MARGIN);
}

/* Moves the counters as the traffic of a second might, by up to 255 frames each. */
static void fuzzTraffic(FuzzInput *in)
{
    Zb_State *s = &s_now.state;
    uint32_t i;

    s->nwkRoutingSequenceNumber += Fuzz_Byte(in) % 4;
    s->nwkSequenceNumber = (s->nwkSequenceNumber + Fuzz_Byte(in)) & 0xFF;
    s->windows[0].frameCounter += Fuzz_Byte(in);

    for (i = 0; i < s->keyCount; i++)
        s->keys[i].outgoingFrameCounter += Fuzz_Byte(in);

    for (i = 0; i < s->pairCount; i++)
        s->pairs[i].outgoingFrameCounter += Fuzz_Byte(in) % 8;
}

/* What the network is changes: a device gets a link key, a key turns, the PAN moves. */
static void fuzzIdentity(uint8_t how)
{
    Zb_State *s = &s_now.state;

    if (how % 3 == 0 && s->pairCount < FUZZ_PAIRS)
    {
        s->pairs[s->pairCount].deviceIeee = 0x00124B0000000000u + s->pairCount;
        s->pairs[s->pairCount].keyPresent = 1;
        s->pairCount++;
    }
    else if (how % 3 == 1)
    {
        s->nwkActiveKeySeqNumber++;
    }
    else
    {
        s->panId++;
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    FuzzInput in;
    uint32_t sinceMs = 0;
    int hasWritten = 0;
    int isDue;
    uint8_t op;

    Fuzz_Begin(&in, data, size);
    memset(&s_now, 0, sizeof(s_now));
    memset(&s_written, 0, sizeof(s_written));
    s_now.channel = 15;
    s_now.state.version = ZB_STATE_VERSION;
    s_now.state.keyCount = FUZZ_KEYS;
    s_now.state.windowCount = 1;
    s_now.state.pairCount = 2;
    s_now.state.keys[0].outgoingFrameCounter = 0xFFFFFF00u + Fuzz_Byte(&in);
    s_now.state.keys[1].keySeqNumber = 1;

    while (!Fuzz_AtEnd(&in))
    {
        op = Fuzz_Byte(&in);

        if (op < 200)
            fuzzTraffic(&in);
        else if (op < 210)
            fuzzIdentity(op);
        else
            sinceMs += 60000;

        sinceMs += NET_SAVE_CAPTURE_MS;
        isDue = NetSave_IsDue(&s_written, hasWritten, &s_now, sinceMs);

        /* a due write is handed to the store, which takes it or fails it */
        if (isDue && (Fuzz_Byte(&in) & 3) != 0)
        {
            s_written = s_now;
            hasWritten = 1;
            sinceMs = 0;
        }
        else if (!isDue)
        {
            FUZZ_REQUIRE(hasWritten);
            FUZZ_REQUIRE(s_written.state.panId == s_now.state.panId);
            FUZZ_REQUIRE(s_written.state.pairCount == s_now.state.pairCount);
            FUZZ_REQUIRE(s_written.state.nwkActiveKeySeqNumber == s_now.state.nwkActiveKeySeqNumber);
            fuzzRequireCountersNear(&s_written.state, &s_now.state);
            fuzzLive();
            FUZZ_REQUIRE(!NetSave_IsHeld(&s_written.state, &s_live, 0));
        }
    }

    return 0;
}
