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
#include "pl.h"
#include "rest_sensors.h"
#include "rest_sensors_api.h"

/* the core actor's request of a sensor's items */
static uint32_t restRequest(void *context, uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                            uint32_t count, DeviceRefusal *refusal)
{
    uint32_t refused;

    (void)context;
    return CoreActor_Request(ieee, resource, targets, count, refusal, &refused);
}

/* the core actor's set of a sensor's item by the client */
static ModelItemResult restSet(void *context, uint64_t ieee, uint32_t resource, const char *name,
                               const ModelValue *value)
{
    (void)context;
    return CoreActor_SetItem(ieee, resource, name, value);
}

/* the device layer's word on a sensor's item */
static int restIsWritten(void *context, const ModelItem *item)
{
    (void)context;
    return Device_IsItemWritten(CoreActor_Devices(), item);
}

static int restIsFromDevice(void *context, const ModelItem *item)
{
    (void)context;
    return Device_IsItemFromDevice(CoreActor_Devices(), item);
}

/* the core actor's calls of a virtual sensor */
static ModelItemResult restSetVirtual(void *context, uint16_t id, const char *name, const ModelValue *value)
{
    (void)context;
    return CoreActor_SetVirtualItem(id, name, value);
}

static ModelItemResult restNameVirtual(void *context, uint16_t id, DcStr name)
{
    (void)context;
    return CoreActor_SetVirtualName(id, name);
}

static uint16_t restAddVirtual(void *context, DcStr type, DcStr uniqueId, DcStr name, DcStr modelId,
                               DcStr manufacturer, DcStr swVersion)
{
    (void)context;
    return CoreActor_AddVirtual(type, uniqueId, name, modelId, manufacturer, swVersion);
}

static DcStatus restDeleteVirtual(void *context, uint16_t id)
{
    (void)context;
    return CoreActor_DeleteVirtual(id);
}

static DcStatus restHideSensor(void *context, uint64_t ieee, uint32_t resource)
{
    (void)context;
    return CoreActor_HideSensor(ieee, resource);
}

static DcStatus restDeleteDevice(void *context, uint64_t ieee)
{
    (void)context;
    return CoreActor_Delete(ieee);
}

static const RestSensorsWriter s_writer = { restIsWritten, restIsFromDevice, restRequest, restSet, restSetVirtual,
                                            restNameVirtual, restAddVirtual, restDeleteVirtual, restHideSensor,
                                            restDeleteDevice, 0 };

/* 1 when body is none, or an empty object: legacy's search, not a virtual sensor */
static int restIsEmptyBody(const char *body, uint32_t length)
{
    uint32_t i;
    uint32_t braces = 0;

    for (i = 0; i < length; i++)
    {
        if (body[i] == '{' || body[i] == '}')
            braces++;
        else if (body[i] != ' ' && body[i] != '\t' && body[i] != '\r' && body[i] != '\n')
            return 0;
    }

    return braces == 0 || braces == 2;
}

/* POST /sensors of no body, as legacy's searchNewSensors: joining opened for a search */
static void restSearch(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    int isOpen = CoreActor_PermitLeft() > 0;

    /* a body makes a virtual sensor, legacy's createSensor */
    if (!restIsEmptyBody(call->body, call->bodyLength))
    {
        RestSensors_Create(CoreActor_Model(), call->body, call->bodyLength, &s_writer, answer);
        return;
    }

    if (CoreActor_PermitJoin(REST_SENSORS_SEARCH_S) != DC_OK)
    {
        RestApi_Error(answer, 503, REST_ERR_NOT_CONNECTED, DC_STR("/sensors"), DC_STR("Not connected"));
        return;
    }

    RestSensors_StartSearch(isOpen, Pl_WallClockMs());
    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("success"));
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("/sensors"));
    JsonWrite_String(&answer->json, DC_STR("Searching for new devices"));
    JsonWrite_Key(&answer->json, DC_STR("/sensors/duration"));
    JsonWrite_Int(&answer->json, REST_SENSORS_SEARCH_S);
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ArrayEnd(&answer->json);
}

RestCallResult RestSensorsApi_Call(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    RestSensorsRoute path;
    uint32_t nowMs = (uint32_t)Pl_MonotonicMs();
    uint64_t wallMs = Pl_WallClockMs();

    RestSensors_Route(call->route, call->method, &path);

    if (path.kind == REST_SENSORS_NONE)
        return REST_CALL_NO_PATH;

    if (!path.isMethodKnown)
        return REST_CALL_NO_METHOD;

    if (path.kind == REST_SENSORS_LIST && call->method == HTTP_METHOD_POST)
    {
        restSearch(call);
        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_SENSORS_NEW)
    {
        answer->status = 200;
        RestSensors_New(CoreActor_Model(), CoreActor_PermitLeft() > 0, &answer->json);
        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_SENSORS_STATE)
    {
        if (!RestSensors_SetState(CoreActor_Model(), RestSensors_Id(CoreActor_Model(), path.id), call->body,
                                  call->bodyLength, &s_writer, answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_SENSORS_LIST)
    {
        answer->status = 200;
        RestSensors_List(CoreActor_Model(), nowMs, wallMs, &answer->json);
        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_SENSORS_CONFIG)
    {
        if (!RestSensors_SetConfig(CoreActor_Model(), RestSensors_Id(CoreActor_Model(), path.id),
                                   call->body, call->bodyLength, &s_writer, answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (call->method == HTTP_METHOD_DELETE)
    {
        if (!RestSensors_Delete(CoreActor_Model(), RestSensors_Id(CoreActor_Model(), path.id), call->body,
                                call->bodyLength, &s_writer, answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (call->method == HTTP_METHOD_PUT || call->method == HTTP_METHOD_PATCH)
    {
        if (!RestSensors_SetSensor(CoreActor_Model(), RestSensors_Id(CoreActor_Model(), path.id),
                                   call->body, call->bodyLength, &s_writer, answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    /* legacy's getSensor: a sensor not known is "resource, /sensors/<id>, not available" */
    if (!RestSensors_Sensor(CoreActor_Model(), RestSensors_Id(CoreActor_Model(), path.id), nowMs, wallMs,
                            &answer->json))
    {
        RestApi_NotAvailableResource(answer, call->route);
        return REST_CALL_ANSWERED;
    }

    answer->status = 200;
    return REST_CALL_ANSWERED;
}
