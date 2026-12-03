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
   loaded taken as written, saves that fail, told once, and are written again, a counter
   past the restart point told once until a save is written, watched once the first save
   is answered or late, the start's jump and its refusal, and the last save before a
   stop. The store and the network are the suite's: the jobs never run, and their
   answers are the suite's; the network's counter is one network key's, which a capture
   reads. */

#include "dc_mem.h"
#include "harness.h"
#include "net_save.h"
#include "net_keeper.h"

#define TEST_LOADED_COUNTER 5000u

typedef struct Test
{
    NetKeeper keeper;
    NetSaved live;                  /* what a capture gives */
    uint32_t nowMs;
    uint32_t submits;
    uint16_t lastTag;
    DcStatus submitStatus;
    DcStatus captureStatus;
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

static const NetKeeperCalls s_calls = { 0, testSubmit, testCapture };

static void testInit(void)
{
    Dc_memset(&s_test, 0, sizeof(s_test));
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
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    CHECK(s_test.submits == 2 && s_test.lastTag == NET_KEEPER_TAG_SAVE, "up: saved at once");
    CHECK(testSaved(DC_OK) == 0 && s_test.keeper.stats.saves == 1 &&
              s_test.keeper.written.state.keys[0].outgoingFrameCounter ==
                  TEST_LOADED_COUNTER + NET_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK,
          "written: the state written now the one the run went on from, nothing told");
}

static void testFailureAfterSuccess(void)
{
    testInit();
    testLoadAndStart();
    testUpAndWritten();

    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED && s_test.keeper.stats.savesFailed == 1 &&
              s_test.keeper.failedStatus == DC_ERR_IO, "a save that fails after one written is told, with its status");
    (void)testTick(NET_SAVE_CAPTURE_MS);
    CHECK(s_test.keeper.save == NET_KEEPER_SAVING && testSaved(DC_ERR_IO) == 0 && s_test.keeper.stats.savesFailed == 2,
          "tried again at the next capture, and a second failure not told again");
    (void)testTick(NET_SAVE_CAPTURE_MS);
    CHECK(testSaved(DC_OK) == NET_KEEPER_TELL_SAVED_AGAIN && s_test.keeper.stats.saves == 2,
          "one written is told: saved again");
    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED, "and a failure after it told once more");
}

/* A frame of the run's before its first save is answered is no counter passed: the run
   starts at the restart point of what was loaded. */
static void testNotPassedAtStart(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    CHECK(testTick(0) == 0 && s_test.keeper.save == NET_KEEPER_SAVING, "up: the first save asked");
    testRun(100);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0, "frames sent while it is written: nothing told");
    CHECK(testSaved(DC_OK) == 0 && testTick(NET_SAVE_CAPTURE_MS) == 0, "written: nothing told either");
}

/* A start whose saves fail: every frame it sends lies past where a restart comes back
   to, the restart point of what was loaded, told once until a save is written; a later
   outage is told again. */
static void testPassedFailingFromStart(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED, "a start's first save fails");
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0,
          "its counter at the restart point of what was loaded, no frame sent: nothing passed");
    testRun(1);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == NET_KEEPER_TELL_PASSED,
          "a frame sent from there: a restart would send it again, told");
    testRun(100);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0, "once");

    CHECK(testSaved(DC_OK) == NET_KEEPER_TELL_SAVED_AGAIN, "a save written: saved again");
    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED, "a long outage later");
    testRun(NET_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == NET_KEEPER_TELL_PASSED,
          "past the restart point of the save written: told again, the start's brief failure using nothing up");
}

/* Saves fail in a run that wrote some: the counter told passed only beyond the jump and
   the bank past what was written, once in the outage, whatever comes after. */
static void testPassedInOutage(void)
{
    testInit();
    testLoadAndStart();
    testUpAndWritten();

    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED, "a save fails");
    testRun(ZB_STATE_COUNTER_BANK);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0, "frames past the bank, which the next start's jump covers: not passed");
    testRun(NET_START_COUNTER_JUMP);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == NET_KEEPER_TELL_PASSED,
          "past the jump too, a save under way: past what a restart comes back to, told");
    testRun(100);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0, "once");
    CHECK(testSaved(DC_ERR_IO) == 0 && testTick(NET_SAVE_CAPTURE_MS) == 0, "not again while saves go on failing");
}

/* The store hangs: a save asked and never answered, the counter watched all the same. */
static void testPassedStoreHung(void)
{
    testInit();
    testLoadAndStart();
    testUpAndWritten();

    testRun(NET_SAVE_COUNTER_MARGIN);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0 && s_test.keeper.save == NET_KEEPER_SAVING, "a save asked, never answered");
    testRun(NET_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == NET_KEEPER_TELL_PASSED, "the counter past the restart point: told");
}

/* A run's first save that hangs is not waited for: once it is late, the counter is
   watched as if it had failed. */
static void testHungFirstSave(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    CHECK(testTick(0) == 0 && s_test.keeper.save == NET_KEEPER_SAVING, "up: the first save asked, never answered");
    testRun(1);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0, "a frame past where the run started, the save just out: not watched");
    CHECK(testTick(NET_KEEPER_SAVE_LATE_MS - 2 * NET_SAVE_CAPTURE_MS) == 0, "nor a capture before it is late");
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == NET_KEEPER_TELL_PASSED,
          "late: watched, and the frame past what a restart comes back to told");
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

static void testFinalFailed(void)
{
    testInit();
    testLoadAndStart();
    testUpAndWritten();
    CHECK(NetKeeper_SaveFinal(&s_test.keeper) == DC_OK && s_test.keeper.save == NET_KEEPER_FINAL_SAVING,
          "the last save asked");
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_SAVE, DC_ERR_IO, s_test.nowMs) == NET_KEEPER_FINAL_SAVED,
          "it fails: the stop goes on");
    CHECK(NetKeeper_TakeTold(&s_test.keeper) == NET_KEEPER_TELL_FINAL_FAILED,
          "told as the last save failed, not as one tried again");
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

/* A second start in one process: its load begins a run afresh, whatever the first left. */
static void testSecondRun(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED, "the first run's saves fail");
    testRun(1);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == NET_KEEPER_TELL_PASSED, "its counter told passed");
    (void)testTick(NET_SAVE_CAPTURE_MS);
    CHECK(NetKeeper_SaveFinal(&s_test.keeper) == DC_OK && s_test.keeper.save == NET_KEEPER_SAVING_THEN_FINAL,
          "stopped while a save is under way");

    testLoadAndStart();
    CHECK(s_test.keeper.save == NET_KEEPER_IDLE && !s_test.keeper.isFailing && !s_test.keeper.isPassedTold &&
              !s_test.keeper.isWatching, "loaded again: no save under way, nothing failing, told or watched");
    NetKeeper_SaveSoon(&s_test.keeper);
    CHECK(testTick(0) == 0 && s_test.keeper.save == NET_KEEPER_SAVING, "up: its first save asked at once");
    testRun(1);
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0, "a frame before it is answered: not watched");
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED, "and its first failure told as the run's first");
}

int main(void)
{
    testLoadedAsWritten();
    testFailureAfterSuccess();
    testNotPassedAtStart();
    testPassedFailingFromStart();
    testPassedInOutage();
    testPassedStoreHung();
    testHungFirstSave();
    testJumpAtStart();
    testFinalFailed();
    testSecondRun();
    return Harness_Finish("unit.net_keeper");
}
