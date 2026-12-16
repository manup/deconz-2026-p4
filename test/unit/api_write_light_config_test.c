/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* PUT /lights/<id>/config (src/api_write/api_write_light_config.c) through the REST API's dispatch,
   as deCONZ v2's setLightConfig answers it: each leaf of the body an item of the light's, the ones
   its DDF writes asked of the device, a startup's "previous" all ones, a startup ct within the
   light's range, a startup xy two items; a leaf the light has not not available, a value of the
   wrong kind invalid, groups not modifiable; a light without a DDF, or not reachable, refused whole. */

#include <string.h>
#include "harness.h"
#include "harness_atoms.h"
#include "harness_rest.h"
#include "rest_lights_api.h"
#include "dc_mem.h"

#define TEST_BULB 0x00212EFFFF0012ABu
#define TEST_ITEM_MAX 12

typedef struct TestItem
{
    const char *name;
    const char *datatype;
    const char *value;              /* 0: left unset */
    int isWritten;                  /* its DDF writes it to the device */
} TestItem;

static const TestItem s_items[] = {
    { "state/reachable", "Bool", "true", 0 },
    { "cap/color/ct/min", "UInt16", "153", 0 },
    { "cap/color/ct/max", "UInt16", "454", 0 },
    { "config/color/execute_if_off", "Bool", 0, 1 },
    { "config/bri/startup", "UInt8", 0, 1 },
    { "config/on/startup", "UInt8", 0, 1 },
    { "config/color/ct/startup", "UInt16", 0, 1 },
    { "config/color/xy/startup_x", "UInt16", 0, 1 },
    { "config/color/xy/startup_y", "UInt16", 0, 1 },
    { "config/locked", "Bool", 0, 0 },
    { "config/bri/min", "UInt8", 0, 1 },
    { "config/bri/onoff_transitiontime", "UInt16", 0, 1 }
};

static Model s_model;
static Devices s_devices;
static ApiWrite s_write;
static ModelItemDef s_defs[TEST_ITEM_MAX];
static ModelItemSpec s_specs[TEST_ITEM_MAX];
static DdfItem s_writtenItem;
static DdfDevice s_ddf;                 /* the light's DDF, which only needs to be one */
static ModelDevice *s_device;
static DeviceTarget s_targets[2];
static char s_names[2][40];
static uint32_t s_targetCount;
static uint32_t s_requests;
static DeviceRefusal s_refusal;

static void testEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static uint32_t testRequest(void *context, uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                            uint32_t count, DeviceRefusal *refusal)
{
    uint32_t i;

    (void)context;
    (void)ieee;
    (void)resource;
    s_targetCount = count;
    s_requests++;

    if (s_refusal != DEVICE_REFUSED_NONE)
    {
        *refusal = s_refusal;
        return 0;
    }

    for (i = 0; i < count && i < 2; i++)
    {
        Dc_memset(s_names[i], 0, sizeof(s_names[i]));
        Dc_memcpy(s_names[i], targets[i].name.text, targets[i].name.length);
        s_targets[i] = targets[i];
    }

    return 9;
}

static ModelItem *testItem(const char *name)
{
    return &s_model.items[Model_ItemOf(&s_model, s_device, 0, name) - s_model.items];
}

static ModelItemResult testSet(void *context, uint64_t ieee, uint32_t resource, const char *name,
                               const ModelValue *value)
{
    (void)context;
    (void)ieee;
    (void)resource;
    return ModelItem_Set(testItem(name), value);
}

static const ApiWriteSink s_sink = { .requestItems = testRequest, .setItem = testSet };
static const ApiWriteInputs s_in = { .state = { .model = &s_model, .devices = &s_devices }, .sink = &s_sink };
static const RestReads s_reads = { .state = &s_in.state };
static HarnessRest s_rest = { .in = &s_in, .reads = &s_reads, .get = RestLightsApi_Get, .write = &s_write };

static void testModel(void)
{
    ModelResourceSpec resource;
    ModelRestIds lights;
    ModelRestIds sensors;
    ModelGroupList first;
    ModelSink sink;
    DcAtom type = 0;
    DcAtom name;
    uint32_t i;

    sink.event = testEvent;
    sink.context = 0;
    Model_Init(&s_model, &sink, Harness_Atoms());
    Dc_memset(s_specs, 0, sizeof(s_specs));

    for (i = 0; i < sizeof(s_items) / sizeof(s_items[0]); i++)
    {
        name = 0;
        (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(s_items[i].name, 40), &name);
        ModelItem_Define(&s_defs[i], name, s_items[i].datatype);
        s_specs[i].def = Model_DefineItem(&s_model, &s_defs[i]);
        s_specs[i].isPublic = 1;
        s_specs[i].refreshS = -1;
    }

    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("Color light"), &type);
    Dc_memset(&resource, 0, sizeof(resource));
    resource.type = type;
    resource.isLight = 1;
    resource.endpoint = 0x01;
    resource.itemCount = sizeof(s_items) / sizeof(s_items[0]);
    resource.items = s_specs;
    ModelRestIds_Init(&lights, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Init(&sensors, MODEL_REST_ID_AFTER_LARGEST);
    (void)ModelRestIds_Load(&lights, TEST_BULB, 0x01, 0, 0, 8, DC_STR("Color light 8"));
    Model_RestoreRestIds(&s_model, &lights, &sensors);
    s_device = Model_Add(&s_model, TEST_BULB);
    CHECK(s_device && Model_MakeResources(&s_model, s_device, &resource, 1, 0, 1000, &first), "a colour light, 8");

    if (!s_device)
        return;

    for (i = 0; i < sizeof(s_items) / sizeof(s_items[0]); i++)
    {
        if (s_items[i].value)
            (void)ModelItem_SetText(&s_model.items[s_model.resources[s_device->firstResource].firstItem + i],
                                    DcStr_Bounded(s_items[i].value, 40));
    }

    s_devices.model = &s_model;
    s_writtenItem.write.fn = DDF_FN_SCRIPTED;

    for (i = 0; i < sizeof(s_items) / sizeof(s_items[0]); i++)
    {
        if (s_items[i].isWritten)
            s_devices.items[s_model.resources[s_device->firstResource].firstItem + i].ddf = &s_writtenItem;
    }

    Device_StateOf(&s_devices, s_device)->ddfDevice = &s_ddf;
}

static void testLeaves(void)
{
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config", "{\"color\": {\"execute_if_off\": true}}",
                              200, "[{\"success\":{\"/lights/8/config/color/execute_if_off\":true}}]") &&
              s_targetCount == 1 && Dc_streq(s_names[0], "config/color/execute_if_off") &&
              s_targets[0].value.type == JS_BOOL && s_targets[0].value.number == 1,
          "homebridge-deconz's execute_if_off: its item asked of the device through its DDF");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config",
                                  "{\"on\": {\"startup\": \"previous\"}, \"bri\": {\"startup\": 255}}", 200,
                                  "[{\"success\":{\"/lights/8/config/bri/startup\":254}},"
                                  "{\"success\":{\"/lights/8/config/on/startup\":\"previous\"}}]") &&
              Dc_streq(s_names[0], "config/on/startup") && s_targets[0].value.number == 255,
          "in a QMap's order of the keys: bri's startup 254 at most and echoed so, on's previous all ones");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config", "{\"color\": {\"ct\": {\"startup\": 100}}}",
                              200, "[{\"success\":{\"/lights/8/config/color/ct/startup\":153}}]") &&
              s_targets[0].value.number == 153,
          "a startup ct below the light's range: its least, echoed so");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config",
                              "{\"color\": {\"xy\": {\"startup\": [0.5, 1.0]}}}", 200, 0) &&
              strstr(s_rest.json, "\"/lights/8/config/color/xy/startup\":[0.5,0.9961]") && s_targetCount == 2 &&
              Dc_streq(s_names[0], "config/color/xy/startup_x") && s_targets[0].value.number == 32767 &&
              Dc_streq(s_names[1], "config/color/xy/startup_y") && s_targets[1].value.number == 0xfeff,
          "a startup xy: its two items in one request, 0xfeff at most, echoed as the levels give it");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config",
                              "{\"color\": {\"xy\": {\"startup\": \"previous\"}}}", 200, 0) &&
              s_targets[0].value.number == 0xffff && s_targets[1].value.number == 0xffff,
          "a startup xy's previous: both all ones");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config", "{\"locked\": true}", 200,
                              "[{\"success\":{\"/lights/8/config/locked\":true}}]") &&
              testItem("config/locked")->number == 1,
          "an item its DDF does not write: held as asked");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config",
                              "{\"bri\": {\"min\": 300, \"onoff_transitiontime\": 7}, \"on\": {\"startup\": false}}",
                              200, 0) &&
              strstr(s_rest.json, "{\"error\":{\"address\":\"/lights/8/config/bri/min\",\"description\":\"invalid "
                                  "value, 300, for parameter, min\",\"type\":7}}") &&
              strstr(s_rest.json, "{\"success\":{\"/lights/8/config/bri/onoff_transitiontime\":7}}") &&
              Dc_streq(s_names[0], "config/on/startup") && s_targets[0].value.number == 0,
          "a level past 255 refused; a number of two octets; on's startup false 0");
    testItem("config/locked")->isPublic = 0;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config", "{\"locked\": false}", 200,
                              "[{\"success\":{\"/lights/8/config/locked\":false}}]"),
          "a hidden item set as deCONZ v2 sets one");
    testItem("config/locked")->isPublic = 1;
}

static void testErrors(void)
{
    uint32_t requests = s_requests;

    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config",
                              "{\"bri\": {\"couple_ct\": true, \"startup\": \"warm\"}, \"color\": 5, \"groups\": [], "
                              "\"nokey\": 1}",
                              200,
                              "[{\"error\":{\"address\":\"/lights/8/config/bri/couple_ct\",\"description\":"
                              "\"parameter, couple_ct, not available\",\"type\":6}},"
                              "{\"error\":{\"address\":\"/lights/8/config/bri/startup\",\"description\":\"invalid "
                              "value, warm, for parameter, startup\",\"type\":7}},"
                              "{\"error\":{\"address\":\"/lights/8/config/color\",\"description\":\"invalid value, "
                              "5, for parameter, color\",\"type\":7}},"
                              "{\"error\":{\"address\":\"/lights/8/config/groups\",\"description\":\"parameter, "
                              "groups, is not modifiable.\",\"type\":8}},{\"success\":{\"/lights/8/config/groups\":[]}},"
                              "{\"error\":{\"address\":\"/lights/8/config/nokey\",\"description\":\"parameter, "
                              "nokey, not available\",\"type\":6}}]") &&
              s_requests == requests,
          "each leaf's error in a QMap's order, 200: one the light has not, a value of the wrong kind, an object "
          "that is none, groups not modifiable and then its success as deCONZ v2's, an unknown key; nothing asked");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config",
                              "{\"bri/startup\": 254, \"color\": {\"xy\": {\"startup\": [1.5, 0]}, \"nokey\": 1}}", 200,
                              "[{\"error\":{\"address\":\"/lights/8/config/bri/startup\",\"description\":"
                              "\"parameter, bri/startup, not available\",\"type\":6}},"
                              "{\"error\":{\"address\":\"/lights/8/config/color/nokey\",\"description\":"
                              "\"parameter, nokey, not available\",\"type\":6}},"
                              "{\"error\":{\"address\":\"/lights/8/config/color/xy/startup\",\"description\":"
                              "\"invalid value, , for parameter, startup\",\"type\":7}}]") &&
              s_requests == requests,
          "a name with a slash none, as deCONZ v2 compares names whole; a nested unknown key; xy out of range");
    s_refusal = DEVICE_REFUSED_INVALID_VALUE;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config", "{\"bri\": {\"min\": 10}}", 200,
                              "[{\"error\":{\"address\":\"/lights/8/config/bri/min\",\"description\":\"invalid "
                              "value, 10, for parameter, min\",\"type\":7}}]"),
          "a value its write refuses: invalid value");
    s_refusal = DEVICE_REFUSED_FULL;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config", "{\"bri\": {\"min\": 10}}", 200,
                              "[{\"error\":{\"address\":\"/lights/8/config/bri/min\",\"description\":\"Internal "
                              "error, 951\",\"type\":901}}]"),
          "no request free: deCONZ v2's bridge busy");
    s_refusal = DEVICE_REFUSED_NO_SEND;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config", "{\"bri\": {\"min\": 10}}", 200,
                              "[{\"error\":{\"address\":\"/lights/8/config/bri/min\",\"description\":\"Could "
                              "not set attribute\",\"type\":608}}]"),
          "a write refused for another reason: could not set attribute");
    s_refusal = DEVICE_REFUSED_NONE;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config", "{\"color\": {\"execute_if_off\": 1}}",
                              200,
                              "[{\"error\":{\"address\":\"/lights/8/config/color/execute_if_off\",\"description\":"
                              "\"invalid value, 1, for parameter, color/execute_if_off\",\"type\":7}}]"),
          "a leaf just below color: its parameter color/<key>, as deCONZ v2's");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config", "{}", 400,
                              "[{\"error\":{\"address\":\"/lights/8/config\",\"description\":\"body contains "
                              "invalid JSON\",\"type\":2}}]"),
          "a body of no key: invalid JSON");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/9/config", "{\"locked\": true}", 404,
                              "[{\"error\":{\"address\":\"/lights/9\",\"description\":\"resource, /lights/9, "
                              "not available\",\"type\":3}}]") &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/9/config", "{}", 400, 0),
          "no such light: not available, after the body's check, as deCONZ v2's order");

    Device_StateOf(&s_devices, s_device)->ddfDevice = 0;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config", "{\"locked\": true}", 404,
                              "[{\"error\":{\"address\":\"/lights/8/config\",\"description\":\"resource, "
                              "/lights/8/config, is not modifyable. Device is not managed through DDF.\","
                              "\"type\":3}}]"),
          "a light without a DDF: deCONZ v2's not modifyable, 404");
    Device_StateOf(&s_devices, s_device)->ddfDevice = &s_ddf;

    s_device->isUnreachable = 1;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8/config", "{\"locked\": true}", 200,
                              "[{\"error\":{\"address\":\"/lights/8/config\",\"description\":\"resource, "
                              "/lights/8/config, is not modifiable. Device is not reachable.\",\"type\":202}}]"),
          "a light not reachable: 202, 200");
    s_device->isUnreachable = 0;
}

int main(void)
{
    testModel();
    testLeaves();
    testErrors();
    return Harness_Finish("unit.api_write_light_config");
}
