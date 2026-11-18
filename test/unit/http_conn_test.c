/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The connection machine (src/http/http_conn.h), driven by hand: octets and a clock
   in, requests and octets out. Every state, its deadline, and the order of answers to
   pipelined requests. */

#include <string.h>
#include "harness.h"
#include "http_conn.h"

static HttpConn s_conn;
static char s_sent[HTTP_CONN_IN_MAX * 2];
static uint32_t s_sentLength;

static void testFeed(const char *text, uint64_t nowMs)
{
    uint32_t cap;
    uint8_t *space = HttpConn_InSpace(&s_conn, &cap);
    uint32_t length = (uint32_t)strlen(text);

    if (!space || length > cap)
        return;

    memcpy(space, text, length);
    HttpConn_Received(&s_conn, length, nowMs);
}

/* Sends at most max octets of what is pending, as a socket that takes little would. */
static uint32_t testSend(uint32_t max, uint64_t nowMs)
{
    uint32_t length;
    const uint8_t *data = HttpConn_Pending(&s_conn, &length);

    if (!data)
        return 0;

    if (length > max)
        length = max;

    memcpy(s_sent + s_sentLength, data, length);
    s_sentLength += length;
    s_sent[s_sentLength] = '\0';
    HttpConn_Sent(&s_conn, length, nowMs);
    return length;
}

static void testSendAll(uint64_t nowMs)
{
    while (testSend(1u << 20, nowMs) > 0)
    {
    }
}

static void testReset(uint64_t nowMs)
{
    HttpConn_Init(&s_conn, nowMs);
    s_sentLength = 0;
    s_sent[0] = '\0';
}

static void testAnswer(uint16_t status, const char *body, uint64_t nowMs)
{
    HttpAnswer answer;

    HttpAnswer_Init(&answer, status, 1);
    answer.contentLength = strlen(body);
    answer.contentType = DC_STR("text/plain");
    CHECK(HttpConn_Answer(&s_conn, &answer, (const uint8_t *)body, nowMs) == DC_OK, "an answer taken");
}

static void testOneRequest(void)
{
    static const char body[] = "hello";
    uint32_t cap;

    testReset(0);
    CHECK(HttpConn_Next(&s_conn, 0) == 0 && s_conn.state == HTTP_CONN_HEAD, "nothing yet");
    testFeed("GET /stats HTTP/1.1\r\nHo", 1);
    CHECK(HttpConn_Next(&s_conn, 1) == 0 && s_conn.state == HTTP_CONN_HEAD, "half a head");
    testFeed("st: p4\r\n\r\n", 2);
    CHECK(HttpConn_Next(&s_conn, 2) == 1 && s_conn.state == HTTP_CONN_WAITING, "a whole one");
    CHECK(DcStr_Equal(s_conn.request.path, DC_STR("/stats")) && s_conn.body.length == 0, "its path, no body");
    CHECK(HttpConn_InSpace(&s_conn, &cap) == 0 && cap == 0, "nothing read while it waits");
    CHECK(HttpConn_Next(&s_conn, 3) == 1, "asked again, the same request");

    testAnswer(200, body, 4);
    CHECK(s_conn.state == HTTP_CONN_WRITING, "writing");
    CHECK(HttpConn_Answer(&s_conn, &(HttpAnswer){0}, 0, 4) == DC_ERR_STATE, "a second answer refused");

    testSend(10, 5);
    CHECK(s_conn.state == HTTP_CONN_WRITING, "part of it sent");
    testSendAll(6);
    CHECK(strcmp(s_sent, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 5\r\n"
                         "Connection: keep-alive\r\n\r\nhello") == 0,
          "head and body, the body from where it lies");
    CHECK(s_conn.state == HTTP_CONN_HEAD && s_conn.inLength == 0 && s_conn.sinceMs == 6, "kept, idle from then");
    CHECK(s_conn.stats.requests == 1, "counted");
}

static void testPipelined(void)
{
    testReset(0);
    testFeed("GET /a HTTP/1.1\r\nHost: p4\r\n\r\nGET /b HTTP/1.1\r\nHost: p4\r\n\r\nGET /c HTTP/1.1\r\nHost: p4\r\nConnection: close\r\n\r\n", 0);

    CHECK(HttpConn_Next(&s_conn, 0) && DcStr_Equal(s_conn.request.path, DC_STR("/a")), "the first");
    testAnswer(200, "A", 1);
    CHECK(HttpConn_Next(&s_conn, 1) == 0, "the second waits until the first's answer is sent");
    testSendAll(1);
    CHECK(HttpConn_Next(&s_conn, 2) && DcStr_Equal(s_conn.request.path, DC_STR("/b")), "then the second");
    testAnswer(200, "B", 2);
    testSendAll(2);
    CHECK(HttpConn_Next(&s_conn, 3) && DcStr_Equal(s_conn.request.path, DC_STR("/c")) && !s_conn.request.keepAlive,
          "then the third, which closes");
    testAnswer(200, "C", 3);
    testSendAll(3);
    CHECK(s_conn.state == HTTP_CONN_CLOSED, "closed after it");
    CHECK(strstr(s_sent, "\r\n\r\nA") < strstr(s_sent, "\r\n\r\nB") && strstr(s_sent, "\r\n\r\nB") < strstr(s_sent, "\r\n\r\nC") &&
              strstr(s_sent, "Connection: close\r\n\r\nC") != 0,
          "answered in order, the last saying close");
}

static void testHttp10AndHead(void)
{
    testReset(0);
    testFeed("HEAD /index.html HTTP/1.0\r\n\r\n", 0);
    CHECK(HttpConn_Next(&s_conn, 0) == 1, "a HEAD of 1.0");
    testAnswer(200, "<html>", 0);
    testSendAll(0);
    CHECK(strcmp(s_sent, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 6\r\nConnection: close\r\n\r\n") == 0,
          "a HEAD's answer has a GET's length and no body; 1.0 is closed");
    CHECK(s_conn.state == HTTP_CONN_CLOSED, "closed");
}

static void testBody(void)
{
    testReset(0);
    testFeed("PUT /api/x HTTP/1.1\r\nHost: p4\r\nContent-Length: 11\r\n\r\nhello", 0);
    CHECK(HttpConn_Next(&s_conn, 0) == 0 && s_conn.state == HTTP_CONN_BODY, "the body under way");
    testFeed(" world", 1);
    CHECK(HttpConn_Next(&s_conn, 1) == 1 && DcStr_Equal(s_conn.body, DC_STR("hello world")), "the body whole");

    testReset(0);
    testFeed("PUT /api/x HTTP/1.1\r\nHost: p4\r\nExpect: 100-continue\r\nContent-Length: 2\r\n\r\n", 0);
    CHECK(HttpConn_Next(&s_conn, 0) == 0, "waiting for the body");
    testSendAll(0);
    CHECK(strcmp(s_sent, "HTTP/1.1 100 Continue\r\n\r\n") == 0, "asked to go on");
    testFeed("{}", 1);
    CHECK(HttpConn_Next(&s_conn, 1) == 1 && DcStr_Equal(s_conn.body, DC_STR("{}")), "then the body");
    testAnswer(200, "ok", 2);
    testSendAll(2);
    CHECK(strstr(s_sent, "100 Continue\r\n\r\nHTTP/1.1 200 OK") != 0 && s_conn.state == HTTP_CONN_HEAD, "then the answer");

    testReset(0);
    testFeed("PUT /api/x HTTP/1.1\r\nHost: p4\r\nContent-Length: 99999\r\n\r\n", 0);
    CHECK(HttpConn_Next(&s_conn, 0) == 0, "a body past the room");
    testSendAll(0);
    CHECK(strncmp(s_sent, "HTTP/1.1 413 ", 13) == 0 && s_conn.state == HTTP_CONN_CLOSED, "413, closed");

    testReset(0);
    testFeed("POST /api HTTP/1.1\r\nHost: p4\r\nTransfer-Encoding: chunked\r\n\r\n", 0);
    CHECK(HttpConn_Next(&s_conn, 0) == 0, "a chunked body");
    testSendAll(0);
    CHECK(strncmp(s_sent, "HTTP/1.1 501 ", 13) == 0 && s_conn.state == HTTP_CONN_CLOSED, "501 for now, closed");
}

static void testRefusals(void)
{
    testReset(0);
    testFeed("GET / HTTP/1.1\r\nHost : p4\r\n\r\nGET / HTTP/1.1\r\nHost: p4\r\n\r\n", 0);
    CHECK(HttpConn_Next(&s_conn, 0) == 0 && s_conn.state == HTTP_CONN_WRITING, "a malformed head");
    testSendAll(0);
    CHECK(strcmp(s_sent, "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n") == 0,
          "answered 400 with no body");
    CHECK(s_conn.state == HTTP_CONN_CLOSED && HttpConn_Next(&s_conn, 1) == 0, "closed, what came after it unread");
    CHECK(s_conn.stats.refused == 1, "counted");

    testReset(0);
    testFeed("GET / HTTP/3.0\r\nHost: p4\r\n\r\n", 0);
    HttpConn_Next(&s_conn, 0);
    testSendAll(0);
    CHECK(strncmp(s_sent, "HTTP/1.1 505 ", 13) == 0, "another version: 505");
}

static void testDeadlines(void)
{
    uint64_t since;

    testReset(100);
    CHECK(HttpConn_Deadline(&s_conn, &since) == HTTP_CONN_HEAD_MS && since == 100, "a head's deadline from the start");
    CHECK(HttpConn_Expire(&s_conn, 100 + HTTP_CONN_HEAD_MS - 1) == 0, "not before it");
    CHECK(HttpConn_Expire(&s_conn, 100 + HTTP_CONN_HEAD_MS) == 1 && s_conn.state == HTTP_CONN_CLOSED && s_sentLength == 0,
          "idle: closed without a word");

    testReset(0);
    testFeed("GET / HT", 5000);
    CHECK(HttpConn_Expire(&s_conn, HTTP_CONN_HEAD_MS) == 1, "an octet does not restart it");
    testSendAll(HTTP_CONN_HEAD_MS);
    CHECK(strncmp(s_sent, "HTTP/1.1 408 ", 13) == 0 && s_conn.state == HTTP_CONN_CLOSED, "half a head: 408");

    testReset(0);
    testFeed("PUT /a HTTP/1.1\r\nHost: p4\r\nContent-Length: 5\r\n\r\nab", 10);
    HttpConn_Next(&s_conn, 10);
    CHECK(HttpConn_Deadline(&s_conn, &since) == HTTP_CONN_BODY_MS && since == 10, "a body's deadline");
    CHECK(HttpConn_Expire(&s_conn, 10 + HTTP_CONN_BODY_MS) == 1 && s_conn.state == HTTP_CONN_WRITING, "408 for it");

    testReset(0);
    testFeed("GET / HTTP/1.1\r\nHost: p4\r\n\r\n", 0);
    HttpConn_Next(&s_conn, 0);
    CHECK(HttpConn_Deadline(&s_conn, &since) == 0 && HttpConn_Expire(&s_conn, 1000000) == 0,
          "a request waiting its answer has no deadline here");
    testAnswer(200, "x", 20);
    CHECK(HttpConn_Expire(&s_conn, 20 + HTTP_CONN_WRITE_MS) == 1 && s_conn.state == HTTP_CONN_CLOSED,
          "an answer not taken in time is given up");
    CHECK(s_conn.stats.timeouts == 1, "counted");
}

static void testPeerClosed(void)
{
    testReset(0);
    testFeed("GET / HTTP/1.1\r\n", 0);
    HttpConn_PeerClosed(&s_conn);
    CHECK(s_conn.state == HTTP_CONN_CLOSED, "half a head and the peer gone: closed");

    testReset(0);
    testFeed("GET / HTTP/1.1\r\nHost: p4\r\n\r\n", 0);
    HttpConn_Next(&s_conn, 0);
    HttpConn_PeerClosed(&s_conn);
    CHECK(s_conn.state == HTTP_CONN_WAITING, "a request under way is still answered");
    testAnswer(200, "x", 1);
    CHECK(strstr((const char *)s_conn.out, "Connection: close") != 0, "and says close");
    testSendAll(1);
    CHECK(s_conn.state == HTTP_CONN_CLOSED, "then closed");
}

int main(void)
{
    testOneRequest();
    testPipelined();
    testHttp10AndHead();
    testBody();
    testRefusals();
    testDeadlines();
    testPeerClosed();
    return Harness_Finish("http_conn");
}
