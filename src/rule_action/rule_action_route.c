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
        RuleActionInner_GroupCreate(write, body.text, body.length);
        return 1;
    }

    if (!route->hasId)
        return 0;

    if (route->kind == API_ROUTE_GROUP && method == HTTP_METHOD_DELETE)
        return RuleActionInner_GroupDelete(write, route->id);

    if (route->kind == API_ROUTE_GROUP)
        return RuleActionInner_GroupSet(write, route->id, body.text, body.length);

    if (route->kind == API_ROUTE_GROUP_ACTION)
        return RuleActionInner_GroupAction(write, route->id, body.text, body.length);

    if (route->kind == API_ROUTE_SCENES)
        return RuleActionInner_SceneCreate(write, route->id, body.text, body.length);

    return RuleActionInner_Scene(write, route->id, route->sceneText,
                            ruleActionRouteSceneCall(route->kind, method), body.text, body.length);
}

static int ruleActionRouteSensorWrite(RuleActionWrite *write, const ApiRoute *route, HttpMethod method, DcStr body)
{
    const Model *model = write->in->model;
    uint16_t id = Model_SensorRestId(model, route->idText);

    if (route->kind == API_ROUTE_SENSORS)
    {
        RuleActionInner_SensorCreate(write, body.text, body.length);
        return 1;
    }

    if (route->kind == API_ROUTE_SENSOR_STATE)
        return RuleActionInner_SensorState(write, id, body.text, body.length);

    if (route->kind == API_ROUTE_SENSOR_CONFIG)
        return RuleActionInner_SensorConfig(write, id, body.text, body.length);

    if (method == HTTP_METHOD_DELETE)
        return RuleActionInner_SensorDelete(write, id, body.text, body.length);

    return RuleActionInner_SensorSet(write, id, body.text, body.length);
}

static int ruleActionRouteRuleWrite(RuleActionWrite *write, const ApiRoute *route, HttpMethod method, DcStr owner,
                                    DcStr body)
{
    if (route->kind == API_ROUTE_RULES)
    {
        RuleActionInner_RuleCreate(write, owner, body.text, body.length);
        return 1;
    }

    if (method == HTTP_METHOD_DELETE)
        return RuleActionInner_RuleDelete(write, route->id);

    return RuleActionInner_RuleSet(write, route->id, body.text, body.length);
}

static int ruleActionRouteScheduleWrite(RuleActionWrite *write, const ApiRoute *route, HttpMethod method,
                                        DcStr body)
{
    if (route->kind == API_ROUTE_SCHEDULES)
    {
        RuleActionInner_ScheduleCreate(write, body.text, body.length);
        return 1;
    }

    if (method == HTTP_METHOD_DELETE)
        return RuleActionInner_ScheduleDelete(write, route->id);

    return RuleActionInner_ScheduleSet(write, route->id, body.text, body.length);
}

int RuleAction_Write(RuleActionWrite *write, const RuleActionInputs *in, const ApiRoute *route, HttpMethod method,
                     DcStr key, DcStr body)
{
    RuleActionInner_Begin(write, in);

    if (!route->isMethodKnown || method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD)
        return 0;

    switch (route->kind)
    {
    case API_ROUTE_LIGHT_STATE:
        return route->hasId &&
               RuleActionInner_LightState(write, route->id, body.text, body.length);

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
        return ruleActionRouteRuleWrite(write, route, method, key, body);

    case API_ROUTE_RULE:
        return route->hasId && ruleActionRouteRuleWrite(write, route, method, key, body);

    case API_ROUTE_SCHEDULES:
        return ruleActionRouteScheduleWrite(write, route, method, body);

    case API_ROUTE_SCHEDULE:
        return route->hasId && ruleActionRouteScheduleWrite(write, route, method, body);

    case API_ROUTE_CONFIG:
        RuleActionInner_Config(write, body.text, body.length);
        return 1;

    default:
        return 0;
    }
}
