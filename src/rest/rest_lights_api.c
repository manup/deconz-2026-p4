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
#include "device.h"
#include "rest_lights.h"
#include "rest_lights_api.h"

int RestLightsApi_Get(const ApiRoute *route, const RestReads *reads, JsonWrite *out)
{
    if (route->kind == API_ROUTE_LIGHTS)
    {
        RestLights_List(reads->core->model, out);
        return 1;
    }

    return RestLights_Light(reads->core->model, route->id, out);
}

RestCallResult RestLightsApi_Call(const RestCall *call)
{
    return RestApi_Call(call, RestLightsApi_Get);
}
