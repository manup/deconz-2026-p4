/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_digest.h"
#include "u_sstream_ex.h"
#include "rest_api.h"

void RestApi_ErrorEntry(JsonWrite *out, uint32_t type, DcStr address, DcStr description)
{
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("error"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("address"));
    JsonWrite_String(out, address);
    JsonWrite_Key(out, DC_STR("description"));
    JsonWrite_String(out, description);
    JsonWrite_Key(out, DC_STR("type"));
    JsonWrite_UInt(out, type);
    JsonWrite_ObjectEnd(out);
    JsonWrite_ObjectEnd(out);
}

void RestApi_Error(RestAnswer *answer, uint16_t status, uint32_t type, DcStr address, DcStr description)
{
    answer->status = status;
    JsonWrite_ArrayBegin(&answer->json);
    RestApi_ErrorEntry(&answer->json, type, address, description);
    JsonWrite_ArrayEnd(&answer->json);
}

void RestApi_NotAvailableResource(RestAnswer *answer, const RestRoute *route)
{
    char text[HTTP_MSG_PATH_MAX + 64];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "resource, ");
    U_sstream_put_strn(&ss, route->path.address.text, route->path.address.length);
    U_sstream_put_str(&ss, ", not available");
    RestApi_Error(answer, 404, REST_ERR_RESOURCE_NOT_AVAILABLE, route->path.address,
                  DcStr_Make(text, U_sstream_pos(&ss)));
}

void RestApi_NotAvailable(RestAnswer *answer, const RestRoute *route, HttpMethod method, RestCallResult result)
{
    char text[HTTP_MSG_PATH_MAX + 64];
    U_SStream ss;

    if (method == HTTP_METHOD_GET && result == REST_CALL_NO_PATH)
    {
        RestApi_NotAvailableResource(answer, route);
        return;
    }

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "method, ");

    U_sstream_put_str(&ss, Http_MethodName(method));

    U_sstream_put_str(&ss, ", not available for resource, ");
    U_sstream_put_strn(&ss, route->path.address.text, route->path.address.length);
    RestApi_Error(answer, 404, REST_ERR_METHOD_NOT_AVAILABLE, route->path.address,
                  DcStr_Make(text, U_sstream_pos(&ss)));
}

void RestApi_SuccessId(RestAnswer *answer, uint32_t id)
{
    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    RestApi_SuccessBegin(&answer->json, DC_STR("id"));
    JsonWrite_UInt(&answer->json, id);
    RestApi_SuccessEnd(&answer->json);
    JsonWrite_ArrayEnd(&answer->json);
}

void RestApi_SuccessBegin(JsonWrite *out, DcStr address)
{
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("success"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, address);
}

void RestApi_SuccessEnd(JsonWrite *out)
{
    JsonWrite_ObjectEnd(out);
    JsonWrite_ObjectEnd(out);
}

void RestApi_Etag(DcStr json, char out[REST_API_ETAG_LENGTH + 1])
{
    DcFnv1a_Hex(json.text, json.length, out);
}

/* a success's value as JSON: the one it refers to, or its own text */
static DcStr restApiAnswerValue(const RuleActionAnswer *entry)
{
    if (entry->value.text)
        return entry->value;

    return DcStr_Bounded(entry->text, sizeof(entry->text));
}

void RestApi_WriteAnswers(RestAnswer *answer, const RuleActionWrite *write)
{
    const RuleActionAnswer *entry;
    uint32_t i;

    answer->status = write->status;
    JsonWrite_ArrayBegin(&answer->json);

    for (i = 0; i < write->answerCount; i++)
    {
        entry = &write->answers[i];

        /* legacy's empty entry, and its success of none */
        if (entry->kind == RULE_ACTION_ANSWER_NONE_TAKEN || entry->kind == RULE_ACTION_ANSWER_NONE_SET)
        {
            JsonWrite_ObjectBegin(&answer->json);

            if (entry->kind == RULE_ACTION_ANSWER_NONE_SET)
            {
                JsonWrite_Key(&answer->json, DC_STR("success"));
                JsonWrite_ObjectBegin(&answer->json);
                JsonWrite_ObjectEnd(&answer->json);
            }

            JsonWrite_ObjectEnd(&answer->json);
            continue;
        }

        if (entry->kind == RULE_ACTION_ANSWER_ERROR)
        {
            RestApi_ErrorEntry(&answer->json, entry->type, DcStr_Bounded(entry->address, sizeof(entry->address)),
                               DcStr_Bounded(entry->text, sizeof(entry->text)));
            continue;
        }

        JsonWrite_ObjectBegin(&answer->json);
        JsonWrite_Key(&answer->json, DC_STR("success"));

        if (entry->address[0] == '\0')
        {
            JsonWrite_Raw(&answer->json, restApiAnswerValue(entry));
            JsonWrite_ObjectEnd(&answer->json);
            continue;
        }

        JsonWrite_ObjectBegin(&answer->json);
        JsonWrite_Key(&answer->json, DcStr_Bounded(entry->address, sizeof(entry->address)));
        JsonWrite_Raw(&answer->json, restApiAnswerValue(entry));

        /* the successes legacy writes into this one */
        for (; i + 1 < write->answerCount && write->answers[i + 1].kind == RULE_ACTION_ANSWER_ALSO; i++)
        {
            JsonWrite_Key(&answer->json, DcStr_Bounded(write->answers[i + 1].address, sizeof(entry->address)));
            JsonWrite_Raw(&answer->json, restApiAnswerValue(&write->answers[i + 1]));
        }

        JsonWrite_ObjectEnd(&answer->json);
        JsonWrite_ObjectEnd(&answer->json);
    }

    JsonWrite_ArrayEnd(&answer->json);
}

RestCallResult RestApi_Call(const RestCall *call, const RuleActionInputs *in, RestApiGet get)
{
    ApiRoute route;

    ApiRoute_Of(&call->route->path, call->method, &route);

    if (route.kind == API_ROUTE_NONE)
        return REST_CALL_NO_PATH;

    if (!route.isMethodKnown)
        return REST_CALL_NO_METHOD;

    if (call->method != HTTP_METHOD_GET && call->method != HTTP_METHOD_HEAD)
    {
        if (RuleAction_Write(call->write, in, &route, call->method, call->route->path.key,
                             DcStr_Make(call->body, call->bodyLength)))
            RestApi_WriteAnswers(call->answer, call->write);
        else
            RestApi_NotAvailableResource(call->answer, call->route);

        return REST_CALL_ANSWERED;
    }

    if (!RuleAction_IsThere(in, &route) || !get(&route, in, &call->answer->json))
    {
        RestApi_NotAvailableResource(call->answer, call->route);
        return REST_CALL_ANSWERED;
    }

    call->answer->status = 200;
    return REST_CALL_ANSWERED;
}
