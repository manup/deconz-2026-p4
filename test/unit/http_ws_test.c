/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* WebSocket's key and frames (src/http/http_ws.h): RFC 6455's own examples, each
   length's form at its edges, and the heads it refuses. */

#include <string.h>
#include "harness.h"
#include "http_ws.h"

static void testAccept(void)
{
    char accept[HTTP_WS_ACCEPT_LENGTH + 1];

    /* RFC 6455 §1.3 */
    CHECK(HttpWs_Accept(DC_STR("dGhlIHNhbXBsZSBub25jZQ=="), accept) == DC_OK, "the RFC's key accepted");
    CHECK(strcmp(accept, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") == 0, "its answer as the RFC gives it");

    CHECK(HttpWs_Accept(DC_STR("dGhlIHNhbXBsZSBub25jZQ"), accept) == DC_ERR_INVALID, "a key without its padding refused");
    CHECK(HttpWs_Accept(DC_STR("dGhlIHNhbXBsZSBub25jZSE="), accept) == DC_ERR_INVALID, "17 octets refused");
    CHECK(HttpWs_Accept(DC_STR("dGhlIHNhbXBsZSBub25j*Q=="), accept) == DC_ERR_INVALID, "a character not Base64 refused");
    CHECK(HttpWs_Accept(DC_STR(""), accept) == DC_ERR_INVALID && accept[0] == '\0', "no key refused, the answer empty");
}

static void testExamples(void)
{
    /* RFC 6455 §5.7 */
    static const uint8_t hello[] = {0x81, 0x05, 0x48, 0x65, 0x6c, 0x6c, 0x6f};
    static const uint8_t masked[] = {0x81, 0x85, 0x37, 0xfa, 0x21, 0x3d, 0x7f, 0x9f, 0x4d, 0x51, 0x58};
    static const uint8_t first[] = {0x01, 0x03, 0x48, 0x65, 0x6c};
    static const uint8_t ping[] = {0x89, 0x05, 0x48, 0x65, 0x6c, 0x6c, 0x6f};
    uint8_t payload[5];
    HttpWsFrame frame;

    CHECK(HttpWs_ParseHead(hello, sizeof(hello), &frame) == HTTP_WS_PARSE_DONE, "an unmasked text frame");
    CHECK(frame.isFinal && frame.opcode == HTTP_WS_OP_TEXT && !frame.isMasked, "final, text, not masked");
    CHECK(frame.headLength == 2 && frame.payloadLength == 5, "two octets of head, five of payload");

    CHECK(HttpWs_ParseHead(masked, sizeof(masked), &frame) == HTTP_WS_PARSE_DONE, "a masked one");
    CHECK(frame.isMasked && frame.headLength == 6 && frame.mask[0] == 0x37 && frame.mask[3] == 0x3d, "its mask read");
    memcpy(payload, masked + frame.headLength, sizeof(payload));
    HttpWs_Unmask(payload, sizeof(payload), frame.mask);
    CHECK(memcmp(payload, "Hello", 5) == 0, "unmasked, Hello");

    CHECK(HttpWs_ParseHead(first, sizeof(first), &frame) == HTTP_WS_PARSE_DONE && !frame.isFinal,
          "a message's first fragment, not final");
    CHECK(HttpWs_ParseHead(ping, sizeof(ping), &frame) == HTTP_WS_PARSE_DONE && frame.opcode == HTTP_WS_OP_PING,
          "a ping");
}

/* A head written and read back, for a payload of length octets. */
static void testLength(uint64_t length, uint32_t headLength)
{
    static const uint8_t mask[4] = {1, 2, 3, 4};
    uint8_t head[HTTP_WS_HEAD_MAX];
    HttpWsFrame frame;
    uint32_t written;
    uint32_t i;

    written = HttpWs_WriteHead(head, sizeof(head), HTTP_WS_OP_BINARY, 1, length, 0);
    CHECK(written == headLength, "the head as long as the length's form asks");
    CHECK(HttpWs_ParseHead(head, written, &frame) == HTTP_WS_PARSE_DONE && frame.payloadLength == length &&
          frame.headLength == written, "read back the same");

    for (i = 0; i < written; i++)
        CHECK(HttpWs_ParseHead(head, i, &frame) == HTTP_WS_PARSE_MORE, "a part of it waits for more");

    written = HttpWs_WriteHead(head, sizeof(head), HTTP_WS_OP_BINARY, 1, length, mask);
    CHECK(written == headLength + 4, "masked, four octets more");
    CHECK(HttpWs_ParseHead(head, written, &frame) == HTTP_WS_PARSE_DONE && frame.isMasked && frame.mask[2] == 3 &&
          frame.payloadLength == length, "and its mask read back");
    CHECK(HttpWs_ParseHead(head, written - 1, &frame) == HTTP_WS_PARSE_MORE, "a mask cut short waits");
    CHECK(HttpWs_WriteHead(head, headLength - 1, HTTP_WS_OP_BINARY, 1, length, 0) == 0, "no room, nothing written");
}

static void testLengths(void)
{
    testLength(0, 2);
    testLength(125, 2);
    testLength(126, 4);
    testLength(65535, 4);
    testLength(65536, 10);
    testLength(0x7fffffffffffffffull, 10);
}

static void testRefused(void)
{
    static const uint8_t reserved[] = {0xc1, 0x00};
    static const uint8_t unknown[] = {0x83, 0x00};
    static const uint8_t control[] = {0x8b, 0x00};
    static const uint8_t fragmentedPing[] = {0x09, 0x00};
    static const uint8_t longPing[] = {0x89, 126, 0x00, 126};
    static const uint8_t longForm[] = {0x82, 126, 0x00, 125};
    static const uint8_t longerForm[] = {0x82, 127, 0, 0, 0, 0, 0, 0, 0xff, 0xff};
    static const uint8_t topBit[] = {0x82, 127, 0x80, 0, 0, 0, 0, 0, 0, 0};
    HttpWsFrame frame;

    CHECK(HttpWs_ParseHead(reserved, sizeof(reserved), &frame) == HTTP_WS_PARSE_BAD, "a reserved bit refused");
    CHECK(HttpWs_ParseHead(unknown, sizeof(unknown), &frame) == HTTP_WS_PARSE_BAD, "an unknown opcode refused");
    CHECK(HttpWs_ParseHead(control, sizeof(control), &frame) == HTTP_WS_PARSE_BAD, "an unknown control opcode too");
    CHECK(HttpWs_ParseHead(fragmentedPing, sizeof(fragmentedPing), &frame) == HTTP_WS_PARSE_BAD,
          "a control frame not final refused");
    CHECK(HttpWs_ParseHead(longPing, sizeof(longPing), &frame) == HTTP_WS_PARSE_BAD, "a ping past 125 octets refused");
    CHECK(HttpWs_ParseHead(longForm, sizeof(longForm), &frame) == HTTP_WS_PARSE_BAD, "a length not in its shortest form");
    CHECK(HttpWs_ParseHead(longerForm, sizeof(longerForm), &frame) == HTTP_WS_PARSE_BAD, "nor in eight octets");
    CHECK(HttpWs_ParseHead(topBit, sizeof(topBit), &frame) == HTTP_WS_PARSE_BAD, "a length with its top bit set");
    CHECK(HttpWs_ParseHead(reserved, 1, &frame) == HTTP_WS_PARSE_MORE, "one octet waits, whatever it is");
}

static void testCloseCodes(void)
{
    CHECK(HttpWs_IsCloseCode(1000) && HttpWs_IsCloseCode(1003) && HttpWs_IsCloseCode(1007) && HttpWs_IsCloseCode(1011),
          "the codes a peer sends");
    CHECK(HttpWs_IsCloseCode(3000) && HttpWs_IsCloseCode(4999), "the registered and private ranges");
    CHECK(!HttpWs_IsCloseCode(999) && !HttpWs_IsCloseCode(1004) && !HttpWs_IsCloseCode(1005) &&
          !HttpWs_IsCloseCode(1006) && !HttpWs_IsCloseCode(1015) && !HttpWs_IsCloseCode(2999) &&
          !HttpWs_IsCloseCode(5000), "and none of those a peer may not");
}

int main(void)
{
    testAccept();
    testExamples();
    testLengths();
    testRefused();
    testCloseCodes();
    return Harness_Finish("http_ws");
}
