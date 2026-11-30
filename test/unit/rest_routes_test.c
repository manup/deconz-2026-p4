/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The route of /devices, each path's shape for each method: what it names, its ids and whether the
   method is the path's. A row a path, a method and what it is told. */

#include <string.h>

#include "harness.h"
#include "u_sstream_ex.h"
#include "rest_devices.h"
#include "rest_route.h"

typedef struct TestRow
{
    const char *path;
    HttpMethod method;
    const char *routed;
} TestRow;

static const TestRow s_rows[] = {
    { "/devices", HTTP_METHOD_OTHER, "devices '' '' '' not" },
    { "/devices", HTTP_METHOD_GET, "devices '' '' '' known" },
    { "/devices", HTTP_METHOD_HEAD, "devices '' '' '' known" },
    { "/devices", HTTP_METHOD_POST, "devices '' '' '' not" },
    { "/devices", HTTP_METHOD_PUT, "devices '' '' '' not" },
    { "/devices", HTTP_METHOD_DELETE, "devices '' '' '' not" },
    { "/devices", HTTP_METHOD_OPTIONS, "devices '' '' '' not" },
    { "/devices", HTTP_METHOD_PATCH, "devices '' '' '' not" },
    { "/devices/requests", HTTP_METHOD_OTHER, "requests '' '' '' not" },
    { "/devices/requests", HTTP_METHOD_GET, "requests '' '' '' known" },
    { "/devices/requests", HTTP_METHOD_HEAD, "requests '' '' '' not" },
    { "/devices/requests", HTTP_METHOD_POST, "requests '' '' '' not" },
    { "/devices/requests", HTTP_METHOD_PUT, "requests '' '' '' not" },
    { "/devices/requests", HTTP_METHOD_DELETE, "requests '' '' '' not" },
    { "/devices/requests", HTTP_METHOD_OPTIONS, "requests '' '' '' not" },
    { "/devices/requests", HTTP_METHOD_PATCH, "requests '' '' '' not" },
    { "/devices/requests/7", HTTP_METHOD_OTHER, "request '' '' '7' not" },
    { "/devices/requests/7", HTTP_METHOD_GET, "request '' '' '7' known" },
    { "/devices/requests/7", HTTP_METHOD_HEAD, "request '' '' '7' known" },
    { "/devices/requests/7", HTTP_METHOD_POST, "request '' '' '7' not" },
    { "/devices/requests/7", HTTP_METHOD_PUT, "request '' '' '7' not" },
    { "/devices/requests/7", HTTP_METHOD_DELETE, "request '' '' '7' known" },
    { "/devices/requests/7", HTTP_METHOD_OPTIONS, "request '' '' '7' not" },
    { "/devices/requests/7", HTTP_METHOD_PATCH, "request '' '' '7' not" },
    { "/devices/U", HTTP_METHOD_OTHER, "device 'U' '' '' not" },
    { "/devices/U", HTTP_METHOD_GET, "device 'U' '' '' known" },
    { "/devices/U", HTTP_METHOD_HEAD, "device 'U' '' '' known" },
    { "/devices/U", HTTP_METHOD_POST, "device 'U' '' '' not" },
    { "/devices/U", HTTP_METHOD_PUT, "device 'U' '' '' not" },
    { "/devices/U", HTTP_METHOD_DELETE, "device 'U' '' '' known" },
    { "/devices/U", HTTP_METHOD_OPTIONS, "device 'U' '' '' not" },
    { "/devices/U", HTTP_METHOD_PATCH, "device 'U' '' '' not" },
    { "/devices/U/neighbors", HTTP_METHOD_OTHER, "neighbors 'U' '' '' not" },
    { "/devices/U/neighbors", HTTP_METHOD_GET, "neighbors 'U' '' '' known" },
    { "/devices/U/neighbors", HTTP_METHOD_HEAD, "neighbors 'U' '' '' known" },
    { "/devices/U/neighbors", HTTP_METHOD_POST, "neighbors 'U' '' '' not" },
    { "/devices/U/neighbors", HTTP_METHOD_PUT, "neighbors 'U' '' '' not" },
    { "/devices/U/neighbors", HTTP_METHOD_DELETE, "neighbors 'U' '' '' not" },
    { "/devices/U/neighbors", HTTP_METHOD_OPTIONS, "neighbors 'U' '' '' not" },
    { "/devices/U/neighbors", HTTP_METHOD_PATCH, "neighbors 'U' '' '' not" },
    { "/devices/U/position", HTTP_METHOD_OTHER, "position 'U' '' '' not" },
    { "/devices/U/position", HTTP_METHOD_GET, "position 'U' '' '' known" },
    { "/devices/U/position", HTTP_METHOD_HEAD, "position 'U' '' '' known" },
    { "/devices/U/position", HTTP_METHOD_POST, "position 'U' '' '' not" },
    { "/devices/U/position", HTTP_METHOD_PUT, "position 'U' '' '' known" },
    { "/devices/U/position", HTTP_METHOD_DELETE, "position 'U' '' '' not" },
    { "/devices/U/position", HTTP_METHOD_OPTIONS, "position 'U' '' '' not" },
    { "/devices/U/position", HTTP_METHOD_PATCH, "position 'U' '' '' not" },
    { "/devices/U/subdevices/S/commands", HTTP_METHOD_OTHER, "commands 'U' 'S' '' not" },
    { "/devices/U/subdevices/S/commands", HTTP_METHOD_GET, "commands 'U' 'S' '' known" },
    { "/devices/U/subdevices/S/commands", HTTP_METHOD_HEAD, "commands 'U' 'S' '' known" },
    { "/devices/U/subdevices/S/commands", HTTP_METHOD_POST, "commands 'U' 'S' '' known" },
    { "/devices/U/subdevices/S/commands", HTTP_METHOD_PUT, "commands 'U' 'S' '' not" },
    { "/devices/U/subdevices/S/commands", HTTP_METHOD_DELETE, "commands 'U' 'S' '' not" },
    { "/devices/U/subdevices/S/commands", HTTP_METHOD_OPTIONS, "commands 'U' 'S' '' not" },
    { "/devices/U/subdevices/S/commands", HTTP_METHOD_PATCH, "commands 'U' 'S' '' not" },
    { "/devices/U/x", HTTP_METHOD_OTHER, "none" },
    { "/devices/U/x", HTTP_METHOD_GET, "none" },
    { "/devices/U/x", HTTP_METHOD_HEAD, "none" },
    { "/devices/U/x", HTTP_METHOD_POST, "none" },
    { "/devices/U/x", HTTP_METHOD_PUT, "none" },
    { "/devices/U/x", HTTP_METHOD_DELETE, "none" },
    { "/devices/U/x", HTTP_METHOD_OPTIONS, "none" },
    { "/devices/U/x", HTTP_METHOD_PATCH, "none" },
    { "/devices/U/subdevices/S/x", HTTP_METHOD_OTHER, "none" },
    { "/devices/U/subdevices/S/x", HTTP_METHOD_GET, "none" },
    { "/devices/U/subdevices/S/x", HTTP_METHOD_HEAD, "none" },
    { "/devices/U/subdevices/S/x", HTTP_METHOD_POST, "none" },
    { "/devices/U/subdevices/S/x", HTTP_METHOD_PUT, "none" },
    { "/devices/U/subdevices/S/x", HTTP_METHOD_DELETE, "none" },
    { "/devices/U/subdevices/S/x", HTTP_METHOD_OPTIONS, "none" },
    { "/devices/U/subdevices/S/x", HTTP_METHOD_PATCH, "none" },
    { "/devices/U/subdevices", HTTP_METHOD_OTHER, "none" },
    { "/devices/U/subdevices", HTTP_METHOD_GET, "none" },
    { "/devices/U/subdevices", HTTP_METHOD_HEAD, "none" },
    { "/devices/U/subdevices", HTTP_METHOD_POST, "none" },
    { "/devices/U/subdevices", HTTP_METHOD_PUT, "none" },
    { "/devices/U/subdevices", HTTP_METHOD_DELETE, "none" },
    { "/devices/U/subdevices", HTTP_METHOD_OPTIONS, "none" },
    { "/devices/U/subdevices", HTTP_METHOD_PATCH, "none" },
    { "/devices/requests/7/x", HTTP_METHOD_OTHER, "none" },
    { "/devices/requests/7/x", HTTP_METHOD_GET, "none" },
    { "/devices/requests/7/x", HTTP_METHOD_HEAD, "none" },
    { "/devices/requests/7/x", HTTP_METHOD_POST, "none" },
    { "/devices/requests/7/x", HTTP_METHOD_PUT, "none" },
    { "/devices/requests/7/x", HTTP_METHOD_DELETE, "none" },
    { "/devices/requests/7/x", HTTP_METHOD_OPTIONS, "none" },
    { "/devices/requests/7/x", HTTP_METHOD_PATCH, "none" },
};

static const char *const s_kinds[] = {
    [REST_DEVICES_NONE] = "none",
    [REST_DEVICES_LIST] = "devices",
    [REST_DEVICES_DEVICE] = "device",
    [REST_DEVICES_COMMANDS] = "commands",
    [REST_DEVICES_REQUEST] = "request",
    [REST_DEVICES_REQUESTS] = "requests",
    [REST_DEVICES_NEIGHBORS] = "neighbors",
    [REST_DEVICES_POSITION] = "position",
    [REST_DEVICES_INTROSPECT] = "introspect",
    [REST_DEVICES_ITEM_INTROSPECT] = "item introspect",
};

static void testText(U_SStream *ss, DcStr text)
{
    U_sstream_put_str(ss, " '");
    U_sstream_put_strn(ss, text.text, text.length);
    U_sstream_put_str(ss, "'");
}

/* what the route tells of path and method, as text: its kind, ids and whether the method is its */
static void testRouted(const char *path, HttpMethod method, char *out, uint32_t cap)
{
    char full[96];
    RestRoute parsed;
    RestDevicesRoute route;
    U_SStream ss;

    U_sstream_init(&ss, full, sizeof(full));
    U_sstream_put_str(&ss, "/api/KEY");
    U_sstream_put_str(&ss, path);
    RestRoute_Parse(DcStr_Make(full, U_sstream_pos(&ss)), method, &parsed);
    RestDevices_Route(&parsed, method, &route);
    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, s_kinds[route.kind]);

    if (route.kind == REST_DEVICES_NONE)
        return;

    testText(&ss, route.device);
    testText(&ss, route.subDevice);
    testText(&ss, route.requestId);

    if (route.isMethodKnown)
        U_sstream_put_str(&ss, " known");
    else
        U_sstream_put_str(&ss, " not");
}

int main(void)
{
    char routed[96];
    uint32_t i;

    for (i = 0; i < sizeof(s_rows) / sizeof(s_rows[0]); i++)
    {
        testRouted(s_rows[i].path, s_rows[i].method, routed, sizeof(routed));
        CHECK(strcmp(routed, s_rows[i].routed) == 0, s_rows[i].path);
    }

    return Harness_Finish("unit.rest_routes");
}
