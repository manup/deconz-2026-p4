/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "rest_alarmsystems.h"
#include "rest_alarmsystems_api.h"

void RestAlarmSystemsApi_Get(const ApiRoute *route, const ApiStateFound *found, const RestReads *reads,
                             JsonWrite *out)
{
    if (route->kind == API_ROUTE_ALARMSYSTEMS)
        RestAlarmSystems_List(reads->state->alarm, out);
    else
        RestAlarmSystems_Write(found->alarm, out);
}

RestCallResult RestAlarmSystemsApi_Call(const RestCall *call)
{
    RestCallResult result = RestApi_Call(call, RestAlarmSystemsApi_Get);

    /* POST /alarmsystems: deCONZ v2's 501, of no body */
    if (result == REST_CALL_ANSWERED && call->answer->status == 501)
        call->answer->isEmpty = 1;

    return result;
}
