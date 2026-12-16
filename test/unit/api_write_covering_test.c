/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* PUT /lights/<id>/state of a window covering and of a warning device (src/api_write/
   api_write_covering.c, api_write_warning.c) through the REST API's dispatch, as deCONZ v2's
   setWindowCoveringState and setWarningDeviceState answer them: a covering's one of stop, lift
   and open, then tilt and alert, every fault listed and nothing sent; a siren's alert and ontime as
   one Start Warning. */

#include "harness.h"
#include "harness_atoms.h"
#include "harness_rest.h"
#include "rest_lights_api.h"
#include "u_sstream_ex.h"
#include "dc_mem.h"

#define TEST_COVERING 0x00212EFFFF0012ABu
#define TEST_SIREN 0x00212EFFFF0012ACu
#define TEST_ITEM_MAX 8

typedef struct TestItem
{
    const char *name;
    const char *datatype;
} TestItem;

static const TestItem s_covering[] = {
    { "state/reachable", "Bool" }, { "state/open", "Bool" }, { "state/lift", "UInt8" }, { "state/tilt", "UInt8" },
    { "state/bri", "UInt8" },      { "state/sat", "UInt8" }, { "state/on", "Bool" },    { "state/alert", "String" }
};

static const TestItem s_siren[] = { { "state/reachable", "Bool" }, { "state/alert", "String" } };

static Model s_model;
static Devices s_devices;
static ApiWrite s_write;
static ModelItemDef s_defs[2][TEST_ITEM_MAX];
static ModelItemSpec s_specs[2][TEST_ITEM_MAX];
static char s_sent[96];                 /* the request's commands, each name=first parameter[,second] */
static uint32_t s_requestId = 5;        /* 0: the request refused */

static void testEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static uint32_t testRequest(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                            uint32_t count, DeviceRefusal *refusal, uint32_t *refused)
{
    U_SStream ss;
    uint32_t i;
    uint32_t p;

    (void)refused;
    (void)context;
    (void)ieee;
    (void)resource;
    *refusal = DEVICE_REFUSED_FULL;
    U_sstream_init(&ss, s_sent, sizeof(s_sent));

    for (i = 0; i < count; i++)
    {
        if (i > 0)
            U_sstream_put_char(&ss, ' ');

        U_sstream_put_strn(&ss, commands[i].name.text, commands[i].name.length);

        for (p = 0; p < commands[i].paramCount; p++)
        {
            if (p == 0)
                U_sstream_put_char(&ss, '=');
            else
                U_sstream_put_char(&ss, ',');

            U_sstream_put_longlong(&ss, (long long)commands[i].params[p].value.number);
        }
    }

    return s_requestId;
}

static char s_item[32];                /* a request of an item's: its name=its text */

static DeviceRefusal s_itemRefusal;

static uint32_t testRequestItem(void *context, uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                                uint32_t count, DeviceRefusal *refusal)
{
    U_SStream ss;

    (void)context;
    (void)ieee;
    (void)resource;
    (void)count;

    if (s_itemRefusal != DEVICE_REFUSED_NONE)
    {
        *refusal = s_itemRefusal;
        return 0;
    }

    U_sstream_init(&ss, s_item, sizeof(s_item));
    U_sstream_put_strn(&ss, targets[0].name.text, targets[0].name.length);
    U_sstream_put_char(&ss, '=');
    U_sstream_put_strn(&ss, targets[0].value.text, targets[0].value.length);
    return 6;
}

static const ApiWriteSink s_sink = { .requestCommands = testRequest, .requestItems = testRequestItem };
static DdfItem s_alertWrite;            /* a siren's DDF write of state/alert */
static const ApiWriteInputs s_in = { .state = { .model = &s_model, .devices = &s_devices }, .sink = &s_sink };
static const RestReads s_reads = { .state = &s_in.state };
static HarnessRest s_rest = { .in = &s_in, .reads = &s_reads, .get = RestLightsApi_Get, .write = &s_write };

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

static ModelDevice *testLight(uint64_t ieee, const char *type, uint32_t which, uint32_t count)
{
    ModelResourceSpec resource;
    ModelGroupList first;
    ModelDevice *device;
    DcAtom atom = 0;

    (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(type, 40), &atom);
    Dc_memset(&resource, 0, sizeof(resource));
    resource.type = atom;
    resource.isLight = 1;
    resource.endpoint = 0x01;
    resource.itemCount = count;
    resource.items = s_specs[which];
    device = Model_Add(&s_model, ieee);
    CHECK(device && Model_MakeResources(&s_model, device, &resource, 1, 0, 1000, &first), type);
    return device;
}

static void testModel(void)
{
    ModelRestIds lights;
    ModelRestIds sensors;
    ModelSink sink;

    sink.event = testEvent;
    sink.context = 0;
    Model_Init(&s_model, &sink, Harness_Atoms());
    testSpecs(0, s_covering, sizeof(s_covering) / sizeof(s_covering[0]));
    testSpecs(1, s_siren, sizeof(s_siren) / sizeof(s_siren[0]));
    ModelRestIds_Init(&lights, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Init(&sensors, MODEL_REST_ID_AFTER_LARGEST);
    (void)ModelRestIds_Load(&lights, TEST_COVERING, 0x01, 0, 0, 3, DC_STR("Blind"));
    (void)ModelRestIds_Load(&lights, TEST_SIREN, 0x01, 0, 0, 4, DC_STR("Siren"));
    Model_RestoreRestIds(&s_model, &lights, &sensors);
    (void)testLight(TEST_COVERING, "Window covering device", 0, sizeof(s_covering) / sizeof(s_covering[0]));
    (void)testLight(TEST_SIREN, "Warning device", 1, sizeof(s_siren) / sizeof(s_siren[0]));
    s_devices.model = &s_model;
}

static int testPut(const char *path, const char *body, uint16_t status, const char *expected, const char *sent)
{
    s_sent[0] = '\0';
    return HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, path, body, status, expected) && Dc_streq(s_sent, sent);
}

static void testCovering(void)
{
    CHECK(testPut("/lights/3/state", "{\"lift\": 40}", 200, "[{\"success\":{\"/lights/3/state/lift\":40}}]", "lift=40"),
          "lift: Go To Lift Percentage");
    CHECK(testPut("/lights/3/state", "{\"open\": true}", 200, "[{\"success\":{\"/lights/3/state/open\":true}}]", "open") &&
              testPut("/lights/3/state", "{\"open\": false}", 200, "[{\"success\":{\"/lights/3/state/open\":false}}]",
                      "close"),
          "open true Up/Open, false Down/Close");
    CHECK(testPut("/lights/3/state", "{\"stop\": true, \"lift\": 10, \"open\": true, \"tilt\": 30}", 200,
                  "[{\"success\":{\"/lights/3/state/stop\":true}},{\"success\":{\"/lights/3/state/tilt\":30}}]",
                  "lift/stop tilt=30"),
          "stop before lift before open, tilt beside it, as deCONZ v2's");
    CHECK(testPut("/lights/3/state", "{\"lift\": \"stop\"}", 200, "[{\"success\":{\"/lights/3/state/stop\":true}}]",
                  "lift/stop") &&
              testPut("/lights/3/state", "{\"lift_inc\": 0}", 200, "[{\"success\":{\"/lights/3/state/stop\":true}}]",
                      "lift/stop"),
          "lift stop and lift_inc 0 a stop");
    CHECK(testPut("/lights/3/state", "{\"bri\": 127}", 200, "[{\"success\":{\"/lights/3/state/lift\":50}}]", "lift=50"),
          "bri a lift of bri * 100 / 254");
    CHECK(testPut("/lights/3/state", "{\"alert\": \"select\"}", 200, "[{\"success\":{\"/lights/3/state/alert\":\"select\"}}]",
                  "identify=2"),
          "alert select: an identify of 2 s");
    CHECK(testPut("/lights/3/state", "{\"on\": true, \"sat\": 127}", 200,
                  "[{\"success\":{\"/lights/3/state/open\":false}},{\"success\":{\"/lights/3/state/tilt\":50}}]",
                  "close tilt=50") &&
              testPut("/lights/3/state", "{\"bri\": 255}", 200, "[{\"success\":{\"/lights/3/state/lift\":100}}]",
                      "lift=100") &&
              testPut("/lights/3/state", "{\"bri\": \"stop\"}", 200, 0, "lift/stop") &&
              testPut("/lights/3/state", "{\"bri_inc\": 0}", 200, 0, "lift/stop"),
          "on true a close, sat a tilt, bri 255 a lift of 100, bri stop and bri_inc 0 a stop");
    CHECK(testPut("/lights/3/state", "{\"lift\": 101, \"tilt\": 10, \"lift_inc\": 5, \"alert\": \"blink\", \"speed\": 1}", 400,
                  "[{\"error\":{\"address\":\"/lights/3/state\",\"description\":\"invalid value, blink, for parameter, "
                  "alert\",\"type\":7}},"
                  "{\"error\":{\"address\":\"/lights/3/state\",\"description\":\"invalid value, 101, for parameter, "
                  "lift\",\"type\":7}},"
                  "{\"error\":{\"address\":\"/lights/3/state\",\"description\":\"invalid value, 5, for parameter, "
                  "lift_inc\",\"type\":7}},"
                  "{\"error\":{\"address\":\"/lights/3/state\",\"description\":\"parameter, speed, not available\","
                  "\"type\":6}}]",
                  ""),
          "every fault listed at the state, a key it has no item for not available, 400, nothing sent");
    s_requestId = 0;
    CHECK(testPut("/lights/3/state", "{\"lift\": 40}", 200,
                  "[{\"error\":{\"address\":\"/lights/3/state/lift\",\"description\":\"Internal error, 951\","
                  "\"type\":901}}]",
                  "lift=40"),
          "the request refused: bridge busy in the success's place");
    s_requestId = 5;
}

static void testSiren(void)
{
    CHECK(testPut("/lights/4/state", "{\"alert\": \"lselect\", \"ontime\": 20}", 200,
                  "[{\"success\":{\"/lights/4/state/alert\":\"lselect\"}}]", "warning=23,20"),
          "lselect for its ontime: Start Warning, options 0x17, 20 s");
    CHECK(testPut("/lights/4/state", "{\"alert\": \"blink\"}", 200, "[{\"success\":{\"/lights/4/state/alert\":\"blink\"}}]",
                  "warning=4,300") &&
              testPut("/lights/4/state", "{\"alert\": \"select\", \"ontime\": 20}", 200, 0, "warning=23,1") &&
              testPut("/lights/4/state", "{\"alert\": \"none\"}", 200, 0, "warning=0,0"),
          "blink 300 s without ontime; select 1 s whatever ontime; none stops");
    CHECK(testPut("/lights/4/state", "{\"alert\": \"lselect\", \"ontime\": 0}", 200, 0, "warning=23,300") &&
              testPut("/lights/4/state", "{\"alert\": \"all\", \"ontime\": 7}", 200, 0, "warning=23,7") &&
              testPut("/lights/4/state", "{\"ontime\": 0}", 400,
                      "[{\"error\":{\"address\":\"/lights/4/state\",\"description\":\"missing parameter to set "
                      "warning device state\",\"type\":5}}]",
                      ""),
          "an ontime of 0 none, as deCONZ v2 takes only one above it; all for its ontime");
    s_requestId = 0;
    CHECK(testPut("/lights/4/state", "{\"alert\": \"select\"}", 200,
                  "[{\"error\":{\"address\":\"/lights/4/state/alert\",\"description\":\"Internal error, 951\","
                  "\"type\":901}}]",
                  "warning=23,1"),
          "the request refused: bridge busy at the alert, 200, as deCONZ v2's");
    s_requestId = 5;
    CHECK(testPut("/lights/4/state", "{\"ontime\": 20}", 400,
                  "[{\"error\":{\"address\":\"/lights/4/state\",\"description\":\"missing parameter, alert, for "
                  "parameter, ontime\",\"type\":5}}]",
                  ""),
          "ontime alone: missing alert");
    CHECK(testPut("/lights/4/state", "{\"alert\": \"breathe\", \"on\": true}", 400,
                  "[{\"error\":{\"address\":\"/lights/4/state/alert\",\"description\":\"invalid value, breathe, for "
                  "parameter, alert\",\"type\":7}},"
                  "{\"error\":{\"address\":\"/lights/4/state\",\"description\":\"parameter, on, not available\","
                  "\"type\":6}}]",
                  ""),
          "an alert not a siren's, and any other key: each its fault, 400");

    s_alertWrite.write.fn = DDF_FN_ZCL_CMD;
    s_devices.items[Model_ItemOf(&s_model, Model_ByIeee(&s_model, TEST_SIREN), 0, "state/alert") - s_model.items].ddf =
        &s_alertWrite;
    CHECK(testPut("/lights/4/state", "{\"alert\": \"select\"}", 200, "[{\"success\":{\"/lights/4/state/alert\":\"select\"}}]",
                  "") &&
              Dc_streq(s_item, "state/alert=select") &&
              testPut("/lights/4/state", "{\"alert\": \"lselect\"}", 200, 0, "warning=23,300"),
          "a siren whose DDF writes state/alert: select through its write, as deCONZ v2's state change; lselect a "
          "Start Warning still");
    s_itemRefusal = DEVICE_REFUSED_FULL;
    CHECK(testPut("/lights/4/state", "{\"alert\": \"none\"}", 200,
                  "[{\"error\":{\"address\":\"/lights/4/state/alert\",\"description\":\"Internal error, 951\","
                  "\"type\":901}}]",
                  ""),
          "its write refused: its verdict, no Start Warning in its place");
    s_itemRefusal = DEVICE_REFUSED_NONE;
}

int main(void)
{
    testModel();
    testCovering();
    testSiren();
    return Harness_Finish("unit.api_write_covering");
}
