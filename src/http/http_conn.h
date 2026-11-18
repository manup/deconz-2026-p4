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

/* One HTTP connection as a pure state machine (docs/internals/http-plan.md §3): octets
   and the time in, requests and octets to send out. It knows no socket, so its caller
   reads and writes them, and the suites drive it by hand.

     HEAD      reading a request's head; also between requests, idle
     BODY      reading its body, of Content-Length octets
     WAITING   a request handed out (HttpConn_Next), its answer not given yet
     WRITING   the answer being sent; once all is, HEAD again, or CLOSED
     CLOSED    nothing more: the caller closes the socket

   Requests are answered in turn: the next one is read once the last answer is sent,
   so pipelined requests keep their order. A malformed request is answered here, with
   its status and no body, and the connection closed after it.

   A state's deadline runs from the state's start, never restarted by an octet:
   HTTP_CONN_HEAD_MS for a whole head, and between requests, HTTP_CONN_BODY_MS for a
   body, HTTP_CONN_WRITE_MS to send an answer. WAITING has none here: its caller arms
   its own (a 504). The answer's body is the caller's, sent from where it lies, and must
   stay there until the connection leaves WRITING. */

#include <stdint.h>
#include "dc_status.h"
#include "http_parse.h"
#include "http_answer.h"

#define HTTP_CONN_IN_MAX (16u * 1024)       /* a head and a body: a REST body larger is 413 */
#define HTTP_CONN_OUT_MAX 2048u             /* an answer's head, and a 100 Continue */
#define HTTP_CONN_HEAD_MS 10000u            /* legacy's 10 s idle */
#define HTTP_CONN_BODY_MS 30000u
#define HTTP_CONN_WRITE_MS 30000u

typedef enum HttpConnState
{
    HTTP_CONN_HEAD = 0,
    HTTP_CONN_BODY = 1,
    HTTP_CONN_WAITING = 2,
    HTTP_CONN_WRITING = 3,
    HTTP_CONN_CLOSED = 4
} HttpConnState;

typedef struct HttpConnStats
{
    uint32_t requests;
    uint32_t refused;               /* answered here: malformed, too large, not implemented */
    uint32_t timeouts;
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
    const uint8_t *answerBody;      /* the caller's, while WRITING */
    uint32_t answerLength;
    uint32_t answerSent;
    int closeAfter;                 /* the connection ends once the answer is sent */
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

/* The peer closed its side: a connection with nothing under way closes. */
void HttpConn_PeerClosed(HttpConn *conn);

/* 1 and the request, its body in conn->body, when a whole one is there: the connection
   is then WAITING. A malformed one is answered and refused here, and 0 returned. */
int HttpConn_Next(HttpConn *conn, uint64_t nowMs);

/* The answer to the request WAITING: head and body (body 0 for none, or a HEAD's
   answer, which carries the length alone). DC_ERR_STATE when no request waits,
   DC_ERR_NO_SPACE when the head does not fit. */
DcStatus HttpConn_Answer(HttpConn *conn, const HttpAnswer *answer, const uint8_t *body, uint64_t nowMs);

/* The octets to send next and their count, 0 for none. */
const uint8_t *HttpConn_Pending(const HttpConn *conn, uint32_t *length);

/* count of them sent. */
void HttpConn_Sent(HttpConn *conn, uint32_t count, uint64_t nowMs);

/* Ends a state past its deadline: a head or body not read in time is answered 408 and
   closed, an answer not sent in time is given up. 1 when it did. */
int HttpConn_Expire(HttpConn *conn, uint64_t nowMs);

/* The time from which the next deadline counts, and its length; 0 for none (WAITING,
   CLOSED). */
uint32_t HttpConn_Deadline(const HttpConn *conn, uint64_t *sinceMs);

#endif /* HTTP_CONN_H */
