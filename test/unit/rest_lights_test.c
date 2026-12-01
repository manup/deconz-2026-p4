/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_lights: /lights as legacy's lightToMap writes it, for a colour light made
   from typed items: its members in a QMap's order, attr/ at the top and cap/ as
   capabilities, legacy's alert, xy, ctmin and ctmax, colorcapabilities and modes, the dim
   level in hundredths, a startup value, an unset string as "", the etag; every light by its
   id's text; the paths of /lights. */

#include <string.h>
#include "harness.h"
#include "harness_atoms.h"
#include "harness_rest.h"
#include "rest_lights.h"
#include "rest_lights_api.h"
#include "dc_mem.h"

#define TEST_LAMP 0x0017880100BDC7B9u
#define TEST_ITEM_MAX 16

typedef struct TestItem
{
    const char *name;
    const char *datatype;
    const char *value;              /* 0: left unset */
} TestItem;

static const TestItem s_items[] = {
    { "attr/name", "String", 0 },
    { "attr/modelid", "String", "LCT015" },
    { "attr/swversion", "String", 0 },
    { "state/on", "Bool", "true" },
    { "state/bri", "UInt8", "200" },
    { "state/alert", "String", "none" },
    { "state/x", "UInt16", "30000" },
    { "state/y", "UInt16", "26000" },
    { "state/colormode", "String", "ct" },
    { "state/ct", "UInt16", "370" },
    { "cap/color/capabilities", "UInt16", "24" },
    { "cap/color/ct/min", "UInt16", "153" },
    { "cap/color/ct/max", "UInt16", "454" },
    { "cap/bri/min_dim_level", "UInt16", "50" },
    { "config/on/startup", "UInt8", "1" },
};

static Model s_model;
static ModelItemDef s_defs[TEST_ITEM_MAX];
static ModelItemSpec s_specs[TEST_ITEM_MAX];
static char s_json[8192];

static void testEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static void testModel(void)
{
    ModelResourceSpec resources[2];
    ModelRestIds kept;
    ModelRestIds sensors;
    ModelGroupList first;
    ModelSink sink;
    ModelDevice *device;
    const ModelResource *resource;
    DcAtom name;
    DcAtom type = 0;
    uint32_t count = sizeof(s_items) / sizeof(s_items[0]);
    uint32_t r;
    uint32_t i;

    sink.event = testEvent;
    sink.context = 0;
    Model_Init(&s_model, &sink, Harness_Atoms());
    Dc_memset(s_specs, 0, sizeof(s_specs));

    for (i = 0; i < count; i++)
    {
        name = 0;
        (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(s_items[i].name, 40), &name);
        ModelItem_Define(&s_defs[i], name, s_items[i].datatype);
        s_specs[i].def = Model_DefineItem(&s_model, &s_defs[i]);
        s_specs[i].isPublic = 1;
        s_specs[i].refreshS = -1;
    }

    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("Extended color light"), &type);
    Dc_memset(resources, 0, sizeof(resources));
    resources[0].type = type;
    resources[0].isLight = 1;
    resources[0].endpoint = 0x0b;
    resources[0].itemCount = count;
    resources[0].items = s_specs;
    resources[1] = resources[0];
    resources[1].endpoint = 0x0c;

    /* the second's row kept at 10; the first gets the lowest free, 2 */
    ModelRestIds_Init(&kept, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Use(&kept, 1);
    (void)ModelRestIds_Keep(&kept, TEST_LAMP, 0x0c, 0, 0, 10, DC_STR("Hall"));
    ModelRestIds_Init(&sensors, MODEL_REST_ID_AFTER_LARGEST);
    Model_RestoreRestIds(&s_model, &kept, &sensors);
    device = Model_Add(&s_model, TEST_LAMP);
    CHECK(device && Model_MakeResources(&s_model, device, resources, 2, 0, 1000, &first), "a lamp of two lights");

    for (r = 0; device && r < device->resourceCount; r++)
    {
        resource = &s_model.resources[device->firstResource + r];

        for (i = 0; i < count; i++)
        {
            if (s_items[i].value)
                (void)ModelItem_SetText(&s_model.items[resource->firstItem + i], DcStr_Bounded(s_items[i].value, 40));
        }
    }
}

static int testLight(uint16_t id)
{
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    return RestLights_Light(&s_model, id, &out) && JsonWrite_Finish(&out, &text) == DC_OK;
}

static const char s_before[] =
    "{\"capabilities\":{\"alerts\":[\"none\",\"select\",\"lselect\"],\"bri\":{\"min_dim_level\":0.05},"
    "\"color\":{\"ct\":{\"max\":454,\"min\":153},\"modes\":[\"ct\",\"xy\"]}},\"colorcapabilities\":24,"
    "\"config\":{\"groups\":[],\"on\":{\"startup\":true}},\"ctmax\":454,\"ctmin\":153,\"etag\":\"";
static const char s_after[] =
    "\",\"hascolor\":true,\"modelid\":\"LCT015\",\"name\":\"Extended color light 2\","
    "\"state\":{\"alert\":\"none\",\"bri\":200,\"colormode\":\"ct\",\"ct\":370,\"on\":true,\"xy\":[0.4578,0.3967]},"
    "\"swversion\":\"\",\"type\":\"Extended color light\",\"uniqueid\":\"00:17:88:01:00:bd:c7:b9-0b\"}";

static void testOneLight(void)
{
    const char *etag;
    uint32_t i;
    int isHex = 1;

    CHECK(testLight(2) && strncmp(s_json, s_before, sizeof(s_before) - 1) == 0,
          "GET /lights/<id>: capabilities first, legacy's alerts, the dim level in hundredths, modes of its bits");
    etag = s_json + sizeof(s_before) - 1;

    for (i = 0; i < 32; i++)
    {
        if (!((etag[i] >= '0' && etag[i] <= '9') || (etag[i] >= 'a' && etag[i] <= 'f')))
            isHex = 0;
    }

    CHECK(isHex && strcmp(etag + 32, s_after) == 0,
          "an etag of 32 hex digits, then its names, its state with xy and alert, an unset string \"\"");
    CHECK(!testLight(3), "an id no light has");
}

static void testEtag(void)
{
    char before[33];
    const ModelDevice *device;
    uint32_t resource;

    CHECK(testLight(2), "read");
    Dc_memcpy(before, s_json + sizeof(s_before) - 1, 32);
    before[32] = '\0';
    device = Model_ByRestId(&s_model, MODEL_REST_KIND_LIGHTS, 2, &resource);
    CHECK(device && resource == 0, "light 2 is the lamp's first");
    (void)ModelItem_SetText(&s_model.items[s_model.resources[device->firstResource].firstItem + 4], DC_STR("10"));
    CHECK(testLight(2) && strncmp(before, s_json + sizeof(s_before) - 1, 32) != 0, "its etag changes with it");
}

static int testLightEvent(uint16_t id, const char *part, const char *expected)
{
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    return RestLights_Event(&s_model, id, part, &out) && JsonWrite_Finish(&out, &text) == DC_OK &&
           strcmp(s_json, expected) == 0;
}

/* legacy's added event of a light: its whole object under "light", before r */
/* legacy reads a startup value, the dim level and ctmin and ctmax by toNumber or toBool: one
   not set is 0 or false, not null */
static void testUnset(void)
{
    const ModelDevice *device;
    ModelItem *startup;
    uint32_t resource;

    device = Model_ByRestId(&s_model, MODEL_REST_KIND_LIGHTS, 2, &resource);

    if (!device)
        return;

    startup = &s_model.items[s_model.resources[device->firstResource].firstItem + 14];
    startup->isSet = 0;
    CHECK(testLightEvent(2, "config", "{\"config\":{\"groups\":[],\"on\":{\"startup\":false}},\"e\":\"changed\","
                                 "\"id\":\"2\",\"r\":\"lights\",\"t\":\"event\",\"uniqueid\":\"00:17:88:01:00:bd:c7:b9-0b\"}"),
          "config/on/startup not set: false, as legacy's toBool");
    startup->isSet = 1;
}

static void testAdded(void)
{
    static const char before[] = "{\"e\":\"added\",\"id\":\"2\",\"light\":{\"capabilities\":";
    static const char after[] = "},\"r\":\"lights\",\"t\":\"event\",\"uniqueid\":\"00:17:88:01:00:bd:c7:b9-0b\"}";
    JsonWrite out;
    DcStr text;
    size_t length;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    CHECK(RestLights_Added(&s_model, 2, &out) && JsonWrite_Finish(&out, &text) == DC_OK, "an added event written");
    length = strlen(s_json);
    CHECK(strncmp(s_json, before, sizeof(before) - 1) == 0 && length > sizeof(after) &&
              strcmp(s_json + length - (sizeof(after) - 1), after) == 0,
          "added: e, id, the light's whole object, then r, t and its uniqueid");
}

/* legacy's changed events of a light, as its stream sends them: state, config and attr,
   each its object, the keys in a QMap's order */
static void testEvents(void)
{
    const ModelDevice *lamp;
    ModelItem *name;
    uint32_t resource = 0;

    CHECK(testLightEvent(2, "state", "{\"e\":\"changed\",\"id\":\"2\",\"r\":\"lights\",\"state\":{\"alert\":\"none\","
                                "\"bri\":10,\"colormode\":\"ct\",\"ct\":370,\"on\":true,\"xy\":[0.4578,0.3967]},"
                                "\"t\":\"event\",\"uniqueid\":\"00:17:88:01:00:bd:c7:b9-0b\"}"),
          "a state event: its whole state, as legacy's notify-all");
    CHECK(testLightEvent(2, "config", "{\"config\":{\"groups\":[],\"on\":{\"startup\":true}},\"e\":\"changed\",\"id\":\"2\","
                                 "\"r\":\"lights\",\"t\":\"event\",\"uniqueid\":\"00:17:88:01:00:bd:c7:b9-0b\"}"),
          "a config event, config first");
    CHECK(testLightEvent(2, "attr", "{\"attr\":{\"modelid\":\"LCT015\",\"name\":\"Extended color light 2\",\"swversion\":\"\","
                               "\"type\":\"Extended color light\",\"uniqueid\":\"00:17:88:01:00:bd:c7:b9-0b\"},"
                               "\"e\":\"changed\",\"id\":\"2\",\"r\":\"lights\",\"t\":\"event\","
                               "\"uniqueid\":\"00:17:88:01:00:bd:c7:b9-0b\"}"),
          "an attr event: its attributes, none of legacy's own keys");
    CHECK(!testLightEvent(3, "state", ""), "no event of a light not known");

    lamp = Model_ByRestId(&s_model, MODEL_REST_KIND_LIGHTS, 2, &resource);
    name = &s_model.items[Model_ItemOf(&s_model, lamp, resource, "attr/name") - s_model.items];
    (void)ModelItem_SetText(name, DC_STR("Kitchen"));
    CHECK(testLightEvent(2, "attr", "{\"attr\":{\"modelid\":\"LCT015\",\"name\":\"Kitchen\",\"swversion\":\"\","
                               "\"type\":\"Extended color light\",\"uniqueid\":\"00:17:88:01:00:bd:c7:b9-0b\"},"
                               "\"e\":\"changed\",\"id\":\"2\",\"r\":\"lights\",\"t\":\"event\","
                               "\"uniqueid\":\"00:17:88:01:00:bd:c7:b9-0b\"}"),
          "a rename's attr event: the new name among the attributes, as deCONZ v2's");
    (void)ModelItem_SetText(name, DC_STR("Extended color light 2"));
}

static void testList(void)
{
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestLights_List(&s_model, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK && strncmp(s_json, "{\"10\":{", 7) == 0 && strstr(s_json, "},\"2\":{") &&
          strstr(s_json, "\"name\":\"Hall\""),
          "GET /lights: by the id's text, 10 before 2, the kept one its row's name");
}

static Model s_cascade;
static ModelItemDef s_cascadeDefs[4];
static ModelItemSpec s_ownSpecs[2];
static ModelItemSpec s_lightSpecs[2];
static ModelItemSpec s_sensorSpecs[2];
static ModelKeptItem s_keptRows[1];

static const ModelItemDef *testDefine(Model *model, uint32_t i, const char *name, const char *datatype)
{
    DcAtom atom = 0;

    (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(name, 40), &atom);
    ModelItem_Define(&s_cascadeDefs[i], atom, datatype);
    return Model_DefineItem(model, &s_cascadeDefs[i]);
}

/* The cascade: a light's state/reachable and a sensor's
   config/reachable, listed with no source of their own, read the device's; a sensor's
   attr/swversion with a parse of its own sets the device's, which the light reads; a
   light's kept row seeds the device's item, due to be kept as the device's own. */
static void testCascade(void)
{
    static const uint8_t sources[2] = { MODEL_SOURCE_REACHABLE, MODEL_SOURCE_NONE };
    ModelResourceSpec resources[2];
    ModelKeptDevice kept;
    ModelGroupList first;
    ModelSink sink;
    ModelDevice *device;
    const ModelItem *reach;
    const ModelItem *sensorReach;
    const ModelItem *version;
    const ModelItem *own;
    ModelItem *sensorVersion;
    DcAtom type = 0;
    JsonWrite out;
    DcStr text;

    sink.event = testEvent;
    sink.context = 0;
    Model_Init(&s_cascade, &sink, Harness_Atoms());
    Dc_memset(s_ownSpecs, 0, sizeof(s_ownSpecs));
    s_ownSpecs[0].def = testDefine(&s_cascade, 0, "state/reachable", "Bool");
    s_ownSpecs[1].def = testDefine(&s_cascade, 1, "attr/swversion", "String");
    s_ownSpecs[0].isPublic = 1;
    s_ownSpecs[1].isPublic = 1;
    CHECK(Model_DefineDevice(&s_cascade, s_ownSpecs, sources, 2) == DC_OK, "the device's own items");

    Dc_memset(s_lightSpecs, 0, sizeof(s_lightSpecs));
    s_lightSpecs[0] = s_ownSpecs[0];
    s_lightSpecs[1] = s_ownSpecs[1];
    Dc_memset(s_sensorSpecs, 0, sizeof(s_sensorSpecs));
    s_sensorSpecs[0].def = testDefine(&s_cascade, 2, "config/reachable", "Bool");
    s_sensorSpecs[0].isPublic = 1;
    s_sensorSpecs[1] = s_ownSpecs[1];
    s_sensorSpecs[1].hasSource = 1;

    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("Color temperature light"), &type);
    Dc_memset(resources, 0, sizeof(resources));
    resources[0].type = type;
    resources[0].isLight = 1;
    resources[0].endpoint = 0x01;
    resources[0].itemCount = 2;
    resources[0].items = s_lightSpecs;
    resources[1].type = type;
    resources[1].endpoint = 0x02;
    resources[1].itemCount = 2;
    resources[1].items = s_sensorSpecs;

    Dc_memset(&kept, 0, sizeof(kept));
    Dc_memset(s_keptRows, 0, sizeof(s_keptRows));
    s_keptRows[0].endpoint = 0x01;
    s_keptRows[0].timestampS = 1794800000;
    (void)DC_TEXT_SET(s_keptRows[0].name, DC_STR("attr/swversion"));
    (void)DC_TEXT_SET(s_keptRows[0].value, DC_STR("1.5"));
    kept.itemCount = 1;
    kept.items = s_keptRows;

    device = Model_Add(&s_cascade, TEST_LAMP);
    CHECK(device && Model_MakeResources(&s_cascade, device, resources, 2, &kept, 1000, &first), "a light and a sensor");

    if (!device)
        return;

    Model_SyncDevice(&s_cascade, device);
    reach = Model_ItemOf(&s_cascade, device, 0, "state/reachable");
    sensorReach = Model_ItemOf(&s_cascade, device, 1, "config/reachable");
    version = Model_ItemOf(&s_cascade, device, 0, "attr/swversion");
    own = Model_DeviceItemOf(&s_cascade, device, "attr/swversion");
    CHECK(reach && reach->isReference && !reach->isSet && Model_Value(&s_cascade, reach)->isSet &&
              Model_Value(&s_cascade, reach)->number == 1,
          "the light's reachable holds nothing, and reads the device's, true");
    CHECK(sensorReach && sensorReach->isReference && Model_Value(&s_cascade, sensorReach) == Model_Value(&s_cascade, reach),
          "the sensor's config/reachable is the same device's item");
    CHECK(own && version && version->isReference && Dc_streq(DC_TEXT_GET(Model_Value(&s_cascade, version)->text).text, "1.5") &&
              own->isStoreDue,
          "the light's kept row of swversion seeded the device's, due to be kept as the device's own");

    device->isUnreachable = 1;
    Model_SyncDevice(&s_cascade, device);
    CHECK(Model_Value(&s_cascade, reach)->number == 0 && Model_Value(&s_cascade, sensorReach)->number == 0,
          "the device unreachable: both read false at once");

    sensorVersion = &s_cascade.items[Model_ItemOf(&s_cascade, device, 1, "attr/swversion") - s_cascade.items];
    CHECK(!sensorVersion->isReference && sensorVersion->cascadeFrom != 0 &&
              ModelItem_SetText(sensorVersion, DC_STR("2.0")) != MODEL_ITEM_REFUSED,
          "the sensor's swversion, with a parse of its own, keeps its own value");
    Model_SyncDevice(&s_cascade, device);
    CHECK(Dc_streq(DC_TEXT_GET(own->text).text, "2.0") &&
              Dc_streq(DC_TEXT_GET(Model_Value(&s_cascade, version)->text).text, "2.0"),
          "and sets the device's, which the light reads");

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    CHECK(RestLights_Light(&s_cascade, 1, &out) && JsonWrite_Finish(&out, &text) == DC_OK &&
              strstr(s_json, "\"state\":{\"reachable\":false}") && strstr(s_json, "\"swversion\":\"2.0\""),
          "GET /lights/<id> shows the device's reachable and swversion");
}

static const ApiState s_state = { .model = &s_model };
static const RestReads s_reads = { .state = &s_state };
static ApiWrite s_write;
static HarnessRest s_rest = { .reads = &s_reads, .get = RestLightsApi_Get, .write = &s_write };

static void testDispatch(void)
{
    ApiStateFound found;
    ApiPath path;
    ApiRoute route;
    uint32_t resource = 0;

    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/lights/2", "", 200, 0) &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/lights/9", "", 404, 0),
          "GET of a light, and of one there is not, through the REST API's dispatch");

    (void)ApiPath_Parse(DC_STR("/lights/2"), &path);
    ApiRoute_Of(&path, HTTP_METHOD_GET, &route);
    CHECK(ApiState_Find(&s_state, &route, &found) && found.id == 2 &&
              found.object.device == Model_ByRestId(&s_model, MODEL_REST_KIND_LIGHTS, 2, &resource) &&
              found.object.resource == resource && !found.object.virtual,
          "a light there found, its sub-device the one GET writes");
}

int main(void)
{
    testModel();
    testOneLight();
    testEtag();
    testEvents();
    testUnset();
    testAdded();
    testList();
    testCascade();
    testDispatch();
    return Harness_Finish("rest_lights");
}
