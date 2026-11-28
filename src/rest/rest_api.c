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
    U_sstream_put_strn(&ss, route->resource.text, route->resource.length);
    U_sstream_put_str(&ss, ", not available");
    RestApi_Error(answer, 404, REST_ERR_RESOURCE_NOT_AVAILABLE, route->resource, DcStr_Make(text, U_sstream_pos(&ss)));
}

void RestApi_NotAvailable(RestAnswer *answer, const RestRoute *route, HttpMethod method, RestCallResult result)
{
    static const char *const methods[] = { "OTHER", "GET", "HEAD", "POST", "PUT", "DELETE", "OPTIONS", "PATCH" };
    char text[HTTP_MSG_PATH_MAX + 64];
    U_SStream ss;

    if (method == HTTP_METHOD_GET && result == REST_CALL_NO_PATH)
    {
        RestApi_NotAvailableResource(answer, route);
        return;
    }

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "method, ");

    if ((uint32_t)method < sizeof(methods) / sizeof(methods[0]))
        U_sstream_put_str(&ss, methods[method]);

    U_sstream_put_str(&ss, ", not available for resource, ");
    U_sstream_put_strn(&ss, route->resource.text, route->resource.length);
    RestApi_Error(answer, 404, REST_ERR_METHOD_NOT_AVAILABLE, route->resource, DcStr_Make(text, U_sstream_pos(&ss)));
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

void RestApi_ErrorOf(RestAnswer *answer, uint16_t status, uint32_t type, DcStr address, const char *a, const char *b,
                     const char *c, const char *d)
{
    char text[160];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, a);
    U_sstream_put_str(&ss, b);
    U_sstream_put_str(&ss, c);
    U_sstream_put_str(&ss, d);
    RestApi_Error(answer, status, type, address, DcStr_Make(text, U_sstream_pos(&ss)));
}

void RestApi_SuccessIdText(RestAnswer *answer, uint32_t id)
{
    char text[12];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, id);
    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    RestApi_SuccessBegin(&answer->json, DC_STR("id"));
    JsonWrite_String(&answer->json, DcStr_Make(text, U_sstream_pos(&ss)));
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

void RestApi_SuccessRaw(JsonWrite *out, DcStr address, DcStr raw)
{
    RestApi_SuccessBegin(out, address);
    JsonWrite_Raw(out, raw);
    RestApi_SuccessEnd(out);
}

void RestApi_Etag(DcStr json, char out[REST_API_ETAG_LENGTH + 1])
{
    DcFnv1a_Hex(json.text, json.length, out);
}

static RuleActionWrite s_write;

RuleActionWrite *RestApi_Write(void)
{
    return &s_write;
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

        if (entry->isRaw)
        {
            JsonWrite_Raw(&answer->json, DcStr_Bounded(entry->text, sizeof(entry->text)));
            continue;
        }

        if (entry->isError)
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
        for (; i + 1 < write->answerCount && write->answers[i + 1].isJoined; i++)
        {
            JsonWrite_Key(&answer->json, DcStr_Bounded(write->answers[i + 1].address, sizeof(entry->address)));
            JsonWrite_Raw(&answer->json, restApiAnswerValue(&write->answers[i + 1]));
        }

        JsonWrite_ObjectEnd(&answer->json);
        JsonWrite_ObjectEnd(&answer->json);
    }

    JsonWrite_ArrayEnd(&answer->json);
}
