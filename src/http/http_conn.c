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
#include "http_conn.h"

static void httpConnEnter(HttpConn *conn, HttpConnState state, uint64_t nowMs)
{
    conn->state = state;
    conn->sinceMs = nowMs;
}

void HttpConn_Init(HttpConn *conn, uint64_t nowMs)
{
    conn->inLength = 0;
    conn->outLength = 0;
    conn->outSent = 0;
    conn->answerBody = 0;
    conn->answerLength = 0;
    conn->answerSent = 0;
    conn->closeAfter = 0;
    conn->body = DcStr_Make(0, 0);
    Dc_memset(&conn->stats, 0, (uint32_t)sizeof(conn->stats));
    httpConnEnter(conn, HTTP_CONN_HEAD, nowMs);
}

uint8_t *HttpConn_InSpace(HttpConn *conn, uint32_t *cap)
{
    *cap = 0;

    if (conn->state != HTTP_CONN_HEAD && conn->state != HTTP_CONN_BODY)
        return 0;

    *cap = HTTP_CONN_IN_MAX - conn->inLength;

    if (*cap == 0)
        return 0;

    return conn->in + conn->inLength;
}

void HttpConn_Received(HttpConn *conn, uint32_t count, uint64_t nowMs)
{
    (void)nowMs;

    if (count > HTTP_CONN_IN_MAX - conn->inLength)
        count = HTTP_CONN_IN_MAX - conn->inLength;

    conn->inLength += count;
}

void HttpConn_PeerClosed(HttpConn *conn)
{
    /* a request under way is still answered; one not read whole is dropped */
    if (conn->state == HTTP_CONN_HEAD || conn->state == HTTP_CONN_BODY)
        conn->state = HTTP_CONN_CLOSED;
    else
        conn->closeAfter = 1;
}

/* An answer of status and no body, written here; the connection closes after it. */
static void httpConnRefuse(HttpConn *conn, uint16_t status, uint64_t nowMs)
{
    HttpAnswer answer;
    U_SStream ss;

    HttpAnswer_Init(&answer, status, 0);
    conn->outLength = 0;
    conn->outSent = 0;
    U_sstream_init(&ss, conn->out, HTTP_CONN_OUT_MAX);

    if (Http_WriteHead(&ss, &answer) == DC_OK)
        conn->outLength = U_sstream_pos(&ss);

    conn->answerBody = 0;
    conn->answerLength = 0;
    conn->answerSent = 0;
    conn->closeAfter = 1;
    conn->stats.refused++;
    httpConnEnter(conn, HTTP_CONN_WRITING, nowMs);
}

static uint16_t httpConnStatus(HttpParse result)
{
    if (result == HTTP_PARSE_TOO_LARGE)
        return 431;

    if (result == HTTP_PARSE_NOT_IMPLEMENTED)
        return 501;

    if (result == HTTP_PARSE_VERSION)
        return 505;

    return 400;
}

/* A head read whole: on to its body, or to its answer. */
static int httpConnHeadDone(HttpConn *conn, uint64_t nowMs)
{
    static const char continued[] = "HTTP/1.1 100 Continue\r\n\r\n";

    conn->stats.requests++;

    /* chunked bodies come with the REST API's writes */
    if (conn->request.isChunked)
    {
        httpConnRefuse(conn, 501, nowMs);
        return 0;
    }

    if (conn->request.hasContentLength && conn->request.contentLength > 0)
    {
        if (conn->request.contentLength > HTTP_CONN_IN_MAX - conn->request.headLength)
        {
            httpConnRefuse(conn, 413, nowMs);
            return 0;
        }

        if (conn->request.expectsContinue && conn->inLength == conn->request.headLength)
        {
            Dc_memcpy(conn->out, continued, sizeof(continued) - 1);
            conn->outLength = sizeof(continued) - 1;
            conn->outSent = 0;
        }

        httpConnEnter(conn, HTTP_CONN_BODY, nowMs);
        return 1;
    }

    conn->body = DcStr_Make((const char *)conn->in + conn->request.headLength, 0);
    httpConnEnter(conn, HTTP_CONN_WAITING, nowMs);
    return 1;
}

int HttpConn_Next(HttpConn *conn, uint64_t nowMs)
{
    HttpParse result;

    if (conn->state == HTTP_CONN_HEAD)
    {
        if (conn->inLength == 0)
            return 0;

        result = Http_ParseHead(conn->in, conn->inLength, &conn->request);

        if (result == HTTP_PARSE_MORE)
        {
            if (conn->inLength == HTTP_CONN_IN_MAX)
                httpConnRefuse(conn, 431, nowMs);

            return 0;
        }

        if (result != HTTP_PARSE_DONE)
        {
            httpConnRefuse(conn, httpConnStatus(result), nowMs);
            return 0;
        }

        if (!httpConnHeadDone(conn, nowMs))
            return 0;
    }

    if (conn->state == HTTP_CONN_BODY)
    {
        if (conn->inLength - conn->request.headLength < conn->request.contentLength)
            return 0;

        conn->body = DcStr_Make((const char *)conn->in + conn->request.headLength, (uint32_t)conn->request.contentLength);
        httpConnEnter(conn, HTTP_CONN_WAITING, nowMs);
    }

    return conn->state == HTTP_CONN_WAITING;
}

DcStatus HttpConn_Answer(HttpConn *conn, const HttpAnswer *answer, const uint8_t *body, uint64_t nowMs)
{
    HttpAnswer head;
    U_SStream ss;

    if (conn->state != HTTP_CONN_WAITING)
        return DC_ERR_STATE;

    head = *answer;
    head.keepAlive = answer->keepAlive && conn->request.keepAlive && !conn->closeAfter;

    /* a 100 Continue not sent yet goes first */
    if (conn->outSent == conn->outLength)
    {
        conn->outLength = 0;
        conn->outSent = 0;
    }

    U_sstream_init(&ss, conn->out + conn->outLength, HTTP_CONN_OUT_MAX - conn->outLength);

    if (Http_WriteHead(&ss, &head) != DC_OK)
        return DC_ERR_NO_SPACE;

    conn->outLength += U_sstream_pos(&ss);
    conn->answerBody = 0;
    conn->answerLength = 0;
    conn->answerSent = 0;

    if (body && conn->request.method != HTTP_METHOD_HEAD)
    {
        conn->answerBody = body;
        conn->answerLength = (uint32_t)answer->contentLength;
    }

    conn->closeAfter = !head.keepAlive;
    httpConnEnter(conn, HTTP_CONN_WRITING, nowMs);
    return DC_OK;
}

const uint8_t *HttpConn_Pending(const HttpConn *conn, uint32_t *length)
{
    *length = 0;

    if (conn->state == HTTP_CONN_CLOSED)
        return 0;

    if (conn->outSent < conn->outLength)
    {
        *length = conn->outLength - conn->outSent;
        return conn->out + conn->outSent;
    }

    if (conn->state == HTTP_CONN_WRITING && conn->answerSent < conn->answerLength)
    {
        *length = conn->answerLength - conn->answerSent;
        return conn->answerBody + conn->answerSent;
    }

    return 0;
}

/* The answer sent whole: the request leaves the input, and the next one is read. */
static void httpConnFinish(HttpConn *conn, uint64_t nowMs)
{
    uint32_t used;
    uint32_t i;

    if (conn->closeAfter)
    {
        conn->state = HTTP_CONN_CLOSED;
        return;
    }

    used = conn->request.headLength + conn->body.length;

    if (used > conn->inLength)
        used = conn->inLength;

    /* forward, as the octets move down */
    for (i = used; i < conn->inLength; i++)
        conn->in[i - used] = conn->in[i];

    conn->inLength -= used;
    conn->outLength = 0;
    conn->outSent = 0;
    conn->answerBody = 0;
    conn->answerLength = 0;
    conn->answerSent = 0;
    conn->body = DcStr_Make(0, 0);
    httpConnEnter(conn, HTTP_CONN_HEAD, nowMs);
}

void HttpConn_Sent(HttpConn *conn, uint32_t count, uint64_t nowMs)
{
    uint32_t part;

    part = conn->outLength - conn->outSent;

    if (part > count)
        part = count;

    conn->outSent += part;
    count -= part;

    if (conn->state == HTTP_CONN_WRITING)
    {
        part = conn->answerLength - conn->answerSent;

        if (part > count)
            part = count;

        conn->answerSent += part;

        if (conn->outSent == conn->outLength && conn->answerSent == conn->answerLength)
            httpConnFinish(conn, nowMs);
    }
}

int HttpConn_Expire(HttpConn *conn, uint64_t nowMs)
{
    uint64_t since;
    uint32_t limit;

    limit = HttpConn_Deadline(conn, &since);

    if (limit == 0 || nowMs - since < limit)
        return 0;

    conn->stats.timeouts++;

    /* idle between requests: closed without a word, as a server may */
    if (conn->state == HTTP_CONN_HEAD && conn->inLength == 0)
        conn->state = HTTP_CONN_CLOSED;
    else if (conn->state == HTTP_CONN_HEAD || conn->state == HTTP_CONN_BODY)
        httpConnRefuse(conn, 408, nowMs);
    else
        conn->state = HTTP_CONN_CLOSED;

    return 1;
}

uint32_t HttpConn_Deadline(const HttpConn *conn, uint64_t *sinceMs)
{
    *sinceMs = conn->sinceMs;

    if (conn->state == HTTP_CONN_HEAD)
        return HTTP_CONN_HEAD_MS;

    if (conn->state == HTTP_CONN_BODY)
        return HTTP_CONN_BODY_MS;

    if (conn->state == HTTP_CONN_WRITING)
        return HTTP_CONN_WRITE_MS;

    return 0;
}
