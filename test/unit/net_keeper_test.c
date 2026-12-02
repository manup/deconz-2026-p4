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
   fail and are written again, the hold told once a save failed or it lasted long, its
   end, a counter past the bank, and the last save before a stop. The store and the
   network are the suite's: the jobs never run, and their answers are the suite's. */

#include <string.h>
#include "harness.h"
#include "net_save.h"
#include "net_keeper.h"

typedef struct Test
{
    NetKeeper keeper;
    NetSaved live;                  /* what a capture gives */
    uint32_t nowMs;
    uint32_t submits;
    uint16_t lastTag;
    DcStatus submitStatus;
    uint32_t holds;                 /* Net_Hold's calls */
    const NetSaved *holdWritten;
    int isHolding;
    int isReleasedBySave;           /* a hold called with a state ends a hold, as Net's does when short of it */
    int hasPassed;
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
    return DC_OK;
}

static void testHold(void *context, const NetSaved *written)
{
    (void)context;
    s_test.holds++;
    s_test.holdWritten = written;

    if (s_test.isReleasedBySave)
        s_test.isHolding = 0;
}

static int testIsHolding(void *context)
{
    (void)context;
    return s_test.isHolding;
}

static int testHasPassed(void *context)
{
    (void)context;
    return s_test.hasPassed;
}

static const NetKeeperCalls s_calls = { 0, testSubmit, testCapture, testHold, testIsHolding, testHasPassed };

static void testInit(void)
{
    memset(&s_test, 0, sizeof(s_test));
    s_test.submitStatus = DC_OK;
    s_test.isReleasedBySave = 1;
    s_test.nowMs = 1000;
    s_test.live.channel = 15;
    s_test.live.state.version = ZB_STATE_VERSION;
    s_test.live.state.keyCount = 1;
    s_test.live.state.keys[0].outgoingFrameCounter = 5000;
    NetKeeper_Init(&s_test.keeper, &s_calls, 0);
}

/* The kept network loaded, as the store's job leaves it, and started. */
static void testLoadAndStart(void)
{
    NetKeeper_Load(&s_test.keeper);
    s_test.keeper.loaded = s_test.live;
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_LOAD, DC_OK, s_test.nowMs) == NET_KEEPER_LOADED,
          "loaded");
    /* a restore moves the counter on by the bank */
    s_test.live.state.keys[0].outgoingFrameCounter += ZB_STATE_COUNTER_BANK;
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

/* A save due: the counter run past the margin, and the next capture. */
static void testSaveDue(void)
{
    s_test.live.state.keys[0].outgoingFrameCounter += NET_SAVE_COUNTER_MARGIN;
    (void)testTick(NET_SAVE_CAPTURE_MS);
}

static void testLoadedAsWritten(void)
{
    testInit();
    testLoadAndStart();
    CHECK(s_test.lastTag == NET_KEEPER_TAG_LOAD && s_test.keeper.hasWritten &&
              s_test.keeper.written.state.keys[0].outgoingFrameCounter == 5000,
          "the state loaded is taken as written: a restart goes back to it");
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
              s_test.keeper.written.state.keys[0].outgoingFrameCounter == 5000 + ZB_STATE_COUNTER_BANK,
          "written: the hold armed again against the state written, nothing told");

    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED && s_test.holds == 2 &&
              s_test.holdWritten == &s_test.keeper.written &&
              s_test.keeper.written.state.keys[0].outgoingFrameCounter == 5000 + ZB_STATE_COUNTER_BANK,
          "a save that fails leaves the hold armed against the last written");
}

static void testFailureAfterSuccess(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    (void)testSaved(DC_OK);

    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED && s_test.keeper.stats.savesFailed == 1,
          "a save that fails after one written is told");
    (void)testTick(NET_SAVE_CAPTURE_MS);
    CHECK(s_test.keeper.isSaving && testSaved(DC_ERR_IO) == 0 && s_test.keeper.stats.savesFailed == 2,
          "tried again at the next capture, and a second failure not told again");
    (void)testTick(NET_SAVE_CAPTURE_MS);
    CHECK(testSaved(DC_OK) == NET_KEEPER_TELL_SAVED_AGAIN && s_test.keeper.stats.saves == 2,
          "one written is told: saved again");
    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED, "and a failure after it told once more");
}

/* Requests held while saves fail: told once, at once; a save written ends it and says so. */
static void testSuccessWhileHeld(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    s_test.isHolding = 1;
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED, "a start's first save fails");
    CHECK(testTick(1) == NET_KEEPER_TELL_HOLDING && s_test.keeper.stats.holds == 1,
          "its requests held from the start: told at the next tick, a save having failed");
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0 && testSaved(DC_ERR_IO) == 0 && testTick(NET_SAVE_HOLD_TELL_MS) == 0 &&
              s_test.keeper.stats.holds == 1, "not again while it lasts");

    s_test.hasPassed = 1;
    CHECK(testTick(1) == NET_KEEPER_TELL_PASSED, "the stack's own frames past the bank: told");
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0, "once");

    CHECK(testSaved(DC_OK) == (NET_KEEPER_TELL_SAVED_AGAIN | NET_KEEPER_TELL_SENDING) && !s_test.isHolding,
          "a save written ends the hold: saved again, and the requests go on");
    s_test.hasPassed = 0;
    CHECK(testTick(NET_SAVE_CAPTURE_MS) == 0, "nothing more to tell");

    s_test.isHolding = 1;
    testSaveDue();
    CHECK(testSaved(DC_ERR_IO) == NET_KEEPER_TELL_SAVE_FAILED && testTick(1) == NET_KEEPER_TELL_HOLDING &&
              s_test.keeper.stats.holds == 2, "a second outage is a second hold, told");
    s_test.hasPassed = 1;
    CHECK(testTick(1) == NET_KEEPER_TELL_PASSED, "and its counter past the bank told again");
}

/* A start's requests wait for its first save; told only when the store takes long. */
static void testHoldNotToldAtStart(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    s_test.isHolding = 1;
    s_test.hasPassed = 1;
    CHECK(testTick(0) == 0 && testTick(NET_SAVE_HOLD_TELL_MS - 1) == 0,
          "held while the first save is written, the counter past the bank: nothing told");
    CHECK(testSaved(DC_OK) == 0 && !s_test.isHolding && s_test.keeper.stats.holds == 0,
          "written within the time, the hold ends untold");

    s_test.isReleasedBySave = 0;
    s_test.isHolding = 1;
    testSaveDue();
    CHECK(testTick(NET_SAVE_HOLD_TELL_MS - 1) == 0, "a store that answers nothing: nothing told yet");
    CHECK(testTick(1) == (NET_KEEPER_TELL_HOLDING | NET_KEEPER_TELL_PASSED) && s_test.keeper.stats.holds == 1,
          "held as long as a hold may wait untold: told, and the counter past the bank with it");
    CHECK(testSaved(DC_OK) == 0, "a save written whose state the counter is still too far past: the hold goes on");
    s_test.isReleasedBySave = 1;
    testSaveDue();
    CHECK(testSaved(DC_OK) == NET_KEEPER_TELL_SENDING, "the next one ends it");
}

static void testFinalFailed(void)
{
    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    (void)testSaved(DC_OK);
    CHECK(NetKeeper_SaveFinal(&s_test.keeper) == DC_OK && s_test.keeper.isSaving, "the last save asked");
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_SAVE, DC_ERR_IO, s_test.nowMs) == NET_KEEPER_FINAL_SAVED,
          "it fails: the stop goes on");
    CHECK(NetKeeper_TakeTold(&s_test.keeper) == (NET_KEEPER_TELL_SAVE_FAILED | NET_KEEPER_TELL_FINAL_FAILED),
          "told as the last save failed");

    testInit();
    testLoadAndStart();
    NetKeeper_SaveSoon(&s_test.keeper);
    (void)testTick(0);
    CHECK(NetKeeper_SaveFinal(&s_test.keeper) == DC_OK && s_test.submits == 2, "asked while a save is under way: it waits");
    CHECK(testSaved(DC_OK) == 0 && s_test.submits == 3, "that one answered, the last is sent");
    CHECK(NetKeeper_OnJobDone(&s_test.keeper, NET_KEEPER_TAG_SAVE, DC_OK, s_test.nowMs) == NET_KEEPER_FINAL_SAVED &&
              NetKeeper_TakeTold(&s_test.keeper) == 0, "and written, nothing told");
}

int main(void)
{
    testLoadedAsWritten();
    testAlwaysArmed();
    testFailureAfterSuccess();
    testSuccessWhileHeld();
    testHoldNotToldAtStart();
    testFinalFailed();
    return Harness_Finish("unit.net_keeper");
}
