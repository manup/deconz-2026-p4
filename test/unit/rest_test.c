/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The REST API's pure parts: a path as legacy splits it, its key and its resource's
   name (src/rest/rest_route.h), what a path of /devices names, and a POST of commands
   read (rest_devices.h), a device's neighbours and its place on the map; legacy's answers, octet for octet
   (rest_api.h). */

#include <string.h>
#include "harness.h"
#include "dc_mem.h"
#include "rest_api.h"
#include "rest_route.h"
#include "rest_devices.h"
#include "harness_atoms.h"
#include "model.h"

static RestRoute s_route;
static RestDevicesRoute s_devices;
static RestDevicesCommands s_commands;
static Model s_model;
static char s_json[2048];

static void testParse(const char *path, HttpMethod method)
{
    RestRoute_Parse(DcStr_Bounded(path, 1024), method, &s_route);
    RestDevices_Route(&s_route, method, &s_devices);
}

static int testIs(DcStr text, const char *expected)
{
    return DcStr_Equal(text, DcStr_Bounded(expected, 1024));
}

static void testRoutes(void)
{
    testParse("/api", HTTP_METHOD_POST);
    CHECK(s_route.kind == REST_ROUTE_CREATE_USER && s_route.isMethodKnown, "POST /api makes a key");
    testParse("/api/", HTTP_METHOD_GET);
    CHECK(s_route.kind == REST_ROUTE_CREATE_USER && !s_route.isMethodKnown, "GET /api is no method of it");
    testParse("/description.xml", HTTP_METHOD_GET);
    CHECK(s_route.kind == REST_ROUTE_NONE, "a path not under /api: none");
    testParse("/api/KEY", HTTP_METHOD_GET);
    CHECK(s_route.kind == REST_ROUTE_RESOURCE && testIs(s_route.path.key, "KEY") && s_route.path.resource.length == 0 &&
          testIs(s_route.path.address, "/"), "/api/<key>: its key, no resource, the address /");

    testParse("/api/KEY/devices", HTTP_METHOD_GET);
    CHECK(s_route.kind == REST_ROUTE_RESOURCE && testIs(s_route.path.key, "KEY") &&
              testIs(s_route.path.resource, "devices") && testIs(s_route.path.address, "/devices"),
          "GET /api/<key>/devices, its key, its resource's name and address");
    CHECK(s_devices.kind == REST_DEVICES_LIST && s_devices.isMethodKnown, "the listing of /devices");
    testParse("//api//KEY//devices/", HTTP_METHOD_GET);
    CHECK(s_devices.kind == REST_DEVICES_LIST && testIs(s_route.path.address, "/devices"),
          "empty parts skipped, as legacy's split skips them");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01", HTTP_METHOD_GET);
    CHECK(s_devices.kind == REST_DEVICES_DEVICE && testIs(s_devices.device, "00:21:2e:ff:ff:00:00:01"), "a device");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01", HTTP_METHOD_PUT);
    CHECK(s_devices.kind == REST_DEVICES_DEVICE && !s_devices.isMethodKnown, "no PUT of a device");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01", HTTP_METHOD_DELETE);
    CHECK(s_devices.kind == REST_DEVICES_DEVICE && s_devices.isMethodKnown, "a device deleted, p4's own");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01/subdevices/00:21:2e:ff:ff:00:00:01-01/commands",
              HTTP_METHOD_POST);
    CHECK(s_devices.kind == REST_DEVICES_COMMANDS && s_devices.isMethodKnown &&
          testIs(s_devices.subDevice, "00:21:2e:ff:ff:00:00:01-01"), "a sub-device's commands, POST");
    testParse("/api/KEY/devices/requests", HTTP_METHOD_GET);
    CHECK(s_devices.kind == REST_DEVICES_REQUESTS && s_devices.isMethodKnown, "the requests' WebSocket");
    testParse("/api/KEY/devices/requests", HTTP_METHOD_POST);
    CHECK(s_devices.kind == REST_DEVICES_REQUESTS && !s_devices.isMethodKnown, "no POST of it");
    testParse("/api/KEY/devices/requests/12", HTTP_METHOD_DELETE);
    CHECK(s_devices.kind == REST_DEVICES_REQUEST && s_devices.isMethodKnown && testIs(s_devices.requestId, "12"),
          "a request, DELETE");
    testParse("/api/KEY/devices/a/b", HTTP_METHOD_GET);
    CHECK(s_devices.kind == REST_DEVICES_NONE, "a path of /devices it has not: none");
    testParse("/api/KEY/lights/1/state", HTTP_METHOD_PUT);
    CHECK(s_route.kind == REST_ROUTE_RESOURCE && testIs(s_route.path.resource, "lights") &&
          testIs(s_route.path.address, "/lights/1/state"),
          "a legacy resource not built: its name, its address the path after the key");
}

static DcStatus testRead(const char *body, uint32_t *bad)
{
    return RestDevices_ParseCommands(DcStr_Make(body, (uint32_t)strlen(body)), &s_commands, bad);
}

static void testCommands(void)
{
    uint32_t bad = 0;

    CHECK(testRead("[{\"command\": \"on\"}, {\"command\": \"bri\", \"params\": {\"bri\": 120, \"transitiontime\": 4.5, "
                   "\"name\": \"x\", \"fast\": true}}]", &bad) == DC_OK && s_commands.count == 2,
          "two commands, the second with four parameters");
    CHECK(DcStr_EqualText(s_commands.commands[0].name, "on") && s_commands.commands[0].paramCount == 0 &&
          DcStr_EqualText(s_commands.commands[1].name, "bri") && s_commands.commands[1].paramCount == 4,
          "each its name, its parameters with it");
    CHECK(DcStr_EqualText(s_commands.commands[1].params[0].name, "bri") &&
          s_commands.commands[1].params[0].value.type == JS_NUMBER && s_commands.commands[1].params[0].value.number == 120 &&
          s_commands.commands[1].params[1].value.number == 4.5 &&
          s_commands.commands[1].params[2].value.type == JS_STRING &&
          strcmp(s_commands.commands[1].params[2].value.text, "x") == 0 &&
          s_commands.commands[1].params[3].value.type == JS_BOOL, "a number, a decimal, a string and a bool");
    CHECK(testRead("{\"command\": \"on\"}", &bad) == DC_ERR_INVALID && bad == 0xffffffffu, "no list: refused");
    CHECK(testRead("[{\"command\": \"on\"}, {\"cmd\": \"off\"}]", &bad) == DC_ERR_INVALID && bad == 1,
          "an element without its command: refused, its index told");
    CHECK(testRead("[{\"command\": \"on\", \"params\": [1]}]", &bad) == DC_ERR_INVALID && bad == 0,
          "params that are no object: refused");
    CHECK(testRead("[{\"command\": \"on\", \"params\": {\"x\": null, \"y\": [1], \"z\": {}}}]", &bad) == DC_OK &&
              s_commands.commands[0].params[0].value.type == JS_NULL &&
              s_commands.commands[0].params[1].value.type == JS_NULL &&
              s_commands.commands[0].params[2].value.type == JS_NULL,
          "a value null, a list or an object: read as null, for the command to refuse as of the wrong type");
    CHECK(testRead("[{\"command\": \"on\\u0000x\"}]", &bad) == DC_ERR_INVALID &&
              testRead("[{\"command\": \"on\", \"params\": {\"a\\u0000b\": 1}}]", &bad) == DC_ERR_INVALID,
          "a name that escapes a NUL: refused, not cut short to another name");
    CHECK(testRead("[{\"command\": \"on\\\\u0000\"}]", &bad) == DC_OK,
          "an escaped backslash before u0000 is no NUL");
    CHECK(testRead("[{\"command\":\"a\"},{\"command\":\"a\"},{\"command\":\"a\"},{\"command\":\"a\"},{\"command\":\"a\"},"
                   "{\"command\":\"a\"},{\"command\":\"a\"},{\"command\":\"a\"},{\"command\":\"a\"}]", &bad) ==
          DC_ERR_NO_SPACE, "more commands than a request takes: refused");
}

/* 1 when answer has status and the JSON expected */
static int testAnswers(RestAnswer *answer, uint16_t status, const char *expected)
{
    DcStr text;

    if (JsonWrite_Finish(&answer->json, &text) != DC_OK)
        return 0;

    return answer->status == status && testIs(text, expected);
}

static ApiWrite s_write;

/* an answer of each kind, as api_write gives them */
static void testWriteAnswers(void)
{
    ApiWriteAnswer *entry;

    Dc_memset(&s_write, 0, sizeof(s_write));
    s_write.status = 400;
    s_write.answerCount = 6;
    entry = &s_write.answers[0];
    entry->kind = API_WRITE_ANSWER_ERROR;
    entry->type = 7;
    Dc_memcpy(entry->address, "/sensors", 8);
    Dc_memcpy(entry->text, "invalid value", 13);
    entry = &s_write.answers[1];
    Dc_memcpy(entry->address, "/groups/3/hidden", 16);
    Dc_memcpy(entry->text, "true", 4);
    entry = &s_write.answers[2];
    entry->kind = API_WRITE_ANSWER_ALSO;
    Dc_memcpy(entry->address, "/groups/3/name", 14);
    entry->valueView = DC_STR("\"Hall\"");
    entry = &s_write.answers[3];
    entry->valueView = DC_STR("\"/schedules/1 deleted.\"");
    entry = &s_write.answers[4];
    entry->kind = API_WRITE_ANSWER_NONE_TAKEN;
    entry = &s_write.answers[5];
    entry->kind = API_WRITE_ANSWER_NONE_SET;
}

static void testLegacyAnswers(void)
{
    char room[512];
    RestAnswer answer;

    testParse("/api/KEY/lights/1", HTTP_METHOD_GET);
    Dc_memset(&answer, 0, sizeof(answer));
    JsonWrite_Init(&answer.json, room, sizeof(room));
    RestApi_NotAvailable(&answer, &s_route, HTTP_METHOD_GET, REST_CALL_NO_PATH);
    CHECK(testAnswers(&answer, 404, "[{\"error\":{\"address\":\"/lights/1\",\"description\":\"resource, /lights/1, "
                                    "not available\",\"type\":3}}]"),
          "a GET of a path not known: resource not available");

    Dc_memset(&answer, 0, sizeof(answer));
    JsonWrite_Init(&answer.json, room, sizeof(room));
    RestApi_NotAvailable(&answer, &s_route, HTTP_METHOD_PUT, REST_CALL_NO_PATH);
    CHECK(testAnswers(&answer, 404, "[{\"error\":{\"address\":\"/lights/1\",\"description\":\"method, PUT, not "
                                    "available for resource, /lights/1\",\"type\":4}}]"),
          "any other method of it: method not available");

    Dc_memset(&answer, 0, sizeof(answer));
    JsonWrite_Init(&answer.json, room, sizeof(room));
    RestApi_NotAvailable(&answer, &s_route, HTTP_METHOD_GET, REST_CALL_NO_METHOD);
    CHECK(testAnswers(&answer, 404, "[{\"error\":{\"address\":\"/lights/1\",\"description\":\"resource, /lights/1, "
                                    "not available\",\"type\":3}}]"),
          "a GET of a path known without it: resource not available too, as legacy answers any GET its "
          "module leaves");

    Dc_memset(&answer, 0, sizeof(answer));
    JsonWrite_Init(&answer.json, room, sizeof(room));
    RestApi_SuccessId(&answer, 4711);
    CHECK(testAnswers(&answer, 200, "[{\"success\":{\"id\":4711}}]"), "a success of an id");

    Dc_memset(&answer, 0, sizeof(answer));
    JsonWrite_Init(&answer.json, room, sizeof(room));
    testWriteAnswers();
    RestApi_WriteAnswers(&answer, &s_write);
    CHECK(testAnswers(&answer, 400, "[{\"error\":{\"address\":\"/sensors\",\"description\":\"invalid value\","
                                    "\"type\":7}},{\"success\":{\"/groups/3/hidden\":true,"
                                    "\"/groups/3/name\":\"Hall\"}},{\"success\":\"/schedules/1 deleted.\"},{},"
                                    "{\"success\":{}}]"),
          "a write's answers: an error, two successes of one change, a value alone, and none set of each kind");
}

static void testEtag(void)
{
    char a[REST_API_ETAG_LENGTH + 1];
    char b[REST_API_ETAG_LENGTH + 1];

    RestApi_Etag(DC_STR("{\"name\":\"Hall\"}"), a);
    RestApi_Etag(DC_STR("{\"name\":\"Hall\"}"), b);
    CHECK(strlen(a) == REST_API_ETAG_LENGTH && strcmp(a, b) == 0, "an etag of 32 hex digits, the same of the same JSON");
    RestApi_Etag(DC_STR("{\"name\":\"Hal\"}"), b);
    CHECK(strcmp(a, b) != 0, "another of other JSON");
}

static void testNoEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static int testNeighbors(const char *uniqueId)
{
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    return RestDevices_Neighbors(&s_model, DcStr_Bounded(uniqueId, 40), &out) && JsonWrite_Finish(&out, &text) == DC_OK;
}

/* GET /devices/<uniqueid>/neighbors: the route; a router's table in words, a neighbour
   of no IEEE address known; the coordinator's by its uniqueid; one not read yet; one not
   known. */
static void testNeighborTables(void)
{
    ZdpCodecLqiRecord records[2];
    ModelSink sink;
    ModelDevice *device;

    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01/neighbors", HTTP_METHOD_GET);
    CHECK(s_devices.kind == REST_DEVICES_NEIGHBORS && s_devices.isMethodKnown &&
              testIs(s_devices.device, "00:21:2e:ff:ff:00:00:01"),
          "a device's neighbours");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01/neighbors", HTTP_METHOD_POST);
    CHECK(s_devices.kind == REST_DEVICES_NEIGHBORS && !s_devices.isMethodKnown, "no POST of them");

    sink.event = testNoEvent;
    sink.context = 0;
    Model_Init(&s_model, &sink, Harness_Atoms());
    s_model.coordinator = 0x00212EFFFF0A0B0Cu;
    device = Model_Add(&s_model, 0xF0D1B8FFFE000001u);
    Dc_memset(records, 0, sizeof(records));
    records[0].ieee = 0x00212EFFFF0A0B0Cu;
    records[0].deviceType = 0;
    records[0].rxOnWhenIdle = 1;
    records[0].relationship = 2;
    records[0].lqi = 200;
    records[1].ieee = 0xffffffffffffffffu;
    records[1].networkAddress = 0x9ce6;
    records[1].deviceType = 3;
    records[1].rxOnWhenIdle = 2;
    records[1].relationship = 4;
    records[1].lqi = 7;
    ModelNeighbors_Replace(&s_model.neighbors, (uint8_t)Model_IndexOf(&s_model, device), records, 2,
                           1795651200000u);

    CHECK(device && testNeighbors("f0:d1:b8:ff:fe:00:00:01") &&
              strcmp(s_json, "{\"lastread\":\"2026-11-26T00:00:00Z\",\"neighbors\":["
                             "{\"lqi\":200,\"nwk\":\"0x0000\",\"relationship\":\"sibling\",\"rxonwhenidle\":true,"
                             "\"type\":\"coordinator\",\"uniqueid\":\"00:21:2e:ff:ff:0a:0b:0c\"},"
                             "{\"lqi\":7,\"nwk\":\"0x9ce6\",\"relationship\":\"previous child\",\"rxonwhenidle\":null,"
                             "\"type\":\"unknown\",\"uniqueid\":null}]}") == 0,
          "a router's table: the coordinator a sibling; one of no address known, its fields unknown");
    CHECK(testNeighbors("00:21:2e:ff:ff:0a:0b:0c") && strcmp(s_json, "{\"lastread\":null,\"neighbors\":[]}") == 0,
          "the coordinator's by its uniqueid, not read yet: none, no time");
    CHECK(!testNeighbors("00:21:2e:ff:ff:0a:0b:0d") && !testNeighbors("notamac") && !testNeighbors(""),
          "a device not known: none");
}

static int testPosition(const char *body, RestDevicesPosition *position, const char **fault)
{
    return RestDevices_ParsePosition(DcStr_Make(body, (uint32_t)strlen(body)), position, fault);
}

/* GET and PUT /devices/<uniqueid>/position: the route; a device's place as JSON, pinned
   or not, and the coordinator's by its uniqueid; a PUT's body read: a place, a place let go,
   each fault by its member. The model is the neighbours' test's. */
static void testPlace(uint64_t ieee, const char *expected)
{
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestDevices_Position(&s_model, ieee, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK && strcmp(s_json, expected) == 0, expected);
}

static void testPositions(void)
{
    const uint64_t coordinator = 0x00212EFFFF0A0B0Cu;
    RestDevicesPosition position;
    ModelDevice *device = (ModelDevice *)Model_DeviceOf(&s_model, 0xF0D1B8FFFE000001u);
    const char *fault;

    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01/position", HTTP_METHOD_PUT);
    CHECK(s_devices.kind == REST_DEVICES_POSITION && s_devices.isMethodKnown &&
              testIs(s_devices.device, "00:21:2e:ff:ff:00:00:01"),
          "a device's place, put");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01/position", HTTP_METHOD_GET);
    CHECK(s_devices.kind == REST_DEVICES_POSITION && s_devices.isMethodKnown, "and read");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01/position", HTTP_METHOD_DELETE);
    CHECK(s_devices.kind == REST_DEVICES_POSITION && !s_devices.isMethodKnown, "no DELETE of it");

    CHECK(device && RestDevices_Placeable(&s_model, DC_STR("f0:d1:b8:ff:fe:00:00:01")) == device->ieee &&
              RestDevices_Placeable(&s_model, DC_STR("00:21:2e:ff:ff:0a:0b:0c")) == coordinator &&
              RestDevices_Placeable(&s_model, DC_STR("00:21:2e:ff:ff:0a:0b:0d")) == 0 &&
              RestDevices_Placeable(&s_model, DC_STR("notamac")) == 0,
          "a device and the coordinator are placed, nothing else");

    if (device)
    {
        testPlace(device->ieee, "{\"pinned\":false}");
        device->isPinned = 1;
        device->pinX = -120;
        device->pinY = 45;
        testPlace(device->ieee, "{\"pinned\":true,\"x\":-120,\"y\":45}");
        device->isPinned = 0;
    }

    testPlace(coordinator, "{\"pinned\":false}");
    s_model.pinnedCoordinator = coordinator;
    s_model.coordinatorPinX = 300;
    s_model.coordinatorPinY = -150;
    testPlace(coordinator, "{\"pinned\":true,\"x\":300,\"y\":-150}");
    s_model.pinnedCoordinator = 0x00212EFFFF001234u;
    testPlace(coordinator, "{\"pinned\":false}");
    s_model.pinnedCoordinator = 0;

    CHECK(testPosition("{\"x\": -120, \"y\": 45}", &position, &fault) && position.isPinned && position.x == -120 &&
              position.y == 45,
          "a place pins it");
    CHECK(testPosition("{\"pinned\": true, \"x\": 0, \"y\": 100000}", &position, &fault) && position.isPinned &&
              position.y == 100000,
          "pinned true beside it, at the farthest");
    CHECK(testPosition("{\"pinned\": false}", &position, &fault) && !position.isPinned, "pinned false lets it go");
    CHECK(testPosition("{\"pinned\": false, \"x\": \"far\"}", &position, &fault) && !position.isPinned,
          "its coordinates then not read");
    CHECK(!testPosition("{\"x\": 1.5, \"y\": 2}", &position, &fault) && fault && strcmp(fault, "x") == 0,
          "a coordinate not whole: x at fault");
    CHECK(!testPosition("{\"x\": 1, \"y\": -100001}", &position, &fault) && fault && strcmp(fault, "y") == 0,
          "beyond the farthest: y at fault");
    CHECK(!testPosition("{\"x\": 1}", &position, &fault) && fault && fault[0] == '\0',
          "one missing: missing, as none of them is");
    CHECK(!testPosition("{\"pinned\": 1, \"x\": 1, \"y\": 1}", &position, &fault) && fault &&
              strcmp(fault, "pinned") == 0,
          "pinned not true or false");
    CHECK(!testPosition("{\"name\": \"x\"}", &position, &fault) && fault && fault[0] == '\0', "none of them");
    CHECK(!testPosition("[1, 2]", &position, &fault) && !fault && !testPosition("{", &position, &fault) && !fault,
          "no JSON object");
}

/* both introspect paths, GET alone; the item's name of any parts, a view into the path */
static void testIntrospectRoutes(void)
{
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01/introspect", HTTP_METHOD_GET);
    CHECK(s_devices.kind == REST_DEVICES_INTROSPECT && s_devices.isMethodKnown &&
              testIs(s_devices.device, "00:21:2e:ff:ff:00:00:01"),
          "a device's introspect");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01-01-1000/state/buttonevent/introspect", HTTP_METHOD_GET);
    CHECK(s_devices.kind == REST_DEVICES_ITEM_INTROSPECT && s_devices.isMethodKnown &&
              testIs(s_devices.device, "00:21:2e:ff:ff:00:00:01-01-1000") && testIs(s_devices.item, "state/buttonevent"),
          "an item's, its name the parts between");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01-01/config/on/startup/introspect", HTTP_METHOD_GET);
    CHECK(s_devices.kind == REST_DEVICES_ITEM_INTROSPECT && testIs(s_devices.item, "config/on/startup"),
          "of three parts too");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01-01/state/on/introspect", HTTP_METHOD_PUT);
    CHECK(s_devices.kind == REST_DEVICES_ITEM_INTROSPECT && !s_devices.isMethodKnown, "no PUT of it");
}

int main(void)
{
    testRoutes();
    testIntrospectRoutes();
    testNeighborTables();
    testPositions();
    testLegacyAnswers();
    testEtag();
    testCommands();
    return Harness_Finish("unit.rest");
}
