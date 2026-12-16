/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* PUT /lights/<id> (src/api_write/api_write_light_name.c) through the REST API's dispatch, as
   deCONZ v2's setLightAttributes answers it: the name trimmed, 32 at most, none the light's id,
   echoed as the body wrote it; its errors at the light's address, of HTTP 200 but a light not
   known and a body of no name. */

#include "harness.h"
#include "harness_atoms.h"
#include "harness_rest.h"
#include "rest_lights_api.h"
#include "dc_mem.h"

#define TEST_BULB 0x00212EFFFF0012ABu
#define TEST_UID "00:21:2e:ff:ff:00:12:ab-01"

static Model s_model;
static Devices s_devices;
static ApiWrite s_write;
static ModelItemDef s_defs[2];
static ModelItemSpec s_specs[2];
static ModelDevice *s_device;

static void testEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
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

static const ApiWriteSink s_sink = { .setItem = testSet };
static const ApiWriteInputs s_in = { .state = { .model = &s_model, .devices = &s_devices }, .sink = &s_sink };
static const RestReads s_reads = { .state = &s_in.state };
static HarnessRest s_rest = { .in = &s_in, .reads = &s_reads, .get = RestLightsApi_Get, .write = &s_write };

static int testNamed(const char *name)
{
    return Dc_streq(DC_TEXT_GET(testItem("attr/name")->text).text, name);
}

static void testModel(void)
{
    static const char *const names[] = { "attr/name", "state/reachable" };
    static const char *const types[] = { "String", "Bool" };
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

    for (i = 0; i < 2; i++)
    {
        name = 0;
        (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(names[i], 40), &name);
        ModelItem_Define(&s_defs[i], name, types[i]);
        s_specs[i].def = Model_DefineItem(&s_model, &s_defs[i]);
        s_specs[i].isPublic = 1;
        s_specs[i].refreshS = -1;
    }

    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("Color light"), &type);
    Dc_memset(&resource, 0, sizeof(resource));
    resource.type = type;
    resource.isLight = 1;
    resource.endpoint = 0x01;
    resource.itemCount = 2;
    resource.items = s_specs;
    ModelRestIds_Init(&lights, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Init(&sensors, MODEL_REST_ID_AFTER_LARGEST);
    (void)ModelRestIds_Load(&lights, TEST_BULB, 0x01, 0, 0, 8, DC_STR("Color light 8"));
    Model_RestoreRestIds(&s_model, &lights, &sensors);
    s_device = Model_Add(&s_model, TEST_BULB);
    CHECK(s_device && Model_MakeResources(&s_model, s_device, &resource, 1, 0, 1000, &first) && testNamed("Color light 8"),
          "a colour light, 8, of its row's name");
    s_devices.model = &s_model;
}

static void testNames(void)
{
    char body[128];

    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8", "{\"name\": \"Kitchen\"}", 200,
                              "[{\"success\":{\"/lights/8/name\":\"Kitchen\"}}]") &&
              testNamed("Kitchen"),
          "PUT /lights/<id>: its name, deCONZ v2's success");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PATCH, "/lights/" TEST_UID, "{\"name\": \"Desk\"}", 200,
                              "[{\"success\":{\"/lights/" TEST_UID "/name\":\"Desk\"}}]") &&
              testNamed("Desk"),
          "PATCH, of its uniqueid: the success at the path's id as written");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8", "{\"name\": \"  Hall \\t\"}", 200,
                              "[{\"success\":{\"/lights/8/name\":\"  Hall \\t\"}}]") &&
              testNamed("Hall"),
          "a name trimmed, the success the body's value as written, as deCONZ v2 echoes it");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/" TEST_UID, "{\"name\": \"  \"}", 200,
                              "[{\"success\":{\"/lights/" TEST_UID "/name\":\"  \"}}]") &&
              testNamed("8"),
          "none left: the light's id its name, of its uniqueid too, as deCONZ v2's");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8",
                              "{\"name\": \"12345678901234567890123456789012\", \"powerup\": 1}", 200,
                              "[{\"success\":{\"/lights/8/name\":\"12345678901234567890123456789012\"}}]") &&
              testNamed("12345678901234567890123456789012"),
          "32 octets taken, another key beside the name left as deCONZ v2 leaves it");

    Dc_memset(body, 0, sizeof(body));
    Dc_memcpy(body, "{\"name\": \"", 10);
    Dc_memset(body + 10, ' ', 60);
    Dc_memcpy(body + 70, "Porch\"}", 7);
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8", body, 200, 0) && testNamed("Porch"),
          "a name longer than a key's text before it is trimmed: read whole");
}

static void testErrors(void)
{
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8", "{\"name\": \"123456789012345678901234567890123\"}",
                              200,
                              "[{\"error\":{\"address\":\"/lights/8\",\"description\":\"invalid value, "
                              "123456789012345678901234567890123, for parameter, /lights/8/name\",\"type\":7}}]") &&
              testNamed("Porch"),
          "33 octets: deCONZ v2's invalid value at the light, 200, the name kept");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8", "{\"name\": 5}", 200,
                              "[{\"error\":{\"address\":\"/lights/8\",\"description\":\"invalid value, 5, for "
                              "parameter, /lights/8/name\",\"type\":7}}]") &&
              testNamed("Porch"),
          "a name of no string: invalid value");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8", "{}", 200,
                              "[{\"error\":{\"address\":\"/lights/8\",\"description\":\"body contains invalid "
                              "JSON\",\"type\":2}}]") &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8", "{\"name\"", 200, 0),
          "a body of no key, or no JSON: invalid JSON, 200, as deCONZ v2's");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/8", "{\"powerup\": 1}", 404,
                              "[{\"error\":{\"address\":\"/lights/8\",\"description\":\"method, PUT, not "
                              "available for resource, /lights/8\",\"type\":4}}]") &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_PATCH, "/lights/8", "{\"powerup\": 1}", 404,
                                  "[{\"error\":{\"address\":\"/lights/8\",\"description\":\"method, PATCH, not "
                                  "available for resource, /lights/8\",\"type\":4}}]"),
          "a body of no name: deCONZ v2's method not available, of the call's method");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/9", "{\"name\": \"x\"}", 404,
                              "[{\"error\":{\"address\":\"/lights/9\",\"description\":\"resource, /lights/9, "
                              "not available\",\"type\":3}}]") &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/lights/9", "{}", 404, 0),
          "no such light: not available, before the body, as deCONZ v2's order");
    CHECK(HarnessRest_Call(&s_rest, HTTP_METHOD_DELETE, "/lights/8", "", 0) == REST_CALL_NO_METHOD,
          "DELETE still not served");
}

int main(void)
{
    testModel();
    testNames();
    testErrors();
    return Harness_Finish("unit.api_write_light_name");
}
