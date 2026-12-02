/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/net/net_keeper, turned alone through the calls the suite gives it: the state
   loaded taken as written, the hold always armed against what was written, saves that
   fail and are written again, the hold told once a save failed, it lasted long or a
   request left held, with requests waiting or none, its end, a counter past the restart
   point, the start's jump and its refusal, and the last save before a stop. The store and the network are the suite's: the
   jobs never run, and their answers are the suite's; the network's counter is one
   network key's, which a capture and the counters both read. */

#include <string.h>
#include "harness.h"
#include "net_save.h"
#include "net_keeper.h"

#define TEST_LOADED_COUNTER 5000u

typedef struct Test
{
    NetKeeper keeper;
    NetSaved live;                  /* what a capture gives; its key's counter what the counters give */
    uint32_t nowMs;
    uint32_t submits;
    uint16_t lastTag;
    DcStatus submitStatus;
    DcStatus captureStatus;
    uint32_t holds;                 /* Net_Hold's calls */
    const NetSaved *holdWritten;
    int isHolding;                  /* requests wait, as Net says */
} Test;

static Test s_test;

static DcStatus testSubmit(void *context, uint16_t tag, StoreJob *job)
{
    (void)context;
    (void)job;
    s_test.submits++;
    s_test.lastTag = tag;
    return s_test.submitStatus;
}

static DcStatus testCapture(void *context, NetSaved *out)
{
    (void)context;
    *out = s_test.live;
    return s_test.captureStatus;
}

static void testCounters(void *context, Security_KeyState *live)
{
    (void)context;
    memset(live, 0, sizeof(*live));
    live->keyCount = 1;
    live->outgoingFrameCounter[0] = s_test.live.state.keys[0].outgoingFrameCounter;
}

/* as Net's: a state given whose hold point the counter is short of ends a hold */
static void testHold(void *context, const NetSaved *written)
{
    Security_KeyState live;

    s_test.holds++;
    s_test.holdWritten = written;
    testCounters(context, &live);

    if (!NetSave_IsHeld(&written->state, &live, 1))
        s_test.isHolding = 0;
}

static int testIsHolding(void *context)
{
    (void)context;
    return s_test.isHolding;
}

static const NetKeeperCalls s_calls = { 0, testSubmit, testCapture, testHold, testIsHolding, testCounters };

static void testInit(void)
{
    memset(&s_test, 0, sizeof(s_test));
    s_test.submitStatus = DC_OK;
    s_test.captureStatus = DC_OK;
    s_test.nowMs = 1000;
    s_test.live.channel = 15;
    s_test.live.state.version = ZB_STATE_VERSION;
    s_test.live.state.keyCount = 1;
    s_test.live.state.keys[0].outgoingFrameCounter = TEST_LOADED_COUNTER;
    NetKeeper_Init(&s_test.keeper, &s_calls, 0);
}

static void testRun(uint32_t frames)
{
    s_test.live.state.keys[0].outgoingFrameCounter += frames;
}

/* The kept network loaded, as the store's job leaves it, and started the jump and a
   bank on, at the restart point of what was loaded. */
static void testLoadAndStart(void)
{
    NetKeeper_Load(&s_test.keeper);
    s_test.keeper.loaded = s_test.live;
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_LOAD, DC_OK, s_test.nowMs) == NET_KEEPER_LOADED,
          "loaded");
    testRun(NET_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK);
    NetKeeper_Started(&s_test.keeper);
}

/* A tick at nowMs plus ms; the told bits it left. */
static uint32_t testTick(uint32_t ms)
{
    s_test.nowMs += ms;
    NetKeeper_Tick(&s_test.keeper, s_test.nowMs);
    return NetKeeper_TakeTold(&s_test.keeper);
}

/* The save asked for answered with status; the told bits it left. */
static uint32_t testSaved(DcStatus status)
{
    NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_SAVE, status, s_test.nowMs);
    return NetKeeper_TakeTold(&s_test.keeper);
}

/* Up: the first save asked at once and written. */
static void testUpAndWritten(void)
{
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    (void)testSaved(DC_OK);
}

/* A save due: the counter run past the margin, and the next capture. */
static void testSaveDue(void)
{
    testRun(NET_SAVE_COUNTER_MARGIN);
    (void)testTick(NET_SAVE_CAPTURE_MS);
}

static void testLoadedAsWritten(void)
{
    testInit();
    testLoadAndStart();
    CHECK(s_test.lastTag == NET_KEEPER_TAG_LOAD && s_test.keeper.hasWritten &&
              s_test.keeper.written.state.keys[0].outgoingFrameCounter == TEST_LOADED_COUNTER,
          "the state loaded is taken as written: a restart goes back to it");
    CHECK(NetKeeper_Loaded(&s_test.keeper)->state.keys[0].outgoingFrameCounter ==
              TEST_LOADED_COUNTER + NET_START_COUNTER_JUMP, "the network starts from it with its counter jumped");
    CHECK(s_test.holds == 1 && s_test.holdWritten == &s_test.keeper.written,
          "the network started, its hold is armed against it at once");

    testInit();
    NetKeeper_Load(&s_test.keeper);
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_LOAD, DC_ERR_NOT_FOUND, s_test.nowMs) ==
              NET_KEEPER_NOTHING_SAVED, "none kept");
    NetKeeper_Started(&s_test.keeper);
    CHECK(s_test.holds == 0, "a new network has nothing written to hold against");
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    CHECK(testSaved(DC_OK) == 0 && s_test.holds == 1 && s_test.holdWritten == &s_test.keeper.written,
          "its first save written arms its hold");
}

/* The hold is armed against each state written, never released to nothing. */
static void testAlwaysArmed(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    CHECK(s_test.submits == 2 && s_test.lastTag == NET_KEEPER_TAG_SAVE, "up: saved at once");
    CHECK(testSaved(DC_OK) == 0 && s_test.holds == 2 && s_test.holdWritten == &s_test.keeper.written &&
              s_test.keeper.written.state.keys[0].outgoingFrameCounter ==
                  TEST_LOADED_COUNTER + NET_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK,
          "written: the hold armed again against the state written, the counter jumped, nothing told");

    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED && s_test.holds == 2 &&
              s_test.holdWritten == &s_test.keeper.written &&
              s_test.keeper.written.state.keys[0].outgoingFrameCounter ==
                  TEST_LOADED_COUNTER + NET_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK,
          "a save that fails leaves the hold armed against the last written");
}

static void testFailureAfterSuccess(void)
{
    testInit();
    testLoadAndStart();
    testUpAndWritten();

    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED && s_test.keeper.stats.savesFailed == 1,
          "a save that fails after one written is told");
    (void)testTick(NET_SAVE_CAPTURE_MS);
    CHECK(s_test.keeper.save == NET_KEEPER_SAVING && testSaved(DC_ERR_IO) == 0 && s_test.keeper.stats.savesFailed == 2,
          "tried again at the next capture, and a second failure not told again");
    (void)testTick(NET_SAVE_CAPTURE_MS);
    CHECK(testSaved(DC_OK) == NET_KEEPER_TELL_SAVED_AGAIN && s_test.keeper.stats.saves == 2,
          "one written is told: saved again");
    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED, "and a failure after it told once more");
}

/* A start whose saves fail: held from the start, no request waiting, told at once; the
   stack's first frame past where the run started, the restart point of what was loaded,
   told too; a save written ends it and says so. */
static void testSuccessWhileHeld(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED, "a start's first save fails");
    CHECK(testTick(1) == NET_KEEPER_TELL_HOLDING && s_test.keeper.stats.holds == 1,
          "its counter at the restart point of what was loaded: held, told though no request waits, a save having "
          "failed, and nothing passed with no frame sent");
    s_test.isHolding = 1;
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0 && testSaved(DC_ERR_IO) == 0 && testTick(NET_SAVE_HOLD_TELL_MS) == 0 &&
              s_test.keeper.stats.holds == 1, "not again while it lasts, requests waiting or not");

    testRun(1);
    CHECK(testTick(1) == NET_KEEPER_TELL_PASSED, "the stack's own frame past it: a restart would send it again, told");
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0, "once");

    CHECK(testSaved(DC_OK) == (NET_KEEPER_TELL_SAVED_AGAIN | NET_KEEPER_TELL_SENDING) && !s_test.isHolding,
          "a save written ends the hold: saved again, and the requests go on");
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0, "nothing more to tell");

    s_test.isHolding = 1;
    testRun(NetSave_HoldPoint(0));
    (void)testTick(NET_SAVE_CAPTURE_MS);
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED && testTick(1) == NET_KEEPER_TELL_HOLDING &&
              s_test.keeper.stats.holds == 2, "a second outage is a second hold, told");
    testRun(ZB_STATE_COUNTER_BANK);
    CHECK(testTick(1) == 0, "the stack's frames past the bank, which the next start's jump covers: not passed");
    testRun(NET_START_COUNTER_JUMP);
    CHECK(testTick(1) == NET_KEEPER_TELL_PASSED, "past the jump too: its counter past the restart point told again");
}

/* A start's requests wait for its first save; told only when the store takes long. A
   store that hangs, with no request waiting, is told all the same. */
static void testHoldNotToldAtStart(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    s_test.isHolding = 1;
    testRun(1);
    CHECK(testTick(0) == 0 && testTick(NET_SAVE_HOLD_TELL_MS - 1) == 0,
          "held while the first save is written, a stack's frame past the bank: nothing told");
    CHECK(testSaved(DC_OK) == 0 && !s_test.isHolding && s_test.keeper.stats.holds == 0,
          "written within the time, the hold ends untold");

    /* the store hangs: the save is asked and never answered, no request waits */
    testRun(NetSave_HoldPoint(0));
    (void)testTick(NET_SAVE_CAPTURE_MS);
    CHECK(s_test.keeper.save == NET_KEEPER_SAVING && !s_test.isHolding, "a save asked, never answered");
    CHECK(testTick(NET_SAVE_HOLD_TELL_MS - 1) == 0, "nothing told yet");
    CHECK(testTick(1) == NET_KEEPER_TELL_HOLDING && s_test.keeper.stats.holds == 1,
          "held as long as a hold may wait untold: told, with no request waiting");
    testRun(ZB_STATE_COUNTER_BANK);
    CHECK(testTick(1) == 0, "the stack's frames past the bank, within the jump: not passed");
    testRun(NET_START_COUNTER_JUMP);
    CHECK(testTick(1) == NET_KEEPER_TELL_PASSED, "past the restart point: told");
    CHECK(testSaved(DC_OK) == 0, "the hung save written at last, the counter still too far past it: the hold goes on");
    (void)testTick(NET_SAVE_CAPTURE_MS);
    CHECK(testSaved(DC_OK) == NET_KEEPER_TELL_SENDING, "the next one ends it");
}

/* A first save that takes long: its hold told, but nothing passed until a frame goes
   out past the restart point of what was loaded, where the run started. */
static void testSlowFirstSave(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    CHECK(testTick(0) == 0 && s_test.keeper.save == NET_KEEPER_SAVING, "up: the first save asked");
    CHECK(testTick(NET_SAVE_HOLD_TELL_MS) == NET_KEEPER_TELL_HOLDING,
          "unanswered as long as a hold may wait untold: told, and the start's jump not told as passed");
    testRun(1);
    CHECK(testTick(1) == NET_KEEPER_TELL_PASSED, "a frame sent from there would be sent again by a restart: told");
    CHECK(testSaved(DC_OK) == NET_KEEPER_TELL_SENDING, "the first save written ends the hold");
}

/* The jump is the kept network's alone: a new one starts from nothing, and a kept one
   whose network key's counter has no room for the jump and the stack's bank does not
   start at all. */
static void testJumpAtStart(void)
{
    const uint32_t last = SECURITY_FRAME_COUNTER_LAST - ZB_STATE_COUNTER_BANK - NET_START_COUNTER_JUMP;

    testInit();
    s_test.live.state.keyCount = 2;
    s_test.live.state.keys[1].keySeqNumber = 1;
    s_test.live.state.keys[1].outgoingFrameCounter = 70000;
    s_test.live.state.pairCount = 1;
    s_test.live.state.pairs[0].outgoingFrameCounter = 30;
    NetKeeper_Load(&s_test.keeper);
    s_test.keeper.loaded = s_test.live;
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_LOAD, DC_OK, s_test.nowMs) == NET_KEEPER_LOADED,
          "a kept network loaded");
    CHECK(NetKeeper_Loaded(&s_test.keeper)->state.keys[0].outgoingFrameCounter ==
                  TEST_LOADED_COUNTER + NET_START_COUNTER_JUMP &&
              NetKeeper_Loaded(&s_test.keeper)->state.keys[1].outgoingFrameCounter == 70000 + NET_START_COUNTER_JUMP,
          "every network key's counter it starts from moved on by the jump");
    CHECK(NetKeeper_Loaded(&s_test.keeper)->state.pairs[0].outgoingFrameCounter == 30,
          "a link key's left to the stack's bank");
    CHECK(s_test.keeper.written.state.keys[0].outgoingFrameCounter == TEST_LOADED_COUNTER &&
              s_test.keeper.written.state.keys[1].outgoingFrameCounter == 70000,
          "what is taken as written is what the store holds, unjumped");

    testInit();
    NetKeeper_Load(&s_test.keeper);
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_LOAD, DC_ERR_NOT_FOUND, s_test.nowMs) ==
                  NET_KEEPER_NOTHING_SAVED && !s_test.keeper.hasWritten &&
              NetKeeper_Loaded(&s_test.keeper)->state.keyCount == 0,
          "none kept: a new network, formed from nothing, nothing jumped");

    testInit();
    s_test.live.state.keys[0].outgoingFrameCounter = last;
    NetKeeper_Load(&s_test.keeper);
    s_test.keeper.loaded = s_test.live;
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_LOAD, DC_OK, s_test.nowMs) == NET_KEEPER_LOADED &&
              NetKeeper_Loaded(&s_test.keeper)->state.keys[0].outgoingFrameCounter ==
                  SECURITY_FRAME_COUNTER_LAST - ZB_STATE_COUNTER_BANK,
          "the last counter with room for the jump and the bank: jumped, and started");

    testInit();
    s_test.live.state.keys[0].outgoingFrameCounter = last + 1;
    NetKeeper_Load(&s_test.keeper);
    s_test.keeper.loaded = s_test.live;
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_LOAD, DC_OK, s_test.nowMs) == NET_KEEPER_COUNTER_FULL,
          "one more: no room, the start refused");
    CHECK(NetKeeper_Loaded(&s_test.keeper)->state.keys[0].outgoingFrameCounter == last + 1,
          "and its counter not carried past the last");
}

/* A request left held before the hold was told: told then, before its confirm goes on. */
static void testHeldOut(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    s_test.isHolding = 1;
    (void)testTick(0);
    NetKeeper_HeldOut(&s_test.keeper);
    CHECK(NetKeeper_TakeTold(&s_test.keeper) == NET_KEEPER_TELL_HOLDING && s_test.keeper.stats.holds == 1,
          "a request left held, the hold untold: told now");
    NetKeeper_HeldOut(&s_test.keeper);
    CHECK(NetKeeper_TakeTold(&s_test.keeper) == 0 && testTick(NET_SAVE_HOLD_TELL_MS) == 0 &&
              s_test.keeper.stats.holds == 1, "and not again, by another or by the time");
    CHECK(testSaved(DC_OK) == NET_KEEPER_TELL_SENDING, "its end told at the save written");
}

static void testFinalFailed(void)
{
    testInit();
    testLoadAndStart();
    testUpAndWritten();
    CHECK(NetKeeper_SaveFinal(&s_test.keeper) == DC_OK && s_test.keeper.save == NET_KEEPER_FINAL_SAVING,
          "the last save asked");
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_SAVE, DC_ERR_IO, s_test.nowMs) == NET_KEEPER_FINAL_SAVED,
          "it fails: the stop goes on");
    CHECK(NetKeeper_TakeTold(&s_test.keeper) == (NET_KEEPER_TELL_SAVE_FAILED | NET_KEEPER_TELL_FINAL_FAILED),
          "told as the last save failed");
    CHECK(NetKeeper_SaveFinal(&s_test.keeper) != DC_OK && NetKeeper_TakeTold(&s_test.keeper) == 0,
          "asked again after it: nothing more");

    testInit();
    testLoadAndStart();
    testUpAndWritten();
    s_test.submitStatus = DC_ERR_NO_SPACE;
    CHECK(NetKeeper_SaveFinal(&s_test.keeper) == DC_ERR_NO_SPACE &&
              NetKeeper_TakeTold(&s_test.keeper) == NET_KEEPER_TELL_FINAL_FAILED,
          "the store refusing the last save: told, and the stop goes on");

    testInit();
    testLoadAndStart();
    testUpAndWritten();
    s_test.captureStatus = DC_ERR_STATE;
    CHECK(NetKeeper_SaveFinal(&s_test.keeper) == DC_ERR_STATE &&
              NetKeeper_TakeTold(&s_test.keeper) == NET_KEEPER_TELL_FINAL_FAILED && s_test.submits == 2,
          "the network not captured for it: told, nothing sent to the store");

    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    CHECK(NetKeeper_SaveFinal(&s_test.keeper) == DC_OK && s_test.submits == 2, "asked while a save is under way: it waits");
    CHECK(testSaved(DC_OK) == 0 && s_test.submits == 3 && s_test.keeper.save == NET_KEEPER_FINAL_SAVING,
          "that one answered, the last is sent");
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_SAVE, DC_OK, s_test.nowMs) == NET_KEEPER_FINAL_SAVED &&
              NetKeeper_TakeTold(&s_test.keeper) == 0 && s_test.keeper.save == NET_KEEPER_DONE,
          "and written, nothing told");
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0 && s_test.submits == 3, "no save after it");
}

int main(void)
{
    testLoadedAsWritten();
    testAlwaysArmed();
    testFailureAfterSuccess();
    testSuccessWhileHeld();
    testHoldNotToldAtStart();
    testSlowFirstSave();
    testJumpAtStart();
    testHeldOut();
    testFinalFailed();
    return Harness_Finish("unit.net_keeper");
}
