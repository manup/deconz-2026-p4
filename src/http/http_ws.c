/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_digest.h"
#include "u_base64_ex.h"
#include "http_ws.h"

/* RFC 6455 §1.3: appended to the client's key before its digest */
static const char s_guid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

DcStatus HttpWs_Accept(DcStr key, char accept[HTTP_WS_ACCEPT_LENGTH + 1])
{
    uint8_t octets[HTTP_WS_KEY_OCTETS + 4];
    uint8_t digest[DC_SHA1_SIZE];
    DcSha1 sha;

    accept[0] = '\0';

    /* 16 octets are 24 characters, padded; any other length is no key */
    if (key.length != U_BASE64_ENCODED_SIZE(HTTP_WS_KEY_OCTETS) - 1u)
        return DC_ERR_INVALID;

    if (U_base64_decode(key.text, key.length, octets, sizeof(octets)) != HTTP_WS_KEY_OCTETS)
        return DC_ERR_INVALID;

    DcSha1_Init(&sha);
    DcSha1_Update(&sha, key.text, key.length);
    DcSha1_Update(&sha, s_guid, (uint32_t)sizeof(s_guid) - 1u);
    DcSha1_Final(&sha, digest);

    if (U_base64_encode(digest, DC_SHA1_SIZE, (unsigned char *)accept, HTTP_WS_ACCEPT_LENGTH + 1, 0) != 1)
        return DC_ERR_INVALID;

    return DC_OK;
}

static int httpWsIsKnown(uint8_t opcode)
{
    return opcode <= HTTP_WS_OP_BINARY || (opcode >= HTTP_WS_OP_CLOSE && opcode <= HTTP_WS_OP_PONG);
}

HttpWsParse HttpWs_ParseHead(const uint8_t *data, uint32_t length, HttpWsFrame *frame)
{
    uint32_t at = 2;
    uint32_t extra = 0;
    uint64_t payload;
    uint32_t i;

    if (length < 2)
        return HTTP_WS_PARSE_MORE;

    frame->isFinal = (data[0] & 0x80) != 0;
    frame->opcode = data[0] & 0x0f;
    frame->isMasked = (data[1] & 0x80) != 0;
    payload = data[1] & 0x7f;

    /* no extension was agreed, so no reserved bit may be set */
    if ((data[0] & 0x70) != 0 || !httpWsIsKnown(frame->opcode))
        return HTTP_WS_PARSE_BAD;

    if (frame->opcode >= HTTP_WS_OP_CLOSE && (!frame->isFinal || payload > HTTP_WS_CONTROL_MAX))
        return HTTP_WS_PARSE_BAD;

    if (payload == 126)
        extra = 2;
    else if (payload == 127)
        extra = 8;

    if (length < at + extra)
        return HTTP_WS_PARSE_MORE;

    if (extra > 0)
    {
        payload = 0;

        for (i = 0; i < extra; i++)
            payload = payload << 8 | data[at + i];

        at += extra;

        /* the shortest form is the only one (RFC 6455 §5.2), the top bit never set */
        if ((extra == 2 && payload < 126) || (extra == 8 && (payload <= 0xffff || (payload >> 63) != 0)))
            return HTTP_WS_PARSE_BAD;
    }

    if (frame->isMasked)
    {
        if (length < at + 4)
            return HTTP_WS_PARSE_MORE;

        for (i = 0; i < 4; i++)
            frame->mask[i] = data[at + i];

        at += 4;
    }

    frame->headLength = at;
    frame->payloadLength = payload;
    return HTTP_WS_PARSE_DONE;
}

void HttpWs_Unmask(uint8_t *payload, uint32_t length, const uint8_t mask[4])
{
    uint32_t i;

    for (i = 0; i < length; i++)
        payload[i] ^= mask[i & 3];
}

uint32_t HttpWs_WriteHead(uint8_t *out, uint32_t cap, uint8_t opcode, int isFinal, uint64_t payloadLength,
                          const uint8_t *mask)
{
    uint32_t length = 2;
    uint32_t extra = 0;
    uint32_t i;

    if (payloadLength > 0xffff)
        extra = 8;
    else if (payloadLength > HTTP_WS_CONTROL_MAX)
        extra = 2;

    length += extra;

    if (mask)
        length += 4;

    if (cap < length)
        return 0;

    out[0] = opcode & 0x0f;

    if (isFinal)
        out[0] |= 0x80;

    if (extra == 8)
        out[1] = 127;
    else if (extra == 2)
        out[1] = 126;
    else
        out[1] = (uint8_t)payloadLength;

    for (i = 0; i < extra; i++)
        out[2 + i] = (uint8_t)(payloadLength >> (8 * (extra - 1 - i)));

    if (mask)
    {
        out[1] |= 0x80;

        for (i = 0; i < 4; i++)
            out[2 + extra + i] = mask[i];
    }

    return length;
}

int HttpWs_IsCloseCode(uint16_t code)
{
    if (code >= 1000 && code <= 1003)
        return 1;

    if (code >= 1007 && code <= 1011)
        return 1;

    return code >= 3000 && code <= 4999;
}
