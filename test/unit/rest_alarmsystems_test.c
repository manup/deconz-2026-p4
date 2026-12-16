/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_alarmsystems and src/api_write/api_write_alarm through the REST API's dispatch, as
   deCONZ v2's /alarmsystems answers them, alarm system 1 behind the sink: its object and
   events in a QMap's order; its name, its config and its code; an arm by its code; its devices, a
   keypad by IAS ACE, a sensor and a light by an arm mask; another id not there; and p4's fixes:
   every key checked before any is set, a value it holds taken, 400 for a bad name or arm mask, the
   code never in an answer. The hash is a stand-in. */

#include <string.h>
#include "harness.h"
#include "harness_atoms.h"
#include "harness_rest.h"
#include "rest_alarmsystems.h"
#include "rest_alarmsystems_api.h"
#include "dc_mem.h"

#define TEST_MOTION 0x00178801020021F4u
#define TEST_KEYPAD 0x00158D0001AABBCCu
#define TEST_PLUG 0xF0D1B8BE240AD56Au
#define TEST_MOTION_UID "00:17:88:01:02:00:21:f4-02-0406"
#define TEST_KEYPAD_UID "00:15:8d:00:01:aa:bb:cc-01-0501"
#define TEST_PLUG_UID "f0:d1:b8:be:24:0a:d5:6a-01"
#define TEST_CONFIG "\"config\":{\"armed_away_entry_delay\":120,\"armed_away_exit_delay\":120," \
                    "\"armed_away_trigger_duration\":120,\"armed_night_entry_delay\":120," \
                    "\"armed_night_exit_delay\":120,\"armed_night_trigger_duration\":120,\"armed_stay_entry_delay\":120," \
                    "\"armed_stay_exit_delay\":120,\"armed_stay_trigger_duration\":120,\"armmode\":\"disarmed\"," \
                    "\"configured\":false,\"disarmed_entry_delay\":0,\"disarmed_exit_delay\":0}"

static Model s_model;
static AlarmSystem s_alarm;
static ApiWrite s_write;
static ModelItemDef s_defs[3];
static ModelItemSpec s_specs[3];
static uint32_t s_nowMs = 1000;

static void testEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static uint32_t testHash(void *context, DcStr code, char *out, uint32_t cap)
{
    (void)context;

    if (code.length + 2 > cap)
        return 0;

    out[0] = 'H';
    out[1] = ':';
    Dc_memcpy(out + 2, code.text, code.length);
    return code.length + 2;
}

static int testVerify(void *context, DcStr hash, DcStr code)
{
    (void)context;
    return hash.length == code.length + 2 && memcmp(hash.text + 2, code.text, code.length) == 0;
}

static int testSetName(void *context, DcStr name)
{
    (void)context;
    return Alarm_SetName(&s_alarm, name);
}

static void testSetDelay(void *context, AlarmDelay delay, uint8_t seconds)
{
    (void)context;
    Alarm_SetDelay(&s_alarm, delay, seconds);
}

static AlarmRefusal testSetCode(void *context, DcStr code)
{
    (void)context;
    return Alarm_SetCode(&s_alarm, code);
}

static AlarmRefusal testArmSink(void *context, AlarmMode mode, DcStr code)
{
    (void)context;
    return Alarm_Arm(&s_alarm, mode, code, s_nowMs);
}

static AlarmRefusal testPutDevice(void *context, DcStr uniqueId, uint64_t ieee, uint32_t flags)
{
    (void)context;
    return Alarm_PutDevice(&s_alarm, uniqueId, ieee, flags);
}

static int testRemoveDevice(void *context, uint64_t ieee)
{
    (void)context;
    return Alarm_RemoveDevice(&s_alarm, ieee);
}

static const ApiWriteSink s_sink = { .setAlarmName = testSetName, .setAlarmDelay = testSetDelay,
                                     .setAlarmCode = testSetCode, .armAlarm = testArmSink,
                                     .putAlarmDevice = testPutDevice, .removeAlarmDevice = testRemoveDevice };
static const ApiWriteInputs s_in = { .state = { .model = &s_model, .alarm = &s_alarm }, .sink = &s_sink };
static const RestReads s_reads = { .state = &s_in.state };
static HarnessRest s_rest = { .in = &s_in, .reads = &s_reads, .get = RestAlarmSystemsApi_Get, .write = &s_write };

static void testSpec(uint32_t index, const char *name, const char *datatype)
{
    DcAtom atom = 0;

    (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(name, 40), &atom);
    ModelItem_Define(&s_defs[index], atom, datatype);
    s_specs[index].def = Model_DefineItem(&s_model, &s_defs[index]);
    s_specs[index].isPublic = 1;
    s_specs[index].refreshS = -1;
}

static ModelDevice *testDevice(uint64_t ieee, const char *type, int isLight, uint8_t endpoint, uint16_t cluster,
                               uint32_t spec)
{
    ModelResourceSpec resource;
    ModelGroupList first;
    ModelDevice *device;
    DcAtom atom = 0;

    (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(type, 40), &atom);
    Dc_memset(&resource, 0, sizeof(resource));
    resource.type = atom;
    resource.isLight = (uint8_t)isLight;
    resource.endpoint = endpoint;
    resource.hasCluster = (uint8_t)!isLight;
    resource.cluster = cluster;
    resource.itemCount = 1;
    resource.items = &s_specs[spec];
    device = Model_Add(&s_model, ieee);
    CHECK(device && Model_MakeResources(&s_model, device, &resource, 1, 0, 1000, &first), type);
    return device;
}

static void testInit(void)
{
    ModelRestIds lights;
    ModelRestIds sensors;
    ModelSink sink;
    AlarmSink alarmSink;
    ModelDevice *keypad;

    sink.event = testEvent;
    sink.context = 0;
    Model_Init(&s_model, &sink, Harness_Atoms());
    testSpec(0, "state/presence", "Bool");
    testSpec(1, "state/action", "String");
    testSpec(2, "state/on", "Bool");
    ModelRestIds_Init(&lights, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Init(&sensors, MODEL_REST_ID_AFTER_LARGEST);
    (void)ModelRestIds_Load(&sensors, TEST_MOTION, 0x02, 1, 0x0406, 6, DC_STR("Presence 6"));
    (void)ModelRestIds_Load(&sensors, TEST_KEYPAD, 0x01, 1, 0x0501, 7, DC_STR("Keypad"));
    (void)ModelRestIds_Load(&lights, TEST_PLUG, 0x01, 0, 0, 4, DC_STR("Plug"));
    Model_RestoreRestIds(&s_model, &lights, &sensors);
    (void)testDevice(TEST_MOTION, "ZHAPresence", 0, 0x02, 0x0406, 0);
    keypad = testDevice(TEST_KEYPAD, "ZHAAncillaryControl", 0, 0x01, 0x0501, 1);
    (void)testDevice(TEST_PLUG, "Smart plug", 1, 0x01, 0, 2);

    /* the keypad's endpoint sends IAS ACE */
    keypad->simpleCount = 1;
    keypad->simple[0].endpoint = 0x01;
    keypad->simple[0].outputCount = 1;
    keypad->simple[0].outputClusters[0] = 0x0501;

    alarmSink.hash = testHash;
    alarmSink.verify = testVerify;
    alarmSink.changed = 0;
    alarmSink.context = 0;
    Alarm_Init(&s_alarm, &alarmSink);
    Alarm_Start(&s_alarm, ALARM_START_NEW, s_nowMs);
}

static int testCall(HttpMethod method, const char *path, const char *body, uint16_t status, const char *expected)
{
    return HarnessRest_Answers(&s_rest, method, path, body, status, expected);
}

static void testGet(void)
{
    CHECK(testCall(HTTP_METHOD_GET, "/alarmsystems", "", 200,
                   "{\"1\":{" TEST_CONFIG ",\"devices\":{},\"name\":\"default\","
                   "\"state\":{\"armstate\":\"disarmed\",\"seconds_remaining\":0}}}"),
          "GET /alarmsystems: system 1, its config's members in a QMap's order, disarmed");
    CHECK(testCall(HTTP_METHOD_GET, "/alarmsystems/1", "", 200,
                   "{" TEST_CONFIG ",\"devices\":{},\"name\":\"default\","
                   "\"state\":{\"armstate\":\"disarmed\",\"seconds_remaining\":0}}"),
          "GET /alarmsystems/1: the system");
    CHECK(testCall(HTTP_METHOD_GET, "/alarmsystems/2", "", 404,
                   "[{\"error\":{\"address\":\"/alarmsystems/2\",\"description\":\"resource, /alarmsystems/2, not "
                   "available\",\"type\":3}}]"),
          "another id: not available");
    CHECK(testCall(HTTP_METHOD_POST, "/alarmsystems", "{}", 501, 0), "POST: 501, as deCONZ v2 makes none");
}

static void testName(void)
{
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1", "{\"name\": \"Haus\"}", 200,
                   "[{\"success\":{\"/alarmsystems/1/name\":\"Haus\"}}]") &&
              DcStr_EqualText(Alarm_Name(&s_alarm), "Haus"),
          "a name set");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1", "{\"name\": \"\"}", 400,
                   "[{\"error\":{\"address\":\"/alarmsystems/1/name\",\"description\":\"invalid value, , for "
                   "parameter, name\",\"type\":7}}]"),
          "an empty name: 400, where deCONZ v2 answers 404");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1",
                   "{\"name\": \"\xd0\x94\xd0\xbe\xd0\xbc\xd0\x94\xd0\xbe\xd0\xbc\xd0\x94\xd0\xbe\xd0\xbc"
                   "\xd0\x94\xd0\xbe\xd0\xbc\xd0\x94\xd0\xbe\xd0\xbc\xd0\x94\xd0\xbe\xd0\xbc"
                   "\xd0\x94\xd0\xbe\xd0\xbc\xd0\x94\xd0\xbe\xd0\xbc\xd0\x94\xd0\xbe\xd0\xbc"
                   "\xd0\x94\xd0\xbe\xd0\xbc\xd0\x94\xd0\xbe\"}", 200, 0) &&
              DcStr_Utf16Length(Alarm_Name(&s_alarm)) == 32 && Alarm_Name(&s_alarm).length == 64,
          "a name of 32 Cyrillic letters, 64 octets: taken whole");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1", "{\"name\": \"Haus\"}", 200, 0), "named Haus again");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1", "{\"foo\": 1, \"name\": \"Garten\"}", 404,
                   "[{\"error\":{\"address\":\"/alarmsystems/1/foo\",\"description\":\"parameter, foo, not "
                   "available\",\"type\":6}}]") &&
              DcStr_EqualText(Alarm_Name(&s_alarm), "Haus"),
          "a key not available: refused before the name is set");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/2", "{\"name\": \"x\"}", 404,
                   "[{\"error\":{\"address\":\"/alarmsystems/2\",\"description\":\"resource, /alarmsystems/2, not "
                   "available\",\"type\":3}}]") &&
              testCall(HTTP_METHOD_PUT, "/alarmsystems/x/config", "{\"code0\": \"1234\"}", 404,
                       "[{\"error\":{\"address\":\"/alarmsystems/x\",\"description\":\"resource, /alarmsystems/x, not "
                       "available\",\"type\":3}}]"),
          "another id, or no id: not available at the system's address, as deCONZ v2");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1", "x", 400,
                   "[{\"error\":{\"address\":\"/alarmsystems/1\",\"description\":\"body contains invalid JSON\","
                   "\"type\":2}}]"),
          "a body of no JSON");
}

static void testConfig(void)
{
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/config", "{\"code0\": \"1234\", \"armed_away_exit_delay\": 5}", 200,
                   "[{\"success\":{\"/alarmsystems/1/config/armed_away_exit_delay\":5}},"
                   "{\"success\":{\"/alarmsystems/1/config/configured\":true}}]") &&
              s_alarm.hasCode && s_alarm.delays[ALARM_DELAY_ARMED_AWAY_EXIT] == 5,
          "a delay and the code, in their names' order: configured");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/config", "{\"armed_away_exit_delay\": 5}", 200,
                   "[{\"success\":{\"/alarmsystems/1/config/armed_away_exit_delay\":5}}]"),
          "the value it holds: taken, where deCONZ v2 answers 503");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/config", "{\"armed_away_entry_delay\": 7, \"armmode\": \"x\"}",
                   404,
                   "[{\"error\":{\"address\":\"/alarmsystems/1/config/armmode\",\"description\":\"parameter, armmode, "
                   "not available\",\"type\":6}}]") &&
              s_alarm.delays[ALARM_DELAY_ARMED_AWAY_ENTRY] == 120,
          "armmode not written, and the key before it not set");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/config", "{\"alarmsystemid\": 2}", 404,
                   "[{\"error\":{\"address\":\"/alarmsystems/1/config/alarmsystemid\",\"description\":\"parameter, "
                   "alarmsystemid, not available\",\"type\":6}}]"),
          "alarmsystemid not written, where deCONZ v2 changes the system's id");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/config", "{\"armed_away_exit_delay\": 256}", 503,
                   "[{\"error\":{\"address\":\"/alarmsystems/1/config/armed_away_exit_delay\",\"description\":\"invalid "
                   "value, 256, for parameter, armed_away_exit_delay\",\"type\":7}}]"),
          "a delay past 255: 503, as deCONZ v2");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/config", "{\"code0\": \"123\"}", 400,
                   "[{\"error\":{\"address\":\"/alarmsystems/1/config/code0\",\"description\":\"invalid value for "
                   "parameter, code0\",\"type\":7}}]"),
          "a code of three: refused, the code not in the answer");
}

static void testArm(void)
{
    JsonWrite out;
    char text[1024];
    DcStr made;

    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/arm_away", "{\"code0\": \"0000\"}", 400,
                   "[{\"error\":{\"address\":\"/alarmsystems/1/code0\",\"description\":\"invalid value for parameter, "
                   "code0\",\"type\":7}}]"),
          "a code not the system's: refused, the code not in the answer");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/arm_away", "{\"x\": 1}", 400,
                   "[{\"error\":{\"address\":\"/alarmsystems/1\",\"description\":\"missing parameter, code0\","
                   "\"type\":5}}]") &&
              testCall(HTTP_METHOD_PUT, "/alarmsystems/1/arm_away", "{}", 400,
                       "[{\"error\":{\"address\":\"/alarmsystems/1\",\"description\":\"body contains invalid JSON\","
                       "\"type\":2}}]"),
          "no code: missing; an empty body: not JSON to deCONZ v2");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/arm_away", "{\"code0\": \"1234\"}", 200,
                   "[{\"success\":{\"/alarmsystems/1/config/armmode\":\"armed_away\"}}]"),
          "armed away by its code");
    CHECK(testCall(HTTP_METHOD_GET, "/alarmsystems/1", "", 200, 0) &&
              strstr(s_rest.json, "\"armmode\":\"armed_away\",\"configured\":true") &&
              strstr(s_rest.json, "\"state\":{\"armstate\":\"exit_delay\",\"seconds_remaining\":5}"),
          "its exit delay of 5 s shown");

    JsonWrite_Init(&out, text, sizeof(text));
    RestAlarmSystems_Event(&s_alarm, ALARM_PART_STATE, &out);
    CHECK(JsonWrite_Finish(&out, &made) == DC_OK &&
              DcStr_EqualText(made, "{\"e\":\"changed\",\"id\":\"1\",\"r\":\"alarmsystems\",\"state\":{\"armstate\":"
                                    "\"exit_delay\",\"seconds_remaining\":5},\"t\":\"event\"}"),
          "its state's changed event");
    JsonWrite_Init(&out, text, sizeof(text));
    RestAlarmSystems_Event(&s_alarm, ALARM_PART_ATTR, &out);
    CHECK(JsonWrite_Finish(&out, &made) == DC_OK &&
              DcStr_EqualText(made, "{\"attr\":{\"id\":\"1\",\"name\":\"Haus\"},\"e\":\"changed\",\"id\":\"1\","
                                    "\"r\":\"alarmsystems\",\"t\":\"event\"}"),
          "its attr's: id and name");

    CHECK(ApiWrite_Action(&s_write, &s_in, DC_STR("/api/KEY/alarmsystems/1/disarm"), DC_STR("PUT"),
                          DC_STR("{\"code0\": \"1234\"}")) &&
              s_alarm.mode == ALARM_MODE_DISARMED &&
              !ApiWrite_Action(&s_write, &s_in, DC_STR("/alarmsystems/1/arm_away"), DC_STR("PUT"),
                               DC_STR("{\"code0\": \"0000\"}")),
          "a rule's action: disarmed by its code, answered 200; another code not");
    CHECK(ApiWrite_Action(&s_write, &s_in, DC_STR("/alarmsystems/1/arm_away"), DC_STR("PUT"),
                          DC_STR("{\"code0\": \"1234\"}")) &&
              s_alarm.mode == ALARM_MODE_ARMED_AWAY,
          "and armed again, without /api and a key");
}

static void testDevices(void)
{
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/device/" TEST_MOTION_UID, "{\"armmask\": \"AS\"}", 200,
                   "[{\"success\":{\"added\":\"/alarmsystems/1/device/" TEST_MOTION_UID "\"}}]") &&
              Alarm_Device(&s_alarm, TEST_MOTION)->flags == (ALARM_FLAG_ARMED_AWAY | ALARM_FLAG_ARMED_STAY),
          "a sensor added by its arm mask");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/device/" TEST_KEYPAD_UID, "{}", 200,
                   "[{\"success\":{\"added\":\"/alarmsystems/1/device/" TEST_KEYPAD_UID "\"}}]") &&
              Alarm_Device(&s_alarm, TEST_KEYPAD)->flags == ALARM_FLAG_KEYPAD,
          "a keypad of IAS ACE added by an empty body");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/device/" TEST_PLUG_UID, "{\"armmask\": \"A\"}", 200, 0) &&
              Alarm_Device(&s_alarm, TEST_PLUG),
          "a light added by its uniqueid");
    CHECK(testCall(HTTP_METHOD_GET, "/alarmsystems/1", "", 200, 0) &&
              strstr(s_rest.json, "\"devices\":{\"" TEST_KEYPAD_UID "\":{\"armmask\":\"none\"},\"" TEST_MOTION_UID
                                  "\":{\"armmask\":\"AS\"},\"" TEST_PLUG_UID "\":{\"armmask\":\"A\"}}"),
          "the devices by their uniqueids' order, each its arm mask");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/device/" TEST_MOTION_UID, "{\"armmask\": \"X\"}", 400,
                   "[{\"error\":{\"address\":\"/alarmsystems/1/device/" TEST_MOTION_UID "/armmask\",\"description\":"
                   "\"invalid value, X, for parameter, armmask\",\"type\":7}}]") &&
              testCall(HTTP_METHOD_PUT, "/alarmsystems/1/device/" TEST_MOTION_UID, "{\"trigger\": \"state/presence\"}",
                       400,
                       "[{\"error\":{\"address\":\"/alarmsystems/1/device/" TEST_MOTION_UID "\",\"description\":"
                       "\"missing parameter, armmask\",\"type\":5}}]"),
          "a bad arm mask and none: 400, where deCONZ v2 answers 404");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/device/" TEST_MOTION_UID, "{}", 404,
                   "[{\"error\":{\"address\":\"/alarmsystems/1\",\"description\":"
                   "\"resource, /alarmsystems/1/device/" TEST_MOTION_UID ", not available\",\"type\":3}}]") &&
              testCall(HTTP_METHOD_PUT, "/alarmsystems/1/device/00:11:22:33:44:55:66:77-01", "{\"armmask\": \"A\"}",
                       404, 0),
          "a sensor of no keypad without a body, and no such device: not available, at the system's address as "
          "deCONZ v2's");
    CHECK(testCall(HTTP_METHOD_PUT, "/alarmsystems/1/device/" TEST_KEYPAD_UID, "{ }", 200, 0) &&
              testCall(HTTP_METHOD_PUT, "/alarmsystems/1/device/" TEST_KEYPAD_UID, "[]", 200, 0) &&
              testCall(HTTP_METHOD_PUT, "/alarmsystems/1/device/" TEST_KEYPAD_UID, "{", 400, 0),
          "a keypad's body any JSON of no key, as deCONZ v2 parses it; one that is no JSON refused");
    CHECK(testCall(HTTP_METHOD_DELETE, "/alarmsystems/1/device/" TEST_MOTION_UID, "", 200,
                   "[{\"success\":{\"removed\":\"/alarmsystems/1/device/" TEST_MOTION_UID "\"}}]") &&
              !Alarm_Device(&s_alarm, TEST_MOTION) &&
              testCall(HTTP_METHOD_DELETE, "/alarmsystems/1/device/" TEST_MOTION_UID, "", 404, 0),
          "a device removed, then not available");
}

int main(void)
{
    testInit();
    testGet();
    testName();
    testConfig();
    testArm();
    testDevices();
    return Harness_Finish("unit.rest_alarmsystems");
}
