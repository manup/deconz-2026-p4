/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_db_sync: what the core writes to zll.db and deletes from it, turned with a store of
   the suite's that takes or refuses each job, answered by hand. The store job itself runs in
   integration.core_actor and integration.rest_actor. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "core_db_sync.h"

#define TEST_PLUG 0x00124B0001A2B3C4u
#define TEST_LAMP 0x00124B0001A2B3C5u
#define TEST_COORDINATOR 0x00212EFFFF00C5FFu
#define TEST_JOBS_MAX 8                 /* the jobs whose tags the suite keeps */

static struct
{
    Model model;
    Devices devices;
    Rules rules;
    Schedules schedules;
    AlarmSystem alarm;
    CoreDbSync sync;
    int isRefusing;                 /* the store takes no job */
    uint32_t submits;
    uint16_t tags[TEST_JOBS_MAX];   /* each job's tag, in turn */
} s_test;

static void testNoModelEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static void testNoDeviceEvent(void *context, const DeviceEvent *event)
{
    (void)context;
    (void)event;
}

static DcStatus testNoRequest(void *context, const NetDataRequest *request)
{
    (void)context;
    (void)request;
    return DC_OK;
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

static int testRuleAct(void *context, DcStr address, DcStr method, DcStr body)
{
    (void)context;
    (void)address;
    (void)method;
    (void)body;
    return 1;
}

static DcStatus testOffset(void *context, int64_t utcS, int32_t *offsetS)
{
    (void)context;
    (void)utcS;
    *offsetS = 0;
    return DC_OK;
}

static uint32_t testRandom(void *context)
{
    (void)context;
    return 0;
}

static void testInit(void)
{
    ModelSink modelSink;
    DeviceSink deviceSink;
    RuleSink ruleSink;
    ScheduleSink scheduleSink;
    AlarmSink alarmSink;
    CoreDbSyncCalls calls;
    CoreDbSources sources;

    Dc_memset(&s_test, 0, sizeof(s_test));
    modelSink.event = testNoModelEvent;
    modelSink.context = 0;
    Model_Init(&s_test.model, &modelSink, Harness_Atoms());
    deviceSink.request = testNoRequest;
    deviceSink.event = testNoDeviceEvent;
    deviceSink.context = 0;
    Device_Init(&s_test.devices, &s_test.model, &deviceSink);
    Dc_memset(&ruleSink, 0, sizeof(ruleSink));
    ruleSink.act = testRuleAct;
    ruleSink.offset = testOffset;
    Rules_Init(&s_test.rules, &ruleSink);
    Dc_memset(&scheduleSink, 0, sizeof(scheduleSink));
    scheduleSink.act = testRuleAct;
    scheduleSink.offset = testOffset;
    scheduleSink.random = testRandom;
    Schedules_Init(&s_test.schedules, &scheduleSink);
    Dc_memset(&alarmSink, 0, sizeof(alarmSink));
    Alarm_Init(&s_test.alarm, &alarmSink);
    calls.submit = testSubmit;
    calls.context = 0;
    sources.model = &s_test.model;
    sources.devices = &s_test.devices;
    sources.rules = &s_test.rules;
    sources.schedules = &s_test.schedules;
    sources.alarm = &s_test.alarm;
    CoreDbSync_Init(&s_test.sync, &calls, &sources);
}

/* a device as zll.db holds one interviewed: its descriptors and names */
static const ModelDevice *testRestored(uint64_t ieee)
{
    ModelDbDevice kept;

    Dc_memset(&kept, 0, sizeof(kept));
    kept.ieee = ieee;
    kept.networkAddress = 0x1234;
    kept.hasNodeDesc = 1;
    kept.simpleCount = 1;
    kept.simple[0].endpoint = 1;
    kept.simple[0].profileId = 0x0104;
    (void)DC_TEXT_SET(kept.manufacturer, DC_STR("LEDVANCE"));
    (void)DC_TEXT_SET(kept.model, DC_STR("PLUG"));
    Device_Restore(&s_test.devices, &kept, 1, 1000);
    return Model_DeviceOf(&s_test.model, ieee);
}

static void testGroup(uint16_t address)
{
    ModelGroup group;

    Dc_memset(&group, 0, sizeof(group));
    group.address = address;
    (void)DC_TEXT_SET(group.name, DC_STR("Bath"));
    (void)ModelGroups_Add(&s_test.model.groups, &group);
}

/* the lent row's kind once the store answers the save at hand */
static CoreDbRowKind testNextAnswered(void)
{
    CoreDbRowKind kind;

    (void)CoreDbSync_Next(&s_test.sync);
    kind = s_test.sync.lent.kind;

    if (s_test.sync.isSaving)
        (void)CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_SAVE, DC_OK);
    else
        kind = CORE_DB_ROW_NONE;

    return kind;
}

static void testNothingBeforeTheLoad(void)
{
    testInit();
    testGroup(0x0005);
    CoreDbSync_GroupDue(&s_test.sync, 0x0005);
    CHECK(CoreDbSync_Next(&s_test.sync) == DC_OK && s_test.submits == 0, "no row is written before the load is taken");
    CoreDbSync_Start(&s_test.sync);
    CHECK(CoreDbSync_Next(&s_test.sync) == DC_OK && s_test.submits == 1 &&
              s_test.sync.lent.kind == CORE_DB_ROW_GROUP,
          "once it is, the row due is lent");
}

static void testOneAtATimeInOrder(void)
{
    const ModelDevice *plug;

    testInit();
    CoreDbSync_Start(&s_test.sync);
    plug = testRestored(TEST_PLUG);
    testGroup(0x0005);
    CoreDbSync_GroupDue(&s_test.sync, 0x0005);
    CoreDbSync_CoordinatorPinDue(&s_test.sync, TEST_COORDINATOR);
    (void)CoreDbSync_DeleteSensor(&s_test.sync, 12);
    CoreDbSync_DeviceDue(&s_test.sync, plug);
    (void)CoreDbSync_Next(&s_test.sync);
    CHECK(s_test.submits == 1 && s_test.sync.lent.kind == CORE_DB_ROW_DEVICE && s_test.sync.lent.as.device.hasDevice &&
              s_test.sync.lent.as.device.device.ieee == TEST_PLUG,
          "the device's row first");
    (void)CoreDbSync_Next(&s_test.sync);
    CHECK(s_test.submits == 1, "none other while it is with the store");
    (void)CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_SAVE, DC_OK);
    CHECK(testNextAnswered() == CORE_DB_ROW_GROUP && testNextAnswered() == CORE_DB_ROW_COORDINATOR_PIN &&
              testNextAnswered() == CORE_DB_ROW_SENSOR_DELETE && testNextAnswered() == CORE_DB_ROW_NONE,
          "then the group's, the coordinator's place and the sensor's delete, each once");
    CHECK(s_test.sync.stats.saves == 4 && s_test.sync.sensorDeleteCount == 0, "each save counted, the delete taken");
}

static void testRefusedStaysDue(void)
{
    testInit();
    CoreDbSync_Start(&s_test.sync);
    (void)CoreDbSync_DeleteSensor(&s_test.sync, 12);
    (void)CoreDbSync_DeleteSensor(&s_test.sync, 13);
    s_test.isRefusing = 1;
    CHECK(CoreDbSync_Next(&s_test.sync) == DC_ERR_NO_SPACE && !s_test.sync.isSaving &&
              s_test.sync.sensorDeleteCount == 2,
          "a row the store refuses stays due, its refusal answered");
    s_test.isRefusing = 0;
    (void)CoreDbSync_Next(&s_test.sync);
    CHECK(s_test.sync.lent.kind == CORE_DB_ROW_SENSOR_DELETE && s_test.sync.lent.as.sensorId == 12,
          "taken at the next turn, the deletes still in turn");
}

static void testDeviceRowsItsOwn(void)
{
    const ModelDevice *lamp;

    testInit();
    CoreDbSync_Start(&s_test.sync);
    lamp = testRestored(TEST_LAMP);

    /* as a save of another device's items before it left them */
    s_test.sync.lent.as.device.items.count = 2;
    s_test.sync.lent.as.device.items.ownCount = 3;
    CoreDbSync_DeviceDue(&s_test.sync, lamp);
    (void)CoreDbSync_Next(&s_test.sync);
    CHECK(s_test.sync.lent.kind == CORE_DB_ROW_DEVICE && s_test.sync.lent.as.device.items.count == 0 &&
              s_test.sync.lent.as.device.items.ownCount == 0,
          "a device due for its row alone lends no item row of the device saved before it");
}

static void testDeletesInTurn(void)
{
    const ModelDevice *plug;
    const ModelDevice *lamp;
    uint32_t i;

    testInit();
    CoreDbSync_Start(&s_test.sync);
    plug = testRestored(TEST_PLUG);
    lamp = testRestored(TEST_LAMP);
    CoreDbSync_DeviceDue(&s_test.sync, plug);
    CHECK(CoreDbSync_DeleteDevice(&s_test.sync, plug) == DC_OK && CoreDbSync_DeleteDevice(&s_test.sync, lamp) == DC_OK,
          "two devices deleted");
    (void)CoreDbSync_Next(&s_test.sync);
    CHECK(s_test.submits == 1 && s_test.tags[0] == CORE_DB_SYNC_TAG_DEVICE_DELETE && !s_test.sync.isSaving,
          "the first's rows deleted, the deleted device not written again");
    CHECK(CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_DEVICE_DELETE, DC_ERR_IO) == CORE_DB_SYNC_DELETE_FAILED &&
              s_test.submits == 2 && s_test.sync.deviceDeleteCount == 1 && s_test.sync.deviceDeletes[0] == TEST_LAMP,
          "a failed delete told, and the next one's asked at once");

    for (i = 0; i < CORE_DB_SYNC_DELETES_MAX; i++)
        (void)CoreDbSync_DeleteSensor(&s_test.sync, (uint16_t)(20 + i));

    CHECK(!CoreDbSync_CanDeleteSensor(&s_test.sync) && CoreDbSync_DeleteSensor(&s_test.sync, 40) == DC_ERR_NO_SPACE,
          "a full queue of sensors' deletes refuses one more");

    for (i = 0; i < CORE_DB_SYNC_DELETES_MAX - 1; i++)
        (void)CoreDbSync_DeleteDevice(&s_test.sync, plug);

    CHECK(!CoreDbSync_CanDeleteDevice(&s_test.sync) && CoreDbSync_DeleteDevice(&s_test.sync, plug) == DC_ERR_NO_SPACE,
          "and of devices'");
}

static void testDueMarks(void)
{
    const ModelDevice *plug;
    ModelEvent event;
    DeviceEvent told;
    uint32_t index;

    testInit();
    plug = testRestored(TEST_PLUG);
    index = (uint32_t)(plug - s_test.model.devices);
    Dc_memset(&event, 0, sizeof(event));
    event.device = plug;
    event.type = MODEL_EVENT_ITEM_SET;
    CoreDbSync_OnModelEvent(&s_test.sync, &event);
    CHECK(s_test.sync.isItemsDue[index] && !s_test.sync.isDeviceDue[index], "an item set makes its items due");
    event.type = MODEL_EVENT_ADDRESS;
    CoreDbSync_OnModelEvent(&s_test.sync, &event);
    CHECK(s_test.sync.isDeviceDue[index], "a new address its devices row");
    Dc_memset(&s_test.sync.isDeviceDue, 0, sizeof(s_test.sync.isDeviceDue));
    Dc_memset(&s_test.sync.isItemsDue, 0, sizeof(s_test.sync.isItemsDue));
    event.type = MODEL_EVENT_DELETED;
    CoreDbSync_OnModelEvent(&s_test.sync, &event);
    Dc_memset(&told, 0, sizeof(told));
    told.device = plug;
    told.type = DEVICE_EVENT_HEARD;
    CoreDbSync_OnDeviceEvent(&s_test.sync, &told);
    CHECK(!s_test.sync.isDeviceDue[index] && !s_test.sync.isItemsDue[index], "its delete, or its being heard, nothing");
    told.type = DEVICE_EVENT_INTERVIEWED;
    CoreDbSync_OnDeviceEvent(&s_test.sync, &told);
    CHECK(s_test.sync.isDeviceDue[index], "its interview's end its devices row");
}

static void testRefusedDevice(void)
{
    const ModelDevice *plug;
    uint32_t index;

    testInit();
    CoreDbSync_Start(&s_test.sync);
    plug = testRestored(TEST_PLUG);
    index = (uint32_t)(plug - s_test.model.devices);
    CoreDbSync_DeviceDue(&s_test.sync, plug);
    s_test.isRefusing = 1;
    CHECK(CoreDbSync_Next(&s_test.sync) == DC_ERR_NO_SPACE && s_test.sync.isDeviceDue[index] &&
              s_test.sync.isItemsDue[index],
          "a device's save the store refuses leaves its row due, and its items");
}

static void testOtherRows(void)
{
    ScheduleFault fault;
    const char *body = "{\"command\": {\"address\": \"/a\", \"method\": \"PUT\", \"body\": {}}, "
                       "\"time\": \"R03/PT00:00:05\"}";
    ModelScene *scene;

    testInit();
    CoreDbSync_Start(&s_test.sync);
    (void)Schedules_Make(&s_test.schedules, DcStr_Bounded(body, 200), 1000, &fault);
    Alarm_Start(&s_test.alarm, ALARM_START_NEW, 1000);
    scene = ModelScenes_Add(&s_test.model.scenes, 0x0005, 1);

    if (scene)
        scene->isSaveDue = 1;

    CHECK(testNextAnswered() == CORE_DB_ROW_SCHEDULE && testNextAnswered() == CORE_DB_ROW_ALARM,
          "a schedule's row before the alarm system's");

    while (testNextAnswered() == CORE_DB_ROW_ALARM)
        continue;

    CHECK(s_test.sync.lent.kind == CORE_DB_ROW_SCENE && scene && !scene->isSaveDue &&
              !s_test.schedules.entries[0].isSaveDue,
          "each of its rows, then the scene's, each no longer due with its owner once taken");
}

static void testFlush(void)
{
    testInit();
    CoreDbSync_Start(&s_test.sync);
    testGroup(0x0005);
    CoreDbSync_GroupDue(&s_test.sync, 0x0005);
    CoreDbSync_Flush(&s_test.sync);
    (void)CoreDbSync_Next(&s_test.sync);
    CHECK(!CoreDbSync_IsFlushed(&s_test.sync), "stopping, not flushed while a save is with the store");
    CHECK(CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_SAVE, DC_ERR_IO) == CORE_DB_SYNC_SAVE_FAILED &&
              s_test.sync.stats.savesFailed == 1 && CoreDbSync_IsFlushed(&s_test.sync),
          "flushed once it is answered, a failed save told and counted");
}

int main(void)
{
    testNothingBeforeTheLoad();
    testOneAtATimeInOrder();
    testRefusedStaysDue();
    testRefusedDevice();
    testDueMarks();
    testOtherRows();
    testDeviceRowsItsOwn();
    testDeletesInTurn();
    testFlush();
    return Harness_Finish("unit.core_db_sync");
}
