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

/* a scene's call of a route's kind and method */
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

/* a write of /groups and its scenes */
static int ruleActionRouteGroupWrite(RuleActionWrite *write, const RuleActionInputs *in,
                                     const ApiRoute *route, HttpMethod method, DcStr body)
{
    if (route->kind == API_ROUTE_GROUPS)
    {
        RuleAction_GroupCreate(write, in, body.text, body.length);
        return 1;
    }

    if (!route->hasId)
        return 0;

    if (route->kind == API_ROUTE_GROUP && method == HTTP_METHOD_DELETE)
        return RuleAction_GroupDelete(write, in, route->id);

    if (route->kind == API_ROUTE_GROUP)
        return RuleAction_GroupSet(write, in, route->id, body.text, body.length);

    if (route->kind == API_ROUTE_GROUP_ACTION)
        return RuleAction_GroupAction(write, in, route->id, body.text, body.length);

    if (route->kind == API_ROUTE_SCENES)
        return RuleAction_SceneCreate(write, in, route->id, body.text, body.length);

    return RuleAction_Scene(write, in, route->id, route->sceneText,
                            ruleActionRouteSceneCall(route->kind, method), body.text, body.length);
}

/* a write of /sensors */
static int ruleActionRouteSensorWrite(RuleActionWrite *write, const RuleActionInputs *in,
                                      const ApiRoute *route, HttpMethod method, DcStr body)
{
    const Model *model = in->model;
    uint16_t id = Model_SensorRestId(model, route->idText);

    if (route->kind == API_ROUTE_SENSORS)
    {
        RuleAction_SensorCreate(write, in, body.text, body.length);
        return 1;
    }

    if (route->kind == API_ROUTE_SENSOR_STATE)
        return RuleAction_SensorState(write, in, id, body.text, body.length);

    if (route->kind == API_ROUTE_SENSOR_CONFIG)
        return RuleAction_SensorConfig(write, in, id, body.text, body.length);

    if (method == HTTP_METHOD_DELETE)
        return RuleAction_SensorDelete(write, in, id, body.text, body.length);

    return RuleAction_SensorSet(write, in, id, body.text, body.length);
}

/* a write of /rules or /schedules; key the owner of a rule made */
static int ruleActionRouteRuleWrite(RuleActionWrite *write, const RuleActionInputs *in,
                                    const ApiRoute *route, HttpMethod method, DcStr key, DcStr body)
{
    if (route->kind == API_ROUTE_RULES)
    {
        RuleAction_RuleCreate(write, in, key, body.text, body.length);
        return 1;
    }

    if (route->kind == API_ROUTE_SCHEDULES)
    {
        RuleAction_ScheduleCreate(write, in, body.text, body.length);
        return 1;
    }

    if (route->kind == API_ROUTE_RULE && method == HTTP_METHOD_DELETE)
        return RuleAction_RuleDelete(write, in, route->id);

    if (route->kind == API_ROUTE_RULE)
        return RuleAction_RuleSet(write, in, route->id, body.text, body.length);

    if (method == HTTP_METHOD_DELETE)
        return RuleAction_ScheduleDelete(write, in, route->id);

    return RuleAction_ScheduleSet(write, in, route->id, body.text, body.length);
}

int RuleAction_Write(RuleActionWrite *write, const RuleActionInputs *in,
                     const ApiRoute *route, HttpMethod method, DcStr key, DcStr body)
{
    RuleActionInner_Begin(write, in);

    if (!route->isMethodKnown || method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD)
        return 0;

    switch (route->kind)
    {
    case API_ROUTE_LIGHT_STATE:
        return route->hasId &&
               RuleAction_LightState(write, in, route->id, body.text, body.length);

    case API_ROUTE_SENSORS:
    case API_ROUTE_SENSOR:
    case API_ROUTE_SENSOR_STATE:
    case API_ROUTE_SENSOR_CONFIG:
        return ruleActionRouteSensorWrite(write, in, route, method, body);

    case API_ROUTE_GROUPS:
    case API_ROUTE_GROUP:
    case API_ROUTE_GROUP_ACTION:
    case API_ROUTE_SCENES:
    case API_ROUTE_SCENE:
    case API_ROUTE_SCENE_STORE:
    case API_ROUTE_SCENE_RECALL:
        return ruleActionRouteGroupWrite(write, in, route, method, body);

    case API_ROUTE_RULES:
    case API_ROUTE_RULE:
    case API_ROUTE_SCHEDULES:
    case API_ROUTE_SCHEDULE:
        if (route->kind != API_ROUTE_RULES && route->kind != API_ROUTE_SCHEDULES && !route->hasId)
            return 0;

        return ruleActionRouteRuleWrite(write, in, route, method, key, body);

    case API_ROUTE_CONFIG:
        RuleAction_Config(write, in, body.text, body.length);
        return 1;

    default:
        return 0;
    }
}
