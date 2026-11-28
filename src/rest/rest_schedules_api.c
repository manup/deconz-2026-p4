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
#include "rest_resource_json.h"
#include "rest_schedules.h"
#include "rest_schedules_api.h"
#include "u_sstream_ex.h"

static int restSchedulesGet(const ApiRoute *route, const RuleActionInputs *in, JsonWrite *out)
{
    if (route->kind == API_ROUTE_SCHEDULES)
    {
        RestSchedules_List(in->schedules, out);
        return 1;
    }

    return RestSchedules_Schedule(in->schedules, route->id, out);
}

RestCallResult RestSchedulesApi_Call(const RestCall *call)
{
    return RestApi_Call(call, CoreActor_ActionInputs(), restSchedulesGet);
}
