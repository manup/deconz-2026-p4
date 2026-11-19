/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Who a request's client is (src/http/http_view.h, http-plan.md §4): the loopback's own
   requests local, curl's and a browser's; one through nginx or Caddy on this host never,
   by the fields they add; and no other peer. */

#include <string.h>
#include "harness.h"
#include "http_view.h"

static int testIsLocal(const char *peerText, const char *head)
{
    HttpRequest request;
    PlAddress peer;

    if (Pl_AddressParse(peerText, (uint32_t)strlen(peerText), 40000, &peer) != DC_OK ||
        Http_ParseHead((const uint8_t *)head, (uint32_t)strlen(head), &request) != HTTP_PARSE_DONE)
        return -1;

    return HttpView_IsLocal(&peer, &request);
}

int main(void)
{
    static const char curl[] = "GET /api/KEY/devices HTTP/1.1\r\nHost: localhost:8080\r\nUser-Agent: curl/8.7.1\r\n"
                               "Accept: */*\r\n\r\n";
    static const char nginx[] = "GET /api/KEY/devices HTTP/1.0\r\nHost: 127.0.0.1:8080\r\n"
                                "X-Real-IP: 192.168.178.20\r\nX-Forwarded-For: 192.168.178.20\r\n"
                                "X-Forwarded-Proto: https\r\nConnection: close\r\n\r\n";
    static const char caddy[] = "GET /api/KEY/devices HTTP/1.1\r\nHost: gateway.lan\r\nUser-Agent: HA\r\n"
                                "X-Forwarded-For: 192.168.178.21\r\nX-Forwarded-Host: gateway.lan\r\n"
                                "X-Forwarded-Proto: https\r\n\r\n";
    static const char forwarded[] = "GET / HTTP/1.1\r\nHost: localhost\r\nForwarded: for=192.0.2.60;proto=http\r\n\r\n";

    CHECK(testIsLocal("127.0.0.1", curl) == 1, "curl on this host: local");
    CHECK(testIsLocal("::1", curl) == 1 && testIsLocal("::ffff:127.0.0.1", curl) == 1,
          "by IPv6's loopback, or IPv4's mapped into IPv6, too");
    CHECK(testIsLocal("127.0.0.1", nginx) == 0, "nginx's default upstream on this host: never, by its X-Forwarded-For");
    CHECK(testIsLocal("::1", caddy) == 0, "Caddy's: never");
    CHECK(testIsLocal("127.0.0.1", forwarded) == 0, "nor with RFC 7239's Forwarded");
    CHECK(testIsLocal("192.168.178.20", curl) == 0 && testIsLocal("127.0.0.2", curl) == 0,
          "another peer never, nor another of 127/8, as legacy takes 127.0.0.1 alone");
    return Harness_Finish("unit.http_view");
}
