/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/api_path: legacy's paths split, and the route of each path's shape for each method: what it
   names, its ids and whether the method is the path's. A row a path, a method and what it is told. */

#include <string.h>

#include "harness.h"
#include "u_sstream_ex.h"
#include "api_path.h"

typedef struct TestRow
{
    const char *path;
    HttpMethod method;
    const char *routed;
} TestRow;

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
    { "/lights/5", HTTP_METHOD_PUT, "light 5 known" },
    { "/lights/5", HTTP_METHOD_DELETE, "light 5 not" },
    { "/lights/5", HTTP_METHOD_OPTIONS, "light 5 not" },
    { "/lights/5", HTTP_METHOD_PATCH, "light 5 known" },
    { "/lights/0", HTTP_METHOD_OTHER, "light 0 not" },
    { "/lights/0", HTTP_METHOD_GET, "light 0 known" },
    { "/lights/0", HTTP_METHOD_HEAD, "light 0 known" },
    { "/lights/0", HTTP_METHOD_POST, "light 0 not" },
    { "/lights/0", HTTP_METHOD_PUT, "light 0 known" },
    { "/lights/0", HTTP_METHOD_DELETE, "light 0 not" },
    { "/lights/0", HTTP_METHOD_OPTIONS, "light 0 not" },
    { "/lights/0", HTTP_METHOD_PATCH, "light 0 known" },
    { "/lights/05", HTTP_METHOD_OTHER, "light 0 not" },
    { "/lights/05", HTTP_METHOD_GET, "light 0 known" },
    { "/lights/05", HTTP_METHOD_HEAD, "light 0 known" },
    { "/lights/05", HTTP_METHOD_POST, "light 0 not" },
    { "/lights/05", HTTP_METHOD_PUT, "light 0 known" },
    { "/lights/05", HTTP_METHOD_DELETE, "light 0 not" },
    { "/lights/05", HTTP_METHOD_OPTIONS, "light 0 not" },
    { "/lights/05", HTTP_METHOD_PATCH, "light 0 known" },
    { "/lights/65536", HTTP_METHOD_OTHER, "light 0 not" },
    { "/lights/65536", HTTP_METHOD_GET, "light 0 known" },
    { "/lights/65536", HTTP_METHOD_HEAD, "light 0 known" },
    { "/lights/65536", HTTP_METHOD_POST, "light 0 not" },
    { "/lights/65536", HTTP_METHOD_PUT, "light 0 known" },
    { "/lights/65536", HTTP_METHOD_DELETE, "light 0 not" },
    { "/lights/65536", HTTP_METHOD_OPTIONS, "light 0 not" },
    { "/lights/65536", HTTP_METHOD_PATCH, "light 0 known" },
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
    { "/lights/5/state", HTTP_METHOD_PATCH, "light-state 5 known" },
    { "/lights/5/config", HTTP_METHOD_GET, "light-config 5 not" },
    { "/lights/5/config", HTTP_METHOD_PUT, "light-config 5 known" },
    { "/lights/5/config", HTTP_METHOD_PATCH, "light-config 5 known" },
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
    { "/resourcelinks", HTTP_METHOD_OTHER, "resourcelinks - not" },
    { "/resourcelinks", HTTP_METHOD_GET, "resourcelinks - known" },
    { "/resourcelinks", HTTP_METHOD_HEAD, "resourcelinks - known" },
    { "/resourcelinks", HTTP_METHOD_POST, "resourcelinks - known" },
    { "/resourcelinks", HTTP_METHOD_PUT, "resourcelinks - not" },
    { "/resourcelinks", HTTP_METHOD_DELETE, "resourcelinks - not" },
    { "/resourcelinks", HTTP_METHOD_OPTIONS, "resourcelinks - not" },
    { "/resourcelinks", HTTP_METHOD_PATCH, "resourcelinks - not" },
    { "/resourcelinks/1", HTTP_METHOD_OTHER, "resourcelink 1 not" },
    { "/resourcelinks/1", HTTP_METHOD_GET, "resourcelink 1 known" },
    { "/resourcelinks/1", HTTP_METHOD_HEAD, "resourcelink 1 known" },
    { "/resourcelinks/1", HTTP_METHOD_POST, "resourcelink 1 not" },
    { "/resourcelinks/1", HTTP_METHOD_PUT, "resourcelink 1 known" },
    { "/resourcelinks/1", HTTP_METHOD_DELETE, "resourcelink 1 known" },
    { "/resourcelinks/1", HTTP_METHOD_OPTIONS, "resourcelink 1 not" },
    { "/resourcelinks/1", HTTP_METHOD_PATCH, "resourcelink 1 known" },
    { "/resourcelinks/05", HTTP_METHOD_OTHER, "resourcelink - not" },
    { "/resourcelinks/05", HTTP_METHOD_GET, "resourcelink - known" },
    { "/resourcelinks/05", HTTP_METHOD_HEAD, "resourcelink - known" },
    { "/resourcelinks/05", HTTP_METHOD_POST, "resourcelink - not" },
    { "/resourcelinks/05", HTTP_METHOD_PUT, "resourcelink - known" },
    { "/resourcelinks/05", HTTP_METHOD_DELETE, "resourcelink - known" },
    { "/resourcelinks/05", HTTP_METHOD_OPTIONS, "resourcelink - not" },
    { "/resourcelinks/05", HTTP_METHOD_PATCH, "resourcelink - known" },
    { "/resourcelinks/1/x", HTTP_METHOD_OTHER, "none" },
    { "/resourcelinks/1/x", HTTP_METHOD_GET, "none" },
    { "/resourcelinks/1/x", HTTP_METHOD_HEAD, "none" },
    { "/resourcelinks/1/x", HTTP_METHOD_POST, "none" },
    { "/resourcelinks/1/x", HTTP_METHOD_PUT, "none" },
    { "/resourcelinks/1/x", HTTP_METHOD_DELETE, "none" },
    { "/resourcelinks/1/x", HTTP_METHOD_OPTIONS, "none" },
    { "/resourcelinks/1/x", HTTP_METHOD_PATCH, "none" },
    { "/alarmsystems", HTTP_METHOD_OTHER, "alarmsystems - not" },
    { "/alarmsystems", HTTP_METHOD_GET, "alarmsystems - known" },
    { "/alarmsystems", HTTP_METHOD_HEAD, "alarmsystems - known" },
    { "/alarmsystems", HTTP_METHOD_POST, "alarmsystems - known" },
    { "/alarmsystems", HTTP_METHOD_PUT, "alarmsystems - not" },
    { "/alarmsystems", HTTP_METHOD_DELETE, "alarmsystems - not" },
    { "/alarmsystems", HTTP_METHOD_OPTIONS, "alarmsystems - not" },
    { "/alarmsystems", HTTP_METHOD_PATCH, "alarmsystems - not" },
    { "/alarmsystems/1", HTTP_METHOD_OTHER, "alarmsystem 1 not" },
    { "/alarmsystems/1", HTTP_METHOD_GET, "alarmsystem 1 known" },
    { "/alarmsystems/1", HTTP_METHOD_HEAD, "alarmsystem 1 known" },
    { "/alarmsystems/1", HTTP_METHOD_POST, "alarmsystem 1 not" },
    { "/alarmsystems/1", HTTP_METHOD_PUT, "alarmsystem 1 known" },
    { "/alarmsystems/1", HTTP_METHOD_DELETE, "alarmsystem 1 not" },
    { "/alarmsystems/1", HTTP_METHOD_OPTIONS, "alarmsystem 1 not" },
    { "/alarmsystems/1", HTTP_METHOD_PATCH, "alarmsystem 1 known" },
    { "/alarmsystems/1/config", HTTP_METHOD_OTHER, "alarmsystem-config 1 not" },
    { "/alarmsystems/1/config", HTTP_METHOD_GET, "alarmsystem-config 1 not" },
    { "/alarmsystems/1/config", HTTP_METHOD_HEAD, "alarmsystem-config 1 not" },
    { "/alarmsystems/1/config", HTTP_METHOD_POST, "alarmsystem-config 1 not" },
    { "/alarmsystems/1/config", HTTP_METHOD_PUT, "alarmsystem-config 1 known" },
    { "/alarmsystems/1/config", HTTP_METHOD_DELETE, "alarmsystem-config 1 not" },
    { "/alarmsystems/1/config", HTTP_METHOD_OPTIONS, "alarmsystem-config 1 not" },
    { "/alarmsystems/1/config", HTTP_METHOD_PATCH, "alarmsystem-config 1 known" },
    { "/alarmsystems/1/arm_night", HTTP_METHOD_OTHER, "alarmsystem-arm 1 'arm_night' not" },
    { "/alarmsystems/1/arm_night", HTTP_METHOD_GET, "alarmsystem-arm 1 'arm_night' not" },
    { "/alarmsystems/1/arm_night", HTTP_METHOD_HEAD, "alarmsystem-arm 1 'arm_night' not" },
    { "/alarmsystems/1/arm_night", HTTP_METHOD_POST, "alarmsystem-arm 1 'arm_night' not" },
    { "/alarmsystems/1/arm_night", HTTP_METHOD_PUT, "alarmsystem-arm 1 'arm_night' known" },
    { "/alarmsystems/1/arm_night", HTTP_METHOD_DELETE, "alarmsystem-arm 1 'arm_night' not" },
    { "/alarmsystems/1/arm_night", HTTP_METHOD_OPTIONS, "alarmsystem-arm 1 'arm_night' not" },
    { "/alarmsystems/1/arm_night", HTTP_METHOD_PATCH, "alarmsystem-arm 1 'arm_night' known" },
    { "/alarmsystems/x/device/u", HTTP_METHOD_OTHER, "alarmsystem-device - 'u' not" },
    { "/alarmsystems/x/device/u", HTTP_METHOD_GET, "alarmsystem-device - 'u' not" },
    { "/alarmsystems/x/device/u", HTTP_METHOD_HEAD, "alarmsystem-device - 'u' not" },
    { "/alarmsystems/x/device/u", HTTP_METHOD_POST, "alarmsystem-device - 'u' not" },
    { "/alarmsystems/x/device/u", HTTP_METHOD_PUT, "alarmsystem-device - 'u' known" },
    { "/alarmsystems/x/device/u", HTTP_METHOD_DELETE, "alarmsystem-device - 'u' known" },
    { "/alarmsystems/x/device/u", HTTP_METHOD_OPTIONS, "alarmsystem-device - 'u' not" },
    { "/alarmsystems/x/device/u", HTTP_METHOD_PATCH, "alarmsystem-device - 'u' known" },
    { "/alarmsystems/1/arm", HTTP_METHOD_OTHER, "none" },
    { "/alarmsystems/1/arm", HTTP_METHOD_GET, "none" },
    { "/alarmsystems/1/arm", HTTP_METHOD_HEAD, "none" },
    { "/alarmsystems/1/arm", HTTP_METHOD_POST, "none" },
    { "/alarmsystems/1/arm", HTTP_METHOD_PUT, "none" },
    { "/alarmsystems/1/arm", HTTP_METHOD_DELETE, "none" },
    { "/alarmsystems/1/arm", HTTP_METHOD_OPTIONS, "none" },
    { "/alarmsystems/1/arm", HTTP_METHOD_PATCH, "none" },
    { "/config", HTTP_METHOD_OTHER, "config - not" },
    { "/config", HTTP_METHOD_GET, "config - known" },
    { "/config", HTTP_METHOD_HEAD, "config - known" },
    { "/config", HTTP_METHOD_POST, "config - not" },
    { "/config", HTTP_METHOD_PUT, "config - known" },
    { "/config", HTTP_METHOD_DELETE, "config - not" },
    { "/config", HTTP_METHOD_OPTIONS, "config - not" },
    { "/config", HTTP_METHOD_PATCH, "config - known" },
    { "/config/x", HTTP_METHOD_OTHER, "none" },
    { "/config/x", HTTP_METHOD_GET, "none" },
    { "/config/x", HTTP_METHOD_HEAD, "none" },
    { "/config/x", HTTP_METHOD_POST, "none" },
    { "/config/x", HTTP_METHOD_PUT, "none" },
    { "/config/x", HTTP_METHOD_DELETE, "none" },
    { "/config/x", HTTP_METHOD_OPTIONS, "none" },
    { "/config/x", HTTP_METHOD_PATCH, "none" },
};

static const char *const s_kinds[] = {
    [API_ROUTE_NONE] = "none",
    [API_ROUTE_LIGHTS] = "lights",
    [API_ROUTE_LIGHT] = "light",
    [API_ROUTE_LIGHT_STATE] = "light-state",
    [API_ROUTE_LIGHT_CONFIG] = "light-config",
    [API_ROUTE_SENSORS] = "sensors",
    [API_ROUTE_SENSORS_NEW] = "sensors-new",
    [API_ROUTE_SENSOR] = "sensor",
    [API_ROUTE_SENSOR_STATE] = "sensor-state",
    [API_ROUTE_SENSOR_CONFIG] = "sensor-config",
    [API_ROUTE_GROUPS] = "groups",
    [API_ROUTE_GROUP] = "group",
    [API_ROUTE_GROUP_ACTION] = "group-action",
    [API_ROUTE_SCENES] = "scenes",
    [API_ROUTE_SCENE] = "scene",
    [API_ROUTE_SCENE_STORE] = "scene-store",
    [API_ROUTE_SCENE_RECALL] = "scene-recall",
    [API_ROUTE_RULES] = "rules",
    [API_ROUTE_RULE] = "rule",
    [API_ROUTE_SCHEDULES] = "schedules",
    [API_ROUTE_SCHEDULE] = "schedule",
    [API_ROUTE_RESOURCELINKS] = "resourcelinks",
    [API_ROUTE_RESOURCELINK] = "resourcelink",
    [API_ROUTE_ALARMSYSTEMS] = "alarmsystems",
    [API_ROUTE_ALARMSYSTEM] = "alarmsystem",
    [API_ROUTE_ALARMSYSTEM_CONFIG] = "alarmsystem-config",
    [API_ROUTE_ALARMSYSTEM_ARM] = "alarmsystem-arm",
    [API_ROUTE_ALARMSYSTEM_DEVICE] = "alarmsystem-device",
    [API_ROUTE_CONFIG] = "config",
};

static void testKnown(U_SStream *ss, int isMethodKnown)
{
    if (isMethodKnown)
        U_sstream_put_str(ss, " known");
    else
        U_sstream_put_str(ss, " not");
}

static void testNumber(U_SStream *ss, int has, uint32_t number)
{
    if (has)
        U_sstream_put_ulonglong(ss, number);
    else
        U_sstream_put_str(ss, "-");
}

static void testText(U_SStream *ss, DcStr text)
{
    U_sstream_put_str(ss, " '");
    U_sstream_put_strn(ss, text.text, text.length);
    U_sstream_put_str(ss, "'");
}

/* what the route tells of path and method, as text: its kind, ids and whether the method is its;
   a light's id read, 0 for none, a sensor's as written, any other's read or - */
static void testRouted(const char *path, HttpMethod method, char *out, uint32_t cap)
{
    char full[96];
    ApiPath parsed;
    ApiRoute route;
    U_SStream ss;

    U_sstream_init(&ss, full, sizeof(full));
    U_sstream_put_str(&ss, "/api/KEY");
    U_sstream_put_str(&ss, path);
    (void)ApiPath_Parse(DcStr_Make(full, U_sstream_pos(&ss)), &parsed);
    ApiRoute_Of(&parsed, method, &route);
    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, s_kinds[route.kind]);

    if (route.kind == API_ROUTE_NONE)
        return;

    switch (route.kind)
    {
    case API_ROUTE_LIGHTS:
    case API_ROUTE_LIGHT:
    case API_ROUTE_LIGHT_STATE:
    case API_ROUTE_LIGHT_CONFIG:
        U_sstream_put_str(&ss, " ");
        U_sstream_put_ulonglong(&ss, route.id);
        break;

    case API_ROUTE_SENSORS:
    case API_ROUTE_SENSORS_NEW:
    case API_ROUTE_SENSOR:
    case API_ROUTE_SENSOR_STATE:
    case API_ROUTE_SENSOR_CONFIG:
        testText(&ss, route.idText);
        break;

    case API_ROUTE_SCENE:
    case API_ROUTE_SCENE_STORE:
    case API_ROUTE_SCENE_RECALL:
        U_sstream_put_str(&ss, " ");
        testNumber(&ss, route.hasId, route.id);
        testText(&ss, route.sceneText);
        U_sstream_put_str(&ss, " ");
        testNumber(&ss, route.hasScene, route.scene);
        break;

    case API_ROUTE_ALARMSYSTEM_ARM:
    case API_ROUTE_ALARMSYSTEM_DEVICE:
        U_sstream_put_str(&ss, " ");
        testNumber(&ss, route.hasId, route.id);
        testText(&ss, route.partText);
        break;

    default:
        U_sstream_put_str(&ss, " ");
        testNumber(&ss, route.hasId, route.id);
        break;
    }

    testKnown(&ss, route.isMethodKnown);
}

/* a path split: its key, resource, address and parts, empty ones skipped; one too long refused */
static void testParse(void)
{
    ApiPath path;

    CHECK(ApiPath_Parse(DC_STR("//api//KEY//lights/5/"), &path) && path.hasApi && DcStr_EqualText(path.key, "KEY") &&
              DcStr_EqualText(path.resource, "lights") && DcStr_EqualText(path.address, "/lights/5") &&
              path.partCount == 1 && DcStr_EqualText(path.parts[0], "5"),
          "/api, its key, the resource, its address and the parts after it, empty parts skipped");
    CHECK(ApiPath_Parse(DC_STR("/groups/3/action"), &path) && !path.hasApi && path.key.length == 0 &&
              DcStr_EqualText(path.resource, "groups") && path.partCount == 2,
          "a rule's action without /api: its resource first");
    CHECK(ApiPath_Parse(DC_STR("lights/1/state"), &path) && DcStr_EqualText(path.resource, "lights") &&
              DcStr_EqualText(path.address, "lights/1/state") && path.partCount == 2,
          "no leading slash, as legacy's split of a schedule's address takes it: its address from the resource");
    CHECK(ApiPath_Parse(DC_STR("*"), &path) && DcStr_EqualText(path.resource, "*") &&
              DcStr_EqualText(path.address, "*"),
          "OPTIONS' asterisk: a resource of its own, inside the path");
    CHECK(ApiPath_Parse(DC_STR("/api/KEY"), &path) && path.resource.length == 0 && DcStr_EqualText(path.address, "/") &&
              ApiPath_Parse(DC_STR("/api"), &path) && path.hasApi && path.key.length == 0,
          "/api/<key> of no resource, its address /; /api alone of no key");
    CHECK(ApiPath_Parse(DC_STR("/api/KEY/a/1/2/3/4/5/6/7"), &path) && path.partCount == 7 &&
              !ApiPath_Parse(DC_STR("/api/KEY/a/1/2/3/4/5/6/7/8"), &path) &&
              !ApiPath_Parse(DC_STR("/a/1/2/3/4/5/6/7/8"), &path),
          "seven parts after the resource held, one more refused, never cut to a shorter path");
}

/* a route names its object by an id that parses, or names none */
static void testNamed(void)
{
    ApiPath path;
    ApiRoute route;

    (void)ApiPath_Parse(DC_STR("/api/KEY/groups/x/action"), &path);
    ApiRoute_Of(&path, HTTP_METHOD_PUT, &route);
    CHECK(!ApiRoute_IsNamed(&route), "a group's action of an id that is none: not named");
    (void)ApiPath_Parse(DC_STR("/api/KEY/groups/0/action"), &path);
    ApiRoute_Of(&path, HTTP_METHOD_PUT, &route);
    CHECK(ApiRoute_IsNamed(&route), "of the All group's id 0: named");
    (void)ApiPath_Parse(DC_STR("/api/KEY/sensors/00:15:8d:00:01:71:f3:ac-02-0006"), &path);
    ApiRoute_Of(&path, HTTP_METHOD_GET, &route);
    CHECK(ApiRoute_IsNamed(&route), "a sensor, of its id or its uniqueid, named either way");
    (void)ApiPath_Parse(DC_STR("/api/KEY/lights"), &path);
    ApiRoute_Of(&path, HTTP_METHOD_GET, &route);
    CHECK(ApiRoute_IsNamed(&route), "a list names no object: named");
    (void)ApiPath_Parse(DC_STR("/api/KEY/groups/5/scenes/next"), &path);
    ApiRoute_Of(&path, HTTP_METHOD_GET, &route);
    CHECK(!ApiRoute_IsNamed(&route), "a scene of next, but for a recall: not named");
    (void)ApiPath_Parse(DC_STR("/api/KEY/groups/5/scenes/next/recall"), &path);
    ApiRoute_Of(&path, HTTP_METHOD_PUT, &route);
    CHECK(ApiRoute_IsNamed(&route), "a recall of next: named");
    (void)ApiPath_Parse(DC_STR("/api/KEY/groups/5/scenes/256/store"), &path);
    ApiRoute_Of(&path, HTTP_METHOD_PUT, &route);
    CHECK(!ApiRoute_IsNamed(&route), "a scene id past the range: not named");
}

int main(void)
{
    char routed[96];
    uint32_t i;

    testParse();
    testNamed();

    for (i = 0; i < sizeof(s_rows) / sizeof(s_rows[0]); i++)
    {
        testRouted(s_rows[i].path, s_rows[i].method, routed, sizeof(routed));
        CHECK(strcmp(routed, s_rows[i].routed) == 0, s_rows[i].path);
    }

    return Harness_Finish("unit.api_path");
}
