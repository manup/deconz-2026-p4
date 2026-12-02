/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/net/net_save: where a send is held against the state last written, for network
   keys and link keys, across the counter's wrap. The keys are made up. */

#include <string.h>
#include "harness.h"
#include "net_save.h"

#define TEST_HOLD (ZB_STATE_COUNTER_BANK - NET_SAVE_COUNTER_RESERVE)
#define TEST_PLUG_IEEE 0x00124B0000000001u
#define TEST_BULB_IEEE 0x00124B0000000002u

static Zb_State s_written;
static Security_KeyState s_live;

/* Two network keys and two link keys written; live as written. */
static void testSetUp(void)
{
    memset(&s_written, 0, sizeof(s_written));
    memset(&s_live, 0, sizeof(s_live));
    s_written.keyCount = 2;
    s_written.keys[0].keySeqNumber = 0;
    s_written.keys[0].outgoingFrameCounter = 1000;
    s_written.keys[1].keySeqNumber = 1;
    s_written.keys[1].outgoingFrameCounter = 50000;
    s_written.pairCount = 2;
    s_written.pairs[0].deviceIeee = TEST_PLUG_IEEE;
    s_written.pairs[0].outgoingFrameCounter = 20;
    s_written.pairs[1].deviceIeee = TEST_BULB_IEEE;
    s_written.pairs[1].outgoingFrameCounter = 700;

    s_live.keyCount = 2;
    s_live.keySeqNumber[0] = 0;
    s_live.outgoingFrameCounter[0] = 1000;
    s_live.keySeqNumber[1] = 1;
    s_live.outgoingFrameCounter[1] = 50000;
    s_live.keyPairCount = 2;
    s_live.keyPairDeviceIeee[0] = TEST_PLUG_IEEE;
    s_live.keyPairOutgoingFrameCounter[0] = 20;
    s_live.keyPairDeviceIeee[1] = TEST_BULB_IEEE;
    s_live.keyPairOutgoingFrameCounter[1] = 700;
}

static void testHoldPoint(void)
{
    CHECK(NetSave_HoldPoint(1000) == 1000 + TEST_HOLD, "a send is held a reserve short of the bank past what was written");
    CHECK(TEST_HOLD > NET_SAVE_COUNTER_MARGIN, "past the margin a save is due at, so saves that succeed never reach it");
    CHECK(NetSave_HoldPoint(0xFFFFFFC0u) == TEST_HOLD - 0x40, "and wraps with the counter");
}

static void testNetworkKey(void)
{
    testSetUp();
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "counters as written hold nothing");

    s_live.outgoingFrameCounter[0] = NetSave_HoldPoint(1000) - 1;
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "a network key's counter one short of its hold point holds nothing");
    CHECK(NetSave_IsHeld(&s_written, &s_live, 1), "with one frame handed to the stack and not yet sent, it holds");

    s_live.outgoingFrameCounter[0] = NetSave_HoldPoint(1000);
    CHECK(NetSave_IsHeld(&s_written, &s_live, 0), "at its hold point it holds");
    s_live.outgoingFrameCounter[0] = 1000 + ZB_STATE_COUNTER_BANK + 5000;
    CHECK(NetSave_IsHeld(&s_written, &s_live, 0), "and far past it too");

    /* a save confirmed: what was written is what runs now */
    s_written.keys[0].outgoingFrameCounter = s_live.outgoingFrameCounter[0];
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "a save of the counter as it runs releases it");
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

static void testLinkKeys(void)
{
    testSetUp();
    s_live.keyPairOutgoingFrameCounter[1] = 700 + TEST_HOLD - 1;
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "a link key's counter short of its hold point holds nothing");
    s_live.keyPairOutgoingFrameCounter[1] = 700 + TEST_HOLD;
    CHECK(NetSave_IsHeld(&s_written, &s_live, 0), "at it, it holds");

    /* the same pairs, listed the other way round */
    s_live.keyPairDeviceIeee[0] = TEST_BULB_IEEE;
    s_live.keyPairOutgoingFrameCounter[0] = 700;
    s_live.keyPairDeviceIeee[1] = TEST_PLUG_IEEE;
    s_live.keyPairOutgoingFrameCounter[1] = 20 + TEST_HOLD;
    CHECK(NetSave_IsHeld(&s_written, &s_live, 0), "a link key is matched by its device, wherever it is listed");
    s_live.keyPairOutgoingFrameCounter[1] = 20 + TEST_HOLD - 1;
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "and only its own written counter counts");

    s_live.keyPairDeviceIeee[1] = 0x00124B00000000FFu;
    s_live.keyPairOutgoingFrameCounter[1] = 5000;
    CHECK(!NetSave_IsHeld(&s_written, &s_live, 0), "a link key never written is not held");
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

int main(void)
{
    testHoldPoint();
    testNetworkKey();
    testKeyBySequenceNumber();
    testLinkKeys();
    testWrap();
    return Harness_Finish("unit.net_save");
}
