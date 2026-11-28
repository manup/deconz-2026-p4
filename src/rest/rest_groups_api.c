/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "rest_groups.h"
#include "rest_groups_api.h"


void RestGroupsApi_Get(const ApiRoute *route, const RuleActionObject *found, const RestReads *reads, JsonWrite *out)
{
    const Model *model = reads->core->model;

    if (route->kind == API_ROUTE_GROUPS)
        RestGroups_List(model, out);
    else if (route->kind == API_ROUTE_SCENES)
        RestGroups_Scenes(model, found->group, out);
    else if (route->kind == API_ROUTE_SCENE)
        RestGroups_Scene(model, found->scene, out);
    else
        RestGroups_Write(model, found->group, out);
}

RestCallResult RestGroupsApi_Call(const RestCall *call)
{
    return RestApi_Call(call, RestGroupsApi_Get);
}
