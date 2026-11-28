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

RestCallResult RestSchedulesApi_Call(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    RuleActionRoute path;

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

    if (path.kind == RULE_ACTION_ROUTE_SCHEDULES)
    {
        answer->status = 200;
        RestSchedules_List(CoreActor_Schedules(), &answer->json);
        return REST_CALL_ANSWERED;
    }

    if (!path.hasId || !RestSchedules_Schedule(CoreActor_Schedules(), path.id, &answer->json))
    {
        RestApi_NotAvailableResource(answer, call->route);
        return REST_CALL_ANSWERED;
    }

    answer->status = 200;
    return REST_CALL_ANSWERED;
}
