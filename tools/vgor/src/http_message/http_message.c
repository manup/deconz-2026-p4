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
#include "http_message.h"

/* Text a header's value or a request line may hold: printable ASCII, no space where a token
   is meant. */
static int httpIsToken(DcStr text)
{
    uint32_t i;

    if (text.length == 0)
        return 0;

    for (i = 0; i < text.length; i++)
    {
        if ((uint8_t)text.text[i] <= 0x20 || (uint8_t)text.text[i] >= 0x7F)
            return 0;
    }

    return 1;
}

DcStatus HttpMessage_WriteRequest(const HttpMessageRequest *request, char *out, uint32_t cap, uint32_t *length)
{
    U_SStream ss;

    if (!httpIsToken(request->host) || !httpIsToken(request->path))
        return DC_ERR_INVALID;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, request->method);
    U_sstream_put_char(&ss, ' ');
    U_sstream_put_strn(&ss, request->path.text, request->path.length);
    U_sstream_put_str(&ss, " HTTP/1.1\r\nHost: ");
    U_sstream_put_strn(&ss, request->host.text, request->host.length);
    U_sstream_put_str(&ss, "\r\nConnection: close\r\n");

    if (request->hasBody)
    {
        U_sstream_put_str(&ss, "Content-Type: application/octet-stream\r\nContent-Length: ");
        U_sstream_put_ulonglong(&ss, request->contentLength);
        U_sstream_put_str(&ss, "\r\n");
    }

    if (request->hasBody && request->expectsContinue)
        U_sstream_put_str(&ss, "Expect: 100-continue\r\n");

    U_sstream_put_str(&ss, "\r\n");

    if (ss.status != U_SSTREAM_OK || U_sstream_pos(&ss) >= cap)
        return DC_ERR_NO_SPACE;

    *length = U_sstream_pos(&ss);
    return DC_OK;
}

/* Where the head's blank line ends, past its \r\n\r\n; 0 when it has not come. */
static uint32_t httpHeadEnd(const uint8_t *octets, uint32_t length)
{
    uint32_t i;

    for (i = 3; i < length; i++)
    {
        if (octets[i - 3] == '\r' && octets[i - 2] == '\n' && octets[i - 1] == '\r' && octets[i] == '\n')
            return i + 1;
    }

    return 0;
}

static int httpDigits(DcStr text, uint32_t *value)
{
    uint64_t number = 0;
    uint32_t i;

    if (text.length == 0 || text.length > 10)
        return 0;

    for (i = 0; i < text.length; i++)
    {
        if (text.text[i] < '0' || text.text[i] > '9')
            return 0;

        number = number * 10 + (uint64_t)(text.text[i] - '0');
    }

    if (number > 0xFFFFFFFFu)
        return 0;

    *value = (uint32_t)number;
    return 1;
}

/* The head's next line, its \r\n taken off: 0 when none is left or it ends otherwise. */
static int httpNextLine(DcStr *rest, DcStr *line)
{
    if (!DcStr_Split(rest, '\n', line) || line->length == 0 || line->text[line->length - 1] != '\r')
        return 0;

    line->length--;
    return 1;
}

/* "HTTP/1.x SSS reason": the status and its reason. */
static int httpStatusLine(DcStr line, HttpMessageAnswer *answer)
{
    uint32_t status;

    if (line.length < 12 || !DcStr_StartsWith(line, DC_STR("HTTP/1.")) || line.text[8] != ' ')
        return 0;

    if (!httpDigits(DcStr_Make(line.text + 9, 3), &status) || status < 100 || status > 599)
        return 0;

    if (line.length > 12 && line.text[12] != ' ')
        return 0;

    answer->status = (uint16_t)status;
    answer->reason = DcStr_Make(0, 0);

    if (line.length > 13)
        answer->reason = DcStr_Make(line.text + 13, line.length - 13);

    return 1;
}

/* A header line, "Name: value": the length, the tag and a chunked coding noted. */
static DcStatus httpHeader(DcStr line, HttpMessageAnswer *answer)
{
    DcStr value = line;
    DcStr name;

    if (!DcStr_Split(&value, ':', &name) || value.text == 0 || !httpIsToken(name))
        return DC_ERR_INVALID;

    value = DcStr_Trimmed(value);

    if (DcStr_EqualCaseless(name, DC_STR("content-length")))
    {
        if (!httpDigits(value, &answer->contentLength))
            return DC_ERR_INVALID;

        answer->hasLength = 1;
    }
    else if (DcStr_EqualCaseless(name, DC_STR("etag")))
    {
        answer->etag = value;
    }
    else if (DcStr_EqualCaseless(name, DC_STR("transfer-encoding")) && !DcStr_EqualCaseless(value, DC_STR("identity")))
    {
        return DC_ERR_INVALID;
    }

    return DC_OK;
}

DcStatus HttpMessage_ParseAnswer(const uint8_t *octets, uint32_t length, int isClosed, HttpMessageAnswer *answer)
{
    uint32_t headEnd = httpHeadEnd(octets, length);
    DcStr rest;
    DcStr line;
    DcStatus status;

    Dc_memset(answer, 0, sizeof(*answer));

    if (headEnd == 0)
    {
        if (isClosed || length > HTTP_MESSAGE_HEAD_MAX)
            return DC_ERR_INVALID;

        return DC_ERR_WOULD_BLOCK;
    }

    if (headEnd > HTTP_MESSAGE_HEAD_MAX)
        return DC_ERR_INVALID;

    rest = DcStr_Make((const char *)octets, headEnd);

    if (!httpNextLine(&rest, &line) || !httpStatusLine(line, answer))
        return DC_ERR_INVALID;

    while (httpNextLine(&rest, &line) && line.length > 0)
    {
        status = httpHeader(line, answer);

        if (status != DC_OK)
            return status;
    }

    answer->length = headEnd;

    if (answer->status < 200 || answer->status == 204 || answer->status == 304)
        return DC_OK;

    if (answer->hasLength)
    {
        if ((uint64_t)headEnd + answer->contentLength > length)
        {
            if (isClosed)
                return DC_ERR_INVALID;

            return DC_ERR_WOULD_BLOCK;
        }

        answer->body = DcStr_Make((const char *)octets + headEnd, answer->contentLength);
        answer->length = headEnd + answer->contentLength;
        return DC_OK;
    }

    if (!isClosed)
        return DC_ERR_WOULD_BLOCK;

    answer->body = DcStr_Make((const char *)octets + headEnd, length - headEnd);
    answer->length = length;
    return DC_OK;
}
