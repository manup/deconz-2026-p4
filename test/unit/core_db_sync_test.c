/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_db_sync, with a stand-in for the store that accepts or refuses each job and is
   answered by hand. The jobs' SQL runs in integration.core_actor and integration.rest_actor. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "core_db_sync.h"
#include "api_state.h"

#define TEST_PLUG 0x00124B0001A2B3C4u
#define TEST_LAMP 0x00124B0001A2B3C5u
#define TEST_COORDINATOR 0x00212EFFFF00C5FFu
#define TEST_NOW_MS 1000u
#define TEST_JOBS_MAX 8                 /* the jobs whose tags the suite keeps */

static Apsde s_apsde;
static struct
{
    Model model;
    Devices devices;
    Rules rules;
    Schedules schedules;
    AlarmSystem alarm;
    ApiState state;                 /* what the rules' idOf reads */
    CoreDbSync sync;
    int isRefusing;                 /* testSubmit returns DC_ERR_NO_SPACE */
    uint32_t submits;
    uint16_t tags[TEST_JOBS_MAX];   /* each job's tag, in submit order */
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

static DcStatus testNoRequest(void *context, const ZigbeeApsDataRequest *request)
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

static uint16_t testRuleIdOf(void *context, uint8_t resource, const char *uniqueId)
{
    return ApiState_RuleIdOf((const ApiState *)context, resource, uniqueId);
}

static void testInit(void)
{
    ModelSink modelSink;
    DeviceSink deviceSink;
    ApsdeSink apsdeSink;
    RuleSink ruleSink;
    ScheduleSink scheduleSink;
    AlarmSink alarmSink;
    CoreDbSyncCalls calls;
    CoreDbSyncOwners owners;

    Dc_memset(&s_test, 0, sizeof(s_test));
    modelSink.event = testNoModelEvent;
    modelSink.context = 0;
    Model_Init(&s_test.model, &modelSink, Harness_Atoms());
    apsdeSink.dataRequest = testNoRequest;
    apsdeSink.context = 0;
    Apsde_Init(&s_apsde, &apsdeSink);
    deviceSink.event = testNoDeviceEvent;
    deviceSink.context = 0;
    Device_Init(&s_test.devices, &s_test.model, &s_apsde, &deviceSink);
    Dc_memset(&ruleSink, 0, sizeof(ruleSink));
    s_test.state.model = &s_test.model;
    s_test.state.devices = &s_test.devices;
    s_test.state.rules = &s_test.rules;
    ruleSink.act = testRuleAct;
    ruleSink.offset = testOffset;
    ruleSink.idOf = testRuleIdOf;
    ruleSink.context = &s_test.state;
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
    owners.model = &s_test.model;
    owners.devices = &s_test.devices;
    owners.rules = &s_test.rules;
    owners.schedules = &s_test.schedules;
    owners.alarm = &s_test.alarm;
    CoreDbSync_Init(&s_test.sync, &calls, &owners);
}

/* CoreDbSync_Load accepted and answered DC_OK with an empty loaded; submits reset to 0 */
static void testLoaded(void)
{
    (void)CoreDbSync_Load(&s_test.sync);
    (void)CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_LOAD, DC_OK, TEST_NOW_MS);
    s_test.submits = 0;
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

/* Calls CoreDbSync_Next, answers the submitted save DC_OK and returns its kind; CORE_DB_SYNC_ROW_NONE
   when none was submitted. */
static CoreDbSyncRowKind testNextAnswered(void)
{
    CoreDbSyncRowKind kind;

    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    kind = s_test.sync.saveRow.kind;

    if (s_test.sync.isSaving)
        (void)CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_SAVE, DC_OK, TEST_NOW_MS);
    else
        kind = CORE_DB_SYNC_ROW_NONE;

    return kind;
}

static void testNothingBeforeTheLoad(void)
{
    testInit();
    testGroup(0x0005);
    ModelGroups_MarkSaveDue(&s_test.model.groups, 0x0005);
    CHECK(CoreDbSync_Next(&s_test.sync, TEST_NOW_MS) == DC_OK && s_test.submits == 0,
          "before the load answered, a group due submits no job");
    testLoaded();
    CHECK(CoreDbSync_Next(&s_test.sync, TEST_NOW_MS) == DC_OK && s_test.submits == 1 &&
              s_test.sync.saveRow.kind == CORE_DB_SYNC_ROW_GROUP,
          "after the load, the group's row is submitted");
}

static void testLoadRefused(void)
{
    CoreDbSyncLoadReport report;

    testInit();
    s_test.isRefusing = 1;
    CHECK(CoreDbSync_Load(&s_test.sync) == DC_ERR_NO_SPACE, "the store refuses the load job");
    s_test.isRefusing = 0;
    testGroup(0x0005);
    ModelGroups_MarkSaveDue(&s_test.model.groups, 0x0005);
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(s_test.submits == 0, "then a group due submits no save in this run");
    CoreDbSync_Restore(&s_test.sync, 1000, 0, &report);
    CHECK(report.load == CORE_DB_SYNC_LOAD_FAILED && report.alarmStart == ALARM_START_NO_DB,
          "the restore reports the failed load, the alarm system to start as ALARM_START_NO_DB");
}

static void testLoadEmpty(void)
{
    CoreDbSyncLoadReport report;

    testInit();
    CHECK(CoreDbSync_Load(&s_test.sync) == DC_OK && s_test.submits == 1 && s_test.tags[0] == CORE_DB_SYNC_TAG_LOAD,
          "CoreDbSync_Load submits one job with CORE_DB_SYNC_TAG_LOAD");
    CHECK(CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_LOAD, DC_OK, TEST_NOW_MS) == CORE_DB_SYNC_ANSWER_LOADED,
          "its DC_OK answer gives CORE_DB_SYNC_ANSWER_LOADED");
    CHECK(CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_LOAD, DC_OK, TEST_NOW_MS) == CORE_DB_SYNC_ANSWER_NOT_ITS_JOB &&
              s_test.sync.stats.answersNotItsJob == 1,
          "a second answer to the load is not its job, and counted");
    CoreDbSync_Restore(&s_test.sync, 1000, 0, &report);
    CHECK(report.load == CORE_DB_SYNC_LOAD_LOADED && report.alarmStart == ALARM_START_NEW &&
              report.alarmRowsNotRestored == 0,
          "an empty load starts the alarm system as ALARM_START_NEW");
}

static void testLoadFailed(void)
{
    CoreDbSyncLoadReport report;

    testInit();
    (void)CoreDbSync_Load(&s_test.sync);
    CHECK(CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_LOAD, DC_ERR_IO, TEST_NOW_MS) == CORE_DB_SYNC_ANSWER_LOAD_FAILED,
          "an answer of DC_ERR_IO gives CORE_DB_SYNC_ANSWER_LOAD_FAILED");
    CoreDbSync_Restore(&s_test.sync, 1000, 0, &report);
    CHECK(report.alarmStart == ALARM_START_NO_DB, "the alarm system to start as ALARM_START_NO_DB");
    testGroup(0x0005);
    ModelGroups_MarkSaveDue(&s_test.model.groups, 0x0005);
    s_test.submits = 0;
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(s_test.submits == 0, "no row is written in a run whose load failed, so none overwrites a row not read");
    CHECK(CoreDbSync_DeleteSensor(&s_test.sync, 12) == DC_OK && s_test.sync.sensorDeleteCount == 0,
          "and a delete is not queued");
}

/* the load answered DC_OK with a group, an alarm item and an interviewed device in loaded */
static void testRestoreLoaded(uint32_t dropped, CoreDbSyncLoadReport *report)
{
    ModelDbLoaded *loaded = &s_test.sync.loaded;
    ModelDbDevice *kept = &loaded->devices[0];

    testInit();
    (void)CoreDbSync_Load(&s_test.sync);
    loaded->groupCount = 1;
    loaded->groups[0].address = 0x0007;
    (void)DC_TEXT_SET(loaded->groups[0].name, DC_STR("Bath"));
    loaded->alarm.itemCount = 1;
    Dc_memcpy(loaded->alarm.items[0].suffix, "attr/name", 10);
    Dc_memcpy(loaded->alarm.items[0].value, "Home", 4);
    loaded->alarm.items[0].valueLength = 4;
    loaded->count = 1;
    kept->ieee = TEST_PLUG;
    kept->networkAddress = 0x1234;
    kept->hasNodeDesc = 1;
    kept->simpleCount = 1;
    kept->simple[0].endpoint = 1;
    kept->simple[0].profileId = 0x0104;
    (void)DC_TEXT_SET(kept->manufacturer, DC_STR("LEDVANCE"));
    (void)DC_TEXT_SET(kept->model, DC_STR("PLUG"));
    loaded->dropped = dropped;
    (void)CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_LOAD, DC_OK, TEST_NOW_MS);
    CoreDbSync_Restore(&s_test.sync, 1000, 0, report);
}

static void testRestore(void)
{
    CoreDbSyncLoadReport report;

    testRestoreLoaded(0, &report);
    CHECK(report.load == CORE_DB_SYNC_LOAD_LOADED && ModelGroups_ByAddress(&s_test.model.groups, 0x0007),
          "a loaded group is in the model's groups");
    CHECK(report.alarmStart == ALARM_START_FROM_DB && report.alarmRowsNotRestored == 0,
          "an alarm item row starts it ALARM_START_FROM_DB");
    CHECK(Model_DeviceOf(&s_test.model, TEST_PLUG) && s_test.devices.isNodesListed && report.isEveryNodeKnown &&
              report.devices == 1 && report.groups == 1,
          "the loaded device is in the model, and the node list is taken as complete");
    CHECK(s_test.sync.loaded.count == 0 && s_test.sync.loaded.groupCount == 0,
          "what was loaded is cleared once restored");
    testRestoreLoaded(1, &report);
    CHECK(!s_test.devices.isNodesListed && report.noRoom == 1, "not complete when ModelDb_Read dropped a device row");
}

static void testRestoreRuleByUniqueId(void)
{
    static const char conditions[] = "[{\"address\":\"/sensors/00:15:8d:00:01:0f:fd:66-01-0402/state/temperature\","
                                      "\"operator\":\"gt\",\"value\":\"2500\"}]";
    static const char actions[] = "[{\"address\":\"/lights/1/state\",\"body\":{\"on\":true},\"method\":\"PUT\"}]";
    ModelDbRules *rules = &s_test.sync.loaded.rules;
    CoreDbSyncLoadReport report;
    const Rule *rule;

    testInit();
    (void)CoreDbSync_Load(&s_test.sync);
    ModelRestIds_Init(&s_test.sync.loaded.sensors, MODEL_REST_ID_AFTER_LARGEST);
    (void)ModelRestIds_Load(&s_test.sync.loaded.sensors, 0x00158D00010FFD66u, 1, 1, 0x0402, 7, DC_STR("Temperature"));
    rules->count = 1;
    rules->rows[0].id = 3;
    Dc_memcpy(rules->rows[0].name, "Uid", 4);
    Dc_memcpy(rules->rows[0].status, "enabled", 8);
    Dc_memcpy(rules->pool, conditions, sizeof(conditions) - 1);
    rules->rows[0].conditionsLength = sizeof(conditions) - 1;
    Dc_memcpy(rules->pool + sizeof(conditions) - 1, actions, sizeof(actions) - 1);
    rules->rows[0].actionsAt = sizeof(conditions) - 1;
    rules->rows[0].actionsLength = sizeof(actions) - 1;
    (void)CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_LOAD, DC_OK, TEST_NOW_MS);
    CoreDbSync_Restore(&s_test.sync, 1000, 0, &report);
    rule = Rules_Find(&s_test.rules, 3);
    CHECK(rule && !rule->isUnreadable && rule->conditionCount == 1 && rule->conditions[0].ref.id == 7,
          "a restored rule's condition by a uniqueid resolves to the sensor id the loaded sensors table gives");
}

static void testOneAtATimeInOrder(void)
{
    const ModelDevice *plug;

    testInit();
    testLoaded();
    plug = testRestored(TEST_PLUG);
    testGroup(0x0005);
    ModelGroups_MarkSaveDue(&s_test.model.groups, 0x0005);
    Model_PinCoordinator(&s_test.model, TEST_COORDINATOR, 1, 10, 20);
    (void)CoreDbSync_DeleteSensor(&s_test.sync, 12);
    CoreDbSync_MarkDeviceRowDue(&s_test.sync, plug);
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(s_test.submits == 1 && s_test.sync.saveRow.kind == CORE_DB_SYNC_ROW_SENSOR_DELETE,
          "a queued delete is submitted first");
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(s_test.submits == 1, "no second job while the first is with the store");
    (void)CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_SAVE, DC_OK, TEST_NOW_MS);
    CHECK(testNextAnswered() == CORE_DB_SYNC_ROW_DEVICE_AND_ITEMS && s_test.sync.saveRow.as.device.hasDeviceRow &&
              s_test.sync.saveRow.as.device.device.ieee == TEST_PLUG,
          "then the device's row");
    CHECK(testNextAnswered() == CORE_DB_SYNC_ROW_GROUP && testNextAnswered() == CORE_DB_SYNC_ROW_COORDINATOR_PIN &&
              testNextAnswered() == CORE_DB_SYNC_ROW_NONE,
          "then the group and the coordinator's pin, one job each");
    CHECK(s_test.sync.stats.saves == 4 && s_test.sync.sensorDeleteCount == 0 &&
              !s_test.model.coordinatorPin.isSaveDue,
          "stats.saves counts 4; the sensor delete left the queue, the pin is no longer due");
}

static void testDevicesTakeTurns(void)
{
    const ModelDevice *plug;
    const ModelDevice *lamp;

    testInit();
    testLoaded();
    plug = testRestored(TEST_PLUG);
    lamp = testRestored(TEST_LAMP);
    CoreDbSync_MarkDeviceRowDue(&s_test.sync, plug);
    CoreDbSync_MarkDeviceRowDue(&s_test.sync, lamp);
    CHECK(testNextAnswered() == CORE_DB_SYNC_ROW_DEVICE_AND_ITEMS, "one device's rows");
    testGroup(0x0005);
    ModelGroups_MarkSaveDue(&s_test.model.groups, 0x0005);
    CHECK(testNextAnswered() == CORE_DB_SYNC_ROW_GROUP && testNextAnswered() == CORE_DB_SYNC_ROW_DEVICE_AND_ITEMS,
          "then a group due before the second device: devices and other rows take turns");
}

static void testRefusedStaysMarked(void)
{
    testInit();
    testLoaded();
    (void)CoreDbSync_DeleteSensor(&s_test.sync, 12);
    (void)CoreDbSync_DeleteSensor(&s_test.sync, 13);
    s_test.isRefusing = 1;
    CHECK(CoreDbSync_Next(&s_test.sync, TEST_NOW_MS) == DC_ERR_NO_SPACE && !s_test.sync.isSaving &&
              s_test.sync.sensorDeleteCount == 2 && s_test.sync.stats.submitsRefused == 1,
          "a refused job returns the store's DC_ERR_NO_SPACE, is counted, and keeps both sensor deletes queued");
    s_test.isRefusing = 0;
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(s_test.sync.saveRow.kind == CORE_DB_SYNC_ROW_SENSOR_DELETE && s_test.sync.saveRow.as.sensorDeleteId == 12,
          "the next call submits the oldest delete, sensor 12");
}

static void testDeviceRowClearsItems(void)
{
    const ModelDevice *lamp;

    testInit();
    testLoaded();
    lamp = testRestored(TEST_LAMP);
    s_test.sync.saveRow.as.device.items.count = 2;
    s_test.sync.saveRow.as.device.items.ownCount = 3;
    CoreDbSync_MarkDeviceRowDue(&s_test.sync, lamp);
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(s_test.sync.saveRow.kind == CORE_DB_SYNC_ROW_DEVICE_AND_ITEMS && s_test.sync.saveRow.as.device.items.count == 0 &&
              s_test.sync.saveRow.as.device.items.ownCount == 0,
          "a device due only in its row has items.count and ownCount 0, not the previous save's");
}

static void testDeleteQueues(void)
{
    const ModelDevice *plug;
    const ModelDevice *lamp;
    uint32_t i;

    testInit();
    testLoaded();
    plug = testRestored(TEST_PLUG);
    lamp = testRestored(TEST_LAMP);
    CoreDbSync_MarkDeviceRowDue(&s_test.sync, plug);
    CHECK(CoreDbSync_DeleteDevice(&s_test.sync, plug) == DC_OK && CoreDbSync_DeleteDevice(&s_test.sync, lamp) == DC_OK,
          "two device deletes queued");
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(s_test.submits == 1 && s_test.tags[0] == CORE_DB_SYNC_TAG_SAVE &&
              s_test.sync.saveRow.kind == CORE_DB_SYNC_ROW_DEVICE_DELETE && s_test.sync.saveRow.as.deviceDeleteIeee == TEST_PLUG,
          "the first delete is submitted as the one save job");
    CHECK(CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_SAVE, DC_ERR_IO, TEST_NOW_MS) == CORE_DB_SYNC_ANSWER_SAVE_FAILED &&
              s_test.sync.deviceDeleteCount == 2 && s_test.sync.deviceDeletes[0] == TEST_PLUG,
          "a failed delete gives CORE_DB_SYNC_ANSWER_SAVE_FAILED and is queued first again");
    s_test.submits = 0;
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS + CORE_DB_SYNC_RETRY_AFTER_MS - 1);
    CHECK(s_test.submits == 0, "nothing submitted before CORE_DB_SYNC_RETRY_AFTER_MS passed");
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS + CORE_DB_SYNC_RETRY_AFTER_MS);
    CHECK(s_test.submits == 1 && s_test.sync.saveRow.as.deviceDeleteIeee == TEST_PLUG, "then the delete tried again");
    CoreDbSync_Flush(&s_test.sync);
    CHECK(CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_SAVE, DC_OK, TEST_NOW_MS) == CORE_DB_SYNC_ANSWER_SAVED_AGAIN,
          "written: CORE_DB_SYNC_ANSWER_SAVED_AGAIN");
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(!CoreDbSync_IsFlushed(&s_test.sync), "at the stop, not flushed while the second delete is with the store");
    (void)CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_SAVE, DC_OK, TEST_NOW_MS);
    CHECK(testNextAnswered() == CORE_DB_SYNC_ROW_NONE && CoreDbSync_IsFlushed(&s_test.sync),
          "then nothing: the deleted device's own change is not saved, its items not flushed; flushed");

    for (i = 0; i < CORE_DB_SYNC_QUEUED_DELETES_MAX; i++)
        (void)CoreDbSync_DeleteSensor(&s_test.sync, (uint16_t)(20 + i));

    CHECK(!CoreDbSync_CanDeleteSensor(&s_test.sync) && CoreDbSync_DeleteSensor(&s_test.sync, 40) == DC_ERR_NO_SPACE,
          "a full queue of sensor deletes refuses another with DC_ERR_NO_SPACE");

    for (i = 0; i < CORE_DB_SYNC_QUEUED_DELETES_MAX; i++)
        (void)CoreDbSync_DeleteDevice(&s_test.sync, plug);

    CHECK(!CoreDbSync_CanDeleteDevice(&s_test.sync) && CoreDbSync_DeleteDevice(&s_test.sync, plug) == DC_ERR_NO_SPACE,
          "a full queue of device deletes refuses another with DC_ERR_NO_SPACE");
}

static void testChangeMarks(void)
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
    CHECK(s_test.sync.isItemRowsDue[index] && !s_test.sync.isDeviceRowDue[index],
          "MODEL_EVENT_ITEM_SET marks the device's items, not its row");
    event.type = MODEL_EVENT_ADDRESS;
    CoreDbSync_OnModelEvent(&s_test.sync, &event);
    CHECK(s_test.sync.isDeviceRowDue[index], "MODEL_EVENT_ADDRESS marks its row");
    Dc_memset(&s_test.sync.isDeviceRowDue, 0, sizeof(s_test.sync.isDeviceRowDue));
    Dc_memset(&s_test.sync.isItemRowsDue, 0, sizeof(s_test.sync.isItemRowsDue));
    event.type = MODEL_EVENT_DELETED;
    CoreDbSync_OnModelEvent(&s_test.sync, &event);
    Dc_memset(&told, 0, sizeof(told));
    told.device = plug;
    told.type = DEVICE_EVENT_HEARD;
    CoreDbSync_OnDeviceEvent(&s_test.sync, &told);
    CHECK(!s_test.sync.isDeviceRowDue[index] && !s_test.sync.isItemRowsDue[index],
          "MODEL_EVENT_DELETED and DEVICE_EVENT_HEARD mark nothing");
    told.type = DEVICE_EVENT_INTERVIEWED;
    CoreDbSync_OnDeviceEvent(&s_test.sync, &told);
    CHECK(s_test.sync.isDeviceRowDue[index], "DEVICE_EVENT_INTERVIEWED marks its row");
}

static void testRefusedDevice(void)
{
    const ModelDevice *plug;
    uint32_t index;

    testInit();
    testLoaded();
    plug = testRestored(TEST_PLUG);
    index = (uint32_t)(plug - s_test.model.devices);
    CoreDbSync_MarkDeviceRowDue(&s_test.sync, plug);
    s_test.isRefusing = 1;
    CHECK(CoreDbSync_Next(&s_test.sync, TEST_NOW_MS) == DC_ERR_NO_SPACE && s_test.sync.isDeviceRowDue[index],
          "a refused device job keeps its row due");
}

static void testOtherRows(void)
{
    ScheduleFault fault;
    const char *body = "{\"command\": {\"address\": \"/a\", \"method\": \"PUT\", \"body\": {}}, "
                       "\"time\": \"R03/PT00:00:05\"}";
    ModelScene *scene;

    testInit();
    testLoaded();
    (void)Schedules_Make(&s_test.schedules, DcStr_Bounded(body, 200), 1000, &fault);
    Alarm_Start(&s_test.alarm, ALARM_START_NEW, 1000);
    scene = ModelScenes_Add(&s_test.model.scenes, 0x0005, 1);

    if (scene)
        scene->isSaveDue = 1;

    CHECK(testNextAnswered() == CORE_DB_SYNC_ROW_SCHEDULE && testNextAnswered() == CORE_DB_SYNC_ROW_ALARM,
          "a schedule's row is submitted before the alarm system's rows");

    while (testNextAnswered() == CORE_DB_SYNC_ROW_ALARM)
        continue;

    CHECK(s_test.sync.saveRow.kind == CORE_DB_SYNC_ROW_SCENE && scene && !scene->isSaveDue &&
              !s_test.schedules.entries[0].isSaveDue,
          "then the scene's; the schedule and the scene are no longer marked isSaveDue");
}

static void testFlush(void)
{
    testInit();
    testLoaded();
    testGroup(0x0005);
    ModelGroups_MarkSaveDue(&s_test.model.groups, 0x0005);
    CoreDbSync_Flush(&s_test.sync);
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(!CoreDbSync_IsFlushed(&s_test.sync), "after CoreDbSync_Flush, not flushed while a job is with the store");
    CHECK(CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_SAVE, DC_ERR_IO, TEST_NOW_MS) == CORE_DB_SYNC_ANSWER_SAVE_FAILED &&
              s_test.sync.stats.savesFailed == 1 && CoreDbSync_IsFlushed(&s_test.sync),
          "its failed answer gives CORE_DB_SYNC_ANSWER_SAVE_FAILED, counts stats.savesFailed and ends the flush");
}

static void testFlushWaitsForWhatIsDue(void)
{
    testInit();
    testLoaded();
    (void)CoreDbSync_DeleteSensor(&s_test.sync, 12);
    CoreDbSync_Flush(&s_test.sync);
    s_test.isRefusing = 1;
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(!CoreDbSync_IsFlushed(&s_test.sync), "a job the store refused at the stop: not flushed, the row still due");
    s_test.isRefusing = 0;
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    (void)CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_SAVE, DC_OK, TEST_NOW_MS);
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(CoreDbSync_IsFlushed(&s_test.sync), "flushed once it was written and nothing is due");
}

static void testFailedDeviceRowsDueAgain(void)
{
    const ModelDevice *plug;
    uint32_t index;

    testInit();
    testLoaded();
    plug = testRestored(TEST_PLUG);
    index = (uint32_t)(plug - s_test.model.devices);
    CoreDbSync_MarkDeviceRowDue(&s_test.sync, plug);
    (void)CoreDbSync_Next(&s_test.sync, TEST_NOW_MS);
    CHECK(!s_test.sync.isDeviceRowDue[index], "a device's row submitted: no longer due");
    (void)CoreDbSync_OnJobDone(&s_test.sync, CORE_DB_SYNC_TAG_SAVE, DC_ERR_IO, TEST_NOW_MS);
    CHECK(s_test.sync.isDeviceRowDue[index] && s_test.sync.isFailing,
          "its save failed: due again, tried after CORE_DB_SYNC_RETRY_AFTER_MS");
}

int main(void)
{
    testNothingBeforeTheLoad();
    testLoadRefused();
    testLoadEmpty();
    testLoadFailed();
    testRestore();
    testRestoreRuleByUniqueId();
    testOneAtATimeInOrder();
    testDevicesTakeTurns();
    testRefusedStaysMarked();
    testRefusedDevice();
    testChangeMarks();
    testOtherRows();
    testDeviceRowClearsItems();
    testDeleteQueues();
    testFlush();
    testFlushWaitsForWhatIsDue();
    testFailedDeviceRowsDueAgain();
    return Harness_Finish("unit.core_db_sync");
}
