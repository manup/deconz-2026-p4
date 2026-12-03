/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_MESSAGE_H
#define HTTP_MESSAGE_H

/* HTTP/1.1 messages of vgor's requests: a request's head written, and an answer parsed from
   the octets that came, as many as have. Each request asks the server to close after its
   answer, so an answer without a length ends where the connection does. Pure: no socket. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"

#define HTTP_MESSAGE_HEAD_MAX 8192      /* an answer's head, its status line and headers */

typedef struct HttpMessageRequest
{
    const char *method;
    DcStr host;                 /* as the Host header gives it, a port with it */
    DcStr path;
    int hasBody;
    uint32_t contentLength;     /* of the body, sent as application/octet-stream */
    int expectsContinue;        /* the body sent once the server says 100 Continue */
} HttpMessageRequest;

/* The request's head, its blank line at its end. DC_ERR_INVALID for a host or a path of a
   space, a control character or none; DC_ERR_NO_SPACE when cap is too small. */
DcStatus HttpMessage_WriteRequest(const HttpMessageRequest *request, char *out, uint32_t cap, uint32_t *length);

typedef struct HttpMessageAnswer
{
    uint16_t status;
    DcStr reason;
    DcStr etag;                 /* empty when it has none */
    int hasLength;
    uint32_t contentLength;
    DcStr body;
    uint32_t length;            /* the octets the answer took, its head and its body */
} HttpMessageAnswer;

/* The answer at the start of octets: DC_OK when it is all there, an interim 1xx's head
   among them; DC_ERR_WOULD_BLOCK when more must come; DC_ERR_INVALID for no HTTP/1 answer,
   a head past HTTP_MESSAGE_HEAD_MAX, a chunked body, or one cut short by isClosed, the
   connection's end. */
DcStatus HttpMessage_ParseAnswer(const uint8_t *octets, uint32_t length, int isClosed, HttpMessageAnswer *answer);

#endif /* HTTP_MESSAGE_H */
