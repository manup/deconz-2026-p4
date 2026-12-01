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
