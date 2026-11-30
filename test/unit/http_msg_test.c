/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A request's message written and read back whole: its texts, and the address its client
   reached, IPv4 and IPv6 with every octet; one cut short refused. */

#include <string.h>
#include "actor/message_rw.h"
#include "harness.h"
#include "http_msg.h"

static uint8_t s_octets[1024];

/* request through a message and back into *out */
static DcStatus testRoundTrip(const HttpMsgRequest *request, HttpMsgRequest *out, uint32_t cut)
{
    struct am_message msg;
    uint32_t length;

    AM_MessageInit(&msg, sizeof(s_octets), s_octets);
    HttpMsg_PutRequest(&msg, request);
    length = msg.pos - cut;
    AM_MessageInit(&msg, length, s_octets);
    return HttpMsg_GetRequest(&msg, out);
}

static void testRequest(const char *local, uint16_t port, const char *what)
{
    HttpMsgRequest request;
    HttpMsgRequest out;

    memset(&request, 0, sizeof(request));
    request.tag = 0x00030007u;
    request.method = 1;
    request.path = DC_STR("/description.xml");
    request.slot = 2;
    request.isLocal = 1;
    request.host = DC_STR("p4:8080");
    Pl_AddressParse(local, (uint32_t)strlen(local), port, &request.local);
    memset(&out, 0, sizeof(out));

    CHECK(testRoundTrip(&request, &out, 0) == DC_OK && out.tag == request.tag && out.slot == 2 && out.isLocal &&
              DcStr_Equal(out.path, request.path) && DcStr_Equal(out.host, request.host) && out.query.length == 0 &&
              out.local.family == request.local.family && out.local.port == port &&
              memcmp(out.local.octets, request.local.octets, 16) == 0,
          what);
}

int main(void)
{
    HttpMsgRequest request;
    HttpMsgRequest out;

    testRequest("192.168.178.47", 8080, "a request with an IPv4 address read back whole");
    testRequest("2001:db8:1:2:3:4:5:fe01", 443, "and with an IPv6 address, every octet");

    memset(&request, 0, sizeof(request));
    request.path = DC_STR("/");
    CHECK(testRoundTrip(&request, &out, 1) == DC_ERR_INVALID, "a message cut short refused");
    return Harness_Finish("http_msg");
}
