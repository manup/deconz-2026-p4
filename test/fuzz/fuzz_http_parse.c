/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The request head's reader over any octets.

   Held: it reads nothing past the octets given (the sanitizers see a copy of exactly
   that size); a head read whole has every view within it and its length within the
   input; any shorter part of that input is a head to wait for, and any longer one the
   same head: a head that comes in pieces is read as it is whole. A query's parameter
   found is a value inside the query, of no "&". Half the inputs are
   heads made of real pieces, some of them damaged, so replay reaches a whole head. */

#include <stdlib.h>
#include <string.h>
#include "fuzz.h"
#include "http_parse.h"

static HttpRequest s_whole;
static HttpRequest s_part;
static uint8_t s_made[HTTP_HEAD_MAX + 16];

/* A head of request lines and fields picked by the input, its octets damaged by it too. */
static uint32_t fuzzMake(const uint8_t *data, uint32_t size)
{
    static const char *const firsts[] = {"GET / HTTP/1.1", "GET /stats?x=1 HTTP/1.1", "HEAD /js/main.js HTTP/1.0",
                                         "POST /api HTTP/1.1", "OPTIONS * HTTP/1.1", "GET http://h:3700/a HTTP/1.1",
                                         "\r\nGET / HTTP/1.1", "BREW / HTTP/1.1", "GET / HTTP/2.0",
                                         "GET /a/b?style=cute HTTP/1.1", "PUT /a/b?x&style=&style=t HTTP/1.1",
                                         "GET /a?style HTTP/1.1"};
    static const char *const fields[] = {"Host: p4", "Content-Length: 12", "Content-Length: 13", "Transfer-Encoding: chunked",
                                         "Transfer-Encoding: gzip", "Connection: close", "Connection: keep-alive, Upgrade",
                                         "Upgrade: websocket", "Expect: 100-continue", "X-Forwarded-For: 10.0.0.1"};
    static const char *const bad[] = {"Bad : x", " folded", "NoColon", "Host:", "X: \x01"};
    static const char *const ends[] = {"\r\n", "\n"};
    uint32_t length = 0;
    uint32_t at = 2;
    const char *piece;
    uint32_t count;
    uint32_t i;

    piece = firsts[data[1] % (sizeof(firsts) / sizeof(firsts[0]))];
    count = (uint32_t)strlen(piece);
    memcpy(s_made, piece, count);
    length = count;

    /* a Host field, which HTTP/1.1 asks for, unless the first octet says not */
    if ((data[0] & 0x20) == 0)
    {
        memcpy(s_made + length, "\r\nHost: p4", 10);
        length += 10;
    }

    /* up to six fields, one of the bad ones when the octet's high four bits say so */
    while (at < size && at < 8)
    {
        piece = ends[data[at] & 1];
        memcpy(s_made + length, piece, strlen(piece));
        length += (uint32_t)strlen(piece);

        if ((data[at] & 0x0e) == 0)
            break;

        if ((data[at] & 0xf0) == 0xf0)
            piece = bad[(data[at] >> 1) % (sizeof(bad) / sizeof(bad[0]))];
        else
            piece = fields[(data[at] >> 1) % (sizeof(fields) / sizeof(fields[0]))];

        memcpy(s_made + length, piece, strlen(piece));
        length += (uint32_t)strlen(piece);
        at++;
    }

    piece = ends[data[0] & 1];
    memcpy(s_made + length, piece, strlen(piece));
    length += (uint32_t)strlen(piece);

    /* when the first octet says so, up to two octets after the pieces' choice damage
       it: an offset and an octet each */
    for (i = at + 1; (data[0] & 0x40) && i + 1 < size && i < at + 5; i += 2)
        s_made[data[i] % length] = data[i + 1];

    return length;
}

static int fuzzWithin(DcStr view, const uint8_t *data, uint32_t length)
{
    if (view.length == 0)
        return 1;

    return (const uint8_t *)view.text >= data && (const uint8_t *)view.text + view.length <= data + length;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint8_t *copy;
    uint32_t length;
    uint32_t cut;
    HttpParse whole;
    HttpParse part;
    DcStr value;
    uint32_t i;

    if (size < 2 || size > HTTP_HEAD_MAX + 16)
        return 0;

    if (data[0] & 0x80)
    {
        length = fuzzMake(data, (uint32_t)size);
        copy = malloc(length + 1);
        FUZZ_REQUIRE(copy != 0);
        memcpy(copy, s_made, length);
    }
    else
    {
        length = (uint32_t)size;
        copy = malloc(length + 1);
        FUZZ_REQUIRE(copy != 0);
        memcpy(copy, data, length);
    }

    whole = Http_ParseHead(copy, length, &s_whole);

    if (whole == HTTP_PARSE_DONE)
    {
        FUZZ_REQUIRE(s_whole.headLength > 0 && s_whole.headLength <= length);
        FUZZ_REQUIRE(s_whole.headerCount <= HTTP_HEADER_MAX);
        FUZZ_REQUIRE(fuzzWithin(s_whole.methodText, copy, length) && fuzzWithin(s_whole.target, copy, length));
        FUZZ_REQUIRE(fuzzWithin(s_whole.query, copy, length) && fuzzWithin(s_whole.host, copy, length));
        FUZZ_REQUIRE(s_whole.path.length > 0);

        for (i = 0; i < s_whole.headerCount; i++)
        {
            FUZZ_REQUIRE(s_whole.headers[i].name.length > 0);
            FUZZ_REQUIRE(fuzzWithin(s_whole.headers[i].name, copy, length));
            FUZZ_REQUIRE(fuzzWithin(s_whole.headers[i].value, copy, length));
        }

        FUZZ_REQUIRE(!(s_whole.isChunked && s_whole.hasContentLength));

        if (Http_QueryValue(s_whole.query, DC_STR("style"), &value))
        {
            FUZZ_REQUIRE(value.text >= s_whole.query.text && value.text + value.length <= s_whole.query.text + s_whole.query.length);
            FUZZ_REQUIRE(memchr(value.text, '&', value.length) == 0);
        }

        /* a cut in the head: wait for more; a cut past it: the same head */
        cut = (uint32_t)data[0] % s_whole.headLength;
        FUZZ_REQUIRE(Http_ParseHead(copy, cut, &s_part) == HTTP_PARSE_MORE);
        part = Http_ParseHead(copy, s_whole.headLength, &s_part);
        FUZZ_REQUIRE(part == HTTP_PARSE_DONE && s_part.headLength == s_whole.headLength);
        FUZZ_REQUIRE(s_part.headerCount == s_whole.headerCount && s_part.method == s_whole.method);
    }
    else if (whole == HTTP_PARSE_MORE)
    {
        FUZZ_REQUIRE(length < HTTP_HEAD_MAX);
    }

    free(copy);
    return 0;
}
