/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The request head's reader and the answer head's writer (src/http/http_parse.h,
   http_answer.h): what RFC 9112 asks of a server, each refusal with its status. */

#include <string.h>
#include "harness.h"
#include "dc_mem.h"
#include "http_parse.h"
#include "http_answer.h"

static HttpRequest s_request;

static HttpParse testParse(const char *text)
{
    return Http_ParseHead((const uint8_t *)text, (uint32_t)strlen(text), &s_request);
}

static int testIs(DcStr view, const char *text)
{
    return DcStr_Equal(view, DcStr_Make(text, (uint32_t)strlen(text)));
}

static void testRequestLine(void)
{
    const char *get = "GET /stats?x=1 HTTP/1.1\r\nHost: p4:3700\r\nAccept: */*\r\n\r\nnext";

    CHECK(testParse(get) == HTTP_PARSE_DONE, "a GET");
    CHECK(s_request.method == HTTP_METHOD_GET && testIs(s_request.methodText, "GET"), "its method");
    CHECK(testIs(s_request.path, "/stats") && testIs(s_request.query, "x=1") && testIs(s_request.target, "/stats?x=1"),
          "its path and query apart");
    CHECK(testIs(s_request.host, "p4:3700") && s_request.versionMinor == 1 && s_request.keepAlive, "Host, 1.1, kept");
    CHECK(s_request.headLength == strlen(get) - 4 && s_request.headerCount == 2, "the head ends before the next request");

    CHECK(testParse("\r\n\nHEAD / HTTP/1.0\n\n") == HTTP_PARSE_DONE && s_request.method == HTTP_METHOD_HEAD,
          "empty lines before it skipped, lone LFs taken");
    CHECK(s_request.versionMinor == 0 && !s_request.keepAlive && s_request.query.length == 0, "1.0 is not kept");
    CHECK(testParse("GET / HTTP/1.0\r\nConnection: Keep-Alive\r\n\r\n") == HTTP_PARSE_DONE && s_request.keepAlive,
          "unless it asks");
    CHECK(testParse("GET / HTTP/1.1\r\nHost: a\r\nConnection: TE, close\r\n\r\n") == HTTP_PARSE_DONE &&
              !s_request.keepAlive, "1.1 is kept unless close is listed");

    CHECK(testParse("GET http://p4:3700/js/main.js?v=2 HTTP/1.1\r\n\r\n") == HTTP_PARSE_DONE &&
              testIs(s_request.path, "/js/main.js") && testIs(s_request.query, "v=2") && testIs(s_request.host, "p4:3700"),
          "an absolute-form target: its path, its authority the host");
    CHECK(testParse("GET http://p4 HTTP/1.1\r\n\r\n") == HTTP_PARSE_DONE && testIs(s_request.path, "/"),
          "with no path, /");
    CHECK(testParse("OPTIONS * HTTP/1.1\r\nHost: a\r\n\r\n") == HTTP_PARSE_DONE && testIs(s_request.path, "*"),
          "asterisk-form for OPTIONS");
    CHECK(testParse("GET * HTTP/1.1\r\nHost: a\r\n\r\n") == HTTP_PARSE_BAD, "and for nothing else");
    CHECK(Http_Method(DC_STR("PATCH")) == HTTP_METHOD_PATCH && Http_Method(DC_STR("patch")) == HTTP_METHOD_OTHER &&
              Http_Method(DC_STR("OTHER")) == HTTP_METHOD_OTHER &&
              Dc_streq(Http_MethodName(HTTP_METHOD_DELETE), "DELETE") && Dc_streq(Http_MethodName((HttpMethod)99), "OTHER"),
          "a method of its token and back, case-sensitive; OTHER for any other");
    CHECK(testParse("BREW /pot HTTP/1.1\r\nHost: a\r\n\r\n") == HTTP_PARSE_DONE && s_request.method == HTTP_METHOD_OTHER,
          "a method not known is a request still, for its route to refuse");
    CHECK(testParse("get / HTTP/1.1\r\nHost: a\r\n\r\n") == HTTP_PARSE_DONE && s_request.method == HTTP_METHOD_OTHER,
          "methods are case-sensitive");
}

static void testRefusals(void)
{
    CHECK(testParse("GET / HTTP/1.1\r\n\r\n") == HTTP_PARSE_BAD, "1.1 without Host");
    CHECK(testParse("GET /  HTTP/1.1\r\nHost: a\r\n\r\n") == HTTP_PARSE_BAD, "two spaces");
    CHECK(testParse("GET /\r\nHost: a\r\n\r\n") == HTTP_PARSE_BAD, "no version");
    CHECK(testParse("GET / HTTP/2.0\r\nHost: a\r\n\r\n") == HTTP_PARSE_VERSION, "another major version: 505");
    CHECK(testParse("GET / HTTP/1.1x\r\nHost: a\r\n\r\n") == HTTP_PARSE_BAD, "a version past its form");
    CHECK(testParse("GET stats HTTP/1.1\r\nHost: a\r\n\r\n") == HTTP_PARSE_BAD, "a target not starting with /");
    CHECK(testParse("GET /a\x01 HTTP/1.1\r\nHost: a\r\n\r\n") == HTTP_PARSE_BAD, "a control in the target");
    CHECK(testParse("G(T / HTTP/1.1\r\nHost: a\r\n\r\n") == HTTP_PARSE_BAD, "a method of no token");
    CHECK(testParse("GET / HTTP/1.1\r\nHost : a\r\n\r\n") == HTTP_PARSE_BAD, "white space before a colon");
    CHECK(testParse("GET / HTTP/1.1\r\nHost: a\r\nX: 1\r\n  2\r\n\r\n") == HTTP_PARSE_BAD, "a folded line");
    CHECK(testParse("GET / HTTP/1.1\r\nHost: a\r\nX 1\r\n\r\n") == HTTP_PARSE_BAD, "a field without a colon");
    CHECK(testParse("GET / HTTP/1.1\r\nHost: a\r\nX: a\x7f\r\n\r\n") == HTTP_PARSE_BAD, "a control in a value");
}

static void testBody(void)
{
    CHECK(testParse("POST /api HTTP/1.1\r\nHost: a\r\nContent-Length: 12\r\n\r\n") == HTTP_PARSE_DONE &&
              s_request.hasContentLength && s_request.contentLength == 12 && !s_request.isChunked,
          "a length");
    CHECK(testParse("POST /api HTTP/1.1\r\nHost: a\r\nContent-Length: 12\r\ncontent-length: 12\r\n\r\n") == HTTP_PARSE_DONE,
          "the same length twice");
    CHECK(testParse("POST /api HTTP/1.1\r\nHost: a\r\nContent-Length: 12\r\nContent-Length: 13\r\n\r\n") == HTTP_PARSE_BAD,
          "two lengths");
    CHECK(testParse("POST /api HTTP/1.1\r\nHost: a\r\nContent-Length: +12\r\n\r\n") == HTTP_PARSE_BAD, "a sign");
    CHECK(testParse("POST /api HTTP/1.1\r\nHost: a\r\nContent-Length: 1234567890123456789\r\n\r\n") == HTTP_PARSE_BAD,
          "a length past 18 digits");
    CHECK(testParse("POST /api HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: gzip, Chunked\r\n\r\n") == HTTP_PARSE_DONE &&
              s_request.isChunked, "chunked as the last coding");
    CHECK(testParse("POST /api HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked, gzip\r\n\r\n") ==
              HTTP_PARSE_NOT_IMPLEMENTED, "a last coding not known: 501");
    CHECK(testParse("POST /api HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\nContent-Length: 3\r\n\r\n") ==
              HTTP_PARSE_BAD, "both: refused, as requests are smuggled so");
    CHECK(testParse("PUT /a HTTP/1.1\r\nHost: a\r\nExpect: 100-continue\r\nContent-Length: 1\r\n\r\n") == HTTP_PARSE_DONE &&
              s_request.expectsContinue, "Expect: 100-continue");
}

static void testUpgradeAndFields(void)
{
    DcStr value;

    CHECK(testParse("GET /stats HTTP/1.1\r\nHost: a\r\nUpgrade: WebSocket\r\nConnection: keep-alive, Upgrade\r\n\r\n") ==
              HTTP_PARSE_DONE && s_request.wantsWebSocket, "a WebSocket upgrade, the tokens without case");
    CHECK(testParse("GET /stats HTTP/1.1\r\nHost: a\r\nUpgrade: websocket\r\n\r\n") == HTTP_PARSE_DONE &&
              !s_request.wantsWebSocket, "not without Connection: upgrade");
    CHECK(testParse("GET / HTTP/1.1\r\nHost: a\r\nX-Forwarded-For:   10.0.0.1 \t\r\nx-forwarded-for: 2\r\n\r\n") ==
              HTTP_PARSE_DONE, "fields");
    CHECK(Http_Header(&s_request, DC_STR("X-FORWARDED-FOR"), &value) && testIs(value, "10.0.0.1"),
          "a field by its name without case, the first, its value trimmed");
    CHECK(!Http_Header(&s_request, DC_STR("Accept"), &value), "and none that is not there");
    CHECK(Http_ListHas(DC_STR("a, b ,c"), DC_STR("B")) && Http_ListHas(DC_STR("c"), DC_STR("c")) &&
              !Http_ListHas(DC_STR("abc"), DC_STR("b")) && !Http_ListHas(DC_STR(""), DC_STR("b")),
          "a list's tokens");
}

static void testQuery(void)
{
    DcStr value;

    CHECK(Http_QueryValue(DC_STR("style=cute"), DC_STR("style"), &value) && testIs(value, "cute"), "a query's one parameter");
    CHECK(Http_QueryValue(DC_STR("a=1&style=cute&style=x"), DC_STR("style"), &value) && testIs(value, "cute"),
          "the first of its name among others");
    CHECK(Http_QueryValue(DC_STR("style=a=b"), DC_STR("style"), &value) && testIs(value, "a=b"), "its value up to the next &");
    CHECK(Http_QueryValue(DC_STR("x&style"), DC_STR("style"), &value) && value.length == 0 && value.text != 0 &&
              Http_QueryValue(DC_STR("style=&a=1"), DC_STR("style"), &value) && value.length == 0 &&
              Http_QueryValue(DC_STR("style&style=cute"), DC_STR("style"), &value) && value.length == 0,
          "a name alone or of no value: found, empty, though a later pair gives one");
    CHECK(Http_QueryValue(DC_STR("st%79le=cute"), DC_STR("style"), &value) == 0 &&
              Http_QueryValue(DC_STR("style=%63ute"), DC_STR("style"), &value) && testIs(value, "%63ute"),
          "as written, nothing decoded");
    CHECK(!Http_QueryValue(DC_STR("styles=cute&Style=x"), DC_STR("style"), &value) &&
              !Http_QueryValue(DC_STR(""), DC_STR("style"), &value) &&
              !Http_QueryValue(DcStr_Make(0, 0), DC_STR("style"), &value),
          "a longer name, another case, an empty query, none: not found");
}

static void testLimits(void)
{
    static char head[HTTP_HEAD_MAX + 64];
    uint32_t at;
    uint32_t i;

    CHECK(testParse("GET / HTTP/1.1\r\nHost: a\r\n") == HTTP_PARSE_MORE, "no empty line yet");
    CHECK(testParse("GET / HTTP/1.1\r\nHost: a\r\n\r") == HTTP_PARSE_MORE, "half of one");
    CHECK(testParse("") == HTTP_PARSE_MORE, "nothing yet");

    at = (uint32_t)strlen(strcpy(head, "GET / HTTP/1.1\r\nHost: a\r\n"));

    for (i = 0; i < HTTP_HEADER_MAX; i++)
        at += (uint32_t)strlen(strcpy(head + at, "X: 1\r\n"));

    strcpy(head + at, "\r\n");
    CHECK(testParse(head) == HTTP_PARSE_TOO_LARGE, "more fields than there is room for: 431");

    memset(head, 'a', sizeof(head));
    memcpy(head, "GET /", 5);
    CHECK(Http_ParseHead((const uint8_t *)head, sizeof(head), &s_request) == HTTP_PARSE_TOO_LARGE,
          "a head past its room: 431");
    CHECK(Http_ParseHead((const uint8_t *)head, HTTP_HEAD_MAX - 1, &s_request) == HTTP_PARSE_MORE, "but not before");
}

static void testAnswer(void)
{
    char buffer[512];
    char tiny[24];
    HttpAnswer answer;
    U_SStream ss;

    HttpAnswer_Init(&answer, 200, 1);
    answer.contentLength = 1234;
    answer.contentType = DC_STR("text/html; charset=utf-8");
    answer.etag = DC_STR("\"abc\"");
    answer.cacheControl = DC_STR("no-cache");
    answer.fields[0].name = DC_STR("Content-Security-Policy");
    answer.fields[0].value = DC_STR("default-src 'self'");
    answer.fieldCount = 1;
    U_sstream_init(&ss, buffer, sizeof(buffer));
    CHECK(Http_WriteHead(&ss, &answer) == DC_OK, "a head written");
    CHECK(strcmp(buffer, "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: 1234\r\n"
                         "ETag: \"abc\"\r\nCache-Control: no-cache\r\nContent-Security-Policy: default-src 'self'\r\n"
                         "Connection: keep-alive\r\n\r\n") == 0 && U_sstream_pos(&ss) == strlen(buffer),
          "as RFC 9112 has it");

    HttpAnswer_Init(&answer, 304, 0);
    U_sstream_init(&ss, buffer, sizeof(buffer));
    CHECK(Http_WriteHead(&ss, &answer) == DC_OK &&
              strcmp(buffer, "HTTP/1.1 304 Not Modified\r\nConnection: close\r\n\r\n") == 0,
          "a 304 has no length, and a closing connection says so");

    HttpAnswer_Init(&answer, 404, 1);
    U_sstream_init(&ss, tiny, sizeof(tiny));
    CHECK(Http_WriteHead(&ss, &answer) == DC_ERR_NO_SPACE, "a head that does not fit is refused, not cut");
    CHECK(DcStr_Equal(Http_Reason(431), DC_STR("Request Header Fields Too Large")) &&
              DcStr_Equal(Http_Reason(299), DC_STR("Unknown")), "reasons");
}

int main(void)
{
    testRequestLine();
    testRefusals();
    testBody();
    testUpgradeAndFields();
    testQuery();
    testLimits();
    testAnswer();
    return Harness_Finish("http_parse");
}
