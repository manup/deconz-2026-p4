/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_ANSWER_H
#define HTTP_ANSWER_H

/* An answer's head, as RFC 9112 asks a server to write it: the status line, the
   fields, the empty line. Pure: written to the caller's stream, nothing kept.

   Content-Length is always written, but for a status that has no body (1xx, 204, 304),
   so a kept connection knows where the next answer starts; a HEAD's answer gives the
   length a GET's would have. */

#include <stdint.h>
#include "u_sstream.h"
#include "dc_status.h"
#include "http_parse.h"

#define HTTP_ANSWER_FIELD_MAX 10        /* deCONZ v2's OPTIONS answer has 8 beside the head's own */

typedef struct HttpAnswer
{
    uint16_t status;
    uint64_t contentLength;
    DcStr contentType;              /* empty: none */
    DcStr etag;                     /* the quoted entity tag; empty: none */
    DcStr cacheControl;             /* empty: none */
    int keepAlive;                  /* 0: Connection: close, the connection ends after it */
    uint32_t fieldCount;            /* more fields, the caller's */
    HttpHeader fields[HTTP_ANSWER_FIELD_MAX];
} HttpAnswer;

/* An answer of status, with no body, fields or tag; keepAlive as given. */
void HttpAnswer_Init(HttpAnswer *answer, uint16_t status, int keepAlive);

/* The head, appended to ss: DC_ERR_NO_SPACE when it does not fit, ss then not to be sent. */
DcStatus Http_WriteHead(U_SStream *ss, const HttpAnswer *answer);

/* The reason phrase of a status this server answers, else "Unknown". */
DcStr Http_Reason(uint16_t status);

#endif /* HTTP_ANSWER_H */
