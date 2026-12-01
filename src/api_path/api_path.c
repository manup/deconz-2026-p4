/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "model_rest_id.h"
#include "model_scene.h"
#include "api_path.h"

int ApiPath_Parse(DcStr path, ApiPath *out)
{
    DcStr split[API_PATH_PARTS_MAX + 3];
    uint32_t count = 0;
    uint32_t first = 0;
    uint32_t start = 0;
    uint32_t i;
    const char *begin;
    const char *end;

    Dc_memset(out, 0, sizeof(*out));
    out->address = DC_STR("/");

    /* the parts between slashes, empty ones skipped as QString::split's SkipEmptyParts does */
    for (i = 0; i <= path.length; i++)
    {
        if (i < path.length && path.text[i] != '/')
            continue;

        if (i > start && count == API_PATH_PARTS_MAX + 3)
            return 0;

        if (i > start)
        {
            split[count] = DcStr_Make(path.text + start, i - start);
            count++;
        }

        start = i + 1;
    }

    if (count > 0 && DcStr_EqualText(split[0], "api"))
    {
        out->hasApi = 1;
        first = 2;

        if (count > 1)
            out->key = split[1];
    }

    if (count <= first)
        return 1;

    if (count - first - 1 > API_PATH_PARTS_MAX)
        return 0;

    out->resource = split[first];
    begin = split[first].text;

    /* from the resource's slash, of a path that has one before it */
    if (begin > path.text)
        begin--;

    end = split[count - 1].text + split[count - 1].length;
    out->address = DcStr_Make(begin, (uint32_t)(end - begin));

    for (i = first + 1; i < count; i++)
    {
        out->parts[out->partCount] = split[i];
        out->partCount++;
    }

    return 1;
}

/* GET and HEAD, or one of the methods a, b and c (HTTP_METHOD_OTHER for none) */
static int apiRouteHas(HttpMethod method, int isGet, HttpMethod a, HttpMethod b, HttpMethod c)
{
    if (method == HTTP_METHOD_OTHER)
        return 0;

    return (isGet && Http_IsGet(method)) || method == a || method == b ||
           method == c;
}

/* PUT, as legacy takes PATCH for it */
static int apiRouteIsPut(HttpMethod method)
{
    return method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH;
}

static void apiRouteIs(ApiRoute *out, ApiRouteKind kind, int isMethodKnown)
{
    out->kind = kind;
    out->isMethodKnown = isMethodKnown;
}

static void apiRouteId(const DcStr *parts, ApiRoute *out)
{
    out->idText = parts[0];
    out->hasId = ModelRestId_Parse(parts[0], &out->id);
}

static void apiRouteLights(const DcStr *parts, uint32_t count, HttpMethod method, ApiRoute *out)
{
    if (count == 0)
        apiRouteIs(out, API_ROUTE_LIGHTS, apiRouteHas(method, 1, 0, 0, 0));
    else if (count == 1 && !DcStr_EqualText(parts[0], "new"))
        apiRouteIs(out, API_ROUTE_LIGHT, apiRouteHas(method, 1, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, 0));
    else if (count == 2 && DcStr_EqualText(parts[1], "state"))
        apiRouteIs(out, API_ROUTE_LIGHT_STATE, apiRouteIsPut(method));
    else if (count == 2 && DcStr_EqualText(parts[1], "config"))
        apiRouteIs(out, API_ROUTE_LIGHT_CONFIG, apiRouteIsPut(method));

    if (out->kind != API_ROUTE_NONE && count > 0)
        apiRouteId(parts, out);
}

static void apiRouteSensors(const DcStr *parts, uint32_t count, HttpMethod method, ApiRoute *out)
{
    if (count == 0)
        apiRouteIs(out, API_ROUTE_SENSORS, apiRouteHas(method, 1, HTTP_METHOD_POST, 0, 0));
    else if (count == 1 && DcStr_EqualText(parts[0], "new"))
        apiRouteIs(out, API_ROUTE_SENSORS_NEW, apiRouteHas(method, 1, 0, 0, 0));
    else if (count == 1)
        apiRouteIs(out, API_ROUTE_SENSOR,
                          apiRouteHas(method, 1, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, HTTP_METHOD_DELETE));
    else if (count == 2 && DcStr_EqualText(parts[1], "state"))
        apiRouteIs(out, API_ROUTE_SENSOR_STATE, apiRouteIsPut(method));
    else if (count == 2 && DcStr_EqualText(parts[1], "config"))
        apiRouteIs(out, API_ROUTE_SENSOR_CONFIG, apiRouteIsPut(method));

    /* a sensor's id the model reads, of its id or its uniqueid */
    if (out->kind != API_ROUTE_NONE && out->kind != API_ROUTE_SENSORS_NEW && count > 0)
        out->idText = parts[0];
}

static void apiRouteScenes(const DcStr *parts, uint32_t count, HttpMethod method, ApiRoute *out)
{
    uint16_t scene = 0;

    if (count == 2)
    {
        apiRouteIs(out, API_ROUTE_SCENES, apiRouteHas(method, 1, HTTP_METHOD_POST, 0, 0));
        return;
    }

    out->sceneText = parts[2];
    out->hasScene = ModelRestId_Parse(parts[2], &scene) && scene < MODEL_SCENE_IDS;
    out->scene = (uint8_t)scene;

    if (count == 3)
        apiRouteIs(out, API_ROUTE_SCENE,
                          apiRouteHas(method, 1, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, HTTP_METHOD_DELETE));
    else if (DcStr_EqualText(parts[3], "store"))
        apiRouteIs(out, API_ROUTE_SCENE_STORE, apiRouteIsPut(method));
    else if (DcStr_EqualText(parts[3], "recall"))
        apiRouteIs(out, API_ROUTE_SCENE_RECALL, apiRouteIsPut(method));
}

static void apiRouteGroups(const DcStr *parts, uint32_t count, HttpMethod method, ApiRoute *out)
{
    if (count == 0)
        apiRouteIs(out, API_ROUTE_GROUPS, apiRouteHas(method, 1, HTTP_METHOD_POST, 0, 0));
    else if (count >= 2 && count <= 4 && DcStr_EqualText(parts[1], "scenes"))
        apiRouteScenes(parts, count, method, out);
    else if (count == 2 && DcStr_EqualText(parts[1], "action"))
        apiRouteIs(out, API_ROUTE_GROUP_ACTION, apiRouteIsPut(method));
    else if (count == 1)
        apiRouteIs(out, API_ROUTE_GROUP,
                          apiRouteHas(method, 1, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, HTTP_METHOD_DELETE));

    /* legacy's All group is /groups/0 */
    if (out->kind != API_ROUTE_NONE && count > 0)
        apiRouteId(parts, out);
}

static void apiRouteList(ApiRouteKind list, ApiRouteKind one, const DcStr *parts, uint32_t count, HttpMethod method,
                         ApiRoute *out)
{
    if (count == 0)
        apiRouteIs(out, list, apiRouteHas(method, 1, HTTP_METHOD_POST, 0, 0));
    else if (count == 1)
        apiRouteIs(out, one, apiRouteHas(method, 1, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, HTTP_METHOD_DELETE));

    if (out->kind != API_ROUTE_NONE && count > 0)
        apiRouteId(parts, out);
}

/* deCONZ v2's alarm systems, an op of its four, its devices */
static void apiRouteAlarmSystems(const DcStr *parts, uint32_t count, HttpMethod method, ApiRoute *out)
{
    static const char *const ops[] = { "disarm", "arm_stay", "arm_night", "arm_away" };
    uint32_t i;

    if (count == 0)
        apiRouteIs(out, API_ROUTE_ALARMSYSTEMS, apiRouteHas(method, 1, HTTP_METHOD_POST, 0, 0));
    else if (count == 1)
        apiRouteIs(out, API_ROUTE_ALARMSYSTEM, apiRouteHas(method, 1, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, 0));
    else if (count == 2 && DcStr_EqualText(parts[1], "config"))
        apiRouteIs(out, API_ROUTE_ALARMSYSTEM_CONFIG, apiRouteIsPut(method));
    else if (count == 3 && DcStr_EqualText(parts[1], "device"))
        apiRouteIs(out, API_ROUTE_ALARMSYSTEM_DEVICE, apiRouteIsPut(method) || method == HTTP_METHOD_DELETE);

    for (i = 0; count == 2 && i < sizeof(ops) / sizeof(ops[0]); i++)
    {
        if (DcStr_EqualText(parts[1], ops[i]))
            apiRouteIs(out, API_ROUTE_ALARMSYSTEM_ARM, apiRouteIsPut(method));
    }

    if (out->kind != API_ROUTE_NONE && count > 0)
        apiRouteId(parts, out);

    if (out->kind == API_ROUTE_ALARMSYSTEM_ARM)
        out->partText = parts[1];
    else if (out->kind == API_ROUTE_ALARMSYSTEM_DEVICE)
        out->partText = parts[2];
}

void ApiRoute_Of(const ApiPath *path, HttpMethod method, ApiRoute *out)
{
    DcStr resource = path->resource;
    const DcStr *parts = path->parts;
    uint32_t count = path->partCount;

    Dc_memset(out, 0, sizeof(*out));

    if (DcStr_EqualText(resource, "lights"))
        apiRouteLights(parts, count, method, out);
    else if (DcStr_EqualText(resource, "sensors"))
        apiRouteSensors(parts, count, method, out);
    else if (DcStr_EqualText(resource, "groups"))
        apiRouteGroups(parts, count, method, out);
    else if (DcStr_EqualText(resource, "rules"))
        apiRouteList(API_ROUTE_RULES, API_ROUTE_RULE, parts, count, method, out);
    else if (DcStr_EqualText(resource, "schedules"))
        apiRouteList(API_ROUTE_SCHEDULES, API_ROUTE_SCHEDULE, parts, count, method, out);
    else if (DcStr_EqualText(resource, "resourcelinks"))
        apiRouteList(API_ROUTE_RESOURCELINKS, API_ROUTE_RESOURCELINK, parts, count, method, out);
    else if (DcStr_EqualText(resource, "alarmsystems"))
        apiRouteAlarmSystems(parts, count, method, out);
    else if (DcStr_EqualText(resource, "config") && count == 0)
        apiRouteIs(out, API_ROUTE_CONFIG, apiRouteHas(method, 1, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, 0));
}

/* the route's id, of a kind that takes one */
static int apiRouteIdNamed(const ApiRoute *route)
{
    switch (route->kind)
    {
    case API_ROUTE_LIGHT:
    case API_ROUTE_LIGHT_STATE:
    case API_ROUTE_LIGHT_CONFIG:
        return route->hasId || route->idText.length >= MODEL_REST_UNIQUEID_MIN;

    case API_ROUTE_GROUP:
    case API_ROUTE_GROUP_ACTION:
    case API_ROUTE_SCENES:
    case API_ROUTE_SCENE:
    case API_ROUTE_SCENE_STORE:
    case API_ROUTE_SCENE_RECALL:
    case API_ROUTE_RULE:
    case API_ROUTE_SCHEDULE:
    case API_ROUTE_RESOURCELINK:
        return route->hasId;

    default:
        return 1;
    }
}

/* a scene's id, or for a recall next or prev */
static int apiRouteSceneNamed(const ApiRoute *route)
{
    if (route->kind == API_ROUTE_SCENE_RECALL &&
        (DcStr_EqualText(route->sceneText, "next") || DcStr_EqualText(route->sceneText, "prev")))
        return 1;

    return route->hasScene;
}

int ApiRoute_IsNamed(const ApiRoute *route)
{
    if (!apiRouteIdNamed(route))
        return 0;

    switch (route->kind)
    {
    case API_ROUTE_SCENE:
    case API_ROUTE_SCENE_STORE:
    case API_ROUTE_SCENE_RECALL:
        return apiRouteSceneNamed(route);

    default:
        return 1;
    }
}
