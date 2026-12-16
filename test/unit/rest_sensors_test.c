/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_sensors: /sensors as deCONZ v2's sensorToMap writes it, for a weather sensor's
   temperature and a switch made from typed items: its members in a QMap's order, attr/ at
   the top, ep, deCONZ v2's config.on where its DDF gives none, a switch's mode, an unset value
   null, state.lastupdated "none" or its state items' last heard to the millisecond, the
   etag; its changed, added and deleted events; a sensor by its id or its uniqueid; every
   sensor by its id's text, none of a device with no model id; the paths of /sensors. */

#include <string.h>
#include "harness.h"
#include "harness_atoms.h"
#include "harness_rest.h"
#include "rest_sensors_api.h"
#include "rest_resource_json.h"
#include "rest_sensors.h"
#include "dc_mem.h"

#define TEST_WEATHER 0x00158D000171F3ACu
#define TEST_ITEM_MAX 8
#define TEST_WALL_MS 1795523317123u     /* 2026-11-24T12:28:37.123 */
#define TEST_NOW_MS 60000u

typedef struct TestItem
{
    const char *name;
    const char *datatype;
    const char *value;              /* 0: left unset */
} TestItem;

static const TestItem s_temperature[] = {
    { "attr/name", "String", 0 },
    { "attr/modelid", "String", "lumi.weather" },
    { "state/temperature", "Int16", "2120" },
    { "config/battery", "UInt8", "90" },
    { "config/offset", "Int16", "0" },
};

static const TestItem s_switch[] = {
    { "attr/name", "String", 0 },
    { "attr/modelid", "String", "lumi.weather" },
    { "state/buttonevent", "UInt32", 0 },
    { "config/delay", "UInt16", 0 },
    { "config/lock", "Bool", 0 },
};

static Model s_model;
static ApiWrite s_action;
static ModelItemDef s_defs[2][TEST_ITEM_MAX];
static ModelItemSpec s_specs[2][TEST_ITEM_MAX];
static char s_json[8192];
static ModelDevice *s_device;

static void testEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static void testSpecs(uint32_t which, const TestItem *items, uint32_t count)
{
    DcAtom name;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        name = 0;
        (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(items[i].name, 40), &name);
        ModelItem_Define(&s_defs[which][i], name, items[i].datatype);
        s_specs[which][i].def = Model_DefineItem(&s_model, &s_defs[which][i]);
        s_specs[which][i].isPublic = 1;
        s_specs[which][i].refreshS = -1;
    }
}

static void testSet(uint32_t r, const TestItem *items, uint32_t count)
{
    const ModelResource *resource = &s_model.resources[s_device->firstResource + r];
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (items[i].value)
            (void)ModelItem_SetText(&s_model.items[resource->firstItem + i], DcStr_Bounded(items[i].value, 40));
    }
}

static void testModel(void)
{
    ModelResourceSpec resources[2];
    ModelRestIds lights;
    ModelRestIds sensors;
    ModelGroupList first;
    ModelSink sink;
    DcAtom temperature = 0;
    DcAtom button = 0;

    sink.event = testEvent;
    sink.context = 0;
    Model_Init(&s_model, &sink, Harness_Atoms());
    Dc_memset(s_specs, 0, sizeof(s_specs));
    testSpecs(0, s_temperature, sizeof(s_temperature) / sizeof(s_temperature[0]));
    testSpecs(1, s_switch, sizeof(s_switch) / sizeof(s_switch[0]));
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("ZHATemperature"), &temperature);
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("ZHASwitch"), &button);

    Dc_memset(resources, 0, sizeof(resources));
    resources[0].type = temperature;
    resources[0].endpoint = 0x01;
    resources[0].hasCluster = 1;
    resources[0].cluster = 0x0402;
    resources[0].itemCount = sizeof(s_temperature) / sizeof(s_temperature[0]);
    resources[0].items = s_specs[0];
    resources[1].type = button;
    resources[1].endpoint = 0x02;
    resources[1].hasCluster = 1;
    resources[1].cluster = 0x0006;
    resources[1].itemCount = sizeof(s_switch) / sizeof(s_switch[0]);
    resources[1].items = s_specs[1];

    /* the temperature's row kept at 4; the switch drawn after it, 5 */
    ModelRestIds_Init(&lights, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Init(&sensors, MODEL_REST_ID_AFTER_LARGEST);
    (void)ModelRestIds_Load(&sensors, TEST_WEATHER, 0x01, 1, 0x0402, 4, DC_STR("Hall"));
    Model_RestoreRestIds(&s_model, &lights, &sensors);
    s_device = Model_Add(&s_model, TEST_WEATHER);
    CHECK(s_device && Model_MakeResources(&s_model, s_device, resources, 2, 0, 1000, &first),
          "a weather sensor's temperature and a switch");

    if (!s_device)
        return;

    testSet(0, s_temperature, sizeof(s_temperature) / sizeof(s_temperature[0]));
    testSet(1, s_switch, sizeof(s_switch) / sizeof(s_switch[0]));
}

static ModelItemDef s_virtualDefs[2];

/* a CLIPGenericFlag type and a sensor of it kept, its row's JSON as deCONZ v2 writes it */
static void testVirtual(void)
{
    ModelVirtualSpec spec;
    ModelDbVirtual kept;
    DcAtom name = 0;

    Dc_memset(&spec, 0, sizeof(spec));
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("CLIPGenericFlag"), &spec.type);
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("config/on"), &name);
    ModelItem_Define(&s_virtualDefs[0], name, "Bool");
    spec.items[0].def = Model_DefineItem(&s_model, &s_virtualDefs[0]);
    spec.items[0].isPublic = 1;
    spec.items[0].defaultValue.kind = MODEL_VALUE_BOOL;
    spec.items[0].defaultValue.number = 1;
    name = 0;
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("state/flag"), &name);
    ModelItem_Define(&s_virtualDefs[1], name, "Bool");
    spec.items[1].def = Model_DefineItem(&s_model, &s_virtualDefs[1]);
    spec.items[1].isPublic = 1;
    spec.itemCount = 2;
    CHECK(ModelVirtuals_Define(&s_model.virtuals, &spec), "a virtual type defined");

    Dc_memset(&kept, 0, sizeof(kept));
    kept.id = 20;
    (void)DC_TEXT_SET(kept.type, DC_STR("CLIPGenericFlag"));
    (void)DC_TEXT_SET(kept.name, DC_STR("Away"));
    (void)DC_TEXT_SET(kept.modelId, DC_STR("flag"));
    (void)DC_TEXT_SET(kept.manufacturer, DC_STR("Phoscon"));
    (void)DC_TEXT_SET(kept.swVersion, DC_STR("1.0"));
    (void)DC_TEXT_SET(kept.uniqueId, DC_STR("clip-away-flag"));
    Dc_memcpy(kept.state, "{\"flag\":true,\"lastupdated\":null}", 32);
    Dc_memcpy(kept.config, "{\"extra\":5,\"on\":false}", 23);
    Model_RestoreVirtuals(&s_model, &kept, 1);
    CHECK(ModelVirtuals_ByIdConst(&s_model.virtuals, 20) != 0, "the kept virtual sensor restored at its id");
}

static int testSensor(uint16_t id)
{
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    return RestSensors_Sensor(&s_model, id, TEST_NOW_MS, TEST_WALL_MS, &out) && JsonWrite_Finish(&out, &text) == DC_OK;
}

/* s_json is before, an etag of 32 hex digits, then after */
static int testAround(const char *before, const char *after)
{
    size_t length = strlen(before);
    uint32_t i;

    if (strncmp(s_json, before, length) != 0)
        return 0;

    for (i = 0; i < 32; i++)
    {
        char c = s_json[length + i];

        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return 0;
    }

    return strcmp(s_json + length + 32, after) == 0;
}

static void testOneSensor(void)
{
    CHECK(testSensor(4) && testAround("{\"config\":{\"battery\":90,\"offset\":0,\"on\":true},\"ep\":1,\"etag\":\"",
                                      "\",\"modelid\":\"lumi.weather\",\"name\":\"Hall\",\"state\":{\"lastupdated\":"
                                      "\"none\",\"temperature\":2120},\"type\":\"ZHATemperature\",\"uniqueid\":"
                                      "\"00:15:8d:00:01:71:f3:ac-01-0402\"}"),
          "GET /sensors/<id>: config with deCONZ v2's on, ep, its kept name, lastupdated none while nothing was heard");
    CHECK(testSensor(5) && testAround("{\"config\":{\"delay\":null,\"lock\":null,\"on\":true},\"ep\":2,\"etag\":\"",
                                      "\",\"mode\":1,\"modelid\":\"lumi.weather\",\"name\":\"Switch 5\",\"state\":"
                                      "{\"buttonevent\":null,\"lastupdated\":\"none\"},\"type\":\"ZHASwitch\","
                                      "\"uniqueid\":\"00:15:8d:00:01:71:f3:ac-02-0006\"}"),
          "a switch: deCONZ v2's mode 1, its drawn id and name, an unset value null");
    CHECK(!testSensor(6) && !testSensor(0), "an id no sensor has");
}

static void testVirtualSensor(void)
{
    CHECK(testSensor(20) && testAround("{\"config\":{\"on\":false},\"etag\":\"",
                                       "\",\"manufacturername\":\"Phoscon\",\"modelid\":\"flag\",\"name\":\"Away\","
                                       "\"state\":{\"flag\":true,\"lastupdated\":\"none\"},\"swversion\":\"1.0\","
                                       "\"type\":\"CLIPGenericFlag\",\"uniqueid\":\"clip-away-flag\"}"),
          "a virtual sensor: its row's values, its own names, no ep, a key of no item of its type left");
    CHECK(Model_PathRestId(&s_model, MODEL_REST_KIND_SENSORS, DC_STR("CLIP-AWAY-FLAG")) == 0 &&
              Model_PathRestId(&s_model, MODEL_REST_KIND_SENSORS, DC_STR("clip-away-flag-of-26-chars")) == 0,
          "a uniqueid shorter than deCONZ v2's least is no uniqueid, as deCONZ v2's getSensor reads it");
}

static void testLastUpdated(void)
{
    ModelItem *item = &s_model.items[s_model.resources[s_device->firstResource].firstItem + 2];

    item->isHeard = 1;
    item->heardAtMs = TEST_NOW_MS - 500u;
    CHECK(testSensor(4) && strstr(s_json, "\"lastupdated\":\"2026-11-24T12:28:36.623\"") != 0,
          "lastupdated: its state item heard 500 ms ago, in UTC to the millisecond");
    item->isHeard = 0;
}

static int testSensorEvent(uint16_t id, const char *part, const char *expected)
{
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    return RestSensors_Event(&s_model, id, part, TEST_NOW_MS, TEST_WALL_MS, &out) &&
           JsonWrite_Finish(&out, &text) == DC_OK && strcmp(s_json, expected) == 0;
}

/* deCONZ v2's changed events of a sensor, as its stream sends them: state, config and attr,
   each its object, the keys in a QMap's order */
static void testEvents(void)
{
    CHECK(testSensorEvent(4, "state", "{\"e\":\"changed\",\"id\":\"4\",\"r\":\"sensors\",\"state\":"
                                      "{\"lastupdated\":\"none\",\"temperature\":2120},\"t\":\"event\","
                                      "\"uniqueid\":\"00:15:8d:00:01:71:f3:ac-01-0402\"}"),
          "a state event: its whole state, lastupdated with it");
    CHECK(testSensorEvent(4, "config", "{\"config\":{\"battery\":90,\"offset\":0,\"on\":true},\"e\":\"changed\","
                                       "\"id\":\"4\",\"r\":\"sensors\",\"t\":\"event\","
                                       "\"uniqueid\":\"00:15:8d:00:01:71:f3:ac-01-0402\"}"),
          "a config event, config first");
    CHECK(testSensorEvent(5, "attr", "{\"attr\":{\"modelid\":\"lumi.weather\",\"name\":\"Switch 5\","
                                     "\"type\":\"ZHASwitch\",\"uniqueid\":\"00:15:8d:00:01:71:f3:ac-02-0006\"},"
                                     "\"e\":\"changed\",\"id\":\"5\",\"r\":\"sensors\",\"t\":\"event\","
                                     "\"uniqueid\":\"00:15:8d:00:01:71:f3:ac-02-0006\"}"),
          "an attr event: its items at the top, its type and uniqueid");
    CHECK(!testSensorEvent(9, "state", ""), "no event of an id no sensor has");
}

/* deCONZ v2's added and deleted events of a sensor: its whole object under "sensor", after r */
static void testPresence(void)
{
    static const char before[] = "{\"e\":\"added\",\"id\":\"5\",\"r\":\"sensors\",\"sensor\":{\"config\":";
    static const char after[] = "},\"t\":\"event\",\"uniqueid\":\"00:15:8d:00:01:71:f3:ac-02-0006\"}";
    JsonWrite out;
    DcStr text;
    size_t length;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    CHECK(RestSensors_Added(&s_model, 5, TEST_NOW_MS, TEST_WALL_MS, &out) && JsonWrite_Finish(&out, &text) == DC_OK,
          "an added event written");
    length = strlen(s_json);
    CHECK(strncmp(s_json, before, sizeof(before) - 1) == 0 && length > sizeof(after) &&
              strcmp(s_json + length - (sizeof(after) - 1), after) == 0 && strstr(s_json, "\"mode\":1") != 0,
          "added: e, id, r, then the sensor's whole object, then t and its uniqueid");

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    CHECK(RestResource_Deleted(&s_model, MODEL_REST_KIND_SENSORS, 4, "sensors", &out) &&
          JsonWrite_Finish(&out, &text) == DC_OK &&
          strcmp(s_json, "{\"e\":\"deleted\",\"id\":\"4\",\"r\":\"sensors\",\"t\":\"event\","
                         "\"uniqueid\":\"00:15:8d:00:01:71:f3:ac-01-0402\"}") == 0,
          "deleted: its id and uniqueid");
    JsonWrite_Init(&out, s_json, sizeof(s_json));
    CHECK(!RestResource_Deleted(&s_model, MODEL_REST_KIND_LIGHTS, 4, "lights", &out), "no light of a sensor's id");
}

/* the device layer of the writes' tests: config/delay its DDF writes to the device, config/battery
   and config/lock ones it parses from it; the writer sets any other on the model at once */
static Devices s_devices;
static DdfItem s_writtenItem;
static DdfItem s_parsedItem;
static char s_target[32];
static double s_targetValue;
static char s_command[16];
static uint32_t s_commandId = 8;        /* 0: the request refused */
static DeviceRefusal s_commandRefusal = DEVICE_REFUSED_NO_COMMAND;

static void testDevices(void)
{
    const ModelItem *item;
    uint32_t i;

    s_devices.model = &s_model;
    s_writtenItem.write.fn = DDF_FN_SCRIPTED;
    s_parsedItem.parse.fn = DDF_FN_SCRIPTED;

    for (i = 0; i < s_model.itemCount; i++)
    {
        item = &s_model.items[i];

        if (DcStr_EqualText(DcAtoms_Text(s_model.atoms, item->def->name), "config/delay"))
            s_devices.items[i].ddf = &s_writtenItem;
        else if (DcStr_EqualText(DcAtoms_Text(s_model.atoms, item->def->name), "config/battery") ||
                 DcStr_EqualText(DcAtoms_Text(s_model.atoms, item->def->name), "config/lock"))
            s_devices.items[i].ddf = &s_parsedItem;
    }
}

static uint32_t testRequest(void *context, uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                            uint32_t count, DeviceRefusal *refusal)
{
    uint32_t length;

    (void)context;
    (void)ieee;
    (void)resource;
    (void)refusal;

    if (count != 1)
        return 0;

    length = targets[0].name.length;

    if (length > sizeof(s_target) - 1)
        length = sizeof(s_target) - 1;

    Dc_memcpy(s_target, targets[0].name.text, length);
    s_target[length] = '\0';
    s_targetValue = targets[0].value.number;
    return 7;
}

static uint32_t testCommands(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                             uint32_t count, DeviceRefusal *refusal, uint32_t *refused)
{
    uint32_t length = commands[0].name.length;

    (void)refused;
    (void)context;
    (void)ieee;
    (void)resource;
    *refusal = s_commandRefusal;

    if (count != 1 || length > sizeof(s_command) - 1)
        return 0;

    Dc_memcpy(s_command, commands[0].name.text, length);
    s_command[length] = '\0';
    return s_commandId;
}

static ModelItem *testItem(uint32_t r, const char *name)
{
    const ModelResource *resource = &s_model.resources[s_device->firstResource + r];
    uint32_t i;

    for (i = 0; i < resource->itemCount; i++)
    {
        if (DcStr_EqualText(DcAtoms_Text(s_model.atoms, s_model.items[resource->firstItem + i].def->name), name))
            return &s_model.items[resource->firstItem + i];
    }

    return 0;
}

static ModelItemResult testWriterSet(void *context, uint64_t ieee, uint32_t resource, const char *name,
                                     const ModelValue *value)
{
    ModelItem *item = testItem(resource, name);

    (void)context;
    (void)ieee;

    if (!item)
        return MODEL_ITEM_REFUSED;

    return ModelItem_Set(item, value);
}

static ModelItemResult testSetVirtual(void *context, uint16_t id, const char *name, const ModelValue *value)
{
    DcAtom atom = 0;

    (void)context;

    if (DcAtoms_Find(Harness_Atoms(), DcStr_Bounded(name, 40), &atom) != DC_OK)
        return MODEL_ITEM_REFUSED;

    return Model_SetVirtualItem(&s_model, id, atom, value);
}

static ModelItemResult testNameVirtual(void *context, uint16_t id, DcStr name)
{
    ModelVirtual *virtual = ModelVirtuals_ById(&s_model.virtuals, id);

    (void)context;

    if (!virtual || DC_TEXT_SET(virtual->name, name) != DC_OK)
        return MODEL_ITEM_REFUSED;

    return MODEL_ITEM_CHANGED;
}

static uint16_t testAddVirtual(void *context, DcStr type, DcStr uniqueId, DcStr name, DcStr modelId, DcStr manufacturer,
                               DcStr swVersion)
{
    DcAtom atom = 0;

    (void)context;
    (void)DcAtoms_Find(Harness_Atoms(), type, &atom);
    return Model_AddVirtual(&s_model, atom, uniqueId, name, modelId, manufacturer, swVersion);
}

static DcStatus testDeleteVirtual(void *context, uint16_t id)
{
    (void)context;
    Model_DeleteVirtual(&s_model, id);
    return DC_OK;
}

static int s_hidden;
static int s_devicesDeleted;

static int s_isHideBusy;

static DcStatus testHideSensor(void *context, uint64_t ieee, uint32_t resource)
{
    (void)context;

    if (s_isHideBusy)
        return DC_ERR_NO_SPACE;

    if (Model_HideSensor(&s_model, Model_ByIeee(&s_model, ieee), resource) == 0)
        return DC_ERR_NOT_FOUND;

    s_hidden++;
    return DC_OK;
}

static DcStatus testDeleteDevice(void *context, uint64_t ieee)
{
    (void)context;
    (void)ieee;
    s_devicesDeleted++;
    return DC_OK;
}

static const ApiWriteSink s_sink = { .requestCommands = testCommands,
                                         .requestItems = testRequest,
                                         .setItem = testWriterSet,
                                         .setVirtual = testSetVirtual,
                                         .nameVirtual = testNameVirtual,
                                         .addVirtual = testAddVirtual,
                                         .deleteVirtual = testDeleteVirtual,
                                         .hideSensor = testHideSensor,
                                         .deleteDevice = testDeleteDevice };
static const ApiWriteInputs s_in = { .state = { .model = &s_model, .devices = &s_devices },
                                       .sink = &s_sink };

static RestAnswer s_answer;

static const RestReads s_reads = { .state = &s_in.state };
static HarnessRest s_rest = { .in = &s_in, .reads = &s_reads, .get = RestSensorsApi_Get,
                              .write = &s_action };

/* GET /sensors/<uniqueid> of sensor 4, a device's: 1 when it answers as GET /sensors/4 does */
static int testByUniqueId(void)
{
    static char byId[HARNESS_REST_JSON_MAX];

    if (!HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/sensors/4", "", 200, 0))
        return 0;

    Dc_memcpy(byId, s_rest.json, sizeof(byId));
    return HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/sensors/00:15:8d:00:01:71:f3:ac-01-0402", "", 200, 0) &&
           strcmp(s_rest.json, byId) == 0;
}

/* A PUT of config at path answered expected, command the one it sent ("": none): 1 when both are */
static int testLockPut(const char *path, const char *body, const char *expected, const char *command)
{
    s_command[0] = '\0';
    return HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, path, body, 200, expected) && strcmp(s_command, command) == 0;
}

/* config/lock, which the DDF parses and writes none of, by the commands lock and unlock, as deCONZ
   v2 sends Lock Door and Unlock Door; written through the DDF's write where it has one */
static void testLock(void)
{
    CHECK(testLockPut("/sensors/5/config", "{\"lock\": true}", "[{\"success\":{\"/sensors/5/config/lock\":true}}]",
                      "lock") &&
              testLockPut("/sensors/5/config", "{\"lock\": false}",
                          "[{\"success\":{\"/sensors/5/config/lock\":false}}]", "unlock"),
          "lock true the command lock, false unlock, each its success at once, as deCONZ v2's");
    CHECK(testLockPut("/sensors/00:15:8d:00:01:71:f3:ac-02-0006/config", "{\"lock\": true}",
                      "[{\"success\":{\"/sensors/00:15:8d:00:01:71:f3:ac-02-0006/config/lock\":true}}]", "lock"),
          "by its uniqueid: answered at it");
    CHECK(testLockPut("/sensors/5/config", "{\"lock\": 1}",
                      "[{\"error\":{\"address\":\"/sensors/5/config/lock\",\"description\":\"invalid value, 1, "
                      "for parameter, lock\",\"type\":7}}]",
                      "") &&
              testLockPut("/sensors/5/config", "{\"lock\": \"true\"}",
                          "[{\"error\":{\"address\":\"/sensors/5/config/lock\",\"description\":\"invalid value, "
                          "true, for parameter, lock\",\"type\":7}}]",
                          ""),
          "a lock of no bool: invalid value, nothing sent");
    s_commandId = 0;
    CHECK(testLockPut("/sensors/5/config", "{\"lock\": true}",
                      "[{\"error\":{\"address\":\"/sensors/5/config/lock\",\"description\":\"Could not set "
                      "attribute\",\"type\":608}}]",
                      "lock"),
          "the request refused, as of a lock that serves no Door Lock: deCONZ v2's answer of a task not queued");
    s_commandRefusal = DEVICE_REFUSED_FULL;
    CHECK(testLockPut("/sensors/5/config", "{\"lock\": true}",
                      "[{\"error\":{\"address\":\"/sensors/5/config/lock\",\"description\":\"Internal error, "
                      "951\",\"type\":901}}]",
                      "lock"),
          "no request free: bridge busy, as every config key's");
    s_commandRefusal = DEVICE_REFUSED_NO_COMMAND;
    s_commandId = 8;
    CHECK(testLockPut("/sensors/4/config", "{\"lock\": true}",
                      "[{\"error\":{\"address\":\"/sensors/4/config/lock\",\"description\":\"parameter, lock, "
                      "not available\",\"type\":6}}]",
                      ""),
          "a sensor without config/lock: not available");
    s_target[0] = '\0';
    CHECK(testLockPut("/sensors/5/config", "{\"lock\": true, \"delay\": 20}",
                      "[{\"success\":{\"/sensors/5/config/delay\":20}},"
                      "{\"success\":{\"/sensors/5/config/lock\":true}}]",
                      "lock") &&
              Dc_streq(s_target, "config/delay") && s_targetValue == 20,
          "lock beside another key: each its own, in a QMap's order, delay through its write, lock its command");
    CHECK(testLockPut("/sensors/5", "{\"config\": {\"lock\": false}}",
                      "[{\"success\":{\"/sensors/5/config/lock\":false}}]", "unlock"),
          "PUT /sensors/<id> with config: lock as PUT …/config takes it");

    s_devices.items[testItem(1, "config/lock") - s_model.items].ddf = &s_writtenItem;
    s_target[0] = '\0';
    CHECK(testLockPut("/sensors/5/config", "{\"lock\": true}", "[{\"success\":{\"/sensors/5/config/lock\":true}}]",
                      "") &&
              Dc_streq(s_target, "config/lock") && s_targetValue == 1,
          "a DDF that writes config/lock: a request of the item through its write, no command");
    s_devices.items[testItem(1, "config/lock") - s_model.items].ddf = &s_parsedItem;
}

/* PUT /sensors/<id>/config and PUT /sensors/<id> as deCONZ v2 answers them */
static void testWrites(void)
{
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/sensors/4", "", 200, 0) &&
              strstr(s_rest.json, "\"config\":") &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/sensors/99", "", 404, 0),
          "GET of a sensor, and of one there is not, through the REST API's dispatch");
    CHECK(testByUniqueId(), "a device's sensor by its uniqueid: the same answer as by its id");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/4/config",
                              "{\"offset\": 50, \"battery\": 10, \"nokey\": 1, \"on\": false}", 200,
                              "[{\"error\":{\"address\":\"/sensors/4/config/battery\",\"description\":\"parameter, "
                              "battery, not modifiable\",\"type\":8}},"
                              "{\"error\":{\"address\":\"/sensors/4/config/nokey\",\"description\":\"parameter, "
                              "nokey, not available\",\"type\":6}},{\"success\":{\"/sensors/4/config/offset\":50}},"
                              "{\"error\":{\"address\":\"/sensors/4/config/on\",\"description\":\"parameter, on, "
                              "not available\",\"type\":6}}]"),
          "config: each key in a QMap's order, the device's not modifiable, one not on it not available, 200");
    CHECK(testItem(0, "config/offset")->number == 50, "the stored one set at once");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/4/config", "{\"offset\": \"warm\"}", 200,
                              "[{\"error\":{\"address\":\"/sensors/4/config/offset\",\"description\":\"invalid "
                              "value, warm, for parameter, offset\",\"type\":7}}]"),
          "a value the item does not take: invalid value");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/00:15:8d:00:01:71:f3:ac-01-0402/config",
                              "{\"offset\": 40}", 200,
                              "[{\"success\":{\"/sensors/00:15:8d:00:01:71:f3:ac-01-0402/config/offset\":40}}]"),
          "written by its uniqueid: answered at it, as deCONZ v2 writes the path's id");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/5/config", "{\"delay\": 30}", 200,
                              "[{\"success\":{\"/sensors/5/config/delay\":30}}]") &&
              Dc_streq(s_target, "config/delay") && s_targetValue == 30,
          "one its DDF writes to the device: a request of it");
    testLock();
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/4/config", "[1]", 400,
                              "[{\"error\":{\"address\":\"/sensors/4/config\",\"description\":\"body contains "
                              "invalid JSON\",\"type\":2}}]"),
          "no object: invalid JSON");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/4", "{\"name\": \"Kitchen\"}", 200,
                              "[{\"success\":{\"/sensors/4/name\":\"Kitchen\"}}]") &&
              Dc_streq(DC_TEXT_GET(testItem(0, "attr/name")->text).text, "Kitchen"),
          "PUT /sensors/<id>: its name");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/4", "{\"name\": \"\"}", 400,
                              "[{\"error\":{\"address\":\"/sensors/4/name\",\"description\":\"invalid value, , for "
                              "parameter, name\",\"type\":7}}]"),
          "an empty name: invalid value, 400");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/4", "{\"modelid\": \"x\", \"name\": \"Y\"}", 400,
                              "[{\"error\":{\"address\":\"/sensors/4/modelid\",\"description\":\"parameter, "
                              "modelid, not modifiable\",\"type\":8}}]") &&
              Dc_streq(DC_TEXT_GET(testItem(0, "attr/name")->text).text, "Kitchen"),
          "an attribute: not modifiable, alone, nothing set");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/4", "{\"colour\": 1}", 400,
                              "[{\"error\":{\"address\":\"/sensors/4/colour\",\"description\":\"parameter, colour, "
                              "not available\",\"type\":6}}]"),
          "any other key: not available");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/4", "{\"config\": {\"offset\": -20}}", 200,
                              "[{\"success\":{\"/sensors/4/config/offset\":-20}}]") &&
              testItem(0, "config/offset")->number == -20,
          "config as PUT …/config takes it");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/9/config", "{}", 404, 0),
          "no such sensor: not available");
    (void)HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/4",
                              "{\"name\": \"Hall\", \"config\": {\"offset\": 0}}", 200, 0);
}

/* PUT /sensors/<id>/state of a device's sensor, and the search, as deCONZ v2 answers them */
static void testStateAndSearch(void)
{
    JsonWrite out;
    DcStr text;

    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/5/state", "{\"buttonevent\": 1002}", 200,
                              "[{\"success\":{\"/sensors/5/state/buttonevent\":1002}}]") &&
              testItem(1, "state/buttonevent")->number == 1002,
          "a switch's buttonevent set by the client");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/4/state", "{\"temperature\": 1}", 200, "[{}]") &&
              testItem(0, "state/temperature")->number == 2120,
          "another state key of a device's sensor left alone: nothing set, [{}]");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/4/state", "{\"buttonevent\": 1}", 400,
                              "[{\"error\":{\"address\":\"/sensors/4/state/buttonevent\","
                              "\"description\":\"parameter, buttonevent, not available\",\"type\":6}}]"),
          "a buttonevent the sensor has not: not available");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/5/state", "{\"bogus\": 1}", 400,
                              "[{\"error\":{\"address\":\"/sensors/5/state/bogus\",\"description\":\"parameter, "
                              "bogus, not available\",\"type\":6}}]"),
          "a key no state item has: not available");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/5/state", "{\"buttonevent\": \"x\"}", 400,
                              "[{\"error\":{\"address\":\"/sensors/5/state/buttonevent\",\"description\":\"invalid "
                              "value, x, for parameter, buttonevent\",\"type\":7}}]"),
          "a buttonevent of no whole number: invalid value");

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestSensors_New(&s_model, 0, 0, 0, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK && strcmp(s_json, "{\"lastscan\":\"none\"}") == 0,
          "GET /sensors/new before any search: none");
    RestSensors_Found(1, 5);
    RestSensors_Found(1, 5);
    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestSensors_New(&s_model, 1, 1, TEST_WALL_MS, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK &&
              strcmp(s_json, "{\"5\":{\"name\":\"Switch 5\"},\"lastscan\":\"active\"}") == 0,
          "a search open: what it found by id, its name, lastscan active");
    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestSensors_New(&s_model, 0, 1, TEST_WALL_MS, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK &&
              strcmp(s_json, "{\"5\":{\"name\":\"Switch 5\"},\"lastscan\":\"2026-11-24T12:28:37\"}") == 0,
          "closed, its start in UTC");
    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestSensors_New(&s_model, 0, 2, TEST_WALL_MS + 9000, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK &&
              strcmp(s_json, "{\"lastscan\":\"2026-11-24T12:28:46\"}") == 0,
          "a new search forgets what the last found");
}

/* a virtual sensor written, made and deleted, as deCONZ v2's CLIP sensors are */
static void testVirtualWrites(void)
{
    static const char guest[] = "{\"name\": \"Guest\", \"modelid\": \"guest\", \"swversion\": \"1\", "
                                "\"type\": \"CLIPGenericFlag\", \"uniqueid\": \"clip-guest\", "
                                "\"manufacturername\": \"Phoscon\", \"state\": {\"flag\": true}}";

    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/20/state", "{\"flag\": false}", 200,
                              "[{\"success\":{\"/sensors/20/state/flag\":false}}]"),
          "a virtual sensor's state set by the client");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/20/state", "{\"lux\": 1}", 400,
                              "[{\"error\":{\"address\":\"/sensors/20/state/lux\",\"description\":\"parameter, lux,"
                              " not available\",\"type\":6}}]"),
          "a state key its type has not: not available");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/20/config", "{\"on\": true}", 200,
                              "[{\"success\":{\"/sensors/20/config/on\":true}}]"),
          "its config set by the client");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/20", "{\"name\": \"Home\"}", 200,
                              "[{\"success\":{\"/sensors/20/name\":\"Home\"}}]") &&
              Dc_streq(DC_TEXT_GET(ModelVirtuals_ByIdConst(&s_model.virtuals, 20)->name).text, "Home"),
          "and its name");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/sensors", guest, 200, "[{\"success\":{\"id\":\"21\"}}]"),
          "POST /sensors with a body: a CLIP sensor made at the next id after the largest");
    CHECK(testSensor(21) && strstr(s_json, "\"state\":{\"flag\":true") && strstr(s_json, "\"name\":\"Guest\""),
          "its state and names as made");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/sensors", guest, 400,
                              "[{\"error\":{\"address\":\"/sensors\",\"description\":\"sensor with uniqueid, "
                              "clip-guest, already exists\",\"type\":100}}]"),
          "a uniqueid a sensor has: duplicate");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/sensors",
                              "{\"name\": \"Five\", \"modelid\": \"x\", \"swversion\": \"1\", \"type\": "
                              "\"CLIPGenericFlag\", \"uniqueid\": \"5\", \"manufacturername\": \"x\"}", 200,
                              "[{\"success\":{\"id\":\"22\"}}]"),
          "a uniqueid that reads as a sensor's id is no duplicate: uniqueids alone compared");
    Dc_memset(&s_answer, 0, sizeof(s_answer));
    JsonWrite_Init(&s_answer.json, s_json, sizeof(s_json));
    (void)HarnessRest_CallOne(&s_rest, HTTP_METHOD_DELETE, "sensors", 22, "", 0);
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/sensors", "{\"name\": \"x\"}", 400,
                              "[{\"error\":{\"address\":\"/sensors\",\"description\":\"invalid/missing parameters "
                              "in body\",\"type\":5}}]"),
          "a required key missing");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/sensors",
                              "{\"name\": \"x\", \"modelid\": \"x\", \"swversion\": \"1\", \"type\": \"ZHASwitch\","
                              " \"uniqueid\": \"x-1\", \"manufacturername\": \"x\"}", 501,
                              "[{\"error\":{\"address\":\"/sensors\",\"description\":\"Not allowed to create "
                              "sensor type\",\"type\":501}}]"),
          "a type not CLIP: not allowed");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/sensors",
                              "{\"name\": \"x\", \"modelid\": \"x\", \"swversion\": \"1\", \"type\": \"CLIPFoo\", "
                              "\"uniqueid\": \"x-1\", \"manufacturername\": \"x\"}", 400,
                              "[{\"error\":{\"address\":\"/sensors\",\"description\":\"invalid value, CLIPFoo, for "
                              "parameter, type\",\"type\":7}}]"),
          "a CLIP type no file has: invalid value");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/sensors",
                              "{\"name\": \"x\", \"modelid\": \"x\", \"swversion\": \"1\", \"type\": "
                              "\"CLIPGenericFlag\", \"uniqueid\": \"x-1\", \"manufacturername\": \"x\", \"state\": "
                              "{\"bogus\": 1}}", 400,
                              "[{\"error\":{\"address\":\"/sensors/bogus\",\"description\":\"parameter, bogus, not "
                              "available\",\"type\":6}}]") && !testSensor(22),
          "a state key deCONZ v2 does not take: not available, nothing made");
    Dc_memset(&s_answer, 0, sizeof(s_answer));
    JsonWrite_Init(&s_answer.json, s_json, sizeof(s_json));
    CHECK(HarnessRest_CallOne(&s_rest, HTTP_METHOD_DELETE, "sensors", 21, "", 0) && s_rest.answer.status == 200 &&
              !testSensor(21),
          "DELETE /sensors/<id> of a virtual sensor: gone");
    (void)HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/20", "{\"name\": \"Away\"}", 200, "");
    (void)HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/20/config", "{\"on\": false}", 200, "");
    (void)HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/sensors/20/state", "{\"flag\": true}", 200, "");
}

static void testList(void)
{
    JsonWrite out;
    DcStr text;
    DcAtom model = s_device->model;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestSensors_List(&s_model, TEST_NOW_MS, TEST_WALL_MS, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK && strncmp(s_json, "{\"20\":", 6) == 0 && !strstr(s_json, "\"4\":"),
          "GET /sensors: none of a device with no model id, as deCONZ v2's getAllSensors; the virtual one");

    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("lumi.weather"), &s_device->model);
    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestSensors_List(&s_model, TEST_NOW_MS, TEST_WALL_MS, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK && strncmp(s_json, "{\"20\":{\"config\":", 16) == 0 &&
              strstr(s_json, "},\"4\":{\"config\":") != 0 && strstr(s_json, "},\"5\":{\"config\":") != 0,
          "every sensor by its id's text, the virtual one among them");
    s_device->model = model;
}

/* DELETE /sensors/<id> of a device's sensor: a reset its device's, without one the sensor
   alone, hidden, back with a new id as its device announces again */
static void testDeviceSensorDelete(void)
{
    static const char badReset[] = "{\"reset\": \"x\"}";
    static const char reset[] = "{\"reset\": true}";

    Dc_memset(&s_answer, 0, sizeof(s_answer));
    JsonWrite_Init(&s_answer.json, s_json, sizeof(s_json));
    CHECK(HarnessRest_CallOne(&s_rest, HTTP_METHOD_DELETE, "sensors", 5, badReset, sizeof(badReset) - 1) &&
              s_rest.answer.status == 400 && s_hidden == 0 && s_devicesDeleted == 0,
          "a reset of no bool: invalid value, nothing deleted");
    Dc_memset(&s_answer, 0, sizeof(s_answer));
    JsonWrite_Init(&s_answer.json, s_json, sizeof(s_json));
    CHECK(HarnessRest_CallOne(&s_rest, HTTP_METHOD_DELETE, "sensors", 5, reset, sizeof(reset) - 1) &&
              s_rest.answer.status == 200 && s_devicesDeleted == 1 && s_hidden == 0,
          "a reset: its whole device deleted");
    Dc_memset(&s_answer, 0, sizeof(s_answer));
    JsonWrite_Init(&s_answer.json, s_json, sizeof(s_json));
    s_isHideBusy = 1;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_DELETE, "/sensors/5", "", 503,
                              "[{\"error\":{\"address\":\"/sensors\",\"description\":\"Internal error, 951\","
                              "\"type\":901}}]") && testSensor(5),
          "a delete the core refuses: p4's busy, deCONZ v2's internal error of a command not taken, the sensor kept");
    s_isHideBusy = 0;
    CHECK(HarnessRest_CallOne(&s_rest, HTTP_METHOD_DELETE, "sensors", 5, "", 0) && s_rest.answer.status == 200 &&
              s_hidden == 1 && !testSensor(5) && testSensor(4),
          "without one: the sensor alone, gone from /sensors, its device's others left");
    CHECK(Model_PathRestId(&s_model, MODEL_REST_KIND_SENSORS, DC_STR("00:15:8d:00:01:71:f3:ac-02-0006")) == 0 &&
              Model_HasSensorUid(&s_model, DC_STR("00:15:8d:00:01:71:f3:ac-02-0006")),
          "a hidden sensor's uniqueid: no REST id of it, though a sensor has it");
    CHECK(Model_UnhideSensors(&s_model, s_device) == 1 && s_model.resources[s_device->firstResource + 1].restId == 23 &&
              testSensor(23) && strstr(s_json, "\"type\":\"ZHASwitch\""),
          "its device announced again: back at a new id, its old one never given again");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_DELETE, "/sensors/00:15:8d:00:01:71:f3:ac-01-0402", "", 200,
                              "[{\"success\":{\"id\":\"00:15:8d:00:01:71:f3:ac-01-0402\"}}]") && !testSensor(4),
          "deleted by its uniqueid: its success that uniqueid, as deCONZ v2 writes the path's id");
}

int main(void)
{
    testModel();
    testDevices();
    testVirtual();

    if (s_device)
    {
        testVirtualSensor();
        testVirtualWrites();
        testVirtualSensor();
        testOneSensor();
        testLastUpdated();
        testWrites();
        testStateAndSearch();
        testEvents();
        testPresence();
        testList();
        testDeviceSensorDelete();
    }

    return Harness_Finish("unit.rest_sensors");
}
