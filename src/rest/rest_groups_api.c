/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_actor.h"
#include "rest_groups.h"
#include "rest_groups_api.h"


int RestGroupsApi_Get(const ApiRoute *route, const RuleActionInputs *in, JsonWrite *out)
{
    if (route->kind == API_ROUTE_GROUPS)
    {
        RestGroups_List(in->model, out);
        return 1;
    }

    if (route->kind == API_ROUTE_SCENES)
        return RestGroups_Scenes(in->model, route->id, out);

    if (route->kind == API_ROUTE_SCENE)
        return RestGroups_Scene(in->model, route->id, route->scene, out);

    return RestGroups_Group(in->model, route->id, out);
}

RestCallResult RestGroupsApi_Call(const RestCall *call)
{
    return RestApi_Call(call, CoreActor_ActionInputs(), RestGroupsApi_Get);
}
