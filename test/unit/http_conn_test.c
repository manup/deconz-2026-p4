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
   pipelined requests; as a WebSocket, the client's frames answered or refused, and
   what is sent kept to the frames' order. */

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
    CHECK(strncmp(s_sent, "HTTP/1.1 413 ", 13) == 0 && s_conn.state == HTTP_CONN_DRAIN, "413, its body drained");
    HttpConn_PeerClosed(&s_conn);
    CHECK(s_conn.state == HTTP_CONN_CLOSED, "then closed");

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

/* A client's frame, masked as a client's must be, into the input. */
static void testClientFrame(uint8_t opcode, int isFinal, const uint8_t *payload, uint32_t length, int isMasked,
                            uint64_t nowMs)
{
    static const uint8_t mask[4] = {0x11, 0x22, 0x33, 0x44};
    uint8_t frame[HTTP_WS_HEAD_MAX + 256];
    uint32_t head;
    uint32_t cap;
    uint8_t *space = HttpConn_InSpace(&s_conn, &cap);
    uint32_t i;

    if (isMasked)
        head = HttpWs_WriteHead(frame, HTTP_WS_HEAD_MAX, opcode, isFinal, length, mask);
    else
        head = HttpWs_WriteHead(frame, HTTP_WS_HEAD_MAX, opcode, isFinal, length, 0);

    for (i = 0; i < length; i++)
    {
        frame[head + i] = payload[i];

        if (isMasked)
            frame[head + i] ^= mask[i & 3];
    }

    if (!space || head + length > cap)
        return;

    memcpy(space, frame, head + length);
    HttpConn_Received(&s_conn, head + length, nowMs);
}

/* A WebSocket handshake read and taken, its 101 sent whole: a socket. */
static void testUpgrade(uint64_t nowMs)
{
    HttpAnswer answer;

    testReset(nowMs);
    testFeed("GET /stats HTTP/1.1\r\nHost: p4\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
             "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n", nowMs);
    CHECK(HttpConn_Next(&s_conn, nowMs) == 1 && s_conn.request.wantsWebSocket, "a handshake handed out");
    HttpAnswer_Init(&answer, 101, 1);
    answer.fields[0].name = DC_STR("Upgrade");
    answer.fields[0].value = DC_STR("websocket");
    answer.fieldCount = 1;
    CHECK(HttpConn_Upgrade(&s_conn, &answer, nowMs) == DC_OK && s_conn.state == HTTP_CONN_SOCKET, "upgraded");
}

/* The frame at at in what was sent: its head, and where its payload starts. */
static int testSentFrame(uint32_t at, HttpWsFrame *frame)
{
    return HttpWs_ParseHead((const uint8_t *)s_sent + at, s_sentLength - at, frame) == HTTP_WS_PARSE_DONE &&
           at + frame->headLength + frame->payloadLength <= s_sentLength;
}

static void testSocketHandshake(void)
{
    static const uint8_t hello[] = {'h', 'i'};
    HttpWsFrame frame;
    uint32_t cap;
    uint32_t at;

    testUpgrade(0);
    CHECK(!HttpConn_CanSend(&s_conn), "no frame while the 101 is being sent");
    testClientFrame(HTTP_WS_OP_PING, 1, hello, 2, 1, 0);
    HttpConn_Next(&s_conn, 0);
    testSendAll(1);
    CHECK(strncmp(s_sent, "HTTP/1.1 101 Switching Protocols\r\n", 34) == 0, "the 101 first");
    CHECK(strstr(s_sent, "Content-Length") == 0 && strstr(s_sent, "Connection: keep-alive") == 0,
          "no length, no keep-alive: the caller's fields say the rest");
    at = (uint32_t)(strstr(s_sent, "\r\n\r\n") - s_sent) + 4;
    CHECK(testSentFrame(at, &frame) && frame.opcode == HTTP_WS_OP_PONG && frame.payloadLength == 2 && !frame.isMasked,
          "then the ping's pong, unmasked");
    CHECK(memcmp(s_sent + at + frame.headLength, "hi", 2) == 0, "with the ping's payload");
    CHECK(HttpConn_CanSend(&s_conn) && HttpConn_InSpace(&s_conn, &cap) != 0, "idle: a frame can go, more is read");
    CHECK(s_conn.inLength == 0 && s_conn.stats.framesRead == 1, "the ping read and gone");

    testReset(0);
    CHECK(HttpConn_Upgrade(&s_conn, 0, 0) == DC_ERR_STATE, "no request waits: no upgrade");

    /* the request's octets go, and the frames sent behind it in the same read stay */
    testUpgrade(0);
    testSendAll(0);
    CHECK(s_conn.inLength == 0, "the handshake's octets gone");
}

static void testSocketSend(void)
{
    static const uint8_t ping[] = {'p'};
    uint8_t payload[300];
    HttpWsFrame frame;
    uint32_t at;

    memset(payload, 'x', sizeof(payload));
    testUpgrade(0);
    testSendAll(0);
    at = s_sentLength;
    CHECK(HttpConn_SendFrame(&s_conn, HTTP_WS_OP_TEXT, payload, sizeof(payload), 10) == DC_OK, "a frame taken");
    CHECK(!HttpConn_CanSend(&s_conn) && HttpConn_HoldsBody(&s_conn), "the payload the caller's, none other taken");
    CHECK(HttpConn_SendFrame(&s_conn, HTTP_WS_OP_TEXT, payload, 1, 10) == DC_ERR_STATE, "a second one refused");

    testSend(100, 10);
    testClientFrame(HTTP_WS_OP_PING, 1, ping, 1, 1, 11);
    HttpConn_Next(&s_conn, 11);
    HttpConn_Close(&s_conn, HTTP_WS_CLOSE_GOING_AWAY, 11);
    CHECK(s_conn.state == HTTP_CONN_SOCKET && HttpConn_HoldsBody(&s_conn), "a pong and a close wait for the frame's end");
    testSendAll(12);

    CHECK(testSentFrame(at, &frame) && frame.opcode == HTTP_WS_OP_TEXT && frame.payloadLength == 300 && frame.isFinal,
          "the frame whole first, its length in two octets");
    CHECK(frame.headLength == 4 && memcmp(s_sent + at + 4, payload, 300) == 0, "its payload as given");
    at += 4 + 300;
    CHECK(testSentFrame(at, &frame) && frame.opcode == HTTP_WS_OP_PONG, "then the pong");
    at += frame.headLength + (uint32_t)frame.payloadLength;
    CHECK(testSentFrame(at, &frame) && frame.opcode == HTTP_WS_OP_CLOSE && frame.payloadLength == 2, "then the close");
    CHECK((uint8_t)s_sent[at + 2] == 0x03 && (uint8_t)s_sent[at + 3] == 0xe9, "1001, going away");
    CHECK(s_conn.state == HTTP_CONN_CLOSED && !HttpConn_HoldsBody(&s_conn), "and closed once it is sent");

    testUpgrade(0);
    testSendAll(0);
    CHECK(HttpConn_SendFrame(&s_conn, HTTP_WS_OP_TEXT, payload, 0, 0) == DC_OK && !HttpConn_HoldsBody(&s_conn),
          "an empty frame holds nothing of the caller's");
    testSendAll(0);
    CHECK(HttpConn_CanSend(&s_conn), "and is sent at once");
}

/* A client frame that breaks the protocol: a close of code, sent, then closed. */
static void testRefusedFrame(uint8_t opcode, int isFinal, const uint8_t *payload, uint32_t length, int isMasked,
                             uint16_t code, const char *what)
{
    HttpWsFrame frame;
    uint32_t cap;
    uint32_t at;

    testUpgrade(0);
    testSendAll(0);
    at = s_sentLength;
    testClientFrame(opcode, isFinal, payload, length, isMasked, 0);
    HttpConn_Next(&s_conn, 0);
    CHECK(HttpConn_InSpace(&s_conn, &cap) == 0, what);
    testSendAll(0);
    CHECK(testSentFrame(at, &frame) && frame.opcode == HTTP_WS_OP_CLOSE &&
          ((uint8_t)s_sent[at + 2] << 8 | (uint8_t)s_sent[at + 3]) == code, "closed with its code");
    CHECK(s_conn.state == HTTP_CONN_CLOSED && s_conn.stats.framesRefused == 1, "and counted");
}

static void testSocketRefusals(void)
{
    static const uint8_t text[] = {'a', 'b'};
    static const uint8_t one[] = {0x03};
    static const uint8_t reserved[] = {0x03, 0xed};
    static const uint8_t going[] = {0x03, 0xe9};
    HttpWsFrame frame;
    uint32_t cap;
    uint32_t i;

    testRefusedFrame(HTTP_WS_OP_TEXT, 1, text, 2, 0, HTTP_WS_CLOSE_PROTOCOL, "an unmasked frame refused");
    testRefusedFrame(HTTP_WS_OP_CONTINUATION, 1, text, 2, 1, HTTP_WS_CLOSE_PROTOCOL, "a continuation of nothing");
    testRefusedFrame(HTTP_WS_OP_CLOSE, 1, one, 1, 1, HTTP_WS_CLOSE_PROTOCOL, "a close of one octet");
    testRefusedFrame(HTTP_WS_OP_CLOSE, 1, reserved, 2, 1, HTTP_WS_CLOSE_PROTOCOL, "a close of 1005, never sent");

    /* a message in pieces is read, and another may not start inside it */
    testUpgrade(0);
    testSendAll(0);
    testClientFrame(HTTP_WS_OP_TEXT, 0, text, 2, 1, 0);
    testClientFrame(HTTP_WS_OP_CONTINUATION, 1, text, 2, 1, 0);
    testClientFrame(HTTP_WS_OP_BINARY, 0, text, 2, 1, 0);
    HttpConn_Next(&s_conn, 0);
    CHECK(s_conn.closeCode == 0 && s_conn.isFragmented && s_conn.stats.framesRead == 3, "a message in pieces read");
    testClientFrame(HTTP_WS_OP_TEXT, 1, text, 2, 1, 0);
    HttpConn_Next(&s_conn, 0);
    CHECK(s_conn.closeCode == HTTP_WS_CLOSE_PROTOCOL, "a new one inside it refused");

    /* the peer's close given back */
    testUpgrade(0);
    testSendAll(0);
    i = s_sentLength;
    testClientFrame(HTTP_WS_OP_CLOSE, 1, going, 2, 1, 0);
    HttpConn_Next(&s_conn, 0);
    testSendAll(0);
    CHECK(testSentFrame(i, &frame) && frame.opcode == HTTP_WS_OP_CLOSE && (uint8_t)s_sent[i + 3] == 0xe9,
          "a close answered with its own code");
    CHECK(s_conn.state == HTTP_CONN_CLOSED && s_conn.stats.framesRefused == 0, "then closed, nothing refused");

    /* a frame larger than the input can hold: 1009, as soon as its head says so */
    testUpgrade(0);
    testSendAll(0);
    {
        uint8_t head[HTTP_WS_HEAD_MAX];
        uint8_t *space = HttpConn_InSpace(&s_conn, &cap);
        uint32_t length = HttpWs_WriteHead(head, sizeof(head), HTTP_WS_OP_BINARY, 1, HTTP_CONN_IN_MAX, head);

        memcpy(space, head, length);
        HttpConn_Received(&s_conn, length, 0);
    }
    HttpConn_Next(&s_conn, 0);
    CHECK(s_conn.closeCode == HTTP_WS_CLOSE_TOO_BIG, "a frame past the input refused, 1009");
}

static void testSocketTime(void)
{
    uint8_t payload[64];
    HttpWsFrame frame;
    uint64_t since;
    uint32_t at;

    memset(payload, 'y', sizeof(payload));
    testUpgrade(0);
    testSendAll(100);
    CHECK(HttpConn_Deadline(&s_conn, &since) == HTTP_CONN_PING_MS && since == 100, "idle: a ping's time, from then");
    CHECK(!HttpConn_Expire(&s_conn, 100 + HTTP_CONN_PING_MS - 1), "not yet");
    at = s_sentLength;
    CHECK(!HttpConn_Expire(&s_conn, 100 + HTTP_CONN_PING_MS), "idle long enough: not ended");
    testSendAll(100 + HTTP_CONN_PING_MS);
    CHECK(testSentFrame(at, &frame) && frame.opcode == HTTP_WS_OP_PING && frame.payloadLength == 0, "but pinged");
    CHECK(s_conn.state == HTTP_CONN_SOCKET && s_conn.stats.pings == 1, "still open, the ping counted");
    CHECK(HttpConn_Deadline(&s_conn, &since) == HTTP_CONN_PING_MS && since == 100 + HTTP_CONN_PING_MS,
          "the next ping's time from it");

    HttpConn_SendFrame(&s_conn, HTTP_WS_OP_TEXT, payload, sizeof(payload), 50000);
    testSend(3, 50000);
    CHECK(HttpConn_Deadline(&s_conn, &since) == HTTP_CONN_FRAME_MS && since == 50000, "a frame's time from its start");
    CHECK(!HttpConn_Expire(&s_conn, 50000 + HTTP_CONN_FRAME_MS - 1), "not yet");
    CHECK(HttpConn_Expire(&s_conn, 50000 + HTTP_CONN_FRAME_MS) && s_conn.state == HTTP_CONN_CLOSED,
          "a frame not sent in time: closed");

    testUpgrade(0);
    testSendAll(0);
    HttpConn_PeerClosed(&s_conn);
    CHECK(s_conn.state == HTTP_CONN_CLOSED, "the peer gone: closed at once");

    testReset(0);
    HttpConn_Close(&s_conn, HTTP_WS_CLOSE_NORMAL, 0);
    CHECK(s_conn.state == HTTP_CONN_CLOSED, "a connection not a WebSocket closes at once");
}

/* Sends what is pending, giving each piece the connection asks for: piece octets of
   body at a time, from a buffer written again for each, as the http actor's is. */
static void testSendPieced(const char *body, uint32_t piece, uint64_t nowMs)
{
    static uint8_t buffer[64];
    uint32_t offset;
    uint32_t length;

    for (;;)
    {
        if (HttpConn_NeedsPiece(&s_conn, &offset))
        {
            length = (uint32_t)strlen(body) - offset;

            if (length > piece)
                length = piece;

            memcpy(buffer, body + offset, length);
            memset(buffer + length, '#', sizeof(buffer) - length);

            /* the last given as the whole buffer: cut where the body ends */
            if (offset + length == strlen(body))
                length = sizeof(buffer);

            HttpConn_GivePiece(&s_conn, buffer, length);
        }

        if (testSend(5, nowMs) == 0)
            return;
    }
}

/* A body given in pieces as they are asked for, as the http actor copies one out of its
   store: an answer and a frame, each piece the caller's until it is sent. */
static void testPieced(void)
{
    static const char body[] = "a body longer than one piece, sent in pieces of seven";
    HttpAnswer answer;
    HttpWsFrame frame;
    uint32_t offset = 99;
    uint32_t at;

    testReset(0);
    testFeed("GET /a HTTP/1.1\r\nHost: p4\r\n\r\n", 1);
    HttpConn_Next(&s_conn, 1);
    HttpAnswer_Init(&answer, 200, 1);
    answer.contentLength = strlen(body);
    CHECK(HttpConn_AnswerPieced(&s_conn, &answer, 2) == DC_OK && HttpConn_HoldsBody(&s_conn) &&
          HttpConn_NeedsPiece(&s_conn, &offset) && offset == 0, "an answer in pieces: the first asked for at once");
    testSendPieced(body, 7, 3);
    CHECK(strstr(s_sent, "Content-Length: 53\r\n") && strstr(s_sent, "\r\n\r\na body longer") &&
          strcmp(strstr(s_sent, "\r\n\r\n") + 4, body) == 0,
          "sent whole, each piece as far as the body goes, the buffer's rest never sent");
    CHECK(s_conn.state == HTTP_CONN_HEAD && !HttpConn_HoldsBody(&s_conn) && !HttpConn_NeedsPiece(&s_conn, &offset),
          "then the next request is read");

    testFeed("HEAD /a HTTP/1.1\r\nHost: p4\r\n\r\n", 4);
    HttpConn_Next(&s_conn, 4);
    CHECK(HttpConn_AnswerPieced(&s_conn, &answer, 5) == DC_OK && !HttpConn_HoldsBody(&s_conn) &&
          !HttpConn_NeedsPiece(&s_conn, &offset), "a HEAD's answer in pieces carries its length and asks for none");
    testSendAll(6);

    testUpgrade(0);
    testSendAll(0);
    at = s_sentLength;
    CHECK(HttpConn_SendFramePieced(&s_conn, HTTP_WS_OP_TEXT, (uint32_t)strlen(body), 10) == DC_OK &&
          !HttpConn_CanSend(&s_conn), "a frame in pieces taken, none other while it is sent");
    testSendPieced(body, 7, 11);
    CHECK(testSentFrame(at, &frame) && frame.payloadLength == strlen(body) &&
          memcmp(s_sent + at + frame.headLength, body, strlen(body)) == 0 && HttpConn_CanSend(&s_conn),
          "the frame sent whole from its pieces, the next one taken after it");
}

/* A client's text frames on a socket: each whole one taken in turn, the one after it read
   only once it is; one too long, fragmented or binary ignored and counted. */
static void testSocketTexts(void)
{
    static const uint8_t on[] = "{\"aps\": true}";
    static const uint8_t off[] = "{\"aps\": false}";
    static const uint8_t half[] = "{\"aps\"";
    uint8_t tooLong[HTTP_CONN_TEXT_MAX + 1];
    DcStr text;

    memset(tooLong, ' ', sizeof(tooLong));
    testUpgrade(1000);
    testClientFrame(HTTP_WS_OP_TEXT, 1, on, sizeof(on) - 1, 1, 1000);
    testClientFrame(HTTP_WS_OP_TEXT, 1, off, sizeof(off) - 1, 1, 1000);
    CHECK(HttpConn_Next(&s_conn, 1000) == 0 && HttpConn_TakeText(&s_conn, &text) &&
              DcStr_Equal(text, DC_STR("{\"aps\": true}")),
          "the first text taken");
    CHECK(!HttpConn_TakeText(&s_conn, &text), "taken once");
    CHECK(HttpConn_Next(&s_conn, 1000) == 0 && HttpConn_TakeText(&s_conn, &text) &&
              DcStr_Equal(text, DC_STR("{\"aps\": false}")),
          "then the second, read once the first was taken");

    testClientFrame(HTTP_WS_OP_TEXT, 1, tooLong, sizeof(tooLong), 1, 1000);
    testClientFrame(HTTP_WS_OP_BINARY, 1, on, sizeof(on) - 1, 1, 1000);
    testClientFrame(HTTP_WS_OP_TEXT, 0, half, sizeof(half) - 1, 1, 1000);
    testClientFrame(HTTP_WS_OP_CONTINUATION, 1, on, 6, 1, 1000);
    CHECK(HttpConn_Next(&s_conn, 1000) == 0 && !HttpConn_TakeText(&s_conn, &text) &&
              s_conn.stats.textsIgnored == 3 && s_conn.state == HTTP_CONN_SOCKET,
          "one too long, a binary one, a fragmented one: ignored, the socket open");
}

/* The body streamed out, piece by piece as it comes, into out. */
static uint32_t testDrain(char *out, uint32_t at, uint64_t nowMs)
{
    uint32_t length;
    const uint8_t *data = HttpConn_TakeStreamed(&s_conn, &length);

    if (!data)
        return at;

    memcpy(out + at, data, length);
    HttpConn_Streamed(&s_conn, length, nowMs);
    return at + length;
}

static void testHeld(void)
{
    char body[64];
    uint32_t at = 0;
    uint32_t cap;
    uint64_t since;

    /* not held unless asked: as before */
    testReset(0);
    testFeed("PUT /a HTTP/1.1\r\nHost: p4\r\nContent-Length: 2\r\n\r\n{}", 0);
    CHECK(HttpConn_Next(&s_conn, 0) == 1, "a connection that holds no heads reads the body as ever");

    /* held, then read as one not held */
    testReset(0);
    s_conn.holdsHeads = 1;
    testFeed("PUT /a HTTP/1.1\r\nHost: p4\r\nContent-Length: 2\r\n\r\n", 0);
    CHECK(HttpConn_Next(&s_conn, 0) == 2 && s_conn.state == HTTP_CONN_HELD, "a head with a body held");
    CHECK(HttpConn_InSpace(&s_conn, &cap) == 0 && HttpConn_Deadline(&s_conn, &since) == 0,
          "nothing read while held, no deadline here");
    CHECK(HttpConn_ReadBody(&s_conn, 1) == DC_OK && s_conn.state == HTTP_CONN_BODY, "chosen to be read");
    testFeed("{}", 2);
    CHECK(HttpConn_Next(&s_conn, 2) == 1 && DcStr_Equal(s_conn.body, DC_STR("{}")), "read and kept");

    testReset(0);
    s_conn.holdsHeads = 1;
    testFeed("GET /a HTTP/1.1\r\nHost: p4\r\n\r\n", 0);
    CHECK(HttpConn_Next(&s_conn, 0) == 1, "one of no body is not held");
    CHECK(HttpConn_StreamBody(&s_conn, 0) == DC_ERR_STATE && HttpConn_ReadBody(&s_conn, 0) == DC_ERR_STATE,
          "nor streamed nor read: nothing held");

    /* streamed, with the next request behind it; 100 Continue only once chosen */
    testReset(0);
    s_conn.holdsHeads = 1;
    testFeed("PUT /f HTTP/1.1\r\nHost: p4\r\nExpect: 100-continue\r\nContent-Length: 11\r\n\r\n", 0);
    CHECK(HttpConn_Next(&s_conn, 0) == 2 && HttpConn_Pending(&s_conn, &cap) == 0, "held: no 100 Continue yet");
    CHECK(HttpConn_StreamBody(&s_conn, 1) == DC_OK && s_conn.state == HTTP_CONN_STREAM, "chosen to be streamed");
    testSendAll(1);
    CHECK(strcmp(s_sent, "HTTP/1.1 100 Continue\r\n\r\n") == 0, "and now the client is asked to go on");
    testFeed("hello", 2);
    at = testDrain(body, at, 2);
    CHECK(at == 5 && s_conn.state == HTTP_CONN_STREAM && s_conn.inLength == s_conn.request.headLength,
          "a piece handed out and gone, the head kept");
    testFeed(" worldGET /n HTTP/1.1\r\nHost: p4\r\n\r\n", 3);
    at = testDrain(body, at, 3);
    body[at] = '\0';
    CHECK(strcmp(body, "hello world") == 0 && s_conn.state == HTTP_CONN_WAITING && s_conn.body.length == 0,
          "the rest handed out to its end, not past it: the request waits, its body empty");
    CHECK(HttpConn_Next(&s_conn, 3) == 1 && DcStr_Equal(s_conn.request.path, DC_STR("/f")), "the streamed request's head kept");
    testAnswer(200, "ok", 4);
    testSendAll(4);
    CHECK(HttpConn_Next(&s_conn, 5) == 1 && DcStr_Equal(s_conn.request.path, DC_STR("/n")),
          "the request that came right after the body read next");

    /* refused while held: the body never read, drained, the connection closed */
    testReset(0);
    s_conn.holdsHeads = 1;
    testFeed("PUT /f HTTP/1.1\r\nHost: p4\r\nContent-Length: 500000\r\n\r\nxx", 0);
    CHECK(HttpConn_Next(&s_conn, 0) == 2, "a body past the room is held too");
    testAnswer(403, "", 1);
    CHECK(strstr((const char *)s_conn.out, "Connection: close") != 0, "a refusal says close");
    testSendAll(1);
    CHECK(s_conn.state == HTTP_CONN_DRAIN && s_conn.wantsShutdown && s_conn.streamLeft == 500000 - 2,
          "and drains the rest of the body, what came already counted, its side to be shut");
    CHECK(HttpConn_Deadline(&s_conn, &since) == HTTP_CONN_DRAIN_MS && since == 1, "for two seconds at most");
    testFeed("abc", 2);
    CHECK(s_conn.state == HTTP_CONN_DRAIN && s_conn.inLength == 0 && s_conn.streamLeft == 500000 - 5 &&
              HttpConn_Next(&s_conn, 2) == 0 && HttpConn_Pending(&s_conn, &cap) == 0,
          "what comes dropped, nothing read from it, nothing to send");
    HttpConn_PeerClosed(&s_conn);
    CHECK(s_conn.state == HTTP_CONN_CLOSED, "closed once the client is gone");

    testReset(0);
    s_conn.holdsHeads = 1;
    testFeed("PUT /f HTTP/1.1\r\nHost: p4\r\nContent-Length: 4\r\n\r\nx", 0);
    (void)HttpConn_Next(&s_conn, 0);
    testAnswer(413, "", 1);
    testSendAll(1);
    testFeed("yz", 2);
    CHECK(s_conn.state == HTTP_CONN_DRAIN, "drained");
    testFeed("w", 2);
    CHECK(s_conn.state == HTTP_CONN_CLOSED, "until the whole body has come");

    testReset(0);
    s_conn.holdsHeads = 1;
    testFeed("PUT /f HTTP/1.1\r\nHost: p4\r\nContent-Length: 99999999999\r\n\r\n", 0);
    (void)HttpConn_Next(&s_conn, 0);
    testAnswer(413, "", 1);
    testSendAll(1);
    CHECK(s_conn.streamLeft == HTTP_CONN_DRAIN_MAX, "no more drained than HTTP_CONN_DRAIN_MAX");
    CHECK(HttpConn_Expire(&s_conn, 1 + HTTP_CONN_DRAIN_MS) == 1 && s_conn.state == HTTP_CONN_CLOSED,
          "nor for longer than HTTP_CONN_DRAIN_MS");

    testReset(0);
    s_conn.holdsHeads = 1;
    testFeed("PUT /f HTTP/1.1\r\nHost: p4\r\nContent-Length: 2\r\n\r\n{}", 0);
    (void)HttpConn_Next(&s_conn, 0);
    testAnswer(403, "", 1);
    testSendAll(1);
    CHECK(s_conn.state == HTTP_CONN_CLOSED && !s_conn.wantsShutdown, "a body all come already: closed at once");

    testReset(0);
    s_conn.holdsHeads = 1;
    testFeed("PUT /f HTTP/1.1\r\nHost: p4\r\nContent-Length: 500000\r\n\r\n", 0);
    (void)HttpConn_Next(&s_conn, 0);
    (void)HttpConn_ReadBody(&s_conn, 0);
    testSendAll(0);
    CHECK(strncmp(s_sent, "HTTP/1.1 413 ", 13) == 0 && s_conn.state == HTTP_CONN_DRAIN && s_conn.streamLeft == 500000,
          "read when it does not fit: 413, and the body drained");

    testReset(0);
    testFeed("PUT /f HTTP/1.1\r\nHost: p4\r\nContent-Length: 20000\r\n\r\nab", 0);
    (void)HttpConn_Next(&s_conn, 0);
    testSendAll(0);
    CHECK(strncmp(s_sent, "HTTP/1.1 413 ", 13) == 0 && s_conn.state == HTTP_CONN_DRAIN && s_conn.streamLeft == 20000 - 2,
          "a body too large where no head is held: 413 and drained too");

    /* the peer gone mid-body; a slow body past its deadline */
    testReset(0);
    s_conn.holdsHeads = 1;
    testFeed("PUT /f HTTP/1.1\r\nHost: p4\r\nContent-Length: 9\r\n\r\nabc", 0);
    (void)HttpConn_Next(&s_conn, 0);
    (void)HttpConn_StreamBody(&s_conn, 0);
    HttpConn_PeerClosed(&s_conn);
    CHECK(s_conn.state == HTTP_CONN_CLOSED, "the peer gone mid-body: closed");

    testReset(0);
    s_conn.holdsHeads = 1;
    testFeed("PUT /f HTTP/1.1\r\nHost: p4\r\nContent-Length: 9\r\n\r\nabc", 10);
    (void)HttpConn_Next(&s_conn, 10);
    (void)HttpConn_StreamBody(&s_conn, 10);
    CHECK(HttpConn_Deadline(&s_conn, &since) == HTTP_CONN_STREAM_MS && since == 10, "a streamed body's deadline");
    CHECK(HttpConn_Expire(&s_conn, 10 + HTTP_CONN_STREAM_MS - 1) == 0 &&
              HttpConn_Expire(&s_conn, 10 + HTTP_CONN_STREAM_MS) == 1,
          "two minutes for a MiB, then 408");
    testSendAll(10 + HTTP_CONN_STREAM_MS);
    CHECK(strncmp(s_sent, "HTTP/1.1 408 ", 13) == 0 && s_conn.state == HTTP_CONN_DRAIN && s_conn.streamLeft == 6,
          "408 sent, the rest of the body drained");

    testReset(0);
    testFeed("GET / HTTP/1.1\r\nHost: p4\r\n\r\n", 0);
    (void)HttpConn_Next(&s_conn, 0);
    testAnswer(200, "ok", 0);
    HttpConn_Lost(&s_conn);
    CHECK(s_conn.state == HTTP_CONN_CLOSED && HttpConn_Pending(&s_conn, &cap) == 0, "a send failed: closed at once");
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
    testSocketHandshake();
    testSocketSend();
    testSocketRefusals();
    testSocketTime();
    testSocketTexts();
    testPieced();
    testHeld();
    return Harness_Finish("http_conn");
}
