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
#include "http_answer.h"

void HttpAnswer_Init(HttpAnswer *answer, uint16_t status, int keepAlive)
{
    Dc_memset(answer, 0, (uint32_t)sizeof(*answer));
    answer->status = status;
    answer->keepAlive = keepAlive;
}

DcStr Http_Reason(uint16_t status)
{
    static const struct
    {
        uint16_t status;
        const char *reason;
    } reasons[] = {
        {100, "Continue"},
        {101, "Switching Protocols"},
        {200, "OK"},
        {204, "No Content"},
        {304, "Not Modified"},
        {400, "Bad Request"},
        {403, "Forbidden"},
        {404, "Not Found"},
        {405, "Method Not Allowed"},
        {408, "Request Timeout"},
        {413, "Content Too Large"},
        {414, "URI Too Long"},
        {426, "Upgrade Required"},
        {431, "Request Header Fields Too Large"},
        {500, "Internal Server Error"},
        {501, "Not Implemented"},
        {503, "Service Unavailable"},
        {504, "Gateway Timeout"},
        {505, "HTTP Version Not Supported"},
    };
    uint32_t i;

    for (i = 0; i < sizeof(reasons) / sizeof(reasons[0]); i++)
    {
        if (reasons[i].status == status)
            return DcStr_Bounded(reasons[i].reason, 64);
    }

    return DC_STR("Unknown");
}

static void httpPutField(U_SStream *ss, DcStr name, DcStr value)
{
    U_sstream_put_strn(ss, name.text, name.length);
    U_sstream_put_strn(ss, ": ", 2);
    U_sstream_put_strn(ss, value.text, value.length);
    U_sstream_put_strn(ss, "\r\n", 2);
}

DcStatus Http_WriteHead(U_SStream *ss, const HttpAnswer *answer)
{
    DcStr reason = Http_Reason(answer->status);
    int hasBody;
    uint32_t i;

    hasBody = answer->status >= 200 && answer->status != 204 && answer->status != 304;

    U_sstream_put_strn(ss, "HTTP/1.1 ", 9);
    U_sstream_put_ulonglong(ss, answer->status);
    U_sstream_put_char(ss, ' ');
    U_sstream_put_strn(ss, reason.text, reason.length);
    U_sstream_put_strn(ss, "\r\n", 2);

    if (answer->contentType.length > 0)
        httpPutField(ss, DC_STR("Content-Type"), answer->contentType);

    if (hasBody)
    {
        U_sstream_put_strn(ss, "Content-Length: ", 16);
        U_sstream_put_ulonglong(ss, answer->contentLength);
        U_sstream_put_strn(ss, "\r\n", 2);
    }

    if (answer->etag.length > 0)
        httpPutField(ss, DC_STR("ETag"), answer->etag);

    if (answer->cacheControl.length > 0)
        httpPutField(ss, DC_STR("Cache-Control"), answer->cacheControl);

    for (i = 0; i < answer->fieldCount && i < HTTP_ANSWER_FIELD_MAX; i++)
        httpPutField(ss, answer->fields[i].name, answer->fields[i].value);

    if (answer->status >= 200)
    {
        if (answer->keepAlive)
            httpPutField(ss, DC_STR("Connection"), DC_STR("keep-alive"));
        else
            httpPutField(ss, DC_STR("Connection"), DC_STR("close"));
    }

    U_sstream_put_strn(ss, "\r\n", 2);

    if (ss->status != U_SSTREAM_OK)
        return DC_ERR_NO_SPACE;

    return DC_OK;
}
