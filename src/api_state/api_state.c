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
#include "api_state.h"
#include "model_uid.h"

int ApiState_Find(const ApiState *state, const ApiRoute *route, ApiStateFound *out)
{
    const Model *model = state->model;

    Dc_memset(out, 0, sizeof(*out));

    if (!ApiRoute_IsNamed(route))
        return 0;

    switch (route->kind)
    {
    case API_ROUTE_LIGHT:
        out->id = Model_PathRestId(model, MODEL_REST_KIND_LIGHTS, route->idText);
        out->object.device = Model_ByRestId(model, MODEL_REST_KIND_LIGHTS, out->id, &out->object.resource);
        return out->id != 0 && out->object.device != 0;

    case API_ROUTE_SENSOR:
        out->id = Model_PathRestId(model, MODEL_REST_KIND_SENSORS, route->idText);
        return Model_SensorOf(model, out->id, &out->object);

    case API_ROUTE_GROUP:
    case API_ROUTE_SCENES:
        out->group = ModelGroups_ById(&model->groups, route->id);
        return out->group != 0;

    case API_ROUTE_SCENE:
        out->group = ModelGroups_ById(&model->groups, route->id);

        if (out->group)
            out->scene = ModelScenes_FindConst(&model->scenes, out->group->address, route->scene);

        return out->scene && !out->scene->isDeleted;

    case API_ROUTE_RULE:
        out->rule = Rules_Find(state->rules, route->id);
        return out->rule != 0;

    case API_ROUTE_SCHEDULE:
        out->schedule = Schedules_Find(state->schedules, route->id);
        return out->schedule != 0;

    case API_ROUTE_RESOURCELINK:
        out->resourceLink = ModelResourceLinks_Find(&model->resourceLinks, route->id);
        return out->resourceLink != 0;

    case API_ROUTE_ALARMSYSTEM:
        if (route->hasId && route->id == ALARM_ID)
            out->alarm = state->alarm;

        return out->alarm != 0;

    default:
        return route->kind != API_ROUTE_NONE;
    }
}

static int apiStateGroupItem(const ApiState *state, const RuleItemRef *ref, RuleItem *out)
{
    uint16_t address = ref->id;
    int anyOn;
    int allOn;

    if (ref->id == 0)
        address = state->model->groups.allAddress;

    if (!Group_State(state->model, address, &anyOn, &allOn))
        return 0;

    if (!Dc_streq(ref->name, "state/any_on") && !Dc_streq(ref->name, "state/all_on"))
        return 1;

    out->hasItem = 1;
    out->isSet = 1;
    out->number = anyOn;

    if (Dc_streq(ref->name, "state/all_on"))
        out->number = allOn;

    return 1;
}

int ApiState_RuleItem(const ApiState *state, const RuleItemRef *ref, RuleItem *out)
{
    const Model *model = state->model;
    ModelRestObject object;
    const ModelItem *item;
    const ModelItem *on;

    Dc_memset(out, 0, sizeof(*out));

    if (ref->resource == RULE_RESOURCE_GROUP)
        return apiStateGroupItem(state, ref, out);

    Dc_memset(&object, 0, sizeof(object));

    if (ref->resource == RULE_RESOURCE_LIGHT)
        object.device = Model_ByRestId(model, MODEL_REST_KIND_LIGHTS, ref->id, &object.resource);
    else
        (void)Model_SensorOf(model, ref->id, &object);

    if (!object.device && !object.virtual)
        return 0;

    item = Model_Value(model, Model_ObjectItem(model, &object, ref->name));
    on = Model_Value(model, Model_ObjectItem(model, &object, "config/on"));

    if (!item)
        return 1;

    out->hasItem = 1;
    out->isSet = item->isSet;
    out->number = item->number;
    out->setAtS = item->setAtS;
    out->changedAtS = item->changedAtS;

    if (ref->resource == RULE_RESOURCE_SENSOR && on && on != item && on->isSet && on->number == 0)
        out->isSensorOff = 1;

    return 1;
}

uint16_t ApiState_RuleIdOf(const ApiState *state, uint8_t resource, const char *uniqueId)
{
    const ModelVirtual *virtual = 0;
    const ModelRestIds *ids = &state->model->sensors;
    uint64_t ieee;
    uint8_t endpoint;
    uint16_t cluster;
    int hasCluster;

    if (resource == RULE_RESOURCE_LIGHT)
        ids = &state->model->lights;

    if (resource == RULE_RESOURCE_SENSOR)
        virtual = ModelVirtuals_ByUniqueId(&state->model->virtuals, DcStr_Bounded(uniqueId, RULE_UNIQUEID_MAX));

    if (virtual)
        return virtual->id;

    if (ModelUid_ParseSubDevice(uniqueId, &ieee, &endpoint, &hasCluster, &cluster) != DC_OK)
        return 0;

    return ModelRestIds_IdOf(ids, ieee, endpoint, hasCluster, cluster);
}
