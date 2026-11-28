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
#include "rule_action_inner.h"

static RuleActionSceneCall ruleActionRouteSceneCall(ApiRouteKind kind, HttpMethod method)
{
    if (kind == API_ROUTE_SCENE_STORE)
        return RULE_ACTION_SCENE_STORE;

    if (kind == API_ROUTE_SCENE_RECALL)
        return RULE_ACTION_SCENE_RECALL;

    if (method == HTTP_METHOD_DELETE)
        return RULE_ACTION_SCENE_DELETE;

    return RULE_ACTION_SCENE_NAME;
}

static int ruleActionRouteGroupWrite(RuleActionWrite *write, const ApiRoute *route, HttpMethod method, DcStr body)
{
    if (route->kind == API_ROUTE_GROUPS)
    {
        RuleActionGroup_Create(write, body.text, body.length);
        return 1;
    }

    if (route->kind == API_ROUTE_GROUP && method == HTTP_METHOD_DELETE)
        return RuleActionGroup_Delete(write, route->id);

    if (route->kind == API_ROUTE_GROUP)
        return RuleActionGroup_Set(write, route->id, body.text, body.length);

    if (route->kind == API_ROUTE_GROUP_ACTION)
        return RuleActionGroup_Action(write, route->id, body.text, body.length);

    if (route->kind == API_ROUTE_SCENES)
        return RuleActionScene_Create(write, route->id, body.text, body.length);

    return RuleActionScene_Write(write, route, ruleActionRouteSceneCall(route->kind, method), body.text, body.length);
}

static int ruleActionRouteSensorWrite(RuleActionWrite *write, const ApiRoute *route, HttpMethod method, DcStr body)
{
    const Model *model = write->in->state.model;
    uint16_t id = Model_SensorRestId(model, route->idText);

    if (route->kind == API_ROUTE_SENSORS)
    {
        RuleActionSensor_Create(write, body.text, body.length);
        return 1;
    }

    if (route->kind == API_ROUTE_SENSOR_STATE)
        return RuleActionSensor_State(write, id, body.text, body.length);

    if (route->kind == API_ROUTE_SENSOR_CONFIG)
        return RuleActionSensor_Config(write, id, body.text, body.length);

    if (method == HTTP_METHOD_DELETE)
        return RuleActionSensor_Delete(write, id, body.text, body.length);

    return RuleActionSensor_Set(write, id, body.text, body.length);
}

static int ruleActionRouteRuleWrite(RuleActionWrite *write, const ApiRoute *route, HttpMethod method, DcStr owner,
                                    DcStr body)
{
    if (route->kind == API_ROUTE_RULES)
    {
        RuleActionRule_Create(write, owner, body.text, body.length);
        return 1;
    }

    if (method == HTTP_METHOD_DELETE)
        return RuleActionRule_Delete(write, route->id);

    return RuleActionRule_Set(write, route->id, body.text, body.length);
}

static int ruleActionRouteScheduleWrite(RuleActionWrite *write, const ApiRoute *route, HttpMethod method, DcStr body)
{
    if (route->kind == API_ROUTE_SCHEDULES)
    {
        RuleActionSchedule_Create(write, body.text, body.length);
        return 1;
    }

    if (method == HTTP_METHOD_DELETE)
        return RuleActionSchedule_Delete(write, route->id);

    return RuleActionSchedule_Set(write, route->id, body.text, body.length);
}

int RuleAction_Write(RuleActionWrite *write, const RuleActionInputs *in, const ApiRoute *route, HttpMethod method,
                     DcStr key, DcStr body)
{
    RuleActionInner_Begin(write, in);

    if (!route->isMethodKnown || Http_IsGet(method) || !ApiRoute_IsNamed(route))
        return 0;

    switch (route->kind)
    {
    case API_ROUTE_LIGHT_STATE:
        return RuleActionLight_State(write, route->id, body.text, body.length);

    case API_ROUTE_SENSORS:
    case API_ROUTE_SENSOR:
    case API_ROUTE_SENSOR_STATE:
    case API_ROUTE_SENSOR_CONFIG:
        return ruleActionRouteSensorWrite(write, route, method, body);

    case API_ROUTE_GROUPS:
    case API_ROUTE_GROUP:
    case API_ROUTE_GROUP_ACTION:
    case API_ROUTE_SCENES:
    case API_ROUTE_SCENE:
    case API_ROUTE_SCENE_STORE:
    case API_ROUTE_SCENE_RECALL:
        return ruleActionRouteGroupWrite(write, route, method, body);

    case API_ROUTE_RULES:
    case API_ROUTE_RULE:
        return ruleActionRouteRuleWrite(write, route, method, key, body);

    case API_ROUTE_SCHEDULES:
    case API_ROUTE_SCHEDULE:
        return ruleActionRouteScheduleWrite(write, route, method, body);

    case API_ROUTE_CONFIG:
        RuleActionConfig_Put(write, body.text, body.length);
        return 1;

    default:
        return 0;
    }
}
