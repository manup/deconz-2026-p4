/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/net/net_save: where our requests are held against the state last written, the
   requests the stack has of ours counted, across the counter's wrap; when a counter
   passed what a restart comes back to; a start's jump, and its refusal near the last
   counter; when a hold is told. The keys are made up. */

#include <string.h>
#include "harness.h"
#include "net_save.h"

#define TEST_HOLD (ZB_STATE_COUNTER_BANK - NET_SAVE_STACK_RESERVE)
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

static void testHoldPoint(void)
{
    CHECK(NetSave_HoldPoint(1000) == 1000 + TEST_HOLD, "requests are held the stack's reserve short of the bank past what was written");
    CHECK(TEST_HOLD > NET_SAVE_COUNTER_MARGIN + ZB_LIMIT_APS_TX * NET_SAVE_REQUEST_FRAMES,
          "past the margin a save is due at and every request the stack may have of ours");
    CHECK(NetSave_HoldPoint(0xFFFFFFC0u) == TEST_HOLD - 0x40, "and wraps with the counter");
}

static void testNetworkKey(void)
{
    testSetUp();
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "counters as written hold nothing");

    s_live.outgoingFrameCounter[0] = NetSave_HoldPoint(1000) - 1;
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "a network key's counter one short of its hold point holds nothing");
    s_live.outgoingFrameCounter[0] = NetSave_HoldPoint(1000) - NET_SAVE_REQUEST_FRAMES;
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "a request's frames short of it, nothing either");
    CHECK(NetSave_IsHeld(&s_written, &s_live, 1), "but with a request the stack has of ours, whose frames may all come, it holds");

    s_live.outgoingFrameCounter[0] = NetSave_HoldPoint(1000);
    CHECK(NetSave_IsHeld(&s_written, &s_live, 0), "at its hold point it holds");
    s_live.outgoingFrameCounter[0] = 1000 + ZB_STATE_COUNTER_BANK + 5000;
    CHECK(NetSave_IsHeld(&s_written, &s_live, 0), "and far past it too");

    /* a save written: what was written is what runs now */
    s_written.keys[0].outgoingFrameCounter = s_live.outgoingFrameCounter[0];
    CHECK(!NetSave_IsHeld(&s_written, &s_live, ZB_LIMIT_APS_TX), "a save of the counter as it runs releases it, the stack full of ours");
}

static void testKeyBySequenceNumber(void)
{
    testSetUp();
    s_live.keyCount = 1;
    s_live.keySeqNumber[0] = 1;
    s_live.outgoingFrameCounter[0] = 1000 + TEST_HOLD;
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "a key is held against its own sequence number's counter, not its index's");
    s_live.outgoingFrameCounter[0] = 50000 + TEST_HOLD;
    CHECK(NetSave_IsHeld(&s_written, &s_live, 0), "and at that one's hold point it holds");

    s_live.keySeqNumber[0] = 7;
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "a key never written is not held: a restart does not bring it back");
}

/* Our requests are secured with the network key alone: a joiner's link-key exchange,
   which moves a link key's counter, never holds them. */
static void testLinkKeysNotHeld(void)
{
    testSetUp();
    s_live.keyPairOutgoingFrameCounter[0] = 20 + ZB_STATE_COUNTER_BANK + 100;
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "a link key's counter far past its bank holds nothing");
    CHECK(!NetSave_HasPassed(&s_written, &s_live), "and is not told as passed");
}

static void testWrap(void)
{
    testSetUp();
    s_written.keys[0].outgoingFrameCounter = 0xFFFFFF80u;
    s_live.outgoingFrameCounter[0] = 0xFFFFFF80u + TEST_HOLD - 1;
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "across the wrap, one short of the hold point holds nothing");
    s_live.outgoingFrameCounter[0] = 0xFFFFFF80u + TEST_HOLD;
    CHECK(s_live.outgoingFrameCounter[0] < 0x100 && NetSave_IsHeld(&s_written, &s_live, 0),
          "the hold point past the wrap holds");

    s_live.outgoingFrameCounter[0] = 0xFFFFFF00u;
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "a counter behind what was written is not read as far ahead of it");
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
    CHECK(NetSave_IsHeld(&s_written, &s_live, 0), "though our requests are held there");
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

static void testHoldTold(void)
{
    CHECK(!NetSave_IsHoldTold(0, NET_SAVE_HOLD_TELL_MS - 1), "a start's short wait for its first save is not told");
    CHECK(NetSave_IsHoldTold(0, NET_SAVE_HOLD_TELL_MS), "a store that takes longer is");
    CHECK(NetSave_IsHoldTold(1, 0), "and a hold once a save failed, at once");
}

int main(void)
{
    testHoldPoint();
    testNetworkKey();
    testKeyBySequenceNumber();
    testLinkKeysNotHeld();
    testWrap();
    testPassed();
    testJump();
    testHoldTold();
    return Harness_Finish("unit.net_save");
}
