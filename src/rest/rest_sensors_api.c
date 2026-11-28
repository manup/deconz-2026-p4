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

int RestSensorsApi_Get(const ApiRoute *route, const RestReads *reads, JsonWrite *out)
{
    if (route->kind == API_ROUTE_SENSORS_NEW)
    {
        RestSensors_New(reads->core->model, reads->permitLeftS > 0, reads->searchRound, reads->searchStartMs, out);
        return 1;
    }

    if (route->kind == API_ROUTE_SENSORS)
    {
        RestSensors_List(reads->core->model, reads->nowMs, reads->wallMs, out);
        return 1;
    }

    return RestSensors_Sensor(reads->core->model, Model_SensorRestId(reads->core->model, route->idText), reads->nowMs,
                              reads->wallMs, out);
}

RestCallResult RestSensorsApi_Call(const RestCall *call)
{
    return RestApi_Call(call, RestSensorsApi_Get);
}
