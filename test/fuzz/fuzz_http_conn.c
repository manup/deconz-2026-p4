/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The connection machine under any sequence of octets read, requests taken, answers
   given, octets sent, time passing and the peer closing.

   Held: the input never holds more than its room; what is pending to send lies in the
   machine's buffer or in the answer's body; a request handed out is WAITING, its body
   inside the input; a closed connection reads, sends and hands out nothing; time
   alone ends every state but WAITING and HELD, a WebSocket's too once its peer reads
   nothing.
   A WebSocket handshake is among the pieces, and a quarter of the runs start from a
   socket it opened, so replay reaches the client's frames. Half the others hold heads:
   a held one is read, streamed or refused as the input says, a streamed body handed out
   in pieces never past its length nor into the next request. */

#include <string.h>
#include "fuzz.h"
#include "http_conn.h"

static HttpConn s_conn;
static const uint8_t s_body[] = "the answer's body, from where it lies";
static const char s_handshake[] = "GET /stats HTTP/1.1\r\nHost: a\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                  "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";

static void fuzzFeed(FuzzInput *in, uint64_t nowMs)
{
    static const char *const pieces[] = {"GET / HTTP/1.1\r\nHost: p4\r\n\r\n", "GET /a HTTP/1.0\r\n\r\n", "HEAD /x HTTP/1.1\r\nHost: a\r\n\r\n",
                                         "PUT /b HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n\r\n", "body",
                                         "PUT /f HTTP/1.1\r\nHost: a\r\nContent-Length: 40000\r\n\r\n",
                                         "PUT /c HTTP/1.1\r\nHost: a\r\nExpect: 100-continue\r\nContent-Length: 2\r\n\r\n",
                                         "Connection: close\r\n", "GET / HTTP/1.1\r\n", "\r\n", "x", "Host : bad\r\n",
                                         "POST / HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n\r\n",
                                         s_handshake};
    const char *piece = pieces[Fuzz_Byte(in) % (sizeof(pieces) / sizeof(pieces[0]))];
    uint32_t length = (uint32_t)strlen(piece);
    uint32_t cap;
    uint8_t *space = HttpConn_InSpace(&s_conn, &cap);

    if (!space)
        return;

    if (length > cap)
        length = cap;

    memcpy(space, piece, length);
    HttpConn_Received(&s_conn, length, nowMs);
}

/* A client's frame, of the opcodes and lengths that matter: one in eight unmasked, one
   in eight of an unknown opcode, so most are read rather than refused. */
static void fuzzFrame(FuzzInput *in, uint64_t nowMs)
{
    static const uint8_t opcodes[] = {HTTP_WS_OP_TEXT, HTTP_WS_OP_CONTINUATION, HTTP_WS_OP_BINARY, HTTP_WS_OP_PING,
                                      HTTP_WS_OP_TEXT, HTTP_WS_OP_PONG, HTTP_WS_OP_CLOSE, 0xb};
    static const uint8_t mask[4] = {9, 8, 7, 6};
    uint8_t choice = Fuzz_Byte(in);
    uint32_t length = Fuzz_Byte(in) % 130;
    uint32_t head;
    uint32_t cap;
    uint8_t *space = HttpConn_InSpace(&s_conn, &cap);
    uint32_t i;

    if (!space || cap < HTTP_WS_HEAD_MAX + length)
        return;

    if ((choice & 0x90) == 0x90)
        head = HttpWs_WriteHead(space, cap, opcodes[choice & 7], (choice & 0x08) == 0, length, 0);
    else
        head = HttpWs_WriteHead(space, cap, opcodes[choice & 7], (choice & 0x08) == 0, length, mask);

    /* a close's code, often a good one */
    for (i = 0; i < length; i++)
        space[head + i] = Fuzz_Byte(in);

    if (length >= 2 && (choice & 0x20) == 0)
    {
        space[head] = 0x03 ^ mask[0];
        space[head + 1] = 0xe8 ^ mask[1];
    }

    /* now and then only a part of it */
    if (choice & 0x40)
        HttpConn_Received(&s_conn, 1 + (head + length) / 2, nowMs);
    else
        HttpConn_Received(&s_conn, head + length, nowMs);
}

static void fuzzCheck(void)
{
    const uint8_t *pending;
    uint32_t length;

    FUZZ_REQUIRE(s_conn.inLength <= HTTP_CONN_IN_MAX && s_conn.outSent <= s_conn.outLength &&
                 s_conn.outLength <= HTTP_CONN_OUT_MAX);
    FUZZ_REQUIRE(s_conn.answerSent <= s_conn.answerLength &&
                 s_conn.pieceOffset + s_conn.pieceLength <= s_conn.answerLength &&
                 (s_conn.answerSent >= s_conn.pieceOffset || s_conn.answerBody == 0));
    pending = HttpConn_Pending(&s_conn, &length);

    if (pending)
    {
        FUZZ_REQUIRE(length > 0);
        FUZZ_REQUIRE((pending >= s_conn.out && pending + length <= s_conn.out + s_conn.outLength) ||
                     (pending >= s_body && pending + length <= s_body + sizeof(s_body)));
    }

    if (s_conn.state == HTTP_CONN_CLOSED)
        FUZZ_REQUIRE(!pending && !HttpConn_InSpace(&s_conn, &length));
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    FuzzInput in;
    HttpAnswer answer;
    uint64_t nowMs = 0;
    uint32_t length;
    uint32_t steps;

    Fuzz_Begin(&in, data, size);
    HttpConn_Init(&s_conn, nowMs);

    s_conn.holdsHeads = (uint8_t)(size > 0 && (data[0] & 0x04) != 0);

    if (size > 0 && (data[0] & 0x03) == 0)
    {
        memcpy(s_conn.in, s_handshake, sizeof(s_handshake) - 1);
        HttpConn_Received(&s_conn, (uint32_t)sizeof(s_handshake) - 1, nowMs);
        FUZZ_REQUIRE(HttpConn_Next(&s_conn, nowMs) == 1 && s_conn.request.wantsWebSocket);
        HttpAnswer_Init(&answer, 101, 1);
        FUZZ_REQUIRE(HttpConn_Upgrade(&s_conn, &answer, nowMs) == DC_OK);
    }

    for (steps = 0; steps < 300 && !Fuzz_AtEnd(&in); steps++)
    {
        switch (Fuzz_Byte(&in) % 9)
        {
        case 0:
        case 1:
            if (s_conn.state == HTTP_CONN_SOCKET)
                fuzzFrame(&in, nowMs);
            else
                fuzzFeed(&in, nowMs);
            break;
        case 7:
            if (s_conn.state == HTTP_CONN_SOCKET)
                fuzzFrame(&in, nowMs);
            else if (s_conn.state == HTTP_CONN_WAITING && s_conn.request.wantsWebSocket)
            {
                HttpAnswer_Init(&answer, 101, 1);
                FUZZ_REQUIRE(HttpConn_Upgrade(&s_conn, &answer, nowMs) == DC_OK);
                FUZZ_REQUIRE(s_conn.state == HTTP_CONN_SOCKET && !HttpConn_CanSend(&s_conn));
            }
            break;
        case 8:
            if (Fuzz_Byte(&in) % 16 == 0)
                HttpConn_Close(&s_conn, HTTP_WS_CLOSE_GOING_AWAY, nowMs);
            else if (HttpConn_CanSend(&s_conn) && (Fuzz_Byte(&in) & 1) == 0)
            {
                FUZZ_REQUIRE(HttpConn_SendFramePieced(&s_conn, HTTP_WS_OP_TEXT, 1u + Fuzz_Byte(&in), nowMs) == DC_OK);
                FUZZ_REQUIRE(!HttpConn_CanSend(&s_conn));
            }
            else if (HttpConn_CanSend(&s_conn))
            {
                FUZZ_REQUIRE(HttpConn_SendFrame(&s_conn, HTTP_WS_OP_TEXT, s_body, Fuzz_Byte(&in) % sizeof(s_body),
                                                nowMs) == DC_OK);
                FUZZ_REQUIRE(!HttpConn_CanSend(&s_conn));
            }
            else
                FUZZ_REQUIRE(HttpConn_SendFrame(&s_conn, HTTP_WS_OP_TEXT, s_body, 1, nowMs) == DC_ERR_STATE);
            break;
        case 2:
            if (s_conn.state == HTTP_CONN_STREAM)
            {
                const uint8_t *streamed = HttpConn_TakeStreamed(&s_conn, &length);
                uint64_t left = s_conn.streamLeft;

                FUZZ_REQUIRE(!streamed || (length > 0 && length <= left && streamed == s_conn.in + s_conn.request.headLength));
                if (streamed)
                {
                    length = 1u + Fuzz_Byte(&in) % length;
                    HttpConn_Streamed(&s_conn, length, nowMs);
                    FUZZ_REQUIRE(s_conn.streamLeft == left - length);
                    FUZZ_REQUIRE(s_conn.streamLeft > 0 || s_conn.state == HTTP_CONN_WAITING);
                }
            }
            else if (HttpConn_Next(&s_conn, nowMs) == 2)
            {
                FUZZ_REQUIRE(s_conn.state == HTTP_CONN_HELD && s_conn.holdsHeads);
                length = Fuzz_Byte(&in) % 3;
                if (length == 0)
                    FUZZ_REQUIRE(HttpConn_ReadBody(&s_conn, nowMs) == DC_OK);
                else if (length == 1)
                    FUZZ_REQUIRE(HttpConn_StreamBody(&s_conn, nowMs) == DC_OK && s_conn.state == HTTP_CONN_STREAM);
            }
            else if (s_conn.state == HTTP_CONN_WAITING)
            {
                FUZZ_REQUIRE(s_conn.state == HTTP_CONN_WAITING);
                FUZZ_REQUIRE(s_conn.body.length == 0 || ((const uint8_t *)s_conn.body.text >= s_conn.in &&
                                                         (const uint8_t *)s_conn.body.text + s_conn.body.length <=
                                                             s_conn.in + s_conn.inLength));
            }
            break;
        case 3:
            HttpAnswer_Init(&answer, (uint16_t)(200 + Fuzz_Byte(&in) % 4 * 100), Fuzz_Byte(&in) & 1);
            answer.contentLength = Fuzz_Byte(&in) % sizeof(s_body);

            /* now and then its body in pieces, as the http actor gives one from its store */
            if ((Fuzz_Byte(&in) & 1) == 0 && HttpConn_Answer(&s_conn, &answer, s_body, nowMs) == DC_OK)
                FUZZ_REQUIRE(s_conn.state == HTTP_CONN_WRITING);
            else if (HttpConn_AnswerPieced(&s_conn, &answer, nowMs) == DC_OK)
                FUZZ_REQUIRE(s_conn.state == HTTP_CONN_WRITING);
            break;
        case 4:
            if (HttpConn_NeedsPiece(&s_conn, &length))
            {
                FUZZ_REQUIRE(length < s_conn.answerLength);
                length = Fuzz_Byte(&in) % sizeof(s_body);
                HttpConn_GivePiece(&s_conn, s_body + length, 1u + Fuzz_Byte(&in) % (sizeof(s_body) - length));
            }

            if (HttpConn_Pending(&s_conn, &length))
                HttpConn_Sent(&s_conn, 1 + Fuzz_Byte(&in) % length, nowMs);
            break;
        case 5:
            nowMs += (uint64_t)Fuzz_Byte(&in) * 500u;
            HttpConn_Expire(&s_conn, nowMs);
            break;
        default:
            if (Fuzz_Byte(&in) % 8 == 0)
                HttpConn_PeerClosed(&s_conn);
            break;
        }

        fuzzCheck();
    }

    /* time alone ends every state but a request's wait for its answer or its caller's choice */
    if (s_conn.state != HTTP_CONN_WAITING && s_conn.state != HTTP_CONN_HELD)
    {
        for (steps = 0; steps < 8 && s_conn.state != HTTP_CONN_CLOSED; steps++)
        {
            nowMs += HTTP_CONN_WRITE_MS;

            /* what is pending is never taken: a peer that reads nothing */
            if (!HttpConn_Expire(&s_conn, nowMs) && s_conn.state == HTTP_CONN_HEAD)
                break;
        }

        FUZZ_REQUIRE(s_conn.state == HTTP_CONN_CLOSED || s_conn.state == HTTP_CONN_WAITING);
    }

    return 0;
}
