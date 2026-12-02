/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/net/net_save: when a network key's counter passed what a restart from the state
   last written comes back to, keys matched by sequence number, across the counter's
   wrap; a start's jump, and its refusal near the last counter. The keys are made up. */

#include <string.h>
#include "harness.h"
#include "net_save.h"

#define TEST_PLUG_IEEE 0x00124B0000000001u

static Zb_State s_written;
static Security_KeyState s_live;

/* Two network keys and a link key written; live as written. */
static void testSetUp(void)
{
    memset(&s_written, 0, sizeof(s_written));
    memset(&s_live, 0, sizeof(s_live));
    s_written.keyCount = 2;
    s_written.keys[0].keySeqNumber = 0;
    s_written.keys[0].outgoingFrameCounter = 1000;
    s_written.keys[1].keySeqNumber = 1;
    s_written.keys[1].outgoingFrameCounter = 50000;
    s_written.pairCount = 1;
    s_written.pairs[0].deviceIeee = TEST_PLUG_IEEE;
    s_written.pairs[0].outgoingFrameCounter = 20;

    s_live.keyCount = 2;
    s_live.keySeqNumber[0] = 0;
    s_live.outgoingFrameCounter[0] = 1000;
    s_live.keySeqNumber[1] = 1;
    s_live.outgoingFrameCounter[1] = 50000;
    s_live.keyPairCount = 1;
    s_live.keyPairDeviceIeee[0] = TEST_PLUG_IEEE;
    s_live.keyPairOutgoingFrameCounter[0] = 20;
}

static void testKeyBySequenceNumber(void)
{
    testSetUp();
    s_live.keyCount = 1;
    s_live.keySeqNumber[0] = 1;
    s_live.outgoingFrameCounter[0] = NetSave_RestartPoint(1000) + 1;
    CHECK(!NetSave_HasPassed(&s_written, &s_live),
          "a key is judged against its own sequence number's counter, not its index's");
    s_live.outgoingFrameCounter[0] = NetSave_RestartPoint(50000) + 1;
    CHECK(NetSave_HasPassed(&s_written, &s_live), "and past that one's restart point it passed");

    s_live.keySeqNumber[0] = 7;
    CHECK(!NetSave_HasPassed(&s_written, &s_live), "a key never written has not: a restart does not bring it back");
}

/* A link key's counter, which a joiner's key exchange moves, is the stack's bank's alone. */
static void testLinkKeysNotPassed(void)
{
    testSetUp();
    s_live.keyPairOutgoingFrameCounter[0] = NetSave_RestartPoint(20) + 100;
    CHECK(!NetSave_HasPassed(&s_written, &s_live), "a link key's counter far past is not told as passed");
}

/* A restart comes back at the jump and the bank past what was written; once a frame
   went out at it, one would be sent again. */
static void testPassed(void)
{
    testSetUp();
    CHECK(NetSave_RestartPoint(1000) == 1000 + NET_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK,
          "a restart comes back the jump and the bank past what was written");
    s_live.outgoingFrameCounter[0] = 1000 + ZB_STATE_COUNTER_BANK + 1;
    CHECK(!NetSave_HasPassed(&s_written, &s_live), "a frame past the bank alone, the jump covers it: not passed");
    s_live.outgoingFrameCounter[0] = 900;
    CHECK(!NetSave_HasPassed(&s_written, &s_live), "a counter behind what was written is not read as far past it");
    s_live.outgoingFrameCounter[0] = NetSave_RestartPoint(1000);
    CHECK(!NetSave_HasPassed(&s_written, &s_live), "a counter at the restart point, as a start leaves it: not passed");
    s_live.outgoingFrameCounter[0] = NetSave_RestartPoint(1000) + 1;
    CHECK(NetSave_HasPassed(&s_written, &s_live), "one frame sent from there: passed");

    s_written.keys[0].outgoingFrameCounter = 0xFFFFFFF0u;
    s_live.outgoingFrameCounter[0] = NetSave_RestartPoint(0xFFFFFFF0u) + 1;
    CHECK(s_live.outgoingFrameCounter[0] < 0xFFFFFFF0u && NetSave_HasPassed(&s_written, &s_live), "across the wrap too");
}

/* Every start of a kept network moves its network keys' counters on by the jump, or
   refuses where the stack would refuse to carry the bank past the last counter. */
static void testJump(void)
{
    static Zb_State kept;
    const uint32_t last = SECURITY_FRAME_COUNTER_LAST - ZB_STATE_COUNTER_BANK - NET_START_COUNTER_JUMP;

    testSetUp();
    kept = s_written;
    CHECK(NetSave_Jump(&kept) == DC_OK && kept.keys[0].outgoingFrameCounter == 1000 + NET_START_COUNTER_JUMP &&
              kept.keys[1].outgoingFrameCounter == 50000 + NET_START_COUNTER_JUMP,
          "every network key's counter moved on by the jump");
    CHECK(kept.pairs[0].outgoingFrameCounter == 20, "a link key's left to the stack's bank");

    kept = s_written;
    kept.keys[1].outgoingFrameCounter = last;
    CHECK(NetSave_Jump(&kept) == DC_OK && kept.keys[1].outgoingFrameCounter == SECURITY_FRAME_COUNTER_LAST -
                                                                                   ZB_STATE_COUNTER_BANK,
          "the last counter the stack still banks is taken to just where it may");

    kept = s_written;
    kept.keys[1].outgoingFrameCounter = last + 1;
    CHECK(NetSave_Jump(&kept) == DC_ERR_NO_SPACE, "one more has no room: refused, never carried past the last");
    CHECK(kept.keys[0].outgoingFrameCounter == 1000 && kept.keys[1].outgoingFrameCounter == last + 1,
          "and no key is moved, the first one neither");

    kept = s_written;
    kept.keys[0].outgoingFrameCounter = SECURITY_FRAME_COUNTER_LAST;
    CHECK(NetSave_Jump(&kept) == DC_ERR_NO_SPACE && kept.keys[0].outgoingFrameCounter == SECURITY_FRAME_COUNTER_LAST,
          "nor the last counter itself");
}

int main(void)
{
    testKeyBySequenceNumber();
    testLinkKeysNotPassed();
    testPassed();
    testJump();
    return Harness_Finish("unit.net_save");
}
