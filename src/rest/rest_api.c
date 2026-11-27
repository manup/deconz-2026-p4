/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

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
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("success"));
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("id"));
    JsonWrite_UInt(&answer->json, id);
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ArrayEnd(&answer->json);
}
