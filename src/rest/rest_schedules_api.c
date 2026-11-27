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
    const RestRoute *route = call->route;
    int isGet = call->method == HTTP_METHOD_GET || call->method == HTTP_METHOD_HEAD;
    ScheduleFault fault;
    char text[48];
    U_SStream ss;
    uint16_t status;
    uint16_t id = 0;

    if (route->partCount == 3)
    {
        if (isGet)
        {
            answer->status = 200;
            RestSchedules_List(CoreActor_Schedules(), &answer->json);
            return REST_CALL_ANSWERED;
        }

        if (call->method != HTTP_METHOD_POST)
            return REST_CALL_NO_METHOD;

        id = CoreActor_ScheduleMake(call->body, call->bodyLength, &fault);

        if (id == 0)
        {
            RestApi_Error(answer, fault.status, fault.type, DcStr_Bounded(fault.address, sizeof(fault.address)),
                          DcStr_Bounded(fault.description, sizeof(fault.description)));
            return REST_CALL_ANSWERED;
        }

        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, id);
        answer->status = 200;
        JsonWrite_ArrayBegin(&answer->json);
        JsonWrite_ObjectBegin(&answer->json);
        JsonWrite_Key(&answer->json, DC_STR("success"));
        JsonWrite_ObjectBegin(&answer->json);
        JsonWrite_Key(&answer->json, DC_STR("id"));
        JsonWrite_String(&answer->json, DcStr_Make(text, U_sstream_pos(&ss)));
        JsonWrite_ObjectEnd(&answer->json);
        JsonWrite_ObjectEnd(&answer->json);
        JsonWrite_ArrayEnd(&answer->json);
        return REST_CALL_ANSWERED;
    }

    if (route->partCount != 4)
        return REST_CALL_NO_PATH;

    if (!isGet && call->method != HTTP_METHOD_PUT && call->method != HTTP_METHOD_PATCH &&
        call->method != HTTP_METHOD_DELETE)
        return REST_CALL_NO_METHOD;

    id = RestResource_Id(route->parts[3]);

    if (isGet && RestSchedules_Schedule(CoreActor_Schedules(), id, &answer->json))
    {
        answer->status = 200;
        return REST_CALL_ANSWERED;
    }

    if (call->method == HTTP_METHOD_DELETE && CoreActor_ScheduleDelete(id))
    {
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_str(&ss, "/schedules/");
        U_sstream_put_ulonglong(&ss, id);
        U_sstream_put_str(&ss, " deleted.");
        answer->status = 200;
        JsonWrite_ArrayBegin(&answer->json);
        JsonWrite_ObjectBegin(&answer->json);
        JsonWrite_Key(&answer->json, DC_STR("success"));
        JsonWrite_String(&answer->json, DcStr_Make(text, U_sstream_pos(&ss)));
        JsonWrite_ObjectEnd(&answer->json);
        JsonWrite_ArrayEnd(&answer->json);
        return REST_CALL_ANSWERED;
    }

    if (call->method == HTTP_METHOD_PUT || call->method == HTTP_METHOD_PATCH)
    {
        status = CoreActor_ScheduleSet(id, call->body, call->bodyLength, &answer->json);

        if (status != 0)
        {
            answer->status = status;
            return REST_CALL_ANSWERED;
        }
    }

    RestApi_NotAvailableResource(answer, route);
    return REST_CALL_ANSWERED;
}
