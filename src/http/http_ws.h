/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_WS_H
#define HTTP_WS_H

/* WebSocket's handshake key and frames, as RFC 6455 writes them (docs/internals/
   http-plan.md §3). Pure: octets in, a frame's head or a key out, nothing kept.

   Either side's frames are read and written, masked or not, so a test can play the
   client; that a client's frame must be masked, and what a frame may follow, is the
   connection's to say (http_conn.h). */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"

#define HTTP_WS_KEY_OCTETS 16               /* a Sec-WebSocket-Key decodes to these */
#define HTTP_WS_ACCEPT_LENGTH 28            /* Base64 of a SHA-1 digest */
#define HTTP_WS_VERSION 13
#define HTTP_WS_CONTROL_MAX 125             /* a control frame's payload at most */
#define HTTP_WS_HEAD_MAX 14                 /* two octets, a length of eight, a mask of four */

#define HTTP_WS_OP_CONTINUATION 0x0
#define HTTP_WS_OP_TEXT 0x1
#define HTTP_WS_OP_BINARY 0x2
#define HTTP_WS_OP_CLOSE 0x8
#define HTTP_WS_OP_PING 0x9
#define HTTP_WS_OP_PONG 0xA

#define HTTP_WS_CLOSE_NORMAL 1000
#define HTTP_WS_CLOSE_GOING_AWAY 1001
#define HTTP_WS_CLOSE_PROTOCOL 1002
#define HTTP_WS_CLOSE_POLICY 1008
#define HTTP_WS_CLOSE_TOO_BIG 1009

typedef enum HttpWsParse
{
    HTTP_WS_PARSE_DONE = 0,         /* the head is whole; its payload may not be yet */
    HTTP_WS_PARSE_MORE = 1,
    HTTP_WS_PARSE_BAD = 2           /* reserved bits, an unknown opcode, a control frame broken */
} HttpWsParse;

typedef struct HttpWsFrame
{
    int isFinal;
    uint8_t opcode;
    int isMasked;
    uint8_t mask[4];
    uint32_t headLength;
    uint64_t payloadLength;
} HttpWsFrame;

/* Sec-WebSocket-Accept for a client's key, terminated: DC_ERR_INVALID for a key that
   is not the Base64 of HTTP_WS_KEY_OCTETS octets. */
DcStatus HttpWs_Accept(DcStr key, char accept[HTTP_WS_ACCEPT_LENGTH + 1]);

/* A frame's head from the octets at data. A control frame must be final and carry at
   most HTTP_WS_CONTROL_MAX octets; a length must use its shortest form's room. */
HttpWsParse HttpWs_ParseHead(const uint8_t *data, uint32_t length, HttpWsFrame *frame);

/* length octets of payload unmasked, or masked, in place: the same operation. */
void HttpWs_Unmask(uint8_t *payload, uint32_t length, const uint8_t mask[4]);

/* A frame's head into out, masked with mask unless it is 0: its length, or 0 when it
   does not fit in cap. */
uint32_t HttpWs_WriteHead(uint8_t *out, uint32_t cap, uint8_t opcode, int isFinal, uint64_t payloadLength,
                          const uint8_t *mask);

/* A close code a peer may send (RFC 6455 §7.4): 1000 to 1003, 1007 to 1011, 3000 to 4999. */
int HttpWs_IsCloseCode(uint16_t code);

#endif /* HTTP_WS_H */
