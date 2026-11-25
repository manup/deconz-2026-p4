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
#include "rest_lights.h"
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
    ModelLights kept;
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
    ModelLights_Init(&kept);
    ModelLights_Use(&kept, 1);
    (void)ModelLights_Keep(&kept, TEST_LAMP, 0x0c, 0, 0, 10, DC_STR("Hall"));
    Model_RestoreLights(&s_model, &kept);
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
    JsonOut out;
    DcStr text;

    JsonOut_Init(&out, s_json, sizeof(s_json));
    return RestLights_Light(&s_model, id, &out) && JsonOut_Finish(&out, &text) == DC_OK;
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
    device = RestLights_Find(&s_model, 2, &resource);
    CHECK(device && resource == 0, "light 2 is the lamp's first");
    (void)ModelItem_SetText(&s_model.items[s_model.resources[device->firstResource].firstItem + 4], DC_STR("10"));
    CHECK(testLight(2) && strncmp(before, s_json + sizeof(s_before) - 1, 32) != 0, "its etag changes with it");
}

static void testList(void)
{
    JsonOut out;
    DcStr text;

    JsonOut_Init(&out, s_json, sizeof(s_json));
    RestLights_List(&s_model, &out);
    CHECK(JsonOut_Finish(&out, &text) == DC_OK && strncmp(s_json, "{\"10\":{", 7) == 0 && strstr(s_json, "},\"2\":{") &&
          strstr(s_json, "\"name\":\"Hall\""),
          "GET /lights: by the id's text, 10 before 2, the kept one its row's name");
}

static void testRoute(const char *path, HttpMethod method, RestLightsKind kind, uint16_t id, int isMethodKnown)
{
    RestRoute route;
    RestLightsRoute lights;

    RestRoute_Parse(DcStr_Bounded(path, 64), method, &route);
    RestLights_Route(&route, method, &lights);
    CHECK(lights.kind == kind && lights.id == id && lights.isMethodKnown == isMethodKnown, path);
}

static void testRoutes(void)
{
    testRoute("/api/KEY/lights", HTTP_METHOD_GET, REST_LIGHTS_LIST, 0, 1);
    testRoute("/api/KEY/lights", HTTP_METHOD_PUT, REST_LIGHTS_LIST, 0, 0);
    testRoute("/api/KEY/lights/7", HTTP_METHOD_GET, REST_LIGHTS_LIGHT, 7, 1);
    testRoute("/api/KEY/lights/07", HTTP_METHOD_GET, REST_LIGHTS_LIGHT, 0, 1);
    testRoute("/api/KEY/lights/65536", HTTP_METHOD_GET, REST_LIGHTS_LIGHT, 0, 1);
    testRoute("/api/KEY/lights/new", HTTP_METHOD_GET, REST_LIGHTS_NONE, 0, 0);
    testRoute("/api/KEY/lights/7/state", HTTP_METHOD_PUT, REST_LIGHTS_STATE, 7, 1);
    testRoute("/api/KEY/lights/7/state", HTTP_METHOD_GET, REST_LIGHTS_STATE, 7, 0);
}

int main(void)
{
    testModel();
    testOneLight();
    testEtag();
    testList();
    testRoutes();
    return Harness_Finish("rest_lights");
}
