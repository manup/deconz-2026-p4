/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* http_message: a PUT's head with its length and Expect, a GET's without a body, a host or
   path of a space refused; answers parsed as p4 gives them, whole, in part, interim, until
   the connection's end; and what is no answer refused. */

#include "check.h"
#include "dc_mem.h"
#include "http_message.h"

static int testParse(const char *text, int isClosed, HttpMessageAnswer *answer)
{
    DcStr octets = DcStr_Bounded(text, 4096);

    return HttpMessage_ParseAnswer((const uint8_t *)octets.text, octets.length, isClosed, answer);
}

static void testRequests(void)
{
    static const char put[] = "PUT /api/K/graphics/plan/ground HTTP/1.1\r\nHost: gw:8080\r\nConnection: close\r\n"
                              "Content-Type: application/octet-stream\r\nContent-Length: 3078\r\n"
                              "Expect: 100-continue\r\n\r\n";
    static const char get[] = "GET /api/K/graphics/plan/ground HTTP/1.1\r\nHost: gw:8080\r\nConnection: close\r\n\r\n";
    HttpMessageRequest request;
    char out[512];
    uint32_t length;

    request.method = "PUT";
    request.host = DC_STR("gw:8080");
    request.path = DC_STR("/api/K/graphics/plan/ground");
    request.hasBody = 1;
    request.contentLength = 3078;
    request.expectsContinue = 1;
    CHECK(HttpMessage_WriteRequest(&request, out, sizeof(out), &length) == DC_OK &&
              DcStr_Equal(DcStr_Make(out, length), DC_STR(put)),
          "a PUT's head: its length, its type, Expect, and close after");
    request.method = "GET";
    request.hasBody = 0;
    request.expectsContinue = 1;
    CHECK(HttpMessage_WriteRequest(&request, out, sizeof(out), &length) == DC_OK &&
              DcStr_Equal(DcStr_Make(out, length), DC_STR(get)),
          "a GET's head, no body and so no Expect");
    request.path = DC_STR("/api/K/graphics/a b");
    CHECK(HttpMessage_WriteRequest(&request, out, sizeof(out), &length) == DC_ERR_INVALID, "a path of a space refused");
    request.path = DC_STR("/x");
    CHECK(HttpMessage_WriteRequest(&request, out, 20, &length) == DC_ERR_NO_SPACE, "a head past its room refused");
}

static void testAnswers(void)
{
    HttpMessageAnswer answer;

    CHECK(testParse("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 2\r\n\r\n[]", 0, &answer) ==
                  DC_OK &&
              answer.status == 200 && DcStr_EqualText(answer.reason, "OK") && DcStr_EqualText(answer.body, "[]") &&
              answer.length == 72,
          "an answer whole, by its length");
    CHECK(testParse("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nab", 0, &answer) == DC_ERR_WOULD_BLOCK,
          "its body in part: more to come");
    CHECK(testParse("HTTP/1.1 200 OK\r\nContent-Len", 0, &answer) == DC_ERR_WOULD_BLOCK, "its head in part");
    CHECK(testParse("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nab", 1, &answer) == DC_ERR_INVALID,
          "cut short by the connection's end: refused");
    CHECK(testParse("HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 403 Forbidden\r\n", 0, &answer) == DC_OK &&
              answer.status == 100 && answer.length == 25,
          "an interim 100 Continue, its length to drop");
    CHECK(testParse("HTTP/1.1 200 OK\r\nETag: \"91ab\"\r\n\r\nRIFF", 1, &answer) == DC_OK &&
              DcStr_EqualText(answer.etag, "\"91ab\"") && DcStr_EqualText(answer.body, "RIFF"),
          "a body without a length: to the connection's end, its ETag read");
    CHECK(testParse("HTTP/1.1 200 OK\r\nETag: \"91ab\"\r\n\r\nRIFF", 0, &answer) == DC_ERR_WOULD_BLOCK,
          "and until the end, more may come");
    CHECK(testParse("HTTP/1.1 304 Not Modified\r\nETag: \"91ab\"\r\n\r\n", 0, &answer) == DC_OK && answer.body.length == 0,
          "a 304 has no body");
    CHECK(testParse("HTTP/1.1 403\r\nContent-Length: 0\r\n\r\n", 0, &answer) == DC_OK && answer.status == 403 &&
              answer.reason.length == 0,
          "a status without its reason");
}

static void testRefused(void)
{
    HttpMessageAnswer answer;

    CHECK(testParse("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\n[]\r\n0\r\n\r\n", 0, &answer) ==
              DC_ERR_INVALID,
          "a chunked body refused");
    CHECK(testParse("SSH-2.0-OpenSSH\r\n\r\n", 0, &answer) == DC_ERR_INVALID, "no HTTP refused");
    CHECK(testParse("HTTP/1.1 99 Low\r\n\r\n", 0, &answer) == DC_ERR_INVALID, "a status below 100 refused");
    CHECK(testParse("HTTP/1.1 200 OK\r\nno colon here\r\n\r\n", 0, &answer) == DC_ERR_INVALID, "a header of no name");
    CHECK(testParse("HTTP/1.1 200 OK\r\nContent-Length: 99999999999\r\n\r\n", 0, &answer) == DC_ERR_INVALID,
          "a length past 32 bits refused");
    CHECK(testParse("HTTP/1.1 200 OK\nContent-Length: 0\n\n", 1, &answer) == DC_ERR_INVALID,
          "lines not ended by CR LF refused");
}

int main(void)
{
    testRequests();
    testAnswers();
    testRefused();
    return Check_Finish("vgor.http_message");
}
