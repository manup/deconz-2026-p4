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
   read (rest_devices.h); legacy's answers, octet for octet (rest_api.h). */

#include <string.h>
#include "harness.h"
#include "dc_mem.h"
#include "rest_api.h"
#include "rest_route.h"
#include "rest_devices.h"

static RestRoute s_route;
static RestDevicesRoute s_devices;
static RestCommands s_commands;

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
    CHECK(s_route.kind == REST_ROUTE_RESOURCE && testIs(s_route.key, "KEY") && s_route.name.length == 0 &&
          testIs(s_route.resource, "/"), "/api/<key>: its key, no resource, the address /");

    testParse("/api/KEY/devices", HTTP_METHOD_GET);
    CHECK(s_route.kind == REST_ROUTE_RESOURCE && testIs(s_route.key, "KEY") && testIs(s_route.name, "devices") &&
          testIs(s_route.resource, "/devices"), "GET /api/<key>/devices, its key, its resource's name and address");
    CHECK(s_devices.kind == REST_DEVICES_LIST && s_devices.isMethodKnown, "the listing of /devices");
    testParse("//api//KEY//devices/", HTTP_METHOD_GET);
    CHECK(s_devices.kind == REST_DEVICES_LIST && testIs(s_route.resource, "/devices"),
          "empty parts skipped, as legacy's split skips them");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01", HTTP_METHOD_GET);
    CHECK(s_devices.kind == REST_DEVICES_DEVICE && testIs(s_devices.device, "00:21:2e:ff:ff:00:00:01"), "a device");
    testParse("/api/KEY/devices/00:21:2e:ff:ff:00:00:01", HTTP_METHOD_PUT);
    CHECK(s_devices.kind == REST_DEVICES_DEVICE && !s_devices.isMethodKnown, "no PUT of a device");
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
    CHECK(s_route.kind == REST_ROUTE_RESOURCE && testIs(s_route.name, "lights") &&
          testIs(s_route.resource, "/lights/1/state"),
          "a legacy resource not built: its name, its address the path after the key");
}

static DcStatus testRead(const char *body, uint32_t *bad)
{
    return RestDevices_ParseCommands(body, (uint32_t)strlen(body), &s_commands, bad);
}

static void testCommands(void)
{
    uint32_t bad = 0;

    CHECK(testRead("[{\"command\": \"on\"}, {\"command\": \"bri\", \"params\": {\"bri\": 120, \"transitiontime\": 4.5, "
                   "\"name\": \"x\", \"fast\": true}}]", &bad) == DC_OK && s_commands.count == 2,
          "two commands, the second with four parameters");
    CHECK(strcmp(s_commands.commands[0].name, "on") == 0 && s_commands.commands[0].paramCount == 0 &&
          strcmp(s_commands.commands[1].name, "bri") == 0 && s_commands.commands[1].paramCount == 4,
          "each its name, its parameters with it");
    CHECK(strcmp(s_commands.commands[1].params[0].name, "bri") == 0 &&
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
    CHECK(testRead("[{\"command\": \"on\", \"params\": {\"x\": null}}]", &bad) == DC_ERR_INVALID,
          "a value that is null: refused");
    CHECK(testRead("[{\"command\":\"a\"},{\"command\":\"a\"},{\"command\":\"a\"},{\"command\":\"a\"},{\"command\":\"a\"},"
                   "{\"command\":\"a\"},{\"command\":\"a\"},{\"command\":\"a\"},{\"command\":\"a\"}]", &bad) ==
          DC_ERR_NO_SPACE, "more commands than a request takes: refused");
}

/* 1 when answer has status and the JSON expected */
static int testAnswers(RestAnswer *answer, uint16_t status, const char *expected)
{
    DcStr text;

    if (JsonOut_Finish(&answer->json, &text) != DC_OK)
        return 0;

    return answer->status == status && testIs(text, expected);
}

static void testLegacyAnswers(void)
{
    char room[512];
    RestAnswer answer;

    testParse("/api/KEY/lights/1", HTTP_METHOD_GET);
    Dc_memset(&answer, 0, sizeof(answer));
    JsonOut_Init(&answer.json, room, sizeof(room));
    RestApi_NotAvailable(&answer, &s_route, HTTP_METHOD_GET, REST_CALL_NO_PATH);
    CHECK(testAnswers(&answer, 404, "[{\"error\":{\"address\":\"/lights/1\",\"description\":\"resource, /lights/1, "
                                    "not available\",\"type\":3}}]"),
          "a GET of a path not known: resource not available");

    Dc_memset(&answer, 0, sizeof(answer));
    JsonOut_Init(&answer.json, room, sizeof(room));
    RestApi_NotAvailable(&answer, &s_route, HTTP_METHOD_PUT, REST_CALL_NO_PATH);
    CHECK(testAnswers(&answer, 404, "[{\"error\":{\"address\":\"/lights/1\",\"description\":\"method, PUT, not "
                                    "available for resource, /lights/1\",\"type\":4}}]"),
          "any other method of it: method not available");

    Dc_memset(&answer, 0, sizeof(answer));
    JsonOut_Init(&answer.json, room, sizeof(room));
    RestApi_NotAvailable(&answer, &s_route, HTTP_METHOD_GET, REST_CALL_NO_METHOD);
    CHECK(testAnswers(&answer, 404, "[{\"error\":{\"address\":\"/lights/1\",\"description\":\"method, GET, not "
                                    "available for resource, /lights/1\",\"type\":4}}]"),
          "a GET of a path known without it: method not available");

    Dc_memset(&answer, 0, sizeof(answer));
    JsonOut_Init(&answer.json, room, sizeof(room));
    RestApi_SuccessId(&answer, 4711);
    CHECK(testAnswers(&answer, 200, "[{\"success\":{\"id\":4711}}]"), "a success of an id");
}

int main(void)
{
    testRoutes();
    testLegacyAnswers();
    testCommands();
    return Harness_Finish("unit.rest");
}
