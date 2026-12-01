/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_CONN_H
#define HTTP_CONN_H

/* One HTTP connection as a pure state machine: octets
   and the time in, requests and octets to send out. It knows no socket, so its caller
   reads and writes them, and the suites drive it by hand.

     HEAD      reading a request's head; also between requests, idle
     BODY      reading its body, of Content-Length octets
     WAITING   a request handed out (HttpConn_Next), its answer not given yet
     WRITING   the answer being sent; once all is, HEAD again, or CLOSED
     SOCKET    upgraded to a WebSocket (HttpConn_Upgrade): frames both ways
     CLOSED    nothing more: the caller closes the socket
     HELD      a request's head with a body held for its caller to choose: the body read
               (HttpConn_ReadBody), streamed out (HttpConn_StreamBody), or refused by an
               answer, the connection closed after it; only where the caller holds heads
     STREAM    its body handed out as it comes (HttpConn_TakeStreamed), not kept; once all
               is, WAITING, the request's body empty
     DRAIN     a refusal sent of a request whose body was held or had begun: the rest of
               the body read and dropped until the client closes or it has all come, so
               that closing on octets unread resets no connection before the client reads
               the answer; the caller shuts its side for writing on the way in
               (wantsShutdown)

   Requests are answered in turn: the next one is read once the last answer is sent,
   so pipelined requests keep their order. A malformed request is answered here, with
   its status and no body, and the connection closed after it.

   A state's deadline runs from the state's start, never restarted by an octet:
   HTTP_CONN_HEAD_MS for a whole head, and between requests, HTTP_CONN_BODY_MS for a
   body, HTTP_CONN_STREAM_MS for one streamed, HTTP_CONN_WRITE_MS to send an answer,
   HTTP_CONN_DRAIN_MS to drain at most HTTP_CONN_DRAIN_MAX octets.
   WAITING and HELD have none here: their caller arms its own (a 504). The answer's body is the caller's, sent from where it lies, and must
   stay there until the connection leaves WRITING.

   As a WebSocket it reads the client's frames, answers a ping and a close, and refuses
   what RFC 6455 does not allow with a close of its code; a data message is read and
   left, for no route here takes one yet. The caller sends a frame at a time, its
   payload sent from where it lies until HttpConn_HoldsBody says no more; a pong, a
   ping or a close waits for the frame being sent to end. A frame not sent in
   HTTP_CONN_FRAME_MS closes the connection, its peer taken for gone; one idle
   HTTP_CONN_PING_MS is sent a ping. */

#include <stdint.h>
#include "dc_status.h"
#include "http_parse.h"
#include "http_answer.h"
#include "http_ws.h"

#define HTTP_CONN_IN_MAX (16u * 1024)       /* a head and a body: a REST body larger is 413 */
#define HTTP_CONN_TEXT_MAX 128u             /* a client's text frame passed on: a command on its socket */
#define HTTP_CONN_OUT_MAX 2048u             /* an answer's head, and a 100 Continue */
#define HTTP_CONN_HEAD_MS 10000u            /* legacy's idle timeout */
#define HTTP_CONN_BODY_MS 30000u
#define HTTP_CONN_STREAM_MS 120000u         /* a MiB over a slow link */
#define HTTP_CONN_WRITE_MS 30000u
#define HTTP_CONN_FRAME_MS HTTP_CONN_WRITE_MS /* a WebSocket frame: a slow reader holds no other back */
#define HTTP_CONN_PING_MS 30000u            /* a proxy closes an idle socket after 60 s, nginx's */
#define HTTP_CONN_DRAIN_MS 2000u            /* nginx's lingering timeout, near enough */
#define HTTP_CONN_DRAIN_MAX (4u * 1024 * 1024) /* past it the client is reset, as before */

typedef enum HttpConnState
{
    HTTP_CONN_HEAD = 0,
    HTTP_CONN_BODY = 1,
    HTTP_CONN_WAITING = 2,
    HTTP_CONN_WRITING = 3,
    HTTP_CONN_CLOSED = 4,
    HTTP_CONN_SOCKET = 5,
    HTTP_CONN_HELD = 6,
    HTTP_CONN_STREAM = 7,
    HTTP_CONN_DRAIN = 8
} HttpConnState;

typedef struct HttpConnStats
{
    uint32_t requests;
    uint32_t refused;               /* answered here: malformed, too large, not implemented */
    uint32_t timeouts;
    uint32_t framesRead;
    uint32_t framesRefused;         /* closed with 1002 or 1009 */
    uint32_t pings;
    uint32_t textsIgnored;          /* a client's message longer, fragmented or binary */
} HttpConnStats;

typedef struct HttpConn
{
    HttpConnState state;
    uint64_t sinceMs;               /* the state's start, its deadline's base */
    HttpRequest request;            /* while WAITING: views into in */
    DcStr body;                     /* the request's body, while WAITING */
    uint32_t inLength;
    uint32_t outLength;
    uint32_t outSent;
    const uint8_t *answerBody;      /* the caller's, while WRITING: the body, or its piece at pieceOffset */
    uint32_t answerLength;
    uint32_t answerSent;
    uint32_t pieceOffset;           /* where answerBody's piece starts in the body */
    uint32_t pieceLength;
    uint8_t isPieced;               /* the body given in pieces as they are asked for */
    int closeAfter;                 /* the connection ends once the answer is sent */
    uint8_t holdsHeads;             /* the caller's choice: a head with a body is HELD for it */
    uint64_t streamLeft;            /* STREAM: the body's octets not handed out yet; DRAIN: not dropped yet */
    uint8_t wantsShutdown;          /* DRAIN entered: the caller shuts its side for writing, and clears it */
    int isFragmented;               /* a WebSocket message begun, its continuation awaited */
    int hasPong;
    int hasPing;
    uint16_t closeCode;             /* a close to send, then nothing more; 0: none */
    int isCloseWritten;
    uint32_t pongLength;
    uint8_t pong[HTTP_WS_CONTROL_MAX];
    int hasText;                    /* a client's text frame, not taken yet: no frame after it is read */
    uint32_t textLength;
    uint8_t text[HTTP_CONN_TEXT_MAX];
    HttpConnStats stats;
    uint8_t in[HTTP_CONN_IN_MAX];
    uint8_t out[HTTP_CONN_OUT_MAX];
} HttpConn;

void HttpConn_Init(HttpConn *conn, uint64_t nowMs);

/* Where the next octets read go, and how many fit: 0 while a request waits its answer
   or none fits, and then nothing is to be read now. */
uint8_t *HttpConn_InSpace(HttpConn *conn, uint32_t *cap);

/* count octets read into HttpConn_InSpace. */
void HttpConn_Received(HttpConn *conn, uint32_t count, uint64_t nowMs);

/* 1 and the client's text frame not taken yet, a view into conn that holds until the next
   HttpConn_Next; taking it lets the frames after it be read. A socket's alone: a whole
   text frame of at most HTTP_CONN_TEXT_MAX octets, others ignored and counted. */
int HttpConn_TakeText(HttpConn *conn, DcStr *text);

/* The peer closed its side: a connection with nothing under way closes. */
void HttpConn_PeerClosed(HttpConn *conn);

/* 1 and the request, its body in conn->body, when a whole one is there: the connection
   is then WAITING. 2 when a head with a body is HELD, holdsHeads set. A malformed one is
   answered and refused here, and 0 returned. A WebSocket's frames that are there are
   read and answered, and 0 returned. */
int HttpConn_Next(HttpConn *conn, uint64_t nowMs);

/* A HELD request's body read and kept, as one not held is: 413 when it does not fit.
   DC_ERR_STATE unless HELD. */
DcStatus HttpConn_ReadBody(HttpConn *conn, uint64_t nowMs);

/* A HELD request's body streamed: STREAM, a 100 Continue sent first that the client asked
   for. DC_ERR_STATE unless HELD. */
DcStatus HttpConn_StreamBody(HttpConn *conn, uint64_t nowMs);

/* STREAM: the body's octets there now, a view into conn, 0 when none are. */
const uint8_t *HttpConn_TakeStreamed(const HttpConn *conn, uint32_t *length);

/* count of them handed out and gone; the last makes the request WAITING. */
void HttpConn_Streamed(HttpConn *conn, uint32_t count, uint64_t nowMs);

/* The answer to the request WAITING or HELD: head and body (body 0 for none, or a HEAD's
   answer, which carries the length alone); a HELD one's body never read, the connection
   closes after it. DC_ERR_STATE when no request waits, DC_ERR_NO_SPACE when the head does
   not fit. */
DcStatus HttpConn_Answer(HttpConn *conn, const HttpAnswer *answer, const uint8_t *body, uint64_t nowMs);

/* The same, its body of answer->contentLength octets given in pieces: each when
   HttpConn_NeedsPiece asks for it, by HttpConn_GivePiece; none for a HEAD's answer. */
DcStatus HttpConn_AnswerPieced(HttpConn *conn, const HttpAnswer *answer, uint64_t nowMs);

/* The request WAITING, a WebSocket handshake its handler took, answered with answer's
   head (101 and its fields): the connection is then SOCKET, and octets read past the
   request are its first frames. DC_ERR_STATE when no request waits, DC_ERR_NO_SPACE
   when the head does not fit. */
DcStatus HttpConn_Upgrade(HttpConn *conn, const HttpAnswer *answer, uint64_t nowMs);

/* 1 when a frame can be sent now: SOCKET, nothing being sent, no close. */
int HttpConn_CanSend(const HttpConn *conn);

/* A frame of opcode, final, its payload the caller's until HttpConn_HoldsBody is 0.
   DC_ERR_STATE unless HttpConn_CanSend. */
DcStatus HttpConn_SendFrame(HttpConn *conn, uint8_t opcode, const uint8_t *payload, uint32_t length, uint64_t nowMs);

/* A frame of length octets given in pieces, as an answer's (HttpConn_AnswerPieced). */
DcStatus HttpConn_SendFramePieced(HttpConn *conn, uint8_t opcode, uint32_t length, uint64_t nowMs);

/* 1 while an answer's or a frame's body given by the caller is not all sent. */
int HttpConn_HoldsBody(const HttpConn *conn);

/* 1 when a body in pieces needs its next, from *offset in it: its last piece is sent. */
int HttpConn_NeedsPiece(const HttpConn *conn, uint32_t *offset);

/* The piece asked for, the caller's until it is sent or the next is asked for; one longer
   than what is left of the body is cut. Nothing when none is asked for. */
void HttpConn_GivePiece(HttpConn *conn, const uint8_t *piece, uint32_t length);

/* A WebSocket closed with code once the frame being sent ends; any other connection
   at once. */
void HttpConn_Close(HttpConn *conn, uint16_t code, uint64_t nowMs);

/* Its socket failed to send: CLOSED at once, whatever it was doing, as nothing more can
   reach the client. */
void HttpConn_Lost(HttpConn *conn);

/* The octets to send next and their count, 0 for none. */
const uint8_t *HttpConn_Pending(const HttpConn *conn, uint32_t *length);

/* count of them sent. */
void HttpConn_Sent(HttpConn *conn, uint32_t count, uint64_t nowMs);

/* Ends a state past its deadline: a head or body not read in time is answered 408 and
   closed, an answer or a WebSocket frame not sent in time is given up. 1 when it did.
   A WebSocket idle past its deadline is sent a ping instead, and 0 returned. */
int HttpConn_Expire(HttpConn *conn, uint64_t nowMs);

/* The time from which the next deadline counts, and its length; 0 for none (WAITING,
   CLOSED). A WebSocket's is its frame's, or its ping's when none is being sent. */
uint32_t HttpConn_Deadline(const HttpConn *conn, uint64_t *sinceMs);

#endif /* HTTP_CONN_H */
