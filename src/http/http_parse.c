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
#include "http_parse.h"

typedef struct HttpCursor
{
    const char *text;
    uint32_t length;
    uint32_t at;
} HttpCursor;

/* RFC 9110 §5.6.2: tchar */
static int httpIsToken(char c)
{
    static const char extra[] = "!#$%&'*+-.^_`|~";
    uint32_t i;

    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
        return 1;

    for (i = 0; i < sizeof(extra) - 1; i++)
    {
        if (c == extra[i])
            return 1;
    }

    return 0;
}

static int httpIsSpace(char c)
{
    return c == ' ' || c == '\t';
}

/* A field value's octets: visible, white space, or obs-text; never a control. */
static int httpIsValueOctet(char c)
{
    uint8_t octet = (uint8_t)c;

    return octet == '\t' || (octet >= 0x20 && octet != 0x7f);
}

/* The next line, without its CRLF or LF; 0 when no line end has come yet. */
static int httpNextLine(HttpCursor *cursor, DcStr *line)
{
    uint32_t i;
    uint32_t end;

    for (i = cursor->at; i < cursor->length; i++)
    {
        if (cursor->text[i] != '\n')
            continue;

        end = i;

        if (end > cursor->at && cursor->text[end - 1] == '\r')
            end--;

        *line = DcStr_Make(cursor->text + cursor->at, end - cursor->at);
        cursor->at = i + 1;
        return 1;
    }

    return 0;
}

static DcStr httpTrim(DcStr text)
{
    while (text.length > 0 && httpIsSpace(text.text[0]))
    {
        text.text++;
        text.length--;
    }

    while (text.length > 0 && httpIsSpace(text.text[text.length - 1]))
        text.length--;

    return text;
}

static const char *const s_methodNames[] = { "OTHER", "GET", "HEAD", "POST", "PUT", "DELETE", "OPTIONS",
                                             "PATCH" };

HttpMethod Http_Method(DcStr text)
{
    uint32_t i;

    /* methods are case-sensitive (RFC 9110 §9.1) */
    for (i = HTTP_METHOD_GET; i < sizeof(s_methodNames) / sizeof(s_methodNames[0]); i++)
    {
        if (DcStr_EqualText(text, s_methodNames[i]))
            return (HttpMethod)i;
    }

    return HTTP_METHOD_OTHER;
}

int Http_IsGet(HttpMethod method)
{
    return method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD;
}

const char *Http_MethodName(HttpMethod method)
{
    if ((uint32_t)method >= sizeof(s_methodNames) / sizeof(s_methodNames[0]))
        return s_methodNames[HTTP_METHOD_OTHER];

    return s_methodNames[method];
}

/* The target's path and query: origin-form, absolute-form, or "*". */
static int httpTarget(HttpRequest *out)
{
    DcStr rest = out->target;
    DcStr path;
    uint32_t i;

    if (rest.length == 1 && rest.text[0] == '*')
    {
        out->path = rest;
        out->query = DcStr_Make(rest.text, 0);
        return out->method == HTTP_METHOD_OPTIONS;
    }

    if (DcStr_StartsWith(rest, DC_STR("http://")) || DcStr_StartsWith(rest, DC_STR("https://")))
    {
        i = 0;

        while (rest.text[i] != ':')
            i++;

        rest = DcStr_Make(rest.text + i + 3, rest.length - i - 3);

        for (i = 0; i < rest.length && rest.text[i] != '/' && rest.text[i] != '?'; i++)
        {
        }

        out->host = DcStr_Make(rest.text, i);
        rest = DcStr_Make(rest.text + i, rest.length - i);

        if (rest.length == 0)
            rest = DC_STR("/");
    }

    if (rest.length == 0 || (rest.text[0] != '/' && rest.text[0] != '?'))
        return 0;

    for (i = 0; i < rest.length; i++)
    {
        /* visible ASCII only: a space or a control in a target is no request */
        if ((uint8_t)rest.text[i] <= 0x20 || (uint8_t)rest.text[i] >= 0x7f)
            return 0;
    }

    path = rest;
    out->query = DcStr_Make(rest.text + rest.length, 0);

    for (i = 0; i < rest.length; i++)
    {
        if (rest.text[i] == '?')
        {
            path = DcStr_Make(rest.text, i);
            out->query = DcStr_Make(rest.text + i + 1, rest.length - i - 1);
            break;
        }
    }

    if (path.length == 0)
        path = DC_STR("/");

    out->path = path;
    return 1;
}

static HttpParse httpRequestLine(DcStr line, HttpRequest *out)
{
    DcStr rest = line;
    DcStr version;
    uint32_t i;

    if (!DcStr_Split(&rest, ' ', &out->methodText) || out->methodText.length == 0)
        return HTTP_PARSE_BAD;

    for (i = 0; i < out->methodText.length; i++)
    {
        if (!httpIsToken(out->methodText.text[i]))
            return HTTP_PARSE_BAD;
    }

    if (!DcStr_Split(&rest, ' ', &out->target) || out->target.length == 0)
        return HTTP_PARSE_BAD;

    version = rest;
    out->method = Http_Method(out->methodText);

    if (version.length != 8 || !DcStr_StartsWith(version, DC_STR("HTTP/")) || version.text[6] != '.' ||
        version.text[5] < '0' || version.text[5] > '9' || version.text[7] < '0' || version.text[7] > '9')
        return HTTP_PARSE_BAD;

    if (version.text[5] != '1')
        return HTTP_PARSE_VERSION;

    out->versionMinor = (uint8_t)(version.text[7] - '0');

    if (out->versionMinor > 1)
        out->versionMinor = 1;

    if (!httpTarget(out))
        return HTTP_PARSE_BAD;

    return HTTP_PARSE_DONE;
}

static HttpParse httpField(DcStr line, HttpRequest *out)
{
    HttpHeader *header;
    uint32_t colon;
    uint32_t i;

    /* a folded line (obs-fold) is refused, as a server may (RFC 9112 §5.2) */
    if (httpIsSpace(line.text[0]))
        return HTTP_PARSE_BAD;

    for (colon = 0; colon < line.length && line.text[colon] != ':'; colon++)
    {
        if (!httpIsToken(line.text[colon]))
            return HTTP_PARSE_BAD;
    }

    if (colon == 0 || colon == line.length)
        return HTTP_PARSE_BAD;

    for (i = colon + 1; i < line.length; i++)
    {
        if (!httpIsValueOctet(line.text[i]))
            return HTTP_PARSE_BAD;
    }

    if (out->headerCount == HTTP_HEADER_MAX)
        return HTTP_PARSE_TOO_LARGE;

    header = &out->headers[out->headerCount];
    out->headerCount++;
    header->name = DcStr_Make(line.text, colon);
    header->value = httpTrim(DcStr_Make(line.text + colon + 1, line.length - colon - 1));
    return HTTP_PARSE_DONE;
}

static int httpDigits(DcStr text, uint64_t *value)
{
    uint64_t v = 0;
    uint32_t i;

    if (text.length == 0 || text.length > 18)
        return 0;

    for (i = 0; i < text.length; i++)
    {
        if (text.text[i] < '0' || text.text[i] > '9')
            return 0;

        v = v * 10u + (uint64_t)(text.text[i] - '0');
    }

    *value = v;
    return 1;
}

/* What the fields say of the body and the connection. */
static HttpParse httpFieldsMean(HttpRequest *out)
{
    DcStr name;
    DcStr value;
    DcStr last;
    DcStr rest;
    DcStr item;
    uint64_t length;
    int hasEncoding = 0;
    int keepAlive;
    uint32_t i;

    keepAlive = out->versionMinor == 1;

    for (i = 0; i < out->headerCount; i++)
    {
        name = out->headers[i].name;
        value = out->headers[i].value;

        if (DcStr_EqualCaseless(name, DC_STR("content-length")))
        {
            if (!httpDigits(value, &length) || (out->hasContentLength && length != out->contentLength))
                return HTTP_PARSE_BAD;

            out->hasContentLength = 1;
            out->contentLength = length;
        }
        else if (DcStr_EqualCaseless(name, DC_STR("transfer-encoding")))
        {
            rest = value;
            last = DcStr_Make(value.text, 0);

            /* the codings in the order applied: chunked, when there, is the last */
            while (DcStr_Split(&rest, ',', &item))
                last = httpTrim(item);

            hasEncoding = 1;

            if (!DcStr_EqualCaseless(last, DC_STR("chunked")))
                return HTTP_PARSE_NOT_IMPLEMENTED;

            out->isChunked = 1;
        }
        else if (DcStr_EqualCaseless(name, DC_STR("host")) && out->host.length == 0)
            out->host = value;
        else if (DcStr_EqualCaseless(name, DC_STR("connection")))
        {
            if (Http_ListHas(value, DC_STR("close")))
                keepAlive = 0;
            else if (Http_ListHas(value, DC_STR("keep-alive")))
                keepAlive = 1;
        }
        else if (DcStr_EqualCaseless(name, DC_STR("expect")) && DcStr_EqualCaseless(value, DC_STR("100-continue")))
            out->expectsContinue = 1;
    }

    /* a message with both is how requests are smuggled past a proxy (RFC 9112 §6.1) */
    if (hasEncoding && out->hasContentLength)
        return HTTP_PARSE_BAD;

    /* HTTP/1.1 asks for a Host field, once (RFC 9112 §3.2) */
    if (out->versionMinor == 1 && !Http_Header(out, DC_STR("host"), &value) && out->host.length == 0)
        return HTTP_PARSE_BAD;

    out->keepAlive = keepAlive;

    if (Http_Header(out, DC_STR("upgrade"), &value) && Http_ListHas(value, DC_STR("websocket")) &&
        Http_Header(out, DC_STR("connection"), &value) && Http_ListHas(value, DC_STR("upgrade")))
        out->wantsWebSocket = 1;

    return HTTP_PARSE_DONE;
}

HttpParse Http_ParseHead(const uint8_t *data, uint32_t length, HttpRequest *out)
{
    HttpCursor cursor;
    HttpParse result;
    DcStr line;
    int hasRequestLine = 0;

    Dc_memset(out, 0, (uint32_t)sizeof(*out));
    cursor.text = (const char *)data;
    cursor.length = length;
    cursor.at = 0;

    if (cursor.length > HTTP_HEAD_MAX)
        cursor.length = HTTP_HEAD_MAX;

    while (httpNextLine(&cursor, &line))
    {
        if (!hasRequestLine)
        {
            /* empty lines before the request line are skipped (RFC 9112 §2.2) */
            if (line.length == 0)
                continue;

            result = httpRequestLine(line, out);

            if (result != HTTP_PARSE_DONE)
                return result;

            hasRequestLine = 1;
            continue;
        }

        if (line.length == 0)
        {
            out->headLength = cursor.at;
            return httpFieldsMean(out);
        }

        result = httpField(line, out);

        if (result != HTTP_PARSE_DONE)
            return result;
    }

    if (length >= HTTP_HEAD_MAX)
        return HTTP_PARSE_TOO_LARGE;

    return HTTP_PARSE_MORE;
}

int Http_Header(const HttpRequest *request, DcStr name, DcStr *value)
{
    uint32_t i;

    for (i = 0; i < request->headerCount; i++)
    {
        if (DcStr_EqualCaseless(request->headers[i].name, name))
        {
            *value = request->headers[i].value;
            return 1;
        }
    }

    return 0;
}

int Http_ListHas(DcStr list, DcStr token)
{
    DcStr rest = list;
    DcStr item;

    while (DcStr_Split(&rest, ',', &item))
    {
        if (DcStr_EqualCaseless(httpTrim(item), token))
            return 1;
    }

    return 0;
}

int Http_QueryValue(DcStr query, DcStr name, DcStr *value)
{
    DcStr rest = query;
    DcStr pair;
    DcStr key;

    while (DcStr_Split(&rest, '&', &pair))
    {
        (void)DcStr_Split(&pair, '=', &key);

        if (!DcStr_Equal(key, name))
            continue;

        *value = DcStr_Make(key.text + key.length, 0);

        if (pair.text)
            *value = pair;

        return 1;
    }

    return 0;
}
