/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* http_message's parser fed answers p4 gives with octets changed, cut short and joined,
   from a fixed seed, read whole and an octet at a time. It holds: an answer parsed takes
   no more octets than came, its body and its tag inside them; and an answer read in
   growing pieces is decided as it is read whole once all has come. */

#include "check.h"
#include "dc_mem.h"
#include "http_message.h"

#define TEST_ROUNDS 20000
#define TEST_MAX 512

static const char s_ok[] = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 58\r\n\r\n"
                          "[{\"success\": {\"/graphics/plan/ground\": {\"hash\": \"91ab\"}}}]";
static const char s_interim[] = "HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 400 Bad Request\r\nContent-Length: 2\r\n\r\n[]";
static const char s_file[] = "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nETag: \"2c0f\"\r\n\r\n"
                            "RIFF\x0c\x01\x01\x01GRPH";
static const char s_large[] = "HTTP/1.1 413 Payload Too Large\r\nConnection: close\r\nContent-Length: 0\r\n\r\n";
static const char *const s_answers[] = { s_ok, s_interim, s_file, s_large };

static uint8_t s_input[TEST_MAX];
static uint32_t s_seed = 99;

static uint32_t testRandom(uint32_t below)
{
    s_seed = s_seed * 1103515245u + 12345u;
    return ((s_seed >> 8) & 0x00FFFFFFu) % below;
}

static int testInside(const HttpMessageAnswer *answer, uint32_t length)
{
    const char *start = (const char *)s_input;

    if (answer->length > length)
        return 0;

    if (answer->body.length > 0 &&
        (answer->body.text < start || answer->body.text + answer->body.length > start + length))
        return 0;

    return answer->etag.length == 0 ||
           (answer->etag.text >= start && answer->etag.text + answer->etag.length <= start + length);
}

static int testRound(uint32_t length)
{
    HttpMessageAnswer whole;
    HttpMessageAnswer piece;
    DcStatus status = HttpMessage_ParseAnswer(s_input, length, 1, &whole);
    DcStatus last = DC_ERR_WOULD_BLOCK;
    uint32_t got;

    if (status == DC_OK && !testInside(&whole, length))
        return 0;

    for (got = 0; got <= length && last == DC_ERR_WOULD_BLOCK; got++)
    {
        last = HttpMessage_ParseAnswer(s_input, got, got == length, &piece);

        if (last == DC_OK && !testInside(&piece, got))
            return 0;
    }

    return last != DC_OK || status != DC_OK || piece.status == whole.status;
}

int main(void)
{
    uint32_t held = 0;
    uint32_t i;
    uint32_t k;
    uint32_t length;
    DcStr source;

    for (i = 0; i < TEST_ROUNDS; i++)
    {
        source = DcStr_Bounded(s_answers[testRandom(4)], TEST_MAX);
        length = source.length;
        Dc_memcpy(s_input, source.text, length);

        for (k = testRandom(4); k > 0; k--)
            s_input[testRandom(length)] = (uint8_t)testRandom(256);

        if (testRandom(4) == 0)
            length = testRandom(length + 1);

        if (testRound(length))
            held++;
    }

    CHECK(held == TEST_ROUNDS, "every changed answer parsed inside what came, or refused, alike in pieces");
    return Check_Finish("vgor.http_message_fuzz");
}
