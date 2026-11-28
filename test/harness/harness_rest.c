/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "u_sstream_ex.h"
#include "harness_rest.h"

RestCallResult HarnessRest_Call(HarnessRest *rest, HttpMethod method, const char *path, const char *body,
                                uint32_t length)
{
    char full[HTTP_MSG_PATH_MAX];
    RestRoute route;
    RestCall call;
    U_SStream ss;

    Dc_memset(&rest->answer, 0, sizeof(rest->answer));
    JsonWrite_Init(&rest->answer.json, rest->json, sizeof(rest->json));
    U_sstream_init(&ss, full, sizeof(full));
    U_sstream_put_str(&ss, "/api/KEY");
    U_sstream_put_str(&ss, path);
    RestRoute_Parse(DcStr_Make(full, U_sstream_pos(&ss)), method, &route);
    Dc_memset(&call, 0, sizeof(call));
    call.route = &route;
    call.method = method;
    call.body = DcStr_Make(body, length);
    call.answer = &rest->answer;
    call.write = rest->write;
    call.in = rest->in;
    call.reads = rest->reads;
    rest->result = RestApi_Call(&call, rest->get);
    return rest->result;
}

int HarnessRest_Is(HarnessRest *rest, uint16_t status, const char *expected)
{
    DcStr text;

    return rest->result == REST_CALL_ANSWERED && rest->answer.status == status &&
           JsonWrite_Finish(&rest->answer.json, &text) == DC_OK && (!expected || DcStr_EqualText(text, expected));
}

int HarnessRest_Answers(HarnessRest *rest, HttpMethod method, const char *path, const char *body, uint16_t status,
                        const char *expected)
{
    (void)HarnessRest_Call(rest, method, path, body, Dc_strnlen(body, HARNESS_REST_JSON_MAX));
    return HarnessRest_Is(rest, status, expected);
}

int HarnessRest_CallOne(HarnessRest *rest, HttpMethod method, const char *resource, uint32_t id, const char *body,
                        uint32_t length)
{
    char path[64];
    U_SStream ss;

    U_sstream_init(&ss, path, sizeof(path));
    U_sstream_put_str(&ss, "/");
    U_sstream_put_str(&ss, resource);
    U_sstream_put_str(&ss, "/");
    U_sstream_put_ulonglong(&ss, id);
    path[U_sstream_pos(&ss)] = '\0';
    (void)HarnessRest_Call(rest, method, path, body, length);
    return rest->result == REST_CALL_ANSWERED && rest->answer.status != 404;
}

void HarnessRest_NoGet(const ApiRoute *route, const RuleActionObject *found, const RestReads *reads, JsonWrite *out)
{
    (void)route;
    (void)found;
    (void)reads;
    (void)out;
}
