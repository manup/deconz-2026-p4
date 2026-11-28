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
    RuleActionRoute path;
    int isFound;

    RestApi_Route(call, &path);

    if (path.kind == RULE_ACTION_ROUTE_NONE)
        return REST_CALL_NO_PATH;

    if (!path.isMethodKnown)
        return REST_CALL_NO_METHOD;

    if (call->method != HTTP_METHOD_GET && call->method != HTTP_METHOD_HEAD)
    {
        RestApi_Write(call, &path, CoreActor_Model(), 0, CoreActor_ActionSink());
        return REST_CALL_ANSWERED;
    }

    if (path.kind == RULE_ACTION_ROUTE_GROUPS)
    {
        answer->status = 200;
        RestGroups_List(CoreActor_Model(), &answer->json);
        return REST_CALL_ANSWERED;
    }

    /* legacy's getGroupAttributes, getAllScenes and getSceneAttributes: a group or scene not
       known is "resource, <path>, not available" */
    if (path.kind == RULE_ACTION_ROUTE_SCENES)
        isFound = path.hasId && RestGroups_Scenes(CoreActor_Model(), path.id, &answer->json);
    else if (path.kind == RULE_ACTION_ROUTE_SCENE)
        isFound = path.hasId && path.hasScene &&
                  RestGroups_Scene(CoreActor_Model(), path.id, path.scene, &answer->json);
    else
        isFound = path.hasId && RestGroups_Group(CoreActor_Model(), path.id, &answer->json);

    if (!isFound)
    {
        RestApi_NotAvailableResource(answer, call->route);
        return REST_CALL_ANSWERED;
    }

    answer->status = 200;
    return REST_CALL_ANSWERED;
}
