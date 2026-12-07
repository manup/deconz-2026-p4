/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_PARSE_H
#define HTTP_PARSE_H

/* A request's head, as RFC 9112 asks a server to read it. Pure: octets in, a request out, every text a view into those octets, which
   must outlive it.

   Read: empty lines before the request line skipped; a line ended by CRLF or a lone LF;
   the method, an origin-form target ("/path?query"), an absolute-form one
   ("http://host/path", its path taken), "*" for OPTIONS; HTTP/1.0 or 1.1; up to
   HTTP_HEADER_MAX fields, a name of token characters, optional white space around its
   value. Content-Length of digits alone, given again only with the same value;
   Transfer-Encoding chunked as the last coding. Refused, with the status to answer:
   white space before a field's colon or a folded line (400, as the RFC asks against
   request smuggling), both Content-Length and Transfer-Encoding (400), a coding other
   than chunked (501), another major version (505), a head past its room or with more
   fields (431). */

#include <stdint.h>
#include "dc_str.h"

#define HTTP_HEAD_MAX 8192          /* legacy's 2048 is short behind a proxy that adds its own fields */
#define HTTP_HEADER_MAX 64

typedef enum HttpMethod
{
    HTTP_METHOD_OTHER = 0,          /* a token not below: answered 501 or 405 by whom it reaches */
    HTTP_METHOD_GET = 1,
    HTTP_METHOD_HEAD = 2,
    HTTP_METHOD_POST = 3,
    HTTP_METHOD_PUT = 4,
    HTTP_METHOD_DELETE = 5,
    HTTP_METHOD_OPTIONS = 6,
    HTTP_METHOD_PATCH = 7
} HttpMethod;

typedef enum HttpParse
{
    HTTP_PARSE_DONE = 0,            /* a whole head, headLength octets of the input */
    HTTP_PARSE_MORE = 1,            /* no end of the head yet: read more */
    HTTP_PARSE_BAD = 2,             /* 400 */
    HTTP_PARSE_TOO_LARGE = 3,       /* 431 */
    HTTP_PARSE_NOT_IMPLEMENTED = 4, /* 501: a transfer coding not known */
    HTTP_PARSE_VERSION = 5          /* 505 */
} HttpParse;

typedef struct HttpHeader
{
    DcStr name;
    DcStr value;                    /* without the white space around it */
} HttpHeader;

typedef struct HttpRequest
{
    HttpMethod method;
    DcStr methodText;
    DcStr target;                   /* as sent */
    DcStr path;                     /* "/..." or "*", not decoded */
    DcStr query;                    /* after "?", without it; empty when none */
    uint8_t versionMinor;           /* HTTP/1.0 or 1.1 */
    uint32_t headerCount;
    HttpHeader headers[HTTP_HEADER_MAX];
    DcStr host;                     /* the Host field, or an absolute-form target's authority */
    int hasContentLength;
    uint64_t contentLength;
    int isChunked;
    int keepAlive;                  /* 1.1 unless "close", 1.0 only with "keep-alive" */
    int expectsContinue;            /* Expect: 100-continue */
    int wantsWebSocket;             /* Upgrade: websocket and Connection: upgrade */
    uint32_t headLength;            /* octets of the head, its empty last line included */
} HttpRequest;

/* The head at the start of data, length octets of it read so far. */
HttpParse Http_ParseHead(const uint8_t *data, uint32_t length, HttpRequest *out);

/* The method of its token; HTTP_METHOD_OTHER for one not listed. */
HttpMethod Http_Method(DcStr text);

/* 1 for a GET or a HEAD, which change nothing. */
int Http_IsGet(HttpMethod method);

/* A method's token; "OTHER" for HTTP_METHOD_OTHER. */
const char *Http_MethodName(HttpMethod method);

/* A field's value by its name, case-insensitive; the first when given more than once.
   1 when found. */
int Http_Header(const HttpRequest *request, DcStr name, DcStr *value);

/* Whether a comma-separated field value lists token, case-insensitive: "close" in
   "keep-alive, Close". */
int Http_ListHas(DcStr list, DcStr token);

/* A query's parameter by its name, as written: of its "&"-separated pairs the first whose
   name it is, its value after "=" not decoded, empty for the name alone. 1 when found. */
int Http_QueryValue(DcStr query, DcStr name, DcStr *value);

#endif /* HTTP_PARSE_H */
