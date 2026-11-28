/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "rest_sensors.h"
#include "rest_sensors_api.h"

void RestSensorsApi_Get(const ApiRoute *route, const RuleActionFound *found, const RestReads *reads, JsonWrite *out)
{
    const Model *model = reads->core->model;

    if (route->kind == API_ROUTE_SENSORS_NEW)
        RestSensors_New(model, reads->permitLeftS > 0, reads->searchRound, reads->searchStartMs, out);
    else if (route->kind == API_ROUTE_SENSORS)
        RestSensors_List(model, reads->nowMs, reads->wallMs, out);
    else
        RestSensors_Write(model, found->id, &found->restObject, reads->nowMs, reads->wallMs, out);
}

RestCallResult RestSensorsApi_Call(const RestCall *call)
{
    return RestApi_Call(call, RestSensorsApi_Get);
}
