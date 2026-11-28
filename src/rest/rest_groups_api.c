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

/* the core actor's calls of a group */
static uint16_t restMake(void *context, DcStr name, DcStr type, DcStr className, DcStr uniqueId)
{
    (void)context;
    return CoreActor_MakeGroup(name, type, className, uniqueId);
}

static int restSetText(void *context, uint16_t address, ModelGroupField field, DcStr text)
{
    (void)context;
    return CoreActor_SetGroupText(address, field, text);
}

static int restSetHidden(void *context, uint16_t address, int isHidden)
{
    (void)context;
    return CoreActor_SetGroupHidden(address, isHidden);
}

static int restAddLight(void *context, uint16_t lightId, uint16_t address)
{
    (void)context;
    return CoreActor_GroupAddLight(lightId, address);
}

static int restRemoveLight(void *context, uint16_t lightId, uint16_t address)
{
    (void)context;
    return CoreActor_GroupRemoveLight(lightId, address);
}

static DcStatus restRemove(void *context, uint16_t address)
{
    (void)context;
    return CoreActor_DeleteGroup(address);
}

static DeviceRefusal restAct(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                             uint32_t transitionMs, const ModelGroupAction *action)
{
    (void)context;
    return CoreActor_GroupAction(address, commands, count, transitionMs, action);
}

static uint8_t restSceneMake(void *context, uint16_t address, uint8_t id, DcStr name)
{
    (void)context;
    return CoreActor_SceneMake(address, id, name);
}

static int restSceneStore(void *context, uint16_t address, uint8_t id, int hasTt, uint16_t tt)
{
    (void)context;
    return CoreActor_SceneStore(address, id, hasTt, tt);
}

static int restSceneRecall(void *context, uint16_t address, uint8_t id)
{
    (void)context;
    return CoreActor_SceneRecall(address, id);
}

static int restSceneName(void *context, uint16_t address, uint8_t id, DcStr name)
{
    (void)context;
    return CoreActor_SceneName(address, id, name);
}

static int restSceneDelete(void *context, uint16_t address, uint8_t id)
{
    (void)context;
    return CoreActor_SceneDelete(address, id);
}

static const RestGroupsWriter s_writer = { restMake, restSetText, restSetHidden, restAddLight, restRemoveLight,
                                           restRemove, restAct, restSceneMake, restSceneStore, restSceneRecall,
                                           restSceneName, restSceneDelete, 0 };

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
            !RestGroups_SceneCreate(CoreActor_Model(), path.id, call->body, call->bodyLength, &s_writer, answer))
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
        if (!path.hasId || !RestGroups_SceneSet(CoreActor_Model(), &path, call->method, call->body, call->bodyLength,
                                                &s_writer, answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_GROUPS_ACTION)
    {
        if (!path.hasId ||
            !RestGroups_Act(CoreActor_Model(), path.id, call->body, call->bodyLength, CoreActor_ActionSink(), answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_GROUPS_LIST && call->method == HTTP_METHOD_POST)
    {
        RestGroups_Create(CoreActor_Model(), call->body, call->bodyLength, &s_writer, answer);
        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_GROUPS_GROUP && call->method == HTTP_METHOD_DELETE)
    {
        if (!path.hasId || !RestGroups_Delete(CoreActor_Model(), path.id, &s_writer, answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_GROUPS_GROUP && (call->method == HTTP_METHOD_PUT || call->method == HTTP_METHOD_PATCH))
    {
        if (!path.hasId ||
            !RestGroups_Set(CoreActor_Model(), path.id, call->body, call->bodyLength, &s_writer, answer))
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
