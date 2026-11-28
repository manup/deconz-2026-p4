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

RestCallResult RestSensorsApi_Call(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    RestSensorsRoute path;
    uint32_t nowMs = (uint32_t)Pl_MonotonicMs();
    uint64_t wallMs = Pl_WallClockMs();
    uint64_t startMs;
    uint32_t round;

    RestSensors_Route(call->route, call->method, &path);

    if (path.kind == REST_SENSORS_NONE)
        return REST_CALL_NO_PATH;

    if (!path.isMethodKnown)
        return REST_CALL_NO_METHOD;

    if (path.kind == REST_SENSORS_LIST && call->method == HTTP_METHOD_POST)
    {
        RestSensors_Create(call->write, CoreActor_Model(), call->body, call->bodyLength, CoreActor_ActionSink(),
                           answer);
        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_SENSORS_NEW)
    {
        answer->status = 200;
        round = CoreActor_SearchRound(&startMs);
        RestSensors_New(CoreActor_Model(), CoreActor_PermitLeft() > 0, round, startMs, &answer->json);
        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_SENSORS_STATE)
    {
        if (!RestSensors_SetState(call->write, CoreActor_Model(), Model_SensorRestId(CoreActor_Model(), path.id),
                                  call->body, call->bodyLength, CoreActor_ActionSink(), answer))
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
        if (!RestSensors_SetConfig(call->write, CoreActor_Model(), Model_SensorRestId(CoreActor_Model(), path.id),
                                   call->body, call->bodyLength, CoreActor_ActionSink(), answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (call->method == HTTP_METHOD_DELETE)
    {
        if (!RestSensors_Delete(call->write, CoreActor_Model(), Model_SensorRestId(CoreActor_Model(), path.id),
                                call->body, call->bodyLength, CoreActor_ActionSink(), answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (call->method == HTTP_METHOD_PUT || call->method == HTTP_METHOD_PATCH)
    {
        if (!RestSensors_SetSensor(call->write, CoreActor_Model(), Model_SensorRestId(CoreActor_Model(), path.id),
                                   call->body, call->bodyLength, CoreActor_ActionSink(), answer))
            RestApi_NotAvailableResource(answer, call->route);

        return REST_CALL_ANSWERED;
    }

    /* legacy's getSensor: a sensor not known is "resource, /sensors/<id>, not available" */
    if (!RestSensors_Sensor(CoreActor_Model(), Model_SensorRestId(CoreActor_Model(), path.id), nowMs, wallMs,
                            &answer->json))
    {
        RestApi_NotAvailableResource(answer, call->route);
        return REST_CALL_ANSWERED;
    }

    answer->status = 200;
    return REST_CALL_ANSWERED;
}
