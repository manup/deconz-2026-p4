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

RestCallResult RestGroupsApi_Call(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    RestGroupsRoute path;

    RestGroups_Route(call->route, call->method, &path);

    if (path.kind == REST_GROUPS_NONE)
        return REST_CALL_NO_PATH;

    if (!path.isMethodKnown)
        return REST_CALL_NO_METHOD;

    if (path.kind == REST_GROUPS_LIST)
    {
        answer->status = 200;
        RestGroups_List(CoreActor_Model(), &answer->json);
        return REST_CALL_ANSWERED;
    }

    /* legacy's getGroupAttributes: a group not known is "resource, /groups/<id>, not available" */
    if (!path.hasId || !RestGroups_Group(CoreActor_Model(), path.id, &answer->json))
    {
        RestApi_NotAvailableResource(answer, call->route);
        return REST_CALL_ANSWERED;
    }

    answer->status = 200;
    return REST_CALL_ANSWERED;
}
