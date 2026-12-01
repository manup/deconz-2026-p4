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
#include "api_write_inner.h"

static ApiWriteSceneCall apiWriteRouteSceneCall(ApiRouteKind kind, HttpMethod method)
{
    if (kind == API_ROUTE_SCENE_STORE)
        return API_WRITE_SCENE_STORE;

    if (kind == API_ROUTE_SCENE_RECALL)
        return API_WRITE_SCENE_RECALL;

    if (method == HTTP_METHOD_DELETE)
        return API_WRITE_SCENE_DELETE;

    return API_WRITE_SCENE_NAME;
}

static int apiWriteRouteGroupWrite(ApiWrite *write, const ApiRoute *route, HttpMethod method, DcStr body)
{
    if (route->kind == API_ROUTE_GROUPS)
    {
        ApiWriteGroup_Create(write, body);
        return 1;
    }

    if (route->kind == API_ROUTE_GROUP && method == HTTP_METHOD_DELETE)
        return ApiWriteGroup_Delete(write, route->id);

    if (route->kind == API_ROUTE_GROUP)
        return ApiWriteGroup_Set(write, route->id, body);

    if (route->kind == API_ROUTE_GROUP_ACTION)
        return ApiWriteGroup_Action(write, route->id, body);

    if (route->kind == API_ROUTE_SCENES)
        return ApiWriteScene_Create(write, route->id, body);

    return ApiWriteScene_Write(write, route, apiWriteRouteSceneCall(route->kind, method), body);
}

static int apiWriteRouteSensorWrite(ApiWrite *write, const ApiRoute *route, HttpMethod method, DcStr body)
{
    const Model *model = write->in->state.model;
    uint16_t id = Model_PathRestId(model, MODEL_REST_KIND_SENSORS, route->idText);

    if (route->kind == API_ROUTE_SENSORS)
    {
        ApiWriteSensor_Create(write, body);
        return 1;
    }

    if (route->kind == API_ROUTE_SENSOR_STATE)
        return ApiWriteSensor_State(write, id, body);

    if (route->kind == API_ROUTE_SENSOR_CONFIG)
        return ApiWriteSensor_Config(write, id, body);

    if (method == HTTP_METHOD_DELETE)
        return ApiWriteSensor_Delete(write, id, body);

    return ApiWriteSensor_Set(write, id, body);
}

static int apiWriteRouteRuleWrite(ApiWrite *write, const ApiRoute *route, HttpMethod method, DcStr owner,
                                    DcStr body)
{
    if (route->kind == API_ROUTE_RULES)
    {
        ApiWriteRule_Create(write, owner, body);
        return 1;
    }

    if (method == HTTP_METHOD_DELETE)
        return ApiWriteRule_Delete(write, route->id);

    return ApiWriteRule_Set(write, route->id, body);
}

static int apiWriteRouteScheduleWrite(ApiWrite *write, const ApiRoute *route, HttpMethod method, DcStr body)
{
    if (route->kind == API_ROUTE_SCHEDULES)
    {
        ApiWriteSchedule_Create(write, body);
        return 1;
    }

    if (method == HTTP_METHOD_DELETE)
        return ApiWriteSchedule_Delete(write, route->id);

    return ApiWriteSchedule_Set(write, route->id, body);
}

static int apiWriteRouteResourceLinkWrite(ApiWrite *write, const ApiRoute *route, HttpMethod method, DcStr owner,
                                          DcStr body)
{
    if (route->kind == API_ROUTE_RESOURCELINKS)
    {
        ApiWriteResourceLink_Create(write, owner, body);
        return 1;
    }

    if (method == HTTP_METHOD_DELETE)
        return ApiWriteResourceLink_Delete(write, route->id);

    return ApiWriteResourceLink_Set(write, route->id, body);
}

/* a light's name, state or config, the light of its id or its uniqueid */
static int apiWriteRouteLight(ApiWrite *write, const ApiRoute *route, HttpMethod method, DcStr body)
{
    uint16_t id = Model_PathRestId(write->in->state.model, MODEL_REST_KIND_LIGHTS, route->idText);

    if (route->kind == API_ROUTE_LIGHT)
        return ApiWriteLightName_Set(write, id, method, body);

    if (route->kind == API_ROUTE_LIGHT_CONFIG)
        return ApiWriteLightConfig_Set(write, id, body);

    return ApiWriteLight_State(write, id, body);
}

int ApiWrite_Call(ApiWrite *write, const ApiWriteInputs *in, const ApiRoute *route, HttpMethod method,
                     DcStr key, DcStr body)
{
    ApiWriteInner_Begin(write, in);
    write->pathId = route->idText;

    if (!route->isMethodKnown || Http_IsGet(method) || !ApiRoute_IsNamed(route))
        return 0;

    switch (route->kind)
    {
    case API_ROUTE_LIGHT:
    case API_ROUTE_LIGHT_STATE:
    case API_ROUTE_LIGHT_CONFIG:
        return apiWriteRouteLight(write, route, method, body);

    case API_ROUTE_SENSORS:
    case API_ROUTE_SENSOR:
    case API_ROUTE_SENSOR_STATE:
    case API_ROUTE_SENSOR_CONFIG:
        return apiWriteRouteSensorWrite(write, route, method, body);

    case API_ROUTE_GROUPS:
    case API_ROUTE_GROUP:
    case API_ROUTE_GROUP_ACTION:
    case API_ROUTE_SCENES:
    case API_ROUTE_SCENE:
    case API_ROUTE_SCENE_STORE:
    case API_ROUTE_SCENE_RECALL:
        return apiWriteRouteGroupWrite(write, route, method, body);

    case API_ROUTE_RULES:
    case API_ROUTE_RULE:
        return apiWriteRouteRuleWrite(write, route, method, key, body);

    case API_ROUTE_SCHEDULES:
    case API_ROUTE_SCHEDULE:
        return apiWriteRouteScheduleWrite(write, route, method, body);

    case API_ROUTE_RESOURCELINKS:
    case API_ROUTE_RESOURCELINK:
        return apiWriteRouteResourceLinkWrite(write, route, method, key, body);

    case API_ROUTE_ALARMSYSTEMS:
        /* deCONZ v2 makes no alarm system: 501, of no answer */
        write->status = 501;
        return 1;

    case API_ROUTE_ALARMSYSTEM:
        return ApiWriteAlarm_Set(write, route, body);

    case API_ROUTE_ALARMSYSTEM_CONFIG:
        return ApiWriteAlarm_Config(write, route, body);

    case API_ROUTE_ALARMSYSTEM_ARM:
        return ApiWriteAlarm_Arm(write, route, body);

    case API_ROUTE_ALARMSYSTEM_DEVICE:
        return ApiWriteAlarm_Device(write, route, method, body);

    case API_ROUTE_CONFIG:
        ApiWriteConfig_Put(write, body);
        return 1;

    default:
        return 0;
    }
}
