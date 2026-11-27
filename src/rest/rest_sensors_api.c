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

static const RestSensorsWriter s_writer = { restIsWritten, restIsFromDevice, restRequest, restSet, 0 };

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
