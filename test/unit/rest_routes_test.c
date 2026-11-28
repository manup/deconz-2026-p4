/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The routes of legacy's paths, /devices among them: each path's shape for each method, what it
   names, its ids and whether the method is the path's. */

#include <string.h>

#include "harness.h"
#include "u_sstream_ex.h"
#include "rest_devices.h"
#include "rest_route.h"
#include "rule_action.h"

typedef struct TestRow
{
    const char *path;
    HttpMethod method;
    const char *routed;
} TestRow;

/* each path's shape, for each method, and what it names */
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
    { "/rules", HTTP_METHOD_OTHER, "rules - not" },
    { "/rules", HTTP_METHOD_GET, "rules - known" },
    { "/rules", HTTP_METHOD_HEAD, "rules - known" },
    { "/rules", HTTP_METHOD_POST, "rules - known" },
    { "/rules", HTTP_METHOD_PUT, "rules - not" },
    { "/rules", HTTP_METHOD_DELETE, "rules - not" },
    { "/rules", HTTP_METHOD_OPTIONS, "rules - not" },
    { "/rules", HTTP_METHOD_PATCH, "rules - not" },
    { "/rules/1", HTTP_METHOD_OTHER, "rule 1 not" },
    { "/rules/1", HTTP_METHOD_GET, "rule 1 known" },
    { "/rules/1", HTTP_METHOD_HEAD, "rule 1 known" },
    { "/rules/1", HTTP_METHOD_POST, "rule 1 not" },
    { "/rules/1", HTTP_METHOD_PUT, "rule 1 known" },
    { "/rules/1", HTTP_METHOD_DELETE, "rule 1 known" },
    { "/rules/1", HTTP_METHOD_OPTIONS, "rule 1 not" },
    { "/rules/1", HTTP_METHOD_PATCH, "rule 1 known" },
    { "/rules/0", HTTP_METHOD_OTHER, "rule 0 not" },
    { "/rules/0", HTTP_METHOD_GET, "rule 0 known" },
    { "/rules/0", HTTP_METHOD_HEAD, "rule 0 known" },
    { "/rules/0", HTTP_METHOD_POST, "rule 0 not" },
    { "/rules/0", HTTP_METHOD_PUT, "rule 0 known" },
    { "/rules/0", HTTP_METHOD_DELETE, "rule 0 known" },
    { "/rules/0", HTTP_METHOD_OPTIONS, "rule 0 not" },
    { "/rules/0", HTTP_METHOD_PATCH, "rule 0 known" },
    { "/rules/01", HTTP_METHOD_OTHER, "rule - not" },
    { "/rules/01", HTTP_METHOD_GET, "rule - known" },
    { "/rules/01", HTTP_METHOD_HEAD, "rule - known" },
    { "/rules/01", HTTP_METHOD_POST, "rule - not" },
    { "/rules/01", HTTP_METHOD_PUT, "rule - known" },
    { "/rules/01", HTTP_METHOD_DELETE, "rule - known" },
    { "/rules/01", HTTP_METHOD_OPTIONS, "rule - not" },
    { "/rules/01", HTTP_METHOD_PATCH, "rule - known" },
    { "/rules/1/x", HTTP_METHOD_OTHER, "none" },
    { "/rules/1/x", HTTP_METHOD_GET, "none" },
    { "/rules/1/x", HTTP_METHOD_HEAD, "none" },
    { "/rules/1/x", HTTP_METHOD_POST, "none" },
    { "/rules/1/x", HTTP_METHOD_PUT, "none" },
    { "/rules/1/x", HTTP_METHOD_DELETE, "none" },
    { "/rules/1/x", HTTP_METHOD_OPTIONS, "none" },
    { "/rules/1/x", HTTP_METHOD_PATCH, "none" },
    { "/schedules", HTTP_METHOD_OTHER, "schedules - not" },
    { "/schedules", HTTP_METHOD_GET, "schedules - known" },
    { "/schedules", HTTP_METHOD_HEAD, "schedules - known" },
    { "/schedules", HTTP_METHOD_POST, "schedules - known" },
    { "/schedules", HTTP_METHOD_PUT, "schedules - not" },
    { "/schedules", HTTP_METHOD_DELETE, "schedules - not" },
    { "/schedules", HTTP_METHOD_OPTIONS, "schedules - not" },
    { "/schedules", HTTP_METHOD_PATCH, "schedules - not" },
    { "/schedules/1", HTTP_METHOD_OTHER, "schedule 1 not" },
    { "/schedules/1", HTTP_METHOD_GET, "schedule 1 known" },
    { "/schedules/1", HTTP_METHOD_HEAD, "schedule 1 known" },
    { "/schedules/1", HTTP_METHOD_POST, "schedule 1 not" },
    { "/schedules/1", HTTP_METHOD_PUT, "schedule 1 known" },
    { "/schedules/1", HTTP_METHOD_DELETE, "schedule 1 known" },
    { "/schedules/1", HTTP_METHOD_OPTIONS, "schedule 1 not" },
    { "/schedules/1", HTTP_METHOD_PATCH, "schedule 1 known" },
    { "/schedules/x", HTTP_METHOD_OTHER, "schedule - not" },
    { "/schedules/x", HTTP_METHOD_GET, "schedule - known" },
    { "/schedules/x", HTTP_METHOD_HEAD, "schedule - known" },
    { "/schedules/x", HTTP_METHOD_POST, "schedule - not" },
    { "/schedules/x", HTTP_METHOD_PUT, "schedule - known" },
    { "/schedules/x", HTTP_METHOD_DELETE, "schedule - known" },
    { "/schedules/x", HTTP_METHOD_OPTIONS, "schedule - not" },
    { "/schedules/x", HTTP_METHOD_PATCH, "schedule - known" },
    { "/schedules/1/x", HTTP_METHOD_OTHER, "none" },
    { "/schedules/1/x", HTTP_METHOD_GET, "none" },
    { "/schedules/1/x", HTTP_METHOD_HEAD, "none" },
    { "/schedules/1/x", HTTP_METHOD_POST, "none" },
    { "/schedules/1/x", HTTP_METHOD_PUT, "none" },
    { "/schedules/1/x", HTTP_METHOD_DELETE, "none" },
    { "/schedules/1/x", HTTP_METHOD_OPTIONS, "none" },
    { "/schedules/1/x", HTTP_METHOD_PATCH, "none" },
    { "/config", HTTP_METHOD_OTHER, "config - not" },
    { "/config", HTTP_METHOD_GET, "config - known" },
    { "/config", HTTP_METHOD_HEAD, "config - known" },
    { "/config", HTTP_METHOD_POST, "config - not" },
    { "/config", HTTP_METHOD_PUT, "config - known" },
    { "/config", HTTP_METHOD_DELETE, "config - not" },
    { "/config", HTTP_METHOD_OPTIONS, "config - not" },
    { "/config", HTTP_METHOD_PATCH, "config - not" },
    { "/config/x", HTTP_METHOD_OTHER, "none" },
    { "/config/x", HTTP_METHOD_GET, "none" },
    { "/config/x", HTTP_METHOD_HEAD, "none" },
    { "/config/x", HTTP_METHOD_POST, "none" },
    { "/config/x", HTTP_METHOD_PUT, "none" },
    { "/config/x", HTTP_METHOD_DELETE, "none" },
    { "/config/x", HTTP_METHOD_OPTIONS, "none" },
    { "/config/x", HTTP_METHOD_PATCH, "none" },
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

/* whether the method is the path's */
static void testKnown(U_SStream *ss, int isMethodKnown)
{
    if (isMethodKnown)
        U_sstream_put_str(ss, " known");
    else
        U_sstream_put_str(ss, " not");
}

/* what the route of /devices tells of path and method, as text: its kind, ids and whether the
   method is its */
static void testDevicesRouted(const RestRoute *parsed, HttpMethod method, U_SStream *ss)
{
    static const char *const kinds[] = { "none", "devices", "device", "commands", "request", "requests",
                                         "neighbors", "position" };
    RestDevicesRoute route;

    RestDevices_Route(parsed, method, &route);
    U_sstream_put_str(ss, kinds[route.kind]);

    if (route.kind == REST_DEVICES_NONE)
        return;

    U_sstream_put_str(ss, " '");
    U_sstream_put_strn(ss, route.device.text, route.device.length);
    U_sstream_put_str(ss, "' '");
    U_sstream_put_strn(ss, route.subDevice.text, route.subDevice.length);
    U_sstream_put_str(ss, "' '");
    U_sstream_put_strn(ss, route.requestId.text, route.requestId.length);
    U_sstream_put_str(ss, "'");
    testKnown(ss, route.isMethodKnown);
}

/* what the routes tell of path and method, as text: its kind, id and whether the method is its */
static void testRouted(const char *path, HttpMethod method, char *out, uint32_t cap)
{
    static const char *const kinds[] = { "none", "lights", "light", "light-state", "sensors", "sensors-new",
                                         "sensor", "sensor-state", "sensor-config", "groups", "group",
                                         "group-action", "scenes", "scene", "scene-store", "scene-recall", "rules",
                                         "rule", "schedules", "schedule", "config" };
    char full[96];
    RestRoute parsed;
    RuleActionRoute route;
    U_SStream ss;

    U_sstream_init(&ss, full, sizeof(full));
    U_sstream_put_str(&ss, "/api/KEY");
    U_sstream_put_str(&ss, path);
    RestRoute_Parse(DcStr_Make(full, U_sstream_pos(&ss)), method, &parsed);
    U_sstream_init(&ss, out, cap);

    if (DcStr_EqualText(parsed.name, "devices"))
    {
        testDevicesRouted(&parsed, method, &ss);
        return;
    }

    RuleAction_Route(parsed.name, parsed.parts + 3, parsed.partCount - 3, method, &route);
    U_sstream_put_str(&ss, kinds[route.kind]);

    if (route.kind == RULE_ACTION_ROUTE_NONE)
        return;

    /* a light's id read, 0 for none; a sensor's as written; a group's read, - for none */
    if (route.kind <= RULE_ACTION_ROUTE_LIGHT_STATE)
    {
        U_sstream_put_str(&ss, " ");
        U_sstream_put_ulonglong(&ss, route.id);
    }
    else if (route.kind <= RULE_ACTION_ROUTE_SENSOR_CONFIG)
    {
        U_sstream_put_str(&ss, " '");
        U_sstream_put_strn(&ss, route.idText.text, route.idText.length);
        U_sstream_put_str(&ss, "'");
    }
    else
    {
        U_sstream_put_str(&ss, " ");

        if (route.hasId)
            U_sstream_put_ulonglong(&ss, route.id);
        else
            U_sstream_put_str(&ss, "-");
    }

    if (route.kind >= RULE_ACTION_ROUTE_SCENE && route.kind <= RULE_ACTION_ROUTE_SCENE_RECALL)
    {
        U_sstream_put_str(&ss, " '");
        U_sstream_put_strn(&ss, route.sceneText.text, route.sceneText.length);
        U_sstream_put_str(&ss, "' ");

        if (route.hasScene)
            U_sstream_put_ulonglong(&ss, route.scene);
        else
            U_sstream_put_str(&ss, "-");
    }

    testKnown(&ss, route.isMethodKnown);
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
