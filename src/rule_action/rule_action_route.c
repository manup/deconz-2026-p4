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

/* GET and HEAD, or one of the methods a, b and c (HTTP_METHOD_OTHER for none) */
static int ruleActionRouteHas(HttpMethod method, int isGet, HttpMethod a, HttpMethod b, HttpMethod c)
{
    if (method == HTTP_METHOD_OTHER)
        return 0;

    return (isGet && (method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD)) || method == a || method == b ||
           method == c;
}

/* PUT, as legacy takes PATCH for it */
static int ruleActionRouteIsPut(HttpMethod method)
{
    return method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH;
}

/* the route's kind, and whether method is its */
static void ruleActionRouteIs(RuleActionRoute *out, RuleActionRouteKind kind, int isMethodKnown)
{
    out->kind = kind;
    out->isMethodKnown = isMethodKnown;
}

/* the id of parts[0], as written and read */
static void ruleActionRouteId(const DcStr *parts, RuleActionRoute *out)
{
    out->idText = parts[0];
    out->hasId = ModelRestId_Parse(parts[0], &out->id);
}

static void ruleActionRouteLights(const DcStr *parts, uint32_t count, HttpMethod method, RuleActionRoute *out)
{
    if (count == 0)
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_LIGHTS, ruleActionRouteHas(method, 1, 0, 0, 0));
    else if (count == 1 && !DcStr_EqualText(parts[0], "new"))
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_LIGHT, ruleActionRouteHas(method, 1, 0, 0, 0));
    else if (count == 2 && DcStr_EqualText(parts[1], "state"))
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_LIGHT_STATE, method == HTTP_METHOD_PUT);

    if (out->kind != RULE_ACTION_ROUTE_NONE && count > 0)
        ruleActionRouteId(parts, out);
}

static void ruleActionRouteSensors(const DcStr *parts, uint32_t count, HttpMethod method, RuleActionRoute *out)
{
    if (count == 0)
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_SENSORS, ruleActionRouteHas(method, 1, HTTP_METHOD_POST, 0, 0));
    else if (count == 1 && DcStr_EqualText(parts[0], "new"))
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_SENSORS_NEW, ruleActionRouteHas(method, 1, 0, 0, 0));
    else if (count == 1)
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_SENSOR,
                          ruleActionRouteHas(method, 1, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, HTTP_METHOD_DELETE));
    else if (count == 2 && DcStr_EqualText(parts[1], "state"))
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_SENSOR_STATE, ruleActionRouteIsPut(method));
    else if (count == 2 && DcStr_EqualText(parts[1], "config"))
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_SENSOR_CONFIG, ruleActionRouteIsPut(method));

    /* a sensor's id the model reads, of its id or its uniqueid */
    if (out->kind != RULE_ACTION_ROUTE_NONE && out->kind != RULE_ACTION_ROUTE_SENSORS_NEW && count > 0)
        out->idText = parts[0];
}

/* /groups/<id>/scenes and after it */
static void ruleActionRouteScenes(const DcStr *parts, uint32_t count, HttpMethod method, RuleActionRoute *out)
{
    uint16_t scene = 0;

    if (count == 2)
    {
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_SCENES, ruleActionRouteHas(method, 1, HTTP_METHOD_POST, 0, 0));
        return;
    }

    out->sceneText = parts[2];
    out->hasScene = ModelRestId_Parse(parts[2], &scene) && scene < 256;
    out->scene = (uint8_t)scene;

    if (count == 3)
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_SCENE,
                          ruleActionRouteHas(method, 1, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, HTTP_METHOD_DELETE));
    else if (DcStr_EqualText(parts[3], "store"))
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_SCENE_STORE, ruleActionRouteIsPut(method));
    else if (DcStr_EqualText(parts[3], "recall"))
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_SCENE_RECALL, ruleActionRouteIsPut(method));
}

static void ruleActionRouteGroups(const DcStr *parts, uint32_t count, HttpMethod method, RuleActionRoute *out)
{
    if (count == 0)
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_GROUPS, ruleActionRouteHas(method, 1, HTTP_METHOD_POST, 0, 0));
    else if (count >= 2 && count <= 4 && DcStr_EqualText(parts[1], "scenes"))
        ruleActionRouteScenes(parts, count, method, out);
    else if (count == 2 && DcStr_EqualText(parts[1], "action"))
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_GROUP_ACTION, ruleActionRouteIsPut(method));
    else if (count == 1)
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_GROUP,
                          ruleActionRouteHas(method, 1, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, HTTP_METHOD_DELETE));

    /* legacy's All group is /groups/0 */
    if (out->kind != RULE_ACTION_ROUTE_NONE && count > 0)
        ruleActionRouteId(parts, out);
}

/* /rules and /schedules: the list, and one of it */
static void ruleActionRouteList(RuleActionRouteKind list, const DcStr *parts, uint32_t count, HttpMethod method,
                                RuleActionRoute *out)
{
    if (count == 0)
        ruleActionRouteIs(out, list, ruleActionRouteHas(method, 1, HTTP_METHOD_POST, 0, 0));
    else if (count == 1)
        ruleActionRouteIs(out, (RuleActionRouteKind)(list + 1),
                          ruleActionRouteHas(method, 1, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, HTTP_METHOD_DELETE));

    if (out->kind != RULE_ACTION_ROUTE_NONE && count > 0)
        ruleActionRouteId(parts, out);
}

void RuleAction_Route(DcStr resource, const DcStr *parts, uint32_t count, HttpMethod method, RuleActionRoute *out)
{
    Dc_memset(out, 0, sizeof(*out));

    if (DcStr_EqualText(resource, "lights"))
        ruleActionRouteLights(parts, count, method, out);
    else if (DcStr_EqualText(resource, "sensors"))
        ruleActionRouteSensors(parts, count, method, out);
    else if (DcStr_EqualText(resource, "groups"))
        ruleActionRouteGroups(parts, count, method, out);
    else if (DcStr_EqualText(resource, "rules"))
        ruleActionRouteList(RULE_ACTION_ROUTE_RULES, parts, count, method, out);
    else if (DcStr_EqualText(resource, "schedules"))
        ruleActionRouteList(RULE_ACTION_ROUTE_SCHEDULES, parts, count, method, out);
    else if (DcStr_EqualText(resource, "config") && count == 0)
        ruleActionRouteIs(out, RULE_ACTION_ROUTE_CONFIG, ruleActionRouteHas(method, 1, HTTP_METHOD_PUT, 0, 0));
}

/* a scene's call of a route's kind and method */
static RuleActionSceneCall ruleActionRouteSceneCall(RuleActionRouteKind kind, HttpMethod method)
{
    if (kind == RULE_ACTION_ROUTE_SCENE_STORE)
        return RULE_ACTION_SCENE_STORE;

    if (kind == RULE_ACTION_ROUTE_SCENE_RECALL)
        return RULE_ACTION_SCENE_RECALL;

    if (method == HTTP_METHOD_DELETE)
        return RULE_ACTION_SCENE_DELETE;

    return RULE_ACTION_SCENE_NAME;
}

/* a write of /groups and its scenes */
static int ruleActionRouteGroupWrite(RuleActionWrite *write, const Model *model, const RuleActionSink *sink,
                                     const RuleActionRoute *route, HttpMethod method, DcStr body)
{
    if (route->kind == RULE_ACTION_ROUTE_GROUPS)
    {
        RuleAction_GroupCreate(write, model, sink, body.text, body.length);
        return 1;
    }

    if (!route->hasId)
        return 0;

    if (route->kind == RULE_ACTION_ROUTE_GROUP && method == HTTP_METHOD_DELETE)
        return RuleAction_GroupDelete(write, model, sink, route->id);

    if (route->kind == RULE_ACTION_ROUTE_GROUP)
        return RuleAction_GroupSet(write, model, sink, route->id, body.text, body.length);

    if (route->kind == RULE_ACTION_ROUTE_GROUP_ACTION)
        return RuleAction_GroupAction(write, model, sink, route->id, body.text, body.length);

    if (route->kind == RULE_ACTION_ROUTE_SCENES)
        return RuleAction_SceneCreate(write, model, sink, route->id, body.text, body.length);

    return RuleAction_Scene(write, model, sink, route->id, route->sceneText,
                            ruleActionRouteSceneCall(route->kind, method), body.text, body.length);
}

/* a write of /sensors */
static int ruleActionRouteSensorWrite(RuleActionWrite *write, const Model *model, const RuleActionSink *sink,
                                      const RuleActionRoute *route, HttpMethod method, DcStr body)
{
    uint16_t id = Model_SensorRestId(model, route->idText);

    if (route->kind == RULE_ACTION_ROUTE_SENSORS)
    {
        RuleAction_SensorCreate(write, model, sink, body.text, body.length);
        return 1;
    }

    if (route->kind == RULE_ACTION_ROUTE_SENSOR_STATE)
        return RuleAction_SensorState(write, model, sink, id, body.text, body.length);

    if (route->kind == RULE_ACTION_ROUTE_SENSOR_CONFIG)
        return RuleAction_SensorConfig(write, model, sink, id, body.text, body.length);

    if (method == HTTP_METHOD_DELETE)
        return RuleAction_SensorDelete(write, model, sink, id, body.text, body.length);

    return RuleAction_SensorSet(write, model, sink, id, body.text, body.length);
}

/* a write of /rules or /schedules; key the owner of a rule made */
static int ruleActionRouteRuleWrite(RuleActionWrite *write, const Model *model, const RuleActionSink *sink,
                                    const RuleActionRoute *route, HttpMethod method, DcStr key, DcStr body)
{
    if (route->kind == RULE_ACTION_ROUTE_RULES)
    {
        RuleAction_RuleCreate(write, model, sink, key, body.text, body.length);
        return 1;
    }

    if (route->kind == RULE_ACTION_ROUTE_SCHEDULES)
    {
        RuleAction_ScheduleCreate(write, model, sink, body.text, body.length);
        return 1;
    }

    if (route->kind == RULE_ACTION_ROUTE_RULE && method == HTTP_METHOD_DELETE)
        return RuleAction_RuleDelete(write, model, sink, route->id);

    if (route->kind == RULE_ACTION_ROUTE_RULE)
        return RuleAction_RuleSet(write, model, sink, route->id, body.text, body.length);

    if (method == HTTP_METHOD_DELETE)
        return RuleAction_ScheduleDelete(write, model, sink, route->id);

    return RuleAction_ScheduleSet(write, model, sink, route->id, body.text, body.length);
}

int RuleAction_Write(RuleActionWrite *write, const Model *model, const Devices *devices, const RuleActionSink *sink,
                     const RuleActionRoute *route, HttpMethod method, DcStr key, DcStr body)
{
    RuleActionInner_Begin(write, model, devices, sink);

    if (!route->isMethodKnown || method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD)
        return 0;

    switch (route->kind)
    {
    case RULE_ACTION_ROUTE_LIGHT_STATE:
        return route->hasId &&
               RuleAction_LightState(write, model, devices, sink, route->id, body.text, body.length);

    case RULE_ACTION_ROUTE_SENSORS:
    case RULE_ACTION_ROUTE_SENSOR:
    case RULE_ACTION_ROUTE_SENSOR_STATE:
    case RULE_ACTION_ROUTE_SENSOR_CONFIG:
        return ruleActionRouteSensorWrite(write, model, sink, route, method, body);

    case RULE_ACTION_ROUTE_GROUPS:
    case RULE_ACTION_ROUTE_GROUP:
    case RULE_ACTION_ROUTE_GROUP_ACTION:
    case RULE_ACTION_ROUTE_SCENES:
    case RULE_ACTION_ROUTE_SCENE:
    case RULE_ACTION_ROUTE_SCENE_STORE:
    case RULE_ACTION_ROUTE_SCENE_RECALL:
        return ruleActionRouteGroupWrite(write, model, sink, route, method, body);

    case RULE_ACTION_ROUTE_RULES:
    case RULE_ACTION_ROUTE_RULE:
    case RULE_ACTION_ROUTE_SCHEDULES:
    case RULE_ACTION_ROUTE_SCHEDULE:
        if (route->kind != RULE_ACTION_ROUTE_RULES && route->kind != RULE_ACTION_ROUTE_SCHEDULES && !route->hasId)
            return 0;

        return ruleActionRouteRuleWrite(write, model, sink, route, method, key, body);

    case RULE_ACTION_ROUTE_CONFIG:
        RuleAction_Config(write, model, sink, body.text, body.length);
        return 1;

    default:
        return 0;
    }
}
