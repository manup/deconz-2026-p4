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
    RuleActionRoute path;
    uint32_t nowMs = (uint32_t)Pl_MonotonicMs();
    uint64_t wallMs = Pl_WallClockMs();
    uint64_t startMs;
    uint32_t round;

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

    if (path.kind == RULE_ACTION_ROUTE_SENSORS_NEW)
    {
        answer->status = 200;
        round = CoreActor_SearchRound(&startMs);
        RestSensors_New(CoreActor_Model(), CoreActor_PermitLeft() > 0, round, startMs, &answer->json);
        return REST_CALL_ANSWERED;
    }

    if (path.kind == RULE_ACTION_ROUTE_SENSORS)
    {
        answer->status = 200;
        RestSensors_List(CoreActor_Model(), nowMs, wallMs, &answer->json);
        return REST_CALL_ANSWERED;
    }

    /* legacy's getSensor: a sensor not known is "resource, /sensors/<id>, not available" */
    if (!RestSensors_Sensor(CoreActor_Model(), Model_SensorRestId(CoreActor_Model(), path.idText), nowMs, wallMs,
                            &answer->json))
    {
        RestApi_NotAvailableResource(answer, call->route);
        return REST_CALL_ANSWERED;
    }

    answer->status = 200;
    return REST_CALL_ANSWERED;
}
