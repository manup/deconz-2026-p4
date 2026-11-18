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
   alone ends every state but WAITING. */

#include <string.h>
#include "fuzz.h"
#include "http_conn.h"

static HttpConn s_conn;
static const uint8_t s_body[] = "the answer's body, from where it lies";

static void fuzzFeed(FuzzInput *in, uint64_t nowMs)
{
    static const char *const pieces[] = {"GET / HTTP/1.1\r\nHost: p4\r\n\r\n", "GET /a HTTP/1.0\r\n\r\n", "HEAD /x HTTP/1.1\r\nHost: a\r\n\r\n",
                                         "PUT /b HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n\r\n", "body",
                                         "PUT /c HTTP/1.1\r\nHost: a\r\nExpect: 100-continue\r\nContent-Length: 2\r\n\r\n",
                                         "Connection: close\r\n", "GET / HTTP/1.1\r\n", "\r\n", "x", "Host : bad\r\n",
                                         "POST / HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n\r\n"};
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

static void fuzzCheck(void)
{
    const uint8_t *pending;
    uint32_t length;

    FUZZ_REQUIRE(s_conn.inLength <= HTTP_CONN_IN_MAX && s_conn.outSent <= s_conn.outLength &&
                 s_conn.outLength <= HTTP_CONN_OUT_MAX);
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

    for (steps = 0; steps < 300 && !Fuzz_AtEnd(&in); steps++)
    {
        switch (Fuzz_Byte(&in) % 7)
        {
        case 0:
        case 1:
            fuzzFeed(&in, nowMs);
            break;
        case 2:
            if (HttpConn_Next(&s_conn, nowMs))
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

            if (HttpConn_Answer(&s_conn, &answer, s_body, nowMs) == DC_OK)
                FUZZ_REQUIRE(s_conn.state == HTTP_CONN_WRITING);
            break;
        case 4:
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

    /* time alone ends every state but a request's wait for its answer */
    if (s_conn.state != HTTP_CONN_WAITING)
    {
        for (steps = 0; steps < 4 && s_conn.state != HTTP_CONN_CLOSED; steps++)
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
