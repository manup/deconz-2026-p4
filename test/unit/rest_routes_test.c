/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The routes of /lights, /sensors and /groups, each path's shape for each method: what it names,
   its id and whether the method is the path's. A row a path, a method and what it is told. */

#include <string.h>

#include "harness.h"
#include "u_sstream_ex.h"
#include "rest_groups.h"
#include "rest_lights.h"
#include "rest_route.h"
#include "rest_sensors.h"

typedef struct TestRow
{
    const char *path;
    HttpMethod method;
    const char *routed;
} TestRow;

/* each path's shape, for each method: what the routes told of it before they were one table */
static const TestRow s_rows[] = {
    { "/lights", HTTP_METHOD_OTHER, "lights 0 not" },
    { "/lights", HTTP_METHOD_GET, "lights 0 known" },
    { "/lights", HTTP_METHOD_HEAD, "lights 0 known" },
    { "/lights", HTTP_METHOD_POST, "lights 0 not" },
    { "/lights", HTTP_METHOD_PUT, "lights 0 not" },
    { "/lights", HTTP_METHOD_DELETE, "lights 0 not" },
    { "/lights", HTTP_METHOD_OPTIONS, "lights 0 not" },
    { "/lights", HTTP_METHOD_PATCH, "lights 0 not" },
    { "/lights/5", HTTP_METHOD_OTHER, "light 5 not" },
    { "/lights/5", HTTP_METHOD_GET, "light 5 known" },
    { "/lights/5", HTTP_METHOD_HEAD, "light 5 known" },
    { "/lights/5", HTTP_METHOD_POST, "light 5 not" },
    { "/lights/5", HTTP_METHOD_PUT, "light 5 not" },
    { "/lights/5", HTTP_METHOD_DELETE, "light 5 not" },
    { "/lights/5", HTTP_METHOD_OPTIONS, "light 5 not" },
    { "/lights/5", HTTP_METHOD_PATCH, "light 5 not" },
    { "/lights/0", HTTP_METHOD_OTHER, "light 0 not" },
    { "/lights/0", HTTP_METHOD_GET, "light 0 known" },
    { "/lights/0", HTTP_METHOD_HEAD, "light 0 known" },
    { "/lights/0", HTTP_METHOD_POST, "light 0 not" },
    { "/lights/0", HTTP_METHOD_PUT, "light 0 not" },
    { "/lights/0", HTTP_METHOD_DELETE, "light 0 not" },
    { "/lights/0", HTTP_METHOD_OPTIONS, "light 0 not" },
    { "/lights/0", HTTP_METHOD_PATCH, "light 0 not" },
    { "/lights/05", HTTP_METHOD_OTHER, "light 0 not" },
    { "/lights/05", HTTP_METHOD_GET, "light 0 known" },
    { "/lights/05", HTTP_METHOD_HEAD, "light 0 known" },
    { "/lights/05", HTTP_METHOD_POST, "light 0 not" },
    { "/lights/05", HTTP_METHOD_PUT, "light 0 not" },
    { "/lights/05", HTTP_METHOD_DELETE, "light 0 not" },
    { "/lights/05", HTTP_METHOD_OPTIONS, "light 0 not" },
    { "/lights/05", HTTP_METHOD_PATCH, "light 0 not" },
    { "/lights/65536", HTTP_METHOD_OTHER, "light 0 not" },
    { "/lights/65536", HTTP_METHOD_GET, "light 0 known" },
    { "/lights/65536", HTTP_METHOD_HEAD, "light 0 known" },
    { "/lights/65536", HTTP_METHOD_POST, "light 0 not" },
    { "/lights/65536", HTTP_METHOD_PUT, "light 0 not" },
    { "/lights/65536", HTTP_METHOD_DELETE, "light 0 not" },
    { "/lights/65536", HTTP_METHOD_OPTIONS, "light 0 not" },
    { "/lights/65536", HTTP_METHOD_PATCH, "light 0 not" },
    { "/lights/new", HTTP_METHOD_OTHER, "none" },
    { "/lights/new", HTTP_METHOD_GET, "none" },
    { "/lights/new", HTTP_METHOD_HEAD, "none" },
    { "/lights/new", HTTP_METHOD_POST, "none" },
    { "/lights/new", HTTP_METHOD_PUT, "none" },
    { "/lights/new", HTTP_METHOD_DELETE, "none" },
    { "/lights/new", HTTP_METHOD_OPTIONS, "none" },
    { "/lights/new", HTTP_METHOD_PATCH, "none" },
    { "/lights/5/state", HTTP_METHOD_OTHER, "light-state 5 not" },
    { "/lights/5/state", HTTP_METHOD_GET, "light-state 5 not" },
    { "/lights/5/state", HTTP_METHOD_HEAD, "light-state 5 not" },
    { "/lights/5/state", HTTP_METHOD_POST, "light-state 5 not" },
    { "/lights/5/state", HTTP_METHOD_PUT, "light-state 5 known" },
    { "/lights/5/state", HTTP_METHOD_DELETE, "light-state 5 not" },
    { "/lights/5/state", HTTP_METHOD_OPTIONS, "light-state 5 not" },
    { "/lights/5/state", HTTP_METHOD_PATCH, "light-state 5 not" },
    { "/lights/5/x", HTTP_METHOD_OTHER, "none" },
    { "/lights/5/x", HTTP_METHOD_GET, "none" },
    { "/lights/5/x", HTTP_METHOD_HEAD, "none" },
    { "/lights/5/x", HTTP_METHOD_POST, "none" },
    { "/lights/5/x", HTTP_METHOD_PUT, "none" },
    { "/lights/5/x", HTTP_METHOD_DELETE, "none" },
    { "/lights/5/x", HTTP_METHOD_OPTIONS, "none" },
    { "/lights/5/x", HTTP_METHOD_PATCH, "none" },
    { "/lights/5/state/on", HTTP_METHOD_OTHER, "none" },
    { "/lights/5/state/on", HTTP_METHOD_GET, "none" },
    { "/lights/5/state/on", HTTP_METHOD_HEAD, "none" },
    { "/lights/5/state/on", HTTP_METHOD_POST, "none" },
    { "/lights/5/state/on", HTTP_METHOD_PUT, "none" },
    { "/lights/5/state/on", HTTP_METHOD_DELETE, "none" },
    { "/lights/5/state/on", HTTP_METHOD_OPTIONS, "none" },
    { "/lights/5/state/on", HTTP_METHOD_PATCH, "none" },
    { "/sensors", HTTP_METHOD_OTHER, "sensors '' not" },
    { "/sensors", HTTP_METHOD_GET, "sensors '' known" },
    { "/sensors", HTTP_METHOD_HEAD, "sensors '' known" },
    { "/sensors", HTTP_METHOD_POST, "sensors '' known" },
    { "/sensors", HTTP_METHOD_PUT, "sensors '' not" },
    { "/sensors", HTTP_METHOD_DELETE, "sensors '' not" },
    { "/sensors", HTTP_METHOD_OPTIONS, "sensors '' not" },
    { "/sensors", HTTP_METHOD_PATCH, "sensors '' not" },
    { "/sensors/new", HTTP_METHOD_OTHER, "sensors-new '' not" },
    { "/sensors/new", HTTP_METHOD_GET, "sensors-new '' known" },
    { "/sensors/new", HTTP_METHOD_HEAD, "sensors-new '' known" },
    { "/sensors/new", HTTP_METHOD_POST, "sensors-new '' not" },
    { "/sensors/new", HTTP_METHOD_PUT, "sensors-new '' not" },
    { "/sensors/new", HTTP_METHOD_DELETE, "sensors-new '' not" },
    { "/sensors/new", HTTP_METHOD_OPTIONS, "sensors-new '' not" },
    { "/sensors/new", HTTP_METHOD_PATCH, "sensors-new '' not" },
    { "/sensors/5", HTTP_METHOD_OTHER, "sensor '5' not" },
    { "/sensors/5", HTTP_METHOD_GET, "sensor '5' known" },
    { "/sensors/5", HTTP_METHOD_HEAD, "sensor '5' known" },
    { "/sensors/5", HTTP_METHOD_POST, "sensor '5' not" },
    { "/sensors/5", HTTP_METHOD_PUT, "sensor '5' known" },
    { "/sensors/5", HTTP_METHOD_DELETE, "sensor '5' known" },
    { "/sensors/5", HTTP_METHOD_OPTIONS, "sensor '5' not" },
    { "/sensors/5", HTTP_METHOD_PATCH, "sensor '5' known" },
    { "/sensors/00:15:8d:00:01:71:f3:ac-02-0006", HTTP_METHOD_OTHER, "sensor '00:15:8d:00:01:71:f3:ac-02-0006' not" },
    { "/sensors/00:15:8d:00:01:71:f3:ac-02-0006", HTTP_METHOD_GET, "sensor '00:15:8d:00:01:71:f3:ac-02-0006' known" },
    { "/sensors/00:15:8d:00:01:71:f3:ac-02-0006", HTTP_METHOD_HEAD, "sensor '00:15:8d:00:01:71:f3:ac-02-0006' known" },
    { "/sensors/00:15:8d:00:01:71:f3:ac-02-0006", HTTP_METHOD_POST, "sensor '00:15:8d:00:01:71:f3:ac-02-0006' not" },
    { "/sensors/00:15:8d:00:01:71:f3:ac-02-0006", HTTP_METHOD_PUT, "sensor '00:15:8d:00:01:71:f3:ac-02-0006' known" },
    { "/sensors/00:15:8d:00:01:71:f3:ac-02-0006", HTTP_METHOD_DELETE,
      "sensor '00:15:8d:00:01:71:f3:ac-02-0006' known" },
    { "/sensors/00:15:8d:00:01:71:f3:ac-02-0006", HTTP_METHOD_OPTIONS, "sensor '00:15:8d:00:01:71:f3:ac-02-0006' not" },
    { "/sensors/00:15:8d:00:01:71:f3:ac-02-0006", HTTP_METHOD_PATCH, "sensor '00:15:8d:00:01:71:f3:ac-02-0006' known" },
    { "/sensors/5/state", HTTP_METHOD_OTHER, "sensor-state '5' not" },
    { "/sensors/5/state", HTTP_METHOD_GET, "sensor-state '5' not" },
    { "/sensors/5/state", HTTP_METHOD_HEAD, "sensor-state '5' not" },
    { "/sensors/5/state", HTTP_METHOD_POST, "sensor-state '5' not" },
    { "/sensors/5/state", HTTP_METHOD_PUT, "sensor-state '5' known" },
    { "/sensors/5/state", HTTP_METHOD_DELETE, "sensor-state '5' not" },
    { "/sensors/5/state", HTTP_METHOD_OPTIONS, "sensor-state '5' not" },
    { "/sensors/5/state", HTTP_METHOD_PATCH, "sensor-state '5' known" },
    { "/sensors/5/config", HTTP_METHOD_OTHER, "sensor-config '5' not" },
    { "/sensors/5/config", HTTP_METHOD_GET, "sensor-config '5' not" },
    { "/sensors/5/config", HTTP_METHOD_HEAD, "sensor-config '5' not" },
    { "/sensors/5/config", HTTP_METHOD_POST, "sensor-config '5' not" },
    { "/sensors/5/config", HTTP_METHOD_PUT, "sensor-config '5' known" },
    { "/sensors/5/config", HTTP_METHOD_DELETE, "sensor-config '5' not" },
    { "/sensors/5/config", HTTP_METHOD_OPTIONS, "sensor-config '5' not" },
    { "/sensors/5/config", HTTP_METHOD_PATCH, "sensor-config '5' known" },
    { "/sensors/5/x", HTTP_METHOD_OTHER, "none" },
    { "/sensors/5/x", HTTP_METHOD_GET, "none" },
    { "/sensors/5/x", HTTP_METHOD_HEAD, "none" },
    { "/sensors/5/x", HTTP_METHOD_POST, "none" },
    { "/sensors/5/x", HTTP_METHOD_PUT, "none" },
    { "/sensors/5/x", HTTP_METHOD_DELETE, "none" },
    { "/sensors/5/x", HTTP_METHOD_OPTIONS, "none" },
    { "/sensors/5/x", HTTP_METHOD_PATCH, "none" },
    { "/sensors/5/state/x", HTTP_METHOD_OTHER, "none" },
    { "/sensors/5/state/x", HTTP_METHOD_GET, "none" },
    { "/sensors/5/state/x", HTTP_METHOD_HEAD, "none" },
    { "/sensors/5/state/x", HTTP_METHOD_POST, "none" },
    { "/sensors/5/state/x", HTTP_METHOD_PUT, "none" },
    { "/sensors/5/state/x", HTTP_METHOD_DELETE, "none" },
    { "/sensors/5/state/x", HTTP_METHOD_OPTIONS, "none" },
    { "/sensors/5/state/x", HTTP_METHOD_PATCH, "none" },
    { "/groups", HTTP_METHOD_OTHER, "groups - not" },
    { "/groups", HTTP_METHOD_GET, "groups - known" },
    { "/groups", HTTP_METHOD_HEAD, "groups - known" },
    { "/groups", HTTP_METHOD_POST, "groups - known" },
    { "/groups", HTTP_METHOD_PUT, "groups - not" },
    { "/groups", HTTP_METHOD_DELETE, "groups - not" },
    { "/groups", HTTP_METHOD_OPTIONS, "groups - not" },
    { "/groups", HTTP_METHOD_PATCH, "groups - not" },
    { "/groups/0", HTTP_METHOD_OTHER, "group 0 not" },
    { "/groups/0", HTTP_METHOD_GET, "group 0 known" },
    { "/groups/0", HTTP_METHOD_HEAD, "group 0 known" },
    { "/groups/0", HTTP_METHOD_POST, "group 0 not" },
    { "/groups/0", HTTP_METHOD_PUT, "group 0 known" },
    { "/groups/0", HTTP_METHOD_DELETE, "group 0 known" },
    { "/groups/0", HTTP_METHOD_OPTIONS, "group 0 not" },
    { "/groups/0", HTTP_METHOD_PATCH, "group 0 known" },
    { "/groups/5", HTTP_METHOD_OTHER, "group 5 not" },
    { "/groups/5", HTTP_METHOD_GET, "group 5 known" },
    { "/groups/5", HTTP_METHOD_HEAD, "group 5 known" },
    { "/groups/5", HTTP_METHOD_POST, "group 5 not" },
    { "/groups/5", HTTP_METHOD_PUT, "group 5 known" },
    { "/groups/5", HTTP_METHOD_DELETE, "group 5 known" },
    { "/groups/5", HTTP_METHOD_OPTIONS, "group 5 not" },
    { "/groups/5", HTTP_METHOD_PATCH, "group 5 known" },
    { "/groups/05", HTTP_METHOD_OTHER, "group - not" },
    { "/groups/05", HTTP_METHOD_GET, "group - known" },
    { "/groups/05", HTTP_METHOD_HEAD, "group - known" },
    { "/groups/05", HTTP_METHOD_POST, "group - not" },
    { "/groups/05", HTTP_METHOD_PUT, "group - known" },
    { "/groups/05", HTTP_METHOD_DELETE, "group - known" },
    { "/groups/05", HTTP_METHOD_OPTIONS, "group - not" },
    { "/groups/05", HTTP_METHOD_PATCH, "group - known" },
    { "/groups/x", HTTP_METHOD_OTHER, "group - not" },
    { "/groups/x", HTTP_METHOD_GET, "group - known" },
    { "/groups/x", HTTP_METHOD_HEAD, "group - known" },
    { "/groups/x", HTTP_METHOD_POST, "group - not" },
    { "/groups/x", HTTP_METHOD_PUT, "group - known" },
    { "/groups/x", HTTP_METHOD_DELETE, "group - known" },
    { "/groups/x", HTTP_METHOD_OPTIONS, "group - not" },
    { "/groups/x", HTTP_METHOD_PATCH, "group - known" },
    { "/groups/5/action", HTTP_METHOD_OTHER, "group-action 5 not" },
    { "/groups/5/action", HTTP_METHOD_GET, "group-action 5 not" },
    { "/groups/5/action", HTTP_METHOD_HEAD, "group-action 5 not" },
    { "/groups/5/action", HTTP_METHOD_POST, "group-action 5 not" },
    { "/groups/5/action", HTTP_METHOD_PUT, "group-action 5 known" },
    { "/groups/5/action", HTTP_METHOD_DELETE, "group-action 5 not" },
    { "/groups/5/action", HTTP_METHOD_OPTIONS, "group-action 5 not" },
    { "/groups/5/action", HTTP_METHOD_PATCH, "group-action 5 known" },
    { "/groups/5/scenes", HTTP_METHOD_OTHER, "scenes 5 not" },
    { "/groups/5/scenes", HTTP_METHOD_GET, "scenes 5 known" },
    { "/groups/5/scenes", HTTP_METHOD_HEAD, "scenes 5 known" },
    { "/groups/5/scenes", HTTP_METHOD_POST, "scenes 5 known" },
    { "/groups/5/scenes", HTTP_METHOD_PUT, "scenes 5 not" },
    { "/groups/5/scenes", HTTP_METHOD_DELETE, "scenes 5 not" },
    { "/groups/5/scenes", HTTP_METHOD_OPTIONS, "scenes 5 not" },
    { "/groups/5/scenes", HTTP_METHOD_PATCH, "scenes 5 not" },
    { "/groups/5/scenes/1", HTTP_METHOD_OTHER, "scene 5 '1' 1 not" },
    { "/groups/5/scenes/1", HTTP_METHOD_GET, "scene 5 '1' 1 known" },
    { "/groups/5/scenes/1", HTTP_METHOD_HEAD, "scene 5 '1' 1 known" },
    { "/groups/5/scenes/1", HTTP_METHOD_POST, "scene 5 '1' 1 not" },
    { "/groups/5/scenes/1", HTTP_METHOD_PUT, "scene 5 '1' 1 known" },
    { "/groups/5/scenes/1", HTTP_METHOD_DELETE, "scene 5 '1' 1 known" },
    { "/groups/5/scenes/1", HTTP_METHOD_OPTIONS, "scene 5 '1' 1 not" },
    { "/groups/5/scenes/1", HTTP_METHOD_PATCH, "scene 5 '1' 1 known" },
    { "/groups/5/scenes/0", HTTP_METHOD_OTHER, "scene 5 '0' 0 not" },
    { "/groups/5/scenes/0", HTTP_METHOD_GET, "scene 5 '0' 0 known" },
    { "/groups/5/scenes/0", HTTP_METHOD_HEAD, "scene 5 '0' 0 known" },
    { "/groups/5/scenes/0", HTTP_METHOD_POST, "scene 5 '0' 0 not" },
    { "/groups/5/scenes/0", HTTP_METHOD_PUT, "scene 5 '0' 0 known" },
    { "/groups/5/scenes/0", HTTP_METHOD_DELETE, "scene 5 '0' 0 known" },
    { "/groups/5/scenes/0", HTTP_METHOD_OPTIONS, "scene 5 '0' 0 not" },
    { "/groups/5/scenes/0", HTTP_METHOD_PATCH, "scene 5 '0' 0 known" },
    { "/groups/5/scenes/256", HTTP_METHOD_OTHER, "scene 5 '256' - not" },
    { "/groups/5/scenes/256", HTTP_METHOD_GET, "scene 5 '256' - known" },
    { "/groups/5/scenes/256", HTTP_METHOD_HEAD, "scene 5 '256' - known" },
    { "/groups/5/scenes/256", HTTP_METHOD_POST, "scene 5 '256' - not" },
    { "/groups/5/scenes/256", HTTP_METHOD_PUT, "scene 5 '256' - known" },
    { "/groups/5/scenes/256", HTTP_METHOD_DELETE, "scene 5 '256' - known" },
    { "/groups/5/scenes/256", HTTP_METHOD_OPTIONS, "scene 5 '256' - not" },
    { "/groups/5/scenes/256", HTTP_METHOD_PATCH, "scene 5 '256' - known" },
    { "/groups/5/scenes/next", HTTP_METHOD_OTHER, "scene 5 'next' - not" },
    { "/groups/5/scenes/next", HTTP_METHOD_GET, "scene 5 'next' - known" },
    { "/groups/5/scenes/next", HTTP_METHOD_HEAD, "scene 5 'next' - known" },
    { "/groups/5/scenes/next", HTTP_METHOD_POST, "scene 5 'next' - not" },
    { "/groups/5/scenes/next", HTTP_METHOD_PUT, "scene 5 'next' - known" },
    { "/groups/5/scenes/next", HTTP_METHOD_DELETE, "scene 5 'next' - known" },
    { "/groups/5/scenes/next", HTTP_METHOD_OPTIONS, "scene 5 'next' - not" },
    { "/groups/5/scenes/next", HTTP_METHOD_PATCH, "scene 5 'next' - known" },
    { "/groups/5/scenes/1/store", HTTP_METHOD_OTHER, "scene-store 5 '1' 1 not" },
    { "/groups/5/scenes/1/store", HTTP_METHOD_GET, "scene-store 5 '1' 1 not" },
    { "/groups/5/scenes/1/store", HTTP_METHOD_HEAD, "scene-store 5 '1' 1 not" },
    { "/groups/5/scenes/1/store", HTTP_METHOD_POST, "scene-store 5 '1' 1 not" },
    { "/groups/5/scenes/1/store", HTTP_METHOD_PUT, "scene-store 5 '1' 1 known" },
    { "/groups/5/scenes/1/store", HTTP_METHOD_DELETE, "scene-store 5 '1' 1 not" },
    { "/groups/5/scenes/1/store", HTTP_METHOD_OPTIONS, "scene-store 5 '1' 1 not" },
    { "/groups/5/scenes/1/store", HTTP_METHOD_PATCH, "scene-store 5 '1' 1 known" },
    { "/groups/5/scenes/1/recall", HTTP_METHOD_OTHER, "scene-recall 5 '1' 1 not" },
    { "/groups/5/scenes/1/recall", HTTP_METHOD_GET, "scene-recall 5 '1' 1 not" },
    { "/groups/5/scenes/1/recall", HTTP_METHOD_HEAD, "scene-recall 5 '1' 1 not" },
    { "/groups/5/scenes/1/recall", HTTP_METHOD_POST, "scene-recall 5 '1' 1 not" },
    { "/groups/5/scenes/1/recall", HTTP_METHOD_PUT, "scene-recall 5 '1' 1 known" },
    { "/groups/5/scenes/1/recall", HTTP_METHOD_DELETE, "scene-recall 5 '1' 1 not" },
    { "/groups/5/scenes/1/recall", HTTP_METHOD_OPTIONS, "scene-recall 5 '1' 1 not" },
    { "/groups/5/scenes/1/recall", HTTP_METHOD_PATCH, "scene-recall 5 '1' 1 known" },
    { "/groups/5/scenes/next/recall", HTTP_METHOD_OTHER, "scene-recall 5 'next' - not" },
    { "/groups/5/scenes/next/recall", HTTP_METHOD_GET, "scene-recall 5 'next' - not" },
    { "/groups/5/scenes/next/recall", HTTP_METHOD_HEAD, "scene-recall 5 'next' - not" },
    { "/groups/5/scenes/next/recall", HTTP_METHOD_POST, "scene-recall 5 'next' - not" },
    { "/groups/5/scenes/next/recall", HTTP_METHOD_PUT, "scene-recall 5 'next' - known" },
    { "/groups/5/scenes/next/recall", HTTP_METHOD_DELETE, "scene-recall 5 'next' - not" },
    { "/groups/5/scenes/next/recall", HTTP_METHOD_OPTIONS, "scene-recall 5 'next' - not" },
    { "/groups/5/scenes/next/recall", HTTP_METHOD_PATCH, "scene-recall 5 'next' - known" },
    { "/groups/5/scenes/1/x", HTTP_METHOD_OTHER, "none" },
    { "/groups/5/scenes/1/x", HTTP_METHOD_GET, "none" },
    { "/groups/5/scenes/1/x", HTTP_METHOD_HEAD, "none" },
    { "/groups/5/scenes/1/x", HTTP_METHOD_POST, "none" },
    { "/groups/5/scenes/1/x", HTTP_METHOD_PUT, "none" },
    { "/groups/5/scenes/1/x", HTTP_METHOD_DELETE, "none" },
    { "/groups/5/scenes/1/x", HTTP_METHOD_OPTIONS, "none" },
    { "/groups/5/scenes/1/x", HTTP_METHOD_PATCH, "none" },
    { "/groups/5/x", HTTP_METHOD_OTHER, "none" },
    { "/groups/5/x", HTTP_METHOD_GET, "none" },
    { "/groups/5/x", HTTP_METHOD_HEAD, "none" },
    { "/groups/5/x", HTTP_METHOD_POST, "none" },
    { "/groups/5/x", HTTP_METHOD_PUT, "none" },
    { "/groups/5/x", HTTP_METHOD_DELETE, "none" },
    { "/groups/5/x", HTTP_METHOD_OPTIONS, "none" },
    { "/groups/5/x", HTTP_METHOD_PATCH, "none" },
    { "/groups/5/action/on", HTTP_METHOD_OTHER, "none" },
    { "/groups/5/action/on", HTTP_METHOD_GET, "none" },
    { "/groups/5/action/on", HTTP_METHOD_HEAD, "none" },
    { "/groups/5/action/on", HTTP_METHOD_POST, "none" },
    { "/groups/5/action/on", HTTP_METHOD_PUT, "none" },
    { "/groups/5/action/on", HTTP_METHOD_DELETE, "none" },
    { "/groups/5/action/on", HTTP_METHOD_OPTIONS, "none" },
    { "/groups/5/action/on", HTTP_METHOD_PATCH, "none" },
};

/* whether the method is the path's */
static void testKnown(U_SStream *ss, int isMethodKnown)
{
    if (isMethodKnown)
        U_sstream_put_str(ss, " known");
    else
        U_sstream_put_str(ss, " not");
}

/* what the routes tell of path and method, as text: its kind, id and whether the method is its */
static void testRouted(const char *path, HttpMethod method, char *out, uint32_t cap)
{
    static const char *const lights[] = { "none", "lights", "light", "light-state" };
    static const char *const sensors[] = { "none", "sensors", "sensor", "sensor-config", "sensor-state",
                                           "sensors-new" };
    static const char *const groups[] = { "none", "groups", "group", "group-action", "scenes", "scene",
                                          "scene-store", "scene-recall" };
    char full[96];
    RestRoute route;
    RestLightsRoute light;
    RestSensorsRoute sensor;
    RestGroupsRoute group;
    U_SStream ss;

    U_sstream_init(&ss, full, sizeof(full));
    U_sstream_put_str(&ss, "/api/KEY");
    U_sstream_put_str(&ss, path);
    RestRoute_Parse(DcStr_Make(full, U_sstream_pos(&ss)), method, &route);
    U_sstream_init(&ss, out, cap);

    if (DcStr_EqualText(route.name, "lights"))
    {
        RestLights_Route(&route, method, &light);
        U_sstream_put_str(&ss, lights[light.kind]);

        if (light.kind != REST_LIGHTS_NONE)
        {
            U_sstream_put_str(&ss, " ");
            U_sstream_put_ulonglong(&ss, light.id);
            testKnown(&ss, light.isMethodKnown);
        }
    }
    else if (DcStr_EqualText(route.name, "sensors"))
    {
        RestSensors_Route(&route, method, &sensor);
        U_sstream_put_str(&ss, sensors[sensor.kind]);

        if (sensor.kind != REST_SENSORS_NONE)
        {
            U_sstream_put_str(&ss, " '");
            U_sstream_put_strn(&ss, sensor.id.text, sensor.id.length);
            U_sstream_put_str(&ss, "'");
            testKnown(&ss, sensor.isMethodKnown);
        }
    }
    else
    {
        RestGroups_Route(&route, method, &group);
        U_sstream_put_str(&ss, groups[group.kind]);

        if (group.kind != REST_GROUPS_NONE)
        {
            U_sstream_put_str(&ss, " ");

            if (group.hasId)
                U_sstream_put_ulonglong(&ss, group.id);
            else
                U_sstream_put_str(&ss, "-");

            if (group.kind >= REST_GROUPS_SCENE)
            {
                U_sstream_put_str(&ss, " '");
                U_sstream_put_strn(&ss, group.sceneText.text, group.sceneText.length);
                U_sstream_put_str(&ss, "' ");

                if (group.hasScene)
                    U_sstream_put_ulonglong(&ss, group.scene);
                else
                    U_sstream_put_str(&ss, "-");
            }

            testKnown(&ss, group.isMethodKnown);
        }
    }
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
