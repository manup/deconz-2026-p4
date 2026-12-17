/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zigbee/zigbee_db_sync, turned alone through the calls the suite gives it: the state
   loaded taken as written, saves that fail, told once, and are written again, a counter
   past the restart point told once until a save is written, watched once the first save
   is answered or late, the start's jump and its refusal, and the last save before a
   stop. The store and the network are the suite's: the jobs never run, and their
   answers are the suite's; the network's counter is one network key's, which a capture
   reads. */

#include "dc_mem.h"
#include "harness.h"
#include "zigbee_save.h"
#include "zigbee_db_sync.h"

#define TEST_LOADED_COUNTER 5000u

typedef struct Test
{
    ZigbeeDbSync dbSync;
    ZigbeeSaved live;                  /* what a capture gives */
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

static DcStatus testCapture(void *context, ZigbeeSaved *out)
{
    (void)context;
    *out = s_test.live;
    return s_test.captureStatus;
}

static const ZigbeeDbSyncCalls s_calls = { 0, testSubmit, testCapture };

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
    ZigbeeDbSync_Init(&s_test.dbSync, &s_calls, 0);
}

static void testRun(uint32_t frames)
{
    s_test.live.state.keys[0].outgoingFrameCounter += frames;
}

/* The kept network loaded, as the store's job leaves it, and started the jump and a
   bank on, at the restart point of what was loaded. */
static void testLoadAndStart(void)
{
    ZigbeeDbSync_Load(&s_test.dbSync);
    s_test.dbSync.loaded = s_test.live;
    CHECK(ZigbeeDbSync_OnJobDone(&s_test.dbSync, ZIGBEE_DB_SYNC_TAG_LOAD, DC_OK, s_test.nowMs) == ZIGBEE_DB_SYNC_LOADED,
          "loaded");
    testRun(ZIGBEE_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK);
}

/* A tick at nowMs plus ms; the told bits it left. */
static uint32_t testTick(uint32_t ms)
{
    s_test.nowMs += ms;
    ZigbeeDbSync_Tick(&s_test.dbSync, s_test.nowMs);
    return ZigbeeDbSync_TakeTold(&s_test.dbSync);
}

/* The save asked for answered with status; the told bits it left. */
static uint32_t testSaved(DcStatus status)
{
    ZigbeeDbSync_OnJobDone(&s_test.dbSync, ZIGBEE_DB_SYNC_TAG_SAVE, status, s_test.nowMs);
    return ZigbeeDbSync_TakeTold(&s_test.dbSync);
}

/* Up: the first save asked at once and written. */
static void testUpAndWritten(void)
{
    ZigbeeDbSync_SaveSoon(&s_test.dbSync);
    (void)testTick(0);
    (void)testSaved(DC_OK);
}

/* A save due: the counter run past the margin, and the next capture. */
static void testSaveDue(void)
{
    testRun(ZIGBEE_SAVE_COUNTER_MARGIN);
    (void)testTick(ZIGBEE_SAVE_CAPTURE_MS);
}

static void testLoadedAsWritten(void)
{
    testInit();
    testLoadAndStart();
    CHECK(s_test.lastTag == ZIGBEE_DB_SYNC_TAG_LOAD && s_test.dbSync.hasWritten &&
              s_test.dbSync.written.state.keys[0].outgoingFrameCounter == TEST_LOADED_COUNTER,
          "the state loaded is taken as written: a restart goes back to it");
    CHECK(ZigbeeDbSync_Loaded(&s_test.dbSync)->state.keys[0].outgoingFrameCounter ==
              TEST_LOADED_COUNTER + ZIGBEE_START_COUNTER_JUMP, "the network starts from it with its counter jumped");
    ZigbeeDbSync_SaveSoon(&s_test.dbSync);
    (void)testTick(0);
    CHECK(s_test.submits == 2 && s_test.lastTag == ZIGBEE_DB_SYNC_TAG_SAVE, "up: saved at once");
    CHECK(testSaved(DC_OK) == 0 && s_test.dbSync.stats.saves == 1 &&
              s_test.dbSync.written.state.keys[0].outgoingFrameCounter ==
                  TEST_LOADED_COUNTER + ZIGBEE_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK,
          "written: the state written now the one the run went on from, nothing told");
}

static void testFailureAfterSuccess(void)
{
    testInit();
    testLoadAndStart();
    testUpAndWritten();

    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == ZIGBEE_DB_SYNC_TELL_SAVE_FAILED && s_test.dbSync.stats.savesFailed == 1 &&
              s_test.dbSync.failedStatus == DC_ERR_IO, "a save that fails after one written is told, with its status");
    (void)testTick(ZIGBEE_SAVE_CAPTURE_MS);
    CHECK(s_test.dbSync.save == ZIGBEE_DB_SYNC_SAVING && testSaved(DC_ERR_IO) == 0 && s_test.dbSync.stats.savesFailed == 2,
          "tried again at the next capture, and a second failure not told again");
    (void)testTick(ZIGBEE_SAVE_CAPTURE_MS);
    CHECK(testSaved(DC_OK) == ZIGBEE_DB_SYNC_TELL_SAVED_AGAIN && s_test.dbSync.stats.saves == 2,
          "one written is told: saved again");
    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == ZIGBEE_DB_SYNC_TELL_SAVE_FAILED, "and a failure after it told once more");
}

/* A frame of the run's before its first save is answered is no counter passed: the run
   starts at the restart point of what was loaded. */
static void testNotPassedAtStart(void)
{
    testInit();
    testLoadAndStart();
    ZigbeeDbSync_SaveSoon(&s_test.dbSync);
    CHECK(testTick(0) == 0 && s_test.dbSync.save == ZIGBEE_DB_SYNC_SAVING, "up: the first save asked");
    testRun(100);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == 0, "frames sent while it is written: nothing told");
    CHECK(testSaved(DC_OK) == 0 && testTick(ZIGBEE_SAVE_CAPTURE_MS) == 0, "written: nothing told either");
}

/* A start whose saves fail: every frame it sends lies past where a restart comes back
   to, the restart point of what was loaded, told once until a save is written; a later
   outage is told again. */
static void testPassedFailingFromStart(void)
{
    testInit();
    testLoadAndStart();
    ZigbeeDbSync_SaveSoon(&s_test.dbSync);
    (void)testTick(0);
    CHECK(testSaved(DC_ERR_IO) == ZIGBEE_DB_SYNC_TELL_SAVE_FAILED, "a start's first save fails");
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == 0,
          "its counter at the restart point of what was loaded, no frame sent: nothing passed");
    testRun(1);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == ZIGBEE_DB_SYNC_TELL_PASSED,
          "a frame sent from there: a restart would send it again, told");
    testRun(100);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == 0, "once");

    CHECK(testSaved(DC_OK) == ZIGBEE_DB_SYNC_TELL_SAVED_AGAIN, "a save written: saved again");
    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == ZIGBEE_DB_SYNC_TELL_SAVE_FAILED, "a long outage later");
    testRun(ZIGBEE_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == ZIGBEE_DB_SYNC_TELL_PASSED,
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
    CHECK(testSaved(DC_ERR_IO) == ZIGBEE_DB_SYNC_TELL_SAVE_FAILED, "a save fails");
    testRun(ZB_STATE_COUNTER_BANK);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == 0, "frames past the bank, which the next start's jump covers: not passed");
    testRun(ZIGBEE_START_COUNTER_JUMP);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == ZIGBEE_DB_SYNC_TELL_PASSED,
          "past the jump too, a save under way: past what a restart comes back to, told");
    testRun(100);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == 0, "once");
    CHECK(testSaved(DC_ERR_IO) == 0 && testTick(ZIGBEE_SAVE_CAPTURE_MS) == 0, "not again while saves go on failing");
}

/* The store hangs: a save asked and never answered, the counter watched all the same. */
static void testPassedStoreHung(void)
{
    testInit();
    testLoadAndStart();
    testUpAndWritten();

    testRun(ZIGBEE_SAVE_COUNTER_MARGIN);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == 0 && s_test.dbSync.save == ZIGBEE_DB_SYNC_SAVING,
          "a save asked, never answered");
    testRun(ZIGBEE_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == ZIGBEE_DB_SYNC_TELL_PASSED, "the counter past the restart point: told");
}

/* A run's first save that hangs is not waited for: once it is late, the counter is
   watched as if it had failed. */
static void testHungFirstSave(void)
{
    testInit();
    testLoadAndStart();
    ZigbeeDbSync_SaveSoon(&s_test.dbSync);
    CHECK(testTick(0) == 0 && s_test.dbSync.save == ZIGBEE_DB_SYNC_SAVING, "up: the first save asked, never answered");
    testRun(1);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == 0, "a frame past where the run started, the save just out: not watched");
    CHECK(testTick(ZIGBEE_DB_SYNC_SAVE_LATE_MS - 2 * ZIGBEE_SAVE_CAPTURE_MS) == 0, "nor a capture before it is late");
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == ZIGBEE_DB_SYNC_TELL_PASSED,
          "late: watched, and the frame past what a restart comes back to told");
}

/* The jump is the kept network's alone: a new one starts from nothing, and a kept one
   whose network key's counter has no room for the jump and the stack's bank does not
   start at all. */
static void testJumpAtStart(void)
{
    const uint32_t last = SECURITY_FRAME_COUNTER_LAST - ZB_STATE_COUNTER_BANK - ZIGBEE_START_COUNTER_JUMP;

    testInit();
    s_test.live.state.keyCount = 2;
    s_test.live.state.keys[1].keySeqNumber = 1;
    s_test.live.state.keys[1].outgoingFrameCounter = 70000;
    s_test.live.state.pairCount = 1;
    s_test.live.state.pairs[0].outgoingFrameCounter = 30;
    ZigbeeDbSync_Load(&s_test.dbSync);
    s_test.dbSync.loaded = s_test.live;
    CHECK(ZigbeeDbSync_OnJobDone(&s_test.dbSync, ZIGBEE_DB_SYNC_TAG_LOAD, DC_OK, s_test.nowMs) == ZIGBEE_DB_SYNC_LOADED,
          "a kept network loaded");
    CHECK(ZigbeeDbSync_Loaded(&s_test.dbSync)->state.keys[0].outgoingFrameCounter ==
                  TEST_LOADED_COUNTER + ZIGBEE_START_COUNTER_JUMP &&
              ZigbeeDbSync_Loaded(&s_test.dbSync)->state.keys[1].outgoingFrameCounter == 70000 + ZIGBEE_START_COUNTER_JUMP,
          "every network key's counter it starts from moved on by the jump");
    CHECK(ZigbeeDbSync_Loaded(&s_test.dbSync)->state.pairs[0].outgoingFrameCounter == 30,
          "a link key's left to the stack's bank");
    CHECK(s_test.dbSync.written.state.keys[0].outgoingFrameCounter == TEST_LOADED_COUNTER &&
              s_test.dbSync.written.state.keys[1].outgoingFrameCounter == 70000,
          "what is taken as written is what the store holds, unjumped");

    testInit();
    ZigbeeDbSync_Load(&s_test.dbSync);
    CHECK(ZigbeeDbSync_OnJobDone(&s_test.dbSync, ZIGBEE_DB_SYNC_TAG_LOAD, DC_ERR_NOT_FOUND, s_test.nowMs) ==
                  ZIGBEE_DB_SYNC_NOTHING_SAVED && !s_test.dbSync.hasWritten &&
              ZigbeeDbSync_Loaded(&s_test.dbSync)->state.keyCount == 0,
          "none kept: a new network, formed from nothing, nothing jumped");

    testInit();
    s_test.live.state.keys[0].outgoingFrameCounter = last;
    ZigbeeDbSync_Load(&s_test.dbSync);
    s_test.dbSync.loaded = s_test.live;
    CHECK(ZigbeeDbSync_OnJobDone(&s_test.dbSync, ZIGBEE_DB_SYNC_TAG_LOAD, DC_OK, s_test.nowMs) == ZIGBEE_DB_SYNC_LOADED &&
              ZigbeeDbSync_Loaded(&s_test.dbSync)->state.keys[0].outgoingFrameCounter ==
                  SECURITY_FRAME_COUNTER_LAST - ZB_STATE_COUNTER_BANK,
          "the last counter with room for the jump and the bank: jumped, and started");

    testInit();
    s_test.live.state.keys[0].outgoingFrameCounter = last + 1;
    ZigbeeDbSync_Load(&s_test.dbSync);
    s_test.dbSync.loaded = s_test.live;
    CHECK(ZigbeeDbSync_OnJobDone(&s_test.dbSync, ZIGBEE_DB_SYNC_TAG_LOAD, DC_OK, s_test.nowMs) == ZIGBEE_DB_SYNC_COUNTER_FULL,
          "one more: no room, the start refused");
    CHECK(ZigbeeDbSync_Loaded(&s_test.dbSync)->state.keys[0].outgoingFrameCounter == last + 1,
          "and its counter not carried past the last");
}

static void testFinalFailed(void)
{
    testInit();
    testLoadAndStart();
    testUpAndWritten();
    CHECK(ZigbeeDbSync_SaveFinal(&s_test.dbSync) == DC_OK && s_test.dbSync.save == ZIGBEE_DB_SYNC_FINAL_SAVING,
          "the last save asked");
    CHECK(ZigbeeDbSync_OnJobDone(&s_test.dbSync, ZIGBEE_DB_SYNC_TAG_SAVE, DC_ERR_IO, s_test.nowMs) == ZIGBEE_DB_SYNC_FINAL_SAVED,
          "it fails: the stop goes on");
    CHECK(ZigbeeDbSync_TakeTold(&s_test.dbSync) == ZIGBEE_DB_SYNC_TELL_FINAL_FAILED,
          "told as the last save failed, not as one tried again");
    CHECK(ZigbeeDbSync_SaveFinal(&s_test.dbSync) != DC_OK && ZigbeeDbSync_TakeTold(&s_test.dbSync) == 0,
          "asked again after it: nothing more");

    testInit();
    testLoadAndStart();
    testUpAndWritten();
    s_test.submitStatus = DC_ERR_NO_SPACE;
    CHECK(ZigbeeDbSync_SaveFinal(&s_test.dbSync) == DC_ERR_NO_SPACE &&
              ZigbeeDbSync_TakeTold(&s_test.dbSync) == ZIGBEE_DB_SYNC_TELL_FINAL_FAILED,
          "the store refusing the last save: told, and the stop goes on");

    testInit();
    testLoadAndStart();
    testUpAndWritten();
    s_test.captureStatus = DC_ERR_STATE;
    CHECK(ZigbeeDbSync_SaveFinal(&s_test.dbSync) == DC_ERR_STATE &&
              ZigbeeDbSync_TakeTold(&s_test.dbSync) == ZIGBEE_DB_SYNC_TELL_FINAL_FAILED && s_test.submits == 2,
          "the network not captured for it: told, nothing sent to the store");

    testInit();
    testLoadAndStart();
    ZigbeeDbSync_SaveSoon(&s_test.dbSync);
    (void)testTick(0);
    CHECK(ZigbeeDbSync_SaveFinal(&s_test.dbSync) == DC_OK && s_test.submits == 2,
          "asked while a save is under way: it waits");
    CHECK(testSaved(DC_OK) == 0 && s_test.submits == 3 && s_test.dbSync.save == ZIGBEE_DB_SYNC_FINAL_SAVING,
          "that one answered, the last is sent");
    CHECK(ZigbeeDbSync_OnJobDone(&s_test.dbSync, ZIGBEE_DB_SYNC_TAG_SAVE, DC_OK, s_test.nowMs) == ZIGBEE_DB_SYNC_FINAL_SAVED &&
              ZigbeeDbSync_TakeTold(&s_test.dbSync) == 0 && s_test.dbSync.save == ZIGBEE_DB_SYNC_DONE,
          "and written, nothing told");
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == 0 && s_test.submits == 3, "no save after it");
}

/* A second start in one process: its load begins a run afresh, whatever the first left. */
static void testSecondRun(void)
{
    testInit();
    testLoadAndStart();
    ZigbeeDbSync_SaveSoon(&s_test.dbSync);
    (void)testTick(0);
    CHECK(testSaved(DC_ERR_IO) == ZIGBEE_DB_SYNC_TELL_SAVE_FAILED, "the first run's saves fail");
    testRun(1);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == ZIGBEE_DB_SYNC_TELL_PASSED, "its counter told passed");
    (void)testTick(ZIGBEE_SAVE_CAPTURE_MS);
    CHECK(ZigbeeDbSync_SaveFinal(&s_test.dbSync) == DC_OK && s_test.dbSync.save == ZIGBEE_DB_SYNC_SAVING_THEN_FINAL,
          "stopped while a save is under way");

    testLoadAndStart();
    CHECK(s_test.dbSync.save == ZIGBEE_DB_SYNC_IDLE && !s_test.dbSync.isFailing && !s_test.dbSync.isPassedTold &&
              !s_test.dbSync.isWatching, "loaded again: no save under way, nothing failing, told or watched");
    ZigbeeDbSync_SaveSoon(&s_test.dbSync);
    CHECK(testTick(0) == 0 && s_test.dbSync.save == ZIGBEE_DB_SYNC_SAVING, "up: its first save asked at once");
    testRun(1);
    CHECK(testTick(ZIGBEE_SAVE_CAPTURE_MS) == 0, "a frame before it is answered: not watched");
    CHECK(testSaved(DC_ERR_IO) == ZIGBEE_DB_SYNC_TELL_SAVE_FAILED, "and its first failure told as the run's first");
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
    return Harness_Finish("unit.zigbee_db_sync");
}
