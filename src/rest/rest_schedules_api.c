/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "rest_schedules.h"
#include "rest_schedules_api.h"

void RestSchedulesApi_Get(const ApiRoute *route, const RuleActionObject *found, const RestReads *reads,
                          JsonWrite *out)
{
    if (route->kind == API_ROUTE_SCHEDULES)
        RestSchedules_List(reads->core->schedules, out);
    else
        RestSchedules_Write(reads->core->schedules, found->schedule, out);
}

RestCallResult RestSchedulesApi_Call(const RestCall *call)
{
    return RestApi_Call(call, RestSchedulesApi_Get);
}
