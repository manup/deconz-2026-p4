/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core: the Core driven without threads, its clock set by hand and its sink the suite's.
   A joined device is sent ZDP_NODE_DESC_REQ through CoreSink.send; zll.db's load goes out through
   CoreSink.submit, its answer restores the core, a refused one restores it without zll.db, the
   alarm system as ALARM_START_NO_DB; a group made through the core's write sink is submitted by Core_SaveNext;
   permit join is refused while the network is lost; a delete is told through
   CoreSink.deviceDeleting and CoreSink.forgetLinkKey; a pin out of range refused; a client's arm
   with a code the system lacks is told through CoreSink.alarmRefused; the flush at the stop ends once the last save is answered. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "zdp_spec.h"
#include "core.h"
#include "core_daylight.h"

#define TEST_COORDINATOR 0x00212EFFFF00C5FFu
#define TEST_PLUG 0x00124B0001A2B3C4u
#define TEST_JOBS_MAX 8

static struct
{
    Core core;
    uint32_t sent;
    ZigbeeApsDataRequest lastSent;
    uint32_t submits;
    uint16_t tags[TEST_JOBS_MAX];   /* each job's tag, in submit order */
    int isRefusing;                 /* testSubmit returns DC_ERR_NO_SPACE */
    uint32_t deleting;
    uint64_t forgotten;
    AlarmRefusal alarmRefusal;
} s_test;

static DcStatus testSend(void *context, const ZigbeeApsDataRequest *request)
{
    (void)context;
    s_test.sent++;
    s_test.lastSent = *request;
    return DC_OK;
}

static DcStatus testPermitJoin(void *context, uint8_t seconds)
{
    (void)context;
    (void)seconds;
    return DC_OK;
}

static void testForget(void *context, uint64_t ieee)
{
    (void)context;
    s_test.forgotten = ieee;
}

static DcStatus testSubmit(void *context, uint16_t tag, StoreJob *job)
{
    (void)context;
    (void)job;

    if (s_test.isRefusing)
        return DC_ERR_NO_SPACE;

    if (s_test.submits < TEST_JOBS_MAX)
        s_test.tags[s_test.submits] = tag;

    s_test.submits++;
    return DC_OK;
}

static uint32_t testRandom(void *context)
{
    (void)context;
    return 4;
}

static DcStatus testOffset(void *context, int64_t utcS, int32_t *offsetS)
{
    (void)context;
    (void)utcS;
    *offsetS = 0;
    return DC_OK;
}

static uint32_t testHash(void *context, DcStr code, char *out, uint32_t cap)
{
    (void)context;
    (void)code;
    (void)out;
    (void)cap;
    return 0;
}

static int testVerify(void *context, DcStr hash, DcStr code)
{
    (void)context;
    (void)hash;
    (void)code;
    return 0;
}

static void testModelEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static void testDeviceEvent(void *context, const DeviceEvent *event)
{
    (void)context;
    (void)event;
}

static void testZclServerEvent(void *context, const ZclServerEvent *event)
{
    (void)context;
    (void)event;
}

static void testAlarmChanged(void *context, uint8_t parts)
{
    (void)context;
    (void)parts;
}

static void testDeleting(void *context, const ModelDevice *device)
{
    (void)context;
    (void)device;
    s_test.deleting++;
}

static void testNodeDeleting(void *context, uint64_t ieee)
{
    (void)context;
    (void)ieee;
    s_test.deleting++;
}

static void testTellAlarmRefused(void *context, AlarmRefusal refusal)
{
    (void)context;
    s_test.alarmRefusal = refusal;
}

static void testKeypadArmRefused(void *context, uint8_t armNotification)
{
    (void)context;
    (void)armNotification;
}

static void testClock(uint32_t monotonicMs)
{
    CoreClock clock;

    clock.monotonicMs = monotonicMs;
    clock.wallMs = 1795764000000u + monotonicMs;
    Core_SetClock(&s_test.core, &clock);
}

static void testNetwork(ZigbeeState state)
{
    ZigbeeInfo info;

    Dc_memset(&info, 0, sizeof(info));
    info.state = state;
    info.ieee = TEST_COORDINATOR;
    info.capacity = 8;
    Core_OnState(&s_test.core, &info);
}

static void testInit(void)
{
    CoreSink sink = { .apsDataRequest = testSend,
                      .permitJoin = testPermitJoin,
                      .forgetLinkKey = testForget,
                      .submit = testSubmit,
                      .random = testRandom,
                      .utcOffset = testOffset,
                      .alarmCodeHash = testHash,
                      .alarmCodeVerify = testVerify,
                      .modelEvent = testModelEvent,
                      .deviceEvent = testDeviceEvent,
                      .zclServerEvent = testZclServerEvent,
                      .alarmChanged = testAlarmChanged,
                      .alarmRefused = testTellAlarmRefused,
                      .keypadArmRefused = testKeypadArmRefused,
                      .deviceDeleting = testDeleting,
                      .nodeDeleting = testNodeDeleting,
                      .context = 0 };
    CoreSetup setup = { .atoms = Harness_Atoms() };

    Dc_memset(&s_test, 0, sizeof(s_test));
    Core_Init(&s_test.core, &sink, &setup);
    testClock(1000);
    testNetwork(ZIGBEE_STATE_UP);
}

/* the load submitted and answered DC_OK with nothing in it; submits reset to 0 */
static void testLoaded(void)
{
    CoreDbSyncLoadReport report;

    (void)Core_Load(&s_test.core, &report);
    (void)Core_OnJobDone(&s_test.core, CORE_DB_SYNC_TAG_LOAD, DC_OK, &report);
    s_test.submits = 0;
}

static void testJoin(void)
{
    ZigbeeDeviceAnnce joined;

    joined.ieee = TEST_PLUG;
    joined.networkAddress = 0x1234;
    joined.capability = 0x8e;
    Core_OnDeviceAnnce(&s_test.core, &joined);
}

static void testJoinAsks(void)
{
    uint32_t atMs;

    testInit();
    testJoin();
    Core_Turn(&s_test.core);
    CHECK(s_test.sent >= 1 && s_test.lastSent.dstAddress == 0x1234 && s_test.lastSent.profileId == 0x0000 &&
              s_test.lastSent.clusterId == ZDP_NODE_DESC_REQ,
          "a joined device is sent ZDP_NODE_DESC_REQ through CoreSink.send");
    CHECK(Core_NextDeadline(&s_test.core, &atMs) && (int32_t)(atMs - 1000u) > 0,
          "the core's next deadline is after the clock set, 1000 ms");
}

static void testLoadAndDaylight(void)
{
    CoreDbSyncLoadReport report;

    testInit();
    CHECK(Core_Load(&s_test.core, &report) == DC_OK && s_test.submits == 1 && s_test.tags[0] == CORE_DB_SYNC_TAG_LOAD,
          "Core_Load submits the load job through CoreSink.submit");
    CHECK(!s_test.core.isRestored, "nothing restored before its answer");
    CHECK(Core_OnJobDone(&s_test.core, CORE_DB_SYNC_TAG_LOAD, DC_OK, &report) == CORE_DB_SYNC_ANSWER_LOADED &&
              s_test.core.isRestored && s_test.core.alarm.isStarted && report.load == CORE_DB_SYNC_LOAD_LOADED,
          "its answer restores the core and starts the alarm system");
    CHECK(s_test.core.daylight.turnAtMs == 1000u, "the Daylight sensor's first turn due at the restore");
    Core_Turn(&s_test.core);
    CHECK(s_test.core.daylight.turnAtMs == 1000u + CORE_DAYLIGHT_TURN_INTERVAL_MS,
          "after a turn the Daylight sensor's next deadline is CORE_DAYLIGHT_TURN_INTERVAL_MS from the clock set");
}

static void testLoadRefused(void)
{
    CoreDbSyncLoadReport report;

    testInit();
    s_test.isRefusing = 1;
    CHECK(Core_Load(&s_test.core, &report) == DC_ERR_NO_SPACE, "a load job the store refuses: its refusal returned");
    CHECK(s_test.core.isRestored && s_test.core.alarm.isStarted && report.alarmStart == ALARM_START_NO_DB,
          "and the core restored at once without zll.db, the alarm system started as ALARM_START_NO_DB");
}

static void testWriteThenSave(void)
{
    const ApiWriteSink *sink;
    uint16_t address;
    uint32_t i;

    testInit();
    testLoaded();
    sink = Core_ApiWriteInputs(&s_test.core)->sink;
    address = sink->makeGroup(sink->context, DC_STR("Bath"), DC_STR("Room"), DC_STR("Bathroom"), DC_STR(""));
    CHECK(address != 0 && ModelGroups_Of(&s_test.core.model.groups, address),
          "a group made through the core's write sink, its context the core");
    (void)Core_SaveNext(&s_test.core);

    /* the new alarm system's rows are submitted first */
    for (i = 0; i < TEST_JOBS_MAX && s_test.core.dbSync.saveRow.kind != CORE_DB_SYNC_ROW_GROUP; i++)
    {
        (void)Core_OnJobDone(&s_test.core, CORE_DB_SYNC_TAG_SAVE, DC_OK, 0);
        (void)Core_SaveNext(&s_test.core);
    }

    CHECK(s_test.core.dbSync.saveRow.kind == CORE_DB_SYNC_ROW_GROUP && s_test.tags[0] == CORE_DB_SYNC_TAG_SAVE,
          "Core_SaveNext submits the group's row, after the alarm system's");
    Core_Flush(&s_test.core);
    CHECK(!Core_IsFlushed(&s_test.core), "after Core_Flush, not flushed while a save is with the store");
    (void)Core_OnJobDone(&s_test.core, CORE_DB_SYNC_TAG_SAVE, DC_OK, 0);

    for (i = 0; i < TEST_JOBS_MAX; i++)
    {
        (void)Core_SaveNext(&s_test.core);

        if (!s_test.core.dbSync.isSaving)
            break;

        (void)Core_OnJobDone(&s_test.core, CORE_DB_SYNC_TAG_SAVE, DC_OK, 0);
    }

    CHECK(Core_IsFlushed(&s_test.core), "flushed once its last save is answered and nothing more is due");
}

static void testPermitJoinWhileDown(void)
{
    const ApiWriteSink *sink;

    testInit();
    sink = Core_ApiWriteInputs(&s_test.core)->sink;
    testNetwork(ZIGBEE_STATE_LOST);
    CHECK(sink->permitJoin(sink->context, 60) == DC_ERR_STATE, "permit join while the network is lost: DC_ERR_STATE");
    testNetwork(ZIGBEE_STATE_UP);
    CHECK(sink->permitJoin(sink->context, 60) == DC_OK, "and DC_OK once it is up");
}

static void testDelete(void)
{
    const ApiWriteSink *sink;

    testInit();
    testJoin();
    sink = Core_ApiWriteInputs(&s_test.core)->sink;
    CHECK(sink->deleteDevice(sink->context, TEST_PLUG) == DC_OK && s_test.deleting == 1 &&
              s_test.forgotten == TEST_PLUG,
          "a delete is told through CoreSink.deviceDeleting and the link key forgotten through CoreSink.forgetLinkKey");
    CHECK(sink->deleteDevice(sink->context, TEST_PLUG + 1) == DC_ERR_NOT_FOUND && s_test.deleting == 1,
          "a device neither the model nor the network knows: DC_ERR_NOT_FOUND, nothing told");
}

static void testSearch(void)
{
    const ApiWriteSink *sink;
    ZigbeePermitJoining joining = { 0 };

    testInit();
    sink = Core_ApiWriteInputs(&s_test.core)->sink;
    joining.seconds = 60;
    Core_OnPermitJoining(&s_test.core, &joining);
    CHECK(sink->search(sink->context, 60) == DC_OK && s_test.core.searchRound == 1 &&
              s_test.core.searchStartWallMs == s_test.core.clock.wallMs,
          "the first search a round of its own, though joining was open for another reason");
    testClock(2000);
    CHECK(sink->search(sink->context, 60) == DC_OK && s_test.core.searchRound == 1,
          "a search asked again while joining is open: the same round, what it found kept");
    joining.seconds = 0;
    Core_OnPermitJoining(&s_test.core, &joining);
    testClock(3000);
    CHECK(sink->search(sink->context, 60) == DC_OK && s_test.core.searchRound == 2 &&
              s_test.core.searchStartWallMs == s_test.core.clock.wallMs,
          "joining closed since: a new round");
}

static void testPin(void)
{
    const ApiWriteSink *sink;

    testInit();
    testJoin();
    sink = Core_ApiWriteInputs(&s_test.core)->sink;
    CHECK(sink->pin(sink->context, TEST_PLUG, 1, MODEL_DB_PIN_MAX + 1, 0) == DC_ERR_INVALID,
          "a place beyond MODEL_DB_PIN_MAX: DC_ERR_INVALID");
    CHECK(sink->pin(sink->context, TEST_PLUG, 1, 120, -40) == DC_OK &&
              Model_DeviceOf(&s_test.core.model, TEST_PLUG)->isPinned &&
              Model_DeviceOf(&s_test.core.model, TEST_PLUG)->pinX == 120,
          "a device pinned at its place");
    CHECK(sink->pin(sink->context, TEST_COORDINATOR, 1, 5, 6) == DC_OK && s_test.core.model.coordinatorPin.isPinned &&
              s_test.core.model.coordinatorPin.isSaveDue,
          "the coordinator, no device of the model, pinned by the network's IEEE address, its row due");
    CHECK(sink->pin(sink->context, TEST_PLUG + 1, 1, 5, 6) == DC_ERR_NOT_FOUND, "an address of nothing: DC_ERR_NOT_FOUND");
}

static void testAlarmRefused(void)
{
    const ApiWriteSink *sink;

    testInit();
    testLoaded();
    sink = Core_ApiWriteInputs(&s_test.core)->sink;
    CHECK(sink->armAlarm(sink->context, ALARM_MODE_ARMED_AWAY, DC_STR("1234")) == ALARM_REFUSED_CODE &&
              s_test.alarmRefusal == ALARM_REFUSED_CODE,
          "a client's arm with a code the alarm system lacks: refused, told as its ALARM_REFUSED_CODE");
}

int main(void)
{
    testJoinAsks();
    testLoadAndDaylight();
    testLoadRefused();
    testWriteThenSave();
    testPermitJoinWhileDown();
    testDelete();
    testSearch();
    testPin();
    testAlarmRefused();
    return Harness_Finish("unit.core");
}
