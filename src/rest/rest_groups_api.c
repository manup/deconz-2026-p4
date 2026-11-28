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

    if (path.kind == REST_GROUPS_SCENES && call->method == HTTP_METHOD_POST)
    {
        if (!path.hasId ||
            !RestGroups_SceneCreate(call->write, CoreActor_Model(), path.id, call->body, call->bodyLength,
                                    CoreActor_ActionSink(), answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_GROUPS_SCENES)
    {
        if (!path.hasId || !RestGroups_Scenes(CoreActor_Model(), path.id, &answer->json))
        {
            RestApi_NotAvailableResource(answer, call->route);
            return REST_CALL_ANSWERED;
        }

        answer->status = 200;
        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_GROUPS_SCENE && (call->method == HTTP_METHOD_GET || call->method == HTTP_METHOD_HEAD))
    {
        if (!path.hasId || !path.hasScene || !RestGroups_Scene(CoreActor_Model(), path.id, path.scene, &answer->json))
        {
            RestApi_NotAvailableResource(answer, call->route);
            return REST_CALL_ANSWERED;
        }

        answer->status = 200;
        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_GROUPS_SCENE || path.kind == REST_GROUPS_SCENE_STORE || path.kind == REST_GROUPS_SCENE_RECALL)
    {
        if (!path.hasId || !RestGroups_SceneSet(call->write, CoreActor_Model(), &path, call->method, call->body,
                                                call->bodyLength, CoreActor_ActionSink(), answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_GROUPS_ACTION)
    {
        if (!path.hasId ||
            !RestGroups_Act(call->write, CoreActor_Model(), path.id, call->body, call->bodyLength,
                            CoreActor_ActionSink(), answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_GROUPS_LIST && call->method == HTTP_METHOD_POST)
    {
        RestGroups_Create(call->write, CoreActor_Model(), call->body, call->bodyLength, CoreActor_ActionSink(), answer);
        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_GROUPS_GROUP && call->method == HTTP_METHOD_DELETE)
    {
        if (!path.hasId || !RestGroups_Delete(call->write, CoreActor_Model(), path.id, CoreActor_ActionSink(), answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_GROUPS_GROUP && (call->method == HTTP_METHOD_PUT || call->method == HTTP_METHOD_PATCH))
    {
        if (!path.hasId ||
            !RestGroups_Set(call->write, CoreActor_Model(), path.id, call->body, call->bodyLength,
                            CoreActor_ActionSink(), answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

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
