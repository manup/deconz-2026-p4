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


int RestGroupsApi_Get(const ApiRoute *route, const RestReads *reads, JsonWrite *out)
{
    if (route->kind == API_ROUTE_GROUPS)
    {
        RestGroups_List(reads->core->model, out);
        return 1;
    }

    /* a scene that is none, next or prev among them, is no scene 0 */
    if (route->kind == API_ROUTE_SCENE && !route->hasScene)
        return 0;

    if (route->kind == API_ROUTE_SCENES)
        return RestGroups_Scenes(reads->core->model, route->id, out);

    if (route->kind == API_ROUTE_SCENE)
        return RestGroups_Scene(reads->core->model, route->id, route->scene, out);

    return RestGroups_Group(reads->core->model, route->id, out);
}

RestCallResult RestGroupsApi_Call(const RestCall *call)
{
    return RestApi_Call(call, RestGroupsApi_Get);
}
