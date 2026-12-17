/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zigbee/zigbee_save: when a network key's counter captured passed what a restart from
   the state last written comes back to, keys matched by sequence number; a start's
   jump, and its refusal near the last counter. The keys are made up. */

#include "dc_mem.h"
#include "harness.h"
#include "zigbee_save.h"

#define TEST_PLUG_IEEE 0x00124B0000000001u

static Zb_State s_written;
static Zb_State s_now;

/* Two network keys and a link key written; now as written. */
static void testSetUp(void)
{
    Dc_memset(&s_written, 0, sizeof(s_written));
    Dc_memset(&s_now, 0, sizeof(s_now));
    s_written.keyCount = 2;
    s_written.keys[0].keySeqNumber = 0;
    s_written.keys[0].outgoingFrameCounter = 1000;
    s_written.keys[1].keySeqNumber = 1;
    s_written.keys[1].outgoingFrameCounter = 50000;
    s_written.pairCount = 1;
    s_written.pairs[0].deviceIeee = TEST_PLUG_IEEE;
    s_written.pairs[0].outgoingFrameCounter = 20;
    s_now = s_written;
}

static void testKeyBySequenceNumber(void)
{
    testSetUp();
    s_now.keyCount = 1;
    s_now.keys[0].keySeqNumber = 1;
    s_now.keys[0].outgoingFrameCounter = ZigbeeSave_RestartPoint(1000) + 1;
    CHECK(!ZigbeeSave_HasPassed(&s_written, &s_now),
          "a key is judged against its own sequence number's counter, not its index's");
    s_now.keys[0].outgoingFrameCounter = ZigbeeSave_RestartPoint(50000) + 1;
    CHECK(ZigbeeSave_HasPassed(&s_written, &s_now), "and past that one's restart point it passed");

    s_now.keys[0].keySeqNumber = 7;
    CHECK(!ZigbeeSave_HasPassed(&s_written, &s_now), "a key never written has not: a restart does not bring it back");
}

/* A link key's counter, which a joiner's key exchange moves, is the stack's bank's alone. */
static void testLinkKeysNotPassed(void)
{
    testSetUp();
    s_now.pairs[0].outgoingFrameCounter = ZigbeeSave_RestartPoint(20) + 100;
    CHECK(!ZigbeeSave_HasPassed(&s_written, &s_now), "a link key's counter far past is not told as passed");
}

/* A restart comes back at the jump and the bank past what was written; once a frame
   went out at it, one would be sent again. */
static void testPassed(void)
{
    testSetUp();
    CHECK(ZigbeeSave_RestartPoint(1000) == 1000 + ZIGBEE_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK,
          "a restart comes back the jump and the bank past what was written");
    s_now.keys[0].outgoingFrameCounter = 1000 + ZB_STATE_COUNTER_BANK + 1;
    CHECK(!ZigbeeSave_HasPassed(&s_written, &s_now), "a frame past the bank alone, the jump covers it: not passed");
    s_now.keys[0].outgoingFrameCounter = 900;
    CHECK(!ZigbeeSave_HasPassed(&s_written, &s_now), "a counter behind what was written is not read as far past it");
    s_now.keys[0].outgoingFrameCounter = ZigbeeSave_RestartPoint(1000);
    CHECK(!ZigbeeSave_HasPassed(&s_written, &s_now), "a counter at the restart point, as a start leaves it: not passed");
    s_now.keys[0].outgoingFrameCounter = ZigbeeSave_RestartPoint(1000) + 1;
    CHECK(ZigbeeSave_HasPassed(&s_written, &s_now), "one frame sent from there: passed");

}

/* Every start of a kept network moves its network keys' counters on by the jump, or
   refuses where the stack would refuse to carry the bank past the last counter. */
static void testJump(void)
{
    static Zb_State kept;
    const uint32_t last = SECURITY_FRAME_COUNTER_LAST - ZB_STATE_COUNTER_BANK - ZIGBEE_START_COUNTER_JUMP;

    testSetUp();
    kept = s_written;
    CHECK(ZigbeeSave_Jump(&kept) == DC_OK && kept.keys[0].outgoingFrameCounter == 1000 + ZIGBEE_START_COUNTER_JUMP &&
              kept.keys[1].outgoingFrameCounter == 50000 + ZIGBEE_START_COUNTER_JUMP,
          "every network key's counter moved on by the jump");
    CHECK(kept.pairs[0].outgoingFrameCounter == 20, "a link key's left to the stack's bank");

    kept = s_written;
    kept.keys[1].outgoingFrameCounter = last;
    CHECK(ZigbeeSave_Jump(&kept) == DC_OK && kept.keys[1].outgoingFrameCounter == SECURITY_FRAME_COUNTER_LAST -
                                                                                   ZB_STATE_COUNTER_BANK,
          "the last counter the stack still banks is taken to just where it may");

    kept = s_written;
    kept.keys[1].outgoingFrameCounter = last + 1;
    CHECK(ZigbeeSave_Jump(&kept) == DC_ERR_NO_SPACE, "one more has no room: refused, never carried past the last");
    CHECK(kept.keys[0].outgoingFrameCounter == 1000 && kept.keys[1].outgoingFrameCounter == last + 1,
          "and no key is moved, the first one neither");

    kept = s_written;
    kept.keys[0].outgoingFrameCounter = SECURITY_FRAME_COUNTER_LAST;
    CHECK(ZigbeeSave_Jump(&kept) == DC_ERR_NO_SPACE && kept.keys[0].outgoingFrameCounter == SECURITY_FRAME_COUNTER_LAST,
          "nor the last counter itself");
}

int main(void)
{
    testKeyBySequenceNumber();
    testLinkKeysNotPassed();
    testPassed();
    testJump();
    return Harness_Finish("unit.zigbee_save");
}
