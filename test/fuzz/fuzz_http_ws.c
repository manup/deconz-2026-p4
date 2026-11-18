/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* WebSocket's frame heads and key over any octets.

   Held: a head is read from no octet past the input; one read whole lies inside it, a
   control frame final and short, and any shorter part of it waits for more; a head
   written from the input's choices reads back as written, masked or not; masking twice
   gives the octets back; a key is accepted only at a key's length, its answer then
   that of a digest. */

#include <stdlib.h>
#include <string.h>
#include "fuzz.h"
#include "http_ws.h"

static void fuzzRoundTrip(FuzzInput *in)
{
    uint8_t head[HTTP_WS_HEAD_MAX];
    uint8_t mask[4];
    HttpWsFrame frame;
    uint64_t length = 0;
    uint8_t opcode;
    int isFinal;
    int isMasked;
    uint32_t written;
    uint32_t i;

    opcode = (uint8_t)(Fuzz_Byte(in) % 3);
    isFinal = Fuzz_Byte(in) & 1;
    isMasked = Fuzz_Byte(in) & 1;

    for (i = 0; i < 8; i++)
        length = length << 8 | Fuzz_Byte(in);

    /* a length of every form, the top bit never set */
    length &= 0x7fffffffffffffffull >> (8 * (Fuzz_Byte(in) % 8));

    for (i = 0; i < 4; i++)
        mask[i] = Fuzz_Byte(in);

    if (isMasked)
        written = HttpWs_WriteHead(head, sizeof(head), opcode, isFinal, length, mask);
    else
        written = HttpWs_WriteHead(head, sizeof(head), opcode, isFinal, length, 0);

    FUZZ_REQUIRE(written >= 2 && written <= HTTP_WS_HEAD_MAX);
    FUZZ_REQUIRE(HttpWs_ParseHead(head, written, &frame) == HTTP_WS_PARSE_DONE);
    FUZZ_REQUIRE(frame.headLength == written && frame.payloadLength == length && frame.opcode == opcode);
    FUZZ_REQUIRE(frame.isFinal == isFinal && frame.isMasked == isMasked);
    FUZZ_REQUIRE(!isMasked || memcmp(frame.mask, mask, 4) == 0);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char accept[HTTP_WS_ACCEPT_LENGTH + 1];
    HttpWsFrame frame;
    HttpWsParse result;
    FuzzInput in;
    uint8_t *copy;
    uint8_t *twice;
    uint32_t length;
    uint32_t i;

    if (size > 4096)
        return 0;

    length = (uint32_t)size;
    copy = malloc(length + 1);
    twice = malloc(length + 1);
    FUZZ_REQUIRE(copy != 0 && twice != 0);
    memcpy(copy, data, length);

    result = HttpWs_ParseHead(copy, length, &frame);

    if (result == HTTP_WS_PARSE_DONE)
    {
        FUZZ_REQUIRE(frame.headLength >= 2 && frame.headLength <= HTTP_WS_HEAD_MAX && frame.headLength <= length);
        FUZZ_REQUIRE(frame.opcode < HTTP_WS_OP_CLOSE || (frame.isFinal && frame.payloadLength <= HTTP_WS_CONTROL_MAX));
        FUZZ_REQUIRE((frame.payloadLength >> 63) == 0);

        for (i = 0; i < frame.headLength; i++)
            FUZZ_REQUIRE(HttpWs_ParseHead(copy, i, &frame) == HTTP_WS_PARSE_MORE);
    }

    memcpy(twice, copy, length);
    HttpWs_Unmask(twice, length, (const uint8_t *)"\x5a\xa5\x0f\xf0");
    HttpWs_Unmask(twice, length, (const uint8_t *)"\x5a\xa5\x0f\xf0");
    FUZZ_REQUIRE(memcmp(twice, copy, length) == 0);

    if (HttpWs_Accept(DcStr_Make((const char *)copy, length), accept) == DC_OK)
        FUZZ_REQUIRE(length == 24 && strlen(accept) == HTTP_WS_ACCEPT_LENGTH);
    else
        FUZZ_REQUIRE(accept[0] == '\0');

    Fuzz_Begin(&in, data, size);
    fuzzRoundTrip(&in);
    free(twice);
    free(copy);
    return 0;
}
