/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "rest_lights.h"
#include "rest_lights_api.h"

void RestLightsApi_Get(const ApiRoute *route, const RuleActionFound *found, const RestReads *reads, JsonWrite *out)
{
    if (route->kind == API_ROUTE_LIGHTS)
        RestLights_List(reads->core->model, out);
    else
        RestLights_Write(reads->core->model, found->id, &found->restObject, out);
}

RestCallResult RestLightsApi_Call(const RestCall *call)
{
    return RestApi_Call(call, RestLightsApi_Get);
}
