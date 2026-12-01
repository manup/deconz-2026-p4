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

/* No body to send, the caller's or in pieces. */
static void httpConnNoBody(HttpConn *conn)
{
    conn->answerBody = 0;
    conn->answerLength = 0;
    conn->answerSent = 0;
    conn->pieceOffset = 0;
    conn->pieceLength = 0;
    conn->isPieced = 0;
}

/* A body of length, the caller's whole at body, or in pieces it gives as they are asked for. */
static void httpConnBody(HttpConn *conn, const uint8_t *body, uint32_t length, int isPieced)
{
    httpConnNoBody(conn);

    if (length == 0 || (!body && !isPieced))
        return;

    conn->answerBody = body;
    conn->answerLength = length;
    conn->isPieced = (uint8_t)isPieced;

    if (!isPieced)
        conn->pieceLength = length;
}

static int httpConnHasBody(const HttpConn *conn)
{
    return (conn->answerBody != 0 || conn->isPieced) && conn->answerSent < conn->answerLength;
}

void HttpConn_Init(HttpConn *conn, uint64_t nowMs)
{
    conn->inLength = 0;
    conn->outLength = 0;
    conn->outSent = 0;
    httpConnNoBody(conn);
    conn->closeAfter = 0;
    conn->holdsHeads = 0;
    conn->streamLeft = 0;
    conn->wantsShutdown = 0;
    conn->isFragmented = 0;
    conn->hasPong = 0;
    conn->hasPing = 0;
    conn->closeCode = 0;
    conn->isCloseWritten = 0;
    conn->pongLength = 0;
    conn->hasText = 0;
    conn->textLength = 0;
    conn->body = DcStr_Make(0, 0);
    Dc_memset(&conn->stats, 0, (uint32_t)sizeof(conn->stats));
    httpConnEnter(conn, HTTP_CONN_HEAD, nowMs);
}

uint8_t *HttpConn_InSpace(HttpConn *conn, uint32_t *cap)
{
    *cap = 0;

    /* a WebSocket closing reads no more */
    if (conn->state == HTTP_CONN_SOCKET && conn->closeCode != 0)
        return 0;

    /* what is drained is dropped as it comes */
    if (conn->state == HTTP_CONN_DRAIN)
        conn->inLength = 0;

    if (conn->state != HTTP_CONN_HEAD && conn->state != HTTP_CONN_BODY && conn->state != HTTP_CONN_SOCKET &&
        conn->state != HTTP_CONN_STREAM && conn->state != HTTP_CONN_DRAIN)
        return 0;

    *cap = HTTP_CONN_IN_MAX - conn->inLength;

    if (*cap == 0)
        return 0;

    return conn->in + conn->inLength;
}

void HttpConn_Received(HttpConn *conn, uint32_t count, uint64_t nowMs)
{
    (void)nowMs;

    /* drained: dropped, and once all of the body has come, nothing more to wait for */
    if (conn->state == HTTP_CONN_DRAIN)
    {
        conn->inLength = 0;

        if (count >= conn->streamLeft)
            conn->state = HTTP_CONN_CLOSED;
        else
            conn->streamLeft -= count;

        return;
    }

    if (count > HTTP_CONN_IN_MAX - conn->inLength)
        count = HTTP_CONN_IN_MAX - conn->inLength;

    conn->inLength += count;
}

int HttpConn_TakeText(HttpConn *conn, DcStr *text)
{
    if (!conn->hasText)
        return 0;

    conn->hasText = 0;
    *text = DcStr_Make((const char *)conn->text, conn->textLength);
    return 1;
}

void HttpConn_PeerClosed(HttpConn *conn)
{
    /* a request under way is still answered; one not read whole is dropped, as is a
       WebSocket, which has no one left to send to */
    if (conn->state == HTTP_CONN_HEAD || conn->state == HTTP_CONN_BODY || conn->state == HTTP_CONN_SOCKET ||
        conn->state == HTTP_CONN_STREAM || conn->state == HTTP_CONN_DRAIN)
        conn->state = HTTP_CONN_CLOSED;
    else
        conn->closeAfter = 1;
}

/* The octets of the request's body still to come from the client, when its head is read
   and its body is not, or not wholly; at most HTTP_CONN_DRAIN_MAX, what is drained. */
static uint64_t httpConnUnread(const HttpConn *conn)
{
    uint64_t there = conn->inLength - conn->request.headLength;
    uint64_t left = conn->request.contentLength;

    if (conn->state == HTTP_CONN_STREAM)
        left = conn->streamLeft;
    else if (conn->state != HTTP_CONN_HELD && conn->state != HTTP_CONN_BODY)
        return 0;

    if (there >= left)
        return 0;

    if (left - there > HTTP_CONN_DRAIN_MAX)
        return HTTP_CONN_DRAIN_MAX;

    return left - there;
}

/* An answer of status and no body, written here; the connection closes after it, the
   rest of a body begun drained. */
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

    httpConnNoBody(conn);
    conn->closeAfter = 1;
    conn->streamLeft = httpConnUnread(conn);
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

/* A 100 Continue the client asked for, when none of the body has come yet. */
static void httpConnContinue(HttpConn *conn)
{
    static const char continued[] = "HTTP/1.1 100 Continue\r\n\r\n";

    if (conn->request.expectsContinue && conn->inLength == conn->request.headLength)
    {
        Dc_memcpy(conn->out, continued, sizeof(continued) - 1);
        conn->outLength = sizeof(continued) - 1;
        conn->outSent = 0;
    }
}

/* A body to read and keep: 0 and refused when it does not fit. */
static int httpConnToBody(HttpConn *conn, uint64_t nowMs)
{
    /* refused as a body being read, so what of it comes is drained */
    if (conn->request.contentLength > HTTP_CONN_IN_MAX - conn->request.headLength)
    {
        conn->state = HTTP_CONN_BODY;
        httpConnRefuse(conn, 413, nowMs);
        return 0;
    }

    httpConnContinue(conn);
    httpConnEnter(conn, HTTP_CONN_BODY, nowMs);
    return 1;
}

/* A head read whole: on to its body, held for the caller, or to its answer. */
static int httpConnHeadDone(HttpConn *conn, uint64_t nowMs)
{
    conn->stats.requests++;

    /* chunked bodies come with the REST API's writes */
    if (conn->request.isChunked)
    {
        httpConnRefuse(conn, 501, nowMs);
        return 0;
    }

    if (conn->request.hasContentLength && conn->request.contentLength > 0)
    {
        if (conn->holdsHeads)
        {
            httpConnEnter(conn, HTTP_CONN_HELD, nowMs);
            return 1;
        }

        return httpConnToBody(conn, nowMs);
    }

    conn->body = DcStr_Make((const char *)conn->in + conn->request.headLength, 0);
    httpConnEnter(conn, HTTP_CONN_WAITING, nowMs);
    return 1;
}

/* count octets of the input at at gone, those after them moved down. */
static void httpConnCut(HttpConn *conn, uint32_t at, uint32_t count)
{
    uint32_t i;

    if (count > conn->inLength - at)
        count = conn->inLength - at;

    /* forward, as the octets move down */
    for (i = at + count; i < conn->inLength; i++)
        conn->in[i - count] = conn->in[i];

    conn->inLength -= count;
}

/* The first count octets of the input gone. */
static void httpConnConsume(HttpConn *conn, uint32_t count)
{
    httpConnCut(conn, 0, count);
}

static int httpConnInFlight(const HttpConn *conn)
{
    return conn->outSent < conn->outLength || httpConnHasBody(conn);
}

/* A WebSocket refusing what it read: the input dropped, a close of code to send. */
static void httpConnRefuseFrame(HttpConn *conn, uint16_t code)
{
    conn->stats.framesRefused++;
    conn->inLength = 0;

    if (conn->closeCode == 0)
        conn->closeCode = code;
}

/* What one whole frame from the client asks: a pong, a close, or nothing. 0 when it
   breaks the protocol, and the connection is then closing. */
static int httpConnTakeFrame(HttpConn *conn, const HttpWsFrame *frame, const uint8_t *payload)
{
    uint32_t length = (uint32_t)frame->payloadLength;
    uint16_t code = HTTP_WS_CLOSE_NORMAL;
    uint32_t i;

    conn->stats.framesRead++;

    switch (frame->opcode)
    {
    case HTTP_WS_OP_PING:
        /* only the latest ping needs its pong (RFC 6455 §5.5.3) */
        for (i = 0; i < length; i++)
            conn->pong[i] = payload[i];

        conn->pongLength = length;
        conn->hasPong = 1;
        return 1;

    case HTTP_WS_OP_PONG:
        return 1;

    case HTTP_WS_OP_CLOSE:
        if (length == 1)
            break;

        if (length >= 2)
            code = (uint16_t)(payload[0] << 8 | payload[1]);

        if (!HttpWs_IsCloseCode(code))
            break;

        /* the peer's code given back, and nothing more read */
        conn->closeCode = code;
        conn->inLength = 0;
        return 0;

    case HTTP_WS_OP_CONTINUATION:
        if (!conn->isFragmented)
            break;

        conn->isFragmented = !frame->isFinal;
        return 1;

    default:
        if (conn->isFragmented)
            break;

        conn->isFragmented = !frame->isFinal;

        if (frame->opcode == HTTP_WS_OP_TEXT && frame->isFinal && length > 0 && length <= HTTP_CONN_TEXT_MAX)
        {
            for (i = 0; i < length; i++)
                conn->text[i] = payload[i];

            conn->textLength = length;
            conn->hasText = 1;
        }
        else
        {
            conn->stats.textsIgnored++;
        }

        return 1;
    }

    httpConnRefuseFrame(conn, HTTP_WS_CLOSE_PROTOCOL);
    return 0;
}

/* The client's frames that are there whole, each taken and dropped from the input. */
static void httpConnReadFrames(HttpConn *conn)
{
    HttpWsFrame frame;
    HttpWsParse result;
    uint32_t total;

    while (conn->closeCode == 0 && conn->inLength > 0 && !conn->hasText)
    {
        result = HttpWs_ParseHead(conn->in, conn->inLength, &frame);

        if (result == HTTP_WS_PARSE_BAD || (result == HTTP_WS_PARSE_DONE && !frame.isMasked))
        {
            /* a client's frames are masked (RFC 6455 §5.1) */
            httpConnRefuseFrame(conn, HTTP_WS_CLOSE_PROTOCOL);
            return;
        }

        if (result == HTTP_WS_PARSE_MORE)
        {
            if (conn->inLength == HTTP_CONN_IN_MAX)
                httpConnRefuseFrame(conn, HTTP_WS_CLOSE_TOO_BIG);

            return;
        }

        if (frame.payloadLength > HTTP_CONN_IN_MAX - frame.headLength)
        {
            httpConnRefuseFrame(conn, HTTP_WS_CLOSE_TOO_BIG);
            return;
        }

        total = frame.headLength + (uint32_t)frame.payloadLength;

        if (conn->inLength < total)
            return;

        HttpWs_Unmask(conn->in + frame.headLength, (uint32_t)frame.payloadLength, frame.mask);

        if (!httpConnTakeFrame(conn, &frame, conn->in + frame.headLength))
            return;

        httpConnConsume(conn, total);
    }
}

/* A control frame appended to what is to be sent. */
static void httpConnPutControl(HttpConn *conn, uint8_t opcode, const uint8_t *payload, uint32_t length)
{
    uint32_t head;
    uint32_t i;

    head = HttpWs_WriteHead(conn->out + conn->outLength, HTTP_CONN_OUT_MAX - conn->outLength, opcode, 1, length, 0);

    if (head == 0 || HTTP_CONN_OUT_MAX - conn->outLength - head < length)
        return;

    conn->outLength += head;

    for (i = 0; i < length; i++)
        conn->out[conn->outLength + i] = payload[i];

    conn->outLength += length;
}

/* Between frames: the pong, the ping and the close waiting are written, and a close
   once sent ends the connection. */
static void httpConnFlush(HttpConn *conn, uint64_t nowMs)
{
    uint8_t code[2];

    if (conn->state != HTTP_CONN_SOCKET || httpConnInFlight(conn))
        return;

    if (conn->isCloseWritten)
    {
        conn->state = HTTP_CONN_CLOSED;
        return;
    }

    conn->outLength = 0;
    conn->outSent = 0;
    httpConnNoBody(conn);

    if (conn->hasPong)
        httpConnPutControl(conn, HTTP_WS_OP_PONG, conn->pong, conn->pongLength);

    if (conn->hasPing)
    {
        httpConnPutControl(conn, HTTP_WS_OP_PING, 0, 0);
        conn->stats.pings++;
    }

    if (conn->closeCode != 0)
    {
        code[0] = (uint8_t)(conn->closeCode >> 8);
        code[1] = (uint8_t)conn->closeCode;
        httpConnPutControl(conn, HTTP_WS_OP_CLOSE, code, 2);
        conn->isCloseWritten = 1;
    }

    conn->hasPong = 0;
    conn->hasPing = 0;

    if (conn->outLength > 0)
        conn->sinceMs = nowMs;
}

int HttpConn_Next(HttpConn *conn, uint64_t nowMs)
{
    HttpParse result;

    if (conn->state == HTTP_CONN_SOCKET)
    {
        httpConnReadFrames(conn);
        httpConnFlush(conn, nowMs);
        return 0;
    }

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

    if (conn->state == HTTP_CONN_HELD)
        return 2;

    if (conn->state == HTTP_CONN_BODY)
    {
        if (conn->inLength - conn->request.headLength < conn->request.contentLength)
            return 0;

        conn->body = DcStr_Make((const char *)conn->in + conn->request.headLength, (uint32_t)conn->request.contentLength);
        httpConnEnter(conn, HTTP_CONN_WAITING, nowMs);
    }

    return conn->state == HTTP_CONN_WAITING;
}

DcStatus HttpConn_ReadBody(HttpConn *conn, uint64_t nowMs)
{
    if (conn->state != HTTP_CONN_HELD)
        return DC_ERR_STATE;

    (void)httpConnToBody(conn, nowMs);
    return DC_OK;
}

DcStatus HttpConn_StreamBody(HttpConn *conn, uint64_t nowMs)
{
    if (conn->state != HTTP_CONN_HELD)
        return DC_ERR_STATE;

    httpConnContinue(conn);
    conn->streamLeft = conn->request.contentLength;
    httpConnEnter(conn, HTTP_CONN_STREAM, nowMs);
    return DC_OK;
}

const uint8_t *HttpConn_TakeStreamed(const HttpConn *conn, uint32_t *length)
{
    uint32_t there;

    *length = 0;

    if (conn->state != HTTP_CONN_STREAM || conn->inLength <= conn->request.headLength)
        return 0;

    there = conn->inLength - conn->request.headLength;

    if (there > conn->streamLeft)
        there = (uint32_t)conn->streamLeft;

    *length = there;
    return conn->in + conn->request.headLength;
}

void HttpConn_Streamed(HttpConn *conn, uint32_t count, uint64_t nowMs)
{
    uint32_t head = conn->request.headLength;

    if (conn->state != HTTP_CONN_STREAM || conn->inLength < head)
        return;

    if (count > conn->inLength - head)
        count = conn->inLength - head;

    if (count > conn->streamLeft)
        count = (uint32_t)conn->streamLeft;

    /* the octets after them move down to the head's end, which the request's views keep */
    httpConnCut(conn, head, count);
    conn->streamLeft -= count;

    if (conn->streamLeft == 0)
    {
        conn->body = DcStr_Make((const char *)conn->in + head, 0);
        httpConnEnter(conn, HTTP_CONN_WAITING, nowMs);
    }
}

static DcStatus httpConnAnswer(HttpConn *conn, const HttpAnswer *answer, const uint8_t *body, int isPieced,
                               uint64_t nowMs)
{
    HttpAnswer head;
    U_SStream ss;

    if (conn->state != HTTP_CONN_WAITING && conn->state != HTTP_CONN_HELD)
        return DC_ERR_STATE;

    /* a body never read cannot be told from the next request: drained once the answer is
       sent, what of it came already counted */
    if (conn->state == HTTP_CONN_HELD)
    {
        conn->closeAfter = 1;
        conn->streamLeft = httpConnUnread(conn);
    }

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
    httpConnNoBody(conn);

    if (conn->request.method != HTTP_METHOD_HEAD)
        httpConnBody(conn, body, (uint32_t)answer->contentLength, isPieced);

    conn->closeAfter = !head.keepAlive;
    httpConnEnter(conn, HTTP_CONN_WRITING, nowMs);
    return DC_OK;
}

DcStatus HttpConn_Answer(HttpConn *conn, const HttpAnswer *answer, const uint8_t *body, uint64_t nowMs)
{
    return httpConnAnswer(conn, answer, body, 0, nowMs);
}

DcStatus HttpConn_AnswerPieced(HttpConn *conn, const HttpAnswer *answer, uint64_t nowMs)
{
    return httpConnAnswer(conn, answer, 0, 1, nowMs);
}

DcStatus HttpConn_Upgrade(HttpConn *conn, const HttpAnswer *answer, uint64_t nowMs)
{
    U_SStream ss;

    if (conn->state != HTTP_CONN_WAITING)
        return DC_ERR_STATE;

    U_sstream_init(&ss, conn->out, HTTP_CONN_OUT_MAX);

    if (Http_WriteHead(&ss, answer) != DC_OK)
        return DC_ERR_NO_SPACE;

    conn->outLength = U_sstream_pos(&ss);
    conn->outSent = 0;
    httpConnNoBody(conn);
    httpConnConsume(conn, conn->request.headLength + conn->body.length);
    conn->body = DcStr_Make(0, 0);
    conn->closeAfter = 0;
    httpConnEnter(conn, HTTP_CONN_SOCKET, nowMs);
    return DC_OK;
}

int HttpConn_CanSend(const HttpConn *conn)
{
    return conn->state == HTTP_CONN_SOCKET && conn->closeCode == 0 && !httpConnInFlight(conn);
}

static DcStatus httpConnSendFrame(HttpConn *conn, uint8_t opcode, const uint8_t *payload, uint32_t length,
                                  int isPieced, uint64_t nowMs)
{
    if (!HttpConn_CanSend(conn))
        return DC_ERR_STATE;

    conn->outLength = HttpWs_WriteHead(conn->out, HTTP_CONN_OUT_MAX, opcode, 1, length, 0);
    conn->outSent = 0;
    httpConnBody(conn, payload, length, isPieced);
    conn->sinceMs = nowMs;
    return DC_OK;
}

DcStatus HttpConn_SendFrame(HttpConn *conn, uint8_t opcode, const uint8_t *payload, uint32_t length, uint64_t nowMs)
{
    return httpConnSendFrame(conn, opcode, payload, length, 0, nowMs);
}

DcStatus HttpConn_SendFramePieced(HttpConn *conn, uint8_t opcode, uint32_t length, uint64_t nowMs)
{
    return httpConnSendFrame(conn, opcode, 0, length, 1, nowMs);
}

int HttpConn_HoldsBody(const HttpConn *conn)
{
    return httpConnHasBody(conn);
}

int HttpConn_NeedsPiece(const HttpConn *conn, uint32_t *offset)
{
    if ((conn->state != HTTP_CONN_WRITING && conn->state != HTTP_CONN_SOCKET) || !conn->isPieced ||
        conn->answerSent >= conn->answerLength || conn->answerSent < conn->pieceOffset + conn->pieceLength)
        return 0;

    *offset = conn->answerSent;
    return 1;
}

void HttpConn_GivePiece(HttpConn *conn, const uint8_t *piece, uint32_t length)
{
    uint32_t offset;

    if (!HttpConn_NeedsPiece(conn, &offset))
        return;

    if (length > conn->answerLength - offset)
        length = conn->answerLength - offset;

    conn->answerBody = piece;
    conn->pieceOffset = offset;
    conn->pieceLength = length;
}

void HttpConn_Lost(HttpConn *conn)
{
    conn->state = HTTP_CONN_CLOSED;
}

void HttpConn_Close(HttpConn *conn, uint16_t code, uint64_t nowMs)
{
    if (conn->state != HTTP_CONN_SOCKET)
    {
        conn->state = HTTP_CONN_CLOSED;
        return;
    }

    if (conn->closeCode == 0)
        conn->closeCode = code;

    httpConnFlush(conn, nowMs);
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

    /* the body, as far as its piece goes; the next piece asked for (HttpConn_NeedsPiece) */
    if ((conn->state == HTTP_CONN_WRITING || conn->state == HTTP_CONN_SOCKET) && conn->answerBody != 0 &&
        conn->answerSent < conn->pieceOffset + conn->pieceLength)
    {
        *length = conn->pieceOffset + conn->pieceLength - conn->answerSent;
        return conn->answerBody + (conn->answerSent - conn->pieceOffset);
    }

    return 0;
}

/* The answer sent whole: the request leaves the input, and the next one is read. */
static void httpConnFinish(HttpConn *conn, uint64_t nowMs)
{
    if (conn->closeAfter && conn->streamLeft > 0)
    {
        conn->wantsShutdown = 1;
        conn->inLength = 0;
        httpConnEnter(conn, HTTP_CONN_DRAIN, nowMs);
        return;
    }

    if (conn->closeAfter)
    {
        conn->state = HTTP_CONN_CLOSED;
        return;
    }

    httpConnConsume(conn, conn->request.headLength + conn->body.length);
    conn->outLength = 0;
    conn->outSent = 0;
    httpConnNoBody(conn);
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

    if (conn->state == HTTP_CONN_SOCKET)
    {
        part = conn->pieceOffset + conn->pieceLength - conn->answerSent;

        if (conn->answerSent > conn->pieceOffset + conn->pieceLength)
            part = 0;

        if (part > count)
            part = count;

        conn->answerSent += part;

        /* a frame sent whole: the socket idle from now, and what waited goes */
        if (!httpConnInFlight(conn))
        {
            conn->sinceMs = nowMs;
            httpConnFlush(conn, nowMs);
        }

        return;
    }

    if (conn->state == HTTP_CONN_WRITING)
    {
        part = conn->pieceOffset + conn->pieceLength - conn->answerSent;

        if (conn->answerSent > conn->pieceOffset + conn->pieceLength)
            part = 0;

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

    if (conn->state == HTTP_CONN_SOCKET && !httpConnInFlight(conn))
    {
        conn->hasPing = 1;
        conn->sinceMs = nowMs;
        httpConnFlush(conn, nowMs);
        return 0;
    }

    conn->stats.timeouts++;

    /* idle between requests: closed without a word, as a server may */
    if (conn->state == HTTP_CONN_HEAD && conn->inLength == 0)
        conn->state = HTTP_CONN_CLOSED;
    else if (conn->state == HTTP_CONN_HEAD || conn->state == HTTP_CONN_BODY || conn->state == HTTP_CONN_STREAM)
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

    if (conn->state == HTTP_CONN_STREAM)
        return HTTP_CONN_STREAM_MS;

    if (conn->state == HTTP_CONN_DRAIN)
        return HTTP_CONN_DRAIN_MS;

    if (conn->state == HTTP_CONN_WRITING)
        return HTTP_CONN_WRITE_MS;

    if (conn->state == HTTP_CONN_SOCKET && httpConnInFlight(conn))
        return HTTP_CONN_FRAME_MS;

    if (conn->state == HTTP_CONN_SOCKET)
        return HTTP_CONN_PING_MS;

    return 0;
}
