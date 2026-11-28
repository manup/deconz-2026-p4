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

/* GET /sensors, /sensors/new and /sensors/<id>, by the clocks of now */
static int restSensorsGet(const ApiRoute *route, const RuleActionInputs *in, JsonWrite *out)
{
    uint32_t nowMs = (uint32_t)Pl_MonotonicMs();
    uint64_t wallMs = Pl_WallClockMs();
    uint64_t startMs;
    uint32_t round;

    if (route->kind == API_ROUTE_SENSORS_NEW)
    {
        round = CoreActor_SearchRound(&startMs);
        RestSensors_New(in->model, CoreActor_PermitLeft() > 0, round, startMs, out);
        return 1;
    }

    if (route->kind == API_ROUTE_SENSORS)
    {
        RestSensors_List(in->model, nowMs, wallMs, out);
        return 1;
    }

    return RestSensors_Sensor(in->model, Model_SensorRestId(in->model, route->idText), nowMs, wallMs, out);
}

RestCallResult RestSensorsApi_Call(const RestCall *call)
{
    return RestApi_Call(call, CoreActor_ActionInputs(), restSensorsGet);
}
